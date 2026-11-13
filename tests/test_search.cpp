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
  TEST_ASSERT(r6.error().contains("Unknown option"));

  std::cout << "[TEST PASS] test_search_cli_validation\n";
}

int main() {
  test_search_spec_registration();
  test_search_formatter();
  test_search_cli_validation();
  std::cout << "All search unit tests passed successfully!\n";
  return 0;
}
