/// @file cmd_search.cpp
/// @brief Concurrent bounded-pool universal cross-domain search and progressive
/// streaming handlers (`[FUNC-014]`/`[TECH-008]`).
#include "grm/app.hpp"
#include "grm/command_registry.hpp"
#include "grm/command_specs.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/list_options.hpp"
#include "grm/string_utils.hpp"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <condition_variable>
#include <format>
#include <functional>
#include <iostream>
#include <limits>
#include <mutex>
#include <optional>
#include <queue>
#include <ranges>
#include <thread>
#include <unistd.h>
#include <unordered_set>

namespace grm {

void App::print_search_help(fmt::OutputFormat format) {
  if (format == fmt::OutputFormat::Json || format == fmt::OutputFormat::JsonL) {
    std::cout << CommandRegistry::get_instance().render_command_help_json(
                     "search", false)
              << "\n";
  } else {
    std::cout << CommandRegistry::get_instance().render_command_help("search")
              << "\n";
  }
}

namespace search_detail {

constexpr size_t kMaxSearchWorkers = 8;

struct ParsedSearchQuery {
  std::string query;
  int limit{20};
  int offset{0};
  int64_t chat_id{0};
  int64_t topic_id{0};
  std::string type_filter{"doc"};
  bool type_explicit{false};
  int64_t since_timestamp{0};
  int64_t until_timestamp{0};
  std::string chat_list;
  std::string raw_chat_type;
  bool stream{false};
  bool verbose{false};
};

class BoundedSearchPool {
public:
  explicit BoundedSearchPool(size_t requested_workers = kMaxSearchWorkers) {
    const size_t count =
        std::clamp<size_t>(requested_workers, 1, kMaxSearchWorkers);
    workers_.reserve(count);
    for (size_t i = 0; i < count; ++i) {
      workers_.emplace_back(
          [this](const std::stop_token &st) { worker_loop(st); });
    }
  }

  ~BoundedSearchPool() { shutdown(); }

  BoundedSearchPool(const BoundedSearchPool &) = delete;
  BoundedSearchPool &operator=(const BoundedSearchPool &) = delete;
  BoundedSearchPool(BoundedSearchPool &&) = delete;
  BoundedSearchPool &operator=(BoundedSearchPool &&) = delete;

  void enqueue(std::function<void()> task) {
    {
      std::scoped_lock lock(mutex_);
      if (stopping_) {
        return;
      }
      ++pending_tasks_;
      tasks_.push(std::move(task));
    }
    cv_.notify_one();
  }

  void wait_all() {
    std::unique_lock lock(mutex_);
    done_cv_.wait(lock, [this] { return pending_tasks_ == 0; });
  }

  [[nodiscard]] size_t worker_count() const noexcept { return workers_.size(); }

private:
  void shutdown() {
    {
      std::scoped_lock lock(mutex_);
      stopping_ = true;
    }
    for (auto &w : workers_) {
      w.request_stop();
    }
    cv_.notify_all();
    workers_.clear();
  }

  void worker_loop(const std::stop_token &st) {
    while (true) {
      std::function<void()> task;
      {
        std::unique_lock lock(mutex_);
        cv_.wait(lock, [this, &st] {
          return stopping_ || st.stop_requested() || !tasks_.empty();
        });
        if (tasks_.empty()) {
          if (stopping_ || st.stop_requested()) {
            return;
          }
          continue;
        }
        task = std::move(tasks_.front());
        tasks_.pop();
      }

      task();

      {
        std::scoped_lock lock(mutex_);
        if (--pending_tasks_ == 0) {
          done_cv_.notify_all();
        }
      }
    }
  }

  std::mutex mutex_;
  std::condition_variable cv_;
  std::condition_variable done_cv_;
  std::queue<std::function<void()>> tasks_;
  size_t pending_tasks_{0};
  bool stopping_{false};
  std::vector<std::jthread> workers_;
};

void run_bounded_tasks(const std::vector<std::function<void()>> &tasks,
                       size_t max_workers) {
  if (tasks.empty()) {
    return;
  }
  const size_t worker_count = std::min(
      std::clamp<size_t>(max_workers, 1, kMaxSearchWorkers), tasks.size());
  if (worker_count == 1) {
    for (const auto &task : tasks) {
      task();
    }
    return;
  }

  std::atomic<size_t> next_idx{0};
  std::vector<std::jthread> workers;
  workers.reserve(worker_count);
  for (size_t i = 0; i < worker_count; ++i) {
    workers.emplace_back([&tasks, &next_idx] {
      while (true) {
        const size_t idx = next_idx.fetch_add(1, std::memory_order_relaxed);
        if (idx >= tasks.size()) {
          break;
        }
        tasks[idx]();
      }
    });
  }
}

std::expected<std::string, std::string>
resolve_search_chat_type_filter_for_test(std::string_view raw) {
  const std::string lower = grm::str::to_lower_ascii(raw);
  if (lower.empty() || lower == "all") {
    return std::string{};
  }
  if (lower == "bot" || lower == "bots") {
    return std::string{"searchChatTypeFilterBot"};
  }
  if (lower == "channel" || lower == "channels") {
    return std::string{"searchChatTypeFilterChannel"};
  }
  return std::unexpected("Invalid chat type filter '" + std::string(raw) +
                         "'. Valid: all, bot, channel");
}

std::string
build_search_chats_request_for_test(std::string_view query, int limit,
                                    std::string_view td_type_filter) {
  std::string json = std::format(R"({{"query": "{}", "limit": {})",
                                 escape_json_string(query), limit);
  if (!td_type_filter.empty()) {
    json += std::format(R"(, "type_filter": {{"@type": "{}"}})",
                        escape_json_string(td_type_filter));
  }
  json += '}';
  return json;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
std::string build_search_public_chats_request_for_test(
    std::string_view query, std::optional<std::string_view> td_type_filter) {
  std::string json =
      std::format(R"({{"query": "{}")", escape_json_string(query));
  if (td_type_filter && !td_type_filter->empty()) {
    json += std::format(R"(, "type_filter": {{"@type": "{}"}})",
                        escape_json_string(*td_type_filter));
  }
  json += '}';
  return json;
}

} // namespace search_detail

namespace {

using SearchArgs = search_detail::ParsedSearchQuery;

struct CommandError {
  ExitCode code{ExitCode::Error};
  std::string message;
};

struct SearchMessageFilterSpec {
  std::string td_type;
  bool chat_only{false};
};

std::string extract_user_username(const JsonValue &u) {
  if (auto usernames_obj = u.get_object("usernames")) {
    auto active = usernames_obj->get_array("active_usernames");
    if (!active.empty()) {
      if (auto handle = active[0].as_string(); handle && !handle->empty()) {
        return *handle;
      }
    }
    if (auto editable = usernames_obj->get_string("editable_username");
        editable && !editable->empty()) {
      return *editable;
    }
  }
  return u.get_string("username").value_or("");
}

bool is_valid_search_file_type(std::string_view type) {
  const std::string lower = grm::str::to_lower_ascii(type);
  return lower == "doc" || lower == "document" || lower == "photo" ||
         lower == "image" || lower == "video" || lower == "audio" ||
         lower == "voice" || lower == "video_note" || lower == "video-note" ||
         lower == "animation" || lower == "gif" || lower == "all";
}

std::expected<SearchMessageFilterSpec, CommandError>
resolve_search_message_filter(std::string_view raw) {
  const std::string lower = grm::str::to_lower_ascii(raw);
  if (lower == "all" || lower == "empty") {
    return SearchMessageFilterSpec{"searchMessagesFilterEmpty", false};
  }
  if (lower == "doc" || lower == "document") {
    return SearchMessageFilterSpec{"searchMessagesFilterDocument", false};
  }
  if (lower == "photo" || lower == "image") {
    return SearchMessageFilterSpec{"searchMessagesFilterPhoto", false};
  }
  if (lower == "video") {
    return SearchMessageFilterSpec{"searchMessagesFilterVideo", false};
  }
  if (lower == "audio") {
    return SearchMessageFilterSpec{"searchMessagesFilterAudio", false};
  }
  if (lower == "voice" || lower == "voice_note" || lower == "voice-note") {
    return SearchMessageFilterSpec{"searchMessagesFilterVoiceNote", false};
  }
  if (lower == "video_note" || lower == "video-note" || lower == "videonote") {
    return SearchMessageFilterSpec{"searchMessagesFilterVideoNote", false};
  }
  if (lower == "animation" || lower == "gif") {
    return SearchMessageFilterSpec{"searchMessagesFilterAnimation", false};
  }
  if (lower == "poll") {
    return SearchMessageFilterSpec{"searchMessagesFilterPoll", false};
  }
  if (lower == "url") {
    return SearchMessageFilterSpec{"searchMessagesFilterUrl", false};
  }
  if (lower == "chat_photo" || lower == "chat-photo") {
    return SearchMessageFilterSpec{"searchMessagesFilterChatPhoto", false};
  }
  if (lower == "photo_and_video" || lower == "photo-and-video") {
    return SearchMessageFilterSpec{"searchMessagesFilterPhotoAndVideo", false};
  }
  if (lower == "voice_and_video_note" || lower == "voice-and-video-note") {
    return SearchMessageFilterSpec{
        "searchMessagesFilterVoiceAndVideoNote",
        false,
    };
  }
  if (lower == "mention") {
    return SearchMessageFilterSpec{"searchMessagesFilterMention", true};
  }
  if (lower == "unread_mention" || lower == "unread-mention") {
    return SearchMessageFilterSpec{"searchMessagesFilterUnreadMention", true};
  }
  if (lower == "unread_reaction" || lower == "unread-reaction") {
    return SearchMessageFilterSpec{"searchMessagesFilterUnreadReaction", true};
  }
  if (lower == "unread_poll_vote" || lower == "unread-poll-vote") {
    return SearchMessageFilterSpec{"searchMessagesFilterUnreadPollVote", true};
  }
  if (lower == "failed" || lower == "failed_to_send" ||
      lower == "failed-to-send") {
    return SearchMessageFilterSpec{"searchMessagesFilterFailedToSend", true};
  }
  if (lower == "pinned") {
    return SearchMessageFilterSpec{"searchMessagesFilterPinned", true};
  }
  return std::unexpected(CommandError{
      ExitCode::Usage,
      "Invalid message filter type '" + std::string(raw) +
          "'. Valid: all, doc, photo, video, audio, voice, video_note, "
          "animation, poll, url, photo_and_video, voice_and_video_note, "
          "mention, unread_mention, unread_reaction, unread_poll_vote, "
          "failed_to_send, pinned",
  });
}

std::expected<std::string, CommandError>
resolve_chat_list_type(std::string_view raw) {
  const std::string lower = grm::str::to_lower_ascii(raw);
  if (lower == "main") {
    return "chatListMain";
  }
  if (lower == "archive" || lower == "archived") {
    return "chatListArchive";
  }
  return std::unexpected(CommandError{
      ExitCode::Usage,
      "Invalid chat list '" + std::string(raw) + "'. Valid: main, archive",
  });
}

std::expected<std::string, CommandError>
resolve_msg_chat_type_filter(std::string_view raw) {
  const std::string lower = grm::str::to_lower_ascii(raw);
  if (lower == "private" || lower == "dm") {
    return "searchMessagesChatTypeFilterPrivate";
  }
  if (lower == "group") {
    return "searchMessagesChatTypeFilterGroup";
  }
  if (lower == "channel") {
    return "searchMessagesChatTypeFilterChannel";
  }
  if (lower == "community") {
    return "searchMessagesChatTypeFilterCommunity";
  }
  return std::unexpected(CommandError{
      ExitCode::Usage,
      "Invalid chat type filter '" + std::string(raw) +
          "'. Valid: private, group, channel, community",
  });
}

std::expected<std::string, CommandError>
resolve_effective_chat_type_filter(const SearchArgs &sargs,
                                   std::string_view default_td_type = "") {
  std::optional<std::string> from_type;
  std::optional<std::string> from_chat_type;

  if (sargs.type_explicit) {
    auto res = search_detail::resolve_search_chat_type_filter_for_test(
        sargs.type_filter);
    if (!res) {
      return std::unexpected(CommandError{ExitCode::Usage, res.error()});
    }
    from_type = *res;
  }
  if (!sargs.raw_chat_type.empty()) {
    auto res = search_detail::resolve_search_chat_type_filter_for_test(
        sargs.raw_chat_type);
    if (!res) {
      return std::unexpected(CommandError{ExitCode::Usage, res.error()});
    }
    from_chat_type = *res;
  }

  if (from_type && from_chat_type && *from_type != *from_chat_type) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "Conflicting --type and --chat-type values specified",
    });
  }
  if (from_type) {
    return *from_type;
  }
  if (from_chat_type) {
    return *from_chat_type;
  }
  return std::string(default_td_type);
}

