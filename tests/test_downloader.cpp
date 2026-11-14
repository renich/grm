// TestDownloader validates [FUNC-008] (File Attachment Single & Bulk Download
// Engine)
#include "grm/downloader.hpp"
#include <cstdlib>
#include <filesystem>
#include <iostream>

static void test_assert(bool cond, const char *msg, int line) {
  if (!cond) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << '\n';
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

void test_download_file_payload() {
  auto res = grm::Downloader::build_download_file_payload(12345, 1);
  TEST_ASSERT(res.has_value());
  const std::string &payload = *res;
  TEST_ASSERT(payload.contains("downloadFile"));
  TEST_ASSERT(payload.contains("\"file_id\": 12345"));
  TEST_ASSERT(payload.contains("\"priority\": 1"));
  std::cout << "[PASS] test_download_file_payload\n";
}

void test_destination_resolution() {
  std::filesystem::path out_dir = "/tmp/grm_test_downloads";
  auto res = grm::Downloader::resolve_destination(out_dir, "report.pdf");
  TEST_ASSERT(res.has_value());
  TEST_ASSERT(res->string().contains("report.pdf"));
  std::cout << "[PASS] test_destination_resolution\n";
}

void test_file_type_filtering() {
  TEST_ASSERT(grm::Downloader::matches_file_type("messagePhoto", "photo"));
  TEST_ASSERT(grm::Downloader::matches_file_type("messageVideo", "video"));
  TEST_ASSERT(grm::Downloader::matches_file_type("messageAudio", "audio"));
  TEST_ASSERT(grm::Downloader::matches_file_type("messageVoiceNote", "voice"));
  TEST_ASSERT(
      grm::Downloader::matches_file_type("messageAnimation", "animation"));
  TEST_ASSERT(grm::Downloader::matches_file_type("messageSticker", "sticker"));
  TEST_ASSERT(
      grm::Downloader::matches_file_type("messageVideoNote", "video_note"));
  TEST_ASSERT(grm::Downloader::matches_file_type("messageDocument", "doc"));
  TEST_ASSERT(
      grm::Downloader::matches_file_type("messageDocument", "document"));
  TEST_ASSERT(grm::Downloader::matches_file_type("messagePhoto", "all"));
  TEST_ASSERT(!grm::Downloader::matches_file_type("messagePhoto", "video"));
  TEST_ASSERT(!grm::Downloader::matches_file_type("messageSticker", "photo"));
  std::cout << "[PASS] test_file_type_filtering\n";
}

void test_destination_path_traversal_prevention() {
  std::filesystem::path out_dir = "/tmp/grm_test_downloads";
  auto res = grm::Downloader::resolve_destination(out_dir, "../../etc/shadow");
  TEST_ASSERT(res.has_value());
  TEST_ASSERT(res->filename() == "shadow");
  TEST_ASSERT(res->parent_path() == out_dir);

  auto res_invalid = grm::Downloader::resolve_destination(out_dir, "..");
  TEST_ASSERT(!res_invalid.has_value());
  std::cout << "[PASS] test_destination_path_traversal_prevention\n";
}

int main() {
  std::cout << "Running Downloader unit tests...\n";
  test_download_file_payload();
  test_destination_resolution();
  test_destination_path_traversal_prevention();
  test_file_type_filtering();
  std::cout << "All Downloader unit tests passed successfully.\n";
  return 0;
}
