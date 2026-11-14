// TestTopicCrud validates [FUNC-009] (Supergroup Forum Topics CRUD Operations)
#include "grm/app.hpp"
#include "grm/json_utils.hpp"
#include "grm/payloads.hpp"
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>

static void test_assert(bool condition, const char *msg, int line) {
  if (!condition) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << '\n';
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

void test_create_topic_payload() {
  std::string payload =
      grm::payloads::build_create_topic_payload(-1001789902965, "Development");
  TEST_ASSERT(payload.contains("createForumTopic"));
  TEST_ASSERT(payload.contains("-1001789902965"));
  TEST_ASSERT(payload.contains("Development"));

  std::string icon_payload = grm::payloads::build_create_topic_payload(
      -1001789902965, "Dev", 0x6FB9F0, 538289);
  TEST_ASSERT(icon_payload.contains("forumTopicIcon"));
  TEST_ASSERT(icon_payload.contains("7322096"));
  TEST_ASSERT(icon_payload.contains("538289"));
  std::cout << "[PASS] test_create_topic_payload\n";
}

void test_edit_topic_payload() {
  std::string payload = grm::payloads::build_edit_topic_payload(
      -1001789902965, 2, "Architecture", true, 538289);
  TEST_ASSERT(payload.contains("editForumTopic"));
  TEST_ASSERT(payload.contains("\"forum_topic_id\": 2"));
  TEST_ASSERT(!payload.contains("message_thread_id"));
  TEST_ASSERT(payload.contains("Architecture"));
  TEST_ASSERT(payload.contains("\"edit_icon_custom_emoji\": true"));
  TEST_ASSERT(payload.contains("\"icon_custom_emoji_id\": 538289"));
  std::cout << "[PASS] test_edit_topic_payload\n";
}

void test_toggle_topic_close_payload() {
  std::string payload =
      grm::payloads::build_toggle_topic_close_payload(-1001789902965, 2, true);
  TEST_ASSERT(payload.contains("toggleForumTopicIsClosed"));
  TEST_ASSERT(payload.contains("\"forum_topic_id\": 2"));
  TEST_ASSERT(!payload.contains("message_thread_id"));
  TEST_ASSERT(payload.contains("\"is_closed\": true"));
  std::cout << "[PASS] test_toggle_topic_close_payload\n";
}

void test_delete_topic_payload() {
  std::string payload =
      grm::payloads::build_delete_topic_payload(-1001789902965, 2);
  TEST_ASSERT(payload.contains("deleteForumTopic"));
  TEST_ASSERT(payload.contains("-1001789902965"));
  TEST_ASSERT(payload.contains("\"forum_topic_id\": 2"));
  TEST_ASSERT(!payload.contains("message_thread_id"));
  std::cout << "[PASS] test_delete_topic_payload\n";
}

void test_topic_crud_cli_validation() {
  grm::Config cfg;
  grm::App app(cfg);

  auto r1 = app.run({"topic", "create", "-100123", "Bug", "--icon-color"});
  TEST_ASSERT(!r1.has_value());
  TEST_ASSERT(r1.error().contains("Missing value"));

  auto r2 = app.run({"topic", "create", "-100123", "Bug", "--icon", "bad"});
  TEST_ASSERT(!r2.has_value());
  TEST_ASSERT(r2.error().contains("Invalid"));

  auto r3 = app.run({"topic", "create", "-100123", "Bug", "--unknown"});
  TEST_ASSERT(!r3.has_value());
  TEST_ASSERT(r3.error().contains("Unknown option"));

  auto r4 = app.run({"topic", "edit", "-100123", "2", "--icon=bad"});
  TEST_ASSERT(!r4.has_value());
  TEST_ASSERT(r4.error().contains("Invalid"));
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  // Stage 2: icon-color palette validation on create, explicit rejection on
  // edit
  auto r5 = app.run(
      {"topic", "create", "-100123", "Bug", "--icon-color", "0x123456"});
  TEST_ASSERT(!r5.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r6 =
      app.run({"topic", "edit", "-100123", "2", "--icon-color", "0x6FB9F0"});
  TEST_ASSERT(!r6.has_value());
  TEST_ASSERT(r6.error().contains("editForumTopic"));
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  std::cout << "[PASS] test_topic_crud_cli_validation\n";
}

struct TopicCoutCapture {
  std::ostringstream buf;
  std::streambuf *orig{nullptr};
  TopicCoutCapture() : orig(std::cout.rdbuf(buf.rdbuf())) {}
  ~TopicCoutCapture() { std::cout.rdbuf(orig); }
  TopicCoutCapture(const TopicCoutCapture &) = delete;
  TopicCoutCapture &operator=(const TopicCoutCapture &) = delete;
  TopicCoutCapture(TopicCoutCapture &&) = delete;
  TopicCoutCapture &operator=(TopicCoutCapture &&) = delete;
};

static std::string run_topic_dry_json(const std::vector<std::string> &args) {
  grm::Config cfg;
  grm::CliOptions opts;
  opts.format = grm::fmt::OutputFormat::Json;
  opts.dry_run = true;
  grm::App app(cfg, opts);

  TopicCoutCapture cap;
  auto res = app.run(args);
  TEST_ASSERT(res.has_value() && *res == 0);
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Ok);
  return cap.buf.str();
}

void test_topic_dry_run_mutations() {
  {
    auto out = run_topic_dry_json(
        {"topic", "create", "-100123", "Releases", "--icon-color", "0x6FB9F0"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("status").value_or("") == "dry_run");
    TEST_ASSERT(j->get_string("action").value_or("") == "topic.create");
    TEST_ASSERT(j->get_bool("dry_run").value_or(false));
    TEST_ASSERT(j->get_string("icon_color").value_or("") == "0x6FB9F0");
  }
  {
    auto out = run_topic_dry_json(
        {"topic", "edit", "-100123", "42", "--name", "Renamed"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "topic.edit");
    TEST_ASSERT(j->get_string("name").value_or("") == "Renamed");
  }
  {
    auto out = run_topic_dry_json({"topic", "close", "-100123", "42"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "topic.close");
  }
  {
    auto out = run_topic_dry_json({"topic", "reopen", "-100123", "42"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "topic.reopen");
  }
  {
    auto out = run_topic_dry_json({"topic", "pin", "-100123", "42"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "topic.pin");
  }
  {
    auto out = run_topic_dry_json({"topic", "unpin", "-100123", "42"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "topic.unpin");
  }
  {
    auto out = run_topic_dry_json({"topic", "delete", "-100123", "42"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "topic.delete");
  }
  std::cout << "[PASS] test_topic_dry_run_mutations\n";
}

void test_topic_link_payload_and_bounds() {
  std::string payload =
      grm::payloads::build_get_forum_topic_link_payload(-100123, 2147483647);
  auto pj = grm::JsonValue::parse(payload);
  TEST_ASSERT(pj.has_value());
  TEST_ASSERT(pj->get_string("@type").value_or("") == "getForumTopicLink");
  TEST_ASSERT(pj->get_int("chat_id").value_or(0) == -100123);
  TEST_ASSERT(pj->get_int("forum_topic_id").value_or(0) == 2147483647);

  grm::Config cfg;
  grm::CliOptions opts;
  opts.dry_run = false;
  grm::App app(cfg, opts);

  auto r_max = app.run({"topic", "link", "-100123", "2147483647"});
  TEST_ASSERT(!r_max.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Auth);

  auto r_over = app.run({"topic", "link", "-100123", "2147483648"});
  TEST_ASSERT(!r_over.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  TEST_ASSERT(r_over.error().contains("out of int32 range"));

  std::cout << "[PASS] test_topic_link_payload_and_bounds\n";
}

int main() {
  std::cout << "Running Topic CRUD unit tests...\n";
  test_create_topic_payload();
  test_edit_topic_payload();
  test_toggle_topic_close_payload();
  test_delete_topic_payload();
  test_topic_crud_cli_validation();
  test_topic_dry_run_mutations();
  test_topic_link_payload_and_bounds();
  std::cout << "All Topic CRUD unit tests passed successfully.\n";
  return 0;
}
