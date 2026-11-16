/// @file cmd_admin_runtime.hpp
/// @brief Decoupled runtime context, error propagation, and shared CLI helpers
/// for the administration suites (`member`, `invite`, `user`, `session`).
#pragma once

#include "grm/app.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/string_utils.hpp"
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace grm {

/// Structured error returned by decoupled administration command handlers.
struct AdminError {
  ExitCode code{ExitCode::Error};
  std::string message;
};

/// Decoupled execution context injected by `App` or unit-test harnesses.
struct AdminRuntime {
  TdClient *client{nullptr};
  const Config *config{nullptr};
  const CliOptions *options{nullptr};
  std::function<std::expected<TdClient *, AdminError>()> ensure_authenticated;
  std::function<void(int64_t chat_id)> ensure_chat_loaded;
  std::function<void(std::string_view cmd, std::string_view subcmd)> print_help;
  std::function<std::expected<std::string, AdminError>(std::string_view prompt)>
      read_password;
  std::function<SenderInfo(const JsonValue &message_or_sender)>
      resolve_sender_info;
};

namespace admin_detail {

[[nodiscard]] inline const CliOptions &
runtime_options(const AdminRuntime &rt) noexcept {
  static const CliOptions DEFAULT_OPTIONS{};
  return rt.options != nullptr ? *rt.options : DEFAULT_OPTIONS;
}

[[nodiscard]] inline fmt::RenderOptions
make_render_options(const CliOptions &opts) {
  return fmt::RenderOptions{
      .format = opts.format,
      .color_mode = opts.color_mode,
      .verbose = (opts.verbosity >= log::VerbosityLevel::Verbose),
      .pretty = opts.pretty,
      .fields = opts.fields,
  };
}

[[nodiscard]] inline bool is_help_arg(const std::vector<std::string> &args) {
  return App::is_help_requested(args);
}

inline void invoke_help(const AdminRuntime &rt, std::string_view cmd,
                        std::string_view subcmd = {}) {
  if (rt.print_help) {
    rt.print_help(cmd, subcmd);
  }
}

[[nodiscard]] inline std::expected<TdClient *, AdminError>
require_authenticated(AdminRuntime &rt) {
  if (rt.ensure_authenticated) {
    auto res = rt.ensure_authenticated();
    if (!res) {
      return std::unexpected(res.error());
    }
    if (*res == nullptr) {
      return std::unexpected(AdminError{
          .code = ExitCode::Auth,
          .message = "TDLib client is unavailable after authentication.",
      });
    }
    rt.client = *res;
    return rt.client;
  }
  if (rt.client != nullptr) {
    return rt.client;
  }
  return std::unexpected(AdminError{
      .code = ExitCode::Auth,
      .message = "Not authenticated. Please run 'grm login' first.",
  });
}

[[nodiscard]] inline std::expected<JsonValue, AdminError>
send_tdlib_admin(TdClient &client, const std::string &method,
                 std::string_view payload, double timeout_sec,
                 std::string_view context) {
  auto res = client.send_request(method, payload, timeout_sec);
  if (!res) {
    const bool is_timeout = res.error().contains("timeout") ||
                            res.error().contains("Timeout") ||
                            res.error().contains("timed out");
    return std::unexpected(AdminError{
        .code = is_timeout ? ExitCode::Timeout : ExitCode::TdError,
        .message = std::format("{}: {}", context, res.error()),
    });
  }
  if (res->get_string("@type").value_or("") == "error") {
    const int64_t err_code = res->get_int("code").value_or(0);
    const std::string err_msg =
        res->get_string("message").value_or("Unknown error");
    return std::unexpected(AdminError{
        .code = ExitCode::TdError,
        .message =
            std::format("{}: TDLib Error [{}]: {}", context, err_code, err_msg),
    });
  }
  return *res;
}

[[nodiscard]] inline std::expected<std::string, std::string>
extract_flag_value(const std::vector<std::string> &args, size_t &index,
                   std::string_view long_flag) {
  const std::string_view cur = args[index];
  if (cur.size() > long_flag.size() && cur.starts_with(long_flag) &&
      cur[long_flag.size()] == '=') {
    return std::string(cur.substr(long_flag.size() + 1));
  }
  if (index + 1 >= args.size()) {
    return std::unexpected(std::format("Missing value for {}", long_flag));
  }
  return args[++index];
}

[[nodiscard]] inline std::expected<bool, std::string>
parse_bool_flag(std::string_view raw) {
  if (str::iequals_ascii(raw, "true") || raw == "1" ||
      str::iequals_ascii(raw, "yes")) {
    return true;
  }
  if (str::iequals_ascii(raw, "false") || raw == "0" ||
      str::iequals_ascii(raw, "no")) {
    return false;
  }
  return std::unexpected(
      std::format("Invalid boolean value '{}' (expected true or false)", raw));
}

[[nodiscard]] inline std::expected<void, std::string>
append_csv_int64_tokens(std::string_view raw, std::vector<int64_t> &out,
                        std::string_view label) {
  while (!raw.empty()) {
    const size_t comma = raw.find(',');
    std::string_view token =
        (comma == std::string_view::npos) ? raw : raw.substr(0, comma);
    token = trim(token);
    if (!token.empty()) {
      auto parsed = parse_int64(token);
      if (!parsed || *parsed == 0) {
        return std::unexpected(std::format("Invalid {} '{}'", label, token));
      }
      out.push_back(*parsed);
    }
    if (comma == std::string_view::npos) {
      break;
    }
    raw.remove_prefix(comma + 1);
  }
  return {};
}

[[nodiscard]] inline std::expected<int32_t, std::string>
parse_future_timestamp(std::string_view raw, int64_t now_sec = 0) {
  const std::string_view trimmed = trim(raw);
  if (trimmed.empty()) {
    return std::unexpected("Empty timestamp/duration value");
  }
  if (str::iequals_ascii(trimmed, "0") ||
      str::iequals_ascii(trimmed, "forever") ||
      str::iequals_ascii(trimmed, "never") ||
      str::iequals_ascii(trimmed, "permanent")) {
    return 0;
  }

  if (now_sec == 0) {
    now_sec = std::chrono::duration_cast<std::chrono::seconds>(
                  std::chrono::system_clock::now().time_since_epoch())
                  .count();
  }

  if (auto direct = parse_int64(trimmed); direct) {
    if (*direct < 0) {
      return std::unexpected(
          std::format("Timestamp/duration cannot be negative: '{}'", trimmed));
    }
    const int64_t resolved =
        (*direct >= 100000000) ? *direct : (now_sec + *direct);
    if (resolved > std::numeric_limits<int32_t>::max()) {
      return std::unexpected(
          std::format("Timestamp '{}' exceeds 32-bit Unix range", trimmed));
    }
    return static_cast<int32_t>(resolved);
  }

  // ISO-8601 date/datetime fallback (`YYYY-MM-DD`, `YYYY-MM-DD HH:MM:SS`, etc.)
  if (trimmed.size() >= 10 && trimmed[4] == '-' && trimmed[7] == '-') {
    auto iso = App::parse_since_timestamp(trimmed);
    if (!iso) {
      return std::unexpected(iso.error());
    }
    if (*iso < 0 || *iso > std::numeric_limits<int32_t>::max()) {
      return std::unexpected(
          std::format("Timestamp '{}' out of 32-bit Unix range", trimmed));
    }
    return static_cast<int32_t>(*iso);
  }

  // Duration segments such as `30m`, `2h`, `7d`, `1w`, `1h30m`
  int64_t total_secs = 0;
  size_t idx = 0;
  while (idx < trimmed.size()) {
    const size_t num_start = idx;
    while (idx < trimmed.size() &&
           std::isdigit(static_cast<unsigned char>(trimmed[idx])) != 0) {
      ++idx;
    }
    if (idx == num_start) {
      return std::unexpected(
          std::format("Invalid timestamp or duration '{}'", trimmed));
    }
    const std::string_view num_part =
        trimmed.substr(num_start, idx - num_start);
    int64_t val = 0;
    auto [ptr, ec] = std::from_chars(num_part.data(),
                                     num_part.data() + num_part.size(), val);
    if (ec != std::errc{} || ptr != num_part.data() + num_part.size()) {
      return std::unexpected(
          std::format("Duration out of range '{}'", trimmed));
    }

    char unit = 's';
    if (idx < trimmed.size()) {
      unit = static_cast<char>(
          std::tolower(static_cast<unsigned char>(trimmed[idx])));
      ++idx;
    }

    int64_t mult = 0;
    switch (unit) {
    case 's':
      mult = 1;
      break;
    case 'm':
      mult = 60;
      break;
    case 'h':
      mult = 3600;
      break;
    case 'd':
      mult = 86400;
      break;
    case 'w':
      mult = 604800;
      break;
    default:
      return std::unexpected(
          std::format("Unknown duration unit '{}' in '{}'", unit, trimmed));
    }
    if (val > 315360000 / mult) {
      return std::unexpected(
          std::format("Duration out of range '{}'", trimmed));
    }
    total_secs += val * mult;
    if (total_secs > 315360000) {
      return std::unexpected(
          std::format("Duration out of range '{}'", trimmed));
    }
  }

  const int64_t resolved = now_sec + total_secs;
  if (resolved > std::numeric_limits<int32_t>::max()) {
    return std::unexpected(
        std::format("Timestamp '{}' exceeds 32-bit Unix range", trimmed));
  }
  return static_cast<int32_t>(resolved);
}

[[nodiscard]] inline SenderInfo
resolve_sender_object(const AdminRuntime &rt, const JsonValue &sender_obj) {
  if (rt.resolve_sender_info) {
    const std::string wrapper =
        std::format(R"({{"sender_id": {}}})", sender_obj.to_string());
    if (auto parsed = JsonValue::parse(wrapper)) {
      SenderInfo info = rt.resolve_sender_info(*parsed);
      if (info.id != 0 || !info.chosen_name.empty()) {
        return info;
      }
    }
  }

  const std::string type = sender_obj.get_type().value_or("");
  if (type == "messageSenderUser") {
    const int64_t uid = sender_obj.get_int("user_id").value_or(0);
    return SenderInfo{
        .chosen_name = std::format("User {}", uid),
        .full_name = "",
        .username = "",
        .id = uid,
    };
  }
  if (type == "messageSenderChat") {
    const int64_t cid = sender_obj.get_int("chat_id").value_or(0);
    return SenderInfo{
        .chosen_name = std::format("Chat {}", cid),
        .full_name = "",
        .username = "",
        .id = cid,
    };
  }
  return SenderInfo{};
}

[[nodiscard]] inline std::expected<std::string, AdminError>
read_password_file_or_stdin(std::string_view file_path, bool from_stdin) {
  if (!file_path.empty()) {
    std::error_code ec;
    const std::filesystem::path p(file_path);
    if (!std::filesystem::exists(p, ec) || ec) {
      return std::unexpected(AdminError{
          .code = ExitCode::Auth,
          .message = std::format("Password file does not exist: {}", file_path),
      });
    }
    std::ifstream in(p);
    if (!in) {
      return std::unexpected(AdminError{
          .code = ExitCode::Auth,
          .message = std::format("Failed to open password file: {}", file_path),
      });
    }
    std::string line;
    if (!std::getline(in, line)) {
      return std::unexpected(AdminError{
          .code = ExitCode::Auth,
          .message = std::format("Password file is empty: {}", file_path),
      });
    }
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    if (line.empty()) {
      return std::unexpected(AdminError{
          .code = ExitCode::Auth,
          .message = "Password file contains an empty password",
      });
    }
    return line;
  }

  if (from_stdin) {
    std::string line;
    if (!std::getline(std::cin, line)) {
      return std::unexpected(AdminError{
          .code = ExitCode::Auth,
          .message = "Failed to read password from stdin (EOF).",
      });
    }
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    if (line.empty()) {
      return std::unexpected(AdminError{
          .code = ExitCode::Auth,
          .message = "Empty password read from stdin.",
      });
    }
    return line;
  }

  return std::unexpected(AdminError{
      .code = ExitCode::Auth,
      .message = "Password source is unavailable; provide --password-file or "
                 "--password-stdin.",
  });
}

inline void emit_mutation(const CliOptions &options, std::string_view action,
                          std::string message,
                          std::vector<fmt::MutationField> details, bool dry_run,
                          std::ostream &out = std::cout) {
  fmt::Formatter::print_mutation_result(
      fmt::MutationResult{
          .status = dry_run ? "dry_run" : "success",
          .action = std::string(action),
          .message = std::move(message),
          .details = std::move(details),
          .dry_run = dry_run,
      },
      make_render_options(options), out);
}

} // namespace admin_detail

} // namespace grm
