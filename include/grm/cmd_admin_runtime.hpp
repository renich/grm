/// @file cmd_admin_runtime.hpp
/// @brief Decoupled runtime context, error propagation, and shared CLI helpers
/// for the administration suites (`member`, `invite`, `user`, `session`).
#pragma once

#include "grm/app.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/payloads.hpp"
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
  std::function<std::optional<JsonValue>(int64_t community_id)>
      lookup_community;
};

namespace admin_detail {

using RpcOverrideFn = std::function<std::expected<JsonValue, std::string>(
    const std::string &method, std::string_view payload, double timeout_sec)>;

[[nodiscard]] inline const RpcOverrideFn *&active_rpc_override() noexcept {
  static thread_local const RpcOverrideFn *fn = nullptr;
  return fn;
}

/// RAII guard installing a thread-local TDLib RPC override for deterministic
/// unit testing without modifying `AdminRuntime` aggregate fields.
struct ScopedRpcOverride {
  RpcOverrideFn fn;
  const RpcOverrideFn *prev{nullptr};

  explicit ScopedRpcOverride(RpcOverrideFn callback)
      : fn(std::move(callback)), prev(active_rpc_override()) {
    active_rpc_override() = &fn;
  }
  ~ScopedRpcOverride() { active_rpc_override() = prev; }