int64_t extract_msg_topic_id(const JsonValue &msg) {
  if (auto top = msg.get_object("topic_id")) {
    return top->get_int("forum_topic_id")
        .or_else([&] { return top->get_int("message_thread_id"); })
        .or_else([&] { return top->get_int("direct_messages_chat_topic_id"); })
        .or_else([&] { return top->get_int("saved_messages_topic_id"); })
        .value_or(0);
  }
  return 0;
}

std::string extract_msg_attachment_type(const JsonValue &content,
                                        std::string_view fallback) {
  const std::string type_str = content.get_type().value_or("");
  if (type_str == "messageDocument") {
    if (auto doc_obj = content.get_object("document")) {
      return doc_obj->get_string("file_name").value_or("Document");
    }
    return "document";
  }
  if (type_str == "messagePhoto") {
    return "photo";
  }
  if (type_str == "messageVideo") {
    return "video";
  }
  if (type_str == "messageAudio") {
    return "audio";
  }
  if (type_str == "messageVoiceNote") {
    return "voice";
  }
  if (type_str == "messageVideoNote") {
    return "video_note";
  }
  if (type_str == "messageAnimation") {
    return "animation";
  }
  if (type_str == "messageSticker") {
    return "sticker";
  }
  if (type_str == "messagePoll") {
    return "poll";
  }
  return std::string(fallback);
}

fmt::MessageItem
build_search_message_item(const JsonValue &m, std::string sender,
                          std::string_view fallback_attach = "") {
  fmt::MessageItem item;
  item.id = m.get_int("id").value_or(0);
  item.chat_id = m.get_int("chat_id").value_or(0);
  item.topic_id = extract_msg_topic_id(m);
  item.date = m.get_int("date").value_or(0);
  item.sender = std::move(sender);

  if (auto content = m.get_object("content")) {
    if (auto text_obj = content->get_object("text")) {
      item.text = text_obj->get_string("text").value_or("");
    } else if (auto caption_obj = content->get_object("caption")) {
      item.text = caption_obj->get_string("text").value_or("");
    }
    const std::string attach =
        extract_msg_attachment_type(*content, fallback_attach);
    if (!attach.empty()) {
      item.has_attachment = true;
      item.attachment_type = attach;
    }
    if (item.text.empty() && !attach.empty()) {
      item.text = "[" + attach + "]";
    }
  }
  return item;
}

std::string sanitize_single_line(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (char ch : text) {
    const auto uch = static_cast<unsigned char>(ch);
    if (uch < 0x20U || uch == 0x7FU) {
      out.push_back(' ');
    } else {
      out.push_back(ch);
    }
  }
  return out;
}

class StreamEmitter {
public:
  StreamEmitter(bool enabled, fmt::OutputFormat resolved_fmt, std::ostream &out)
      : enabled_(enabled), format_(resolved_fmt), out_(out) {}

  [[nodiscard]] bool enabled() const noexcept { return enabled_; }

  [[nodiscard]] size_t emitted_count() const {
    std::scoped_lock lock(mutex_);
    return emitted_count_;
  }

  void emit_chat(std::string_view domain, const fmt::ChatItem &c) {
    if (!enabled_) {
      return;
    }
    std::scoped_lock lock(mutex_);
    if (is_json_mode()) {
      out_
          << std::format(
                 R"({{"domain":"{}","item":{{"id":{},"type":"{}","title":"{}","unread_count":{},"last_message_date":{},"last_message_iso":"{}"}}}})",
                 escape_json_string(domain), c.id,
                 escape_json_string(fmt::humanize_chat_type(c.type)),
                 escape_json_string(c.title), c.unread_count,
                 c.last_message_date,
                 escape_json_string(fmt::format_iso8601(c.last_message_date)))
          << '\n'
          << std::flush;
    } else if (format_ == fmt::OutputFormat::Csv) {
      ensure_csv_header();
      out_ << std::format("{},{},{},{},{},\n", fmt::escape_csv_cell(domain),
                          c.id, fmt::escape_csv_cell(c.title),
                          fmt::escape_csv_cell(fmt::humanize_chat_type(c.type)),
                          fmt::escape_csv_cell(
                              fmt::format_iso8601(c.last_message_date)))
           << std::flush;
    } else if (format_ == fmt::OutputFormat::Markdown) {
      ensure_markdown_header();
      out_ << std::format("| {} | {} | {} | {} |\n",
                          fmt::escape_markdown_table_cell(domain), c.id,
                          fmt::escape_markdown_table_cell(c.title),
                          fmt::escape_markdown_table_cell(
                              fmt::humanize_chat_type(c.type)))
           << std::flush;
    } else {
      out_ << std::format("[{}] {} | {} | {}\n", domain, c.id, c.type,
                          sanitize_single_line(c.title))
           << std::flush;
    }
    ++emitted_count_;
  }

  void emit_user(const fmt::UserItem &u) {
    if (!enabled_) {
      return;
    }
    std::scoped_lock lock(mutex_);
    const std::string fullname =
        u.first_name + (u.last_name.empty() ? "" : " " + u.last_name);
    if (is_json_mode()) {
      out_
          << std::format(
                 R"({{"domain":"users","item":{{"id":{},"first_name":"{}","last_name":"{}","username":"{}","phone_number":"{}","status":"{}"}}}})",
                 u.id, escape_json_string(u.first_name),
                 escape_json_string(u.last_name),
                 escape_json_string(u.username),
                 escape_json_string(u.phone_number),
                 escape_json_string(u.status))
          << '\n'
          << std::flush;
    } else if (format_ == fmt::OutputFormat::Csv) {
      ensure_csv_header();
      out_ << std::format("users,{},{},{},,{}\n", u.id,
                          fmt::escape_csv_cell(fullname),
                          fmt::escape_csv_cell(u.username),
                          fmt::escape_csv_cell(u.status))
           << std::flush;
    } else if (format_ == fmt::OutputFormat::Markdown) {
      ensure_markdown_header();
      out_ << std::format(
                  "| users | {} | {} | {} |\n", u.id,
                  fmt::escape_markdown_table_cell(fullname),
                  fmt::escape_markdown_table_cell(
                      u.username.empty() ? u.status : ("@" + u.username)))
           << std::flush;
    } else {
      const std::string handle = u.username.empty() ? "-" : ("@" + u.username);
      out_ << std::format("[users] {} | {} | {}\n", u.id, handle,
                          sanitize_single_line(fullname))
           << std::flush;
    }
    ++emitted_count_;
  }

