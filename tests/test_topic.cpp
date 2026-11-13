// TestTopic validates [FUNC-008] and [TECH-005] (Forum Topics & Thread ID
// Formatting)
#include "grm/app.hpp"
#include "grm/json_utils.hpp"
#include "grm/uploader.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>

static void test_assert(bool condition, const char *msg, int line) {
  if (!condition) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << '\n';
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

void test_topic_payload_generation() {
  std::filesystem::path dummy_file = "dummy_topic_test.txt";
  {
    std::ofstream out(dummy_file);
    out << "Sample topic message file\n";
  }

  // Verify build_send_document_payload sets message_thread_id correctly
  auto res = grm::Uploader::build_send_document_payload(
      -1001789902965, dummy_file, "Topic thread test caption", 9999);
  TEST_ASSERT(res.has_value());
  TEST_ASSERT(res->contains("\"message_thread_id\": 9999"));

  std::filesystem::remove(dummy_file);
  std::cout << "[PASS] test_topic_payload_generation\n";
}

void test_topic_ls_cli_validation() {
  grm::Config cfg;
  grm::App app(cfg);

  auto r1 = app.run({"topic", "ls", "-100123", "-n", "0"});
  TEST_ASSERT(!r1.has_value());
  TEST_ASSERT(r1.error().contains("positive integer"));

  auto r2 = app.run({"topic", "ls", "not_a_number"});
  TEST_ASSERT(!r2.has_value());
  TEST_ASSERT(r2.error().contains("Invalid"));

  std::cout << "[PASS] test_topic_ls_cli_validation\n";
}

int main() {
  std::cout << "Running Forum Topics unit tests...\n";
  test_topic_payload_generation();
  test_topic_ls_cli_validation();
  std::cout << "All Topic tests passed successfully.\n";
  return 0;
}
