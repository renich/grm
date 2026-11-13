#include "grm/command_registry.hpp"
#include "grm/command_specs.hpp"
#include "grm/version.hpp"
#include <algorithm>
#include <format>
#include <iostream>
#include <json-c/json.h>
#include <sstream>

namespace grm {

namespace {

[[nodiscard]] const std::vector<OptionSpec> &global_option_specs() {
  static const std::vector<OptionSpec> opts = {
      {"-h", "--help", "", "Show summary help screen", {}},
      {
          "-H",
          "--help=all",
          "",
          "Show exhaustive help for all commands and subcommands",
          {},
      },
      {"-V", "--version", "", "Display version and build environment info", {}},
      {"-v", "--verbose", "", "Enable verbose TDLib state output", {}},
      {"-d", "--debug", "", "Enable debug tracing", {}},
      {"-q", "--quiet", "", "Suppress non-error informational messages", {}},
      {"-c", "--config", "<file>", "Path to custom configuration file", {}},
      {"", "--profile", "<name>", "Active profile name (default: default)", {}},
      {
          "-T",
          "--test-dc",
          "",
          "Connect to Telegram Test Data Center environment",
          {},
      },
      {
          "",
          "--dry-run",
          "",
          "Preview mutating operations without sending to Telegram",
          {},
      },
      {
          "-F",
          "--format",
          "<fmt>",
          "Output format: human, markdown, json, jsonl, plain, csv (default: "
          "auto)",
          {"human", "markdown", "json", "jsonl", "plain", "csv"},
      },
      {
          "-p, -P",
          "--pretty",
          "",
          "Pretty-print JSON output formatting (with -F json)",
          {},
      },
      {
          "",
          "--fields",
          "<csv>",
          "Comma-separated field projection for structured/table output",
          {},
      },
      {
          "-N",
          "--name-format",
          "<fmt>",
          "Sender name format: full, username",
          {"full", "username"},
      },
      {
          "-u",
          "--username",
          "",
          "Display sender @username instead of full name",
          {},
      },
      {"", "--full-name", "", "Display sender full name", {}},
      {
          "",
          "--color",
          "<mode>",
          "Set ANSI color mode: auto, always, never (or --no-color)",
          {"auto", "always", "never"},
      },
  };
  return opts;
}

[[nodiscard]] std::string escape_sq_zsh(std::string_view input) {
  std::string out;
  out.reserve(input.size());
  for (const char ch : input) {
    if (ch == '\'') {
      out += "'\\''";
    } else if (ch == '[' || ch == ']') {
      out += '\\';
      out += ch;
    } else {
      out += ch;
    }
  }
  return out;
}

[[nodiscard]] std::string escape_sq_fish(std::string_view input) {
  std::string out;
  out.reserve(input.size());
  for (const char ch : input) {
    if (ch == '\'') {
      out += "\\'";
    } else {
      out += ch;
    }
  }
  return out;
}

[[nodiscard]] std::string join_flag_words(const std::vector<OptionSpec> &opts) {
  std::string out = "-h --help";
  for (const auto &opt : opts) {
    if (opt.short_flag != "-h" && !opt.short_flag.empty()) {
      for (size_t pos = 0; pos < opt.short_flag.size();) {
        while (pos < opt.short_flag.size() &&
               (opt.short_flag[pos] == ' ' || opt.short_flag[pos] == ',')) {
          ++pos;
        }
        const size_t end = opt.short_flag.find_first_of(" ,", pos);
        const auto tok = opt.short_flag.substr(pos, end - pos);
        if (!tok.empty()) {
          out += ' ';
          out += tok;
        }
        if (end == std::string::npos) {
          break;
        }
        pos = end;
      }
    }
    if (opt.long_flag != "--help" && !opt.long_flag.empty()) {
      out += ' ';
      out += opt.long_flag;
    }
  }
  return out;
}

void write_zsh_option_specs(std::ostream &out,
                            const std::vector<OptionSpec> &opts,
                            const std::string &indent, bool trailing_bs) {
  for (size_t i = 0; i < opts.size(); ++i) {
    const auto &opt = opts[i];
    std::vector<std::string> flags;
    if (!opt.short_flag.empty()) {
      for (size_t pos = 0; pos < opt.short_flag.size();) {
        while (pos < opt.short_flag.size() &&
               (opt.short_flag[pos] == ' ' || opt.short_flag[pos] == ',')) {
          ++pos;
        }
        const size_t end = opt.short_flag.find_first_of(" ,", pos);
        if (pos < opt.short_flag.size()) {
          flags.push_back(opt.short_flag.substr(pos, end - pos));
        }
        if (end == std::string::npos) {
          break;
        }
        pos = end;
      }
    }
    if (!opt.long_flag.empty()) {
      flags.push_back(opt.long_flag);
    }
    if (flags.empty()) {
      continue;
    }

    out << indent;
    if (flags.size() == 1) {
      out << '\'' << flags[0] << '[' << escape_sq_zsh(opt.description) << ']';
    } else {
      out << "'(";
      for (size_t f = 0; f < flags.size(); ++f) {
        if (f > 0) {
          out << ' ';
        }
        out << flags[f];
      }
      out << ")'{";
      for (size_t f = 0; f < flags.size(); ++f) {
        if (f > 0) {
          out << ',';
        }
        out << flags[f];
      }
      out << "}'[" << escape_sq_zsh(opt.description) << ']';
    }

    if (!opt.value_hint.empty()) {
      std::string hint = opt.value_hint;
      std::ranges::replace_if(
          hint, [](char c) { return c == '<' || c == '>' || c == '|'; }, ' ');
      if (!opt.choices.empty()) {
        out << ":value:(";
        for (size_t c = 0; c < opt.choices.size(); ++c) {
          if (c > 0) {
            out << ' ';
          }
          out << opt.choices[c];
        }
        out << ")";
      } else if (hint.contains("file") || hint.contains("path")) {
        out << ":file:_files";
      } else {
        out << ":value:";
      }
    }
    out << '\'';
    if (trailing_bs || i + 1 < opts.size()) {
      out << " \\";
    }
    out << '\n';
  }
}

void write_fish_option_specs(std::ostream &out, std::string_view cond,
                             const std::vector<OptionSpec> &opts) {
  for (const auto &opt : opts) {
    out << "complete -c grm -n '" << cond << '\'';
    if (!opt.short_flag.empty()) {
      const size_t first_flag = opt.short_flag.find('-');
      if (first_flag != std::string::npos &&
          first_flag + 1 < opt.short_flag.size()) {
        const size_t end = opt.short_flag.find_first_of(" ,", first_flag);
        const auto sflag =
            opt.short_flag.substr(first_flag + 1, end - first_flag - 1);
        if (sflag.size() == 1) {
          out << " -s " << sflag;
        }
      }
    }
    if (!opt.long_flag.empty() && opt.long_flag.starts_with("--") &&
        !opt.long_flag.contains('=')) {
      out << " -l " << opt.long_flag.substr(2);
    }
    if (!opt.choices.empty()) {
      out << " -x -a '";
      for (size_t i = 0; i < opt.choices.size(); ++i) {
        if (i > 0) {
          out << ' ';
        }
        out << opt.choices[i];
      }
      out << '\'';
    } else if (!opt.value_hint.empty()) {
      out << " -r";
    }
    out << " -d '" << escape_sq_fish(opt.description) << "'\n";
  }
}

} // namespace

CommandRegistry::CommandRegistry() {
  commands_.push_back(get_auth_spec());
  commands_.push_back(get_login_spec());
  commands_.push_back(get_logout_spec());
  commands_.push_back(get_config_spec());
  commands_.push_back(get_doctor_spec());
  commands_.push_back(get_chat_spec());
  commands_.push_back(get_msg_spec());
  commands_.push_back(get_topic_spec());
  commands_.push_back(get_file_spec());
  commands_.push_back(get_folder_spec());
  commands_.push_back(get_search_spec());
  commands_.push_back(get_story_spec());
  commands_.push_back(get_status_spec());
  commands_.push_back(get_completion_spec());
}

const CommandRegistry &CommandRegistry::get_instance() {
  static const CommandRegistry instance;
  return instance;
}

std::string CommandRegistry::render_global_help() const {
  std::stringstream ss;
  ss << "grm: Telegram CLI client " << BANNER_VERSION << "\n\n"
     << "Usage: grm [OPTION]... [COMMAND] [ARGS]...\n\n"
     << "Global Options:\n";
  for (const auto &opt : global_option_specs()) {
    std::string flags;
    if (!opt.short_flag.empty() && !opt.long_flag.empty()) {
      flags = std::format("{}, {}", opt.short_flag, opt.long_flag);
    } else if (!opt.short_flag.empty()) {
      flags = opt.short_flag;
    } else {
      flags = "    " + opt.long_flag;
    }
    if (!opt.value_hint.empty()) {
      flags += " " + opt.value_hint;
    }
    ss << std::format("  {:<25} {}\n", flags, opt.description);
  }
  ss << "\nCommands:\n";

  for (const auto &cmd : commands_) {
    ss << std::format("  {:<21} {}\n", cmd.name, cmd.description);
  }

  ss << "\nRun 'grm <command> --help' or 'grm --help=all' for details.\n";
  return ss.str();
}

std::string
CommandRegistry::render_command_help(const std::string &cmd_name) const {
  auto it = std::ranges::find_if(
      commands_, [&](const CommandSpec &c) { return c.name == cmd_name; });

  if (it == commands_.end()) {
    return render_global_help();
  }

  std::stringstream ss;
  if (it->subcommands.size() == 1 && it->subcommands[0].name == it->name) {
    const auto &sub = it->subcommands[0];
    if (!sub.synopsis.empty()) {
      ss << std::format("Usage: grm {} {}\n\n{}\n\nOptions:\n", it->name,
                        sub.synopsis, it->description);
    } else {
      ss << std::format("Usage: grm {} [options]\n\n{}\n\nOptions:\n", it->name,
                        it->description);
    }
    for (const auto &opt : sub.options) {
      std::string flags;
      if (!opt.short_flag.empty() && !opt.long_flag.empty()) {
        flags = std::format("{}, {}", opt.short_flag, opt.long_flag);
      } else if (!opt.short_flag.empty()) {
        flags = opt.short_flag;
      } else {
        flags = opt.long_flag;
      }
      if (!opt.value_hint.empty()) {
        flags += " " + opt.value_hint;
      }
      ss << std::format("  {:<31} {}\n", flags, opt.description);
    }
    return ss.str();
  }

  ss << std::format(
      "Usage: grm {} <subcommand> [options] [args]\n\n{}\n\nSubcommands:\n",
      it->name, it->description);

  for (const auto &sub : it->subcommands) {
    std::string line =
        std::format("grm {} {} {}", it->name, sub.name, sub.synopsis);
    ss << std::format("  {:<64} {}\n", line, sub.description);
  }

  if (!it->global_options.empty()) {
    ss << "\nOptions:\n";
    for (const auto &opt : it->global_options) {
      std::string flags;
      if (!opt.short_flag.empty() && !opt.long_flag.empty()) {
        flags = std::format("{}, {}", opt.short_flag, opt.long_flag);
      } else if (!opt.short_flag.empty()) {
        flags = opt.short_flag;
      } else {
        flags = opt.long_flag;
      }

      if (!opt.value_hint.empty()) {
        flags += " " + opt.value_hint;
      }

      ss << std::format("  {:<31} {}\n", flags, opt.description);
    }
  }

  ss << std::format("\nRun 'grm {} <subcommand> --help' for details on a "
                    "specific subcommand.\n",
                    it->name);
  return ss.str();
}

std::string
CommandRegistry::render_subcommand_help(const std::string &cmd_name,
                                        const std::string &subcmd_name) const {
  auto it = std::ranges::find_if(
      commands_, [&](const CommandSpec &c) { return c.name == cmd_name; });

  if (it == commands_.end()) {
    return render_global_help();
  }

  if (it->subcommands.size() == 1 && it->subcommands[0].name == it->name) {
    return render_command_help(cmd_name);
  }

  auto sub_it =
      std::ranges::find_if(it->subcommands, [&](const SubcommandSpec &s) {
        if (s.name == subcmd_name)
          return true;
        if ((s.name == "ls" && subcmd_name == "list") ||
            (s.name == "delete" && subcmd_name == "rm") ||
            (s.name == "viewers" && subcmd_name == "interactions") ||
            (s.name == "edit" && subcmd_name == "update") ||
            (s.name == "get" && subcmd_name == "download-all") ||
            (s.name == "supergroups" &&
             (subcmd_name == "supergroup" || subcmd_name == "groups")) ||
            (s.name == "channels" && subcmd_name == "channel") ||
            (s.name == "msgs" && subcmd_name == "messages") ||
            (s.name == "users" && subcmd_name == "contacts")) {
          return true;
        }
        return false;
      });

  if (sub_it == it->subcommands.end()) {
    return render_command_help(cmd_name);
  }

  std::stringstream ss;
  std::string syn = sub_it->synopsis.empty() ? "[options]" : sub_it->synopsis;
  ss << std::format("Usage: grm {} {} {}\n\n{}\n\nOptions:\n", it->name,
                    sub_it->name, syn, sub_it->description);

  for (const auto &opt : sub_it->options) {
    std::string flags;
    if (!opt.short_flag.empty() && !opt.long_flag.empty()) {
      flags = std::format("{}, {}", opt.short_flag, opt.long_flag);
    } else if (!opt.short_flag.empty()) {
      flags = opt.short_flag;
    } else {
      flags = opt.long_flag;
    }

    if (!opt.value_hint.empty()) {
      flags += " " + opt.value_hint;
    }

    std::string opt_desc = opt.description;
    if (!opt.choices.empty()) {
      std::string choices_str;
      for (size_t i = 0; i < opt.choices.size(); ++i) {
        if (i > 0)
          choices_str += '|';
        choices_str += opt.choices[i];
      }
      opt_desc += " (" + choices_str + ")";
    }

    ss << std::format("  {:<31} {}\n", flags, opt_desc);
  }

  return ss.str();
}

std::string CommandRegistry::render_all_help() const {
  std::stringstream ss;
  ss << "grm: Telegram CLI client " << BANNER_VERSION << "\n\n"
     << "Usage: grm [OPTION]... [COMMAND] [ARGS]...\n\n"
     << "Global Options:\n"
     << "  -h, --help            Show summary help screen\n"
     << "  -H, --help=all        Show exhaustive help for all commands and "
        "subcommands\n"
     << "  -V, --version         Display version and build environment info\n"
     << "  -v, --verbose         Enable verbose TDLib state output\n"
     << "  -d, --debug           Enable debug tracing\n"
     << "  -q, --quiet           Suppress non-error informational messages\n"
     << "  -c, --config <file>   Path to custom configuration file\n"
     << "  -T, --test-dc         Connect to Telegram Test Data Center "
        "environment\n"
     << "  -F, --format <fmt>    Output format: human, markdown, json, jsonl, "
        "plain (default: auto)\n"
     << "  -p, -P, --pretty      Pretty-print JSON output\n"
     << "  -N, --name-format <f> Sender name format: full, username\n"
     << "  -u, --username        Display sender @username instead of full "
        "name\n"
     << "      --full-name       Display sender full name\n"
     << "      --color <mode>    Set ANSI color mode: auto, always, never (or "
        "--no-color)\n\n"
     << "Commands:\n\n";

  for (size_t c_idx = 0; c_idx < commands_.size(); ++c_idx) {
    const auto &cmd = commands_[c_idx];
    ss << std::format("{}: {}\n", cmd.name, cmd.description);

    const bool is_single_cmd =
        (cmd.subcommands.size() == 1 && cmd.subcommands[0].name == cmd.name);
    for (size_t s_idx = 0; s_idx < cmd.subcommands.size(); ++s_idx) {
      const auto &sub = cmd.subcommands[s_idx];
      std::string line;
      if (is_single_cmd) {
        if (sub.synopsis.empty()) {
          line = std::format("grm {}", cmd.name);
        } else {
          line = std::format("grm {} {}", cmd.name, sub.synopsis);
        }
      } else if (sub.synopsis.empty()) {
        line = std::format("grm {} {}", cmd.name, sub.name);
      } else {
        line = std::format("grm {} {} {}", cmd.name, sub.name, sub.synopsis);
      }

      ss << std::format("  {}\n", line);
      for (const auto &opt : sub.options) {
        std::string flags;
        if (!opt.short_flag.empty() && !opt.long_flag.empty()) {
          flags = std::format("{}, {}", opt.short_flag, opt.long_flag);
        } else if (!opt.short_flag.empty()) {
          flags = opt.short_flag;
        } else {
          flags = opt.long_flag;
        }

        if (!opt.value_hint.empty()) {
          flags += " " + opt.value_hint;
        }

        std::string opt_desc = opt.description;
        if (!opt.choices.empty()) {
          std::string choices_str;
          for (size_t i = 0; i < opt.choices.size(); ++i) {
            if (i > 0)
              choices_str += '|';
            choices_str += opt.choices[i];
          }
          opt_desc += " (" + choices_str + ")";
        }

        ss << std::format("    {:<32} {}\n", flags, opt_desc);
      }

      ss << "\n";
    }

    if (c_idx + 1 < commands_.size()) {
      ss << "\n";
    }
  }

  return ss.str();
}

std::string CommandRegistry::render_global_help_json(bool pretty) const {
  json_object *root = json_object_new_object();
  json_object_object_add(root, "program", json_object_new_string("grm"));
  json_object_object_add(root, "description",
                         json_object_new_string("Telegram CLI client"));
  json_object_object_add(root, "version",
                         json_object_new_string_len(
                             VERSION.data(), static_cast<int>(VERSION.size())));

  json_object *global_opts_arr = json_object_new_array();
  const auto &global_opts = global_option_specs();

  for (const auto &opt : global_opts) {
    json_object *o = json_object_new_object();
    json_object_object_add(o, "short_flag",
                           json_object_new_string(opt.short_flag.c_str()));
    json_object_object_add(o, "long_flag",
                           json_object_new_string(opt.long_flag.c_str()));
    json_object_object_add(o, "value_hint",
                           json_object_new_string(opt.value_hint.c_str()));
    json_object_object_add(o, "description",
                           json_object_new_string(opt.description.c_str()));
    json_object_array_add(global_opts_arr, o);
  }
  json_object_object_add(root, "global_options", global_opts_arr);

  json_object *cmds_arr = json_object_new_array();
  for (const auto &cmd : commands_) {
    json_object *c = json_object_new_object();
    json_object_object_add(c, "name", json_object_new_string(cmd.name.c_str()));
    json_object_object_add(c, "description",
                           json_object_new_string(cmd.description.c_str()));
    json_object_array_add(cmds_arr, c);
  }
  json_object_object_add(root, "commands", cmds_arr);

  int flags = pretty ? (JSON_C_TO_STRING_PRETTY | JSON_C_TO_STRING_SPACED)
                     : JSON_C_TO_STRING_PLAIN;
  std::string result = json_object_to_json_string_ext(root, flags);
  json_object_put(root);
  return result + "\n";
}

std::string
CommandRegistry::render_command_help_json(const std::string &cmd_name,
                                          bool pretty) const {
  auto it = std::ranges::find_if(
      commands_, [&](const CommandSpec &c) { return c.name == cmd_name; });

  if (it == commands_.end()) {
    return render_global_help_json(pretty);
  }

  json_object *root = json_object_new_object();
  json_object_object_add(root, "program", json_object_new_string("grm"));
  json_object_object_add(root, "command",
                         json_object_new_string(it->name.c_str()));
  json_object_object_add(root, "description",
                         json_object_new_string(it->description.c_str()));

  json_object *subs_arr = json_object_new_array();
  for (const auto &sub : it->subcommands) {
    json_object *s = json_object_new_object();
    json_object_object_add(s, "name", json_object_new_string(sub.name.c_str()));
    json_object_object_add(s, "synopsis",
                           json_object_new_string(sub.synopsis.c_str()));
    json_object_object_add(s, "description",
                           json_object_new_string(sub.description.c_str()));

    json_object *opts_arr = json_object_new_array();
    for (const auto &opt : sub.options) {
      json_object *o = json_object_new_object();
      json_object_object_add(o, "short_flag",
                             json_object_new_string(opt.short_flag.c_str()));
      json_object_object_add(o, "long_flag",
                             json_object_new_string(opt.long_flag.c_str()));
      json_object_object_add(o, "value_hint",
                             json_object_new_string(opt.value_hint.c_str()));
      json_object_object_add(o, "description",
                             json_object_new_string(opt.description.c_str()));

      json_object *choices_arr = json_object_new_array();
      for (const auto &choice : opt.choices) {
        json_object_array_add(choices_arr,
                              json_object_new_string(choice.c_str()));
      }
      json_object_object_add(o, "choices", choices_arr);

      json_object_array_add(opts_arr, o);
    }
    json_object_object_add(s, "options", opts_arr);
    json_object_array_add(subs_arr, s);
  }
  json_object_object_add(root, "subcommands", subs_arr);

  int flags = pretty ? (JSON_C_TO_STRING_PRETTY | JSON_C_TO_STRING_SPACED)
                     : JSON_C_TO_STRING_PLAIN;
  std::string result = json_object_to_json_string_ext(root, flags);
  json_object_put(root);
  return result + "\n";
}

std::string
CommandRegistry::render_subcommand_help_json(const std::string &cmd_name,
                                             const std::string &subcmd_name,
                                             bool pretty) const {
  auto it = std::ranges::find_if(
      commands_, [&](const CommandSpec &c) { return c.name == cmd_name; });

  if (it == commands_.end()) {
    return render_global_help_json(pretty);
  }

  auto sub_it =
      std::ranges::find_if(it->subcommands, [&](const SubcommandSpec &s) {
        if (s.name == subcmd_name)
          return true;
        if ((s.name == "ls" && subcmd_name == "list") ||
            (s.name == "delete" && subcmd_name == "rm") ||
            (s.name == "viewers" && subcmd_name == "interactions") ||
            (s.name == "edit" && subcmd_name == "update") ||
            (s.name == "get" && subcmd_name == "download-all") ||
            (s.name == "supergroups" &&
             (subcmd_name == "supergroup" || subcmd_name == "groups")) ||
            (s.name == "channels" && subcmd_name == "channel") ||
            (s.name == "msgs" && subcmd_name == "messages") ||
            (s.name == "users" && subcmd_name == "contacts")) {
          return true;
        }
        return false;
      });

  if (sub_it == it->subcommands.end()) {
    return render_command_help_json(cmd_name, pretty);
  }

  json_object *root = json_object_new_object();
  json_object_object_add(root, "program", json_object_new_string("grm"));
  json_object_object_add(root, "command",
                         json_object_new_string(it->name.c_str()));
  json_object_object_add(root, "subcommand",
                         json_object_new_string(sub_it->name.c_str()));
  json_object_object_add(root, "synopsis",
                         json_object_new_string(sub_it->synopsis.c_str()));
  json_object_object_add(root, "description",
                         json_object_new_string(sub_it->description.c_str()));

  json_object *opts_arr = json_object_new_array();
  for (const auto &opt : sub_it->options) {
    json_object *o = json_object_new_object();
    json_object_object_add(o, "short_flag",
                           json_object_new_string(opt.short_flag.c_str()));
    json_object_object_add(o, "long_flag",
                           json_object_new_string(opt.long_flag.c_str()));
    json_object_object_add(o, "value_hint",
                           json_object_new_string(opt.value_hint.c_str()));
    json_object_object_add(o, "description",
                           json_object_new_string(opt.description.c_str()));

    json_object *choices_arr = json_object_new_array();
    for (const auto &choice : opt.choices) {
      json_object_array_add(choices_arr,
                            json_object_new_string(choice.c_str()));
    }
    json_object_object_add(o, "choices", choices_arr);

    json_object_array_add(opts_arr, o);
  }
  json_object_object_add(root, "options", opts_arr);

  int flags = pretty ? (JSON_C_TO_STRING_PRETTY | JSON_C_TO_STRING_SPACED)
                     : JSON_C_TO_STRING_PLAIN;
  std::string result = json_object_to_json_string_ext(root, flags);
  json_object_put(root);
  return result + "\n";
}

std::string CommandRegistry::render_all_help_json(bool pretty) const {
  json_object *root = json_object_new_object();
  json_object_object_add(root, "program", json_object_new_string("grm"));
  json_object_object_add(root, "description",
                         json_object_new_string("Telegram CLI client"));
  json_object_object_add(root, "version",
                         json_object_new_string_len(
                             VERSION.data(), static_cast<int>(VERSION.size())));

  json_object *global_opts_arr = json_object_new_array();
  const auto &global_opts = global_option_specs();

  for (const auto &opt : global_opts) {
    json_object *o = json_object_new_object();
    json_object_object_add(o, "short_flag",
                           json_object_new_string(opt.short_flag.c_str()));
    json_object_object_add(o, "long_flag",
                           json_object_new_string(opt.long_flag.c_str()));
    json_object_object_add(o, "value_hint",
                           json_object_new_string(opt.value_hint.c_str()));
    json_object_object_add(o, "description",
                           json_object_new_string(opt.description.c_str()));
    json_object_array_add(global_opts_arr, o);
  }
  json_object_object_add(root, "global_options", global_opts_arr);

  json_object *cmds_arr = json_object_new_array();
  for (const auto &cmd : commands_) {
    json_object *c = json_object_new_object();
    json_object_object_add(c, "name", json_object_new_string(cmd.name.c_str()));
    json_object_object_add(c, "description",
                           json_object_new_string(cmd.description.c_str()));

    json_object *subs_arr = json_object_new_array();
    for (const auto &sub : cmd.subcommands) {
      json_object *s = json_object_new_object();
      json_object_object_add(s, "name",
                             json_object_new_string(sub.name.c_str()));
      json_object_object_add(s, "synopsis",
                             json_object_new_string(sub.synopsis.c_str()));
      json_object_object_add(s, "description",
                             json_object_new_string(sub.description.c_str()));

      json_object *opts_arr = json_object_new_array();
      for (const auto &opt : sub.options) {
        json_object *o = json_object_new_object();
        json_object_object_add(o, "short_flag",
                               json_object_new_string(opt.short_flag.c_str()));
        json_object_object_add(o, "long_flag",
                               json_object_new_string(opt.long_flag.c_str()));
        json_object_object_add(o, "value_hint",
                               json_object_new_string(opt.value_hint.c_str()));
        json_object_object_add(o, "description",
                               json_object_new_string(opt.description.c_str()));

        json_object *choices_arr = json_object_new_array();
        for (const auto &choice : opt.choices) {
          json_object_array_add(choices_arr,
                                json_object_new_string(choice.c_str()));
        }
        json_object_object_add(o, "choices", choices_arr);

        json_object_array_add(opts_arr, o);
      }
      json_object_object_add(s, "options", opts_arr);
      json_object_array_add(subs_arr, s);
    }
    json_object_object_add(c, "subcommands", subs_arr);
    json_object_array_add(cmds_arr, c);
  }
  json_object_object_add(root, "commands", cmds_arr);

  int flags = pretty ? (JSON_C_TO_STRING_PRETTY | JSON_C_TO_STRING_SPACED)
                     : JSON_C_TO_STRING_PLAIN;
  std::string result = json_object_to_json_string_ext(root, flags);
  json_object_put(root);
  return result + "\n";
}

std::string CommandRegistry::render_completion(const std::string &shell) const {
  if (shell == "bash") {
    std::stringstream ss;
    ss << "#!/usr/bin/bash\n"
       << "# Bash completion script for grm (Group & Telegram Manager CLI)\n"
       << "# Generated dynamically by introspection of CommandRegistry\n\n"
       << "_grm_completions() {\n"
       << "  local cur prev words cword\n"
       << "  _init_completion || return\n\n";

    std::string global_opts = join_flag_words(global_option_specs());
    global_opts += " --no-color";

    std::string cmd_list_str;
    for (size_t i = 0; i < commands_.size(); ++i) {
      if (i > 0) {
        cmd_list_str += ' ';
      }
      cmd_list_str += commands_[i].name;
    }

    ss << "  local global_opts=\"" << global_opts << "\"\n";
    ss << "  local commands=\"" << cmd_list_str << "\"\n\n";

    ss << R"(  local cmd_idx=0
  local i=1
  while [[ ${i} -lt ${cword} ]]; do
    case "${words[i]}" in
      -c|--config|--profile|-F|--format|--fields|-N|--name-format|--color)
        ((i+=2))
        ;;
      -*)
        ((i++))
        ;;
      *)
        cmd_idx=${i}
        break
        ;;
    esac
  done

  if [[ ${cmd_idx} -eq 0 ]]; then
    if [[ "${cur}" == -* ]]; then
      COMPREPLY=($(compgen -W "${global_opts}" -- "${cur}"))
    else
      COMPREPLY=($(compgen -W "${commands}" -- "${cur}"))
    fi
    return 0
  fi

  local command="${words[cmd_idx]}"
  local sub_idx=$((cmd_idx + 1))

  case "${command}" in
)";

    for (const auto &cmd : commands_) {
      ss << "    " << cmd.name << ")\n";
      if (!cmd.subcommands.empty()) {
        if (cmd.subcommands.size() == 1 &&
            cmd.subcommands[0].name == cmd.name) {
          const std::string flags = join_flag_words(cmd.subcommands[0].options);
          ss << "      COMPREPLY=($(compgen -W \"" << flags
             << "\" -- \"${cur}\"))\n";
        } else {
          std::string sub_names;
          for (size_t j = 0; j < cmd.subcommands.size(); ++j) {
            if (j > 0) {
              sub_names += ' ';
            }
            sub_names += cmd.subcommands[j].name;
          }
          ss << "      if [[ ${cword} -eq ${sub_idx} ]]; then\n";
          ss << "        if [[ \"${cur}\" == -* ]]; then\n";
          ss << "          COMPREPLY=($(compgen -W \"-h --help\" -- "
                "\"${cur}\"))\n";
          ss << "        else\n";
          ss << "          COMPREPLY=($(compgen -W \"" << sub_names
             << "\" -- \"${cur}\"))\n";
          ss << "        fi\n";

          for (const auto &sub : cmd.subcommands) {
            const std::string flags = join_flag_words(sub.options);
            ss << R"(      elif [[ "${words[sub_idx]}" == ")" << sub.name
               << R"(" ]]; then)" << "\n";
            ss << "        COMPREPLY=($(compgen -W \"" << flags
               << "\" -- \"${cur}\"))\n";
          }
          ss << "      fi\n";
        }
      } else {
        ss << "      COMPREPLY=($(compgen -W \"-h --help\" -- \"${cur}\"))\n";
      }
      ss << "      ;;\n";
    }

    ss << R"(    *)
      ;;
  esac

  return 0
}