  void emit_message(std::string_view domain, const fmt::MessageItem &m) {
    if (!enabled_) {
      return;
    }
    std::scoped_lock lock(mutex_);
    if (is_json_mode()) {
      out_
          << std::format(
                 R"({{"domain":"{}","item":{{"id":{},"chat_id":{},"topic_id":{},"date":{},"date_iso":"{}","sender":"{}","text":"{}","has_attachment":{},"attachment_type":"{}"}}}})",
                 escape_json_string(domain), m.id, m.chat_id, m.topic_id,
                 m.date, escape_json_string(fmt::format_iso8601(m.date)),
                 escape_json_string(m.sender), escape_json_string(m.text),
                 m.has_attachment ? "true" : "false",
                 escape_json_string(m.attachment_type))
          << '\n'
          << std::flush;
    } else if (format_ == fmt::OutputFormat::Csv) {
      ensure_csv_header();
      out_ << std::format("{},{},{},{},{},{}\n", fmt::escape_csv_cell(domain),
                          m.id, m.chat_id, fmt::escape_csv_cell(m.sender),
                          fmt::escape_csv_cell(fmt::format_iso8601(m.date)),
                          fmt::escape_csv_cell(m.text))
           << std::flush;
    } else if (format_ == fmt::OutputFormat::Markdown) {
      ensure_markdown_header();
      out_ << std::format("| {} | {}/{} | {} | {} |\n",
                          fmt::escape_markdown_table_cell(domain), m.chat_id,
                          m.id, fmt::escape_markdown_table_cell(m.sender),
                          fmt::escape_markdown_table_cell(m.text))
           << std::flush;
    } else {
      out_ << std::format("[{}] {}/{} | {} ({}): {}\n", domain, m.chat_id, m.id,
                          sanitize_single_line(m.sender),
                          fmt::format_iso8601(m.date),
                          sanitize_single_line(m.text))
           << std::flush;
    }
    ++emitted_count_;
  }

  [[nodiscard]] bool is_json_mode() const noexcept {
    return format_ == fmt::OutputFormat::JsonL ||
           format_ == fmt::OutputFormat::Json;
  }

private:
  void ensure_csv_header() {
    if (!header_written_) {
      out_ << "domain,id,title,sender,date_iso,text\n";
      header_written_ = true;
    }
  }

  void ensure_markdown_header() {
    if (!header_written_) {
      out_ << "| Domain | ID | Name/Sender | Detail |\n"
              "| :--- | :--- | :--- | :--- |\n";
      header_written_ = true;
    }
  }

  bool enabled_{false};
  fmt::OutputFormat format_{fmt::OutputFormat::Plain};
  std::ostream &out_;
  mutable std::mutex mutex_;
  bool header_written_{false};
  size_t emitted_count_{0};
};

template <typename T>
std::vector<T> slice_results(const std::vector<T> &items,
                             const SearchArgs &sargs) {
  std::vector<T> out;
  if (sargs.offset >= 0 && items.size() > static_cast<size_t>(sargs.offset)) {
    out.assign(items.begin() + sargs.offset, items.end());
    if (sargs.limit >= 0 && out.size() > static_cast<size_t>(sargs.limit)) {
      out.resize(static_cast<size_t>(sargs.limit));
    }
  }
  return out;
}

bool is_verbose_mode(const CliOptions &opts, bool flag_verbose) {
  return flag_verbose || opts.verbosity == log::VerbosityLevel::Verbose ||
         opts.verbosity == log::VerbosityLevel::Debug;
}

bool should_stream_search(const CliOptions &opts, const SearchArgs &sargs) {
  const bool is_tty = (isatty(STDOUT_FILENO) != 0);
  const fmt::OutputFormat resolved = fmt::resolve_format(opts.format, is_tty);
  return sargs.stream || (resolved == fmt::OutputFormat::JsonL);
}

fmt::OutputFormat resolve_stdout_format(const CliOptions &opts) {
  const bool is_tty = (isatty(STDOUT_FILENO) != 0);
  return fmt::resolve_format(opts.format, is_tty);
}

std::expected<SearchArgs, std::string>
parse_search_args(const std::vector<std::string> &args,
                  int default_limit = 20) {
  SearchArgs result;
  result.limit = default_limit;
  bool end_of_options = false;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);

    if (!end_of_options && arg == "--") {
      end_of_options = true;
    } else if (!end_of_options && (arg == "-n" || arg == "--limit")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto parsed = parse_int32(args[++i]);
      if (!parsed || *parsed <= 0) {
        return std::unexpected("Invalid limit (must be > 0): " + args[i]);
      }
      result.limit = *parsed;
    } else if (!end_of_options &&
               (arg.starts_with("--limit=") || arg.starts_with("-n="))) {
      const std::string_view val = arg.substr(arg.find('=') + 1);
      auto parsed = parse_int32(val);
      if (!parsed || *parsed <= 0) {
        return std::unexpected("Invalid limit (must be > 0): " +
                               std::string(val));
      }
      result.limit = *parsed;
    } else if (!end_of_options && (arg == "-o" || arg == "--offset")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto parsed = parse_int32(args[++i]);
      if (!parsed || *parsed < 0) {
        return std::unexpected("Invalid offset (must be >= 0): " + args[i]);
      }
      result.offset = *parsed;
    } else if (!end_of_options &&
               (arg.starts_with("--offset=") || arg.starts_with("-o="))) {
      const std::string_view val = arg.substr(arg.find('=') + 1);
      auto parsed = parse_int32(val);
      if (!parsed || *parsed < 0) {
        return std::unexpected("Invalid offset (must be >= 0): " +
                               std::string(val));
      }
      result.offset = *parsed;
    } else if (!end_of_options && (arg == "-c" || arg == "--chat")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto cid_res = parse_int64(args[++i]);
      if (!cid_res) {
        return std::unexpected("Invalid chat ID: " + args[i]);
      }
      result.chat_id = *cid_res;
    } else if (!end_of_options && arg.starts_with("--chat=")) {
      const std::string_view val = arg.substr(7);
      auto cid_res = parse_int64(val);
      if (!cid_res) {
        return std::unexpected("Invalid chat ID: " + std::string(val));
      }
      result.chat_id = *cid_res;
    } else if (!end_of_options && arg == "--topic") {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for --topic");
      }
      auto tid_res = parse_int64(args[++i]);
      if (!tid_res || *tid_res <= 0) {
        return std::unexpected("Invalid topic ID: " + args[i]);
      }
      result.topic_id = *tid_res;
    } else if (!end_of_options && arg.starts_with("--topic=")) {
      const std::string_view val = arg.substr(8);
      auto tid_res = parse_int64(val);
      if (!tid_res || *tid_res <= 0) {
        return std::unexpected("Invalid topic ID: " + std::string(val));
      }
      result.topic_id = *tid_res;
    } else if (!end_of_options && (arg == "-t" || arg == "--type")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      result.type_filter = args[++i];
      result.type_explicit = true;
    } else if (!end_of_options && arg.starts_with("--type=")) {
      result.type_filter = std::string(arg.substr(7));
      result.type_explicit = true;
    } else if (!end_of_options && (arg == "-S" || arg == "--since")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto ts = App::parse_since_timestamp(args[++i]);
      if (!ts) {
        return std::unexpected(ts.error());
      }
      result.since_timestamp = *ts;
    } else if (!end_of_options && arg.starts_with("--since=")) {
      auto ts = App::parse_since_timestamp(arg.substr(8));
      if (!ts) {
        return std::unexpected(ts.error());
      }
      result.since_timestamp = *ts;
    } else if (!end_of_options && (arg == "-U" || arg == "--until")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto ts = App::parse_since_timestamp(args[++i]);
      if (!ts) {
        return std::unexpected(ts.error());
      }
      result.until_timestamp = *ts;
    } else if (!end_of_options && arg.starts_with("--until=")) {
      auto ts = App::parse_since_timestamp(arg.substr(8));
      if (!ts) {
        return std::unexpected(ts.error());
      }
      result.until_timestamp = *ts;
    } else if (!end_of_options && arg == "--chat-list") {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for --chat-list");
      }
      auto cl = resolve_chat_list_type(args[++i]);
      if (!cl) {
        return std::unexpected(cl.error().message);
      }
      result.chat_list = *cl;
    } else if (!end_of_options && arg.starts_with("--chat-list=")) {
      auto cl = resolve_chat_list_type(arg.substr(12));
      if (!cl) {
        return std::unexpected(cl.error().message);
      }
      result.chat_list = *cl;
    } else if (!end_of_options && arg == "--chat-type") {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for --chat-type");
      }
      result.raw_chat_type = args[++i];
    } else if (!end_of_options && arg.starts_with("--chat-type=")) {
      result.raw_chat_type = std::string(arg.substr(12));
    } else if (!end_of_options && arg == "--stream") {
      result.stream = true;
    } else if (!end_of_options && (arg == "-v" || arg == "--verbose")) {
      result.verbose = true;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return std::unexpected("Unknown option: " + std::string(arg));
    } else if (result.query.empty()) {
      result.query = args[i];
    } else {
      return std::unexpected("Unexpected extra argument: " + args[i]);
    }
  }

  return result;
}

struct SearchMessagesQuery {
  std::string query;
  int64_t chat_id{0};
  int64_t topic_id{0};
  int64_t from_message_id{0};
  std::string next_offset;
  std::string filter_td_type;
  std::string chat_list_td_type;
  std::string chat_type_td_type;
  int64_t since_timestamp{0};
  int64_t until_timestamp{0};
  int limit{100};
};

struct SearchScopeValidation {
  std::string chat_list_td_type;
  std::string chat_type_td_type;
};

std::expected<SearchScopeValidation, CommandError>
validate_search_scope(const SearchArgs &sargs) {
  SearchScopeValidation out;
  if (sargs.topic_id != 0 && sargs.chat_id == 0) {
    return std::unexpected(
        CommandError{ExitCode::Usage, "--topic requires -c/--chat"});
  }
  if (!sargs.chat_list.empty()) {
    if (sargs.chat_id != 0) {
      return std::unexpected(CommandError{
          ExitCode::Usage,
          "--chat-list cannot be combined with -c/--chat",
      });
    }
    out.chat_list_td_type = sargs.chat_list;
  }
  if (!sargs.raw_chat_type.empty()) {
    if (sargs.chat_id != 0) {
      return std::unexpected(CommandError{
          ExitCode::Usage,
          "--chat-type cannot be combined with -c/--chat",
      });
    }
    auto ct = resolve_msg_chat_type_filter(sargs.raw_chat_type);
    if (!ct) {
      return std::unexpected(ct.error());
    }
    out.chat_type_td_type = *ct;
  }
  if (sargs.since_timestamp > 0 && sargs.until_timestamp > 0 &&
      sargs.since_timestamp > sargs.until_timestamp) {
    return std::unexpected(
        CommandError{ExitCode::Usage, "--since cannot be later than --until"});
  }
  return out;
}

