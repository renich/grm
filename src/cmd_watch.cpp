/// @file cmd_watch.cpp
/// @brief Real-time TDLib update watcher, event normalization, streaming
/// output, and non-blocking `--exec` subprocess supervision.
#include "grm/cmd_watch.hpp"

#include "grm/formatter.hpp"
#include "grm/logger.hpp"
#include "grm/string_utils.hpp"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstring>
#include <ctime>
#include <deque>
#include <fcntl.h>
#include <format>
#include <iostream>
#include <mutex>
#include <sstream>
#include <sys/types.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

namespace grm {

namespace {

static_assert(std::atomic<std::sig_atomic_t>::is_always_lock_free,
              "sig_atomic_t atomic must be lock-free for signal safety");

std::atomic<std::sig_atomic_t> &watch_stop_signal() noexcept {
  static std::atomic<std::sig_atomic_t> flag{0};
  return flag;
}

extern "C" void on_watch_signal(int /*sig*/) {
  watch_stop_signal().store(1, std::memory_order_relaxed);
}

class ScopedWatchSignals {
public:
  explicit ScopedWatchSignals(bool install) : installed_(install) {
    if (installed_) {
      watch_stop_signal().store(0, std::memory_order_relaxed);
      struct sigaction sa{};
      sa.sa_handler = on_watch_signal;
      sigemptyset(&sa.sa_mask);
      sa.sa_flags = 0;
      ::sigaction(SIGINT, &sa, &old_int_);
      ::sigaction(SIGTERM, &sa, &old_term_);
    }
  }

  ~ScopedWatchSignals() {
    if (installed_) {
      ::sigaction(SIGINT, &old_int_, nullptr);
      ::sigaction(SIGTERM, &old_term_, nullptr);
    }
  }