complete -F _grm_completions grm
)";
    return ss.str();
  }

  if (shell == "zsh") {
    std::stringstream ss;
    ss << "#compdef grm\n"
       << "# Zsh completion script for grm (Group & Telegram Manager CLI)\n"
       << "# Generated dynamically by introspection of CommandRegistry\n\n"
       << "_grm() {\n"
       << "  local context state state_descr line\n"
       << "  typeset -A opt_args\n\n"
       << "  local -a commands\n"
       << "  commands=(\n";

    for (const auto &cmd : commands_) {
      ss << "    '" << cmd.name << ":" << escape_sq_zsh(cmd.description)
         << "'\n";
    }

    ss << "  )\n\n  _arguments -s \\\n";
    write_zsh_option_specs(ss, global_option_specs(), "    ", true);
    ss << "    '--no-color[Disable ANSI colors]' \\\n"
       << "    '1: :->command' \\\n"
       << "    '*:: :->args'\n\n"
       << R"(  case $state in
    command)
      _describe -t commands 'grm command' commands
      ;;
    args)
      case $words[1] in
)";

    for (const auto &cmd : commands_) {
      const bool is_single_cmd =
          (cmd.subcommands.size() == 1 && cmd.subcommands[0].name == cmd.name);
      if (is_single_cmd) {
        ss << "        " << cmd.name << ")\n";
        ss << "          _arguments -s \\\n";
        write_zsh_option_specs(ss, cmd.subcommands[0].options, "            ",
                               false);
        ss << "          ;;\n";
      } else if (!cmd.subcommands.empty()) {
        std::string sub_list;
        for (size_t j = 0; j < cmd.subcommands.size(); ++j) {
          if (j > 0) {
            sub_list += ' ';
          }
          sub_list += cmd.subcommands[j].name;
        }
        ss << "        " << cmd.name << ")\n";
        ss << "          if (( CURRENT == 2 )); then\n";
        ss << "            _arguments '1:subcommand:(" << sub_list << ")'\n";
        ss << "          else\n";
        ss << "            case $words[2] in\n";
        for (const auto &sub : cmd.subcommands) {
          ss << "              " << sub.name << ")\n";
          ss << "                _arguments -s \\\n";
          write_zsh_option_specs(ss, sub.options, "                  ", false);
          ss << "                ;;\n";
        }
        ss << "            esac\n";
        ss << "          fi\n";
        ss << "          ;;\n";
      }
    }

    ss << R"(      esac
      ;;
  esac
}

