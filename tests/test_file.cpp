// TestFile validates [FUNC-007] and [TECH-004] (File & Media Upload Payload
// Generation)
#include "grm/app.hpp"
#include "grm/uploader.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

static void test_assert(bool condition, const char *msg, int line) {
  if (!condition) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << '\n';
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

void test_uploader_validation() {
  std::filesystem::path non_existent = "non_existent_file_xyz.tmp";
  auto res = grm::Uploader::build_send_document_payload(
      -1001789902965, non_existent, "Test caption", 0);
  TEST_ASSERT(!res.has_value());
  TEST_ASSERT(res.error().contains("File does not exist"));
  std::cout << "[PASS] test_uploader_validation\n";
}

void test_uploader_document_payload_generation() {
  std::filesystem::path dummy_file = "dummy_upload_test.txt";
  {
    std::ofstream out(dummy_file);
    out << "Sample file content for TDLib upload\n";
  }

  auto res = grm::Uploader::build_send_document_payload(
      -1001789902965, dummy_file, "Hola desde grm file upload", 42);
  TEST_ASSERT(res.has_value());
  const std::string &payload = *res;
  TEST_ASSERT(payload.contains("inputMessageDocument"));
  TEST_ASSERT(payload.contains("-1001789902965"));
  TEST_ASSERT(payload.contains("inputFileLocal"));
  TEST_ASSERT(payload.contains("dummy_upload_test.txt"));
  TEST_ASSERT(payload.contains("Hola desde grm file upload"));
  TEST_ASSERT(payload.contains("\"message_thread_id\": 42"));

  std::filesystem::remove(dummy_file);
  std::cout << "[PASS] test_uploader_document_payload_generation\n";
}

void test_uploader_media_payload_generation() {
  std::filesystem::path dummy_file = "dummy_media_test.jpg";
  {
    std::ofstream out(dummy_file);
    out << "Sample image content for TDLib upload\n";
  }

  auto res = grm::Uploader::build_send_media_payload(-1001789902965, dummy_file,
                                                     "Photo caption test", 15);
  TEST_ASSERT(res.has_value());
  const std::string &payload = *res;
  TEST_ASSERT(payload.contains("inputMessagePhoto"));
  TEST_ASSERT(payload.contains("-1001789902965"));
  TEST_ASSERT(payload.contains("inputFileLocal"));
  TEST_ASSERT(payload.contains("dummy_media_test.jpg"));
  TEST_ASSERT(payload.contains("Photo caption test"));
  TEST_ASSERT(payload.contains("\"message_thread_id\": 15"));

  std::filesystem::remove(dummy_file);
  std::cout << "[PASS] test_uploader_media_payload_generation\n";
}

void test_file_cli_validation() {
  grm::Config cfg;
  grm::App app(cfg);

  auto r1 = app.run({"file", "get", "-100123", "-t"});
  TEST_ASSERT(!r1.has_value());
  TEST_ASSERT(r1.error().contains("Missing value"));

  auto r2 = app.run({"file", "get", "-100123", "-t", "bad"});
  TEST_ASSERT(!r2.has_value());
  TEST_ASSERT(r2.error().contains("Invalid topic ID"));

  auto r3 = app.run({"file", "get", "-100123", "-n", "0"});
  TEST_ASSERT(!r3.has_value());
  TEST_ASSERT(r3.error().contains("must be > 0"));

  auto r4 = app.run({"file", "get", "-100123", "--type", "invalidtype"});
  TEST_ASSERT(!r4.has_value());
  TEST_ASSERT(r4.error().contains("Invalid media type"));

  auto r5 = app.run({"file", "get", "-100123", "--unknown"});
  TEST_ASSERT(!r5.has_value());
  TEST_ASSERT(r5.error().contains("Unknown option"));

  std::cout << "[PASS] test_file_cli_validation\n";
}

int main() {
  std::cout << "Running Uploader unit tests...\n";
  test_uploader_validation();
  test_uploader_document_payload_generation();
  test_uploader_media_payload_generation();
  test_file_cli_validation();
  std::cout << "All Uploader tests passed successfully.\n";
  return 0;
}
