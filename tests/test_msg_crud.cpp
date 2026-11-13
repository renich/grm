// TestMsgCrud validates [FUNC-003] (Message Edit & Delete Operations)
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

void test_edit_message_payload() {
  std::string payload = grm::payloads::build_edit_message_payload(
      -1001789902965, 3145728,
      R"({"@type":"formattedText","text":"Updated text message content","entities":[]})");
  TEST_ASSERT(payload.contains("editMessageText"));
  TEST_ASSERT(payload.contains("-1001789902965"));
  TEST_ASSERT(payload.contains("3145728"));
  TEST_ASSERT(payload.contains("Updated text message content"));
  std::cout << "[PASS] test_edit_message_payload\n";
}

void test_delete_messages_payload() {
  std::string payload = grm::payloads::build_delete_messages_payload(
      -1001789902965, {3145728}, true);
  TEST_ASSERT(payload.contains("deleteMessages"));
  TEST_ASSERT(payload.contains("\"revoke\": true"));
  TEST_ASSERT(payload.contains("[3145728]"));
  std::cout << "[PASS] test_delete_messages_payload\n";
}

void test_send_reply_to_payload() {
  std::string payload = grm::payloads::build_send_message_reply_payload(
      -1001789902965, 42,
      R"({"@type":"formattedText","text":"Replying to message","entities":[]})");
  TEST_ASSERT(payload.contains("sendMessage"));
  TEST_ASSERT(payload.contains("inputMessageReplyToMessage"));
  TEST_ASSERT(payload.contains("\"message_id\": 42"));
  std::cout << "[PASS] test_send_reply_to_payload\n";
}

void test_forward_messages_payload() {
  std::string payload = grm::payloads::build_forward_messages_payload(
      -1001789902965, -1001234567890, {101, 102}, 5, true, true);
  TEST_ASSERT(payload.contains("forwardMessages"));
  TEST_ASSERT(payload.contains("-1001789902965"));
  TEST_ASSERT(payload.contains("-1001234567890"));
  TEST_ASSERT(payload.contains("101, 102"));
  TEST_ASSERT(payload.contains("\"send_copy\": true"));
  TEST_ASSERT(payload.contains("\"remove_caption\": true"));
  TEST_ASSERT(payload.contains("\"forum_topic_id\": 5"));
  std::cout << "[PASS] test_forward_messages_payload\n";
}

void test_parse_markdown_payload() {
  std::string payload = grm::payloads::build_parse_markdown_payload(
      "Hello **bold** and __italic__!");
  TEST_ASSERT(payload.contains("parseMarkdown"));
  TEST_ASSERT(payload.contains("Hello **bold** and __italic__!"));
  TEST_ASSERT(payload.contains("\"entities\": []"));
  std::cout << "[PASS] test_parse_markdown_payload\n";
}

void test_parse_since_timestamp() {
  auto d1 = grm::App::parse_since_timestamp("2026-01-15");
  TEST_ASSERT(d1.has_value());
  TEST_ASSERT(*d1 == 1768435200);

  auto d2 = grm::App::parse_since_timestamp("2026-01-15T12:30:45");
  TEST_ASSERT(d2.has_value());
  TEST_ASSERT(*d2 == 1768480245);

  auto d3 = grm::App::parse_since_timestamp("2026-01-15t12:30:45");
  TEST_ASSERT(d3.has_value());
  TEST_ASSERT(*d3 == 1768480245);

  TEST_ASSERT(!grm::App::parse_since_timestamp("2026-1x-01").has_value());
  TEST_ASSERT(!grm::App::parse_since_timestamp("2026-13-01").has_value());
  TEST_ASSERT(!grm::App::parse_since_timestamp("2026-02-30").has_value());
  TEST_ASSERT(!grm::App::parse_since_timestamp("2026-01-01foo").has_value());
  TEST_ASSERT(
      !grm::App::parse_since_timestamp("9999999999999999y").has_value());
  std::cout << "[PASS] test_parse_since_timestamp\n";
}

void test_msg_cli_validation() {
  grm::Config cfg;
  grm::App app(cfg);

  auto r1 = app.run({"msg", "ls", "-n", "0", "-100123"});
  TEST_ASSERT(!r1.has_value());
  TEST_ASSERT(r1.error().contains("positive"));

  auto r2 = app.run({"msg", "ls", "-100123", "--sender"});
  TEST_ASSERT(!r2.has_value());
  TEST_ASSERT(r2.error().contains("Missing value"));

  auto r3 = app.run({"msg", "export", "-n", "0", "-100123"});
  TEST_ASSERT(!r3.has_value());
  TEST_ASSERT(r3.error().contains("positive"));

  auto r4 = app.run({"msg", "export", "-f", "xml", "-100123"});
  TEST_ASSERT(!r4.has_value());
  TEST_ASSERT(r4.error().contains("Unsupported export format"));

  auto r5 = app.run({"msg", "search", "-100123", "-n", "0", "-q", "hi"});
  TEST_ASSERT(!r5.has_value());
  TEST_ASSERT(r5.error().contains("positive"));

  auto r6 = app.run({"msg", "search", "-100123", "-q"});
  TEST_ASSERT(!r6.has_value());
  TEST_ASSERT(r6.error().contains("Missing value"));

  auto r7 = app.run({"msg", "unpin", "-100123"});
  TEST_ASSERT(!r7.has_value());
  TEST_ASSERT(r7.error().contains("-a/--all"));

  auto r8 = app.run({"msg", "unpin", "-a", "-100123", "42"});
  TEST_ASSERT(!r8.has_value());
  TEST_ASSERT(r8.error().contains("Cannot specify"));

  auto r9 = app.run({"msg", "unpin", "-100123", "bad_id"});
  TEST_ASSERT(!r9.has_value());
  TEST_ASSERT(r9.error().contains("Invalid message ID"));

  auto r10 = app.run({"msg", "send", "-100123", "--bogus"});
  TEST_ASSERT(!r10.has_value());
  TEST_ASSERT(r10.error().contains("Unknown option"));

  auto r11 = app.run({"msg", "edit", "-100123", "10", "--bogus"});
  TEST_ASSERT(!r11.has_value());
  TEST_ASSERT(r11.error().contains("Unknown option"));

  auto r12 = app.run({"msg", "forward", "--to", "-1002", "-1001"});
  TEST_ASSERT(!r12.has_value());
  TEST_ASSERT(r12.error().contains("Usage"));

  auto r13 = app.run({"msg", "ls", "-f", "--sender", "-100123"});
  TEST_ASSERT(!r13.has_value());
  TEST_ASSERT(r13.error().contains("api_id") ||
              r13.error().contains("credentials"));

  auto r14 = app.run({"msg", "ls", "-f", "--sender=", "-100123"});
  TEST_ASSERT(!r14.has_value());
  TEST_ASSERT(r14.error().contains("api_id") ||
              r14.error().contains("credentials"));

  std::cout << "[PASS] test_msg_cli_validation\n";
}

int main() {
  std::cout << "Running Message CRUD unit tests...\n";
  test_edit_message_payload();
  test_delete_messages_payload();
  test_send_reply_to_payload();
  test_forward_messages_payload();
  test_parse_markdown_payload();
  test_parse_since_timestamp();
  test_msg_cli_validation();
  std::cout << "All Message CRUD unit tests passed successfully.\n";
  return 0;
}
