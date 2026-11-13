// TestDownloader validates [FUNC-008] (File Attachment Single & Bulk Download
// Engine)
#include "grm/downloader.hpp"
#include <cstdlib>
#include <filesystem>
#include <iostream>

static void check(bool condition, const std::string &msg) {
  if (!condition) {
    std::cerr << "Assertion failed: " << msg << '\n';
    std::exit(1);
  }
}

void test_download_file_payload() {
  auto res = grm::Downloader::build_download_file_payload(12345, 1);
  check(res.has_value(), "Download file payload should succeed");
  const std::string &payload = *res;
  check(payload.contains("downloadFile"), "Has downloadFile");
  check(payload.contains("\"file_id\": 12345"), "Has file_id");
  check(payload.contains("\"priority\": 1"), "Has priority");
  std::cout << "[PASS] test_download_file_payload\n";
}

void test_destination_resolution() {
  std::filesystem::path out_dir = "/tmp/grm_test_downloads";
  auto res = grm::Downloader::resolve_destination(out_dir, "report.pdf");
  check(res.has_value(), "Resolution should succeed");
  check(res->string().contains("report.pdf"), "Path contains file name");
  std::cout << "[PASS] test_destination_resolution\n";
}

void test_file_type_filtering() {
  check(grm::Downloader::matches_file_type("messagePhoto", "photo"),
        "Photo match");
  check(grm::Downloader::matches_file_type("messageVideo", "video"),
        "Video match");
  check(grm::Downloader::matches_file_type("messageAudio", "audio"),
        "Audio match");
  check(grm::Downloader::matches_file_type("messageVoiceNote", "voice"),
        "Voice match");
  check(grm::Downloader::matches_file_type("messageAnimation", "animation"),
        "Animation match");
  check(grm::Downloader::matches_file_type("messageSticker", "sticker"),
        "Sticker match");
  check(grm::Downloader::matches_file_type("messageVideoNote", "video_note"),
        "Video note match");
  check(grm::Downloader::matches_file_type("messageDocument", "doc"),
        "Doc match");
  check(grm::Downloader::matches_file_type("messageDocument", "document"),
        "Document alias match");
  check(grm::Downloader::matches_file_type("messagePhoto", "all"), "All match");
  check(!grm::Downloader::matches_file_type("messagePhoto", "video"),
        "Mismatch check");
  check(!grm::Downloader::matches_file_type("messageSticker", "photo"),
        "Sticker/photo mismatch check");
  std::cout << "[PASS] test_file_type_filtering\n";
}

void test_destination_path_traversal_prevention() {
  std::filesystem::path out_dir = "/tmp/grm_test_downloads";
  auto res = grm::Downloader::resolve_destination(out_dir, "../../etc/shadow");
  check(res.has_value(), "Resolution should succeed with sanitized filename");
  check(res->filename() == "shadow",
        "Should strip leading directory traversal");
  check(res->parent_path() == out_dir, "Parent directory must be preserved");

  auto res_invalid = grm::Downloader::resolve_destination(out_dir, "..");
  check(!res_invalid.has_value(), "Should reject invalid dot-dot file name");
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
