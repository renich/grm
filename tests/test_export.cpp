/// @file test_export.cpp
/// @brief Unit tests for Exporter (JSON/CSV/HTML/TXT, XSS escaping, media
/// links) and `msg export` CLI argument validation (`[FUNC-006]`).
#include "grm/app.hpp"
#include "grm/exporter.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

static void test_assert(bool cond, const char *msg, int line) {
  if (!cond) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << '\n';
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

void test_export_json() {
  std::vector<grm::MessageRecord> msgs = {
      {101, 1001, 1600000000, "Alice", "Hello World", "", ""},
      {102, 1001, 1600000005, "Bob", "Hi Alice!", "media/102_pic.jpg", "photo"},
  };

  const std::filesystem::path out_file = "test_export_out.json";
  auto res = grm::Exporter::to_json(msgs, out_file);
  TEST_ASSERT(res.has_value());
  TEST_ASSERT(std::filesystem::exists(out_file));

  std::ifstream infile(out_file);
  const std::string content((std::istreambuf_iterator<char>(infile)),
                            std::istreambuf_iterator<char>());
  TEST_ASSERT(content.contains("Hello World"));
  TEST_ASSERT(content.contains("Alice"));
  TEST_ASSERT(content.contains("\"media_path\": \"media/102_pic.jpg\""));
  TEST_ASSERT(content.contains("\"media_type\": \"photo\""));

  std::filesystem::remove(out_file);
  std::cout << "[PASS] test_export_json\n";
}

void test_export_csv() {
  std::vector<grm::MessageRecord> msgs = {
      {101, 1001, 1600000000, "Alice", "Hello World, \"quoted\"", "", ""},
      {
          102,
          1001,
          1600000005,
          "Bob",
          "Line1\nLine2",
          "media/102_doc.pdf",
          "document",
      },
  };

  const std::filesystem::path out_file = "test_export_out.csv";
  auto res = grm::Exporter::to_csv(msgs, out_file);
  TEST_ASSERT(res.has_value());
  TEST_ASSERT(std::filesystem::exists(out_file));

  std::ifstream infile(out_file);
  const std::string content((std::istreambuf_iterator<char>(infile)),
                            std::istreambuf_iterator<char>());
  TEST_ASSERT(content.contains("id,chat_id,date,sender,text"));
  TEST_ASSERT(content.contains("Alice"));
  TEST_ASSERT(content.contains("media/102_doc.pdf"));

  std::filesystem::remove(out_file);
  std::cout << "[PASS] test_export_csv\n";
}

void test_export_html_and_xss_escaping() {
  std::vector<grm::MessageRecord> msgs = {
      {
          201,
          -100999,
          1700000000,
          "<script>alert('xss')</script>",
          "Tom & Jerry \"quoted\" <img src=x onerror=alert(1)> 'single'",
          "media/201_photo.png",
          "photo",
      },
      {
          202,
          -100999,
          1700000060,
          "Bob",
          "PDF attachment",
          "media/202_report.pdf",
          "document",
      },
      {
          203,
          -100999,
          1700000120,
          "Eve",
          "Bad link test",
          "javascript:alert(1)",
          "document",
      },
  };

  std::ostringstream oss;
  grm::Exporter::write_html(msgs, oss);
  const std::string html = oss.str();

  TEST_ASSERT(html.contains("<!DOCTYPE html>"));
  TEST_ASSERT(html.contains("<html lang=\"en\">"));
  TEST_ASSERT(html.contains("<style>"));
  TEST_ASSERT(!html.contains("<script>alert"));
  TEST_ASSERT(!html.contains("<img src=x onerror=alert(1)>"));
  TEST_ASSERT(!html.contains("href=\"javascript:alert(1)\""));
  TEST_ASSERT(
      html.contains("&lt;script&gt;alert(&#39;xss&#39;)&lt;/script&gt;"));
  TEST_ASSERT(html.contains("Tom &amp; Jerry &quot;quoted&quot; &lt;img "
                            "src=x onerror=alert(1)&gt; &#39;single&#39;"));
  TEST_ASSERT(html.contains("2023-11-14 22:13:20 UTC"));
  TEST_ASSERT(html.contains("<img src=\"media/201_photo.png\""));
  TEST_ASSERT(html.contains("<a href=\"media/202_report.pdf\">Attachment: "
                            "media/202_report.pdf</a>"));
  TEST_ASSERT(html.contains("[unsafe media path omitted]"));

  const std::filesystem::path out_file = "test_export_out.html";
  auto file_res = grm::Exporter::to_html(msgs, out_file);
  TEST_ASSERT(file_res.has_value());
  TEST_ASSERT(std::filesystem::exists(out_file));
  std::filesystem::remove(out_file);

  std::cout << "[PASS] test_export_html_and_xss_escaping\n";
}

void test_export_txt() {
  std::vector<grm::MessageRecord> msgs = {
      {301, -1001, 1700000000, "Alice", "First message", "", ""},
      {302, -1001, 1700000060, "Bob", "", "media/302_voice.ogg", "voice"},
      {
          303,
          -1001,
          1700000120,
          "Charlie",
          "See attached",
          "media/303_spec.pdf",
          "document",
      },
  };

  std::ostringstream oss;
  grm::Exporter::write_txt(msgs, oss);
  const std::string txt = oss.str();

  TEST_ASSERT(
      txt.contains("[2023-11-14 22:13:20] Alice (301): First message\n"));
  TEST_ASSERT(txt.contains(
      "[2023-11-14 22:14:20] Bob (302): [media: media/302_voice.ogg]\n"));
  TEST_ASSERT(
      txt.contains("[2023-11-14 22:15:20] Charlie (303): See attached [media: "
                   "media/303_spec.pdf]\n"));

  const std::filesystem::path out_file = "test_export_out.txt";
  auto file_res = grm::Exporter::to_txt(msgs, out_file);
  TEST_ASSERT(file_res.has_value());
  TEST_ASSERT(std::filesystem::exists(out_file));
  std::filesystem::remove(out_file);

  std::cout << "[PASS] test_export_txt\n";
}

void test_export_cli_validation_and_dry_run() {
  grm::Config cfg;
  grm::App app(cfg);

  // Invalid format rejected with Usage
  auto bad_fmt = app.run({"msg", "export", "-f", "xml", "-100123"});
  TEST_ASSERT(!bad_fmt.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  // Invalid --since / --until order
  auto bad_dates = app.run({
      "msg",
      "export",
      "--since",
      "2026-06-01",
      "--until",
      "2026-01-01",
      "-100123",
  });
  TEST_ASSERT(!bad_dates.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  TEST_ASSERT(
      bad_dates.error().contains("--since cannot be later than --until"));

  // Invalid regex on -F / --filter and --sender
  auto bad_filter = app.run({"msg", "export", "-F", "[unclosed", "-100123"});
  TEST_ASSERT(!bad_filter.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto bad_sender =
      app.run({"msg", "export", "--sender", "(unclosed", "-100123"});
  TEST_ASSERT(!bad_sender.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  // Missing --with-media directory
  auto bad_media = app.run({"msg", "export", "--with-media=", "-100123"});
  TEST_ASSERT(!bad_media.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  // Valid formats & flags pass validation and reach auth check
  for (const auto &valid_args : std::vector<std::vector<std::string>>{
           {
               "msg",
               "export",
               "-f",
               "html",
               "--since",
               "1d",
               "--until",
               "now",
               "-F",
               "release",
               "--sender",
               "alice",
               "--with-media",
               "/tmp/m",
               "-r",
               "-100123",
           },
           {"msg", "export", "-f", "txt", "-o", "out.txt", "-100123"},
       }) {
    auto res = app.run(valid_args);
    TEST_ASSERT(!res.has_value());
    TEST_ASSERT(res.error().contains("api_id") ||
                res.error().contains("credentials"));
  }

  // Dry-run mode succeeds without TDLib auth and without creating media dir
  grm::CliOptions dry_opts;
  dry_opts.dry_run = true;
  dry_opts.format = grm::fmt::OutputFormat::Json;
  grm::App dry_app(cfg, dry_opts);
  const std::filesystem::path dry_media_dir = "test_export_dry_media_dir";
  std::filesystem::remove_all(dry_media_dir);
  auto dry_res = dry_app.run({
      "msg",
      "export",
      "-f",
      "html",
      "-o",
      "chat.html",
      "--since",
      "2026-01-01",
      "--until",
      "2026-02-01",
      "-F",
      "hello",
      "--sender",
      "bob",
      "--with-media",
      dry_media_dir.string(),
      "-r",
      "-100123",
  });
  TEST_ASSERT(dry_res.has_value());
  TEST_ASSERT(*dry_res == 0);
  TEST_ASSERT(!std::filesystem::exists(dry_media_dir));

  std::cout << "[PASS] test_export_cli_validation_and_dry_run\n";
}

int main() {
  std::cout << "Running Exporter unit tests...\n";
  test_export_json();
  test_export_csv();
  test_export_html_and_xss_escaping();
  test_export_txt();
  test_export_cli_validation_and_dry_run();
  std::cout << "All Exporter tests passed successfully.\n";
  return 0;
}
