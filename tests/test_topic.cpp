// TestTopic validates [FUNC-008] and [TECH-005] (Forum Topics & Thread ID
// Formatting)
#include "grm/app.hpp"
#include "grm/json_utils.hpp"
#include "grm/uploader.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>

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

  // Verify build_send_document_payload sets TDLib 1.8.70 topic_id without
  // obsolete message_thread_id
  auto res = grm::Uploader::build_send_document_payload(
      -1001789902965, dummy_file, "Topic thread test caption", 9999);
  TEST_ASSERT(res.has_value());
  TEST_ASSERT(res->contains("\"forum_topic_id\": 9999"));
  TEST_ASSERT(res->contains("\"options\""));
  TEST_ASSERT(!res->contains("message_thread_id"));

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
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  // Stage 2: --unread and --sort reach auth on valid chat ID
  auto r3 = app.run({"topic", "ls", "-100123", "--unread", "--sort", "asc"});
  TEST_ASSERT(!r3.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Auth);

  // Stage 2: topic info & link validation
  auto r4 = app.run({"topic", "info", "-100123"});
  TEST_ASSERT(!r4.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r5 = app.run({"topic", "link", "-100123", "bad_tid"});
  TEST_ASSERT(!r5.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r6 = app.run({"topic", "link", "-100123", "42"});
  TEST_ASSERT(!r6.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Auth);

  // int32_t bounds validation for topic link (max int32 succeeds validation ->
  // Auth, > int32_max -> Usage)
  auto r7 = app.run({"topic", "link", "-100123", "2147483647"});
  TEST_ASSERT(!r7.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Auth);

  auto r8 = app.run({"topic", "link", "-100123", "2147483648"});
  TEST_ASSERT(!r8.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  TEST_ASSERT(r8.error().contains("out of int32 range"));

  auto r9 = app.run({"topic", "link", "-100123", "5000000000"});
  TEST_ASSERT(!r9.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r10 = app.run({"topic", "info", "-100123", "42", "extra"});
  TEST_ASSERT(!r10.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  std::cout << "[PASS] test_topic_ls_cli_validation\n";
}

int main() {
  std::cout << "Running Forum Topics unit tests...\n";
  test_topic_payload_generation();
  test_topic_ls_cli_validation();
  std::cout << "All Topic tests passed successfully.\n";
  return 0;
}
