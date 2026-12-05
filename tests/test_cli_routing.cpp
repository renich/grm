#include "grm/app.hpp"
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

static void test_assert(bool cond, const char *msg, int line) {
  if (!cond) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << '\n';
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

int main() {
  std::cout << "Running test_cli_routing...\n";

  grm::Config cfg;
  grm::App app(cfg);

  // Test 1: Empty command returns 0 and prints top-level usage
  auto res1 = app.run({});
  TEST_ASSERT(res1.has_value());
  TEST_ASSERT(*res1 == 0);

  // Test 2: Global help flag returns 0
  auto res2 = app.run({"--help"});
  TEST_ASSERT(res2.has_value());
  TEST_ASSERT(*res2 == 0);

  // Test 2b: Global version flag returns 0
  auto res2b = app.run({"--version"});
  TEST_ASSERT(res2b.has_value());
  TEST_ASSERT(*res2b == 0);

  auto res2c = app.run({"-V"});
  TEST_ASSERT(res2c.has_value());
  TEST_ASSERT(*res2c == 0);

  // Test 3: Chat command without subcommand returns 0 (prints chat help)
  auto res3 = app.run({"chat"});
  TEST_ASSERT(res3.has_value());
  TEST_ASSERT(*res3 == 0);

  // Test 4: Chat command with --help returns 0
  auto res4 = app.run({"chat", "--help"});
  TEST_ASSERT(res4.has_value());
  TEST_ASSERT(*res4 == 0);

  // Test 5: Chat command with invalid subcommand returns unexpected error
  auto res5 = app.run({"chat", "invalid_subcmd"});
  TEST_ASSERT(!res5.has_value());
  TEST_ASSERT(res5.error().contains("Unknown chat subcommand: invalid_subcmd"));

  // Test 6: Msg command with invalid subcommand returns unexpected error
  auto res6 = app.run({"msg", "invalid_subcmd"});
  TEST_ASSERT(!res6.has_value());
  TEST_ASSERT(res6.error().contains("Unknown msg subcommand: invalid_subcmd"));

  // Test 6b: Msg unpin --help returns 0
  auto res6b = app.run({"msg", "unpin", "--help"});
  TEST_ASSERT(res6b.has_value());
  TEST_ASSERT(*res6b == 0);

  // Test 6c: Msg forward --help returns 0
  auto res6c = app.run({"msg", "forward", "--help"});
  TEST_ASSERT(res6c.has_value());
  TEST_ASSERT(*res6c == 0);

  // Test 6d: Msg forward missing arguments returns unexpected error
  auto res6d = app.run({"msg", "forward"});
  TEST_ASSERT(!res6d.has_value());
  TEST_ASSERT(res6d.error().contains("Usage: grm msg forward"));

  // Test 6e: Msg forward invalid numerical parameter returns unexpected error
  auto res6e = app.run({"msg", "forward", "abc", "def"});
  TEST_ASSERT(!res6e.has_value());
  TEST_ASSERT(res6e.error().contains("Invalid numerical parameter: abc"));

  // Test 7: Topic command with invalid subcommand returns unexpected error
  auto res7 = app.run({"topic", "invalid_subcmd"});
  TEST_ASSERT(!res7.has_value());
  TEST_ASSERT(
      res7.error().contains("Unknown topic subcommand: invalid_subcmd"));

  // Test 8: File command with invalid subcommand returns unexpected error
  auto res8 = app.run({"file", "invalid_subcmd"});
  TEST_ASSERT(!res8.has_value());
  TEST_ASSERT(res8.error().contains("Unknown file subcommand: invalid_subcmd"));

  // Test 9: Unknown top-level command returns unexpected error
  auto res9 = app.run({"unknown_command"});
  TEST_ASSERT(!res9.has_value());
  TEST_ASSERT(res9.error().contains("Unknown command: unknown_command"));

  // Test 10: -H/--help=all master help returns 0
  auto res10a = app.run({"-H"});
  TEST_ASSERT(res10a.has_value());
  TEST_ASSERT(*res10a == 0);

  auto res10b = app.run({"--help=all"});
  TEST_ASSERT(res10b.has_value());
  TEST_ASSERT(*res10b == 0);

  // Test 11: Gibberish command strings return unexpected error
  auto res11a = app.run({"12345_gibberish_#$%^"});
  TEST_ASSERT(!res11a.has_value());
  TEST_ASSERT(res11a.error().contains("Unknown command"));

  auto res11b = app.run({"chat", "gibberish_action"});
  TEST_ASSERT(!res11b.has_value());
  TEST_ASSERT(res11b.error().contains("Unknown chat subcommand"));

  auto res11c = app.run({"completion", "invalid_shell"});
  TEST_ASSERT(!res11c.has_value());
  TEST_ASSERT(res11c.error().contains("Unsupported shell: invalid_shell"));

  // Test 12: Logout command with --help returns 0
  auto res12a = app.run({"logout", "--help"});
  TEST_ASSERT(res12a.has_value());
  TEST_ASSERT(*res12a == 0);

  auto res12b = app.run({"logout", "-h"});
  TEST_ASSERT(res12b.has_value());
  TEST_ASSERT(*res12b == 0);

  // Test 13: Story commands routing and help
  auto res13a = app.run({"story"});
  TEST_ASSERT(res13a.has_value());
  TEST_ASSERT(*res13a == 0);

  auto res13b = app.run({"story", "--help"});
  TEST_ASSERT(res13b.has_value());
  TEST_ASSERT(*res13b == 0);

  const std::vector<std::string> story_subcmds = {
      "post", "edit",  "ls",    "delete",  "info",    "viewers",
      "pin",  "unpin", "react", "privacy", "stealth",
  };
  for (const auto &sub : story_subcmds) {
    auto res_help = app.run({"story", sub, "--help"});
    TEST_ASSERT(res_help.has_value());
    TEST_ASSERT(*res_help == 0);
  }

  auto res13c = app.run({"story", "invalid_story_subcmd"});
  TEST_ASSERT(!res13c.has_value());
  TEST_ASSERT(res13c.error().contains(
      "Unknown story subcommand: invalid_story_subcmd"));

  // Test 14: Status commands routing and help
  auto res14a = app.run({"status"});
  TEST_ASSERT(res14a.has_value());
  TEST_ASSERT(*res14a == 0);

  auto res14b = app.run({"status", "--help"});
  TEST_ASSERT(res14b.has_value());
  TEST_ASSERT(*res14b == 0);

  const std::vector<std::string> status_subcmds = {"ls", "set", "clear"};
  for (const auto &sub : status_subcmds) {
    auto res_help = app.run({"status", sub, "--help"});
    TEST_ASSERT(res_help.has_value());
    TEST_ASSERT(*res_help == 0);
  }

  // Test 15: Chat, Folder, Search subcommand help checks
  const std::vector<std::string> chat_subcmds = {
      "ls",       "create",       "info",      "set-title",
      "set-desc", "set-username", "set-photo", "get-photo",
      "rm-photo", "pin",          "unpin",     "delete",
  };
  for (const auto &sub : chat_subcmds) {
    auto res_help = app.run({"chat", sub, "--help"});
    TEST_ASSERT(res_help.has_value());
    TEST_ASSERT(*res_help == 0);
  }

  const std::vector<std::string> folder_subcmds = {
      "ls",
      "create",
      "edit",
      "delete",
  };
  for (const auto &sub : folder_subcmds) {
    auto res_help = app.run({"folder", sub, "--help"});
    TEST_ASSERT(res_help.has_value());
    TEST_ASSERT(*res_help == 0);
  }

  const std::vector<std::string> search_subcmds = {
      "chats",      "supergroups", "channels", "msgs",     "users",    "files",
      "supergroup", "groups",      "channel",  "messages", "contacts",
  };
  for (const auto &sub : search_subcmds) {
    auto res_help = app.run({"search", sub, "--help"});
    TEST_ASSERT(res_help.has_value());
    TEST_ASSERT(*res_help == 0);
  }

  const std::vector<std::string> completion_subcmds = {"bash", "zsh", "fish"};
  for (const auto &sub : completion_subcmds) {
    auto res_help = app.run({"completion", sub, "--help"});
    TEST_ASSERT(res_help.has_value());
    TEST_ASSERT(*res_help == 0);
  }

  // Test 16: Stdout content verification for subcommand help isolation
  {
    std::stringstream buffer;
    std::streambuf *old = std::cout.rdbuf(buffer.rdbuf());
    auto res_story_ls = app.run({"story", "ls", "--help"});
    std::cout.rdbuf(old);
    TEST_ASSERT(res_story_ls.has_value() && *res_story_ls == 0);
    std::string out = buffer.str();
    TEST_ASSERT(out.contains("Usage: grm story ls"));
    TEST_ASSERT(out.contains("--pinned"));
    TEST_ASSERT(!out.contains("grm story post"));
  }

  // Test 17: Login option validation and credential fast-fail
  {
    auto bad_flag = app.run({"login", "--unknown-flag"});
    TEST_ASSERT(!bad_flag.has_value());
    TEST_ASSERT(bad_flag.error().contains("Unknown login option"));

    auto missing_phone = app.run({"login", "--phone"});
    TEST_ASSERT(!missing_phone.has_value());
    TEST_ASSERT(missing_phone.error().contains("Missing value"));

    auto no_creds = app.run({"login", "--qr"});
    TEST_ASSERT(!no_creds.has_value());
    TEST_ASSERT(no_creds.error().contains("api_id") ||
                no_creds.error().contains("credentials"));
  }

  // Test 18: Semantic ExitCode classification and Stage 1/2 routing
  {
    TEST_ASSERT(grm::App::classify_error("Unknown command: foo") ==
                grm::ExitCode::Usage);
    TEST_ASSERT(grm::App::classify_error("Not authenticated. Run login") ==
                grm::ExitCode::Auth);
    TEST_ASSERT(grm::App::classify_error("Request timeout after 10s") ==
                grm::ExitCode::Timeout);
    TEST_ASSERT(grm::App::classify_error("TDLib returned error") ==
                grm::ExitCode::TdError);
    TEST_ASSERT(grm::App::classify_error("Partial batch failure") ==
                grm::ExitCode::PartialBatch);

    TEST_ASSERT(app.run({"auth", "--help"}).value_or(-1) == 0);
    TEST_ASSERT(app.run({"config", "--help"}).value_or(-1) == 0);
    TEST_ASSERT(app.run({"doctor", "--help"}).value_or(-1) == 0);

    auto unknown = app.run({"nonexistent-cmd"});
    TEST_ASSERT(!unknown.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

    auto missing_pw_file = app.run({"login", "--password-file"});
    TEST_ASSERT(!missing_pw_file.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

    auto pw_stdin_no_creds = app.run({"login", "--password-stdin"});
    TEST_ASSERT(!pw_stdin_no_creds.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Auth);

    // Stage 2 stub routing verification
    for (const auto &cmd_pair : std::vector<std::vector<std::string>>{
             {"chat", "leave"},
             {"chat", "archive"},
             {"chat", "unarchive"},
             {"chat", "mute"},
             {"chat", "unmute"},
             {"chat", "unread"},
             {"msg", "react"},
             {"msg", "reactions"},
             {"msg", "scheduled"},
             {"msg", "read"},
             {"msg", "draft"},
             {"msg", "link"},
             {"folder", "info"},
             {"folder", "invite"},
             {"topic", "link"},
             {"file", "info"},
             {"file", "upload"},
             {"status", "current"},
         }) {
      auto r = app.run(cmd_pair);
      TEST_ASSERT(!r.has_value());
      TEST_ASSERT(!r.error().contains("Unknown"));
    }
  }

  // Test 19: Stage 3 routing for daemon, watch, msg tail, member, invite,
  // user, and session
  {
    TEST_ASSERT(app.run({"daemon"}).value_or(-1) == 0);
    TEST_ASSERT(app.run({"daemon", "--help"}).value_or(-1) == 0);
    for (const auto &sub : {"run", "start", "stop", "status", "systemd"}) {
      TEST_ASSERT(app.run({"daemon", sub, "--help"}).value_or(-1) == 0);
    }
    auto daemon_bad = app.run({"daemon", "bogus"});
    TEST_ASSERT(!daemon_bad.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

    {
      std::stringstream buf;
      std::streambuf *old = std::cout.rdbuf(buf.rdbuf());
      auto unit_res = app.run({"daemon", "systemd"});
      std::cout.rdbuf(old);
      TEST_ASSERT(unit_res.has_value() && *unit_res == 0);
      TEST_ASSERT(buf.str().contains("ExecStart=/usr/bin/grm"));
      TEST_ASSERT(buf.str().contains("daemon run"));
    }

    TEST_ASSERT(app.run({"watch", "--help"}).value_or(-1) == 0);
    auto watch_bad = app.run({"watch", "--bogus-flag"});
    TEST_ASSERT(!watch_bad.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

    auto watch_auth = app.run({"watch", "-t", "message", "-n", "1"});
    TEST_ASSERT(!watch_auth.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Auth);

    {
      std::stringstream buf;
      std::streambuf *old = std::cout.rdbuf(buf.rdbuf());
      auto tail_help = app.run({"msg", "tail", "--help"});
      std::cout.rdbuf(old);
      TEST_ASSERT(tail_help.has_value() && *tail_help == 0);
      TEST_ASSERT(buf.str().contains("Usage: grm msg tail"));
    }
    auto tail_bad = app.run({"msg", "tail", "--timeout", "0"});
    TEST_ASSERT(!tail_bad.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

    auto tail_auth = app.run({"msg", "tail", "-t", "message"});
    TEST_ASSERT(!tail_auth.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Auth);

    TEST_ASSERT(app.run({"member"}).value_or(-1) == 0);
    TEST_ASSERT(app.run({"member", "--help"}).value_or(-1) == 0);
    for (const auto &sub : {
             "ls",
             "info",
             "add",
             "ban",
             "unban",
             "kick",
             "promote",
             "restrict",
             "tag",
             "transfer-owner",
             "audit-log",
         }) {
      TEST_ASSERT(app.run({"member", sub, "--help"}).value_or(-1) == 0);
    }
    auto member_bad = app.run({"member", "bogus"});
    TEST_ASSERT(!member_bad.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

    TEST_ASSERT(app.run({"invite"}).value_or(-1) == 0);
    TEST_ASSERT(app.run({"invite", "--help"}).value_or(-1) == 0);
    for (const auto &sub : {
             "ls",
             "create",
             "edit",
             "revoke",
             "check",
             "join",
             "requests",
             "approve",
             "deny",
         }) {
      TEST_ASSERT(app.run({"invite", sub, "--help"}).value_or(-1) == 0);
    }
    auto invite_bad = app.run({"invite", "bogus"});
    TEST_ASSERT(!invite_bad.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

    TEST_ASSERT(app.run({"user"}).value_or(-1) == 0);
    TEST_ASSERT(app.run({"user", "--help"}).value_or(-1) == 0);
    for (const auto &sub : {
             "contacts",
             "add-contact",
             "rm-contact",
             "import-contacts",
             "info",
             "photos",
             "set-photo",
             "rm-photo",
             "block",
             "unblock",
             "blocked",
             "saved-tags",
             "saved-tag-label",
             "saved-search",
         }) {
      TEST_ASSERT(app.run({"user", sub, "--help"}).value_or(-1) == 0);
    }
    auto user_bad = app.run({"user", "bogus"});
    TEST_ASSERT(!user_bad.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

    TEST_ASSERT(app.run({"session"}).value_or(-1) == 0);
    TEST_ASSERT(app.run({"session", "--help"}).value_or(-1) == 0);
    for (const auto &sub : {"ls", "terminate", "terminate-others"}) {
      TEST_ASSERT(app.run({"session", sub, "--help"}).value_or(-1) == 0);
    }
    auto session_bad = app.run({"session", "bogus"});
    TEST_ASSERT(!session_bad.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

    TEST_ASSERT(app.run({"community"}).value_or(-1) == 0);
    TEST_ASSERT(app.run({"community", "--help"}).value_or(-1) == 0);
    for (const auto &sub : {
             "ls",
             "info",
             "create",
             "set-name",
             "set-photo",
             "chats",
             "add-chat",
             "rm-chat",
             "requests",
             "approve",
             "deny",
             "delete",
         }) {
      TEST_ASSERT(app.run({"community", sub, "--help"}).value_or(-1) == 0);
    }
    auto comm_bad = app.run({"community", "bogus"});
    TEST_ASSERT(!comm_bad.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  }

  // Test 7: login usage codes, --dry-run on login/logout, auth whoami,
  // and parse_formatted_text contracts
  {
    grm::Config creds_cfg;
    creds_cfg.api_id = 12345;
    creds_cfg.api_hash = "secret123";
    creds_cfg.db_dir =
        std::filesystem::temp_directory_path() / "grm_test_cli_dry_run_db";
    std::filesystem::remove_all(creds_cfg.db_dir);
    std::filesystem::create_directories(creds_cfg.db_dir);

    // Missing --phone value must report ExitCode::Usage
    {
      grm::App creds_app(creds_cfg);
      auto r_missing = creds_app.run({"login", "--phone"});
      TEST_ASSERT(!r_missing.has_value());
      TEST_ASSERT(creds_app.last_exit_code() == grm::ExitCode::Usage);
    }

    // login --dry-run emits MutationResult without starting TDLib
    {
      grm::CliOptions dry_opts;
      dry_opts.dry_run = true;
      dry_opts.format = grm::fmt::OutputFormat::Json;
      grm::App dry_login_app(creds_cfg, dry_opts);
      std::ostringstream oss;
      auto *old_buf = std::cout.rdbuf(oss.rdbuf());
      auto r = dry_login_app.run({"login", "--qr"});
      std::cout.rdbuf(old_buf);
      TEST_ASSERT(r.has_value() && *r == 0);
      TEST_ASSERT(oss.str().contains(R"("action":"auth.login")"));
      TEST_ASSERT(oss.str().contains(R"("dry_run":true)"));
      TEST_ASSERT(oss.str().contains(R"("method":"qr")"));
    }

    // logout --dry-run & auth logout --dry-run preserve db_dir
    {
      grm::CliOptions dry_opts;
      dry_opts.dry_run = true;
      dry_opts.format = grm::fmt::OutputFormat::Json;
      grm::App dry_logout_app(creds_cfg, dry_opts);

      std::ostringstream oss;
      auto *old_buf = std::cout.rdbuf(oss.rdbuf());
      auto r1 = dry_logout_app.run({"logout"});
      auto r2 = dry_logout_app.run({"auth", "logout"});
      std::cout.rdbuf(old_buf);
      TEST_ASSERT(r1.has_value() && *r1 == 0);
      TEST_ASSERT(r2.has_value() && *r2 == 0);
      TEST_ASSERT(oss.str().contains(R"("action":"auth.logout")"));
      TEST_ASSERT(oss.str().contains(R"("dry_run":true)"));
      TEST_ASSERT(std::filesystem::exists(creds_cfg.db_dir));
    }

    // auth whoami --help & validation
    {
      grm::App whoami_app(creds_cfg);
      TEST_ASSERT(whoami_app.run({"auth", "whoami", "--help"}).value_or(-1) ==
                  0);
      auto r_bad = whoami_app.run({"auth", "whoami", "--unknown"});
      TEST_ASSERT(!r_bad.has_value());
      TEST_ASSERT(whoami_app.last_exit_code() == grm::ExitCode::Usage);
    }

    // parse_formatted_text("plain") returns raw formattedText; html/markdownv2
    // propagate errors when TDLib client is unavailable instead of silent
    // plain fallback
    {
      grm::App parse_app(creds_cfg);
      auto plain_res =
          parse_app.parse_formatted_text("Hello *world*!", "plain");
      TEST_ASSERT(plain_res.has_value());
      TEST_ASSERT(plain_res->get_type() == "formattedText");
      TEST_ASSERT(plain_res->get_string("text") == "Hello *world*!");
      TEST_ASSERT(plain_res->get_array("entities").empty());

      auto html_res = parse_app.parse_formatted_text("<b>Hello</b>", "html");
      TEST_ASSERT(!html_res.has_value());
      auto md2_res = parse_app.parse_formatted_text("Hello!", "markdownv2");
      TEST_ASSERT(!md2_res.has_value());
    }

    std::filesystem::remove_all(creds_cfg.db_dir);
  }

  std::cout << "test_cli_routing passed successfully!\n";
  return 0;
}