_grm "$@"
)";
    return ss.str();
  }

  if (shell == "fish") {
    std::stringstream ss;
    ss << "# Fish completion script for grm\n"
       << "# Generated dynamically by introspection of CommandRegistry\n\n"
       << R"fish(function __grm_cmd
  set -l tokens (commandline -opc)
  set -l skip 0
  for tok in $tokens[2..]
    if test $skip -eq 1
      set skip 0
      continue
    end
    switch $tok
      case -c --config --profile -F --format --fields -N --name-format --color
        set skip 1
      case '-*'
        continue
      case '*'
        echo $tok
        return 0
    end
  end
  return 1
end

function __grm_in_cmd -a target
  set -l cmd (__grm_cmd)
  test "$cmd" = "$target"
end

function __grm_subcmd
  set -l tokens (commandline -opc)
  set -l skip 0
  set -l seen_cmd 0
  for tok in $tokens[2..]
    if test $skip -eq 1
      set skip 0
      continue
    end
    switch $tok
      case -c --config --profile -F --format --fields -N --name-format --color
        set skip 1
      case '-*'
        continue
      case '*'
        if test $seen_cmd -eq 0
          set seen_cmd 1
        else
          echo $tok
          return 0
        end
    end
  end
  return 1
end

function __grm_in_subcmd -a cmd sub
  test "(__grm_cmd)" = "$cmd"; and test "(__grm_subcmd)" = "$sub"
end

)fish";

    write_fish_option_specs(ss, "not __grm_cmd >/dev/null",
                            global_option_specs());
    ss << "complete -c grm -n 'not __grm_cmd >/dev/null' -l no-color -d "
          "'Disable ANSI color output'\n";

    for (const auto &cmd : commands_) {
      ss << "complete -c grm -f -n 'not __grm_cmd >/dev/null' -a '" << cmd.name
         << "' -d '" << escape_sq_fish(cmd.description) << "'\n";
      const bool is_single_cmd =
          (cmd.subcommands.size() == 1 && cmd.subcommands[0].name == cmd.name);
      if (is_single_cmd) {
        write_fish_option_specs(ss, "__grm_in_cmd " + cmd.name,
                                cmd.subcommands[0].options);
        continue;
      }
      for (const auto &sub : cmd.subcommands) {
        ss << "complete -c grm -f -n '__grm_in_cmd " << cmd.name
           << "; and not __grm_subcmd >/dev/null' -a '" << sub.name << "' -d '"
           << escape_sq_fish(sub.description) << "'\n";
        write_fish_option_specs(
            ss, "__grm_in_subcmd " + cmd.name + " " + sub.name, sub.options);
      }
    }
    return ss.str();
  }

  return "";
}

} // namespace grm
