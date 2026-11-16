#include "grm/app.hpp"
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
  grm::Config config;
  grm::CliOptions options;
  grm::App app(config, options);

  // Test 1: grm completion without args returns 0 (prints overview help)
  auto res1 = app.run({"completion"});
  TEST_ASSERT(res1.has_value() && *res1 == 0);

  // Test 2: grm completion with invalid shell returns unexpected error
  auto res2 = app.run({"completion", "invalid_shell"});
  TEST_ASSERT(!res2.has_value());
  TEST_ASSERT(res2.error().contains("Unsupported shell: invalid_shell"));

  // Test 3: grm completion bash returns 0
  auto res3 = app.run({"completion", "bash"});
  TEST_ASSERT(res3.has_value() && *res3 == 0);

  // Test 4: grm completion zsh returns 0
  auto res4 = app.run({"completion", "zsh"});
  TEST_ASSERT(res4.has_value() && *res4 == 0);

  // Test 5: grm completion fish returns 0
  auto res5 = app.run({"completion", "fish"});
  TEST_ASSERT(res5.has_value() && *res5 == 0);

  // Test 6: grm completion <shell> --help returns 0
  for (const auto &sh : {"bash", "zsh", "fish"}) {
    auto res_help = app.run({"completion", sh, "--help"});
    TEST_ASSERT(res_help.has_value() && *res_help == 0);
  }

  // Test 7: Registry completion output contains all 20 commands & global flags
  const auto &registry = grm::CommandRegistry::get_instance();
  for (const auto &sh : {"bash", "zsh"}) {
    const std::string script = registry.render_completion(sh);
    for (const auto *needle : {
             "--profile",
             "--dry-run",
             "--fields",
             "--daemon",
             "--no-daemon",
             "auth",
             "login",
             "logout",
             "config",
             "doctor",
             "daemon",
             "watch",
             "chat",
             "msg",
             "topic",
             "file",
             "folder",
             "search",
             "member",
             "invite",
             "user",
             "session",
             "story",
             "status",
             "completion",
             "systemd",
             "--exec-path",
             "--exec",
             "--stream",
             "--with-media",
             "transfer-owner",
             "audit-log",
             "approve",
             "saved-search",
             "terminate-others",
         }) {
      TEST_ASSERT(script.contains(needle));
    }
  }
  const std::string fish_script = registry.render_completion("fish");
  for (const auto *needle : {
           "-l profile",    "-l dry-run",
           "-l fields",     "-l daemon",
           "-l no-daemon",  "auth",
           "login",         "logout",
           "config",        "doctor",
           "daemon",        "watch",
           "chat",          "msg",
           "topic",         "file",
           "folder",        "search",
           "member",        "invite",
           "user",          "session",
           "story",         "status",
           "completion",    "-l exec-path",
           "-l exec",       "-l stream",
           "-l with-media", "transfer-owner",
           "audit-log",     "approve",
           "saved-search",  "terminate-others",
       }) {
    TEST_ASSERT(fish_script.contains(needle));
  }

  std::cout << "All completion CLI tests passed successfully!" << '\n';
  return 0;
}
