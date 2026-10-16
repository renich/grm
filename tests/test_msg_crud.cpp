// TestMsgCrud validates [FUNC-003] (Message Edit & Delete Operations)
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

void test_edit_message_payload() {
  std::string payload = grm::payloads::build_edit_message_payload(
      -1001789902965, 3145728,
      R"({"@type":"formattedText","text":"Updated text message content","entities":[]})");
  check(payload.contains("editMessageText"), "Type match");
  check(payload.contains("-1001789902965"), "Chat ID match");
  check(payload.contains("3145728"), "Msg ID match");
  check(payload.contains("Updated text message content"), "Text match");
  std::cout << "[PASS] test_edit_message_payload\n";
}

void test_delete_messages_payload() {
  std::string payload = grm::payloads::build_delete_messages_payload(
      -1001789902965, {3145728}, true);
  check(payload.contains("deleteMessages"), "Type match");
  check(payload.contains("\"revoke\": true"), "Revoke match");
  check(payload.contains("[3145728]"), "Message IDs match");
  std::cout << "[PASS] test_delete_messages_payload\n";
}

void test_send_reply_to_payload() {
  std::string payload = grm::payloads::build_send_message_reply_payload(
      -1001789902965, 42,
      R"({"@type":"formattedText","text":"Replying to message","entities":[]})");
  check(payload.contains("sendMessage"), "Type match");
  check(payload.contains("inputMessageReplyToMessage"), "Reply-to type match");
  check(payload.contains("\"message_id\": 42"), "Reply-to msg_id match");
  std::cout << "[PASS] test_send_reply_to_payload\n";
}

void test_forward_messages_payload() {
  std::string payload = grm::payloads::build_forward_messages_payload(
      -1001789902965, -1001234567890, {101, 102}, 5, true, true);
  check(payload.contains("forwardMessages"), "Type match");
  check(payload.contains("-1001789902965"), "Chat ID match");
  check(payload.contains("-1001234567890"), "From Chat ID match");
  check(payload.contains("101, 102"), "Message IDs match");
  check(payload.contains("\"send_copy\": true"), "Send copy match");
  check(payload.contains("\"remove_caption\": true"), "Remove caption match");
  check(payload.contains("\"forum_topic_id\": 5"), "Forum topic match");
  std::cout << "[PASS] test_forward_messages_payload\n";
}

void test_parse_markdown_payload() {
  std::string payload = grm::payloads::build_parse_markdown_payload(
      "Hello **bold** and __italic__!");
  check(payload.contains("parseMarkdown"), "Type match");
  check(payload.contains("Hello **bold** and __italic__!"), "Text match");
  check(payload.contains("\"entities\": []"), "Entities initialized match");
  std::cout << "[PASS] test_parse_markdown_payload\n";
}

int main() {
  std::cout << "Running Message CRUD unit tests...\n";
  test_edit_message_payload();
  test_delete_messages_payload();
  test_send_reply_to_payload();
  test_forward_messages_payload();
  test_parse_markdown_payload();
  std::cout << "All Message CRUD unit tests passed successfully.\n";
  return 0;
}
