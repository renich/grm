// TestJsonUtils validates [TECH-002] and [FUNC-003]
#include "grm/json_utils.hpp"
#include <cstdlib>
#include <iostream>

static void test_assert(bool cond, const char *msg, int line) {
  if (!cond) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << "\n";
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

void test_json_parse_valid() {
  const std::string json =
      R"({"@type": "updateAuthorizationState", "api_id": 12345, "enabled": true, "score": 98.5})";
  auto res = grm::JsonValue::parse(json);
  TEST_ASSERT(res.has_value());
  TEST_ASSERT(res->is_object());
  TEST_ASSERT(res->get_type() == "updateAuthorizationState");
  TEST_ASSERT(res->get_int("api_id") == 12345);
  TEST_ASSERT(res->get_bool("enabled") == true);
  TEST_ASSERT(res->get_double("score").value_or(0.0) == 98.5);
  std::cout << "[PASS] test_json_parse_valid\n";
}

void test_json_parse_invalid() {
  const std::string invalid_json = R"({"invalid": json syntax)";
  auto res = grm::JsonValue::parse(invalid_json);
  TEST_ASSERT(!res.has_value());

  auto empty_res = grm::JsonValue::parse("");
  TEST_ASSERT(!empty_res.has_value());
  std::cout << "[PASS] test_json_parse_invalid\n";
}

void test_json_array_handling() {
  const std::string json = R"({"chat_ids": [1001, 1002, 1003]})";
  auto res = grm::JsonValue::parse(json);
  TEST_ASSERT(res.has_value());
  auto arr = res->get_array("chat_ids");
  TEST_ASSERT(arr.size() == 3);
  TEST_ASSERT(arr[0].get_int("") == 1001);
  TEST_ASSERT(arr[1].get_int("") == 1002);
  TEST_ASSERT(arr[2].get_int("") == 1003);
  std::cout << "[PASS] test_json_array_handling\n";
}

void test_escape_json_string() {
  TEST_ASSERT(grm::escape_json_string("hello") == "hello");
  TEST_ASSERT(grm::escape_json_string("hello \"world\"") ==
              "hello \\\"world\\\"");
  TEST_ASSERT(grm::escape_json_string("line1\nline2\tline3") ==
              "line1\\nline2\\tline3");
  TEST_ASSERT(grm::escape_json_string("\\path\\to\\file") ==
              "\\\\path\\\\to\\\\file");
  std::cout << "[PASS] test_escape_json_string\n";
}

void test_json_int_partial_string_rejected() {
  const std::string json =
      R"({"bad_num": "123abc", "good_num": "456", "neg_num": "-789", "arr": ["42xyz", "-99"]})";
  auto res = grm::JsonValue::parse(json);
  TEST_ASSERT(res.has_value());
  TEST_ASSERT(!res->get_int("bad_num").has_value());
  TEST_ASSERT(res->get_int("good_num") == 456);
  TEST_ASSERT(res->get_int("neg_num") == -789);
  auto arr = res->get_array("arr");
  TEST_ASSERT(arr.size() == 2);
  TEST_ASSERT(!arr[0].as_int64().has_value());
  TEST_ASSERT(arr[1].as_int64() == -99);
  std::cout << "[PASS] test_json_int_partial_string_rejected\n";
}

int main() {
  std::cout << "Running JsonValue unit tests...\n";
  test_json_parse_valid();
  test_json_parse_invalid();
  test_json_array_handling();
  test_escape_json_string();
  test_json_int_partial_string_rejected();
  std::cout << "All JsonValue tests passed successfully.\n";
  return 0;
}
