/// @file test_search.cpp
/// @brief Unit tests for Universal Search CLI parsing, TDLib 1.8.70
/// SearchChatTypeFilter payloads, streaming flags, and bounded worker pool.
#include "grm/app.hpp"
#include "grm/command_registry.hpp"
#include "grm/formatter.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <expected>
#include <functional>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace grm::search_detail {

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

void run_bounded_tasks(const std::vector<std::function<void()>> &tasks,
                       size_t max_workers = kMaxSearchWorkers);

std::expected<ParsedSearchQuery, std::string>
parse_search_args_for_test(const std::vector<std::string> &args,
                           int default_limit = 20);

std::expected<std::string, std::string>
resolve_search_chat_type_filter_for_test(std::string_view raw);

std::string
build_search_chats_request_for_test(std::string_view query, int limit,
                                    std::string_view td_type_filter);

std::string build_search_public_chats_request_for_test(
    std::string_view query, std::optional<std::string_view> td_type_filter);

} // namespace grm::search_detail

static void test_assert(bool cond, const char *msg, int line) {
  if (!cond) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << '\n';
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

void test_search_spec_registration() {
  const auto &registry = grm::CommandRegistry::get_instance();
  (void)registry;
  auto spec = grm::App::get_search_spec();

  TEST_ASSERT(spec.name == "search");
  TEST_ASSERT(!spec.subcommands.empty());

  bool has_chats = false;
  bool has_supergroups = false;
  bool has_msgs = false;
  bool has_users = false;

  for (const auto &sub : spec.subcommands) {
    if (sub.name == "chats")
      has_chats = true;
    if (sub.name == "supergroups")
      has_supergroups = true;
    if (sub.name == "msgs")
      has_msgs = true;
    if (sub.name == "users")
      has_users = true;
  }

  TEST_ASSERT(has_chats);
  TEST_ASSERT(has_supergroups);
  TEST_ASSERT(has_msgs);
  TEST_ASSERT(has_users);

  std::cout << "[TEST PASS] test_search_spec_registration\n";
}

void test_search_formatter() {
  grm::fmt::SearchSummary summary;
  summary.query = "linux";

  grm::fmt::ChatItem c1;
  c1.id = -100123456789;
  c1.title = "Linux Kernel Devs";
  c1.type = "supergroup";
  summary.chats.push_back(c1);

  grm::fmt::UserItem u1;
  u1.id = 12345678;
  u1.first_name = "Linus";
  u1.last_name = "Torvalds";
  u1.username = "torvalds";
  u1.status = "Online";
  summary.users.push_back(u1);

  grm::fmt::MessageItem m1;
  m1.id = 555;
  m1.chat_id = -100123456789;
  m1.date = 1750000000;
  m1.sender = "torvalds";
  m1.text = "Fedora Linux Release 42 is live!";
  summary.messages.push_back(m1);

  std::ostringstream ss_human;
  grm::fmt::Formatter::print_search_summary(
      summary, grm::fmt::OutputFormat::Plain, grm::fmt::ColorMode::Never,
      ss_human, false);
  std::string human_out = ss_human.str();
  TEST_ASSERT(human_out.contains("SEARCH RESULTS FOR: \"linux\""));
  TEST_ASSERT(human_out.contains("Linux Kernel Devs"));
  TEST_ASSERT(human_out.contains("Linus Torvalds"));
  TEST_ASSERT(human_out.contains("Fedora Linux Release 42 is live!"));

  std::ostringstream ss_json;
  grm::fmt::Formatter::print_search_summary(
      summary, grm::fmt::OutputFormat::Json, grm::fmt::ColorMode::Never,
      ss_json, false);
  std::string json_out = ss_json.str();
  TEST_ASSERT(json_out.contains("\"query\": \"linux\""));
  TEST_ASSERT(json_out.contains("\"chats_count\": 1"));

  std::cout << "[TEST PASS] test_search_formatter\n";
}

void test_search_cli_validation() {
  grm::Config cfg;
  grm::App app(cfg);

  auto r1 = app.run({"search", "chats", "foo", "-n", "0"});
  TEST_ASSERT(!r1.has_value());
  TEST_ASSERT(r1.error().contains("must be > 0"));

  auto r2 = app.run({"search", "msgs", "foo", "--offset", "-1"});
  TEST_ASSERT(!r2.has_value());
  TEST_ASSERT(r2.error().contains("must be >= 0"));

  auto r3 = app.run({"search", "msgs", "foo", "--chat"});
  TEST_ASSERT(!r3.has_value());
  TEST_ASSERT(r3.error().contains("Missing value"));

  auto r4 = app.run({"search", "files", "foo", "--type", "bogus"});
  TEST_ASSERT(!r4.has_value());
  TEST_ASSERT(r4.error().contains("Invalid file type"));

  auto r5 = app.run({"search", "users"});
  TEST_ASSERT(r5.has_value());
  TEST_ASSERT(*r5 == 0);

  auto r6 = app.run({"search", "users", "alice", "--unknown"});
  TEST_ASSERT(!r6.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  TEST_ASSERT(r6.error().contains("Unknown option"));

  auto r7 = app.run({"search", "msgs", "foo", "--type", "bogus_filter"});
  TEST_ASSERT(!r7.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  TEST_ASSERT(r7.error().contains("Invalid message filter type"));

  for (const auto *chat_only_type : {
           "pinned",
           "mention",
           "unread_mention",
           "unread_reaction",
           "unread_poll_vote",
           "failed_to_send",
       }) {
    auto r = app.run({"search", "msgs", "foo", "--type", chat_only_type});
    TEST_ASSERT(!r.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
    TEST_ASSERT(r.error().contains("requires -c/--chat"));
  }

  auto r8 = app.run({"search", "msgs", "foo", "--topic", "42"});
  TEST_ASSERT(!r8.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  TEST_ASSERT(r8.error().contains("--topic requires -c/--chat"));

  auto r9 = app.run({"search", "msgs", "foo", "--chat-list", "bogus"});
  TEST_ASSERT(!r9.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r10 = app.run({"search", "msgs", "foo", "--chat-type", "bogus"});
  TEST_ASSERT(!r10.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r11 = app.run(
      {"search", "msgs", "foo", "-c", "-100123", "--chat-list", "main"});
  TEST_ASSERT(!r11.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r12 = app.run({"search", "msgs", "foo", "--since", "bad-date"});
  TEST_ASSERT(!r12.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r13 = app.run({
      "search",
      "msgs",
      "foo",
      "--since",
      "2026-06-01",
      "--until",
      "2026-01-01",
  });
  TEST_ASSERT(!r13.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r14 = app.run({"search", "files", "report", "--topic", "7"});
  TEST_ASSERT(!r14.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r15 = app.run({"search", "files", "report", "--type", "invalid_kind"});
  TEST_ASSERT(!r15.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r16 = app.run({"search", "chats", "foo", "--type", "bogus"});
  TEST_ASSERT(!r16.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r17 = app.run(
      {"search", "chats", "foo", "--type", "bot", "--chat-type", "channel"});
  TEST_ASSERT(!r17.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  TEST_ASSERT(r17.error().contains("Conflicting"));

  // Valid filter & scope combinations pass validation and reach auth check.
  for (const auto &valid_args : std::vector<std::vector<std::string>>{
           {"search", "foo", "--stream", "--type", "bot", "-o", "2", "-n", "5"},
           {
               "search",
               "chats",
               "foo",
               "--type",
               "channel",
               "--offset",
               "5",
               "--stream",
           },
           {"search", "supergroups", "dev", "--type", "all", "--offset", "3"},
           {"search", "channels", "news", "--type", "channel", "--offset", "1"},
           {"search", "users", "botfather", "--type", "bot", "--offset", "0"},
           {
               "search",
               "msgs",
               "foo",
               "--type",
               "voice_note",
               "--since",
               "1h",
               "--until",
               "now",
               "--chat-list",
               "main",
               "--chat-type",
               "group",
               "--stream",
           },
           {
               "search",
               "msgs",
               "--type",
               "pinned",
               "-c",
               "-100123",
               "--topic",
               "5",
           },
           {"search", "files", "report", "--type", "voice"},
           {"search", "files", "clip", "--type", "video_note"},
           {"search", "files", "gif", "--type", "animation"},
           {"search", "files", "report", "--type", "all", "--stream"},
           {
               "search",
               "files",
               "report",
               "--type",
               "all",
               "-n",
               "5",
               "--offset",
               "2",
               "-c",
               "-100123",
               "--topic",
               "7",
               "--since",
               "1d",
               "--until",
               "now",
           },
           {
               "search",
               "files",
               "report",
               "--type",
               "all",
               "--since",
               "1d",
               "--until",
               "now",
               "--chat-list",
               "main",
               "--chat-type",
               "group",
           },
       }) {
    auto res = app.run(valid_args);
    TEST_ASSERT(!res.has_value());
    TEST_ASSERT(res.error().contains("api_id") ||
                res.error().contains("credentials"));
  }

  std::cout << "[TEST PASS] test_search_cli_validation\n";
}

void test_search_stream_type_and_payload_helpers() {
  auto parsed = grm::search_detail::parse_search_args_for_test(
      {"linux", "--stream", "--type", "bot", "-o", "4", "-n", "15"}, 10);
  TEST_ASSERT(parsed.has_value());
  TEST_ASSERT(parsed->query == "linux");
  TEST_ASSERT(parsed->stream);
  TEST_ASSERT(parsed->type_explicit);
  TEST_ASSERT(parsed->type_filter == "bot");
  TEST_ASSERT(parsed->offset == 4);
  TEST_ASSERT(parsed->limit == 15);

  auto bot_filter =
      grm::search_detail::resolve_search_chat_type_filter_for_test("bot");
  TEST_ASSERT(bot_filter.has_value());
  TEST_ASSERT(*bot_filter == "searchChatTypeFilterBot");

  auto ch_filter =
      grm::search_detail::resolve_search_chat_type_filter_for_test("channel");
  TEST_ASSERT(ch_filter.has_value());
  TEST_ASSERT(*ch_filter == "searchChatTypeFilterChannel");

  auto all_filter =
      grm::search_detail::resolve_search_chat_type_filter_for_test("all");
  TEST_ASSERT(all_filter.has_value());
  TEST_ASSERT(all_filter->empty());

  auto bad_filter =
      grm::search_detail::resolve_search_chat_type_filter_for_test("group");
  TEST_ASSERT(!bad_filter.has_value());

  const std::string req_bot =
      grm::search_detail::build_search_chats_request_for_test(
          "my\"bot", 25, "searchChatTypeFilterBot");
  TEST_ASSERT(req_bot.contains(R"("query": "my\"bot")"));
  TEST_ASSERT(req_bot.contains(R"("limit": 25)"));
  TEST_ASSERT(req_bot.contains(
      R"("type_filter": {"@type": "searchChatTypeFilterBot"})"));

  const std::string req_all =
      grm::search_detail::build_search_public_chats_request_for_test(
          "news", std::nullopt);
  TEST_ASSERT(!req_all.contains("type_filter"));

  const std::string req_pub_chan =
      grm::search_detail::build_search_public_chats_request_for_test(
          "news", "searchChatTypeFilterChannel");
  TEST_ASSERT(req_pub_chan.contains(
      R"("type_filter": {"@type": "searchChatTypeFilterChannel"})"));

  std::cout << "[TEST PASS] test_search_stream_type_and_payload_helpers\n";
}

void test_bounded_worker_pool() {
  // Empty tasks must return cleanly
  grm::search_detail::run_bounded_tasks({});

  constexpr size_t kTaskCount = 24;
  std::atomic<size_t> active{0};
  std::atomic<size_t> max_active{0};
  std::atomic<size_t> completed{0};
  std::vector<int> slots(kTaskCount, 0);

  std::vector<std::function<void()>> tasks;
  tasks.reserve(kTaskCount);
  for (size_t i = 0; i < kTaskCount; ++i) {
    tasks.emplace_back([&, idx = i] {
      const size_t cur = active.fetch_add(1, std::memory_order_acq_rel) + 1;
      size_t prev_max = max_active.load(std::memory_order_relaxed);
      while (cur > prev_max &&
             !max_active.compare_exchange_weak(prev_max, cur)) {
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
      slots[idx] = static_cast<int>(idx + 1);
      completed.fetch_add(1, std::memory_order_release);
      active.fetch_sub(1, std::memory_order_acq_rel);
    });
  }

  // Requesting 32 workers must still clamp to kMaxSearchWorkers (8).
  grm::search_detail::run_bounded_tasks(tasks, 32);

  TEST_ASSERT(completed.load() == kTaskCount);
  TEST_ASSERT(active.load() == 0);
  TEST_ASSERT(max_active.load() >= 1);
  TEST_ASSERT(max_active.load() <= grm::search_detail::kMaxSearchWorkers);
  for (size_t i = 0; i < kTaskCount; ++i) {
    TEST_ASSERT(std::cmp_equal(slots[i], i + 1));
  }

  std::cout << "[TEST PASS] test_bounded_worker_pool\n";
}

int main() {
  test_search_spec_registration();
  test_search_formatter();
  test_search_cli_validation();
  test_search_stream_type_and_payload_helpers();
  test_bounded_worker_pool();
  std::cout << "All search unit tests passed successfully!\n";
  return 0;
}
