// TestMsgCrud validates [FUNC-003] (Message Edit & Delete Operations)
#include "grm/app.hpp"
#include "grm/payloads.hpp"
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

static void test_assert(bool condition, const char *msg, int line) {
  if (!condition) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << '\n';
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

void test_edit_message_payload() {
  std::string payload = grm::payloads::build_edit_message_payload(
      -1001789902965, 3145728,
      R"({"@type":"formattedText","text":"Updated text message content","entities":[]})");
  TEST_ASSERT(payload.contains("editMessageText"));
  TEST_ASSERT(payload.contains("-1001789902965"));
  TEST_ASSERT(payload.contains("3145728"));
  TEST_ASSERT(payload.contains("Updated text message content"));
  std::cout << "[PASS] test_edit_message_payload\n";
}

void test_delete_messages_payload() {
  std::string payload = grm::payloads::build_delete_messages_payload(
      -1001789902965, {3145728}, true);
  TEST_ASSERT(payload.contains("deleteMessages"));
  TEST_ASSERT(payload.contains("\"revoke\": true"));
  TEST_ASSERT(payload.contains("[3145728]"));
  std::cout << "[PASS] test_delete_messages_payload\n";
}

void test_send_reply_to_payload() {
  std::string payload = grm::payloads::build_send_message_reply_payload(
      -1001789902965, 42,
      R"({"@type":"formattedText","text":"Replying to message","entities":[]})");
  TEST_ASSERT(payload.contains("sendMessage"));
  TEST_ASSERT(payload.contains("inputMessageReplyToMessage"));
  TEST_ASSERT(payload.contains("\"message_id\": 42"));
  std::cout << "[PASS] test_send_reply_to_payload\n";
}

void test_forward_messages_payload() {
  std::string payload = grm::payloads::build_forward_messages_payload(
      -1001789902965, -1001234567890, {101, 102}, 5, true, true);
  TEST_ASSERT(payload.contains("forwardMessages"));
  TEST_ASSERT(payload.contains("-1001789902965"));
  TEST_ASSERT(payload.contains("-1001234567890"));
  TEST_ASSERT(payload.contains("101, 102"));
  TEST_ASSERT(payload.contains("\"send_copy\": true"));
  TEST_ASSERT(payload.contains("\"remove_caption\": true"));
  TEST_ASSERT(payload.contains("\"forum_topic_id\": 5"));
  std::cout << "[PASS] test_forward_messages_payload\n";
}

void test_parse_markdown_payload() {
  std::string payload = grm::payloads::build_parse_markdown_payload(
      "Hello **bold** and __italic__!");
  TEST_ASSERT(payload.contains("parseMarkdown"));
  TEST_ASSERT(payload.contains("Hello **bold** and __italic__!"));
  TEST_ASSERT(payload.contains("\"entities\": []"));
  std::cout << "[PASS] test_parse_markdown_payload\n";
}

void test_parse_since_timestamp() {
  auto d1 = grm::App::parse_since_timestamp("2026-01-15");
  TEST_ASSERT(d1.has_value());
  TEST_ASSERT(*d1 == 1768435200);

  auto d2 = grm::App::parse_since_timestamp("2026-01-15T12:30:45");
  TEST_ASSERT(d2.has_value());
  TEST_ASSERT(*d2 == 1768480245);

  auto d3 = grm::App::parse_since_timestamp("2026-01-15t12:30:45");
  TEST_ASSERT(d3.has_value());
  TEST_ASSERT(*d3 == 1768480245);

  TEST_ASSERT(!grm::App::parse_since_timestamp("2026-1x-01").has_value());
  TEST_ASSERT(!grm::App::parse_since_timestamp("2026-13-01").has_value());
  TEST_ASSERT(!grm::App::parse_since_timestamp("2026-02-30").has_value());
  TEST_ASSERT(!grm::App::parse_since_timestamp("2026-01-01foo").has_value());
  TEST_ASSERT(
      !grm::App::parse_since_timestamp("9999999999999999y").has_value());
  std::cout << "[PASS] test_parse_since_timestamp\n";
}

void test_msg_cli_validation() {
  grm::Config cfg;
  grm::App app(cfg);

  auto r1 = app.run({"msg", "ls", "-n", "0", "-100123"});
  TEST_ASSERT(!r1.has_value());
  TEST_ASSERT(r1.error().contains("positive"));

  auto r2 = app.run({"msg", "ls", "-100123", "--sender"});
  TEST_ASSERT(!r2.has_value());
  TEST_ASSERT(r2.error().contains("Missing value"));

  auto r3 = app.run({"msg", "export", "-n", "0", "-100123"});
  TEST_ASSERT(!r3.has_value());
  TEST_ASSERT(r3.error().contains("positive"));

  auto r4 = app.run({"msg", "export", "-f", "xml", "-100123"});
  TEST_ASSERT(!r4.has_value());
  TEST_ASSERT(r4.error().contains("Unsupported export format"));

  auto r5 = app.run({"msg", "search", "-100123", "-n", "0", "-q", "hi"});
  TEST_ASSERT(!r5.has_value());
  TEST_ASSERT(r5.error().contains("positive"));

  auto r6 = app.run({"msg", "search", "-100123", "-q"});
  TEST_ASSERT(!r6.has_value());
  TEST_ASSERT(r6.error().contains("Missing value"));

  auto r7 = app.run({"msg", "unpin", "-100123"});
  TEST_ASSERT(!r7.has_value());
  TEST_ASSERT(r7.error().contains("-a/--all"));

  auto r8 = app.run({"msg", "unpin", "-a", "-100123", "42"});
  TEST_ASSERT(!r8.has_value());
  TEST_ASSERT(r8.error().contains("Cannot specify"));

  auto r9 = app.run({"msg", "unpin", "-100123", "bad_id"});
  TEST_ASSERT(!r9.has_value());
  TEST_ASSERT(r9.error().contains("Invalid message ID"));

  auto r10 = app.run({"msg", "send", "-100123", "--bogus"});
  TEST_ASSERT(!r10.has_value());
  TEST_ASSERT(r10.error().contains("Unknown option"));

  auto r11 = app.run({"msg", "edit", "-100123", "10", "--bogus"});
  TEST_ASSERT(!r11.has_value());
  TEST_ASSERT(r11.error().contains("Unknown option"));

  auto r12 = app.run({"msg", "forward", "--to", "-1002", "-1001"});
  TEST_ASSERT(!r12.has_value());
  TEST_ASSERT(r12.error().contains("Usage"));

  auto r13 = app.run({"msg", "ls", "-f", "--sender", "-100123"});
  TEST_ASSERT(!r13.has_value());
  TEST_ASSERT(r13.error().contains("api_id") ||
              r13.error().contains("credentials"));

  auto r14 = app.run({"msg", "ls", "-f", "--sender=", "-100123"});
  TEST_ASSERT(!r14.has_value());
  TEST_ASSERT(r14.error().contains("api_id") ||
              r14.error().contains("credentials"));

  auto r15 = app.run({"msg", "send", "-100123", "--parse-mode", "rst", "hi"});
  TEST_ASSERT(!r15.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  TEST_ASSERT(r15.error().contains("Invalid parse mode"));

  auto r16 = app.run({"msg", "send", "-100123", "--schedule", "bogus", "hi"});
  TEST_ASSERT(!r16.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  TEST_ASSERT(r16.error().contains("Invalid schedule"));

  auto r17 = app.run({"msg", "send", "-100123", "--type", "invalid", "hi"});
  TEST_ASSERT(!r17.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  TEST_ASSERT(r17.error().contains("Invalid media type"));

  auto r18 = app.run({"msg", "send", "-100123", "--ttl", "10", "--once", "hi"});
  TEST_ASSERT(!r18.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r19 = app.run({"msg", "react", "-100123", "bad_id", "thumbs_up"});
  TEST_ASSERT(!r19.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r20 = app.run({"msg", "reactions", "-100123", "10", "--limit", "0"});
  TEST_ASSERT(!r20.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r21 = app.run({"msg", "scheduled", "bad_chat"});
  TEST_ASSERT(!r21.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r22 = app.run({"msg", "read", "-100123", "bad_msg"});
  TEST_ASSERT(!r22.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r23 = app.run({"msg", "draft", "-100123", "--clear", "draft text"});
  TEST_ASSERT(!r23.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r24 = app.run({"msg", "link", "-100123", "10", "--bogus"});
  TEST_ASSERT(!r24.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r25 = app.run({"msg", "edit", "-100123", "10"});
  TEST_ASSERT(!r25.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  // Conflict: --caption + positional text or --stdin/- without --media.
  auto r26 = app.run(
      {"msg", "edit", "-100123", "10", "--caption", "cap", "positional"});
  TEST_ASSERT(!r26.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  TEST_ASSERT(r26.error().contains("--caption"));

  auto r27 =
      app.run({"msg", "edit", "-100123", "10", "--caption", "cap", "--stdin"});
  TEST_ASSERT(!r27.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r28 = app.run({"msg", "edit", "-100123", "10", "--caption", "cap", "-"});
  TEST_ASSERT(!r28.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  // Validation and auth-boundary checks for link, scheduled, and reactions.
  auto r29 = app.run({"msg", "link", "-100123"});
  TEST_ASSERT(!r29.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r30 = app.run({"msg", "link", "-100123", "10", "-t", "0"});
  TEST_ASSERT(!r30.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r31 = app.run({"msg", "scheduled", "-100123", "--bogus"});
  TEST_ASSERT(!r31.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r32 = app.run({"msg", "scheduled", "-100123", "extra"});
  TEST_ASSERT(!r32.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r33 = app.run({"msg", "reactions", "-100123"});
  TEST_ASSERT(!r33.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  for (const auto &valid_cmd : std::vector<std::vector<std::string>>{
           {"msg", "link", "--thread", "--album", "-100123", "10"},
           {"msg", "scheduled", "-100123"},
           {"msg", "reactions", "-100123", "10", "--emoji", "👍", "-n", "10"},
       }) {
    auto res = app.run(valid_cmd);
    TEST_ASSERT(!res.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Auth);
  }

  std::cout << "[PASS] test_msg_cli_validation\n";
}

namespace {

struct ScopedTempFile {
  std::filesystem::path path;
  explicit ScopedTempFile(std::filesystem::path temp_path,
                          std::string_view content = "test\n")
      : path(std::move(temp_path)) {
    std::ofstream out(path, std::ios::binary);
    out << content;
  }
  ~ScopedTempFile() {
    std::error_code ec;
    std::filesystem::remove(path, ec);
  }
  ScopedTempFile(const ScopedTempFile &) = delete;
  ScopedTempFile &operator=(const ScopedTempFile &) = delete;
  ScopedTempFile(ScopedTempFile &&) = delete;
  ScopedTempFile &operator=(ScopedTempFile &&) = delete;
};

struct ScopedCinRedirect {
  std::istringstream stream;
  std::streambuf *old{nullptr};
  explicit ScopedCinRedirect(std::string input)
      : stream(std::move(input)), old(std::cin.rdbuf(stream.rdbuf())) {}
  ~ScopedCinRedirect() { std::cin.rdbuf(old); }
  ScopedCinRedirect(const ScopedCinRedirect &) = delete;
  ScopedCinRedirect &operator=(const ScopedCinRedirect &) = delete;
  ScopedCinRedirect(ScopedCinRedirect &&) = delete;
  ScopedCinRedirect &operator=(ScopedCinRedirect &&) = delete;
};

struct ScopedCoutCapture {
  std::ostringstream stream;
  std::streambuf *old{nullptr};
  ScopedCoutCapture() : old(std::cout.rdbuf(stream.rdbuf())) {}
  ~ScopedCoutCapture() { std::cout.rdbuf(old); }
  ScopedCoutCapture(const ScopedCoutCapture &) = delete;
  ScopedCoutCapture &operator=(const ScopedCoutCapture &) = delete;
  ScopedCoutCapture(ScopedCoutCapture &&) = delete;
  ScopedCoutCapture &operator=(ScopedCoutCapture &&) = delete;
};

} // namespace

void test_msg_dry_run_and_stdin() {
  grm::Config cfg;
  grm::CliOptions dry_json_opts;
  dry_json_opts.dry_run = true;
  dry_json_opts.format = grm::fmt::OutputFormat::Json;

  {
    grm::App app(cfg, dry_json_opts);
    ScopedCoutCapture cap;
    auto res = app.run({
        "msg",
        "send",
        "-100123",
        "--parse-mode",
        "html",
        "--schedule",
        "when-online",
        "--silent",
        "--protect",
        "<b>Hello</b>",
    });
    TEST_ASSERT(res.has_value());
    TEST_ASSERT(*res == 0);
    const std::string out = cap.stream.str();
    TEST_ASSERT(out.contains("\"status\":\"dry_run\""));
    TEST_ASSERT(out.contains("\"dry_run\":true"));
    TEST_ASSERT(out.contains("\"action\":\"msg.send\""));
  }

  {
    grm::App app(cfg, dry_json_opts);
    ScopedCinRedirect cin_guard("Line from stdin");
    ScopedCoutCapture cap;
    auto res = app.run({"msg", "send", "-100123", "-"});
    TEST_ASSERT(res.has_value());
    TEST_ASSERT(*res == 0);
    TEST_ASSERT(cap.stream.str().contains("\"dry_run\":true"));
  }

  {
    ScopedTempFile photo("test_msg_crud_photo.jpg");
    ScopedTempFile clip("test_msg_crud_clip.mp4");
    grm::App app(cfg, dry_json_opts);
    ScopedCoutCapture cap;
    auto res = app.run({
        "msg",
        "send",
        "-100123",
        "-a",
        photo.path.string(),
        "-T",
        "photo",
        "--spoiler",
        "--ttl",
        "10",
        "--caption-above",
        "Secret caption",
    });
    TEST_ASSERT(res.has_value());
    TEST_ASSERT(*res == 0);

    grm::App app_album(cfg, dry_json_opts);
    auto album_res = app_album.run({
        "msg",
        "send",
        "-100123",
        "-a",
        photo.path.string(),
        "-a",
        clip.path.string(),
        "-C",
        "Album",
    });
    TEST_ASSERT(album_res.has_value());
    TEST_ASSERT(*album_res == 0);

    grm::App app_edit(cfg, dry_json_opts);
    auto edit_res = app_edit.run({
        "msg",
        "edit",
        "-100123",
        "55",
        "--media",
        photo.path.string(),
        "-T",
        "photo",
        "--caption",
        "New cap",
        "--parse-mode",
        "markdownv2",
        "--schedule",
        "now",
    });
    TEST_ASSERT(edit_res.has_value());
    TEST_ASSERT(*edit_res == 0);

    ScopedCoutCapture cap_edit_cap;
    auto cap_res = app.run(
        {"msg", "edit", "-100123", "42", "--caption", "Updated caption"});
    TEST_ASSERT(cap_res.has_value());
    TEST_ASSERT(*cap_res == 0);
    TEST_ASSERT(
        cap_edit_cap.stream.str().contains("\"edit_kind\":\"caption\""));

    ScopedTempFile edit_media("test_msg_edit_media.jpg");
    ScopedCoutCapture cap_edit_media;
    auto media_res = app.run({
        "msg",
        "edit",
        "-100123",
        "42",
        "--media",
        edit_media.path.string(),
        "--caption",
        "Explicit caption",
        "Positional caption",
    });
    TEST_ASSERT(media_res.has_value());
    TEST_ASSERT(*media_res == 0);
    TEST_ASSERT(
        cap_edit_media.stream.str().contains("\"edit_kind\":\"media\""));
  }

  for (const auto &cmd : std::vector<std::vector<std::string>>{
           {"msg", "delete", "-100123", "42"},
           {"msg", "pin", "-100123", "42", "--silent", "--only-for-self"},
           {"msg", "unpin", "-100123", "--all"},
           {
               "msg",
               "forward",
               "--to",
               "-100456",
               "-100123",
               "42",
               "--silent",
               "--schedule",
               "2h",
           },
           {"msg", "react", "-100123", "42", "--remove", "thumbs_up"},
           {"msg", "read", "-100123", "42"},
           {"msg", "draft", "-100123", "hello"},
           {"msg", "draft", "-100123", "--clear"},
       }) {
    grm::App app(cfg, dry_json_opts);
    ScopedCoutCapture cap;
    auto res = app.run(cmd);
    TEST_ASSERT(res.has_value());
    TEST_ASSERT(*res == 0);
    TEST_ASSERT(cap.stream.str().contains("\"dry_run\":true"));
  }

  std::cout << "[PASS] test_msg_dry_run_and_stdin\n";
}

void test_msg_batch_ndjson() {
  grm::Config cfg;
  grm::CliOptions dry_json_opts;
  dry_json_opts.dry_run = true;
  dry_json_opts.format = grm::fmt::OutputFormat::Json;

  {
    grm::App app(cfg, dry_json_opts);
    ScopedCinRedirect cin_guard(
        "{\"chat_id\": -100123, \"text\": \"first\"}\n"
        "{\"chat_id\": -100456, \"text\": \"second\", \"schedule\": \"1h\"}\n");
    ScopedCoutCapture cap;
    auto res = app.run({"msg", "send", "--batch"});
    TEST_ASSERT(res.has_value());
    TEST_ASSERT(*res == 0);
    TEST_ASSERT(cap.stream.str().contains("\"line\":1"));
    TEST_ASSERT(cap.stream.str().contains("\"line\":2"));
    TEST_ASSERT(cap.stream.str().contains("\"ok\":true"));
  }

  {
    grm::App app(cfg, dry_json_opts);
    ScopedCinRedirect cin_guard(
        "{\"chat_id\": -100123, \"text\": \"valid item\"}\n"
        "{\"chat_id\": -100123}\n"
        "not-valid-json\n");
    ScopedCoutCapture cap;
    auto res = app.run({"msg", "send", "--batch"});
    TEST_ASSERT(!res.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::PartialBatch);
    TEST_ASSERT(res.error().contains("1/3 succeeded, 2 failed"));
    TEST_ASSERT(cap.stream.str().contains("\"ok\":true"));
    TEST_ASSERT(cap.stream.str().contains("\"ok\":false"));
  }

  {
    ScopedTempFile att1("test_batch_att1.txt");
    ScopedTempFile att2("test_batch_att2.txt");
    grm::App app(cfg, dry_json_opts);
    ScopedCinRedirect cin_guard(std::format(
        "{{\"chat_id\": -100123, \"text\": \"single\", "
        "\"attachments\": [\"{}\"]}}\n"
        "{{\"chat_id\": -100456, \"caption\": \"album\", "
        "\"attachments\": [\"{}\", \"{}\"]}}\n",
        att1.path.string(), att1.path.string(), att2.path.string()));
    ScopedCoutCapture cap;
    auto res = app.run({"msg", "send", "--batch"});
    TEST_ASSERT(res.has_value());
    TEST_ASSERT(*res == 0);
    TEST_ASSERT(cap.stream.str().contains("\"mode\":\"document\""));
    TEST_ASSERT(cap.stream.str().contains("\"mode\":\"album\""));
  }

  {
    grm::App app(cfg, dry_json_opts);
    ScopedCinRedirect cin_guard(
        "{\"chat_id\": -100123, \"text\": \"bad mode\", "
        "\"parse_mode\": \"invalid_mode\"}\n");
    ScopedCoutCapture cap;
    auto res = app.run({"msg", "send", "--batch"});
    TEST_ASSERT(!res.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
    TEST_ASSERT(cap.stream.str().contains("\"ok\":false"));
    TEST_ASSERT(cap.stream.str().contains("Invalid parse_mode in batch item"));
  }

  std::cout << "[PASS] test_msg_batch_ndjson\n";
}

int main() {
  std::cout << "Running Message CRUD unit tests...\n";
  test_edit_message_payload();
  test_delete_messages_payload();
  test_send_reply_to_payload();
  test_forward_messages_payload();
  test_parse_markdown_payload();
  test_parse_since_timestamp();
  test_msg_cli_validation();
  test_msg_dry_run_and_stdin();
  test_msg_batch_ndjson();
  std::cout << "All Message CRUD unit tests passed successfully.\n";
  return 0;
}
