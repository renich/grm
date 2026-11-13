#include "grm/app.hpp"
#include "grm/command_registry.hpp"
#include "grm/logger.hpp"
#include <expected>
#include <iostream>
#include <string>
#include <vector>

namespace grm {

std::expected<int, std::string>
App::cmd_completion(const std::vector<std::string> &args) const {
  if (args.empty()) {
    print_command_help("completion");
    return 0;
  }

  const std::string &shell = args[0];
  std::vector<std::string> sub_opts(args.begin() + 1, args.end());

  if (shell == "bash" || shell == "zsh" || shell == "fish") {
    if (is_help_requested(sub_opts)) {
      print_subcommand_help("completion", shell);
      return 0;
    }

    std::cout << CommandRegistry::get_instance().render_completion(shell);
    return 0;
  }

  if (is_help_requested(args)) {
    print_command_help("completion");
    return 0;
  }

  print_command_help("completion");
  return std::unexpected("Unsupported shell: " + shell +
                         "\nSupported shells: bash, zsh, fish");
}

} // namespace grm
