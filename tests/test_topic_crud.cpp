// TestTopicCrud validates [FUNC-009] (Supergroup Forum Topics CRUD Operations)
#include "grm/payloads.hpp"
#include <cstdlib>
#include <iostream>
#include <string>

static void check(bool condition, const std::string &msg) {
  if (!condition) {
    std::cerr << "Assertion failed: " << msg << '\n';
    std::exit(1);
  }
}

void test_create_topic_payload() {
  std::string payload =
      grm::payloads::build_create_topic_payload(-1001789902965, "Development");
  check(payload.contains("createForumTopic"), "Type match");
  check(payload.contains("-1001789902965"), "Chat ID match");
  check(payload.contains("Development"), "Topic name match");

  std::string icon_payload = grm::payloads::build_create_topic_payload(
      -1001789902965, "Dev", 0x6FB9F0, 538289);
  check(icon_payload.contains("forumTopicIcon"), "Icon type match");
  check(icon_payload.contains("7322096"), "Color decimal match");
  check(icon_payload.contains("538289"), "Custom emoji match");
  std::cout << "[PASS] test_create_topic_payload\n";
}

void test_edit_topic_payload() {
  std::string payload = grm::payloads::build_edit_topic_payload(
      -1001789902965, 2, "Architecture", true, 538289);
  check(payload.contains("editForumTopic"), "Type match");
  check(payload.contains("\"message_thread_id\": 2"), "Thread ID match");
  check(payload.contains("Architecture"), "Name match");
  check(payload.contains("\"edit_icon_custom_emoji\": true"),
        "Edit icon custom emoji match");
  check(payload.contains("\"icon_custom_emoji_id\": 538289"), "Emoji ID match");
  std::cout << "[PASS] test_edit_topic_payload\n";
}

void test_toggle_topic_close_payload() {
  std::string payload =
      grm::payloads::build_toggle_topic_close_payload(-1001789902965, 2, true);
  check(payload.contains("toggleForumTopicIsClosed"), "Type match");
  check(payload.contains("\"is_closed\": true"), "Close state match");
  std::cout << "[PASS] test_toggle_topic_close_payload\n";
}

void test_delete_topic_payload() {
  std::string payload =
      grm::payloads::build_delete_topic_payload(-1001789902965, 2);
  check(payload.contains("deleteForumTopic"), "Type match");
  check(payload.contains("-1001789902965"), "Chat ID match");
  check(payload.contains("\"forum_topic_id\": 2"), "Forum topic ID match");
  std::cout << "[PASS] test_delete_topic_payload\n";
}

int main() {
  std::cout << "Running Topic CRUD unit tests...\n";
  test_create_topic_payload();
  test_edit_topic_payload();
  test_toggle_topic_close_payload();
  test_delete_topic_payload();
  std::cout << "All Topic CRUD unit tests passed successfully.\n";
  return 0;
}
