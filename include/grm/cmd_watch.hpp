/// @file cmd_watch.hpp
/// @brief Real-time TDLib update watcher (`grm watch` / `grm msg tail`), update
/// normalization, streaming output, and injection-safe non-blocking `--exec`
/// dispatch.
#pragma once

#include "grm/app.hpp"
#include "grm/config.hpp"
#include "grm/json_utils.hpp"
#include "grm/td_client.hpp"
#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace grm {

/// Bitmask categories for filtering normalized `WatchEvent` updates.
enum class WatchEventKind : std::uint8_t {
  None = 0U,
  Message = 1U << 0U,
  Edit = 1U << 1U,
  Delete = 1U << 2U,
  Reaction = 1U << 3U,
  Story = 1U << 4U,
  Chat = 1U << 5U,
  All = static_cast<std::uint8_t>((1U << 6U) - 1U),
};

/// Parsed options for `grm watch` / `grm msg tail`.
struct WatchOptions {
  std::optional<int64_t> chat_id;
  std::uint8_t type_mask{static_cast<std::uint8_t>(WatchEventKind::All)};
  std::string exec_cmd;
  int64_t limit{0};
  double timeout_seconds{0.0};
  bool help{false};

  [[nodiscard]] bool matches_type(std::string_view event_type) const noexcept;
};

/// Normalized live event emitted by `grm watch`.
struct WatchEvent {
  std::string event_type;
  std::string tdlib_update;
  int64_t chat_id{0};
  int64_t message_id{0};
  int64_t sender_id{0};
  int64_t timestamp{0};
  std::string text;
};

/// Streaming output and disconnect cancellation hooks for `run_watch_command`.
struct WatchCallbacks {
  std::function<bool(std::string_view)> on_output;
  std::function<bool(std::string_view)> on_error;
  std::function<bool()> poll_cancelled;
};

/// Cancellation and deadline controls for non-blocking `dispatch_exec_hook`.
struct ExecHookOptions {
  std::function<bool()> is_cancelled;
  std::optional<std::chrono::steady_clock::time_point> deadline;
};

/// Parses CLI flags for `grm watch` / `grm msg tail`.
[[nodiscard]] bool parse_watch_args(const std::vector<std::string> &args,
                                    WatchOptions &opts, std::string &err);

/// Normalizes one of the 9 supported TDLib update objects into a `WatchEvent`.
/// Returns `std::nullopt` for unrelated TDLib updates.
[[nodiscard]] std::optional<WatchEvent>
normalize_watch_update(const JsonValue &update);

/// Serializes `event` into a JSON string (single-line when `pretty == false`).
[[nodiscard]] std::string serialize_watch_event_json(const WatchEvent &event,
                                                     bool pretty = false);

/// Renders `event` according to `format` and `pretty`, ending with `\n`.
[[nodiscard]] std::string format_watch_event(const WatchEvent &event,
                                             fmt::OutputFormat format,
                                             bool pretty = false);

/// Splits `cmd` into argv tokens respecting quotes/escapes without shell
/// interpolation.
[[nodiscard]] std::expected<std::vector<std::string>, std::string>
split_exec_command(std::string_view cmd);

/// Executes `argv` directly via `fork` + `execvpe` (no `/bin/sh`), piping the
/// serialized JSON `event` on child `stdin`, setting `FD_CLOEXEC` on inherited
/// descriptors, and polling `waitpid(..., WNOHANG)` so cancellation/`--timeout`
/// cleanly terminates hung hooks.
[[nodiscard]] std::expected<int, std::string>
dispatch_exec_hook(const std::vector<std::string> &argv,
                   const WatchEvent &event,
                   const ExecHookOptions &hook_opts = {});

/// Subscribes to `client` updates via RAII `CallbackGuard` and streams
/// normalized events until `--limit`, `--timeout`, `poll_cancelled`, or
/// `SIGINT`/`SIGTERM`.
[[nodiscard]] std::expected<int, std::string>
run_watch_command(TdClient &client, const CliOptions &options,
                  const std::vector<std::string> &args,
                  WatchCallbacks callbacks, ExitCode &out_exit_code);

} // namespace grm
