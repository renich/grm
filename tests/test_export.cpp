/// @file test_export.cpp
/// @brief Unit tests for Exporter (JSON/CSV/HTML/TXT, strict parsing, URI
/// allowlist, CSP header, symlink-safe media copy) and `msg export` CLI
/// validation (`[FUNC-006]`).
#include "grm/app.hpp"
#include "grm/exporter.hpp"
#include "grm/json_utils.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <unistd.h>

static void test_assert(bool cond, const char *msg, int line) {
  if (!cond) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << '\n';
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

void test_export_json() {
  std::vector<grm::MessageRecord> msgs = {
      {101, 1001, 1600000000, "Alice", "Hello \"World\"\nLine2", "", ""},
      {102, 1001, 1600000005, "Bob", "Hi Alice!", "media/102_pic.jpg", "photo"},
  };

  const std::filesystem::path out_file = "test_export_out.json";
  auto res = grm::Exporter::to_json(msgs, out_file);
  TEST_ASSERT(res.has_value());
  TEST_ASSERT(std::filesystem::exists(out_file));

  std::ifstream infile(out_file);
  const std::string content((std::istreambuf_iterator<char>(infile)),
                            std::istreambuf_iterator<char>());
  auto parsed = grm::JsonValue::parse(content);
  TEST_ASSERT(parsed.has_value());
  TEST_ASSERT(parsed->is_array());
  const auto items = parsed->as_array();
  TEST_ASSERT(items.size() == 2);
  TEST_ASSERT(items[0].get_int("id") == 101);
  TEST_ASSERT(items[0].get_string("sender") == "Alice");
  TEST_ASSERT(items[0].get_string("text") == "Hello \"World\"\nLine2");
  TEST_ASSERT(!items[0].get_string("media_path").has_value());
  TEST_ASSERT(items[1].get_int("id") == 102);
  TEST_ASSERT(items[1].get_string("media_path") == "media/102_pic.jpg");
  TEST_ASSERT(items[1].get_string("media_type") == "photo");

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
  const std::string expected =
      "id,chat_id,date,sender,text,media_path,media_type\n"
      "101,1001,1600000000,Alice,\"Hello World, \"\"quoted\"\"\",,\n"
      "102,1001,1600000005,Bob,\"Line1\nLine2\",media/102_doc.pdf,document\n";
  TEST_ASSERT(content == expected);

  std::filesystem::remove(out_file);
  std::cout << "[PASS] test_export_csv\n";
}

void test_export_html_and_xss_escaping() {
  TEST_ASSERT(grm::Exporter::is_safe_media_href("media/201_photo.png"));
  TEST_ASSERT(grm::Exporter::is_safe_media_href("sub/dir/report_1.pdf"));
  for (const auto *unsafe : {
           "",
           "javascript:alert(1)",
           "  JaVaScRiPt:alert(1)",
           "vbscript:msgbox(1)",
           "data:text/html,<script>alert(1)</script>",
           "//evil.com/pixel.png",
           "https://evil.com/pixel.png",
           "http://127.0.0.1/secret",
           "file:///etc/passwd",
           "../secret.png",
           "media/../secret.png",
           "/etc/passwd",
           "media\\pic.png",
           "media/a\nb.png",
       }) {
    TEST_ASSERT(!grm::Exporter::is_safe_media_href(unsafe));
  }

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
      {
          204,
          -100999,
          1700000180,
          "Mallory",
          "Bypass link test",
          "//evil.com/tracker.png",
          "photo",
      },
      {
          205,
          -100999,
          1700000240,
          "Mallory",
          "Mixed case scheme",
          "  VbScRiPt:msgbox(1)",
          "document",
      },
  };

  std::ostringstream oss;
  grm::Exporter::write_html(msgs, oss);
  const std::string html = oss.str();

  TEST_ASSERT(html.contains("<!DOCTYPE html>"));
  TEST_ASSERT(html.contains("<html lang=\"en\">"));
  TEST_ASSERT(html.contains("http-equiv=\"Content-Security-Policy\""));
  TEST_ASSERT(html.contains("default-src 'none'"));
  TEST_ASSERT(html.contains("<style>"));
  TEST_ASSERT(!html.contains("<script>alert"));
  TEST_ASSERT(!html.contains("<img src=x onerror=alert(1)>"));
  TEST_ASSERT(!html.contains("javascript:"));
  TEST_ASSERT(!html.contains("//evil.com/tracker.png"));
  TEST_ASSERT(!html.contains("VbScRiPt:"));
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

void test_export_media_symlink_safety() {
  const auto temp_dir = std::filesystem::temp_directory_path() /
                        ("grm_export_sym_" + std::to_string(::getpid()));
  std::filesystem::remove_all(temp_dir);
  std::filesystem::create_directories(temp_dir);

  const auto src_file = temp_dir / "source.bin";
  {
    std::ofstream out(src_file);
    out << "NEW_MEDIA_BYTES";
  }
  const auto victim_file = temp_dir / "victim.txt";
  {
    std::ofstream out(victim_file);
    out << "ORIGINAL_VICTIM";
  }

  const auto media_dir = temp_dir / "media";
  std::filesystem::create_directories(media_dir);
  const auto dest_symlink = media_dir / "1_photo.jpg";
  std::filesystem::create_symlink(victim_file, dest_symlink);

  // 1. Pre-existing symlink at destination must be rejected; victim untouched
  auto sym_res =
      grm::Exporter::copy_media_safely(src_file, media_dir, "1_photo.jpg");
  TEST_ASSERT(!sym_res.has_value());
  TEST_ASSERT(sym_res.error().contains("symlink"));
  {
    std::ifstream in(victim_file);
    const std::string body((std::istreambuf_iterator<char>(in)),
                           std::istreambuf_iterator<char>());
    TEST_ASSERT(body == "ORIGINAL_VICTIM");
  }

  // 2. Symlink media directory must be rejected
  const auto sym_dir = temp_dir / "sym_media";
  std::filesystem::create_directory_symlink(media_dir, sym_dir);
  auto dir_res =
      grm::Exporter::copy_media_safely(src_file, sym_dir, "2_photo.jpg");
  TEST_ASSERT(!dir_res.has_value());
  TEST_ASSERT(dir_res.error().contains("symlink"));

  // 3. Traversal filename rejected
  auto trav_res =
      grm::Exporter::copy_media_safely(src_file, media_dir, "../escape.jpg");
  TEST_ASSERT(!trav_res.has_value());

  // 4. Clean regular destination succeeds
  auto ok_res =
      grm::Exporter::copy_media_safely(src_file, media_dir, "3_photo.jpg");
  TEST_ASSERT(ok_res.has_value());
  TEST_ASSERT(std::filesystem::exists(*ok_res));

  std::filesystem::remove_all(temp_dir);
  std::cout << "[PASS] test_export_media_symlink_safety\n";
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
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Auth);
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
  test_export_media_symlink_safety();
  test_export_cli_validation_and_dry_run();
  std::cout << "All Exporter tests passed successfully.\n";
  return 0;
}
