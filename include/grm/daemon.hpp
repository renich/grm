/// @file daemon.hpp
/// @brief Persistent per-profile daemon AF_UNIX IPC server, client, and NDJSON
/// protocol codecs.
#pragma once

#include "grm/config.hpp"
#include "grm/formatter.hpp"
#include "grm/logger.hpp"
#include <atomic>
#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <iostream>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace grm {

/// Wire frame types exchanged over the per-profile AF_UNIX NDJSON socket.
enum class DaemonFrameType : std::uint8_t {
  Ping,
  Pong,
  Status,
  Shutdown,
  Request,
  Stdout,
  Stderr,
  Exit,
};

/// Serialized CLI command invocation sent from client to daemon.
struct DaemonRequest {
  std::vector<std::string> argv;
  std::string cwd;
  fmt::OutputFormat format{fmt::OutputFormat::Auto};
  fmt::ColorMode color_mode{fmt::ColorMode::Auto};
  NameFormat name_format{NameFormat::Username};
  log::VerbosityLevel verbosity{log::VerbosityLevel::Normal};
  std::vector<std::string> fields;
  bool pretty{false};
  bool dry_run{false};
  bool is_tty{false};
  bool no_color{false};
};

/// Live daemon telemetry returned by `DaemonClient::status()`.
struct DaemonStatus {
  int64_t pid{0};
  uint32_t uid{0};
  std::string profile;
  std::string socket_path;
  uint64_t active_watches{0};
  int64_t uptime_seconds{0};
  double ping_latency_ms{0.0};
};

/// Decoded NDJSON protocol frame.
struct DaemonFrame {
  DaemonFrameType type{DaemonFrameType::Ping};
  int exit_code{0};
  int64_t pid{0};
  uint32_t uid{0};
  std::string profile;
  std::string socket_path;
  uint64_t active_watches{0};
  int64_t uptime_seconds{0};
  std::string data;
  DaemonRequest request;
  bool ok{true};
};

/// Global CLI flags propagated when auto-spawning a detached daemon.
struct DaemonLaunchOptions {
  std::filesystem::path custom_config_path;
  bool use_test_dc{false};
  log::VerbosityLevel verbosity{log::VerbosityLevel::Normal};
};

/// Resolves the executable path of the current `grm` binary, honoring an
/// explicit override first, then `/proc/self/exe`.
[[nodiscard]] std::filesystem::path
resolve_self_executable(const std::filesystem::path &override_path = {});

/// Resolves the AF_UNIX socket path for `profile`.
/// Primary: `$XDG_RUNTIME_DIR/grm-<profile>.sock`.
/// Fallback: `$XDG_STATE_HOME/grm/profiles/<profile>/grm.sock` (or
/// `~/.local/state/grm/profiles/<profile>/grm.sock`) with `0700` parent dirs.
[[nodiscard]] std::expected<std::filesystem::path, std::string>
resolve_daemon_socket_path(std::string_view profile);

/// NDJSON line-framed request/response codec for daemon IPC.
class DaemonProtocol {
public:
  [[nodiscard]] static std::string_view encode_ping();
  [[nodiscard]] static std::string
  encode_pong(int64_t pid, std::string_view profile, uint64_t active_watches);
  [[nodiscard]] static std::string_view encode_status_request();
  [[nodiscard]] static std::string
  encode_status_response(const DaemonStatus &status);
  [[nodiscard]] static std::string_view encode_shutdown_request();
  [[nodiscard]] static std::string encode_shutdown_response(bool ok = true);
  [[nodiscard]] static std::string encode_request(const DaemonRequest &req);
  [[nodiscard]] static std::string encode_stdout(std::string_view data);
  [[nodiscard]] static std::string encode_stderr(std::string_view data);
  [[nodiscard]] static std::string encode_exit(int code);

  [[nodiscard]] static std::expected<DaemonFrame, std::string>
  decode_line(std::string_view line);
};

/// Execution callbacks supplied by the daemon command runner
/// (`cmd_daemon.cpp`).
struct DaemonServerCallbacks {
  using RpcHandler = std::function<int(const DaemonRequest &req,
                                       std::ostream &out, std::ostream &err)>;
  using WatchHandler = std::function<int(
      const DaemonRequest &req, std::function<bool(std::string_view)> emit_out,
      std::function<bool(std::string_view)> emit_err,
      std::function<bool()> is_cancelled)>;

