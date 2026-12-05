#include "grm/command_registry.hpp"
#include <cstdlib>
#include <iostream>
#include <string>

static void test_assert(bool cond, const char *msg, int line) {
  if (!cond) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << '\n';
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

int main() {
  const auto &registry = grm::CommandRegistry::get_instance();

  // Test 1: Global help screen rendering
  std::string global_help = registry.render_global_help();
  TEST_ASSERT(!global_help.empty());
  TEST_ASSERT(global_help.contains("grm: Telegram CLI client"));
  TEST_ASSERT(global_help.contains("Commands:"));

  // Test 2: Subcommand help screen rendering for 'file'
  std::string file_help = registry.render_command_help("file");
  TEST_ASSERT(!file_help.empty());
  TEST_ASSERT(file_help.contains("grm file get"));
  // Test 2b: Subcommand help screen rendering for 'login'
  std::string login_help = registry.render_command_help("login");
  TEST_ASSERT(!login_help.empty());
  TEST_ASSERT(login_help.contains("--phone"));
  TEST_ASSERT(login_help.contains("--qr"));

  // Test 3: Command overview help screen rendering for 'msg'
  std::string msg_help = registry.render_command_help("msg");
  TEST_ASSERT(!msg_help.empty());
  TEST_ASSERT(msg_help.contains("grm msg unpin"));
  TEST_ASSERT(msg_help.contains("Run 'grm msg <subcommand> --help'"));

  // Test 3a: Dedicated subcommand help screen rendering for 'msg unpin'
  std::string msg_unpin_help = registry.render_subcommand_help("msg", "unpin");
  TEST_ASSERT(!msg_unpin_help.empty());
  TEST_ASSERT(msg_unpin_help.contains("Usage: grm msg unpin"));
  TEST_ASSERT(msg_unpin_help.contains("--all"));

  // Test 3a2: Dedicated subcommand help screen rendering for 'msg forward'
  std::string msg_forward_help =
      registry.render_subcommand_help("msg", "forward");
  TEST_ASSERT(!msg_forward_help.empty());
  TEST_ASSERT(msg_forward_help.contains("Usage: grm msg forward"));
  TEST_ASSERT(msg_forward_help.contains("--from"));
  TEST_ASSERT(msg_forward_help.contains("--copy"));
  TEST_ASSERT(msg_forward_help.contains("--remove-caption"));

  // Test 3b: Dedicated subcommand help screen rendering for 'story ls'
  std::string story_ls_help = registry.render_subcommand_help("story", "ls");
  TEST_ASSERT(!story_ls_help.empty());
  TEST_ASSERT(story_ls_help.contains("Usage: grm story ls"));
  TEST_ASSERT(story_ls_help.contains("--pinned"));
  TEST_ASSERT(story_ls_help.contains("--all"));
  TEST_ASSERT(story_ls_help.contains("--chat"));

  // Test 3c: Dedicated subcommand help screen rendering for 'status set'
  std::string status_set_help =
      registry.render_subcommand_help("status", "set");
  TEST_ASSERT(!status_set_help.empty());
  TEST_ASSERT(status_set_help.contains("Usage: grm status set"));
  TEST_ASSERT(status_set_help.contains("--emoji"));
  TEST_ASSERT(status_set_help.contains("--duration"));

  // Test 3d: Subcommand help screen rendering for 'logout'
  std::string logout_help = registry.render_command_help("logout");
  TEST_ASSERT(!logout_help.empty());
  TEST_ASSERT(logout_help.contains("grm logout"));
  TEST_ASSERT(logout_help.contains("Log out from Telegram"));

  // Test 4: Bash completion script rendering
  std::string bash_comp = registry.render_completion("bash");
  TEST_ASSERT(!bash_comp.empty());
  TEST_ASSERT(bash_comp.contains("_grm_completions()"));
  TEST_ASSERT(bash_comp.contains("--type"));

  // Test 5: Zsh completion script rendering
  std::string zsh_comp = registry.render_completion("zsh");
  TEST_ASSERT(!zsh_comp.empty());
  TEST_ASSERT(zsh_comp.contains("#compdef grm"));
  TEST_ASSERT(zsh_comp.contains("jsonl"));
  TEST_ASSERT(!zsh_comp.contains("1:subcommand:(login)"));
  TEST_ASSERT(!zsh_comp.contains("1:subcommand:(logout)"));

  // Test 6: Fish completion & render_all_help single-command & global opts
  std::string fish_comp = registry.render_completion("fish");
  TEST_ASSERT(!fish_comp.empty());
  TEST_ASSERT(!fish_comp.contains("__fish_seen_subcommand_from login"));
  TEST_ASSERT(!fish_comp.contains("__fish_seen_subcommand_from logout"));

  std::string all_help = registry.render_all_help();
  TEST_ASSERT(!all_help.empty());
  TEST_ASSERT(all_help.contains("grm login"));
  TEST_ASSERT(!all_help.contains("grm login login"));
  TEST_ASSERT(all_help.contains("grm logout"));
  TEST_ASSERT(!all_help.contains("grm logout logout"));
  TEST_ASSERT(all_help.contains("-p, -P, --pretty"));
  TEST_ASSERT(all_help.contains("jsonl"));
  TEST_ASSERT(all_help.contains("-N, --name-format"));
  TEST_ASSERT(all_help.contains("-u, --username"));
  TEST_ASSERT(all_help.contains("--full-name"));

  TEST_ASSERT(global_help.contains("-p, -P, --pretty"));
  TEST_ASSERT(global_help.contains("jsonl"));
  TEST_ASSERT(global_help.contains("-N, --name-format"));
  TEST_ASSERT(global_help.contains("-u, --username"));
  TEST_ASSERT(global_help.contains("--full-name"));

  // Test 7: JSON global help rendering (compact vs pretty)
  std::string compact_json = registry.render_global_help_json(false);
  TEST_ASSERT(!compact_json.empty());
  TEST_ASSERT(compact_json.contains("\"program\":\"grm\""));
  TEST_ASSERT(compact_json.contains("\"global_options\""));
  TEST_ASSERT(compact_json.contains("-p, -P"));
  // Compact output must not contain pretty-print indentation newlines before
  // keys
  TEST_ASSERT(!compact_json.contains("{\n  \"program\""));

  std::string pretty_json = registry.render_global_help_json(true);
  TEST_ASSERT(!pretty_json.empty());
  TEST_ASSERT(pretty_json.contains("{\n  \"program\": \"grm\""));

  // Test 8: JSON command help rendering for 'chat'
  std::string chat_json = registry.render_command_help_json("chat", false);
  TEST_ASSERT(!chat_json.empty());
  TEST_ASSERT(chat_json.contains("\"command\":\"chat\""));
  TEST_ASSERT(chat_json.contains("\"subcommands\""));

  // Test 8b: JSON subcommand help rendering for 'story post'
  std::string story_post_json =
      registry.render_subcommand_help_json("story", "post", false);
  TEST_ASSERT(!story_post_json.empty());
  TEST_ASSERT(story_post_json.contains("\"command\":\"story\""));
  TEST_ASSERT(story_post_json.contains("\"subcommand\":\"post\""));
  TEST_ASSERT(story_post_json.contains("\"--privacy\""));

  // Test 8c: JSON subcommand help rendering for 'msg forward'
  std::string msg_forward_json =
      registry.render_subcommand_help_json("msg", "forward", false);
  TEST_ASSERT(!msg_forward_json.empty());
  TEST_ASSERT(msg_forward_json.contains("\"command\":\"msg\""));
  TEST_ASSERT(msg_forward_json.contains("\"subcommand\":\"forward\""));
  TEST_ASSERT(msg_forward_json.contains("\"--from\""));
  TEST_ASSERT(msg_forward_json.contains("\"--copy\""));

  // Test 9: JSON all master help rendering (-H/--help=all)
  std::string all_json_compact = registry.render_all_help_json(false);
  TEST_ASSERT(!all_json_compact.empty());
  TEST_ASSERT(all_json_compact.contains("\"program\":\"grm\""));
  TEST_ASSERT(all_json_compact.contains("\"commands\""));
  TEST_ASSERT(all_json_compact.contains("-p, -P"));

  std::string all_json_pretty = registry.render_all_help_json(true);
  TEST_ASSERT(!all_json_pretty.empty());
  TEST_ASSERT(all_json_pretty.contains("{\n  \"program\": \"grm\""));
  TEST_ASSERT(all_json_pretty.contains("\"name\": \"auth\""));
  TEST_ASSERT(all_json_pretty.contains("\"name\": \"config\""));
  TEST_ASSERT(all_json_pretty.contains("\"name\": \"doctor\""));
  TEST_ASSERT(all_json_pretty.contains("--profile"));
  TEST_ASSERT(all_json_pretty.contains("--dry-run"));
  TEST_ASSERT(all_json_pretty.contains("--fields"));

  // Test 10: Completion output covers Stage 1 & Stage 2 commands/options
  std::string bash_v11 = registry.render_completion("bash");
  TEST_ASSERT(bash_v11.contains("--profile"));
  TEST_ASSERT(bash_v11.contains("--dry-run"));
  TEST_ASSERT(bash_v11.contains("--fields"));
  TEST_ASSERT(bash_v11.contains("doctor"));
  TEST_ASSERT(bash_v11.contains("whoami"));
  TEST_ASSERT(bash_v11.contains("react"));
  TEST_ASSERT(bash_v11.contains("archive"));

  std::string zsh_v11 = registry.render_completion("zsh");
  TEST_ASSERT(zsh_v11.contains("--profile"));
  TEST_ASSERT(zsh_v11.contains("whoami"));
  TEST_ASSERT(zsh_v11.contains("invite"));

  std::string fish_v11 = registry.render_completion("fish");
  TEST_ASSERT(fish_v11.contains("-l profile"));
  TEST_ASSERT(fish_v11.contains("-l dry-run"));
  TEST_ASSERT(fish_v11.contains("-n 'not __grm_cmd >/dev/null'"));
  TEST_ASSERT(fish_v11.contains("whoami"));

  // Test 11: Stage 3 & Phase 12 registry specs for all 21 commands
  for (const auto *cmd : {
           "auth",      "login",  "logout",     "config", "doctor", "daemon",
           "watch",     "chat",   "msg",        "topic",  "file",   "folder",
           "community", "search", "member",     "invite", "user",   "session",
           "story",     "status", "completion",
       }) {
    TEST_ASSERT(global_help.contains(cmd));
    TEST_ASSERT(all_help.contains(std::string(cmd) + ": "));
    TEST_ASSERT(
        all_json_pretty.contains(std::string(R"("name": ")") + cmd + "\""));
  }

  TEST_ASSERT(global_help.contains("--daemon"));
  TEST_ASSERT(global_help.contains("--no-daemon"));
  TEST_ASSERT(all_help.contains("--daemon"));
  TEST_ASSERT(all_help.contains("--no-daemon"));
  TEST_ASSERT(all_json_pretty.contains("--daemon"));
  TEST_ASSERT(all_json_pretty.contains("--no-daemon"));

  const std::string daemon_help = registry.render_command_help("daemon");
  TEST_ASSERT(daemon_help.contains("grm daemon run"));
  TEST_ASSERT(daemon_help.contains("grm daemon start"));
  TEST_ASSERT(daemon_help.contains("grm daemon stop"));
  TEST_ASSERT(daemon_help.contains("grm daemon status"));
  TEST_ASSERT(daemon_help.contains("grm daemon systemd"));

  const std::string watch_help = registry.render_command_help("watch");
  TEST_ASSERT(watch_help.contains("Usage: grm watch"));
  TEST_ASSERT(watch_help.contains("--exec"));
  TEST_ASSERT(watch_help.contains("--timeout"));
  TEST_ASSERT(watch_help.contains("--type"));

  const std::string msg_tail_help =
      registry.render_subcommand_help("msg", "tail");
  TEST_ASSERT(msg_tail_help.contains("Usage: grm msg tail"));
  TEST_ASSERT(msg_tail_help.contains("--exec"));

  const std::string msg_export_help =
      registry.render_subcommand_help("msg", "export");
  TEST_ASSERT(msg_export_help.contains("markdown"));
  TEST_ASSERT(msg_export_help.contains("html"));
  TEST_ASSERT(msg_export_help.contains("txt"));
  TEST_ASSERT(msg_export_help.contains("--since"));
  TEST_ASSERT(msg_export_help.contains("--until"));
  TEST_ASSERT(msg_export_help.contains("--filter"));
  TEST_ASSERT(msg_export_help.contains("--sender"));
  TEST_ASSERT(msg_export_help.contains("--with-media"));

  const std::string search_help = registry.render_command_help("search");
  TEST_ASSERT(search_help.contains("--stream"));
  TEST_ASSERT(search_help.contains("--type"));
  TEST_ASSERT(search_help.contains("--offset"));
  const std::string search_chats_help =
      registry.render_subcommand_help("search", "chats");
  TEST_ASSERT(search_chats_help.contains("bot"));
  TEST_ASSERT(search_chats_help.contains("channel"));
  TEST_ASSERT(search_chats_help.contains("--stream"));

  const std::string config_help = registry.render_command_help("config");
  TEST_ASSERT(config_help.contains("daemon_auto_start"));

  const std::string member_help = registry.render_command_help("member");
  TEST_ASSERT(member_help.contains("grm member ls"));
  TEST_ASSERT(member_help.contains("grm member info"));
  TEST_ASSERT(member_help.contains("grm member add"));
  TEST_ASSERT(member_help.contains("grm member ban"));
  TEST_ASSERT(member_help.contains("grm member unban"));
  TEST_ASSERT(member_help.contains("grm member kick"));
  TEST_ASSERT(member_help.contains("grm member promote"));
  TEST_ASSERT(member_help.contains("grm member restrict"));
  TEST_ASSERT(member_help.contains("grm member tag"));
  TEST_ASSERT(member_help.contains("transfer-owner"));
  TEST_ASSERT(member_help.contains("audit-log"));
  TEST_ASSERT(
      registry.render_subcommand_help("member", "ls").contains("--topic"));
  TEST_ASSERT(
      registry.render_subcommand_help("member", "tag").contains("--clear"));
  TEST_ASSERT(registry.render_subcommand_help("member", "transfer-owner")
                  .contains("--password-stdin"));

  const std::string invite_help = registry.render_command_help("invite");
  TEST_ASSERT(invite_help.contains("grm invite ls"));
  TEST_ASSERT(invite_help.contains("grm invite create"));
  TEST_ASSERT(invite_help.contains("grm invite edit"));
  TEST_ASSERT(invite_help.contains("grm invite revoke"));
  TEST_ASSERT(invite_help.contains("grm invite check"));
  TEST_ASSERT(invite_help.contains("grm invite join"));
  TEST_ASSERT(invite_help.contains("requests"));
  TEST_ASSERT(invite_help.contains("approve"));
  TEST_ASSERT(invite_help.contains("deny"));
  TEST_ASSERT(
      registry.render_subcommand_help("invite", "ls").contains("--creator"));
  TEST_ASSERT(registry.render_subcommand_help("invite", "edit")
                  .contains("--no-request"));

  const std::string user_help = registry.render_command_help("user");
  TEST_ASSERT(user_help.contains("grm user contacts"));
  TEST_ASSERT(user_help.contains("add-contact"));
  TEST_ASSERT(user_help.contains("[--phone <number>]"));
  TEST_ASSERT(user_help.contains("rm-contact"));
  TEST_ASSERT(user_help.contains("import-contacts"));
  TEST_ASSERT(user_help.contains("grm user info"));
  TEST_ASSERT(user_help.contains("grm user photos"));
  TEST_ASSERT(user_help.contains("grm user set-photo"));
  TEST_ASSERT(user_help.contains("grm user rm-photo"));
  TEST_ASSERT(user_help.contains("grm user block"));
  TEST_ASSERT(user_help.contains("grm user unblock"));
  TEST_ASSERT(user_help.contains("grm user blocked"));
  TEST_ASSERT(user_help.contains("saved-tags"));
  TEST_ASSERT(user_help.contains("saved-tag-label"));
  TEST_ASSERT(user_help.contains("[<emoji>] [<label>]"));
  TEST_ASSERT(user_help.contains("saved-search"));
  TEST_ASSERT(
      registry.render_subcommand_help("user", "block").contains("--stories"));
  TEST_ASSERT(registry.render_subcommand_help("user", "saved-search")
                  .contains("--from-message"));

  const std::string session_help = registry.render_command_help("session");
  TEST_ASSERT(session_help.contains("grm session ls"));
  TEST_ASSERT(session_help.contains("grm session terminate"));
  TEST_ASSERT(session_help.contains("terminate-others"));

  const std::string chat_help = registry.render_command_help("chat");
  TEST_ASSERT(chat_help.contains("grm chat set-username"));
  TEST_ASSERT(chat_help.contains("grm chat get-photo"));
  TEST_ASSERT(registry.render_subcommand_help("chat", "set-username")
                  .contains("--clear"));
  TEST_ASSERT(
      registry.render_subcommand_help("chat", "get-photo").contains("--small"));
  TEST_ASSERT(
      registry.render_subcommand_help("chat", "get-photo").contains("--big"));

  const std::string comm_help = registry.render_command_help("community");
  for (const auto *sub : {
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
    TEST_ASSERT(comm_help.contains(std::string("grm community ") + sub));
  }
  TEST_ASSERT(registry.render_completion("bash").contains("community"));
  TEST_ASSERT(registry.render_completion("zsh").contains("community"));
  TEST_ASSERT(registry.render_completion("fish").contains("community"));

  std::cout << "All CommandRegistry unit tests passed successfully!" << '\n';
  return 0;
}
