// TestChatCrud validates [FUNC-002] (Chat & Group CRUD Payload Generation)
#include "grm/app.hpp"
#include "grm/cmd_admin_runtime.hpp"
#include "grm/cmd_chat.hpp"
#include "grm/json_utils.hpp"
#include "grm/payloads.hpp"
#include <cstdlib>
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
  {
    auto out =
        run_chat_dry_json({"chat", "set-photo", "-100123", "/tmp/group.jpg"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "chat.set_photo");
    TEST_ASSERT(j->get_string("photo_kind").value_or("") == "static");
  }
  {
    auto out = run_chat_dry_json({"chat", "rm-photo", "-100123"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "chat.rm_photo");
    TEST_ASSERT(j->get_string("photo_kind").value_or("") == "clear");
  }
  {
    grm::Config cfg;
    grm::CliOptions opts;
    opts.dry_run = true;
    grm::App app(cfg, opts);
    auto r_sug =
        app.run({"chat", "set-photo", "--suggest", "-100123", "/tmp/a.jpg"});
    TEST_ASSERT(!r_sug.has_value() &&
                app.last_exit_code() == grm::ExitCode::Usage);
    auto r_prev = app.run({"chat", "set-photo", "--previous", "99", "12345"});
    TEST_ASSERT(!r_prev.has_value() &&
                app.last_exit_code() == grm::ExitCode::Usage);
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

// Verifies GitHub #2 (chat set-username + usernames in chat info),
// #3 (photo metadata in chat info), and #1 (community_id in chat info).
static void test_chat_set_username_and_info_rpc() {
  // Payload builder verification
  const std::string sg_req = grm::payloads::build_get_supergroup_payload(888);
  auto sg_json = grm::JsonValue::parse(sg_req);
  TEST_ASSERT(sg_json && sg_json->get_type().value_or("") == "getSupergroup" &&
              sg_json->get_int("supergroup_id").value_or(0) == 888);

  // Argument parsing validation
  grm::ChatSetUsernameOptions uopts;
  std::string err;
  TEST_ASSERT(grm::parse_chat_set_username_args(
      {"-1001234567890", "@evalinux_news"}, uopts, err));
  TEST_ASSERT(uopts.chat_id == -1001234567890LL && !uopts.clear &&
              uopts.username == "evalinux_news");

  TEST_ASSERT(grm::parse_chat_set_username_args({"--clear", "-1001234567890"},
                                                uopts, err));
  TEST_ASSERT(uopts.chat_id == -1001234567890LL && uopts.clear &&
              uopts.username.empty());

  TEST_ASSERT(grm::parse_chat_set_username_args({"-1001234567890", "--clear"},
                                                uopts, err));
  TEST_ASSERT(uopts.clear && uopts.chat_id == -1001234567890LL);

  // Negative/error parsing cases
  TEST_ASSERT(!grm::parse_chat_set_username_args({}, uopts, err));
  TEST_ASSERT(
      !grm::parse_chat_set_username_args({"-1001234567890"}, uopts, err));
  TEST_ASSERT(!grm::parse_chat_set_username_args(
      {"--clear", "-1001234567890", "extra"}, uopts, err));
  TEST_ASSERT(
      !grm::parse_chat_set_username_args({"-1001234567890", "@"}, uopts, err));
  TEST_ASSERT(!grm::parse_chat_set_username_args({"0", "valid"}, uopts, err));
  TEST_ASSERT(!grm::parse_chat_set_username_args(
      {"--unknown", "-1001234567890", "valid"}, uopts, err));

  // Dry-run CLI execution without auth
  {
    auto out = run_chat_dry_json(
        {"chat", "set-username", "-1001000000888", "@evalinux_news"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("status").value_or("") == "dry_run");
    TEST_ASSERT(j->get_string("action").value_or("") == "chat.set_username");
    TEST_ASSERT(j->get_bool("dry_run").value_or(false));
    TEST_ASSERT(j->get_string("username").value_or("") == "evalinux_news");
    TEST_ASSERT(!j->get_bool("clear").value_or(true));
  }
  {
    auto out = run_chat_dry_json(
        {"chat", "set-username", "--clear", "-1001000000888"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "chat.set_username");
    TEST_ASSERT(j->get_bool("clear").value_or(false));
    TEST_ASSERT(j->get_string("username").value_or("nonempty").empty());
  }

  // Mocked TDLib RPC execution for set-username and chat info
  grm::Config cfg;
  grm::CliOptions json_opts;
  json_opts.format = grm::fmt::OutputFormat::Json;
  grm::AdminRuntime rt{
      .client = nullptr,
      .config = &cfg,
      .options = &json_opts,
      .ensure_authenticated = []
      -> std::expected<grm::TdClient *, grm::AdminError> { return nullptr; },
      .ensure_chat_loaded = [](int64_t) {},
      .print_help = [](std::string_view, std::string_view) {},
      .read_password =
          [](std::string_view) -> std::expected<std::string, grm::AdminError> {
        return std::string{};
      },
      .resolve_sender_info =
          [](const grm::JsonValue &) { return grm::SenderInfo{}; },
      .lookup_community = nullptr,
  };

  std::vector<std::pair<std::string, std::string>> calls;
  grm::admin_detail::ScopedRpcOverride rpc(
      [&calls](
          const std::string &method, std::string_view payload,
          double) -> std::
                      expected<grm::JsonValue, std::string> {
                        calls.emplace_back(method, std::string(payload));
                        if (method == "getChat") {
                          auto req = grm::JsonValue::parse(payload);
                          const int64_t cid =
                              req ? req->get_int("chat_id").value_or(0) : 0;
                          if (cid == -1001000000888LL) {
                            return *grm::JsonValue::parse(
                                R"({"@type":"chat","id":-1001000000888,"title":"EVALinux News","type":{"@type":"chatTypeSupergroup","supergroup_id":1000000888,"is_channel":true},"photo":{"@type":"chatPhotoInfo","small":{"@type":"file","id":11},"big":{"@type":"file","id":22},"has_animation":false,"is_personal":false},"unread_count":0,"is_marked_as_unread":false,"view_as_topics":false,"has_protected_content":false})");
                          }
                          if (cid == -1002000000999LL) {
                            return *grm::JsonValue::parse(
                                R"({"@type":"chat","id":-1002000000999,"title":"No Photo Channel","type":{"@type":"chatTypeSupergroup","supergroup_id":2000000999,"is_channel":true},"unread_count":0,"is_marked_as_unread":false,"view_as_topics":false,"has_protected_content":false})");
                          }
                          return *grm::JsonValue::parse(
                              R"({"@type":"chat","id":-555,"title":"Basic Team","type":{"@type":"chatTypeBasicGroup","basic_group_id":555},"photo":{"@type":"chatPhotoInfo","small":{"@type":"file","id":31},"big":{"@type":"file","id":32}},"unread_count":0,"is_marked_as_unread":false,"view_as_topics":false,"has_protected_content":false})");
                        }
                        if (method == "getSupergroup") {
                          auto req = grm::JsonValue::parse(payload);
                          const int64_t sid =
                              req ? req->get_int("supergroup_id").value_or(0)
                                  : 0;
                          if (sid == 1000000888LL) {
                            return *grm::JsonValue::parse(
                                R"({"@type":"supergroup","id":1000000888,"usernames":{"@type":"usernames","active_usernames":["evalinux_news","evalinux"],"disabled_usernames":[],"editable_username":"evalinux_news"}})");
                          }
                          return *grm::JsonValue::parse(
                              R"({"@type":"supergroup","id":2000000999})");
                        }
                        if (method == "getSupergroupFullInfo") {
                          auto req = grm::JsonValue::parse(payload);
                          const int64_t sid =
                              req ? req->get_int("supergroup_id").value_or(0)
                                  : 0;
                          if (sid == 1000000888LL) {
                            return *grm::JsonValue::parse(
                                R"({"@type":"supergroupFullInfo","community_id":777001,"description":"Official","member_count":42,"photo":{"@type":"chatPhoto","id":"-900112233","sizes":[{"@type":"photoSize","type":"a","width":160,"height":160,"photo":{"@type":"file","id":11}},{"@type":"photoSize","type":"c","width":640,"height":640,"photo":{"@type":"file","id":22}}]}})");
                          }
                          return *grm::JsonValue::parse(
                              R"({"@type":"supergroupFullInfo","community_id":0,"description":"","member_count":5})");
                        }
                        if (method == "getBasicGroupFullInfo") {
                          return *grm::JsonValue::parse(
                              R"({"@type":"basicGroupFullInfo","description":"Legacy","members":[],"photo":{"@type":"chatPhoto","id":"-444555","sizes":[{"@type":"photoSize","type":"c","width":512,"height":512,"photo":{"@type":"file","id":32}}]}})");
                        }
                        return *grm::JsonValue::parse(R"({"@type":"ok"})");
                      });

  // Live set-username on supergroup
  {
    grm::ChatSetUsernameOptions live_opts{
        .chat_id = -1001000000888LL,
        .username = "evalinux_news",
        .clear = false,
    };
    ChatCoutCapture cap;
    auto res = grm::execute_chat_set_username(rt, live_opts);
    TEST_ASSERT(res.has_value() && *res == 0);
    auto j = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(j && j->get_string("status").value_or("") == "success");
    TEST_ASSERT(j->get_string("action").value_or("") == "chat.set_username");
    TEST_ASSERT(j->get_int("supergroup_id").value_or(0) == 1000000888LL);
    TEST_ASSERT(j->get_string("username").value_or("") == "evalinux_news");
    TEST_ASSERT(calls.back().first == "setSupergroupUsername");
    auto sent = grm::JsonValue::parse(calls.back().second);
    TEST_ASSERT(sent &&
                sent->get_int("supergroup_id").value_or(0) == 1000000888LL &&
                sent->get_string("username").value_or("") == "evalinux_news");
  }

  // Live set-username --clear
  {
    grm::ChatSetUsernameOptions clear_opts{
        .chat_id = -1001000000888LL,
        .username = "",
        .clear = true,
    };
    ChatCoutCapture cap;
    auto res = grm::execute_chat_set_username(rt, clear_opts);
    TEST_ASSERT(res.has_value() && *res == 0);
    TEST_ASSERT(calls.back().first == "setSupergroupUsername");
    auto sent = grm::JsonValue::parse(calls.back().second);
    TEST_ASSERT(sent && sent->get_string("username").value_or("x").empty());
  }

  // Basic group rejected for set-username
  {
    grm::ChatSetUsernameOptions basic_opts{
        .chat_id = -555,
        .username = "basicteam",
        .clear = false,
    };
    auto res = grm::execute_chat_set_username(rt, basic_opts);
    TEST_ASSERT(!res.has_value() && res.error().code == grm::ExitCode::Usage);
  }

  // chat info on supergroup exposes username, usernames, has_photo, photo_id,
  // photo_file_id, and community_id
  {
    ChatCoutCapture cap;
    auto res = grm::execute_chat_info(rt, -1001000000888LL);
    TEST_ASSERT(res.has_value() && *res == 0);
    auto j = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("username").value_or("") == "evalinux_news");
    const auto unames = j->get_array("usernames");
    TEST_ASSERT(unames.size() == 2 &&
                unames[0].as_string().value_or("") == "evalinux_news" &&
                unames[1].as_string().value_or("") == "evalinux");
    TEST_ASSERT(j->get_bool("has_photo").value_or(false));
    TEST_ASSERT(j->get_string("photo_id").value_or("") == "-900112233");
    TEST_ASSERT(j->get_int("photo_file_id").value_or(0) == 22);
    TEST_ASSERT(j->get_int("community_id").value_or(0) == 777001);
  }

  // chat info on supergroup without photo, username, or community
  {
    ChatCoutCapture cap;
    auto res = grm::execute_chat_info(rt, -1002000000999LL);
    TEST_ASSERT(res.has_value() && *res == 0);
    auto j = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(!j->get_bool("has_photo").value_or(true));
    TEST_ASSERT(!j->get_string("photo_id").has_value());
    TEST_ASSERT(!j->get_int("photo_file_id").has_value());
    TEST_ASSERT(!j->get_string("username").has_value());
    TEST_ASSERT(!j->get_int("community_id").has_value());
  }

  // chat info on basic group exposes photo metadata
  {
    ChatCoutCapture cap;
    auto res = grm::execute_chat_info(rt, -555);
    TEST_ASSERT(res.has_value() && *res == 0);
    auto j = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_bool("has_photo").value_or(false));
    TEST_ASSERT(j->get_string("photo_id").value_or("") == "-444555");
    TEST_ASSERT(j->get_int("photo_file_id").value_or(0) == 32);
  }

  std::cout << "[PASS] test_chat_set_username_and_info_rpc\n";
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
  test_chat_set_username_and_info_rpc();
  std::cout << "All Chat CRUD unit tests passed successfully.\n";
  return 0;
}
