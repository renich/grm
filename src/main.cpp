/// @file main.cpp
/// @brief CLI entrypoint, global flag parsing, TTY termios restoration, and
/// transparent profile daemon IPC routing.
#include "grm/app.hpp"
#include "grm/config.hpp"
#include "grm/daemon.hpp"
#include "grm/formatter.hpp"
#include "grm/logger.hpp"
#include "grm/string_utils.hpp"

#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <optional>
#include <span>
#include <string_view>
#include <termios.h>
#include <unistd.h>
#include <vector>

namespace {

struct SignalState {
  termios original_termios{};
  volatile sig_atomic_t termios_saved{0};
};

SignalState &signal_state() {
  static SignalState state;
  return state;
}

extern "C" void signal_handler(int sig) {
  auto &state = signal_state();
  if (state.termios_saved != 0) {
    tcsetattr(STDIN_FILENO, TCSANOW, &state.original_termios);
  }
  struct sigaction sa{};
  sa.sa_handler = SIG_DFL;
  sigemptyset(&sa.sa_mask);
  sigaction(sig, &sa, nullptr);
  (void)raise(sig);
}

void install_signal_handlers() {
  auto &state = signal_state();
  if (isatty(STDIN_FILENO) != 0 &&
      tcgetattr(STDIN_FILENO, &state.original_termios) == 0) {
    state.termios_saved = 1;
  }
  struct sigaction sa{};
  sa.sa_handler = signal_handler;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = 0;
  sigaction(SIGINT, &sa, nullptr);
  sigaction(SIGTERM, &sa, nullptr);
}

void parse_fields_csv(std::string_view csv, std::vector<std::string> &out) {
  size_t start = 0;
  while (start <= csv.size()) {
    const size_t comma = csv.find(',', start);
    const std::string_view token = (comma == std::string_view::npos)
                                       ? csv.substr(start)
                                       : csv.substr(start, comma - start);
    const std::string_view trimmed = grm::trim(token);
    if (!trimmed.empty()) {
      out.emplace_back(trimmed);
    }
    if (comma == std::string_view::npos) {
      break;
    }
    start = comma + 1;
  }
}

[[nodiscard]] int emit_cli_error(grm::ExitCode code, const std::string &msg,
                                 const grm::CliOptions &options) {
  grm::App::emit_error(code, msg, options, std::cerr);
  return static_cast<int>(code);
}

[[nodiscard]] std::expected<std::string_view, std::string>
extract_arg_value(std::span<char *> args, size_t &index, std::string_view arg,
                  std::string_view eq_prefix) {
  if (!eq_prefix.empty() && arg.starts_with(eq_prefix)) {
    const std::string_view val = arg.substr(eq_prefix.size());
    if (val.empty()) {
      return std::unexpected("Missing value for " + std::string(eq_prefix));
    }
    return val;
  }
  if (index + 1 >= args.size()) {
    return std::unexpected("Missing argument for " + std::string(arg));
  }
  return std::string_view(args[++index]);
}

[[nodiscard]] std::expected<void, std::string>
parse_global_value_flag(std::span<char *> args, size_t &i, std::string_view arg,
                        grm::CliOptions &options, bool &name_format_explicit) {
  if (arg == "--profile" || arg.starts_with("--profile=")) {
    auto val = extract_arg_value(args, i, arg, "--profile=");
    if (!val) {
      return std::unexpected(val.error());
    }
    options.profile = std::string(*val);
  } else if (arg == "--fields" || arg.starts_with("--fields=")) {
    auto val = extract_arg_value(args, i, arg, "--fields=");
    if (!val) {
      return std::unexpected(val.error());
    }
    parse_fields_csv(*val, options.fields);
  } else if (arg == "-c" || arg == "--config" || arg.starts_with("--config=")) {
    auto val = extract_arg_value(args, i, arg, "--config=");
    if (!val) {
      return std::unexpected(val.error());
    }
    options.custom_config_path = std::string(*val);
  } else if (arg == "-F" || arg == "--format" || arg.starts_with("--format=")) {
    auto val = extract_arg_value(args, i, arg, "--format=");
    if (!val) {
      return std::unexpected(val.error());
    }
    auto parsed = grm::parse_output_format(*val);
    if (!parsed) {
      return std::unexpected(
          "Invalid output format: '" + std::string(*val) +
          "' (expected: human, markdown, json, jsonl, plain, csv)");
    }
    options.format = *parsed;
  } else if (arg == "--color" || arg.starts_with("--color=")) {
    auto val = extract_arg_value(args, i, arg, "--color=");
    if (!val) {
      return std::unexpected(val.error());
    }
    auto parsed = grm::parse_color_mode(*val);
    if (!parsed) {
      return std::unexpected("Invalid color mode: '" + std::string(*val) +
                             "' (expected: auto, always, never)");
    }
    options.color_mode = *parsed;
  } else if (arg == "-N" || arg == "--name-format" ||
             arg.starts_with("--name-format=")) {
    auto val = extract_arg_value(args, i, arg, "--name-format=");
    if (!val) {
      return std::unexpected(val.error());
    }
    auto parsed = grm::parse_name_format(*val);
    if (!parsed) {
      return std::unexpected("Invalid name format: '" + std::string(*val) +
                             "' (expected: username, fullname)");
    }
    options.name_format = *parsed;
    name_format_explicit = true;
  } else {
    return std::unexpected("Unknown global option: " + std::string(arg));
  }
  return {};
}

[[nodiscard]] std::expected<void, std::string>
parse_global_cli_args(std::span<char *> args, grm::CliOptions &options,
                      std::vector<std::string> &command_args,
                      bool &name_format_explicit) {
  for (size_t i = 1; i < args.size(); ++i) {
    const std::string_view arg(args[i]);

    if (arg == "--") {
      for (size_t j = i + 1; j < args.size(); ++j) {
        command_args.emplace_back(args[j]);
      }
      break;
    }
    if (!arg.starts_with('-')) {
      for (size_t j = i; j < args.size(); ++j) {
        command_args.emplace_back(args[j]);
      }
      break;
    }

    if (arg == "-h" || arg == "--help") {
      options.help = true;
      command_args.emplace_back(arg);
    } else if (arg == "-H" || arg == "--help=all") {
      options.help_all = true;
      command_args.emplace_back("--help=all");
    } else if (arg == "-p" || arg == "-P" || arg == "--pretty") {
      options.pretty = true;
    } else if (arg == "-V" || arg == "--version") {
      options.version = true;
    } else if (arg == "-v" || arg == "--verbose") {
      options.verbosity = grm::log::VerbosityLevel::Verbose;
    } else if (arg == "-d" || arg == "--debug") {
      options.verbosity = grm::log::VerbosityLevel::Debug;
    } else if (arg == "-q" || arg == "--quiet") {
      options.verbosity = grm::log::VerbosityLevel::Quiet;
    } else if (arg == "-T" || arg == "--test-dc") {
      options.use_test_dc = true;
    } else if (arg == "--dry-run") {
      options.dry_run = true;
    } else if (arg == "--daemon") {
      options.force_daemon = true;
    } else if (arg == "--no-daemon") {
      options.no_daemon = true;
    } else if (arg == "--no-color") {
      options.color_mode = grm::fmt::ColorMode::Never;
    } else if (arg == "-u" || arg == "--username") {
      options.name_format = grm::NameFormat::Username;
      name_format_explicit = true;
    } else if (arg == "--full-name" || arg == "--fullname") {
      options.name_format = grm::NameFormat::Fullname;
      name_format_explicit = true;
    } else if (auto v = parse_global_value_flag(args, i, arg, options,
                                                name_format_explicit);
               !v) {
      return std::unexpected(v.error());
    }
  }
  if (options.force_daemon && options.no_daemon) {
    return std::unexpected("Cannot specify both --daemon and --no-daemon");
  }
  return {};
}

[[nodiscard]] bool
is_read_only_invocation(const grm::CliOptions &options,
                        const std::vector<std::string> &command_args) {
  if (options.help || options.help_all || options.version || options.dry_run ||
      command_args.empty()) {
    return true;
  }
  const std::string_view cmd = command_args[0];
  if (cmd == "doctor" || cmd == "help" || cmd == "version" ||
      cmd == "completion" || cmd == "-h" || cmd == "--help" || cmd == "-H" ||
      cmd == "--help=all" || cmd == "-V" || cmd == "--version") {
    return true;
  }
  if (grm::App::is_help_requested(command_args)) {
    return true;
  }
  if (cmd == "config" && command_args.size() >= 2 &&
      (command_args[1] == "path" || command_args[1] == "get")) {
    return true;
  }
  return cmd == "daemon" && command_args.size() >= 2 &&
         (command_args[1] == "status" || command_args[1] == "systemd");
}

[[nodiscard]] bool
is_local_only_command(const grm::CliOptions &options,
                      const std::vector<std::string> &command_args) {
  if (options.help || options.help_all || options.version || options.dry_run ||
      command_args.empty()) {
    return true;
  }
  if (grm::App::is_help_requested(command_args)) {
    return true;
  }
  const std::string_view cmd = command_args[0];
  if (cmd == "daemon" || cmd == "login" || cmd == "logout" || cmd == "config" ||
      cmd == "doctor" || cmd == "completion" || cmd == "help" ||
      cmd == "version" || cmd == "-h" || cmd == "--help" || cmd == "-H" ||
      cmd == "--help=all" || cmd == "-V" || cmd == "--version") {
    return true;
  }
  if (cmd == "auth" && (command_args.size() < 2 || command_args[1] == "login" ||
                        command_args[1] == "logout")) {
    return true;
  }
  return grm::is_interactive_or_stdin_command(command_args);
}

void apply_config_defaults(grm::CliOptions &options, const grm::Config &cfg,
                           bool name_format_explicit) {
  if (options.format == grm::fmt::OutputFormat::Auto &&
      cfg.default_format != grm::fmt::OutputFormat::Auto) {
    options.format = cfg.default_format;
  }
  if (options.color_mode == grm::fmt::ColorMode::Auto &&
      cfg.default_color_mode != grm::fmt::ColorMode::Auto) {
    options.color_mode = cfg.default_color_mode;
  }
  if (!name_format_explicit &&
      cfg.default_name_format != grm::NameFormat::Username) {
    options.name_format = cfg.default_name_format;
  }
}

[[nodiscard]] std::optional<int>
try_execute_via_daemon(const grm::Config &cfg, const grm::CliOptions &options,
                       std::vector<std::string> &command_args,
                       const char *argv0) {
  if (options.no_daemon || is_local_only_command(options, command_args)) {
    return std::nullopt;
  }

  auto sock_res = grm::resolve_daemon_socket_path(cfg.profile);
  if (!sock_res) {
    if (options.force_daemon) {
      return emit_cli_error(grm::ExitCode::Error, sock_res.error(), options);
    }
    return std::nullopt;
  }

  const grm::DaemonClient client(*sock_res);
  bool daemon_ready = client.ping(250).has_value();
  if (!daemon_ready && (options.force_daemon || cfg.daemon_auto_start)) {
    std::filesystem::path self_exe = grm::resolve_self_executable();
    if (self_exe == "/usr/bin/grm" && argv0 != nullptr && argv0[0] != '\0') {
      self_exe = argv0;
    }
    const grm::DaemonLaunchOptions launch_opts{
        .custom_config_path = options.custom_config_path,
        .use_test_dc = options.use_test_dc,
        .verbosity = options.verbosity,
    };
    if (auto start_res = grm::ensure_daemon_running(cfg.profile, self_exe, 5000,
                                                    launch_opts);
        !start_res) {
      return emit_cli_error(grm::ExitCode::Error,
                            "Failed to start daemon for profile '" +
                                cfg.profile + "': " + start_res.error(),
                            options);
    }
    daemon_ready = true;
  }
  if (!daemon_ready) {
    return std::nullopt;
  }

  const char *no_color_env = std::getenv("NO_COLOR");
  grm::DaemonRequest req;
  req.argv = std::move(command_args);
  {
    std::error_code cwd_ec;
    const auto cwd = std::filesystem::current_path(cwd_ec);
    if (!cwd_ec) {
      req.cwd = cwd.string();
    }
  }
  req.format = options.format;
  req.color_mode = options.color_mode;
  req.name_format = options.name_format;
  req.verbosity = options.verbosity;
  req.fields = options.fields;
  req.pretty = options.pretty;
  req.dry_run = options.dry_run;
  req.is_tty = (::isatty(STDOUT_FILENO) != 0);
  req.no_color = (no_color_env != nullptr && no_color_env[0] != '\0');

  auto exec_res = client.execute(req, std::cout, std::cerr);
  if (!exec_res) {
    return emit_cli_error(grm::ExitCode::Error,
                          "Daemon IPC execution failed: " + exec_res.error(),
                          options);
  }
  return *exec_res;
}

} // namespace

