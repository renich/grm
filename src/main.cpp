#include "grm/app.hpp"
#include "grm/config.hpp"
#include "grm/formatter.hpp"
#include "grm/logger.hpp"
#include "grm/string_utils.hpp"

#include <csignal>
#include <iostream>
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

bool parse_output_format(std::string_view fmt_val,
                         grm::fmt::OutputFormat &out) {
  if (fmt_val == "human") {
    out = grm::fmt::OutputFormat::Human;
    return true;
  }
  if (fmt_val == "markdown") {
    out = grm::fmt::OutputFormat::Markdown;
    return true;
  }
  if (fmt_val == "json") {
    out = grm::fmt::OutputFormat::Json;
    return true;
  }
  if (fmt_val == "jsonl" || fmt_val == "ndjson") {
    out = grm::fmt::OutputFormat::JsonL;
    return true;
  }
  if (fmt_val == "plain") {
    out = grm::fmt::OutputFormat::Plain;
    return true;
  }
  if (fmt_val == "csv") {
    out = grm::fmt::OutputFormat::Csv;
    return true;
  }
  return false;
}

bool parse_color_mode(std::string_view color_val, grm::fmt::ColorMode &out) {
  if (color_val == "always") {
    out = grm::fmt::ColorMode::Always;
    return true;
  }
  if (color_val == "never") {
    out = grm::fmt::ColorMode::Never;
    return true;
  }
  if (color_val == "auto") {
    out = grm::fmt::ColorMode::Auto;
    return true;
  }
  return false;
}

bool parse_name_format(std::string_view nf_val, grm::NameFormat &out) {
  if (nf_val == "fullname" || nf_val == "full_name" || nf_val == "full") {
    out = grm::NameFormat::Fullname;
    return true;
  }
  if (nf_val == "username") {
    out = grm::NameFormat::Username;
    return true;
  }
  return false;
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

std::string_view exit_code_name(grm::ExitCode code) {
  switch (code) {
  case grm::ExitCode::Ok:
    return "ok";
  case grm::ExitCode::Error:
    return "error";
  case grm::ExitCode::Usage:
    return "usage_error";
  case grm::ExitCode::Auth:
    return "auth_error";
  case grm::ExitCode::TdError:
    return "tdlib_error";
  case grm::ExitCode::Timeout:
    return "timeout";
  case grm::ExitCode::PartialBatch:
    return "partial_batch";
  }
  return "error";
}

int emit_cli_error(grm::ExitCode code, const std::string &msg,
                   const grm::CliOptions &options) {
  const auto resolved = grm::fmt::resolve_format(options.format);
  if (resolved == grm::fmt::OutputFormat::Json ||
      resolved == grm::fmt::OutputFormat::JsonL ||
      resolved == grm::fmt::OutputFormat::Csv) {
    grm::fmt::Formatter::print_error(
        {
            .code = static_cast<int>(code),
            .error_type = std::string(exit_code_name(code)),
            .message = msg,
            .remediation = "",
        },
        options.format, options.color_mode, std::cerr, options.pretty);
  } else {
    grm::log::error(msg);
  }
  return static_cast<int>(code);
}

} // namespace

