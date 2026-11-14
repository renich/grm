#include "grm/app.hpp"
#include "grm/command_registry.hpp"
#include "grm/formatter.hpp"
#include <cstdlib>
#include <iostream>
#include <sstream>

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

  // Valid filter & scope combinations pass validation and reach auth check.
  for (const auto &valid_args : std::vector<std::vector<std::string>>{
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
           {"search", "files", "report", "--type", "all"},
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

int main() {
  test_search_spec_registration();
  test_search_formatter();
  test_search_cli_validation();
  std::cout << "All search unit tests passed successfully!\n";
  return 0;
}
