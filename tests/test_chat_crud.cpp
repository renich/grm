// TestChatCrud validates [FUNC-002] (Chat & Group CRUD Payload Generation)
#include "grm/app.hpp"
#include "grm/json_utils.hpp"
#include "grm/payloads.hpp"
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>

static void test_assert(bool condition, const char *msg, int line) {
  if (!condition) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << '\n';
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

void test_create_group_payload() {
  std::string payload =
      grm::payloads::build_create_group_payload("Dev Team Chat");
  TEST_ASSERT(payload.contains("createNewBasicGroupChat"));
  TEST_ASSERT(payload.contains("Dev Team Chat"));
  std::cout << "[PASS] test_create_group_payload\n";
}

void test_create_channel_payload() {
  std::string payload = grm::payloads::build_create_channel_payload(
      "Announcements", "Official updates");
  TEST_ASSERT(payload.contains("createNewSupergroupChat"));
  TEST_ASSERT(payload.contains("Announcements"));
  TEST_ASSERT(payload.contains("Official updates"));
  TEST_ASSERT(payload.contains("\"is_channel\": true"));
  std::cout << "[PASS] test_create_channel_payload\n";
}

void test_set_chat_title_payload() {
  std::string payload = grm::payloads::build_set_chat_title_payload(
      -1001789902965, "New Chat Name");
  TEST_ASSERT(payload.contains("setChatTitle"));
  TEST_ASSERT(payload.contains("-1001789902965"));
  TEST_ASSERT(payload.contains("New Chat Name"));
  std::cout << "[PASS] test_set_chat_title_payload\n";
}

void test_pin_message_payload() {
  std::string payload =
      grm::payloads::build_pin_chat_message_payload(-1001789902965, 3145728);
  TEST_ASSERT(payload.contains("pinChatMessage"));
  TEST_ASSERT(payload.contains("-1001789902965"));
  TEST_ASSERT(payload.contains("3145728"));
  std::cout << "[PASS] test_pin_message_payload\n";
}

void test_unpin_chat_message_payload() {
  std::string payload =
      grm::payloads::build_unpin_chat_message_payload(-1001789902965, 3145728);
  TEST_ASSERT(payload.contains("unpinChatMessage"));
  TEST_ASSERT(payload.contains("-1001789902965"));
  TEST_ASSERT(payload.contains("3145728"));

  std::string all_payload =
      grm::payloads::build_unpin_all_chat_messages_payload(-1001789902965);
  TEST_ASSERT(all_payload.contains("unpinAllChatMessages"));
  TEST_ASSERT(all_payload.contains("-1001789902965"));
  std::cout << "[PASS] test_unpin_chat_message_payload\n";
}

void test_chat_cli_validation() {
  grm::Config cfg;
  grm::App app(cfg);

  auto r1 = app.run({"chat", "create", "invalid_kind", "My Chat"});
  TEST_ASSERT(!r1.has_value());
  TEST_ASSERT(r1.error().contains("Invalid chat kind"));

  auto r2 = app.run({"chat", "create", "group", "My Group", "--public"});
  TEST_ASSERT(!r2.has_value());
  TEST_ASSERT(r2.error().contains("username"));

  auto r3 = app.run({"chat", "create", "group", "My Group", "--unknown"});
  TEST_ASSERT(!r3.has_value());
  TEST_ASSERT(r3.error().contains("Unknown option"));

  auto r4 = app.run({"chat", "ls", "-F"});
  TEST_ASSERT(!r4.has_value());
  TEST_ASSERT(r4.error().contains("Missing value"));

  auto r5 = app.run({"chat", "ls", "-F", "abc"});
  TEST_ASSERT(!r5.has_value());
  TEST_ASSERT(r5.error().contains("Invalid folder ID"));

  auto r6 = app.run({"chat", "ls", "-n", "0"});
  TEST_ASSERT(!r6.has_value());
  TEST_ASSERT(r6.error().contains("positive integer"));

  auto r7 = app.run({"chat", "ls", "-f", "-F"});
  TEST_ASSERT(!r7.has_value());
  TEST_ASSERT(r7.error().contains("api_id") ||
              r7.error().contains("credentials"));

  auto r8 = app.run({"chat", "ls", "-f", "--folder=abc"});
  TEST_ASSERT(!r8.has_value());
  TEST_ASSERT(r8.error().contains("api_id") ||
              r8.error().contains("credentials"));

  auto r9 = app.run({"chat", "ls", "--", "-F"});
  TEST_ASSERT(!r9.has_value());
  TEST_ASSERT(r9.error().contains("api_id") ||
              r9.error().contains("credentials"));
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Auth);

  // Stage 2: ls --archived + --folder conflict
  auto r10 = app.run({"chat", "ls", "--archived", "--folder", "1"});
  TEST_ASSERT(!r10.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  // Stage 2: ls --archived --unread --sort asc reaches auth
  auto r11 = app.run({"chat", "ls", "--archived", "--unread", "--sort", "asc"});
  TEST_ASSERT(!r11.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Auth);

  // Stage 2: mute / unread / create / info validation exit codes
  auto r12 = app.run({"chat", "mute", "-1001", "--for", "invalid_dur"});
  TEST_ASSERT(!r12.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r13 = app.run({"chat", "mute", "-1001", "--duration", "bad"});
  TEST_ASSERT(!r13.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r14 = app.run({"chat", "unread", "-1001", "--bogus"});
  TEST_ASSERT(!r14.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r15 = app.run({"chat", "delete", "-1001", "--unknown"});
  TEST_ASSERT(!r15.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  std::cout << "[PASS] test_chat_cli_validation\n";
}

struct ChatCoutCapture {
  std::ostringstream buf;
  std::streambuf *orig{nullptr};
  ChatCoutCapture() : orig(std::cout.rdbuf(buf.rdbuf())) {}
  ~ChatCoutCapture() { std::cout.rdbuf(orig); }
  ChatCoutCapture(const ChatCoutCapture &) = delete;
  ChatCoutCapture &operator=(const ChatCoutCapture &) = delete;
  ChatCoutCapture(ChatCoutCapture &&) = delete;
  ChatCoutCapture &operator=(ChatCoutCapture &&) = delete;
};

static std::string run_chat_dry_json(const std::vector<std::string> &args) {
  grm::Config cfg;
  grm::CliOptions opts;
  opts.format = grm::fmt::OutputFormat::Json;
  opts.dry_run = true;
  grm::App app(cfg, opts);

  ChatCoutCapture cap;
  auto res = app.run(args);
  TEST_ASSERT(res.has_value() && *res == 0);
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Ok);
  return cap.buf.str();
}

void test_chat_dry_run_mutations() {
  {
    auto out = run_chat_dry_json({
        "chat",
        "create",
        "group",
        "Eng Hub",
        "--forum",
        "--public",
        "enghub",
        "--description",
        "Core channel",
    });
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("status").value_or("") == "dry_run");
    TEST_ASSERT(j->get_string("action").value_or("") == "chat.create");
    TEST_ASSERT(j->get_bool("dry_run").value_or(false));
    TEST_ASSERT(out.contains("enghub"));
    TEST_ASSERT(out.contains("Core channel"));
  }
  {
    auto out = run_chat_dry_json({"chat", "delete", "-100123", "--revoke"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "chat.delete");
    TEST_ASSERT(j->get_bool("revoke").value_or(false));
  }
  {
    auto out = run_chat_dry_json({"chat", "leave", "-100123"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "chat.leave");
  }
  {
    auto out = run_chat_dry_json({"chat", "archive", "-100123"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "chat.archive");
  }
  {
    auto out = run_chat_dry_json({"chat", "unarchive", "-100123"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "chat.unarchive");
  }
  {
    auto out = run_chat_dry_json({"chat", "mute", "-100123", "--for", "2h"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "chat.mute");
    TEST_ASSERT(j->get_int("mute_for").value_or(0) == 7200);
  }
  {
    auto out =
        run_chat_dry_json({"chat", "mute", "-100123", "--duration", "forever"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "chat.mute");
    TEST_ASSERT(j->get_int("mute_for").value_or(0) > 86400);
  }
  {
    auto out = run_chat_dry_json({"chat", "unmute", "-100123"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "chat.unmute");
  }
  {
    auto out = run_chat_dry_json({"chat", "unread", "-100123", "--clear"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "chat.unread");
    TEST_ASSERT(!j->get_bool("is_marked_as_unread").value_or(true));
  }
  {
    auto out = run_chat_dry_json({"chat", "unread", "-100123"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_bool("is_marked_as_unread").value_or(false));
  }
  std::cout << "[PASS] test_chat_dry_run_mutations\n";
}

static void test_chat_info_cli_validation() {
  grm::Config cfg;
  grm::CliOptions opts;
  opts.dry_run = false;
  grm::App app(cfg, opts);

  {
    auto r = app.run({"chat", "info"});
    TEST_ASSERT(!r.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  }
  {
    auto r = app.run({"chat", "info", "-100123", "extra"});
    TEST_ASSERT(!r.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  }
  {
    auto r = app.run({"chat", "info", "-100123", "--unknown"});
    TEST_ASSERT(!r.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  }
  {
    auto r = app.run({"chat", "info", "-100123"});
    TEST_ASSERT(!r.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Auth);
  }
  {
    auto r = app.run({"chat", "ls", "--folder", "not_a_number"});
    TEST_ASSERT(!r.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  }
  std::cout << "[PASS] test_chat_info_cli_validation\n";
}

int main() {
  std::cout << "Running Chat CRUD unit tests...\n";
  test_create_group_payload();
  test_create_channel_payload();
  test_set_chat_title_payload();
  test_pin_message_payload();
  test_unpin_chat_message_payload();
  test_chat_cli_validation();
  test_chat_dry_run_mutations();
  test_chat_info_cli_validation();
  std::cout << "All Chat CRUD unit tests passed successfully.\n";
  return 0;
}
