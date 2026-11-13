#include "grm/app.hpp"
#include "grm/config.hpp"
#include "grm/logger.hpp"
#include <algorithm>
#include <array>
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
} // namespace

namespace {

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

} // namespace

int main(int argc, char *argv[]) {
  install_signal_handlers();
  grm::CliOptions options;
  bool name_format_explicit = false;
  std::vector<std::string> command_args;

  for (int i = 1; i < argc; ++i) {
    std::string_view arg(argv[i]);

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
    } else if (arg == "-c" || arg == "--config") {
      if (i + 1 >= argc) {
        grm::log::error(std::string("Missing argument for ") +
                        std::string(arg));
        return 1;
      }
      options.custom_config_path = argv[++i];
    } else if (arg.starts_with("--config=")) {
      std::string_view cfg_val = arg.substr(9);
      if (cfg_val.empty()) {
        grm::log::error("Missing value for --config=");
        return 1;
      }
      options.custom_config_path = std::string(cfg_val);
    } else if (arg == "-F" || arg == "--format") {
      if (i + 1 >= argc) {
        grm::log::error(std::string("Missing argument for ") +
                        std::string(arg));
        return 1;
      }
      std::string_view fmt_val(argv[++i]);
      if (!parse_output_format(fmt_val, options.format)) {
        grm::log::error("Invalid output format: '" + std::string(fmt_val) +
                        "' (expected: human, markdown, json, jsonl, plain)");
        return 1;
      }
    } else if (arg.starts_with("--format=")) {
      std::string_view fmt_val = arg.substr(9);
      if (!parse_output_format(fmt_val, options.format)) {
        grm::log::error("Invalid output format: '" + std::string(fmt_val) +
                        "' (expected: human, markdown, json, jsonl, plain)");
        return 1;
      }
    } else if (arg == "--color") {
      if (i + 1 >= argc) {
        grm::log::error("Missing argument for --color");
        return 1;
      }
      std::string_view color_val(argv[++i]);
      if (!parse_color_mode(color_val, options.color_mode)) {
        grm::log::error("Invalid color mode: '" + std::string(color_val) +
                        "' (expected: auto, always, never)");
        return 1;
      }
    } else if (arg.starts_with("--color=")) {
      std::string_view color_val = arg.substr(8);
      if (!parse_color_mode(color_val, options.color_mode)) {
        grm::log::error("Invalid color mode: '" + std::string(color_val) +
                        "' (expected: auto, always, never)");
        return 1;
      }
    } else if (arg == "--no-color") {
      options.color_mode = grm::fmt::ColorMode::Never;
    } else if (arg == "-N" || arg == "--name-format") {
      if (i + 1 >= argc) {
        grm::log::error(std::string("Missing argument for ") +
                        std::string(arg));
        return 1;
      }
      std::string_view nf_val(argv[++i]);
      if (!parse_name_format(nf_val, options.name_format)) {
        grm::log::error("Invalid name format: '" + std::string(nf_val) +
                        "' (expected: username, fullname)");
        return 1;
      }
      name_format_explicit = true;
    } else if (arg.starts_with("--name-format=")) {
      std::string_view nf_val = arg.substr(14);
      if (!parse_name_format(nf_val, options.name_format)) {
        grm::log::error("Invalid name format: '" + std::string(nf_val) +
                        "' (expected: username, fullname)");
        return 1;
      }
      name_format_explicit = true;
    } else if (arg == "-u" || arg == "--username") {
      options.name_format = grm::NameFormat::Username;
      name_format_explicit = true;
    } else if (arg == "--full-name" || arg == "--fullname") {
      options.name_format = grm::NameFormat::Fullname;
      name_format_explicit = true;
    } else {
      grm::log::error("Unknown global option: " + std::string(arg));
      return 1;
    }
  }

  grm::log::set_verbosity(options.verbosity);

  auto cfg_res = grm::Config::load(options.custom_config_path);
  if (!cfg_res) {
    grm::log::error("Configuration Error: " + cfg_res.error());
    return 1;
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
  // Default name format from config unless explicitly overridden on CLI
  if (!name_format_explicit &&
      cfg.default_name_format != grm::NameFormat::Username) {
    options.name_format = cfg.default_name_format;
  }

  grm::App app(cfg, options);
  auto result = app.run(command_args);

  if (!result) {
    grm::log::error(result.error());
    return 1;
  }

  return *result;
}