int main(int argc, char *argv[]) {
  install_signal_handlers();
  grm::CliOptions options;
  bool name_format_explicit = false;
  std::vector<std::string> command_args;

  for (int i = 1; i < argc; ++i) {
    const std::string_view arg(argv[i]);

    if (arg == "--") {
      for (int j = i + 1; j < argc; ++j) {
        command_args.emplace_back(argv[j]);
      }
      break;
    }

    if (!arg.starts_with('-')) {
      for (int j = i; j < argc; ++j) {
        command_args.emplace_back(argv[j]);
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
    } else if (arg == "--profile") {
      if (i + 1 >= argc) {
        return emit_cli_error(grm::ExitCode::Usage,
                              "Missing argument for --profile", options);
      }
      options.profile = argv[++i];
    } else if (arg.starts_with("--profile=")) {
      options.profile = std::string(arg.substr(10));
      if (options.profile.empty()) {
        return emit_cli_error(grm::ExitCode::Usage,
                              "Missing value for --profile=", options);
      }
    } else if (arg == "--fields") {
      if (i + 1 >= argc) {
        return emit_cli_error(grm::ExitCode::Usage,
                              "Missing argument for --fields", options);
      }
      parse_fields_csv(argv[++i], options.fields);
    } else if (arg.starts_with("--fields=")) {
      parse_fields_csv(arg.substr(9), options.fields);
    } else if (arg == "-c" || arg == "--config") {
      if (i + 1 >= argc) {
        return emit_cli_error(grm::ExitCode::Usage,
                              "Missing argument for " + std::string(arg),
                              options);
      }
      options.custom_config_path = argv[++i];
    } else if (arg.starts_with("--config=")) {
      const std::string_view cfg_val = arg.substr(9);
      if (cfg_val.empty()) {
        return emit_cli_error(grm::ExitCode::Usage,
                              "Missing value for --config=", options);
      }
      options.custom_config_path = std::string(cfg_val);
    } else if (arg == "-F" || arg == "--format") {
      if (i + 1 >= argc) {
        return emit_cli_error(grm::ExitCode::Usage,
                              "Missing argument for " + std::string(arg),
                              options);
      }
      const std::string_view fmt_val(argv[++i]);
      if (!parse_output_format(fmt_val, options.format)) {
        return emit_cli_error(
            grm::ExitCode::Usage,
            "Invalid output format: '" + std::string(fmt_val) +
                "' (expected: human, markdown, json, jsonl, plain, csv)",
            options);
      }
    } else if (arg.starts_with("--format=")) {
      const std::string_view fmt_val = arg.substr(9);
      if (!parse_output_format(fmt_val, options.format)) {
        return emit_cli_error(
            grm::ExitCode::Usage,
            "Invalid output format: '" + std::string(fmt_val) +
                "' (expected: human, markdown, json, jsonl, plain, csv)",
            options);
      }
    } else if (arg == "--color") {
      if (i + 1 >= argc) {
        return emit_cli_error(grm::ExitCode::Usage,
                              "Missing argument for --color", options);
      }
      const std::string_view color_val(argv[++i]);
      if (!parse_color_mode(color_val, options.color_mode)) {
        return emit_cli_error(grm::ExitCode::Usage,
                              "Invalid color mode: '" + std::string(color_val) +
                                  "' (expected: auto, always, never)",
                              options);
      }
    } else if (arg.starts_with("--color=")) {
      const std::string_view color_val = arg.substr(8);
      if (!parse_color_mode(color_val, options.color_mode)) {
        return emit_cli_error(grm::ExitCode::Usage,
                              "Invalid color mode: '" + std::string(color_val) +
                                  "' (expected: auto, always, never)",
                              options);
      }
    } else if (arg == "--no-color") {
      options.color_mode = grm::fmt::ColorMode::Never;
    } else if (arg == "-N" || arg == "--name-format") {
      if (i + 1 >= argc) {
        return emit_cli_error(grm::ExitCode::Usage,
                              "Missing argument for " + std::string(arg),
                              options);
      }
      const std::string_view nf_val(argv[++i]);
      if (!parse_name_format(nf_val, options.name_format)) {
        return emit_cli_error(grm::ExitCode::Usage,
                              "Invalid name format: '" + std::string(nf_val) +
                                  "' (expected: username, fullname)",
                              options);
      }
      name_format_explicit = true;
    } else if (arg.starts_with("--name-format=")) {
      const std::string_view nf_val = arg.substr(14);
      if (!parse_name_format(nf_val, options.name_format)) {
        return emit_cli_error(grm::ExitCode::Usage,
                              "Invalid name format: '" + std::string(nf_val) +
                                  "' (expected: username, fullname)",
                              options);
      }
      name_format_explicit = true;
    } else if (arg == "-u" || arg == "--username") {
      options.name_format = grm::NameFormat::Username;
      name_format_explicit = true;
    } else if (arg == "--full-name" || arg == "--fullname") {
      options.name_format = grm::NameFormat::Fullname;
      name_format_explicit = true;
    } else {
      return emit_cli_error(grm::ExitCode::Usage,
                            "Unknown global option: " + std::string(arg),
                            options);
    }
  }

  grm::log::set_verbosity(options.verbosity);

  auto cfg_res = grm::Config::load(options.custom_config_path, options.profile);
  if (!cfg_res) {
    return emit_cli_error(grm::App::classify_error(cfg_res.error()),
                          "Configuration Error: " + cfg_res.error(), options);
  }

  grm::Config cfg = std::move(*cfg_res);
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