  ScopedRpcOverride(const ScopedRpcOverride &) = delete;
  ScopedRpcOverride &operator=(const ScopedRpcOverride &) = delete;
  ScopedRpcOverride(ScopedRpcOverride &&) = delete;
  ScopedRpcOverride &operator=(ScopedRpcOverride &&) = delete;
};

// 100000000 (~1973-03-03 UTC) separates relative seconds from Unix timestamps.
constexpr int64_t MIN_ABSOLUTE_UNIX_TIMESTAMP = 100000000;
// 10 years in seconds prevents signed overflow when adding relative durations.
constexpr int64_t MAX_RELATIVE_DURATION_SECS = 315360000;

/// Inclusive integer range for validated int32 CLI flags.
struct Int32Range {
  int32_t min{0};
  int32_t max{std::numeric_limits<int32_t>::max()};
};

/// Flag name and error label pair for ID flag parsing.
struct FlagIdTarget {
  std::string_view long_flag;
  std::string_view label;
};

/// Specification for a standard dry-run + live TDLib mutation execution.
struct MutationRequest {
  std::string_view action;
  std::string method;
  std::string payload;
  std::vector<fmt::MutationField> details;
  std::string dry_run_message;
  std::string success_message;
  std::string error_context;
  int64_t chat_id{0};
  double timeout_sec{15.0};
};

/// Returns the active `CliOptions` or default-constructed options when unset.
[[nodiscard]] inline const CliOptions &
runtime_options(const AdminRuntime &rt) noexcept {
  static const CliOptions DEFAULT_OPTIONS{};
  return rt.options != nullptr ? *rt.options : DEFAULT_OPTIONS;
}

/// Converts CLI options into `fmt::RenderOptions`.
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

/// Returns true if `--help` or `-h` appears in `args`.
[[nodiscard]] inline bool is_help_arg(const std::vector<std::string> &args) {
  return App::is_help_requested(args);
}

/// Invokes the registered help callback for a command or subcommand.
inline void invoke_help(const AdminRuntime &rt, std::string_view cmd,
                        std::string_view subcmd = {}) {
  if (rt.print_help) {
    rt.print_help(cmd, subcmd);
  }
}

/// Returns true when `token` starts with `-` and is not a negative integer ID.
[[nodiscard]] inline bool is_flag_token(std::string_view token) noexcept {
  return token.starts_with('-') && !parse_int64(token).has_value();
}

/// Parses a non-zero 64-bit identifier (allows negative chat/channel IDs).
[[nodiscard]] inline std::expected<int64_t, std::string>
parse_nonzero_id(std::string_view token, std::string_view label) {
  auto val = parse_int64(token);
  if (!val || *val == 0) {
    return std::unexpected(std::format("Invalid {}: '{}'", label, token));
  }
  return *val;
}

/// Parses a strictly positive 64-bit identifier (required for `user_id`, etc.).
[[nodiscard]] inline std::expected<int64_t, std::string>
parse_positive_id(std::string_view token, std::string_view label) {
  auto val = parse_int64(token);
  if (!val || *val <= 0) {
    return std::unexpected(std::format("Invalid {}: '{}'", label, token));
  }
  return *val;
}

/// Verifies runtime authentication and populates `rt.client` when available.
[[nodiscard]] inline std::expected<void, AdminError>
ensure_runtime_ready(AdminRuntime &rt) {
  const bool has_override = (active_rpc_override() != nullptr);
  if (rt.ensure_authenticated) {
    auto res = rt.ensure_authenticated();
    if (!res) {
      return std::unexpected(res.error());
    }
    if (*res == nullptr && !has_override) {
      return std::unexpected(AdminError{
          .code = ExitCode::Auth,
          .message = "TDLib client is unavailable after authentication.",
      });
    }
    if (*res != nullptr) {
      rt.client = *res;
    }
    return {};
  }
  if (rt.client != nullptr || has_override) {
    return {};
  }
  return std::unexpected(AdminError{
      .code = ExitCode::Auth,
      .message = "Not authenticated. Please run 'grm login' first.",
  });
}

/// Dispatches a TDLib RPC via active `ScopedRpcOverride` (if installed) or
/// `rt.client`, returning raw JSON responses including TDLib `error` objects.
[[nodiscard]] inline std::expected<JsonValue, std::string>
send_tdlib_raw(const AdminRuntime &rt, const std::string &method,
               std::string_view payload, double timeout_sec) {
  if (const auto *override_fn = active_rpc_override();
      override_fn != nullptr && *override_fn) {
    return (*override_fn)(method, payload, timeout_sec);
  }
  if (rt.client == nullptr) {
    return std::unexpected("TDLib client is not initialized.");
  }
  return rt.client->send_request(method, payload, timeout_sec);
}

/// Dispatches a TDLib RPC and maps transport timeouts and TDLib `error`
/// objects into semantic `AdminError` values.
[[nodiscard]] inline std::expected<JsonValue, AdminError>
send_tdlib_admin(const AdminRuntime &rt, const std::string &method,
                 std::string_view payload, double timeout_sec,
                 std::string_view context) {
  auto res = send_tdlib_raw(rt, method, payload, timeout_sec);
  if (!res) {
    const bool is_timeout = res.error().contains("timeout") ||
                            res.error().contains("Timeout") ||
                            res.error().contains("timed out");
    return std::unexpected(AdminError{
        .code = is_timeout ? ExitCode::Timeout : ExitCode::TdError,
        .message = std::format("{}: {}", context, res.error()),
    });
  }
  if (res->get_type().value_or("") == "error") {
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

/// Overload preserving direct `TdClient &` callers.
[[nodiscard]] inline std::expected<JsonValue, AdminError>
send_tdlib_admin(TdClient &client, const std::string &method,
                 std::string_view payload, double timeout_sec,
                 std::string_view context) {
  AdminRuntime direct_rt;
  direct_rt.client = &client;
  return send_tdlib_admin(direct_rt, method, payload, timeout_sec, context);
}

/// Extracts `--flag=value` or `--flag value` from `args` at `index`.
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

/// Extracts and validates an `int32_t` flag within `range`.
[[nodiscard]] inline std::expected<int32_t, std::string>
parse_flag_int32(const std::vector<std::string> &args, size_t &index,
                 std::string_view long_flag, Int32Range range,
                 std::string_view err_msg) {
  auto raw = extract_flag_value(args, index, long_flag);
  if (!raw) {
    return std::unexpected(raw.error());
  }
  auto parsed = parse_int32(*raw);
  if (!parsed || *parsed < range.min || *parsed > range.max) {
    return std::unexpected(std::string(err_msg));
  }
  return *parsed;
}

/// Extracts and validates an `int64_t` flag `>= min_val`.
[[nodiscard]] inline std::expected<int64_t, std::string>
parse_flag_int64(const std::vector<std::string> &args, size_t &index,
                 std::string_view long_flag, int64_t min_val,
                 std::string_view label) {
  auto raw = extract_flag_value(args, index, long_flag);
  if (!raw) {
    return std::unexpected(raw.error());
  }
  auto parsed = parse_int64(*raw);
  if (!parsed || *parsed < min_val) {
    return std::unexpected(std::format("Invalid {}: '{}'", label, *raw));
  }
  return *parsed;
}

/// Extracts and validates a strictly positive 64-bit ID flag.
[[nodiscard]] inline std::expected<int64_t, std::string>
parse_flag_positive_id(const std::vector<std::string> &args, size_t &index,
                       FlagIdTarget target) {
  auto raw = extract_flag_value(args, index, target.long_flag);
  if (!raw) {
    return std::unexpected(raw.error());
  }
  return parse_positive_id(*raw, target.label);
}

/// Parses boolean CLI flag values (`true`/`1`/`yes` or `false`/`0`/`no`).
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

/// Splits comma-separated 64-bit IDs into `out`, enforcing non-zero or strictly
/// positive (`positive_only == true`) values.
[[nodiscard]] inline std::expected<void, std::string>
append_csv_int64_tokens(std::string_view raw, std::vector<int64_t> &out,
                        std::string_view label, bool positive_only = false) {
  while (!raw.empty()) {
    const size_t comma = raw.find(',');
    std::string_view token =
        (comma == std::string_view::npos) ? raw : raw.substr(0, comma);
    token = trim(token);
    if (!token.empty()) {
      auto parsed = positive_only ? parse_positive_id(token, label)
                                  : parse_nonzero_id(token, label);
      if (!parsed) {
        return std::unexpected(parsed.error());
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

/// Returns `now_sec` if non-zero, otherwise the current system Unix epoch.
[[nodiscard]] inline int64_t resolve_unix_now(int64_t now_sec) noexcept {
  if (now_sec != 0) {
    return now_sec;
  }
  return std::chrono::duration_cast<std::chrono::seconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

/// Maps a single duration unit suffix (`s`, `m`, `h`, `d`, `w`) to seconds.
[[nodiscard]] inline std::expected<int64_t, std::string>
duration_unit_multiplier(char unit, std::string_view full_input) {
  switch (unit) {
  case 's':
    return 1;
  case 'm':
    return 60;
  case 'h':
    return 3600;
  case 'd':
    return 86400;
  case 'w':
    return 604800;
  default:
    return std::unexpected(
        std::format("Unknown duration unit '{}' in '{}'", unit, full_input));
  }
}

/// Parses compound relative durations such as `30m`, `2h`, `7d`, `1w`, `1h30m`.
[[nodiscard]] inline std::expected<int64_t, std::string>
parse_duration_seconds(std::string_view trimmed) {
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
    auto mult = duration_unit_multiplier(unit, trimmed);
    if (!mult) {
      return std::unexpected(mult.error());
    }
    if (val > MAX_RELATIVE_DURATION_SECS / *mult ||
        total_secs + (val * *mult) > MAX_RELATIVE_DURATION_SECS) {
      return std::unexpected(
          std::format("Duration out of range '{}'", trimmed));
    }
    total_secs += (val * *mult);
  }
  return total_secs;
}

/// Parses `0`/`forever`, Unix timestamps, ISO-8601 dates, or relative
/// durations into a 32-bit TDLib expiration Unix timestamp.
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

  const int64_t base_now = resolve_unix_now(now_sec);
  int64_t resolved = 0;
  if (auto direct = parse_int64(trimmed); direct) {
    if (*direct < 0) {
      return std::unexpected(
          std::format("Timestamp/duration cannot be negative: '{}'", trimmed));
    }
    resolved = (*direct >= MIN_ABSOLUTE_UNIX_TIMESTAMP) ? *direct
                                                        : (base_now + *direct);
  } else if (trimmed.size() >= 10 && trimmed[4] == '-' && trimmed[7] == '-') {
    auto iso = App::parse_since_timestamp(trimmed);
    if (!iso) {
      return std::unexpected(iso.error());
    }
    resolved = *iso;
  } else {
    auto dur = parse_duration_seconds(trimmed);
    if (!dur) {
      return std::unexpected(dur.error());
    }
    resolved = base_now + *dur;
  }

  if (resolved < 0 || resolved > std::numeric_limits<int32_t>::max()) {
    return std::unexpected(
        std::format("Timestamp '{}' out of 32-bit Unix range", trimmed));
  }
  return static_cast<int32_t>(resolved);
}

/// Extracts and parses a future timestamp CLI flag.
[[nodiscard]] inline std::expected<int32_t, std::string>
parse_flag_timestamp(const std::vector<std::string> &args, size_t &index,
                     std::string_view long_flag, int64_t now_sec) {
  auto raw = extract_flag_value(args, index, long_flag);
  if (!raw) {
    return std::unexpected(raw.error());
  }
  return parse_future_timestamp(*raw, now_sec);
}

/// Resolves a TDLib `MessageSender` object using `rt.resolve_sender_info` or
/// deterministic ID fallback.
[[nodiscard]] inline SenderInfo
resolve_sender_object(const AdminRuntime &rt, const JsonValue &sender_obj) {
  if (rt.resolve_sender_info) {
    const std::string wrapper =
        payloads::build_sender_id_wrapper_json(sender_obj.to_string());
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

/// Strips trailing CR and rejects empty passwords.
[[nodiscard]] inline std::expected<std::string, AdminError>
strip_cr_and_validate_password(std::string line, std::string_view source) {
  if (!line.empty() && line.back() == '\r') {
    line.pop_back();
  }
  if (line.empty()) {
    return std::unexpected(AdminError{
        .code = ExitCode::Auth,
        .message = std::format("Empty password read from {}.", source),
    });
  }
  return line;
}

/// Reads the first line of a password file.
[[nodiscard]] inline std::expected<std::string, AdminError>
read_password_from_file(std::string_view file_path) {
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
  return strip_cr_and_validate_password(std::move(line), "password file");
}

/// Reads a 2FA cloud password from a file path or standard input.
[[nodiscard]] inline std::expected<std::string, AdminError>
read_password_file_or_stdin(std::string_view file_path, bool from_stdin) {
  if (!file_path.empty()) {
    return read_password_from_file(file_path);
  }
  if (from_stdin) {
    std::string line;
    if (!std::getline(std::cin, line)) {
      return std::unexpected(AdminError{
          .code = ExitCode::Auth,
          .message = "Failed to read password from stdin (EOF).",
      });
    }
    return strip_cr_and_validate_password(std::move(line), "stdin");
  }
  return std::unexpected(AdminError{
      .code = ExitCode::Auth,
      .message = "Password source is unavailable; provide --password-file or "
                 "--password-stdin.",
  });
}

/// Emits a structured mutation result to `out`.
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

/// Emits dry-run output if `runtime_options(rt).dry_run` is enabled, returning
/// true when handled.
[[nodiscard]] inline bool
maybe_emit_dry_run(const AdminRuntime &rt, std::string_view action,
                   std::string message, std::vector<fmt::MutationField> details,
                   std::string_view payload, std::ostream &out = std::cout) {
  const CliOptions &opts = runtime_options(rt);
  if (!opts.dry_run) {
    return false;
  }
  if (!payload.empty()) {
    details.push_back({"payload", std::string(payload), true});
  }
  emit_mutation(opts, action, std::move(message), std::move(details), true,
                out);
  return true;
}

/// Executes a standard mutating TDLib command honoring `--dry-run`, auth,
/// optional `ensure_chat_loaded`, RPC execution, and mutation emission.
[[nodiscard]] inline std::expected<int, AdminError>
execute_tdlib_mutation(AdminRuntime &rt, MutationRequest req,
                       std::ostream &out = std::cout) {
  if (maybe_emit_dry_run(rt, req.action, std::move(req.dry_run_message),
                         req.details, req.payload, out)) {
    return 0;
  }
  if (auto auth = ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  if (req.chat_id != 0 && rt.ensure_chat_loaded) {
    rt.ensure_chat_loaded(req.chat_id);
  }
  auto res = send_tdlib_admin(rt, req.method, req.payload, req.timeout_sec,
                              req.error_context);
  if (!res) {
    return std::unexpected(res.error());
  }
  emit_mutation(runtime_options(rt), req.action, std::move(req.success_message),
                std::move(req.details), false, out);
  return 0;
}

} // namespace admin_detail

} // namespace grm