  ScopedWatchSignals(const ScopedWatchSignals &) = delete;
  ScopedWatchSignals &operator=(const ScopedWatchSignals &) = delete;
  ScopedWatchSignals(ScopedWatchSignals &&) = delete;
  ScopedWatchSignals &operator=(ScopedWatchSignals &&) = delete;

private:
  bool installed_{false};
  struct sigaction old_int_{};
  struct sigaction old_term_{};
};

[[nodiscard]] std::expected<double, std::string>
parse_positive_double(std::string_view input) {
  double val = 0.0;
  auto [ptr, ec] =
      std::from_chars(input.data(), input.data() + input.size(), val);
  if (ec != std::errc{} || ptr != input.data() + input.size() || val <= 0.0) {
    return std::unexpected(std::format("Invalid positive number: '{}'", input));
  }
  return val;
}

[[nodiscard]] std::optional<std::uint8_t>
parse_event_kind_token(std::string_view token) noexcept {
  const std::string lower = str::to_lower_ascii(trim(token));
  if (lower == "message" || lower == "messages") {
    return static_cast<std::uint8_t>(WatchEventKind::Message);
  }
  if (lower == "edit" || lower == "edits") {
    return static_cast<std::uint8_t>(WatchEventKind::Edit);
  }
  if (lower == "delete" || lower == "deletes") {
    return static_cast<std::uint8_t>(WatchEventKind::Delete);
  }
  if (lower == "reaction" || lower == "reactions") {
    return static_cast<std::uint8_t>(WatchEventKind::Reaction);
  }
  if (lower == "story" || lower == "stories") {
    return static_cast<std::uint8_t>(WatchEventKind::Story);
  }
  if (lower == "chat" || lower == "chats") {
    return static_cast<std::uint8_t>(WatchEventKind::Chat);
  }
  if (lower == "all") {
    return static_cast<std::uint8_t>(WatchEventKind::All);
  }
  return std::nullopt;
}

struct TypeFilterState {
  std::uint8_t mask{static_cast<std::uint8_t>(WatchEventKind::All)};
  bool has_explicit{false};
};

[[nodiscard]] bool parse_type_filter(std::string_view value,
                                     TypeFilterState &state, std::string &err) {
  if (value.empty()) {
    err = "--type requires a value";
    return false;
  }
  std::uint8_t parsed_mask = 0;
  size_t start = 0;
  while (start <= value.size()) {
    const size_t comma = value.find(',', start);
    const std::string_view tok = (comma == std::string_view::npos)
                                     ? value.substr(start)
                                     : value.substr(start, comma - start);
    const auto kind = parse_event_kind_token(tok);
    if (!kind) {
      err = std::format(
          "Invalid --type '{}': expected message, edit, delete, reaction, "
          "story, chat, or all",
          trim(tok));
      return false;
    }
    parsed_mask |= *kind;
    if (comma == std::string_view::npos) {
      break;
    }
    start = comma + 1;
  }

  state.mask = state.has_explicit
                   ? static_cast<std::uint8_t>(state.mask | parsed_mask)
                   : parsed_mask;
  state.has_explicit = true;
  return true;
}

struct WatchFlagDesc {
  std::string_view eq_pfx;
  std::string_view err_label;
};

[[nodiscard]] bool
extract_watch_flag_value(const std::vector<std::string> &args, size_t &idx,
                         const WatchFlagDesc &desc, std::string_view &out_val,
                         std::string &err) {
  const std::string_view arg(args[idx]);
  if (!desc.eq_pfx.empty() && arg.starts_with(desc.eq_pfx)) {
    out_val = arg.substr(desc.eq_pfx.size());
    return true;
  }
  if (idx + 1 >= args.size()) {
    err = std::format("{} requires {}", arg, desc.err_label);
    return false;
  }
  out_val = args[++idx];
  return true;
}

[[nodiscard]] int64_t extract_sender_id(const JsonValue &sender_obj) {
  const std::string kind = sender_obj.get_type().value_or("");
  if (kind == "messageSenderUser") {
    return sender_obj.get_int("user_id").value_or(0);
  }
  if (kind == "messageSenderChat") {
    return sender_obj.get_int("chat_id").value_or(0);
  }
  return 0;
}

[[nodiscard]] std::string extract_content_text(const JsonValue &content_obj) {
  const std::string kind = content_obj.get_type().value_or("");
  if (kind == "messageText") {
    if (auto txt = content_obj.get_object("text")) {
      return txt->get_string("text").value_or("");
    }
    return "";
  }
  if (kind == "messagePhoto" || kind == "messageDocument" ||
      kind == "messageVideo" || kind == "messageAudio" ||
      kind == "messageAnimation" || kind == "messageVoiceNote" ||
      kind == "messageVideoNote") {
    if (auto cap = content_obj.get_object("caption")) {
      const std::string cap_text = cap->get_string("text").value_or("");
      if (!cap_text.empty()) {
        return cap_text;
      }
    }
    return "[" + kind + "]";
  }
  return kind.empty() ? std::string{} : ("[" + kind + "]");
}

[[nodiscard]] std::string
summarize_interaction_info(const JsonValue &info_obj) {
  const int64_t views = info_obj.get_int("view_count").value_or(0);
  const int64_t forwards = info_obj.get_int("forward_count").value_or(0);
  std::ostringstream oss;
  oss << "views=" << views << " forwards=" << forwards;

  if (auto reactions_obj = info_obj.get_object("reactions")) {
    const auto list = reactions_obj->get_array("reactions");
    if (!list.empty()) {
      oss << " reactions=[";
      for (size_t i = 0; i < list.size(); ++i) {
        if (i > 0) {
          oss << ',';
        }
        std::string label = "emoji";
        if (auto rtype = list[i].get_object("type")) {
          if (auto emoji = rtype->get_string("emoji")) {
            label = *emoji;
          } else if (auto cid = rtype->get_string("custom_emoji_id")) {
            label = "custom:" + *cid;
          } else if (auto cid_num = rtype->get_int("custom_emoji_id")) {
            label = "custom:" + std::to_string(*cid_num);
          }
        }
        oss << label << ':' << list[i].get_int("total_count").value_or(0);
      }
      oss << ']';
    }
  }
  return oss.str();
}

struct WatchEventTag {
  std::string_view event_type;
  std::string_view td_update;
};

[[nodiscard]] WatchEvent normalize_message_payload(const WatchEventTag &tag,
                                                   int64_t fallback_chat,
                                                   const JsonValue &msg) {
  WatchEvent ev;
  ev.event_type = std::string(tag.event_type);
  ev.tdlib_update = std::string(tag.td_update);
  ev.chat_id = msg.get_int("chat_id").value_or(fallback_chat);
  ev.message_id = msg.get_int("id").value_or(0);
  ev.timestamp = msg.get_int("date").value_or(0);
  if (auto sender = msg.get_object("sender_id")) {
    ev.sender_id = extract_sender_id(*sender);
  }
  if (auto content = msg.get_object("content")) {
    ev.text = extract_content_text(*content);
  }
  return ev;
}

[[nodiscard]] WatchEvent normalize_story_update(const JsonValue &update) {
  WatchEvent ev;
  ev.event_type = "story";
  ev.tdlib_update = "updateStory";
  if (auto st = update.get_object("story")) {
    ev.chat_id = st->get_int("poster_chat_id").value_or(0);
    ev.message_id = st->get_int("id").value_or(0);
    ev.timestamp = st->get_int("date").value_or(0);
    if (auto poster = st->get_object("poster_id")) {
      ev.sender_id = extract_sender_id(*poster);
    }
    if (ev.sender_id == 0) {
      ev.sender_id = ev.chat_id;
    }
    if (auto cap = st->get_object("caption")) {
      ev.text = cap->get_string("text").value_or("");
    }
    if (ev.text.empty()) {
      if (auto content = st->get_object("content")) {
        ev.text = "[" + content->get_type().value_or("story") + "]";
      }
    }
  }
  return ev;
}

void print_watch_usage(const WatchCallbacks &callbacks) {
  const std::string help_text =
      "Usage: grm watch [options] [chat_id]\n"
      "Alias: grm msg tail [options] [chat_id]\n\n"
      "Options:\n"
      "  -c, --chat <chat_id>     Filter events to a single chat ID\n"
      "  -t, --type <types>       Filter event types: message, edit, delete,\n"
      "                           reaction, story, chat, all (default: all)\n"
      "      --exec <cmd>         Spawn command per event (JSON on stdin,\n"
      "                           GRM_* metadata env vars, no shell)\n"
      "  -n, --limit <N>          Stop after emitting N events\n"
      "      --timeout <sec>      Stop after <sec> seconds\n"
      "  -h, --help               Show this help message\n";
  if (callbacks.on_output) {
    (void)callbacks.on_output(help_text);
  } else {
    std::cout << help_text << std::flush;
  }
}

[[nodiscard]] std::vector<std::string>
build_sanitized_child_env(const WatchEvent &event) {
  std::vector<std::string> env_storage;
  auto is_grm_meta_key = [](std::string_view entry) noexcept -> bool {
    return entry.starts_with("GRM_EVENT_TYPE=") ||
           entry.starts_with("GRM_CHAT_ID=") ||
           entry.starts_with("GRM_MESSAGE_ID=") ||
           entry.starts_with("GRM_SENDER_ID=");
  };

  if (::environ != nullptr) {
    // NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
    for (char **ep = ::environ; *ep != nullptr; ++ep) {
      const std::string_view entry(*ep);
      if (!is_grm_meta_key(entry)) {
        env_storage.emplace_back(entry);
      }
    }
  }

  env_storage.push_back("GRM_EVENT_TYPE=" + event.event_type);
  env_storage.push_back("GRM_CHAT_ID=" + std::to_string(event.chat_id));
  env_storage.push_back("GRM_MESSAGE_ID=" + std::to_string(event.message_id));
  env_storage.push_back("GRM_SENDER_ID=" + std::to_string(event.sender_id));
  return env_storage;
}

void write_pipe_ignoring_sigpipe(int fd, std::string_view payload) {
  sigset_t sigpipe_mask;
  sigset_t old_mask;
  sigemptyset(&sigpipe_mask);
  sigaddset(&sigpipe_mask, SIGPIPE);
  const bool masked =
      (::pthread_sigmask(SIG_BLOCK, &sigpipe_mask, &old_mask) == 0);

  size_t written = 0;
  while (written < payload.size()) {
    const ssize_t n =
        ::write(fd, payload.data() + written, payload.size() - written);
    if (n < 0) {
      if (errno == EINTR) {
        continue;
      }
      break;
    }
    written += static_cast<size_t>(n);
  }

  if (masked) {
    timespec zero_ts{};
    (void)::sigtimedwait(&sigpipe_mask, nullptr, &zero_ts);
    (void)::pthread_sigmask(SIG_SETMASK, &old_mask, nullptr);
  }
}

void terminate_and_reap_child(pid_t pid, int &status) {
  (void)::kill(pid, SIGTERM);
  const auto grace_deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(200);
  while (std::chrono::steady_clock::now() < grace_deadline) {
    const pid_t kw = ::waitpid(pid, &status, WNOHANG);
    if (kw == pid || (kw < 0 && errno != EINTR)) {
      return;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  (void)::kill(pid, SIGKILL);
  while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {
  }
}

[[nodiscard]] std::expected<int, std::string>
wait_exec_child(pid_t pid, const ExecHookOptions &hook_opts) {
  int status = 0;
  for (;;) {
    const pid_t w = ::waitpid(pid, &status, WNOHANG);
    if (w == pid) {
      break;
    }
    if (w < 0) {
      if (errno == EINTR) {
        continue;
      }
      return std::unexpected(std::format("waitpid failed for --exec child: {}",
                                         std::strerror(errno)));
    }

    const bool cancelled = hook_opts.is_cancelled && hook_opts.is_cancelled();
    const bool timed_out =
        hook_opts.deadline.has_value() &&
        std::chrono::steady_clock::now() >= *hook_opts.deadline;
    if (cancelled || timed_out) {
      terminate_and_reap_child(pid, status);
      return std::unexpected(timed_out ? "watch --exec hook timed out"
                                       : "watch --exec hook cancelled");
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }

  if (WIFEXITED(status)) {
    return WEXITSTATUS(status);
  }
  if (WIFSIGNALED(status)) {
    return 128 + WTERMSIG(status);
  }
  return 1;
}

void emit_watch_hook_diagnostic(const WatchCallbacks &cb,
                                std::string_view msg) {
  if (cb.on_error) {
    (void)cb.on_error(msg);
  } else {
    log::warn(msg);
  }
}

[[nodiscard]] bool dispatch_single_watch_event(
    const WatchEvent &ev, const std::vector<std::string> &exec_argv,
    const WatchCallbacks &cb, const ExecHookOptions &hook_opts,
    fmt::OutputFormat stream_fmt, bool pretty) {
  const std::string line = format_watch_event(ev, stream_fmt, pretty);
  if (cb.on_output) {
    if (!cb.on_output(line)) {
      return false;
    }
  } else {
    std::cout << line << std::flush;
    if (!std::cout) {
      return false;
    }
  }

  if (!exec_argv.empty()) {
    auto exec_res = dispatch_exec_hook(exec_argv, ev, hook_opts);
    if (!exec_res) {
      emit_watch_hook_diagnostic(
          cb, std::format("watch --exec failed: {}\n", exec_res.error()));
      if (hook_opts.is_cancelled && hook_opts.is_cancelled()) {
        return false;
      }
      if (hook_opts.deadline.has_value() &&
          std::chrono::steady_clock::now() >= *hook_opts.deadline) {
        return false;
      }
    } else if (*exec_res != 0) {
      emit_watch_hook_diagnostic(
          cb, std::format("watch --exec exited with status {}\n", *exec_res));
    }
  }
  return true;
}

} // namespace

bool WatchOptions::matches_type(std::string_view event_type) const noexcept {
  const auto kind = parse_event_kind_token(event_type);
  if (!kind) {
    return false;
  }
  return (type_mask & *kind) != 0U;
}

bool parse_watch_args(const std::vector<std::string> &args, WatchOptions &opts,
                      std::string &err) {
  opts = WatchOptions{};
  TypeFilterState type_state;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "-h" || arg == "--help" || arg == "--help=all") {
      opts.help = true;
      return true;
    }
    std::string_view val;
    if (arg == "-c" || arg == "--chat" || arg.starts_with("--chat=")) {
      if (!extract_watch_flag_value(args, i, {"--chat=", "a chat ID"}, val,
                                    err)) {
        return false;
      }
      auto parsed = parse_int64(val);
      if (!parsed) {
        err = "Invalid chat ID: " + std::string(val);
        return false;
      }
      opts.chat_id = *parsed;
    } else if (arg == "-t" || arg == "--type" || arg.starts_with("--type=")) {
      if (!extract_watch_flag_value(args, i, {"--type=", "an event type"}, val,
                                    err) ||
          !parse_type_filter(val, type_state, err)) {
        return false;
      }
    } else if (arg == "--exec" || arg.starts_with("--exec=")) {
      if (!extract_watch_flag_value(args, i, {"--exec=", "a command"}, val,
                                    err)) {
        return false;
      }
      opts.exec_cmd = std::string(val);
      if (trim(opts.exec_cmd).empty()) {
        err = "--exec command cannot be empty";
        return false;
      }
    } else if (arg == "-n" || arg == "--limit" || arg.starts_with("--limit=")) {
      if (!extract_watch_flag_value(args, i, {"--limit=", "a positive integer"},
                                    val, err)) {
        return false;
      }
      auto parsed = parse_int64(val);
      if (!parsed || *parsed <= 0) {
        err = "Limit must be a positive integer";
        return false;
      }
      opts.limit = *parsed;
    } else if (arg == "--timeout" || arg.starts_with("--timeout=")) {
      if (!extract_watch_flag_value(
              args, i, {"--timeout=", "a positive number of seconds"}, val,
              err)) {
        return false;
      }
      auto parsed = parse_positive_double(val);
      if (!parsed) {
        err = parsed.error();
        return false;
      }
      opts.timeout_seconds = *parsed;
    } else if (!opts.chat_id.has_value()) {
      if (auto parsed = parse_int64(arg)) {
        opts.chat_id = *parsed;
      } else {
        err = (arg.starts_with('-')
                   ? "Unknown option for watch: "
                   : "Unexpected positional argument for watch: ") +
              arg;
        return false;
      }
    } else {
      err = "Unknown option for watch: " + arg;
      return false;
    }
  }

  opts.type_mask = type_state.mask;
  return true;
}

std::optional<WatchEvent> normalize_watch_update(const JsonValue &update) {
  const auto update_type = update.get_type();
  if (!update_type) {
    return std::nullopt;
  }

  if (*update_type == "updateNewMessage") {
    if (auto msg = update.get_object("message")) {
      return normalize_message_payload({"message", *update_type}, 0, *msg);
    }
    WatchEvent ev;
    ev.event_type = "message";
    ev.tdlib_update = *update_type;
    return ev;
  }
  if (*update_type == "updateMessageContent") {
    WatchEvent ev;
    ev.event_type = "edit";
    ev.tdlib_update = *update_type;
    ev.chat_id = update.get_int("chat_id").value_or(0);
    ev.message_id = update.get_int("message_id").value_or(0);
    if (auto content = update.get_object("new_content")) {
      ev.text = extract_content_text(*content);
    }
    return ev;
  }
  if (*update_type == "updateMessageEdited") {
    WatchEvent ev;
    ev.event_type = "edit";
    ev.tdlib_update = *update_type;
    ev.chat_id = update.get_int("chat_id").value_or(0);
    ev.message_id = update.get_int("message_id").value_or(0);
    ev.timestamp = update.get_int("edit_date").value_or(0);
    ev.text = "[edited]";
    return ev;
  }
  if (*update_type == "updateDeleteMessages") {
    WatchEvent ev;
    ev.event_type = "delete";
    ev.tdlib_update = *update_type;
    ev.chat_id = update.get_int("chat_id").value_or(0);
    const auto ids = update.get_array("message_ids");
    if (!ids.empty()) {
      ev.message_id = ids.front().as_int64().value_or(0);
    }
    const bool perm = update.get_bool("is_permanent").value_or(false);
    ev.text = std::format("deleted {} message(s){}", ids.size(),
                          perm ? " (permanent)" : "");
    return ev;
  }
  if (*update_type == "updateMessageInteractionInfo") {
    WatchEvent ev;
    ev.event_type = "reaction";
    ev.tdlib_update = *update_type;
    ev.chat_id = update.get_int("chat_id").value_or(0);
    ev.message_id = update.get_int("message_id").value_or(0);
    auto info = update.get_object("interaction_info");
    ev.text = info ? summarize_interaction_info(*info) : "interaction_cleared";
    return ev;
  }
  if (*update_type == "updateChatLastMessage") {
    const int64_t cid = update.get_int("chat_id").value_or(0);
    if (auto last_msg = update.get_object("last_message")) {
      return normalize_message_payload({"chat", *update_type}, cid, *last_msg);
    }
    WatchEvent ev;
    ev.event_type = "chat";
    ev.tdlib_update = *update_type;
    ev.chat_id = cid;
    return ev;
  }
  if (*update_type == "updateChatReadInbox") {
    WatchEvent ev;
    ev.event_type = "chat";
    ev.tdlib_update = *update_type;
    ev.chat_id = update.get_int("chat_id").value_or(0);
    ev.message_id = update.get_int("last_read_inbox_message_id").value_or(0);
    ev.text = std::format("unread_count={}",
                          update.get_int("unread_count").value_or(0));
    return ev;
  }
  if (*update_type == "updateStory") {
    return normalize_story_update(update);
  }
  if (*update_type == "updateConnectionState") {
    WatchEvent ev;
    ev.event_type = "chat";
    ev.tdlib_update = *update_type;
    if (auto st = update.get_object("state")) {
      ev.text = st->get_type().value_or("");
    }
    return ev;
  }
  return std::nullopt;
}

std::string serialize_watch_event_json(const WatchEvent &event, bool pretty) {
  if (pretty) {
    return std::format("{{\n"
                       "  \"event_type\": \"{}\",\n"
                       "  \"tdlib_update\": \"{}\",\n"
                       "  \"chat_id\": {},\n"
                       "  \"message_id\": {},\n"
                       "  \"sender_id\": {},\n"
                       "  \"timestamp\": {},\n"
                       "  \"text\": \"{}\"\n"
                       "}}",
                       escape_json_string(event.event_type),
                       escape_json_string(event.tdlib_update), event.chat_id,
                       event.message_id, event.sender_id, event.timestamp,
                       escape_json_string(event.text));
  }
  return std::format(
      R"({{"event_type":"{}","tdlib_update":"{}","chat_id":{},"message_id":{},"sender_id":{},"timestamp":{},"text":"{}"}})",
      escape_json_string(event.event_type),
      escape_json_string(event.tdlib_update), event.chat_id, event.message_id,
      event.sender_id, event.timestamp, escape_json_string(event.text));
}

std::string format_watch_event(const WatchEvent &event,
                               fmt::OutputFormat format, bool pretty) {
  const auto resolved = fmt::resolve_format(format);
  if (resolved == fmt::OutputFormat::JsonL) {
    return serialize_watch_event_json(event, false) + "\n";
  }
  if (resolved == fmt::OutputFormat::Json) {
    return serialize_watch_event_json(event, pretty) + "\n";
  }
  if (resolved == fmt::OutputFormat::Csv) {
    return std::format("{},{},{},{},{},{},{}\n",
                       fmt::escape_csv_cell(event.event_type),
                       fmt::escape_csv_cell(event.tdlib_update), event.chat_id,
                       event.message_id, event.sender_id, event.timestamp,
                       fmt::escape_csv_cell(sanitize_single_line(event.text)));
  }

  const std::string ts =
      event.timestamp > 0 ? fmt::format_iso8601(event.timestamp) : "-";
  const std::string clean_text = sanitize_single_line(event.text);
  if (resolved == fmt::OutputFormat::Markdown) {
    return std::format("| {} | {} | {} | {} | {} | {} |\n", ts,
                       fmt::escape_markdown_table_cell(event.event_type),
                       event.chat_id, event.message_id, event.sender_id,
                       fmt::escape_markdown_table_cell(clean_text));
  }

  return std::format("[{}] {:<8} chat={} msg={} sender={} {}\n", ts,
                     event.event_type, event.chat_id, event.message_id,
                     event.sender_id, clean_text);
}

std::expected<std::vector<std::string>, std::string>
split_exec_command(std::string_view cmd) {
  std::vector<std::string> tokens;
  std::string current;
  bool in_token = false;
  bool in_single = false;
  bool in_double = false;
  bool escaped = false;

  for (const char ch : cmd) {
    if (escaped) {
      current.push_back(ch);
      escaped = false;
      in_token = true;
    } else if (in_single) {
      if (ch == '\'') {
        in_single = false;
      } else {
        current.push_back(ch);
      }
      in_token = true;
    } else if (in_double) {
      if (ch == '"') {
        in_double = false;
      } else if (ch == '\\') {
        escaped = true;
      } else {
        current.push_back(ch);
      }
      in_token = true;
    } else if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') {
      if (in_token) {
        tokens.push_back(std::move(current));
        current.clear();
        in_token = false;
      }
    } else if (ch == '\'' || ch == '"' || ch == '\\') {
      in_single = (ch == '\'');
      in_double = (ch == '"');
      escaped = (ch == '\\');
      in_token = true;
    } else {
      current.push_back(ch);
      in_token = true;
    }
  }

