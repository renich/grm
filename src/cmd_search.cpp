/// @file cmd_search.cpp
/// @brief Concurrent bounded-pool universal cross-domain search and progressive
/// streaming handlers (`[FUNC-014]`/`[TECH-008]`).
#include "grm/cmd_search.hpp"
#include "grm/app.hpp"
#include "grm/command_registry.hpp"
#include "grm/command_specs.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/list_options.hpp"
#include "grm/payloads.hpp"
#include "grm/string_utils.hpp"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <format>
#include <limits>
#include <ranges>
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

BoundedSearchPool::BoundedSearchPool(size_t requested_workers) {
  const size_t count =
      std::clamp<size_t>(requested_workers, 1, kMaxSearchWorkers);
  workers_.reserve(count);
  for (size_t i = 0; i < count; ++i) {
    workers_.emplace_back(
        [this](const std::stop_token &st) { worker_loop(st); });
  }
}

BoundedSearchPool::~BoundedSearchPool() { shutdown(); }

void BoundedSearchPool::enqueue(std::function<void()> task) {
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

void BoundedSearchPool::wait_all() {
  std::unique_lock lock(mutex_);
  done_cv_.wait(lock, [this] { return pending_tasks_ == 0; });
}

void BoundedSearchPool::shutdown() {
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

void BoundedSearchPool::worker_loop(const std::stop_token &st) {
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

StreamEmitter::StreamEmitter(bool enabled, fmt::OutputFormat resolved_fmt,
                             std::ostream &out)
    : enabled_(enabled), format_(resolved_fmt), out_(out) {}

StreamEmitter::~StreamEmitter() { finish(); }

bool StreamEmitter::is_json_mode() const noexcept {
  return format_ == fmt::OutputFormat::JsonL ||
         format_ == fmt::OutputFormat::Json;
}

size_t StreamEmitter::emitted_count() const {
  std::scoped_lock lock(mutex_);
  return emitted_count_;
}

void StreamEmitter::write_json_item_locked(std::string_view item_json) {
  if (format_ == fmt::OutputFormat::Json) {
    out_ << (emitted_count_ == 0 ? "[\n  " : ",\n  ") << item_json
         << std::flush;
  } else {
    out_ << item_json << '\n' << std::flush;
  }
}

void StreamEmitter::ensure_csv_header_locked() {
  if (!header_written_) {
    out_ << "domain,id,title,sender,date_iso,text\n";
    header_written_ = true;
  }
}

void StreamEmitter::ensure_markdown_header_locked() {
  if (!header_written_) {
    out_ << "| Domain | ID | Name/Sender | Detail |\n"
            "| :--- | :--- | :--- | :--- |\n";
    header_written_ = true;
  }
}

void StreamEmitter::emit_chat(std::string_view domain, const fmt::ChatItem &c) {
  if (!enabled_) {
    return;
  }
  std::scoped_lock lock(mutex_);
  if (is_json_mode()) {
    write_json_item_locked(std::format(
        R"({{"domain":"{}","item":{{"id":{},"type":"{}","title":"{}","unread_count":{},"last_message_date":{},"last_message_iso":"{}"}}}})",
        escape_json_string(domain), c.id,
        escape_json_string(fmt::humanize_chat_type(c.type)),
        escape_json_string(c.title), c.unread_count, c.last_message_date,
        escape_json_string(fmt::format_iso8601(c.last_message_date))));
  } else if (format_ == fmt::OutputFormat::Csv) {
    ensure_csv_header_locked();
    out_ << std::format(
                "{},{},{},{},{},\n", fmt::escape_csv_cell(domain), c.id,
                fmt::escape_csv_cell(c.title),
                fmt::escape_csv_cell(fmt::humanize_chat_type(c.type)),
                fmt::escape_csv_cell(fmt::format_iso8601(c.last_message_date)))
         << std::flush;
  } else if (format_ == fmt::OutputFormat::Markdown) {
    ensure_markdown_header_locked();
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

void StreamEmitter::emit_user(const fmt::UserItem &u) {
  if (!enabled_) {
    return;
  }
  std::scoped_lock lock(mutex_);
  const std::string fullname =
      u.first_name + (u.last_name.empty() ? "" : " " + u.last_name);
  if (is_json_mode()) {
    write_json_item_locked(std::format(
        R"({{"domain":"users","item":{{"id":{},"first_name":"{}","last_name":"{}","username":"{}","phone_number":"{}","status":"{}"}}}})",
        u.id, escape_json_string(u.first_name), escape_json_string(u.last_name),
        escape_json_string(u.username), escape_json_string(u.phone_number),
        escape_json_string(u.status)));
  } else if (format_ == fmt::OutputFormat::Csv) {
    ensure_csv_header_locked();
    out_ << std::format("users,{},{},{},,{}\n", u.id,
                        fmt::escape_csv_cell(fullname),
                        fmt::escape_csv_cell(u.username),
                        fmt::escape_csv_cell(u.status))
         << std::flush;
  } else if (format_ == fmt::OutputFormat::Markdown) {
    ensure_markdown_header_locked();
    out_ << std::format("| users | {} | {} | {} |\n", u.id,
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

void StreamEmitter::emit_message(std::string_view domain,
                                 const fmt::MessageItem &m) {
  if (!enabled_) {
    return;
  }
  std::scoped_lock lock(mutex_);
  if (is_json_mode()) {
    write_json_item_locked(std::format(
        R"({{"domain":"{}","item":{{"id":{},"chat_id":{},"topic_id":{},"date":{},"date_iso":"{}","sender":"{}","text":"{}","has_attachment":{},"attachment_type":"{}"}}}})",
        escape_json_string(domain), m.id, m.chat_id, m.topic_id, m.date,
        escape_json_string(fmt::format_iso8601(m.date)),
        escape_json_string(m.sender), escape_json_string(m.text),
        m.has_attachment ? "true" : "false",
        escape_json_string(m.attachment_type)));
  } else if (format_ == fmt::OutputFormat::Csv) {
    ensure_csv_header_locked();
    out_ << std::format("{},{},{},{},{},{}\n", fmt::escape_csv_cell(domain),
                        m.id, m.chat_id, fmt::escape_csv_cell(m.sender),
                        fmt::escape_csv_cell(fmt::format_iso8601(m.date)),
                        fmt::escape_csv_cell(m.text))
         << std::flush;
  } else if (format_ == fmt::OutputFormat::Markdown) {
    ensure_markdown_header_locked();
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

void StreamEmitter::finish() {
  if (!enabled_) {
    return;
  }
  std::scoped_lock lock(mutex_);
  if (finished_) {
    return;
  }
  finished_ = true;
  if (format_ == fmt::OutputFormat::Json) {
    out_ << (emitted_count_ == 0 ? "[]\n" : "\n]\n") << std::flush;
  }
}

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

std::expected<SearchMessageFilterSpec, std::string>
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
  return std::unexpected(
      "Invalid message filter type '" + std::string(raw) +
      "'. Valid: all, doc, photo, video, audio, voice, video_note, "
      "animation, poll, url, photo_and_video, voice_and_video_note, "
      "mention, unread_mention, unread_reaction, unread_poll_vote, "
      "failed_to_send, pinned");
}

template <typename T>
std::vector<T> slice_results(const std::vector<T> &items,
                             const ParsedSearchQuery &sargs) {
  std::vector<T> out;
  if (sargs.offset >= 0 && items.size() > static_cast<size_t>(sargs.offset)) {
    out.assign(items.begin() + sargs.offset, items.end());
    if (sargs.limit >= 0 && out.size() > static_cast<size_t>(sargs.limit)) {
      out.resize(static_cast<size_t>(sargs.limit));
    }
  }
  return out;
}

std::vector<fmt::MessageItem>
merge_and_slice_file_results(std::vector<fmt::MessageItem> &all_files,
                             const ParsedSearchQuery &sargs) {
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

} // namespace search_detail

namespace {

using SearchArgs = search_detail::ParsedSearchQuery;

struct CommandError {
  ExitCode code{ExitCode::Error};
  std::string message;
};

[[nodiscard]] std::string build_get_chat_payload(int64_t chat_id) {
  return std::format(R"({{"chat_id": {}}})", chat_id);
}

[[nodiscard]] std::string build_get_chats_payload(int32_t limit) {
  return std::format(R"({{"limit": {}}})", limit);
}

[[nodiscard]] std::string build_load_chats_payload(int32_t limit) {
  return std::format(R"({{"limit": {}}})", limit);
}

[[nodiscard]] std::string build_search_contacts_payload(std::string_view query,
                                                        int32_t limit) {
  return std::format(R"({{"query": "{}", "limit": {}}})",
                     escape_json_string(query), limit);
}

[[nodiscard]] std::string
build_search_public_chat_payload(std::string_view username) {
  return std::format(R"({{"username": "{}"}})", escape_json_string(username));
}

[[nodiscard]] std::string extract_user_username(const JsonValue &u) {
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

[[nodiscard]] bool is_valid_search_file_type(std::string_view type) {
  const std::string lower = grm::str::to_lower_ascii(type);
  return lower == "doc" || lower == "document" || lower == "photo" ||
         lower == "image" || lower == "video" || lower == "audio" ||
         lower == "voice" || lower == "video_note" || lower == "video-note" ||
         lower == "animation" || lower == "gif" || lower == "all";
}

[[nodiscard]] std::expected<std::string, CommandError>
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

[[nodiscard]] std::expected<std::string, CommandError>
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

[[nodiscard]] std::expected<std::string, CommandError>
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

[[nodiscard]] std::string
extract_msg_attachment_type(const JsonValue &content,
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

[[nodiscard]] fmt::MessageItem
build_search_message_item(const JsonValue &m, std::string sender,
                          std::string_view fallback_attach = "") {
  fmt::MessageItem item;
  item.id = m.get_int("id").value_or(0);
  item.chat_id = m.get_int("chat_id").value_or(0);
  item.topic_id = extract_message_topic_id(m);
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

[[nodiscard]] bool is_verbose_mode(const CliOptions &opts, bool flag_verbose) {
  return flag_verbose || opts.verbosity == log::VerbosityLevel::Verbose ||
         opts.verbosity == log::VerbosityLevel::Debug;
}

[[nodiscard]] fmt::OutputFormat resolve_stdout_format(const CliOptions &opts) {
  const bool is_tty = (isatty(STDOUT_FILENO) != 0);
  return fmt::resolve_format(opts.format, is_tty);
}

[[nodiscard]] bool should_stream_search(const CliOptions &opts,
                                        const SearchArgs &sargs) {
  return sargs.stream ||
         (resolve_stdout_format(opts) == fmt::OutputFormat::JsonL);
}

[[nodiscard]] bool is_value_taking_search_flag(std::string_view arg) noexcept {
  return arg == "-n" || arg == "--limit" || arg == "-o" || arg == "--offset" ||
         arg == "-c" || arg == "--chat" || arg == "--topic" || arg == "-t" ||
         arg == "--type" || arg == "-S" || arg == "--since" || arg == "-U" ||
         arg == "--until" || arg == "--chat-list" || arg == "--chat-type";
}

[[nodiscard]] bool is_search_subcommand_keyword(std::string_view tok) noexcept {
  return tok == "chats" || tok == "supergroups" || tok == "supergroup" ||
         tok == "groups" || tok == "channels" || tok == "channel" ||
         tok == "msgs" || tok == "messages" || tok == "users" ||
         tok == "contacts" || tok == "files";
}

// Match subcommand only against the FIRST non-flag positional token so queries
// or flag values like `grm search -t channel foo` or `grm search foo files`
// are not hijacked, while `grm search -n 5 files` works properly.
void extract_search_subcommand(const std::vector<std::string> &args,
                               std::string &out_sub,
                               std::vector<std::string> &out_sub_args) {
  std::optional<size_t> sub_idx;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (arg == "--") {
      break;
    }
    if (is_value_taking_search_flag(arg)) {
      ++i;
      continue;
    }
    if (arg.starts_with('-')) {
      continue;
    }
    if (is_search_subcommand_keyword(arg)) {
      sub_idx = i;
      out_sub = std::string(arg);
    }
    break;
  }

  out_sub_args.reserve(args.size());
  for (size_t i = 0; i < args.size(); ++i) {
    if (!sub_idx || i != *sub_idx) {
      out_sub_args.push_back(args[i]);
    }
  }
}

[[nodiscard]] std::expected<std::string_view, std::string>
consume_search_flag_val(const std::vector<std::string> &args, size_t &i,
                        std::string_view eq_pfx) {
  const std::string_view arg(args[i]);
  if (!eq_pfx.empty() && arg.starts_with(eq_pfx)) {
    return arg.substr(eq_pfx.size());
  }
  if (i + 1 >= args.size()) {
    return std::unexpected(std::format("Missing value for {}", arg));
  }
  return std::string_view(args[++i]);
}

[[nodiscard]] std::expected<bool, std::string>
parse_search_numeric_or_scope_flag(const std::vector<std::string> &args,
                                   size_t &i, SearchArgs &result) {
  const std::string_view arg(args[i]);
  auto match_eq_prefix = [&](std::string_view long_pfx,
                             std::string_view short_pfx) -> std::string_view {
    if (arg.starts_with(long_pfx)) {
      return long_pfx;
    }
    if (arg.starts_with(short_pfx)) {
      return short_pfx;
    }
    return {};
  };
  if (arg == "-n" || arg == "--limit" || arg.starts_with("--limit=") ||
      arg.starts_with("-n=")) {
    const std::string_view pfx = match_eq_prefix("--limit=", "-n=");
    auto v = consume_search_flag_val(args, i, pfx);
    if (!v) {
      return std::unexpected(v.error());
    }
    auto parsed = parse_int32(*v);
    if (!parsed || *parsed <= 0) {
      return std::unexpected("Invalid limit (must be > 0): " + std::string(*v));
    }
    result.limit = *parsed;
    return true;
  }
  if (arg == "-o" || arg == "--offset" || arg.starts_with("--offset=") ||
      arg.starts_with("-o=")) {
    const std::string_view pfx = match_eq_prefix("--offset=", "-o=");
    auto v = consume_search_flag_val(args, i, pfx);
    if (!v) {
      return std::unexpected(v.error());
    }
    auto parsed = parse_int32(*v);
    if (!parsed || *parsed < 0) {
      return std::unexpected("Invalid offset (must be >= 0): " +
                             std::string(*v));
    }
    result.offset = *parsed;
    return true;
  }
  if (arg == "-c" || arg == "--chat" || arg.starts_with("--chat=")) {
    auto v = consume_search_flag_val(args, i, "--chat=");
    if (!v) {
      return std::unexpected(v.error());
    }
    auto cid = parse_int64(*v);
    if (!cid) {
      return std::unexpected("Invalid chat ID: " + std::string(*v));
    }
    result.chat_id = *cid;
    return true;
  }
  if (arg == "--topic" || arg.starts_with("--topic=")) {
    auto v = consume_search_flag_val(args, i, "--topic=");
    if (!v) {
      return std::unexpected(v.error());
    }
    auto tid = parse_int64(*v);
    if (!tid || *tid <= 0) {
      return std::unexpected("Invalid topic ID: " + std::string(*v));
    }
    result.topic_id = *tid;
    return true;
  }
  return false;
}

[[nodiscard]] std::expected<bool, std::string>
parse_search_filter_flag(const std::vector<std::string> &args, size_t &i,
                         SearchArgs &result) {
  const std::string_view arg(args[i]);
  if (arg == "-t" || arg == "--type" || arg.starts_with("--type=")) {
    auto v = consume_search_flag_val(args, i, "--type=");
    if (!v) {
      return std::unexpected(v.error());
    }
    result.type_filter = std::string(*v);
    result.type_explicit = true;
    return true;
  }
  if (arg == "-S" || arg == "--since" || arg.starts_with("--since=")) {
    auto v = consume_search_flag_val(args, i, "--since=");
    if (!v) {
      return std::unexpected(v.error());
    }
    auto ts = App::parse_since_timestamp(*v);
    if (!ts) {
      return std::unexpected(ts.error());
    }
    result.since_timestamp = *ts;
    return true;
  }
  if (arg == "-U" || arg == "--until" || arg.starts_with("--until=")) {
    auto v = consume_search_flag_val(args, i, "--until=");
    if (!v) {
      return std::unexpected(v.error());
    }
    auto ts = App::parse_since_timestamp(*v);
    if (!ts) {
      return std::unexpected(ts.error());
    }
    result.until_timestamp = *ts;
    return true;
  }
  if (arg == "--chat-list" || arg.starts_with("--chat-list=")) {
    auto v = consume_search_flag_val(args, i, "--chat-list=");
    if (!v) {
      return std::unexpected(v.error());
    }
    auto cl = resolve_chat_list_type(*v);
    if (!cl) {
      return std::unexpected(cl.error().message);
    }
    result.chat_list = *cl;
    return true;
  }
  if (arg == "--chat-type" || arg.starts_with("--chat-type=")) {
    auto v = consume_search_flag_val(args, i, "--chat-type=");
    if (!v) {
      return std::unexpected(v.error());
    }
    result.raw_chat_type = std::string(*v);
    return true;
  }
  if (arg == "--stream") {
    result.stream = true;
    return true;
  }
  if (arg == "-v" || arg == "--verbose") {
    result.verbose = true;
    return true;
  }
  return false;
}

[[nodiscard]] std::expected<SearchArgs, std::string>
parse_search_args(const std::vector<std::string> &args,
                  int default_limit = 20) {
  SearchArgs result;
  result.limit = default_limit;
  bool end_of_options = false;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options) {
      auto h1 = parse_search_numeric_or_scope_flag(args, i, result);
      if (!h1) {
        return std::unexpected(h1.error());
      }
      if (*h1) {
        continue;
      }
      auto h2 = parse_search_filter_flag(args, i, result);
      if (!h2) {
        return std::unexpected(h2.error());
      }
      if (*h2) {
        continue;
      }
      if (arg.starts_with('-') && !parse_int64(arg).has_value()) {
        return std::unexpected("Unknown option: " + std::string(arg));
      }
    }
    if (result.query.empty()) {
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

[[nodiscard]] std::expected<SearchScopeValidation, CommandError>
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

[[nodiscard]] std::string
build_search_msgs_request(const SearchMessagesQuery &q) {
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

[[nodiscard]] ClassifiedChat classify_chat_info(int64_t id,
                                                const JsonValue &info_res) {
  ClassifiedChat classified;
  classified.item.id = id;
  classified.item.title =
      info_res.get_string("title").value_or("Chat " + std::to_string(id));

  if (auto type_obj = info_res.get_object("type")) {
    const std::string t = type_obj->get_string("@type").value_or("chat");
    if (t == "chatTypeSupergroup") {
      if (!type_obj->get_bool("is_channel").value_or(false)) {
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

[[nodiscard]] fmt::UserItem parse_user_item(int64_t uid, const JsonValue &u) {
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

void append_unique_ids(std::vector<int64_t> &dest,
                       const std::vector<int64_t> &src) {
  for (int64_t id : src) {
    if (std::ranges::find(dest, id) == dest.end()) {
      dest.push_back(id);
    }
  }
}

[[nodiscard]] std::vector<std::string>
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
    for (const char *sfx : {"_", "bot", "hub", "link", "club", "hd"}) {
      variants.push_back(lower + sfx);
    }
    for (char c = 'a'; c <= 'z'; ++c) {
      variants.push_back(lower + c);
      if (variants.size() >= static_cast<size_t>(std::min(limit, 35))) {
        break;
      }
    }
  }
  return variants;
}

[[nodiscard]] std::vector<std::string>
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

struct GlobalMessagePageQuery {
  std::string_view query;
  std::string_view filter_td_type;
  size_t target_count{0};
};

void paginate_global_messages(
    TdClient *client, const GlobalMessagePageQuery &page_q,
    const std::function<void(const JsonValue &)> &on_message) {
  std::string next_offset;
  size_t seen = 0;
  for (int page = 0; page < 20 && seen < page_q.target_count; ++page) {
    SearchMessagesQuery q;
    q.query = std::string(page_q.query);
    q.next_offset = next_offset;
    q.filter_td_type = std::string(page_q.filter_td_type);
    q.limit = 100;
    auto res = client->send_request("searchMessages",
                                    build_search_msgs_request(q), 5.0);
    if (!res) {
      break;
    }
    auto msgs = res->get_array("messages");
    if (msgs.empty()) {
      break;
    }
    for (const auto &m : msgs) {
      on_message(m);
      if (++seen >= page_q.target_count) {
        break;
      }
    }
    next_offset = res->get_string("next_offset").value_or("");
    if (next_offset.empty()) {
      break;
    }
  }
}

struct UnifiedSearchContext {
  TdClient *client{nullptr};
  std::string query;
  std::string td_chat_type;
  size_t offset{0};
  size_t limit{20};
  bool streaming{false};
  search_detail::StreamEmitter &emitter;
  fmt::SearchSummary &summary;
  StreamWindowCounters &counters;
  search_detail::BoundedSearchPool &pool;
  std::function<void(int64_t)> ensure_loaded;
  std::function<std::string(const JsonValue &)> resolve_sender;
  std::mutex seen_mutex;
  std::unordered_set<int64_t> seen_chat_ids;
  std::unordered_set<int64_t> seen_user_ids;
};

void resolve_unified_chat_id(UnifiedSearchContext &ctx, int64_t cid) {
  ctx.ensure_loaded(cid);
  auto info_res =
      ctx.client->send_request("getChat", build_get_chat_payload(cid), 3.0);
  if (!info_res) {
    return;
  }
  ClassifiedChat classified = classify_chat_info(cid, *info_res);
  if (ctx.streaming) {
    bool should_emit = false;
    {
      std::scoped_lock lock(ctx.counters.mutex);
      should_emit =
          classified.is_supergroup
              ? ctx.counters.supergroups.take_slot(ctx.offset, ctx.limit)
              : ctx.counters.chats.take_slot(ctx.offset, ctx.limit);
    }
    if (should_emit) {
      ctx.emitter.emit_chat(classified.is_supergroup ? "supergroups" : "chats",
                            classified.item);
    }
    return;
  }
  std::scoped_lock lock(ctx.counters.mutex);
  if (classified.is_supergroup) {
    ctx.summary.supergroups.push_back(std::move(classified.item));
  } else {
    ctx.summary.chats.push_back(std::move(classified.item));
  }
}

void dispatch_unified_chat_ids(UnifiedSearchContext &ctx,
                               const JsonValue &chat_res) {
  for (const auto &id_val : chat_res.get_array("chat_ids")) {
    auto cid = id_val.as_int64();
    if (!cid) {
      continue;
    }
    bool is_new = false;
    {
      std::scoped_lock lock(ctx.seen_mutex);
      is_new = ctx.seen_chat_ids.insert(*cid).second;
    }
    if (is_new) {
      ctx.pool.enqueue([&ctx, id = *cid] { resolve_unified_chat_id(ctx, id); });
    }
  }
}

void enqueue_unified_user_search(UnifiedSearchContext &ctx, int contact_limit) {
  ctx.pool.enqueue([&ctx, contact_limit] {
    auto user_res = ctx.client->send_request(
        "searchContacts",
        build_search_contacts_payload(ctx.query, contact_limit), 5.0);
    if (!user_res) {
      return;
    }
    for (const auto &val : user_res->get_array("user_ids")) {
      auto uid = val.as_int64();
      if (!uid) {
        continue;
      }
      bool is_new = false;
      {
        std::scoped_lock lock(ctx.seen_mutex);
        is_new = ctx.seen_user_ids.insert(*uid).second;
      }
      if (!is_new) {
        continue;
      }
      ctx.pool.enqueue([&ctx, id = *uid] {
        auto u = ctx.client->send_request(
            "getUser", payloads::build_get_user_payload(id), 3.0);
        if (!u) {
          return;
        }
        fmt::UserItem item = parse_user_item(id, *u);
        if (ctx.streaming) {
          bool should_emit = false;
          {
            std::scoped_lock lock(ctx.counters.mutex);
            should_emit = ctx.counters.users.take_slot(ctx.offset, ctx.limit);
          }
          if (should_emit) {
            ctx.emitter.emit_user(item);
          }
        } else {
          std::scoped_lock lock(ctx.counters.mutex);
          ctx.summary.users.push_back(std::move(item));
        }
      });
    }
  });
}

struct UnifiedMsgDomainSpec {
  std::string_view filter_td_type;
  std::string_view domain;
  std::string_view fallback_attach;
};

void enqueue_unified_message_search(UnifiedSearchContext &ctx,
                                    const UnifiedMsgDomainSpec &spec) {
  ctx.pool.enqueue([&ctx, ftd = std::string(spec.filter_td_type),
                    dom = std::string(spec.domain),
                    fb = std::string(spec.fallback_attach)] {
    const size_t needed = ctx.offset + ctx.limit;
    paginate_global_messages(
        ctx.client, {ctx.query, ftd, needed}, [&](const JsonValue &m) {
          fmt::MessageItem item =
              build_search_message_item(m, ctx.resolve_sender(m), fb);
          if (!fb.empty()) {
            item.has_attachment = true;
          }
          if (ctx.streaming) {
            bool should_emit = false;
            {
              std::scoped_lock lock(ctx.counters.mutex);
              DomainStreamCounter &ctr =
                  (dom == "files") ? ctx.counters.files : ctx.counters.messages;
              should_emit = ctr.take_slot(ctx.offset, ctx.limit);
            }
            if (should_emit) {
              ctx.emitter.emit_message(dom, item);
            }
          } else {
            std::scoped_lock lock(ctx.counters.mutex);
            if (dom == "files") {
              ctx.summary.files.push_back(std::move(item));
            } else {
              ctx.summary.messages.push_back(std::move(item));
            }
          }
        });
  });
}

void enqueue_unified_search_tasks(UnifiedSearchContext &ctx) {
  const size_t needed = ctx.offset + ctx.limit;
  const int chat_fetch_limit =
      static_cast<int>(std::clamp<size_t>(needed * 2, 10, 1000));

  ctx.pool.enqueue([&ctx, chat_fetch_limit] {
    const std::string req = search_detail::build_search_chats_request_for_test(
        ctx.query, chat_fetch_limit, ctx.td_chat_type);
    if (auto res = ctx.client->send_request("searchChats", req, 5.0)) {
      dispatch_unified_chat_ids(ctx, *res);
    }
  });
  ctx.pool.enqueue([&ctx, chat_fetch_limit] {
    const std::string req = search_detail::build_search_chats_request_for_test(
        ctx.query, chat_fetch_limit, ctx.td_chat_type);
    if (auto res = ctx.client->send_request("searchChatsOnServer", req, 5.0)) {
      dispatch_unified_chat_ids(ctx, *res);
    }
  });
  ctx.pool.enqueue([&ctx] {
    const std::string req =
        search_detail::build_search_public_chats_request_for_test(
            ctx.query, ctx.td_chat_type);
    if (auto res = ctx.client->send_request("searchPublicChats", req, 5.0)) {
      dispatch_unified_chat_ids(ctx, *res);
    }
  });

  enqueue_unified_user_search(ctx, chat_fetch_limit);
  enqueue_unified_message_search(ctx, {"", "messages", ""});
  enqueue_unified_message_search(
      ctx, {"searchMessagesFilterDocument", "files", "Document"});
}

struct ChatDiscoveryState {
  std::mutex mutex;
  std::vector<int64_t> trusted_ids;
  std::vector<int64_t> title_filtered_ids;
  std::unordered_set<std::string> resolved_handles;
};

void collect_chat_ids_from_array(const JsonValue &res,
                                 std::vector<int64_t> &target,
                                 std::mutex &mtx) {
  std::vector<int64_t> ids;
  for (const auto &v : res.get_array("chat_ids")) {
    if (auto id = v.as_int64()) {
      ids.push_back(*id);
    }
  }
  std::scoped_lock lock(mtx);
  append_unique_ids(target, ids);
}

void enqueue_joined_chat_title_scan(TdClient *client,
                                    search_detail::BoundedSearchPool &pool,
                                    ChatDiscoveryState &state,
                                    const std::string &lower_query,
                                    const std::string &stem) {
  pool.enqueue([client, &pool, &state, lower_query, stem] {
    auto res_get =
        client->send_request("getChats", build_get_chats_payload(300), 1.0);
    if (!res_get) {
      return;
    }
    for (const auto &v : res_get->get_array("chat_ids")) {
      auto cid_opt = v.as_int64();
      if (!cid_opt) {
        continue;
      }
      pool.enqueue([client, &state, lower_query, stem, cid = *cid_opt] {
        auto info_res =
            client->send_request("getChat", build_get_chat_payload(cid), 0.2);
        if (!info_res) {
          return;
        }
        const std::string lower_title = grm::str::to_lower_ascii(
            info_res->get_string("title").value_or(""));
        if (lower_title.contains(lower_query) || lower_title.contains(stem)) {
          std::scoped_lock lock(state.mutex);
          append_unique_ids(state.trusted_ids, {cid});
        }
      });
    }
  });
}

void enqueue_message_mention_discovery(TdClient *client,
                                       search_detail::BoundedSearchPool &pool,
                                       ChatDiscoveryState &state,
                                       const std::string &query) {
  pool.enqueue([client, &pool, &state, query] {
    std::string next_offset;
    for (int p = 0; p < 3; ++p) {
      SearchMessagesQuery q;
      q.query = query;
      q.next_offset = next_offset;
      q.limit = 100;
      auto res_msg = client->send_request("searchMessages",
                                          build_search_msgs_request(q), 1.5);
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
        std::scoped_lock lock(state.mutex);
        append_unique_ids(state.title_filtered_ids, page_chat_ids);
      }
      for (const auto &h : page_handles) {
        bool should_lookup = false;
        {
          std::scoped_lock lock(state.mutex);
          should_lookup = state.resolved_handles.insert(h).second;
        }
        if (should_lookup) {
          pool.enqueue([client, &state, h] {
            if (auto pub = client->send_request(
                    "searchPublicChat", build_search_public_chat_payload(h),
                    0.25)) {
              if (auto pid = pub->get_int("id")) {
                std::scoped_lock lock(state.mutex);
                append_unique_ids(state.title_filtered_ids, {*pid});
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
}

struct ResolvedChatItems {
  std::vector<fmt::ChatItem> chats;
  std::vector<fmt::ChatItem> supergroups;
  std::vector<fmt::ChatItem> channels;
};

[[nodiscard]] ResolvedChatItems resolve_chat_candidates(
    TdClient *client, const std::string &query, size_t limit,
    std::string_view type_filter_td,
    const std::function<void(int64_t)> &ensure_chat_loaded_fn,
    const std::function<void(const ClassifiedChat &)> &on_resolved = {}) {
  if (auto lc =
          client->send_request("loadChats", build_load_chats_payload(500), 1.0);
      !lc) {
    grm::log::debug("loadChats warmup skipped: " + lc.error());
  }

  const size_t candidate_cap =
      (limit > std::numeric_limits<size_t>::max() / 3) ? limit : (limit * 3);
  const int td_chat_limit =
      static_cast<int>(std::clamp<size_t>(candidate_cap, 20, 1000));

  const std::string lower_query = grm::str::to_lower_ascii(
      query.starts_with('@') ? std::string_view(query).substr(1)
                             : std::string_view(query));
  std::string stem = lower_query;
  if (stem.ends_with('s') && stem.length() > 3) {
    stem = stem.substr(0, stem.length() - 1);
  }

  ChatDiscoveryState state;
  search_detail::BoundedSearchPool pool(search_detail::kMaxSearchWorkers);

  pool.enqueue([&] {
    const std::string req = search_detail::build_search_chats_request_for_test(
        query, td_chat_limit, type_filter_td);
    if (auto res = client->send_request("searchChats", req, 2.0)) {
      collect_chat_ids_from_array(*res, state.trusted_ids, state.mutex);
    }
  });
  pool.enqueue([&] {
    const std::string req = search_detail::build_search_chats_request_for_test(
        query, td_chat_limit, type_filter_td);
    if (auto res = client->send_request("searchChatsOnServer", req, 2.0)) {
      collect_chat_ids_from_array(*res, state.trusted_ids, state.mutex);
    }
  });

  const std::string handle = query.starts_with('@') ? query.substr(1) : query;
  if (!handle.empty() && !handle.contains(' ')) {
    pool.enqueue([&, handle] {
      if (auto res = client->send_request(
              "searchPublicChat", build_search_public_chat_payload(handle),
              0.5)) {
        if (auto id = res->get_int("id")) {
          std::scoped_lock lock(state.mutex);
          append_unique_ids(state.trusted_ids, {*id});
        }
      }
    });
  }

  enqueue_joined_chat_title_scan(client, pool, state, lower_query, stem);

  const int variant_limit = static_cast<int>(std::min<size_t>(limit, 100));
  const std::vector<std::string> variants =
      expand_search_query_variants(query, variant_limit);
  const size_t max_variants = std::min<size_t>(variants.size(), 12);
  for (size_t vi = 0; vi < max_variants; ++vi) {
    pool.enqueue([&, vi, var = variants[vi]] {
      const std::string req =
          search_detail::build_search_public_chats_request_for_test(
              var, type_filter_td);
      if (auto res = client->send_request("searchPublicChats", req, 0.35)) {
        // Variant 0 is the exact query: TDLib matches title or @username.
        auto &dest = (vi == 0) ? state.trusted_ids : state.title_filtered_ids;
        collect_chat_ids_from_array(*res, dest, state.mutex);
      }
    });
  }

  enqueue_message_mention_discovery(client, pool, state, query);
  pool.wait_all();

  std::vector<int64_t> candidate_ids = state.trusted_ids;
  append_unique_ids(candidate_ids, state.title_filtered_ids);
  const std::unordered_set<int64_t> trusted_set(state.trusted_ids.begin(),
                                                state.trusted_ids.end());

  std::vector<std::optional<ClassifiedChat>> resolved(candidate_ids.size());
  for (size_t idx = 0; idx < candidate_ids.size(); ++idx) {
    pool.enqueue([&, idx] {
      const int64_t id = candidate_ids[idx];
      ensure_chat_loaded_fn(id);
      auto info_res =
          client->send_request("getChat", build_get_chat_payload(id), 0.5);
      if (!info_res) {
        return;
      }
      ClassifiedChat classified = classify_chat_info(id, *info_res);
      const std::string lower_title =
          grm::str::to_lower_ascii(classified.item.title);
      const bool trusted = trusted_set.contains(id);
      if (trusted || lower_title.contains(lower_query) ||
          lower_title.contains(stem)) {
        if (on_resolved) {
          on_resolved(classified);
        }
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

enum class ChatDomainKind : std::uint8_t { Chats, Supergroups, Channels };

struct ChatDomainDescriptor {
  ChatDomainKind kind{ChatDomainKind::Chats};
  std::string_view subcmd_name;
  std::string_view default_td_type;
};

[[nodiscard]] std::expected<int, std::string> run_chat_domain_search(
    TdClient *client, const CliOptions &options,
    const std::vector<std::string> &args, const ChatDomainDescriptor &desc,
    const std::function<void(int64_t)> &ensure_loaded, ExitCode &out_code) {
  auto sargs_res = parse_search_args(args, 20);
  if (!sargs_res) {
    out_code = ExitCode::Usage;
    return std::unexpected(sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;

  auto chat_type_res =
      resolve_effective_chat_type_filter(sargs, desc.default_td_type);
  if (!chat_type_res) {
    out_code = chat_type_res.error().code;
    return std::unexpected(chat_type_res.error().message);
  }
  if (sargs.query.empty()) {
    App::print_subcommand_help("search", std::string(desc.subcmd_name),
                               options.format);
    return 0;
  }
  if (client == nullptr) {
    out_code = ExitCode::Auth;
    return std::unexpected("TDLib client not authenticated");
  }

  const bool verbose = is_verbose_mode(options, sargs.verbose);
  const auto offset = static_cast<size_t>(sargs.offset);
  const auto limit = static_cast<size_t>(sargs.limit);
  const size_t needed = offset + limit;
  const bool streaming = should_stream_search(options, sargs);

  search_detail::StreamEmitter emitter(
      streaming, resolve_stdout_format(options), std::cout);
  std::mutex stream_mutex;
  DomainStreamCounter counter;

  auto on_resolved = [&](const ClassifiedChat &c) {
    if (!streaming) {
      return;
    }
    const bool matches =
        (desc.kind == ChatDomainKind::Chats) ||
        (desc.kind == ChatDomainKind::Supergroups &&
         (c.is_supergroup || c.is_channel)) ||
        (desc.kind == ChatDomainKind::Channels && c.is_channel);
    if (!matches) {
      return;
    }
    bool should_emit = false;
    {
      std::scoped_lock lock(stream_mutex);
      should_emit = counter.take_slot(offset, limit);
    }
    if (should_emit) {
      emitter.emit_chat(desc.subcmd_name, c.item);
    }
  };

  ResolvedChatItems res_items = resolve_chat_candidates(
      client, sargs.query, needed, *chat_type_res, ensure_loaded, on_resolved);

  if (streaming) {
    emitter.finish();
    return 0;
  }

  std::vector<fmt::ChatItem> list;
  if (desc.kind == ChatDomainKind::Chats) {
    list = std::move(res_items.chats);
    list.insert(list.end(),
                std::make_move_iterator(res_items.supergroups.begin()),
                std::make_move_iterator(res_items.supergroups.end()));
    list.insert(list.end(), std::make_move_iterator(res_items.channels.begin()),
                std::make_move_iterator(res_items.channels.end()));
  } else if (desc.kind == ChatDomainKind::Supergroups) {
    list = std::move(res_items.supergroups);
    list.insert(list.end(), std::make_move_iterator(res_items.channels.begin()),
                std::make_move_iterator(res_items.channels.end()));
  } else {
    list = std::move(res_items.channels);
  }

  auto sliced = search_detail::slice_results(list, sargs);
  fmt::Formatter::print_chats(sliced, options.format, options.color_mode,
                              std::cout, verbose, options.pretty,
                              options.fields);
  return 0;
}

struct UserDiscoveryState {
  std::mutex mutex;
  std::vector<int64_t> contact_ids;
  std::vector<int64_t> server_user_ids;
  std::vector<int64_t> handle_user_ids;
  std::vector<int64_t> public_user_ids;
  std::vector<int64_t> msg_sender_ids;
  std::vector<int64_t> member_user_ids;
};

void enqueue_private_chat_user_extract(TdClient *client,
                                       search_detail::BoundedSearchPool &pool,
                                       UserDiscoveryState &state,
                                       std::vector<int64_t> &dest,
                                       int64_t chat_id, double timeout_s) {
  pool.enqueue([client, &state, &dest, chat_id, timeout_s] {
    auto info_res = client->send_request(
        "getChat", build_get_chat_payload(chat_id), timeout_s);
    if (!info_res) {
      return;
    }
    auto type_obj = info_res->get_object("type");
    if (!type_obj ||
        type_obj->get_string("@type").value_or("") != "chatTypePrivate") {
      return;
    }
    if (auto uid = type_obj->get_int("user_id")) {
      std::scoped_lock lock(state.mutex);
      append_unique_ids(dest, {*uid});
    }
  });
}

void enqueue_supergroup_member_user_scan(TdClient *client,
                                         search_detail::BoundedSearchPool &pool,
                                         UserDiscoveryState &state,
                                         const std::string &query,
                                         int mem_limit) {
  pool.enqueue([client, &pool, &state, query, mem_limit] {
    auto res_chats =
        client->send_request("getChats", build_get_chats_payload(100), 0.5);
    if (!res_chats) {
      return;
    }
    for (const auto &v : res_chats->get_array("chat_ids")) {
      auto cid_opt = v.as_int64();
      if (!cid_opt) {
        continue;
      }
      pool.enqueue([client, &state, query, mem_limit, cid = *cid_opt] {
        auto info_res =
            client->send_request("getChat", build_get_chat_payload(cid), 0.1);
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
            payloads::build_search_chat_members_payload({
                .chat_id = cid,
                .query = query,
                .limit = mem_limit,
                .filter = payloads::ChatMemberFilterKind::All,
            });
        auto mem_res = client->send_request("searchChatMembers", mem_req, 0.2);
        if (!mem_res) {
          return;
        }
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
        std::scoped_lock lock(state.mutex);
        append_unique_ids(state.member_user_ids, ids);
      });
    }
  });
}

[[nodiscard]] std::vector<int64_t>
discover_user_candidate_ids(TdClient *client, const std::string &query,
                            std::string_view td_chat_type, size_t needed) {
  const size_t double_needed =
      (needed > std::numeric_limits<size_t>::max() / 2) ? needed : (needed * 2);
  const int td_user_limit =
      static_cast<int>(std::clamp<size_t>(double_needed, 20, 1000));
  const int mem_limit = static_cast<int>(std::min<size_t>(needed, 200));

  if (auto lc =
          client->send_request("loadChats", build_load_chats_payload(500), 0.5);
      !lc) {
    grm::log::debug("loadChats warmup skipped: " + lc.error());
  }

  UserDiscoveryState state;
  search_detail::BoundedSearchPool pool(search_detail::kMaxSearchWorkers);

  pool.enqueue([&] {
    if (auto res = client->send_request(
            "searchContacts",
            build_search_contacts_payload(query, td_user_limit), 1.5)) {
      std::vector<int64_t> ids;
      for (const auto &v : res->get_array("user_ids")) {
        if (auto id = v.as_int64()) {
          ids.push_back(*id);
        }
      }
      std::scoped_lock lock(state.mutex);
      append_unique_ids(state.contact_ids, ids);
    }
  });

  pool.enqueue([&] {
    const std::string req = search_detail::build_search_chats_request_for_test(
        query, td_user_limit, td_chat_type);
    if (auto res = client->send_request("searchChatsOnServer", req, 1.5)) {
      for (const auto &v : res->get_array("chat_ids")) {
        if (auto cid = v.as_int64()) {
          enqueue_private_chat_user_extract(client, pool, state,
                                            state.server_user_ids, *cid, 2.0);
        }
      }
    }
  });

  const std::string handle = query.starts_with('@') ? query.substr(1) : query;
  if (!handle.empty() && !handle.contains(' ')) {
    pool.enqueue([&, handle] {
      if (auto res = client->send_request(
              "searchPublicChat", build_search_public_chat_payload(handle),
              3.0)) {
        if (auto type_obj = res->get_object("type");
            type_obj &&
            type_obj->get_string("@type").value_or("") == "chatTypePrivate") {
          if (auto uid = type_obj->get_int("user_id")) {
            std::scoped_lock lock(state.mutex);
            append_unique_ids(state.handle_user_ids, {*uid});
          }
        }
      }
    });
  }

  const int variant_limit = static_cast<int>(std::min<size_t>(needed, 100));
  const std::vector<std::string> variants =
      expand_search_query_variants(query, variant_limit);
  const size_t max_variants = std::min<size_t>(variants.size(), 8);
  for (size_t vi = 0; vi < max_variants; ++vi) {
    pool.enqueue([&, var = variants[vi]] {
      const std::string req =
          search_detail::build_search_public_chats_request_for_test(
              var, td_chat_type);
      if (auto pub_res = client->send_request("searchPublicChats", req, 1.0)) {
        for (const auto &v : pub_res->get_array("chat_ids")) {
          if (auto cid = v.as_int64()) {
            enqueue_private_chat_user_extract(client, pool, state,
                                              state.public_user_ids, *cid, 0.3);
          }
        }
      }
    });
  }

  pool.enqueue([&] {
    std::vector<int64_t> ids;
    paginate_global_messages(
        client, {query, "", std::max<size_t>(double_needed, 50)},
        [&ids](const JsonValue &m) {
          if (auto sender_obj = m.get_object("sender_id");
              sender_obj && sender_obj->get_string("@type").value_or("") ==
                                "messageSenderUser") {
            if (auto uid = sender_obj->get_int("user_id")) {
              ids.push_back(*uid);
            }
          }
        });
    std::scoped_lock lock(state.mutex);
    append_unique_ids(state.msg_sender_ids, ids);
  });

  enqueue_supergroup_member_user_scan(client, pool, state, query, mem_limit);
  pool.wait_all();

  std::vector<int64_t> combined;
  append_unique_ids(combined, state.contact_ids);
  append_unique_ids(combined, state.server_user_ids);
  append_unique_ids(combined, state.handle_user_ids);
  append_unique_ids(combined, state.public_user_ids);
  append_unique_ids(combined, state.msg_sender_ids);
  append_unique_ids(combined, state.member_user_ids);
  return combined;
}

[[nodiscard]] std::vector<std::string>
resolve_file_search_filters(std::string_view type) {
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

void collect_file_filter_pages(
    TdClient *client, const SearchArgs &sargs,
    const SearchScopeValidation &scope, std::string_view ft,
    const std::function<std::string(const JsonValue &)> &resolve_sender,
    std::mutex &files_mutex, std::vector<fmt::MessageItem> &all_files,
    bool &any_success, std::string &last_error) {
  const size_t target_needed =
      static_cast<size_t>(sargs.offset) + static_cast<size_t>(sargs.limit);
  int64_t from_message_id = 0;
  std::string next_offset;
  size_t filter_collected = 0;

  while (target_needed > 0 && filter_collected < target_needed) {
    SearchMessagesQuery q;
    q.query = sargs.query;
    q.chat_id = sargs.chat_id;
    q.topic_id = sargs.topic_id;
    q.from_message_id = from_message_id;
    q.next_offset = next_offset;
    q.filter_td_type = std::string(ft);
    q.chat_list_td_type = scope.chat_list_td_type;
    q.chat_type_td_type = scope.chat_type_td_type;
    q.since_timestamp = sargs.since_timestamp;
    q.until_timestamp = sargs.until_timestamp;
    q.limit = 100;

    auto file_res = client->send_request(
        sargs.chat_id != 0 ? "searchChatMessages" : "searchMessages",
        build_search_msgs_request(q), 5.0);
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
      auto item =
          build_search_message_item(m, resolve_sender(m), ft.substr(20));
      if (item.id != 0) {
        from_message_id = item.id;
      }
      if (sargs.since_timestamp > 0 && item.date >= sargs.since_timestamp) {
        saw_in_or_above_since = true;
      }
      if (sargs.chat_id != 0 &&
          ((sargs.since_timestamp > 0 && item.date < sargs.since_timestamp) ||
           (sargs.until_timestamp > 0 && item.date > sargs.until_timestamp))) {
        continue;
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

    if (sargs.chat_id != 0) {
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
}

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
  extract_search_subcommand(args, sub, sub_args);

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
  if (sargs.query.empty()) {
    print_search_help(options_.format);
    return 0;
  }
  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const bool verbose = is_verbose_mode(options_, sargs.verbose);
  const bool streaming = should_stream_search(options_, sargs);
  search_detail::StreamEmitter emitter(
      streaming, resolve_stdout_format(options_), std::cout);
  fmt::SearchSummary summary;
  summary.query = sargs.query;
  StreamWindowCounters counters;
  search_detail::BoundedSearchPool pool(search_detail::kMaxSearchWorkers);

  UnifiedSearchContext ctx{
      .client = client_.get(),
      .query = sargs.query,
      .td_chat_type = *chat_type_res,
      .offset = static_cast<size_t>(sargs.offset),
      .limit = static_cast<size_t>(sargs.limit),
      .streaming = streaming,
      .emitter = emitter,
      .summary = summary,
      .counters = counters,
      .pool = pool,
      .ensure_loaded = [this](int64_t id) { ensure_chat_loaded(id); },
      .resolve_sender =
          [this](const JsonValue &m) { return resolve_sender_name(m); },
      .seen_mutex = {},
      .seen_chat_ids = {},
      .seen_user_ids = {},
  };
  enqueue_unified_search_tasks(ctx);
  pool.wait_all();

  if (streaming) {
    emitter.finish();
    if (emitter.emitted_count() == 0 && !emitter.is_json_mode()) {
      std::cout << "[INFO] No search results matching query.\n";
    }
    return 0;
  }

  summary.chats = search_detail::slice_results(summary.chats, sargs);
  summary.supergroups =
      search_detail::slice_results(summary.supergroups, sargs);
  summary.users = search_detail::slice_results(summary.users, sargs);
  summary.messages = search_detail::slice_results(summary.messages, sargs);
  summary.files = search_detail::slice_results(summary.files, sargs);

  fmt::Formatter::print_search_summary(summary, options_.format,
                                       options_.color_mode, std::cout, verbose,
                                       options_.pretty, options_.fields);
  return 0;
}

std::expected<int, std::string>
App::cmd_search_chats(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("search", "chats");
    return 0;
  }
  if (auto sargs_res = parse_search_args(args, 20);
      sargs_res && !sargs_res->query.empty()) {
    if (auto ct = resolve_effective_chat_type_filter(*sargs_res); ct) {
      if (auto auth = ensure_authenticated(); !auth) {
        return std::unexpected(auth.error());
      }
    }
  }
  ExitCode code = ExitCode::Ok;
  auto res = run_chat_domain_search(
      client_.get(), options_, args, {ChatDomainKind::Chats, "chats", ""},
      [this](int64_t id) { ensure_chat_loaded(id); }, code);
  if (!res) {
    return fail(code, res.error());
  }
  return *res;
}

std::expected<int, std::string>
App::cmd_search_supergroups(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("search", "supergroups");
    return 0;
  }
  if (auto sargs_res = parse_search_args(args, 20);
      sargs_res && !sargs_res->query.empty()) {
    if (auto ct = resolve_effective_chat_type_filter(*sargs_res); ct) {
      if (auto auth = ensure_authenticated(); !auth) {
        return std::unexpected(auth.error());
      }
    }
  }
  ExitCode code = ExitCode::Ok;
  auto res = run_chat_domain_search(
      client_.get(), options_, args,
      {ChatDomainKind::Supergroups, "supergroups", ""},
      [this](int64_t id) { ensure_chat_loaded(id); }, code);
  if (!res) {
    return fail(code, res.error());
  }
  return *res;
}

std::expected<int, std::string>
App::cmd_search_channels(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("search", "channels");
    return 0;
  }
  if (auto sargs_res = parse_search_args(args, 20);
      sargs_res && !sargs_res->query.empty()) {
    if (auto ct = resolve_effective_chat_type_filter(
            *sargs_res, "searchChatTypeFilterChannel");
        ct) {
      if (auto auth = ensure_authenticated(); !auth) {
        return std::unexpected(auth.error());
      }
    }
  }
  ExitCode code = ExitCode::Ok;
  auto res = run_chat_domain_search(
      client_.get(), options_, args,
      {ChatDomainKind::Channels, "channels", "searchChatTypeFilterChannel"},
      [this](int64_t id) { ensure_chat_loaded(id); }, code);
  if (!res) {
    return fail(code, res.error());
  }
  return *res;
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

  search_detail::SearchMessageFilterSpec filter_spec;
  if (sargs.type_explicit) {
    auto resolved_filter =
        search_detail::resolve_search_message_filter(sargs.type_filter);
    if (!resolved_filter) {
      return fail(ExitCode::Usage, resolved_filter.error());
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
  search_detail::StreamEmitter emitter(
      streaming, resolve_stdout_format(options_), std::cout);
  DomainStreamCounter msg_counter;

  std::vector<fmt::MessageItem> all_messages;
  int64_t from_message_id = 0;
  std::string next_offset;
  bool first_page = true;

  while (target_needed > 0 && all_messages.size() < target_needed) {
    SearchMessagesQuery q{
        .query = sargs.query,
        .chat_id = chat_id,
        .topic_id = sargs.topic_id,
        .from_message_id = from_message_id,
        .next_offset = next_offset,
        .filter_td_type = filter_spec.td_type,
        .chat_list_td_type = scope_res->chat_list_td_type,
        .chat_type_td_type = scope_res->chat_type_td_type,
        .since_timestamp = sargs.since_timestamp,
        .until_timestamp = sargs.until_timestamp,
        .limit = 100,
    };
    auto call = client_->send_request(chat_id != 0 ? "searchChatMessages"
                                                   : "searchMessages",
                                      build_search_msgs_request(q), 5.0);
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
      if (chat_id != 0 &&
          ((sargs.since_timestamp > 0 && item.date < sargs.since_timestamp) ||
           (sargs.until_timestamp > 0 && item.date > sargs.until_timestamp))) {
        continue;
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
    emitter.finish();
    return 0;
  }

  auto result_messages = search_detail::slice_results(all_messages, sargs);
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
  if (sargs.query.empty()) {
    print_subcommand_help("search", "users");
    return 0;
  }
  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const size_t target_needed =
      static_cast<size_t>(sargs.offset) + static_cast<size_t>(sargs.limit);
  const std::vector<int64_t> candidate_user_ids = discover_user_candidate_ids(
      client_.get(), sargs.query, *chat_type_res, target_needed);

  const bool verbose = is_verbose_mode(options_, sargs.verbose);
  const bool streaming = should_stream_search(options_, sargs);
  search_detail::StreamEmitter emitter(
      streaming, resolve_stdout_format(options_), std::cout);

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
    search_detail::BoundedSearchPool pool(search_detail::kMaxSearchWorkers);
    for (size_t idx = 0; idx < sliced_ids.size(); ++idx) {
      pool.enqueue([&, idx] {
        const int64_t uid = sliced_ids[idx];
        if (auto u = client_->send_request(
                "getUser", payloads::build_get_user_payload(uid), 3.0)) {
          fmt::UserItem parsed = parse_user_item(uid, *u);
          if (streaming) {
            emitter.emit_user(parsed);
          } else {
            resolved[idx] = std::move(parsed);
          }
        }
      });
    }
    pool.wait_all();

    if (!streaming) {
      for (auto &u : resolved) {
        if (u) {
          users.push_back(std::move(*u));
        }
      }
    }
  }

  if (streaming) {
    emitter.finish();
    return 0;
  }

  fmt::Formatter::print_users(users, options_.format, options_.color_mode,
                              std::cout, verbose, options_.pretty,
                              options_.fields);
  return 0;
}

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

  if (sargs.chat_id != 0) {
    ensure_chat_loaded(sargs.chat_id);
  }
  const bool verbose = is_verbose_mode(options_, sargs.verbose);
  const std::vector<std::string> filter_types =
      resolve_file_search_filters(type);

  std::mutex files_mutex;
  std::vector<fmt::MessageItem> all_files;
  bool any_success = false;
  std::string last_error;
  auto resolve_sender = [this](const JsonValue &m) {
    return resolve_sender_name(m);
  };

  std::vector<std::function<void()>> filter_tasks;
  filter_tasks.reserve(filter_types.size());
  for (const auto &ft : filter_types) {
    filter_tasks.emplace_back([&, ft] {
      collect_file_filter_pages(client_.get(), sargs, *scope_res, ft,
                                resolve_sender, files_mutex, all_files,
                                any_success, last_error);
    });
  }

  search_detail::run_bounded_tasks(filter_tasks,
                                   search_detail::kMaxSearchWorkers);
  if (!any_success && !last_error.empty()) {
    return fail(ExitCode::TdError, last_error);
  }

  auto result_files =
      search_detail::merge_and_slice_file_results(all_files, sargs);
  if (should_stream_search(options_, sargs)) {
    search_detail::StreamEmitter emitter(true, resolve_stdout_format(options_),
                                         std::cout);
    for (const auto &f : result_files) {
      emitter.emit_message("files", f);
    }
    emitter.finish();
    return 0;
  }

  fmt::Formatter::print_messages(result_files, options_.format,
                                 options_.color_mode, std::cout, verbose,
                                 options_.pretty, options_.fields);
  return 0;
}

} // namespace grm