std::string build_search_msgs_request(const SearchMessagesQuery &q) {
  std::string json = "{";
  if (q.chat_id != 0) {
    json += std::format(
        R"("chat_id": {}, "query": "{}", "from_message_id": {}, "offset": 0, "limit": {})",
        q.chat_id, escape_json_string(q.query), q.from_message_id, q.limit);
    if (q.topic_id != 0) {
      json += std::format(
          R"(, "topic_id": {{"@type": "messageTopicForum", "forum_topic_id": {}}})",
          q.topic_id);
    }
  } else {
    json += std::format(R"("query": "{}", "offset": "{}", "limit": {})",
                        escape_json_string(q.query),
                        escape_json_string(q.next_offset), q.limit);
    if (!q.chat_list_td_type.empty()) {
      json += std::format(R"(, "chat_list": {{"@type": "{}"}})",
                          q.chat_list_td_type);
    }
    if (!q.chat_type_td_type.empty()) {
      json += std::format(R"(, "chat_type_filter": {{"@type": "{}"}})",
                          q.chat_type_td_type);
    }
    if (q.since_timestamp > 0) {
      json += std::format(R"(, "min_date": {})", q.since_timestamp);
    }
    if (q.until_timestamp > 0) {
      json += std::format(R"(, "max_date": {})", q.until_timestamp);
    }
  }
  if (!q.filter_td_type.empty()) {
    json += std::format(R"(, "filter": {{"@type": "{}"}})", q.filter_td_type);
  }
  json += '}';
  return json;
}

struct ClassifiedChat {
  fmt::ChatItem item;
  bool is_supergroup{false};
  bool is_channel{false};
};

ClassifiedChat classify_chat_info(int64_t id, const JsonValue &info_res) {
  ClassifiedChat classified;
  classified.item.id = id;
  classified.item.title =
      info_res.get_string("title").value_or("Chat " + std::to_string(id));

  if (auto type_obj = info_res.get_object("type")) {
    const std::string t = type_obj->get_string("@type").value_or("chat");
    if (t == "chatTypeSupergroup") {
      const bool ch = type_obj->get_bool("is_channel").value_or(false);
      if (!ch) {
        classified.is_supergroup = true;
        classified.item.type = type_obj->get_bool("is_forum").value_or(false)
                                   ? "Forum Supergroup"
                                   : "Supergroup";
      } else {
        classified.is_channel = true;
        classified.item.type = "Channel";
      }
    } else if (t == "chatTypeBasicGroup") {
      classified.item.type = "Basic Group";
    } else if (t == "chatTypePrivate") {
      classified.item.type = "Private Chat";
    } else {
      classified.item.type = t;
    }
  }
  classified.item.unread_count =
      static_cast<int32_t>(info_res.get_int("unread_count").value_or(0));
  if (auto last_msg = info_res.get_object("last_message")) {
    classified.item.last_message_date = last_msg->get_int("date").value_or(0);
  }
  return classified;
}

fmt::UserItem parse_user_item(int64_t uid, const JsonValue &u) {
  fmt::UserItem item;
  item.id = uid;
  item.first_name = u.get_string("first_name").value_or("");
  item.last_name = u.get_string("last_name").value_or("");
  item.username = extract_user_username(u);
  item.phone_number = u.get_string("phone_number").value_or("");
  if (auto status_obj = u.get_object("status")) {
    item.status = status_obj->get_string("@type").value_or("Unknown");
  }
  return item;
}

struct DomainStreamCounter {
  size_t seen{0};
  size_t emitted{0};

  [[nodiscard]] bool take_slot(size_t offset, size_t limit) {
    const size_t idx = seen++;
    if (idx < offset || emitted >= limit) {
      return false;
    }
    ++emitted;
    return true;
  }
};

struct StreamWindowCounters {
  std::mutex mutex;
  DomainStreamCounter chats;
  DomainStreamCounter supergroups;
  DomainStreamCounter users;
  DomainStreamCounter messages;
  DomainStreamCounter files;
};

} // namespace

namespace search_detail {

std::expected<ParsedSearchQuery, std::string>
parse_search_args_for_test(const std::vector<std::string> &args,
                           int default_limit) {
  return parse_search_args(args, default_limit);
}

} // namespace search_detail

