// TestChatCrud validates [FUNC-002] (Chat & Group CRUD Payload Generation)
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

void test_create_group_payload() {
  std::string payload =
      grm::payloads::build_create_group_payload("Dev Team Chat");
  check(payload.contains("createNewBasicGroupChat"), "Type match");
  check(payload.contains("Dev Team Chat"), "Title match");
  std::cout << "[PASS] test_create_group_payload\n";
}

void test_create_channel_payload() {
  std::string payload = grm::payloads::build_create_channel_payload(
      "Announcements", "Official updates");
  check(payload.contains("createNewSupergroupChat"), "Type match");
  check(payload.contains("Announcements"), "Title match");
  check(payload.contains("Official updates"), "Description match");
  check(payload.contains("\"is_channel\": true"), "Is channel match");
  std::cout << "[PASS] test_create_channel_payload\n";
}

void test_set_chat_title_payload() {
  std::string payload = grm::payloads::build_set_chat_title_payload(
      -1001789902965, "New Chat Name");
  check(payload.contains("setChatTitle"), "Type match");
  check(payload.contains("-1001789902965"), "Chat ID match");
  check(payload.contains("New Chat Name"), "Title match");
  std::cout << "[PASS] test_set_chat_title_payload\n";
}

void test_pin_message_payload() {
  std::string payload =
      grm::payloads::build_pin_chat_message_payload(-1001789902965, 3145728);
  check(payload.contains("pinChatMessage"), "Type match");
  check(payload.contains("-1001789902965"), "Chat ID match");
  check(payload.contains("3145728"), "Msg ID match");
  std::cout << "[PASS] test_pin_message_payload\n";
}

void test_unpin_chat_message_payload() {
  std::string payload =
      grm::payloads::build_unpin_chat_message_payload(-1001789902965, 3145728);
  check(payload.contains("unpinChatMessage"), "Type match");
  check(payload.contains("-1001789902965"), "Chat ID match");
  check(payload.contains("3145728"), "Msg ID match");

  std::string all_payload =
      grm::payloads::build_unpin_all_chat_messages_payload(-1001789902965);
  check(all_payload.contains("unpinAllChatMessages"), "Type match");
  check(all_payload.contains("-1001789902965"), "Chat ID match");
  std::cout << "[PASS] test_unpin_chat_message_payload\n";
}

int main() {
  std::cout << "Running Chat CRUD unit tests...\n";
  test_create_group_payload();
  test_create_channel_payload();
  test_set_chat_title_payload();
  test_pin_message_payload();
  test_unpin_chat_message_payload();
  std::cout << "All Chat CRUD unit tests passed successfully.\n";
  return 0;
}