int main(int argc, char *argv[]) {
  install_signal_handlers();
  grm::CliOptions options;
  bool name_format_explicit = false;
  std::vector<std::string> command_args;

  const std::span<char *> args(argv, argc > 0 ? static_cast<size_t>(argc)
                                              : size_t{0});
  if (auto parsed = parse_global_cli_args(args, options, command_args,
                                          name_format_explicit);
      !parsed) {
    return emit_cli_error(grm::ExitCode::Usage, parsed.error(), options);
  }

  grm::log::set_verbosity(options.verbosity);

  const bool read_only = is_read_only_invocation(options, command_args);
  auto cfg_res =
      grm::Config::load(options.custom_config_path, options.profile, read_only);
  if (!cfg_res) {
    return emit_cli_error(grm::App::classify_error(cfg_res.error()),
                          "Configuration Error: " + cfg_res.error(), options);
  }

  grm::Config cfg = std::move(*cfg_res);
  apply_config_defaults(options, cfg, name_format_explicit);

  if (auto daemon_rc = try_execute_via_daemon(
          cfg, options, command_args, !args.empty() ? args[0] : nullptr)) {
    return *daemon_rc;
  }

  grm::App app(cfg, options);
  auto result = app.run(command_args);

  if (!result) {
    const grm::ExitCode code = (app.last_exit_code() != grm::ExitCode::Ok)
                                   ? app.last_exit_code()
                                   : grm::App::classify_error(result.error());
    return emit_cli_error(code, result.error(), options);
  }

  return *result;
}
