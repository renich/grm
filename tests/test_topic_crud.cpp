// TestTopicCrud validates [FUNC-009] (Supergroup Forum Topics CRUD Operations)
#include "grm/app.hpp"
#include "grm/payloads.hpp"
#include <cstdlib>
#include <iostream>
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
  TEST_ASSERT(payload.contains("\"message_thread_id\": 2"));
  TEST_ASSERT(payload.contains("Architecture"));
  TEST_ASSERT(payload.contains("\"edit_icon_custom_emoji\": true"));
  TEST_ASSERT(payload.contains("\"icon_custom_emoji_id\": 538289"));
  std::cout << "[PASS] test_edit_topic_payload\n";
}

void test_toggle_topic_close_payload() {
  std::string payload =
      grm::payloads::build_toggle_topic_close_payload(-1001789902965, 2, true);
  TEST_ASSERT(payload.contains("toggleForumTopicIsClosed"));
  TEST_ASSERT(payload.contains("\"is_closed\": true"));
  std::cout << "[PASS] test_toggle_topic_close_payload\n";
}

void test_delete_topic_payload() {
  std::string payload =
      grm::payloads::build_delete_topic_payload(-1001789902965, 2);
  TEST_ASSERT(payload.contains("deleteForumTopic"));
  TEST_ASSERT(payload.contains("-1001789902965"));
  TEST_ASSERT(payload.contains("\"forum_topic_id\": 2"));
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

  std::cout << "[PASS] test_topic_crud_cli_validation\n";
}

int main() {
  std::cout << "Running Topic CRUD unit tests...\n";
  test_create_topic_payload();
  test_edit_topic_payload();
  test_toggle_topic_close_payload();
  test_delete_topic_payload();
  test_topic_crud_cli_validation();
  std::cout << "All Topic CRUD unit tests passed successfully.\n";
  return 0;
}
