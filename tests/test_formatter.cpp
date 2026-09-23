#include "grm/formatter.hpp"
#include <cstdlib>
#include <iostream>

static void test_assert(bool cond, const char *msg, int line) {
  if (!cond) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << "\n";
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

int main() {
  std::cout << "Running test_formatter...\n";

  // Test 1: Chat type humanization
  TEST_ASSERT(grm::fmt::humanize_chat_type("chatTypeSupergroup") ==
              "Supergroup");
  TEST_ASSERT(grm::fmt::humanize_chat_type("chatTypeBasicGroup") ==
              "Basic Group");
  TEST_ASSERT(grm::fmt::humanize_chat_type("chatTypePrivate") ==
              "Private Chat");
  TEST_ASSERT(grm::fmt::humanize_chat_type("chatTypeSecret") == "Secret Chat");
  TEST_ASSERT(grm::fmt::humanize_chat_type("chatTypeUnknown") == "Unknown");

  // Test 2: Auth code type humanization
  TEST_ASSERT(grm::fmt::humanize_auth_code_type(
                  "authenticationCodeTypeTelegramMessage") == "In-App Message");
  TEST_ASSERT(grm::fmt::humanize_auth_code_type("authenticationCodeTypeSms") ==
              "SMS");
  TEST_ASSERT(grm::fmt::humanize_auth_code_type("authenticationCodeTypeCall") ==
              "Phone Call");

  // Test 3: Color mode determination
  TEST_ASSERT(!grm::fmt::should_use_color(grm::fmt::ColorMode::Never));
  TEST_ASSERT(grm::fmt::should_use_color(grm::fmt::ColorMode::Always));

  std::cout << "test_formatter passed successfully!\n";
  return 0;
}
