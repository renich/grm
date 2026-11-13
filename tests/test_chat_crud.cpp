// TestChatCrud validates [FUNC-002] (Chat & Group CRUD Payload Generation)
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

void test_create_group_payload() {
  std::string payload =
      grm::payloads::build_create_group_payload("Dev Team Chat");
  TEST_ASSERT(payload.contains("createNewBasicGroupChat"));
  TEST_ASSERT(payload.contains("Dev Team Chat"));
  std::cout << "[PASS] test_create_group_payload\n";
}

void test_create_channel_payload() {
  std::string payload = grm::payloads::build_create_channel_payload(
      "Announcements", "Official updates");
  TEST_ASSERT(payload.contains("createNewSupergroupChat"));
  TEST_ASSERT(payload.contains("Announcements"));
  TEST_ASSERT(payload.contains("Official updates"));
  TEST_ASSERT(payload.contains("\"is_channel\": true"));
  std::cout << "[PASS] test_create_channel_payload\n";
}

void test_set_chat_title_payload() {
  std::string payload = grm::payloads::build_set_chat_title_payload(
      -1001789902965, "New Chat Name");
  TEST_ASSERT(payload.contains("setChatTitle"));
  TEST_ASSERT(payload.contains("-1001789902965"));
  TEST_ASSERT(payload.contains("New Chat Name"));
  std::cout << "[PASS] test_set_chat_title_payload\n";
}

void test_pin_message_payload() {
  std::string payload =
      grm::payloads::build_pin_chat_message_payload(-1001789902965, 3145728);
  TEST_ASSERT(payload.contains("pinChatMessage"));
  TEST_ASSERT(payload.contains("-1001789902965"));
  TEST_ASSERT(payload.contains("3145728"));
  std::cout << "[PASS] test_pin_message_payload\n";
}

void test_unpin_chat_message_payload() {
  std::string payload =
      grm::payloads::build_unpin_chat_message_payload(-1001789902965, 3145728);
  TEST_ASSERT(payload.contains("unpinChatMessage"));
  TEST_ASSERT(payload.contains("-1001789902965"));
  TEST_ASSERT(payload.contains("3145728"));

  std::string all_payload =
      grm::payloads::build_unpin_all_chat_messages_payload(-1001789902965);
  TEST_ASSERT(all_payload.contains("unpinAllChatMessages"));
  TEST_ASSERT(all_payload.contains("-1001789902965"));
  std::cout << "[PASS] test_unpin_chat_message_payload\n";
}

void test_chat_cli_validation() {
  grm::Config cfg;
  grm::App app(cfg);

  auto r1 = app.run({"chat", "create", "invalid_kind", "My Chat"});
  TEST_ASSERT(!r1.has_value());
  TEST_ASSERT(r1.error().contains("Invalid chat kind"));

  auto r2 = app.run({"chat", "create", "group", "My Group", "--public"});
  TEST_ASSERT(!r2.has_value());
  TEST_ASSERT(r2.error().contains("username"));

  auto r3 = app.run({"chat", "create", "group", "My Group", "--unknown"});
  TEST_ASSERT(!r3.has_value());
  TEST_ASSERT(r3.error().contains("Unknown option"));

  auto r4 = app.run({"chat", "ls", "-F"});
  TEST_ASSERT(!r4.has_value());
  TEST_ASSERT(r4.error().contains("Missing value"));

  auto r5 = app.run({"chat", "ls", "-F", "abc"});
  TEST_ASSERT(!r5.has_value());
  TEST_ASSERT(r5.error().contains("Invalid folder ID"));

  auto r6 = app.run({"chat", "ls", "-n", "0"});
  TEST_ASSERT(!r6.has_value());
  TEST_ASSERT(r6.error().contains("positive integer"));

  auto r7 = app.run({"chat", "ls", "-f", "-F"});
  TEST_ASSERT(!r7.has_value());
  TEST_ASSERT(r7.error().contains("api_id") ||
              r7.error().contains("credentials"));

  auto r8 = app.run({"chat", "ls", "-f", "--folder=abc"});
  TEST_ASSERT(!r8.has_value());
  TEST_ASSERT(r8.error().contains("api_id") ||
              r8.error().contains("credentials"));

  auto r9 = app.run({"chat", "ls", "--", "-F"});
  TEST_ASSERT(!r9.has_value());
  TEST_ASSERT(r9.error().contains("api_id") ||
              r9.error().contains("credentials"));

  std::cout << "[PASS] test_chat_cli_validation\n";
}

int main() {
  std::cout << "Running Chat CRUD unit tests...\n";
  test_create_group_payload();
  test_create_channel_payload();
  test_set_chat_title_payload();
  test_pin_message_payload();
  test_unpin_chat_message_payload();
  test_chat_cli_validation();
  std::cout << "All Chat CRUD unit tests passed successfully.\n";
  return 0;
}
