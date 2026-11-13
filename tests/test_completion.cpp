#include "grm/app.hpp"
#include "grm/command_registry.hpp"
#include <iostream>
#include <string>

int main() {
  grm::Config config;
  grm::CliOptions options;
  grm::App app(config, options);

  // Test 1: grm completion without args returns 0 (prints overview help)
  auto res1 = app.run({"completion"});
  if (!res1.has_value() || *res1 != 0) {
    std::cerr << "Test 1 failed: expected 0 on completion overview" << '\n';
    return 1;
  }

  // Test 2: grm completion with invalid shell returns unexpected error
  auto res2 = app.run({"completion", "invalid_shell"});
  if (res2.has_value()) {
    std::cerr << "Test 2 failed: expected error on invalid shell" << '\n';
    return 1;
  }
  if (!res2.error().contains("Unsupported shell: invalid_shell")) {
    std::cerr << "Test 2 error message mismatch: " << res2.error() << '\n';
    return 1;
  }

  // Test 3: grm completion bash returns 0
  auto res3 = app.run({"completion", "bash"});
  if (!res3.has_value() || *res3 != 0) {
    std::cerr << "Test 3 failed: expected 0 on completion bash" << '\n';
    return 1;
  }

  // Test 4: grm completion zsh returns 0
  auto res4 = app.run({"completion", "zsh"});
  if (!res4.has_value() || *res4 != 0) {
    std::cerr << "Test 4 failed: expected 0 on completion zsh" << '\n';
    return 1;
  }

  // Test 5: grm completion fish returns 0
  auto res5 = app.run({"completion", "fish"});
  if (!res5.has_value() || *res5 != 0) {
    std::cerr << "Test 5 failed: expected 0 on completion fish" << '\n';
    return 1;
  }

  // Test 6: grm completion <shell> --help returns 0
  for (const auto &sh : {"bash", "zsh", "fish"}) {
    auto res_help = app.run({"completion", sh, "--help"});
    if (!res_help.has_value() || *res_help != 0) {
      std::cerr << "Test 6 failed for shell " << sh << '\n';
      return 1;
    }
  }

  // Test 7: Registry completion output contains v0.11.0 global flags & commands
  const auto &registry = grm::CommandRegistry::get_instance();
  for (const auto &sh : {"bash", "zsh"}) {
    const std::string script = registry.render_completion(sh);
    for (const auto *needle :
         {"--profile", "--dry-run", "--fields", "doctor", "config", "auth"}) {
      if (!script.contains(needle)) {
        std::cerr << "Test 7 failed for " << sh << ": missing " << needle
                  << '\n';
        return 1;
      }
    }
  }
  const std::string fish_script = registry.render_completion("fish");
  for (const auto *needle :
       {"-l profile", "-l dry-run", "-l fields", "doctor", "config", "auth"}) {
    if (!fish_script.contains(needle)) {
      std::cerr << "Test 7 failed for fish: missing " << needle << '\n';
      return 1;
    }
  }

  std::cout << "All completion CLI tests passed successfully!" << '\n';
  return 0;
}
