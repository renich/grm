// TestFile validates [FUNC-007] and [TECH-004] (File & Media Upload Payload
// Generation)
#include "grm/app.hpp"
#include "grm/uploader.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <vector>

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
  TEST_ASSERT(payload.contains("\"forum_topic_id\": 42"));
  TEST_ASSERT(payload.contains("\"options\""));
  TEST_ASSERT(!payload.contains("message_thread_id"));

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
  TEST_ASSERT(payload.contains("\"forum_topic_id\": 15"));
  TEST_ASSERT(payload.contains("\"options\""));
  TEST_ASSERT(!payload.contains("message_thread_id"));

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
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  TEST_ASSERT(r5.error().contains("Unknown option"));

  auto r6 = app.run({"file", "info"});
  TEST_ASSERT(!r6.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r7 = app.run({"file", "info", "1", "2", "3"});
  TEST_ASSERT(!r7.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r8 = app.run({"file", "info", "not_a_number"});
  TEST_ASSERT(!r8.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r8b = app.run({"file", "info", "0"});
  TEST_ASSERT(!r8b.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r8c = app.run({"file", "info", "-5"});
  TEST_ASSERT(!r8c.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r8d = app.run({"file", "info", "--bogus", "42"});
  TEST_ASSERT(!r8d.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r8e = app.run({"file", "info", "-100123", "not_a_msg"});
  TEST_ASSERT(!r8e.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  for (const auto &valid_info : std::vector<std::vector<std::string>>{
           {"file", "info", "42"},
           {"file", "info", "-100123", "999"},
       }) {
    auto res = app.run(valid_info);
    TEST_ASSERT(!res.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Auth);
  }

  auto r9 = app.run({"file", "upload", "-100123"});
  TEST_ASSERT(!r9.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r10 = app.run(
      {"file", "upload", "-100123", "--ttl", "10", "--once", "dummy.jpg"});
  TEST_ASSERT(!r10.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r11 =
      app.run({"file", "upload", "-100123", "--type", "invalid", "dummy.jpg"});
  TEST_ASSERT(!r11.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  std::cout << "[PASS] test_file_cli_validation\n";
}

void test_file_dry_run_and_types() {
  grm::Config cfg;
  grm::CliOptions dry_json_opts;
  dry_json_opts.dry_run = true;
  dry_json_opts.format = grm::fmt::OutputFormat::Json;

  {
    grm::App app(cfg, dry_json_opts);
    std::ostringstream cap;
    std::streambuf *old = std::cout.rdbuf(cap.rdbuf());
    auto res =
        app.run({"file", "get", "-100123", "--type", "voice_note", "-n", "5"});
    std::cout.rdbuf(old);
    TEST_ASSERT(res.has_value());
    TEST_ASSERT(*res == 0);
    TEST_ASSERT(cap.str().contains("\"dry_run\":true"));
  }

  const std::filesystem::path f1 = "test_file_upload_1.jpg";
  const std::filesystem::path f2 = "test_file_upload_2.mp4";
  {
    std::ofstream o1(f1);
    o1 << "img";
    std::ofstream o2(f2);
    o2 << "vid";
  }

  {
    grm::App app(cfg, dry_json_opts);
    std::ostringstream cap;
    std::streambuf *old = std::cout.rdbuf(cap.rdbuf());
    auto res = app.run({
        "file",
        "upload",
        "-100123",
        "-T",
        "photo",
        "--spoiler",
        "--ttl",
        "10",
        "--caption-above",
        "-C",
        "Cap",
        f1.string(),
    });
    std::cout.rdbuf(old);
    TEST_ASSERT(res.has_value());
    TEST_ASSERT(*res == 0);
    TEST_ASSERT(cap.str().contains("\"dry_run\":true"));

    grm::App app_album(cfg, dry_json_opts);
    std::ostringstream cap_album;
    old = std::cout.rdbuf(cap_album.rdbuf());
    auto album_res = app_album.run({
        "file",
        "upload",
        "-100123",
        "--silent",
        "--protect",
        f1.string(),
        f2.string(),
    });
    std::cout.rdbuf(old);
    TEST_ASSERT(album_res.has_value());
    TEST_ASSERT(*album_res == 0);
    TEST_ASSERT(cap_album.str().contains("\"dry_run\":true"));

    grm::App app_missing(cfg, dry_json_opts);
    auto missing_res =
        app_missing.run({"file", "upload", "-100123", "no_such_file_xyz.bin"});
    TEST_ASSERT(!missing_res.has_value());
  }

  std::error_code ec;
  std::filesystem::remove(f1, ec);
  std::filesystem::remove(f2, ec);

  std::cout << "[PASS] test_file_dry_run_and_types\n";
}

int main() {
  std::cout << "Running Uploader unit tests...\n";
  test_uploader_validation();
  test_uploader_document_payload_generation();
  test_uploader_media_payload_generation();
  test_file_cli_validation();
  test_file_dry_run_and_types();
  std::cout << "All Uploader tests passed successfully.\n";
  return 0;
}
