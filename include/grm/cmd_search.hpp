/// @file cmd_search.hpp
/// @brief Shared Universal Search types, bounded worker pool, thread-safe
/// progressive stream emitter, and testable search helpers.
#pragma once

#include "grm/formatter.hpp"
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <iostream>
#include <mutex>
#include <optional>
#include <queue>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace grm::search_detail {

constexpr size_t kMaxSearchWorkers = 8;

/// Parsed options and filters for `grm search` and its domain subcommands.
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

/// Resolved TDLib `SearchMessagesFilter` metadata for `search msgs`.
struct SearchMessageFilterSpec {
  std::string td_type;
  bool chat_only{false};
};

/// Fixed-size worker pool supporting nested `enqueue()` calls and `wait_all()`
/// synchronization across concurrent TDLib discovery fan-outs.
class BoundedSearchPool {
public:
  explicit BoundedSearchPool(size_t requested_workers = kMaxSearchWorkers);
  ~BoundedSearchPool();

  BoundedSearchPool(const BoundedSearchPool &) = delete;
  BoundedSearchPool &operator=(const BoundedSearchPool &) = delete;
  BoundedSearchPool(BoundedSearchPool &&) = delete;
  BoundedSearchPool &operator=(BoundedSearchPool &&) = delete;

  void enqueue(std::function<void()> task);
  void wait_all();
  [[nodiscard]] size_t worker_count() const noexcept { return workers_.size(); }

private:
  void shutdown();
  void worker_loop(const std::stop_token &st);

  std::mutex mutex_;
  std::condition_variable cv_;
  std::condition_variable done_cv_;
  std::queue<std::function<void()>> tasks_;
  size_t pending_tasks_{0};
  bool stopping_{false};
  std::vector<std::jthread> workers_;
};

/// Thread-safe progressive emitter for `--stream` / `-F jsonl` search output.
/// Formats `-F json` as a single valid JSON array (`[...]`) and `-F jsonl` as
/// newline-delimited JSON objects.
class StreamEmitter {
public:
  StreamEmitter(bool enabled, fmt::OutputFormat resolved_fmt,
                std::ostream &out);
  ~StreamEmitter();

  StreamEmitter(const StreamEmitter &) = delete;
  StreamEmitter &operator=(const StreamEmitter &) = delete;
  StreamEmitter(StreamEmitter &&) = delete;
  StreamEmitter &operator=(StreamEmitter &&) = delete;

  [[nodiscard]] bool enabled() const noexcept { return enabled_; }
  [[nodiscard]] bool is_json_mode() const noexcept;
  [[nodiscard]] size_t emitted_count() const;

  void emit_chat(std::string_view domain, const fmt::ChatItem &c);
  void emit_user(const fmt::UserItem &u);
  void emit_message(std::string_view domain, const fmt::MessageItem &m);
  void finish();

private:
  void write_json_item_locked(std::string_view item_json);
  void ensure_csv_header_locked();
  void ensure_markdown_header_locked();

  bool enabled_{false};
  fmt::OutputFormat format_{fmt::OutputFormat::Plain};
  std::ostream &out_;
  mutable std::mutex mutex_;
  bool header_written_{false};
  bool finished_{false};
  size_t emitted_count_{0};
};

/// Executes independent `tasks` across at most `min(max_workers,
/// kMaxSearchWorkers)` threads and joins before returning.
void run_bounded_tasks(const std::vector<std::function<void()>> &tasks,
                       size_t max_workers = kMaxSearchWorkers);

/// Parses `search` CLI arguments into `ParsedSearchQuery`.
[[nodiscard]] std::expected<ParsedSearchQuery, std::string>
parse_search_args_for_test(const std::vector<std::string> &args,
                           int default_limit = 20);

/// Maps CLI message filter names (`all`, `doc`, `pinned`, `mention`, etc.) to
/// TDLib `SearchMessagesFilter` `@type` names and chat-only constraints.
[[nodiscard]] std::expected<SearchMessageFilterSpec, std::string>
resolve_search_message_filter(std::string_view raw);

/// Sorts merged file search items newest-first, deduplicates by `(chat_id,
/// id)`, and slices by `offset` and `limit`.
[[nodiscard]] std::vector<fmt::MessageItem>
merge_and_slice_file_results(std::vector<fmt::MessageItem> &all_files,
                             const ParsedSearchQuery &sargs);

/// Maps CLI chat type filters (`all`, `bot`, `channel`) to TDLib
/// `SearchChatTypeFilter` `@type` names.
[[nodiscard]] std::expected<std::string, std::string>
resolve_search_chat_type_filter_for_test(std::string_view raw);

/// Builds a `searchChats` / `searchChatsOnServer` JSON request body.
[[nodiscard]] std::string
build_search_chats_request_for_test(std::string_view query, int limit,
                                    std::string_view td_type_filter);

/// Builds a `searchPublicChats` JSON request body.
[[nodiscard]] std::string build_search_public_chats_request_for_test(
    std::string_view query, std::optional<std::string_view> td_type_filter);

} // namespace grm::search_detail