  if (escaped || in_single || in_double) {
    return std::unexpected("Unterminated quote or escape in --exec command");
  }
  if (in_token) {
    tokens.push_back(std::move(current));
  }
  if (tokens.empty()) {
    return std::unexpected("Empty --exec command");
  }
  return tokens;
}

std::expected<int, std::string>
dispatch_exec_hook(const std::vector<std::string> &argv,
                   const WatchEvent &event, const ExecHookOptions &hook_opts) {
  if (argv.empty()) {
    return std::unexpected("Empty --exec argv");
  }

  std::vector<std::string> argv_copy = argv;
  std::vector<char *> c_argv;
  c_argv.reserve(argv_copy.size() + 1);
  for (auto &tok : argv_copy) {
    c_argv.push_back(tok.data());
  }
  c_argv.push_back(nullptr);

  std::vector<std::string> env_storage = build_sanitized_child_env(event);
  std::vector<char *> c_envp;
  c_envp.reserve(env_storage.size() + 1);
  for (auto &entry : env_storage) {
    c_envp.push_back(entry.data());
  }
  c_envp.push_back(nullptr);

  const std::string stdin_payload =
      serialize_watch_event_json(event, false) + "\n";

  std::array<int, 2> pipe_fds{-1, -1};
  if (::pipe2(pipe_fds.data(), O_CLOEXEC) != 0) {
    return std::unexpected(std::format("Failed to create pipe for --exec: {}",
                                       std::strerror(errno)));
  }

  const pid_t pid = ::fork();
  if (pid < 0) {
    ::close(pipe_fds[0]);
    ::close(pipe_fds[1]);
    return std::unexpected(
        std::format("Failed to fork --exec child: {}", std::strerror(errno)));
  }

  if (pid == 0) {
    (void)::dup2(pipe_fds[0], STDIN_FILENO);
    ::close(pipe_fds[0]);
    ::close(pipe_fds[1]);
#ifdef CLOSE_RANGE_CLOEXEC
    (void)::close_range(3U, ~0U, CLOSE_RANGE_CLOEXEC);
#endif
    ::execvpe(c_argv[0], c_argv.data(), c_envp.data());
    ::_exit(127);
  }

  ::close(pipe_fds[0]);
  write_pipe_ignoring_sigpipe(pipe_fds[1], stdin_payload);
  ::close(pipe_fds[1]);

  return wait_exec_child(pid, hook_opts);
}

std::expected<int, std::string>
run_watch_command(TdClient &client, const CliOptions &options,
                  const std::vector<std::string> &args,
                  WatchCallbacks callbacks, ExitCode &out_exit_code) {
  const WatchCallbacks cb = std::move(callbacks);
  WatchOptions opts;
  std::string parse_err;
  if (!parse_watch_args(args, opts, parse_err)) {
    out_exit_code = ExitCode::Usage;
    return std::unexpected(parse_err);
  }
  if (opts.help) {
    print_watch_usage(cb);
    out_exit_code = ExitCode::Ok;
    return 0;
  }

  std::vector<std::string> exec_argv;
  if (!opts.exec_cmd.empty()) {
    auto split_res = split_exec_command(opts.exec_cmd);
    if (!split_res) {
      out_exit_code = ExitCode::Usage;
      return std::unexpected(split_res.error());
    }
    exec_argv = std::move(*split_res);
  }

  // Heap-allocated shared state ensures any in-flight TdClient callback
  // already snapshotted before guard.reset() never touches destroyed stack
  // mutex/cv locals.
  struct WatchQueueState {
    std::mutex mutex;
    std::condition_variable cv;
    std::deque<WatchEvent> queue;
    std::atomic<bool> stopped{false};
  };
  auto qstate = std::make_shared<WatchQueueState>();

  auto guard = client.subscribe_update([qstate, opts](const JsonValue &update) {
    if (qstate->stopped.load(std::memory_order_acquire)) {
      return;
    }
    auto ev = normalize_watch_update(update);
    if (!ev || (opts.chat_id.has_value() && ev->chat_id != *opts.chat_id) ||
        !opts.matches_type(ev->event_type)) {
      return;
    }
    if (ev->timestamp == 0) {
      ev->timestamp = static_cast<int64_t>(std::time(nullptr));
    }
    {
      std::scoped_lock lock(qstate->mutex);
      if (qstate->stopped.load(std::memory_order_relaxed)) {
        return;
      }
      qstate->queue.push_back(std::move(*ev));
    }
    qstate->cv.notify_one();
  });

  // Only install process-global signal handlers when running standalone
  // (in-process CLI). Inside DaemonServer, poll_cancelled handles stop/ctrl-c.
  const bool standalone_signals = !static_cast<bool>(cb.poll_cancelled);
  ScopedWatchSignals sig_guard(standalone_signals);

  const fmt::OutputFormat stream_fmt =
      (options.format == fmt::OutputFormat::Auto) ? fmt::OutputFormat::JsonL
                                                  : options.format;

  const bool has_deadline = opts.timeout_seconds > 0.0;
  const auto deadline =
      std::chrono::steady_clock::now() +
      std::chrono::duration_cast<std::chrono::steady_clock::duration>(
          std::chrono::duration<double>(opts.timeout_seconds));

  const ExecHookOptions hook_opts{
      .is_cancelled = [&] -> bool {
        return (standalone_signals &&
                watch_stop_signal().load(std::memory_order_relaxed) != 0) ||
               (cb.poll_cancelled && cb.poll_cancelled());
      },
      .deadline =
          has_deadline
              ? std::optional<std::chrono::steady_clock::time_point>{deadline}
              : std::nullopt,
  };

  int64_t emitted = 0;
  for (;;) {
    if (hook_opts.is_cancelled() ||
        (has_deadline && std::chrono::steady_clock::now() >= deadline)) {
      break;
    }

    std::deque<WatchEvent> batch;
    {
      std::unique_lock lock(qstate->mutex);
      if (qstate->queue.empty()) {
        (void)qstate->cv.wait_for(lock, std::chrono::milliseconds(50), [&] {
          return !qstate->queue.empty() ||
                 (standalone_signals &&
                  watch_stop_signal().load(std::memory_order_relaxed) != 0);
        });
      }
      batch.swap(qstate->queue);
    }

    bool stop_loop = false;
    for (const auto &ev : batch) {
      if (hook_opts.is_cancelled() ||
          !dispatch_single_watch_event(ev, exec_argv, cb, hook_opts, stream_fmt,
                                       options.pretty)) {
        stop_loop = true;
        break;
      }
      ++emitted;
      if (opts.limit > 0 && emitted >= opts.limit) {
        stop_loop = true;
        break;
      }
    }
    if (stop_loop) {
      break;
    }
  }

  qstate->stopped.store(true, std::memory_order_release);
  guard.reset();
  out_exit_code = ExitCode::Ok;
  return 0;
}

} // namespace grm