std::expected<int, std::string>
App::cmd_search(const std::vector<std::string> &args) {
  if (args.empty() || args[0] == "-h" || args[0] == "--help") {
    print_search_help(options_.format);
    return 0;
  }

  std::string sub;
  std::vector<std::string> sub_args;
  for (const auto &arg : args) {
    if (sub.empty() &&
        (arg == "chats" || arg == "supergroups" || arg == "supergroup" ||
         arg == "groups" || arg == "channels" || arg == "channel" ||
         arg == "msgs" || arg == "messages" || arg == "users" ||
         arg == "contacts" || arg == "files")) {
      sub = arg;
    } else {
      sub_args.push_back(arg);
    }
  }

  if (sub == "chats") {
    return cmd_search_chats(sub_args);
  }
  if (sub == "supergroups" || sub == "supergroup" || sub == "groups") {
    return cmd_search_supergroups(sub_args);
  }
  if (sub == "channels" || sub == "channel") {
    return cmd_search_channels(sub_args);
  }
  if (sub == "msgs" || sub == "messages") {
    return cmd_search_msgs(sub_args);
  }
  if (sub == "users" || sub == "contacts") {
    return cmd_search_users(sub_args);
  }
  if (sub == "files") {
    return cmd_search_files(sub_args);
  }

  auto sargs_res = parse_search_args(args, 10);
  if (!sargs_res) {
    return fail(ExitCode::Usage, sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;

  auto chat_type_res = resolve_effective_chat_type_filter(sargs);
  if (!chat_type_res) {
    return fail(chat_type_res.error().code, chat_type_res.error().message);
  }
  const std::string &td_chat_type = *chat_type_res;

  if (sargs.query.empty()) {
    print_search_help(options_.format);
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const std::string &query = sargs.query;
  const std::string escaped_query = escape_json_string(query);
  const auto offset = static_cast<size_t>(sargs.offset);
  const auto limit = static_cast<size_t>(sargs.limit);
  const size_t needed = offset + limit;
  const int chat_fetch_limit =
      static_cast<int>(std::clamp<size_t>(needed * 2, 10, 100));
  const int msg_fetch_limit =
      static_cast<int>(std::clamp<size_t>(needed, 10, 100));
  const bool verbose = is_verbose_mode(options_, sargs.verbose);

  const fmt::OutputFormat resolved_fmt = resolve_stdout_format(options_);
  const bool streaming = should_stream_search(options_, sargs);
  StreamEmitter emitter(streaming, resolved_fmt, std::cout);

  fmt::SearchSummary summary;
  summary.query = query;

  std::mutex seen_mutex;
  std::unordered_set<int64_t> seen_chat_ids;
  std::unordered_set<int64_t> seen_user_ids;

  StreamWindowCounters counters;
  search_detail::BoundedSearchPool pool(search_detail::kMaxSearchWorkers);

  const auto resolve_and_emit_chat = [&](int64_t cid) {
    ensure_chat_loaded(cid);
    const std::string info_req = std::format(R"({{"chat_id": {}}})", cid);
    auto info_res = client_->send_request("getChat", info_req, 3.0);
    if (!info_res) {
      return;
    }
    ClassifiedChat classified = classify_chat_info(cid, *info_res);
    if (streaming) {
      bool should_emit = false;
      {
        std::scoped_lock lock(counters.mutex);
        should_emit = classified.is_supergroup
                          ? counters.supergroups.take_slot(offset, limit)
                          : counters.chats.take_slot(offset, limit);
      }
      if (should_emit) {
        emitter.emit_chat(classified.is_supergroup ? "supergroups" : "chats",
                          classified.item);
      }
    } else {
      std::scoped_lock lock(counters.mutex);
      if (classified.is_supergroup) {
        summary.supergroups.push_back(std::move(classified.item));
      } else {
        summary.chats.push_back(std::move(classified.item));
      }
    }
  };

  const auto dispatch_chat_ids = [&](const JsonValue &chat_res) {
    for (const auto &id_val : chat_res.get_array("chat_ids")) {
      if (auto cid = id_val.as_int64()) {
        bool is_new = false;
        {
          std::scoped_lock lock(seen_mutex);
          is_new = seen_chat_ids.insert(*cid).second;
        }
        if (is_new) {
          pool.enqueue([&, id = *cid] { resolve_and_emit_chat(id); });
        }
      }
    }
  };

  // 1. Local chats (instant cache hit for <200ms TTFR)
  pool.enqueue([&] {
    const std::string req = search_detail::build_search_chats_request_for_test(
        query, chat_fetch_limit, td_chat_type);
    if (auto res = client_->send_request("searchChats", req, 5.0)) {
      dispatch_chat_ids(*res);
    }
  });

  // 2. Server-side joined chats
  pool.enqueue([&] {
    const std::string req = search_detail::build_search_chats_request_for_test(
        query, chat_fetch_limit, td_chat_type);
    if (auto res = client_->send_request("searchChatsOnServer", req, 5.0)) {
      dispatch_chat_ids(*res);
    }
  });

  // 3. Global public chats
  pool.enqueue([&] {
    const std::string req =
        search_detail::build_search_public_chats_request_for_test(query,
                                                                  td_chat_type);
    if (auto res = client_->send_request("searchPublicChats", req, 5.0)) {
      dispatch_chat_ids(*res);
    }
  });

  // 4. Contacts & users
  pool.enqueue([&] {
    const std::string req = std::format(R"({{"query": "{}", "limit": {}}})",
                                        escaped_query, msg_fetch_limit);
    auto user_res = client_->send_request("searchContacts", req, 5.0);
    if (!user_res) {
      return;
    }
    for (const auto &val : user_res->get_array("user_ids")) {
      if (auto uid = val.as_int64()) {
        bool is_new = false;
        {
          std::scoped_lock lock(seen_mutex);
          is_new = seen_user_ids.insert(*uid).second;
        }
        if (is_new) {
          pool.enqueue([&, id = *uid] {
            const std::string info_req =
                std::format(R"({{"user_id": {}}})", id);
            auto u = client_->send_request("getUser", info_req, 3.0);
            if (!u) {
              return;
            }
            fmt::UserItem item = parse_user_item(id, *u);
            if (streaming) {
              bool should_emit = false;
              {
                std::scoped_lock lock(counters.mutex);
                should_emit = counters.users.take_slot(offset, limit);
              }
              if (should_emit) {
                emitter.emit_user(item);
              }
            } else {
              std::scoped_lock lock(counters.mutex);
              summary.users.push_back(std::move(item));
            }
          });
        }
      }
    }
  });

  // 5. Global messages
  pool.enqueue([&] {
    const std::string req =
        std::format(R"({{"query": "{}", "offset": "", "limit": {}}})",
                    escaped_query, msg_fetch_limit);
    auto msg_res = client_->send_request("searchMessages", req, 5.0);
    if (!msg_res) {
      return;
    }
    for (const auto &m : msg_res->get_array("messages")) {
      fmt::MessageItem item =
          build_search_message_item(m, resolve_sender_name(m));
      if (streaming) {
        bool should_emit = false;
        {
          std::scoped_lock lock(counters.mutex);
          should_emit = counters.messages.take_slot(offset, limit);
        }
        if (should_emit) {
          emitter.emit_message("messages", item);
        }
      } else {
        std::scoped_lock lock(counters.mutex);
        summary.messages.push_back(std::move(item));
      }
    }
  });

  // 6. Document attachments
  pool.enqueue([&] {
    const std::string req = std::format(
        R"({{"query": "{}", "filter": {{"@type": "searchMessagesFilterDocument"}}, "offset": "", "limit": {}}})",
        escaped_query, msg_fetch_limit);
    auto file_res = client_->send_request("searchMessages", req, 5.0);
    if (!file_res) {
      return;
    }
    for (const auto &m : file_res->get_array("messages")) {
      fmt::MessageItem item =
          build_search_message_item(m, resolve_sender_name(m), "Document");
      item.has_attachment = true;
      if (streaming) {
        bool should_emit = false;
        {
          std::scoped_lock lock(counters.mutex);
          should_emit = counters.files.take_slot(offset, limit);
        }
        if (should_emit) {
          emitter.emit_message("files", item);
        }
      } else {
        std::scoped_lock lock(counters.mutex);
        summary.files.push_back(std::move(item));
      }
    }
  });

  pool.wait_all();

  if (streaming) {
    if (emitter.emitted_count() == 0 && !emitter.is_json_mode()) {
      std::cout << "[INFO] No search results matching query.\n";
    }
    return 0;
  }

  summary.chats = slice_results(summary.chats, sargs);
  summary.supergroups = slice_results(summary.supergroups, sargs);
  summary.users = slice_results(summary.users, sargs);
  summary.messages = slice_results(summary.messages, sargs);
  summary.files = slice_results(summary.files, sargs);

  fmt::Formatter::print_search_summary(summary, options_.format,
                                       options_.color_mode, std::cout, verbose,
                                       options_.pretty, options_.fields);
  return 0;
}

struct ResolvedChatItems {
  std::vector<fmt::ChatItem> chats;
  std::vector<fmt::ChatItem> supergroups;
  std::vector<fmt::ChatItem> channels;
};

static std::vector<std::string>
expand_search_query_variants(const std::string &query, int limit) {
  std::vector<std::string> variants;
  variants.push_back(query);

  const std::string lower = grm::str::to_lower_ascii(query);

  if (lower.ends_with('s') && lower.length() > 3) {
    variants.push_back(lower.substr(0, lower.length() - 1));
  } else if (!lower.ends_with('s') && lower.length() >= 3) {
    variants.push_back(lower + "s");
  }

  if (lower == "bit") {
    variants.emplace_back("bitcoin");
    variants.emplace_back("bits");
    variants.emplace_back("btc");
  } else if (lower == "eth") {
    variants.emplace_back("ethereum");
    variants.emplace_back("ether");
  } else if (lower == "dev") {
    variants.emplace_back("developer");
    variants.emplace_back("development");
    variants.emplace_back("devops");
  } else if (lower == "doc") {
    variants.emplace_back("document");
    variants.emplace_back("documentation");
    variants.emplace_back("docs");
  }

  if (limit >= 20 && !lower.contains(' ') && !lower.empty()) {
    variants.push_back(lower + "_");
    variants.push_back(lower + "bot");
    variants.push_back(lower + "hub");
    variants.push_back(lower + "link");
    variants.push_back(lower + "club");
    variants.push_back(lower + "hd");
    for (char c = 'a'; c <= 'z'; ++c) {
      variants.push_back(lower + c);
      if (variants.size() >= static_cast<size_t>(std::min(limit, 35))) {
        break;
      }
    }
  }

  return variants;
}

static void append_unique_ids(std::vector<int64_t> &dest,
                              const std::vector<int64_t> &src) {
  for (int64_t id : src) {
    if (std::ranges::find(dest, id) == dest.end()) {
      dest.push_back(id);
    }
  }
}

static std::vector<std::string>
extract_message_mentions(const std::string &text) {
  std::vector<std::string> handles;
  size_t pos = 0;
  while ((pos = text.find('@', pos)) != std::string::npos) {
    size_t end = pos + 1;
    while (end < text.length() &&
           (std::isalnum(static_cast<unsigned char>(text[end])) != 0 ||
            text[end] == '_')) {
      ++end;
    }
    if (end - pos > 4 && end - pos < 33) {
      handles.push_back(text.substr(pos + 1, end - pos - 1));
    }
    pos = end;
  }
  return handles;
}

static ResolvedChatItems resolve_chat_candidates(
    TdClient *client, const std::string &query, size_t limit,
    std::string_view type_filter_td,
    const std::function<void(int64_t)> &ensure_chat_loaded_fn) {
  auto warm = client->send_request("loadChats", R"({"limit": 500})", 1.0);
  (void)warm;

  const std::string escaped_query = escape_json_string(query);
  const size_t candidate_cap =
      (limit > std::numeric_limits<size_t>::max() / 3) ? limit : (limit * 3);
  const int td_chat_limit =
      static_cast<int>(std::min<size_t>(candidate_cap, 200));

  const std::string lower_query = grm::str::to_lower_ascii(
      query.starts_with('@') ? std::string_view(query).substr(1)
                             : std::string_view(query));
  std::string stem = lower_query;
  if (stem.ends_with('s') && stem.length() > 3) {
    stem = stem.substr(0, stem.length() - 1);
  }

  std::mutex discovery_mutex;
  std::vector<int64_t> local_ids;
  std::vector<int64_t> server_ids;
  std::vector<int64_t> joined_ids;
  std::vector<int64_t> public_ids;
  std::vector<int64_t> direct_username_ids;
  std::vector<int64_t> msg_chat_ids;
  std::vector<int64_t> mention_ids;
  std::unordered_set<std::string> resolved_handles;

  search_detail::BoundedSearchPool pool(search_detail::kMaxSearchWorkers);

  // 1. Local database chat search
  pool.enqueue([&] {
    const std::string req = search_detail::build_search_chats_request_for_test(
        query, td_chat_limit, type_filter_td);
    if (auto res = client->send_request("searchChats", req, 2.0)) {
      std::vector<int64_t> ids;
      for (const auto &v : res->get_array("chat_ids")) {
        if (auto id = v.as_int64()) {
          ids.push_back(*id);
        }
      }
      std::scoped_lock lock(discovery_mutex);
      append_unique_ids(local_ids, ids);
    }
  });

  // 2. Server-side joined chat search
  pool.enqueue([&] {
    const std::string req = search_detail::build_search_chats_request_for_test(
        query, td_chat_limit, type_filter_td);
    if (auto res = client->send_request("searchChatsOnServer", req, 2.0)) {
      std::vector<int64_t> ids;
      for (const auto &v : res->get_array("chat_ids")) {
        if (auto id = v.as_int64()) {
          ids.push_back(*id);
        }
      }
      std::scoped_lock lock(discovery_mutex);
      append_unique_ids(server_ids, ids);
    }
  });

  // 3. Direct @username lookup
  std::string handle = query;
  if (handle.starts_with('@')) {
    handle = handle.substr(1);
  }
  if (!handle.empty() && !handle.contains(' ')) {
    pool.enqueue([&, handle_copy = handle] {
      const std::string req = std::format(R"({{"username": "{}"}})",
                                          escape_json_string(handle_copy));
      if (auto res = client->send_request("searchPublicChat", req, 0.5)) {
        if (auto id = res->get_int("id")) {
          std::scoped_lock lock(discovery_mutex);
          append_unique_ids(direct_username_ids, {*id});
        }
      }
    });
  }

  // 4. Joined chats title scan (fan-out getChat in parallel)
  pool.enqueue([&] {
    auto res_get = client->send_request("getChats", R"({"limit": 300})", 1.0);
    if (!res_get) {
      return;
    }
    for (const auto &v : res_get->get_array("chat_ids")) {
      if (auto id = v.as_int64()) {
        pool.enqueue([&, cid = *id] {
          const std::string info_req = std::format(R"({{"chat_id": {}}})", cid);
          if (auto info_res = client->send_request("getChat", info_req, 0.2)) {
            const std::string lower_title = grm::str::to_lower_ascii(
                info_res->get_string("title").value_or(""));
            if (lower_title.contains(lower_query) ||
                lower_title.contains(stem)) {
              std::scoped_lock lock(discovery_mutex);
              append_unique_ids(joined_ids, {cid});
            }
          }
        });
      }
    }
  });

  // 5. Public chats search across query variants
  const int variant_limit = static_cast<int>(std::min<size_t>(limit, 100));
  const std::vector<std::string> variants =
      expand_search_query_variants(query, variant_limit);
  const size_t max_variant_tasks = std::min<size_t>(variants.size(), 12);
  for (size_t vi = 0; vi < max_variant_tasks; ++vi) {
    pool.enqueue([&, var = variants[vi]] {
      const std::string req =
          search_detail::build_search_public_chats_request_for_test(
              var, type_filter_td);
      if (auto res = client->send_request("searchPublicChats", req, 0.35)) {
        std::vector<int64_t> ids;
        for (const auto &v : res->get_array("chat_ids")) {
          if (auto id = v.as_int64()) {
            ids.push_back(*id);
          }
        }
        std::scoped_lock lock(discovery_mutex);
        append_unique_ids(public_ids, ids);
      }
    });
  }

  // 6. Global message discovery & parallel @mention lookup
  pool.enqueue([&] {
    std::string next_offset;
    for (int p = 0; p < 3; ++p) {
      const std::string req =
          std::format(R"({{"query": "{}", "offset": "{}", "limit": 100}})",
                      escaped_query, escape_json_string(next_offset));
      auto res_msg = client->send_request("searchMessages", req, 1.5);
      if (!res_msg) {
        break;
      }
      auto msgs_arr = res_msg->get_array("messages");
      if (msgs_arr.empty()) {
        break;
      }
      std::vector<int64_t> page_chat_ids;
      std::vector<std::string> page_handles;
      for (const auto &m : msgs_arr) {
        if (auto cid = m.get_int("chat_id")) {
          page_chat_ids.push_back(*cid);
        }
        std::string text;
        if (auto content = m.get_object("content")) {
          if (auto text_obj = content->get_object("text")) {
            text = text_obj->get_string("text").value_or("");
          } else if (auto cap_obj = content->get_object("caption")) {
            text = cap_obj->get_string("text").value_or("");
          }
        }
        for (auto &h : extract_message_mentions(text)) {
          page_handles.push_back(std::move(h));
        }
      }
      {
        std::scoped_lock lock(discovery_mutex);
        append_unique_ids(msg_chat_ids, page_chat_ids);
      }
      for (const auto &h : page_handles) {
        bool should_lookup = false;
        {
          std::scoped_lock lock(discovery_mutex);
          should_lookup = resolved_handles.insert(h).second;
        }
        if (should_lookup) {
          pool.enqueue([&, h] {
            const std::string pub_req =
                std::format(R"({{"username": "{}"}})", escape_json_string(h));
            if (auto pub_res =
                    client->send_request("searchPublicChat", pub_req, 0.25)) {
              if (auto pid = pub_res->get_int("id")) {
                std::scoped_lock lock(discovery_mutex);
                append_unique_ids(mention_ids, {*pid});
              }
            }
          });
        }
      }
      next_offset = res_msg->get_string("next_offset").value_or("");
      if (next_offset.empty()) {
        break;
      }
    }
  });

  pool.wait_all();

  std::vector<int64_t> candidate_ids;
  append_unique_ids(candidate_ids, local_ids);
  append_unique_ids(candidate_ids, server_ids);
  append_unique_ids(candidate_ids, direct_username_ids);
  append_unique_ids(candidate_ids, joined_ids);
  append_unique_ids(candidate_ids, public_ids);
  append_unique_ids(candidate_ids, msg_chat_ids);
  append_unique_ids(candidate_ids, mention_ids);

  std::vector<std::optional<ClassifiedChat>> resolved(candidate_ids.size());
  for (size_t idx = 0; idx < candidate_ids.size(); ++idx) {
    pool.enqueue([&, idx] {
      const int64_t id = candidate_ids[idx];
      ensure_chat_loaded_fn(id);
      const std::string info_req = std::format(R"({{"chat_id": {}}})", id);
      auto info_res = client->send_request("getChat", info_req, 0.5);
      if (!info_res) {
        return;
      }
      ClassifiedChat classified = classify_chat_info(id, *info_res);
      const std::string lower_title =
          grm::str::to_lower_ascii(classified.item.title);
      const bool is_direct_username =
          std::ranges::find(direct_username_ids, id) !=
          direct_username_ids.end();
      if (is_direct_username || lower_title.contains(lower_query) ||
          lower_title.contains(stem)) {
        resolved[idx] = std::move(classified);
      }
    });
  }
  pool.wait_all();

  ResolvedChatItems result;
  for (auto &entry : resolved) {
    if (!entry) {
      continue;
    }
    if (entry->is_supergroup) {
      result.supergroups.push_back(std::move(entry->item));
    } else if (entry->is_channel) {
      result.channels.push_back(std::move(entry->item));
    } else {
      result.chats.push_back(std::move(entry->item));
    }
  }
  return result;
}

std::expected<int, std::string>
App::cmd_search_chats(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("search", "chats");
    return 0;
  }

  auto sargs_res = parse_search_args(args, 20);
  if (!sargs_res) {
    return fail(ExitCode::Usage, sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;

  auto chat_type_res = resolve_effective_chat_type_filter(sargs);
  if (!chat_type_res) {
    return fail(chat_type_res.error().code, chat_type_res.error().message);
  }
  if (sargs.query.empty()) {
    print_subcommand_help("search", "chats");
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const bool verbose = is_verbose_mode(options_, sargs.verbose);
  const size_t needed =
      static_cast<size_t>(sargs.offset) + static_cast<size_t>(sargs.limit);
  ResolvedChatItems res_items = resolve_chat_candidates(
      client_.get(), sargs.query, needed, *chat_type_res,
      [this](int64_t id) { ensure_chat_loaded(id); });

  std::vector<fmt::ChatItem> combined = res_items.chats;
  combined.insert(combined.end(), res_items.supergroups.begin(),
                  res_items.supergroups.end());
  combined.insert(combined.end(), res_items.channels.begin(),
                  res_items.channels.end());

  auto sliced = slice_results(combined, sargs);
  if (sargs.stream) {
    StreamEmitter emitter(true, resolve_stdout_format(options_), std::cout);
    for (const auto &c : sliced) {
      emitter.emit_chat("chats", c);
    }
    return 0;
  }

  fmt::Formatter::print_chats(sliced, options_.format, options_.color_mode,
                              std::cout, verbose, options_.pretty,
                              options_.fields);
  return 0;
}

std::expected<int, std::string>
App::cmd_search_supergroups(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("search", "supergroups");
    return 0;
  }

  auto sargs_res = parse_search_args(args, 20);
  if (!sargs_res) {
    return fail(ExitCode::Usage, sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;

  auto chat_type_res = resolve_effective_chat_type_filter(sargs);
  if (!chat_type_res) {
    return fail(chat_type_res.error().code, chat_type_res.error().message);
  }
  if (sargs.query.empty()) {
    print_subcommand_help("search", "supergroups");
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const bool verbose = is_verbose_mode(options_, sargs.verbose);
  const size_t needed =
      static_cast<size_t>(sargs.offset) + static_cast<size_t>(sargs.limit);
  ResolvedChatItems res_items = resolve_chat_candidates(
      client_.get(), sargs.query, needed, *chat_type_res,
      [this](int64_t id) { ensure_chat_loaded(id); });

  std::vector<fmt::ChatItem> supergroup_list = res_items.supergroups;
  supergroup_list.insert(supergroup_list.end(), res_items.channels.begin(),
                         res_items.channels.end());

  auto sliced = slice_results(supergroup_list, sargs);
  if (sargs.stream) {
    StreamEmitter emitter(true, resolve_stdout_format(options_), std::cout);
    for (const auto &c : sliced) {
      emitter.emit_chat("supergroups", c);
    }
    return 0;
  }

  fmt::Formatter::print_chats(sliced, options_.format, options_.color_mode,
                              std::cout, verbose, options_.pretty,
                              options_.fields);
  return 0;
}

std::expected<int, std::string>
App::cmd_search_msgs(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("search", "msgs");
    return 0;
  }

  auto sargs_res = parse_search_args(args, 20);
  if (!sargs_res) {
    return fail(ExitCode::Usage, sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;

  SearchMessageFilterSpec filter_spec;
  if (sargs.type_explicit) {
    auto resolved_filter = resolve_search_message_filter(sargs.type_filter);
    if (!resolved_filter) {
      return fail(resolved_filter.error().code,
                  resolved_filter.error().message);
    }
    filter_spec = *resolved_filter;
    if (filter_spec.chat_only && sargs.chat_id == 0) {
      return fail(ExitCode::Usage,
                  "Filter type '" + sargs.type_filter +
                      "' requires -c/--chat (unsupported in global search)");
    }
  }

  auto scope_res = validate_search_scope(sargs);
  if (!scope_res) {
    return fail(scope_res.error().code, scope_res.error().message);
  }

  if (sargs.query.empty() && !sargs.type_explicit &&
      sargs.since_timestamp == 0 && sargs.until_timestamp == 0) {
    print_subcommand_help("search", "msgs");
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const int64_t chat_id = sargs.chat_id;
  if (chat_id != 0) {
    ensure_chat_loaded(chat_id);
  }
  const size_t target_needed =
      static_cast<size_t>(sargs.offset) + static_cast<size_t>(sargs.limit);
  const bool verbose = is_verbose_mode(options_, sargs.verbose);
  const bool streaming = should_stream_search(options_, sargs);
  StreamEmitter emitter(streaming, resolve_stdout_format(options_), std::cout);
  DomainStreamCounter msg_counter;

  std::vector<fmt::MessageItem> all_messages;
  int64_t from_message_id = 0;
  std::string next_offset;
  bool first_page = true;

  while (target_needed > 0 && all_messages.size() < target_needed) {
    SearchMessagesQuery q;
    q.query = sargs.query;
    q.chat_id = chat_id;
    q.topic_id = sargs.topic_id;
    q.from_message_id = from_message_id;
    q.next_offset = next_offset;
    q.filter_td_type = filter_spec.td_type;
    q.chat_list_td_type = scope_res->chat_list_td_type;
    q.chat_type_td_type = scope_res->chat_type_td_type;
    q.since_timestamp = sargs.since_timestamp;
    q.until_timestamp = sargs.until_timestamp;
    q.limit = 100;

    const std::string req = build_search_msgs_request(q);
    auto call = client_->send_request(
        chat_id != 0 ? "searchChatMessages" : "searchMessages", req, 5.0);
    if (!call) {
      if (first_page) {
        return fail(ExitCode::TdError, call.error());
      }
      break;
    }
    first_page = false;

    auto msgs_arr = call->get_array("messages");
    if (msgs_arr.empty()) {
      break;
    }

    const int64_t prev_from_id = from_message_id;
    bool saw_in_or_above_since = (sargs.since_timestamp == 0);
    for (const auto &m : msgs_arr) {
      auto item = build_search_message_item(m, resolve_sender_name(m));
      if (item.id != 0) {
        from_message_id = item.id;
      }
      if (sargs.since_timestamp > 0 && item.date >= sargs.since_timestamp) {
        saw_in_or_above_since = true;
      }
      if (chat_id != 0) {
        if (sargs.since_timestamp > 0 && item.date < sargs.since_timestamp) {
          continue;
        }
        if (sargs.until_timestamp > 0 && item.date > sargs.until_timestamp) {
          continue;
        }
      }
      if (streaming &&
          msg_counter.take_slot(static_cast<size_t>(sargs.offset),
                                static_cast<size_t>(sargs.limit))) {
        emitter.emit_message("messages", item);
      }
      all_messages.push_back(std::move(item));
    }

    if (chat_id != 0) {
      if (from_message_id == prev_from_id || !saw_in_or_above_since) {
        break;
      }
    } else {
      next_offset = call->get_string("next_offset").value_or("");
      if (next_offset.empty()) {
        break;
      }
    }
  }

  if (streaming) {
    return 0;
  }

  auto result_messages = slice_results(all_messages, sargs);
  fmt::Formatter::print_messages(result_messages, options_.format,
                                 options_.color_mode, std::cout, verbose,
                                 options_.pretty, options_.fields);
  return 0;
}

std::expected<int, std::string>
App::cmd_search_users(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("search", "users");
    return 0;
  }

  auto sargs_res = parse_search_args(args, 20);
  if (!sargs_res) {
    return fail(ExitCode::Usage, sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;

  auto chat_type_res = resolve_effective_chat_type_filter(sargs);
  if (!chat_type_res) {
    return fail(chat_type_res.error().code, chat_type_res.error().message);
  }
  const std::string &td_chat_type = *chat_type_res;

  if (sargs.query.empty()) {
    print_subcommand_help("search", "users");
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const std::string &query = sargs.query;
  const size_t target_needed =
      static_cast<size_t>(sargs.offset) + static_cast<size_t>(sargs.limit);
  const size_t double_needed =
      (target_needed > std::numeric_limits<size_t>::max() / 2)
          ? target_needed
          : (target_needed * 2);
  const int td_user_limit =
      static_cast<int>(std::min<size_t>(double_needed, 100));
  const bool verbose = is_verbose_mode(options_, sargs.verbose);

  auto warm = client_->send_request("loadChats", R"({"limit": 500})", 0.5);
  (void)warm;

  const std::string escaped_query = escape_json_string(query);
  std::mutex ids_mutex;
  std::vector<int64_t> contact_ids;
  std::vector<int64_t> server_user_ids;
  std::vector<int64_t> handle_user_ids;
  std::vector<int64_t> public_user_ids;
  std::vector<int64_t> msg_sender_ids;
  std::vector<int64_t> member_user_ids;

  search_detail::BoundedSearchPool pool(search_detail::kMaxSearchWorkers);

  // 1. Contacts
  pool.enqueue([&] {
    const std::string req = std::format(R"({{"query": "{}", "limit": {}}})",
                                        escaped_query, td_user_limit);
    if (auto res = client_->send_request("searchContacts", req, 1.5)) {
      std::vector<int64_t> ids;
      for (const auto &v : res->get_array("user_ids")) {
        if (auto id = v.as_int64()) {
          ids.push_back(*id);
        }
      }
      std::scoped_lock lock(ids_mutex);
      append_unique_ids(contact_ids, ids);
    }
  });

  // 2. Server-side private chats / bots
  pool.enqueue([&] {
    const std::string req = search_detail::build_search_chats_request_for_test(
        query, td_user_limit, td_chat_type);
    if (auto res = client_->send_request("searchChatsOnServer", req, 1.5)) {
      for (const auto &v : res->get_array("chat_ids")) {
        if (auto cid = v.as_int64()) {
          pool.enqueue([&, chat_id = *cid] {
            const std::string info_req =
                std::format(R"({{"chat_id": {}}})", chat_id);
            if (auto info_res =
                    client_->send_request("getChat", info_req, 2.0)) {
              if (auto type_obj = info_res->get_object("type");
                  type_obj && type_obj->get_string("@type").value_or("") ==
                                  "chatTypePrivate") {
                if (auto uid = type_obj->get_int("user_id")) {
                  std::scoped_lock lock(ids_mutex);
                  append_unique_ids(server_user_ids, {*uid});
                }
              }
            }
          });
        }
      }
    }
  });

  // 3. Direct @username lookup
  std::string handle = query;
  if (handle.starts_with('@')) {
    handle = handle.substr(1);
  }
  if (!handle.empty() && !handle.contains(' ')) {
    pool.enqueue([&, handle_copy = handle] {
      const std::string req = std::format(R"({{"username": "{}"}})",
                                          escape_json_string(handle_copy));
      if (auto res = client_->send_request("searchPublicChat", req, 3.0)) {
        if (auto type_obj = res->get_object("type");
            type_obj &&
            type_obj->get_string("@type").value_or("") == "chatTypePrivate") {
          if (auto uid = type_obj->get_int("user_id")) {
            std::scoped_lock lock(ids_mutex);
            append_unique_ids(handle_user_ids, {*uid});
          }
        }
      }
    });
  }

  // 4. Public user directory variants
  const int variant_limit =
      static_cast<int>(std::min<size_t>(target_needed, 100));
  const std::vector<std::string> variants =
      expand_search_query_variants(query, variant_limit);
  const size_t max_variants = std::min<size_t>(variants.size(), 8);
  for (size_t vi = 0; vi < max_variants; ++vi) {
    pool.enqueue([&, var = variants[vi]] {
      const std::string req =
          search_detail::build_search_public_chats_request_for_test(
              var, td_chat_type);
      if (auto pub_res = client_->send_request("searchPublicChats", req, 1.0)) {
        for (const auto &v : pub_res->get_array("chat_ids")) {
          if (auto cid = v.as_int64()) {
            pool.enqueue([&, chat_id = *cid] {
              const std::string info_req =
                  std::format(R"({{"chat_id": {}}})", chat_id);
              if (auto info_res =
                      client_->send_request("getChat", info_req, 0.3)) {
                if (auto type_obj = info_res->get_object("type");
                    type_obj && type_obj->get_string("@type").value_or("") ==
                                    "chatTypePrivate") {
                  if (auto uid = type_obj->get_int("user_id")) {
                    std::scoped_lock lock(ids_mutex);
                    append_unique_ids(public_user_ids, {*uid});
                  }
                }
              }
            });
          }
        }
      }
    });
  }

  // 5. Global message sender discovery
  pool.enqueue([&] {
    const int msg_limit =
        static_cast<int>(std::clamp<size_t>(double_needed, 50, 100));
    const std::string req =
        std::format(R"({{"query": "{}", "offset": "", "limit": {}}})",
                    escaped_query, msg_limit);
    if (auto res_msg = client_->send_request("searchMessages", req, 2.0)) {
      std::vector<int64_t> ids;
      for (const auto &m : res_msg->get_array("messages")) {
        if (auto sender_obj = m.get_object("sender_id");
            sender_obj && sender_obj->get_string("@type").value_or("") ==
                              "messageSenderUser") {
          if (auto uid = sender_obj->get_int("user_id")) {
            ids.push_back(*uid);
          }
        }
      }
      std::scoped_lock lock(ids_mutex);
      append_unique_ids(msg_sender_ids, ids);
    }
  });

  // 6. Joined supergroup member search
  pool.enqueue([&] {
    auto res_chats =
        client_->send_request("getChats", R"({"limit": 100})", 0.5);
    if (!res_chats) {
      return;
    }
    const int mem_limit =
        static_cast<int>(std::min<size_t>(target_needed, 200));
    for (const auto &v : res_chats->get_array("chat_ids")) {
      if (auto cid = v.as_int64()) {
        pool.enqueue([&, chat_id = *cid] {
          const std::string info_req =
              std::format(R"({{"chat_id": {}}})", chat_id);
          auto info_res = client_->send_request("getChat", info_req, 0.1);
          if (!info_res) {
            return;
          }
          auto type_obj = info_res->get_object("type");
          if (!type_obj ||
              type_obj->get_string("@type").value_or("") !=
                  "chatTypeSupergroup" ||
              type_obj->get_bool("is_channel").value_or(false)) {
            return;
          }
          const std::string mem_req =
              std::format(R"({{"chat_id": {}, "query": "{}", "limit": {}}})",
                          chat_id, escaped_query, mem_limit);
          if (auto mem_res =
                  client_->send_request("searchChatMembers", mem_req, 0.2)) {
            std::vector<int64_t> ids;
            for (const auto &m : mem_res->get_array("members")) {
              if (auto member_id = m.get_object("member_id");
                  member_id && member_id->get_string("@type").value_or("") ==
                                   "messageSenderUser") {
                if (auto uid = member_id->get_int("user_id")) {
                  ids.push_back(*uid);
                }
              }
            }
            std::scoped_lock lock(ids_mutex);
            append_unique_ids(member_user_ids, ids);
          }
        });
      }
    }
  });

  pool.wait_all();

  std::vector<int64_t> candidate_user_ids;
  append_unique_ids(candidate_user_ids, contact_ids);
  append_unique_ids(candidate_user_ids, server_user_ids);
  append_unique_ids(candidate_user_ids, handle_user_ids);
  append_unique_ids(candidate_user_ids, public_user_ids);
  append_unique_ids(candidate_user_ids, msg_sender_ids);
  append_unique_ids(candidate_user_ids, member_user_ids);

  std::vector<fmt::UserItem> users;
  if (sargs.offset >= 0 &&
      candidate_user_ids.size() > static_cast<size_t>(sargs.offset)) {
    std::vector<int64_t> sliced_ids(candidate_user_ids.begin() + sargs.offset,
                                    candidate_user_ids.end());
    if (sargs.limit >= 0 &&
        sliced_ids.size() > static_cast<size_t>(sargs.limit)) {
      sliced_ids.resize(static_cast<size_t>(sargs.limit));
    }

    std::vector<std::optional<fmt::UserItem>> resolved(sliced_ids.size());
    for (size_t idx = 0; idx < sliced_ids.size(); ++idx) {
      pool.enqueue([&, idx] {
        const int64_t uid = sliced_ids[idx];
        const std::string info_req = std::format(R"({{"user_id": {}}})", uid);
        if (auto u = client_->send_request("getUser", info_req, 3.0)) {
          resolved[idx] = parse_user_item(uid, *u);
        }
      });
    }
    pool.wait_all();

    for (auto &u : resolved) {
      if (u) {
        users.push_back(std::move(*u));
      }
    }
  }

  if (sargs.stream) {
    StreamEmitter emitter(true, resolve_stdout_format(options_), std::cout);
    for (const auto &u : users) {
      emitter.emit_user(u);
    }
    return 0;
  }

  fmt::Formatter::print_users(users, options_.format, options_.color_mode,
                              std::cout, verbose, options_.pretty,
                              options_.fields);
  return 0;
}

std::expected<int, std::string>
App::cmd_search_channels(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("search", "channels");
    return 0;
  }

  auto sargs_res = parse_search_args(args, 20);
  if (!sargs_res) {
    return fail(ExitCode::Usage, sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;

  auto chat_type_res =
      resolve_effective_chat_type_filter(sargs, "searchChatTypeFilterChannel");
  if (!chat_type_res) {
    return fail(chat_type_res.error().code, chat_type_res.error().message);
  }
  if (sargs.query.empty()) {
    print_subcommand_help("search", "channels");
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const bool verbose = is_verbose_mode(options_, sargs.verbose);
  const size_t needed =
      static_cast<size_t>(sargs.offset) + static_cast<size_t>(sargs.limit);
  ResolvedChatItems res_items = resolve_chat_candidates(
      client_.get(), sargs.query, needed, *chat_type_res,
      [this](int64_t id) { ensure_chat_loaded(id); });

  auto sliced = slice_results(res_items.channels, sargs);
  if (sargs.stream) {
    StreamEmitter emitter(true, resolve_stdout_format(options_), std::cout);
    for (const auto &c : sliced) {
      emitter.emit_chat("channels", c);
    }
    return 0;
  }

  fmt::Formatter::print_chats(sliced, options_.format, options_.color_mode,
                              std::cout, verbose, options_.pretty,
                              options_.fields);
  return 0;
}

namespace {

std::vector<std::string> resolve_file_search_filters(std::string_view type) {
  if (type == "photo" || type == "image") {
    return {"searchMessagesFilterPhoto"};
  }
  if (type == "video") {
    return {"searchMessagesFilterVideo"};
  }
  if (type == "audio") {
    return {"searchMessagesFilterAudio"};
  }
  if (type == "voice") {
    return {"searchMessagesFilterVoiceNote"};
  }
  if (type == "video_note" || type == "video-note") {
    return {"searchMessagesFilterVideoNote"};
  }
  if (type == "animation" || type == "gif") {
    return {"searchMessagesFilterAnimation"};
  }
  if (type == "all") {
    return {
        "searchMessagesFilterDocument",  "searchMessagesFilterPhoto",
        "searchMessagesFilterVideo",     "searchMessagesFilterAudio",
        "searchMessagesFilterVoiceNote", "searchMessagesFilterVideoNote",
        "searchMessagesFilterAnimation",
    };
  }
  return {"searchMessagesFilterDocument"};
}

// Sort across all file filter streams newest-first, deduplicate by
// (chat_id, id), and apply offset/limit slicing.
std::vector<fmt::MessageItem>
merge_and_slice_file_results(std::vector<fmt::MessageItem> &all_files,
                             const SearchArgs &sargs) {
  std::ranges::sort(all_files,
                    [](const fmt::MessageItem &a, const fmt::MessageItem &b) {
                      if (a.date != b.date) {
                        return a.date > b.date;
                      }
                      if (a.id != b.id) {
                        return a.id > b.id;
                      }
                      return a.chat_id > b.chat_id;
                    });
  auto dup_range = std::ranges::unique(
      all_files, [](const fmt::MessageItem &a, const fmt::MessageItem &b) {
        return a.chat_id == b.chat_id && a.id == b.id;
      });
  all_files.erase(dup_range.begin(), dup_range.end());
  return slice_results(all_files, sargs);
}

} // namespace

std::expected<int, std::string>
App::cmd_search_files(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("search", "files");
    return 0;
  }

  auto sargs_res = parse_search_args(args, 20);
  if (!sargs_res) {
    return fail(ExitCode::Usage, sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;
  const std::string type = grm::str::to_lower_ascii(sargs.type_filter);
  if (!is_valid_search_file_type(type)) {
    return fail(ExitCode::Usage,
                "Invalid file type '" + sargs.type_filter +
                    "': expected doc, document, photo, image, video, audio, "
                    "voice, video_note, animation, gif, or all");
  }

  auto scope_res = validate_search_scope(sargs);
  if (!scope_res) {
    return fail(scope_res.error().code, scope_res.error().message);
  }

  if (sargs.query.empty()) {
    print_subcommand_help("search", "files");
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const int64_t chat_id = sargs.chat_id;
  if (chat_id != 0) {
    ensure_chat_loaded(chat_id);
  }
  const size_t target_needed =
      static_cast<size_t>(sargs.offset) + static_cast<size_t>(sargs.limit);
  const bool verbose = is_verbose_mode(options_, sargs.verbose);
  const std::vector<std::string> filter_types =
      resolve_file_search_filters(type);

  std::mutex files_mutex;
  std::vector<fmt::MessageItem> all_files;
  bool any_success = false;
  std::string last_error;

  std::vector<std::function<void()>> filter_tasks;
  filter_tasks.reserve(filter_types.size());
  for (const auto &ft : filter_types) {
    filter_tasks.emplace_back([&, ft] {
      int64_t from_message_id = 0;
      std::string next_offset;
      size_t filter_collected = 0;

      while (target_needed > 0 && filter_collected < target_needed) {
        SearchMessagesQuery q;
        q.query = sargs.query;
        q.chat_id = chat_id;
        q.topic_id = sargs.topic_id;
        q.from_message_id = from_message_id;
        q.next_offset = next_offset;
        q.filter_td_type = ft;
        q.chat_list_td_type = scope_res->chat_list_td_type;
        q.chat_type_td_type = scope_res->chat_type_td_type;
        q.since_timestamp = sargs.since_timestamp;
        q.until_timestamp = sargs.until_timestamp;
        q.limit = 100;

        const std::string file_req = build_search_msgs_request(q);
        auto file_res = client_->send_request(
            chat_id != 0 ? "searchChatMessages" : "searchMessages", file_req,
            5.0);
        if (!file_res) {
          std::scoped_lock lock(files_mutex);
          last_error = file_res.error();
          break;
        }
        {
          std::scoped_lock lock(files_mutex);
          any_success = true;
        }

        auto msgs_arr = file_res->get_array("messages");
        if (msgs_arr.empty()) {
          break;
        }

        const int64_t prev_from_id = from_message_id;
        bool saw_in_or_above_since = (sargs.since_timestamp == 0);
        std::vector<fmt::MessageItem> local_batch;
        for (const auto &m : msgs_arr) {
          auto item = build_search_message_item(m, resolve_sender_name(m),
                                                ft.substr(20));
          if (item.id != 0) {
            from_message_id = item.id;
          }
          if (sargs.since_timestamp > 0 && item.date >= sargs.since_timestamp) {
            saw_in_or_above_since = true;
          }
          if (chat_id != 0) {
            if (sargs.since_timestamp > 0 &&
                item.date < sargs.since_timestamp) {
              continue;
            }
            if (sargs.until_timestamp > 0 &&
                item.date > sargs.until_timestamp) {
              continue;
            }
          }
          item.has_attachment = true;
          local_batch.push_back(std::move(item));
          ++filter_collected;
        }

        if (!local_batch.empty()) {
          std::scoped_lock lock(files_mutex);
          all_files.insert(all_files.end(),
                           std::make_move_iterator(local_batch.begin()),
                           std::make_move_iterator(local_batch.end()));
        }

        if (chat_id != 0) {
          if (from_message_id == prev_from_id || !saw_in_or_above_since) {
            break;
          }
        } else {
          next_offset = file_res->get_string("next_offset").value_or("");
          if (next_offset.empty()) {
            break;
          }
        }
      }
    });
  }

  search_detail::run_bounded_tasks(filter_tasks,
                                   search_detail::kMaxSearchWorkers);

  if (!any_success && !last_error.empty()) {
    return fail(ExitCode::TdError, last_error);
  }

  auto result_files = merge_and_slice_file_results(all_files, sargs);
  if (sargs.stream) {
    StreamEmitter emitter(true, resolve_stdout_format(options_), std::cout);
    for (const auto &f : result_files) {
      emitter.emit_message("files", f);
    }
    return 0;
  }

  fmt::Formatter::print_messages(result_files, options_.format,
                                 options_.color_mode, std::cout, verbose,
                                 options_.pretty, options_.fields);
  return 0;
}

} // namespace grm