  RpcHandler handle_rpc;
  WatchHandler handle_watch;
  bool redirect_std_streams{true};
};

/// Multi-threaded AF_UNIX stream socket server with SO_PEERCRED verification,
/// symlink/stale-socket checks, serialized RPC execution, and concurrent watch
/// fan-out with poll() disconnect cancellation.
class DaemonServer {
public:
  DaemonServer(std::filesystem::path socket_path, std::string profile,
               DaemonServerCallbacks callbacks);
  ~DaemonServer();

  DaemonServer(const DaemonServer &) = delete;
  DaemonServer &operator=(const DaemonServer &) = delete;
  DaemonServer(DaemonServer &&) = delete;
  DaemonServer &operator=(DaemonServer &&) = delete;

  /// Binds the AF_UNIX socket (cleaning up any stale socket) and spawns the
  /// accept loop thread.
  [[nodiscard]] std::expected<void, std::string> start();

  /// Requests graceful shutdown, wakes the accept loop, joins worker threads,
  /// and removes the socket file.
  void stop();

  /// Blocks until the accept loop exits (e.g., via `stop()` or `shutdown`
  /// frame).
  void wait();

  [[nodiscard]] bool is_running() const noexcept { return running_.load(); }
  [[nodiscard]] bool stop_requested() const noexcept {
    return stop_requested_.load();
  }
  [[nodiscard]] uint64_t active_watches() const noexcept {
    return active_watches_.load();
  }
  [[nodiscard]] const std::filesystem::path &socket_path() const noexcept {
    return socket_path_;
  }

private:
  struct WorkerEntry {
    std::thread thread;
    std::shared_ptr<std::atomic<bool>> done;
  };

  [[nodiscard]] std::expected<void, std::string> prepare_socket();
  void accept_loop();
  void handle_client(int client_fd);
  [[nodiscard]] bool dispatch_client_frame(int client_fd,
                                           const DaemonFrame &frame,
                                           std::mutex &write_mutex);
  void handle_request_frame(int client_fd, const DaemonRequest &req,
                            std::mutex &write_mutex);
  void handle_watch_frame(int client_fd, const DaemonRequest &req,
                          std::mutex &write_mutex);
  void signal_wakeup() const;
  void join_finished_workers();

  std::filesystem::path socket_path_;
  std::string profile_;
  DaemonServerCallbacks callbacks_;
  int listen_fd_{-1};
  int wakeup_read_fd_{-1};
  int wakeup_write_fd_{-1};
  std::chrono::steady_clock::time_point started_at_;
  std::atomic<bool> running_{false};
  std::atomic<bool> stop_requested_{false};
  std::atomic<uint64_t> active_watches_{0};
  std::mutex exec_mutex_;
  std::mutex workers_mutex_;
  std::vector<WorkerEntry> workers_;
  std::thread accept_thread_;
};

/// Local AF_UNIX client for probing and routing CLI invocations to a daemon.
class DaemonClient {
public:
  explicit DaemonClient(std::filesystem::path socket_path);

  [[nodiscard]] std::expected<DaemonFrame, std::string>
  ping(int timeout_ms = 500) const;

  [[nodiscard]] std::expected<DaemonStatus, std::string>
  status(int timeout_ms = 2000) const;

  [[nodiscard]] std::expected<void, std::string>
  shutdown(int timeout_ms = 5000) const;

  [[nodiscard]] std::expected<int, std::string>
  execute(const DaemonRequest &req, std::ostream &out = std::cout,
          std::ostream &err = std::cerr) const;

  [[nodiscard]] const std::filesystem::path &socket_path() const noexcept {
    return socket_path_;
  }

private:
  std::filesystem::path socket_path_;
};

/// Ensures a responsive daemon is running for `profile`, spawning `grm_exe`
/// detached via `fork`/`setsid` and polling `ping()` up to `timeout_ms`.
[[nodiscard]] std::expected<void, std::string> ensure_daemon_running(
    std::string_view profile, const std::filesystem::path &grm_exe,
    int timeout_ms = 5000, const DaemonLaunchOptions &launch_opts = {});

} // namespace grm
