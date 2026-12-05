/// @file daemon.cpp
/// @brief AF_UNIX IPC server/client, NDJSON protocol codecs, thread-safe stream
/// framing, and detached daemon spawning.
#include "grm/daemon.hpp"

#include "grm/json_utils.hpp"
#include "grm/string_utils.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <format>
#include <memory>
#include <poll.h>
#include <span>
#include <sstream>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <system_error>
#include <unistd.h>
#include <utility>

namespace grm {

namespace {

constexpr size_t kMaxNdjsonLineBytes = size_t{16} * size_t{1024} * size_t{1024};
constexpr size_t kStreamChunkBytes = 4096U;

[[nodiscard]] std::expected<void, std::string>
ensure_secure_dir(const std::filesystem::path &dir) {
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  if (ec) {
    return std::unexpected("Failed to create socket directory '" +
                           dir.string() + "': " + ec.message());
  }
  std::filesystem::permissions(dir, std::filesystem::perms::owner_all,
                               std::filesystem::perm_options::replace, ec);
  if (ec) {
    return std::unexpected("Failed to set 0700 permissions on '" +
                           dir.string() + "': " + ec.message());
  }
  return {};
}

[[nodiscard]] bool is_dir_writable(const std::filesystem::path &dir) noexcept {
  std::error_code ec;
  if (!std::filesystem::exists(dir, ec) || ec) {
    return false;
  }
  if (!std::filesystem::is_directory(dir, ec) || ec) {
    return false;
  }
  return ::access(dir.c_str(), W_OK | X_OK) == 0;
}

[[nodiscard]] const sockaddr *as_sockaddr(const sockaddr_un &addr) noexcept {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return reinterpret_cast<const sockaddr *>(&addr);
}

[[nodiscard]] std::expected<sockaddr_un, std::string>
make_unix_addr(const std::filesystem::path &path) {
  const std::string s = path.string();
  sockaddr_un addr{};
  std::span<char> sun_span(addr.sun_path);
  if (s.empty() || s.size() >= sun_span.size()) {
    return std::unexpected("UNIX socket path exceeds maximum length: " + s);
  }
  addr.sun_family = AF_UNIX;
  std::ranges::copy(s, sun_span.begin());
  sun_span[s.size()] = '\0';
  return addr;
}

struct ScopedFd {
  int fd{-1};
  explicit ScopedFd(int f = -1) noexcept : fd(f) {}
  ~ScopedFd() { reset(); }
  ScopedFd(const ScopedFd &) = delete;
  ScopedFd &operator=(const ScopedFd &) = delete;
  ScopedFd(ScopedFd &&other) noexcept : fd(std::exchange(other.fd, -1)) {}
  ScopedFd &operator=(ScopedFd &&other) noexcept {
    if (this != &other) {
      reset();
      fd = std::exchange(other.fd, -1);
    }
    return *this;
  }
  void reset(int new_fd = -1) noexcept {
    if (fd >= 0) {
      ::close(fd);
    }
    fd = new_fd;
  }
  [[nodiscard]] int release() noexcept { return std::exchange(fd, -1); }
};

[[nodiscard]] std::expected<void, std::string>
send_all_nosignal(int fd, std::string_view bytes) {
  size_t sent = 0;
  while (sent < bytes.size()) {
    const ssize_t n =
        ::send(fd, bytes.data() + sent, bytes.size() - sent, MSG_NOSIGNAL);
    if (n < 0) {
      if (errno == EINTR) {
        continue;
      }
      return std::unexpected(
          std::format("Socket write failed: {}", std::strerror(errno)));
    }
    sent += static_cast<size_t>(n);
  }
  return {};
}

[[nodiscard]] std::expected<void, std::string>
send_ndjson_line(int fd, std::string_view json_line) {
  std::string framed;
  framed.reserve(json_line.size() + 1);
  framed.append(json_line);
  if (framed.empty() || framed.back() != '\n') {
    framed.push_back('\n');
  }
  return send_all_nosignal(fd, framed);
}

void send_ndjson_best_effort(int fd, std::string_view json_line) {
  auto res = send_ndjson_line(fd, json_line);
  (void)res;
}

[[nodiscard]] std::expected<std::optional<std::string>, std::string>
pop_buffered_ndjson_line(std::string &buffer) {
  const size_t nl = buffer.find('\n');
  if (nl != std::string::npos) {
    if (nl > kMaxNdjsonLineBytes) {
      return std::unexpected("NDJSON frame exceeds maximum allowed size");
    }
    std::string line = buffer.substr(0, nl);
    buffer.erase(0, nl + 1);
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    return std::optional<std::string>{std::move(line)};
  }
  if (buffer.size() > kMaxNdjsonLineBytes) {
    return std::unexpected("NDJSON frame exceeds maximum allowed size");
  }
  return std::optional<std::string>{std::nullopt};
}

[[nodiscard]] std::expected<void, std::string>
wait_socket_readable(int fd, std::chrono::milliseconds timeout,
                     std::chrono::steady_clock::time_point deadline) {
  for (;;) {
    int wait_ms = -1;
    if (timeout.count() >= 0) {
      const auto remaining =
          std::chrono::duration_cast<std::chrono::milliseconds>(
              deadline - std::chrono::steady_clock::now());
      if (remaining.count() <= 0) {
        return std::unexpected("Socket read timed out");
      }
      wait_ms = static_cast<int>(remaining.count());
    }

    pollfd pfd{};
    pfd.fd = fd;
    pfd.events = POLLIN;
    const int prc = ::poll(&pfd, 1, wait_ms);
    if (prc < 0) {
      if (errno == EINTR) {
        continue;
      }
      return std::unexpected(
          std::format("Socket poll failed: {}", std::strerror(errno)));
    }
    if (prc == 0) {
      return std::unexpected("Socket read timed out");
    }
    return {};
  }
}

[[nodiscard]] std::expected<std::string, std::string>
read_ndjson_line(int fd, std::string &buffer, int timeout_ms) {
  std::array<char, kStreamChunkBytes> chunk{};
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);

  for (;;) {
    auto popped = pop_buffered_ndjson_line(buffer);
    if (!popped) {
      return std::unexpected(popped.error());
    }
    if (*popped) {
      return std::move(**popped);
    }

    if (auto ready = wait_socket_readable(
            fd, std::chrono::milliseconds(timeout_ms), deadline);
        !ready) {
      return std::unexpected(ready.error());
    }

    const ssize_t n = ::recv(fd, chunk.data(), chunk.size(), 0);
    if (n < 0) {
      if (errno == EINTR) {
        continue;
      }
      return std::unexpected(
          std::format("Socket read failed: {}", std::strerror(errno)));
    }
    if (n == 0) {
      return std::unexpected("EOF");
    }
    buffer.append(chunk.data(), static_cast<size_t>(n));
  }
}

[[nodiscard]] std::expected<ScopedFd, std::string>
connect_unix_socket(const std::filesystem::path &socket_path, int timeout_ms) {
  auto addr_res = make_unix_addr(socket_path);
  if (!addr_res) {
    return std::unexpected(addr_res.error());
  }

  ScopedFd fd(::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0));
  if (fd.fd < 0) {
    return std::unexpected(std::format("Failed to create AF_UNIX socket: {}",
                                       std::strerror(errno)));
  }

  if (timeout_ms > 0) {
    timeval tv{};
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = static_cast<suseconds_t>((timeout_ms % 1000) * 1000);
    ::setsockopt(fd.fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    ::setsockopt(fd.fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
  }

  for (;;) {
    const int rc = ::connect(fd.fd, as_sockaddr(*addr_res), sizeof(*addr_res));
    if (rc == 0) {
      return fd;
    }
    if (errno == EINTR) {
      continue;
    }
    return std::unexpected(
        std::format("Failed to connect to daemon socket '{}': {}",
                    socket_path.string(), std::strerror(errno)));
  }
}

[[nodiscard]] bool has_poll_flag(short revents, unsigned int mask) noexcept {
  return (static_cast<unsigned int>(revents) & mask) != 0U;
}

[[nodiscard]] bool is_client_disconnected(int fd) noexcept {
  pollfd pfd{};
  pfd.fd = fd;
  pfd.events = POLLIN | POLLERR | POLLHUP | POLLRDHUP;
  const int rc = ::poll(&pfd, 1, 0);
  if (rc < 0) {
    return errno != EINTR;
  }
  if (rc == 0) {
    return false;
  }
  if (has_poll_flag(pfd.revents,
                    static_cast<unsigned int>(POLLERR | POLLHUP | POLLRDHUP))) {
    return true;
  }
  if (has_poll_flag(pfd.revents, static_cast<unsigned int>(POLLIN))) {
    char peek_byte = 0;
    const ssize_t n = ::recv(fd, &peek_byte, 1, MSG_PEEK | MSG_DONTWAIT);
    if (n == 0) {
      return true;
    }
    if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
      return true;
    }
  }
  return false;
}

[[nodiscard]] bool
is_watch_argv(const std::vector<std::string> &argv) noexcept {
  if (argv.empty()) {
    return false;
  }
  if (argv[0] == "watch") {
    return true;
  }
  return argv.size() >= 2 && argv[0] == "msg" && argv[1] == "tail";
}

/// Mutex-protected streambuf bridging RPC `std::ostream` output to NDJSON
/// frames.
class FrameStreamBuf final : public std::streambuf {
public:
  using SinkFn = std::function<bool(std::string_view)>;

  explicit FrameStreamBuf(SinkFn sink) : sink_(std::move(sink)) {}
  ~FrameStreamBuf() override {
    std::scoped_lock lock(mutex_);
    (void)flush_locked();
  }

  FrameStreamBuf(const FrameStreamBuf &) = delete;
  FrameStreamBuf &operator=(const FrameStreamBuf &) = delete;
  FrameStreamBuf(FrameStreamBuf &&) = delete;
  FrameStreamBuf &operator=(FrameStreamBuf &&) = delete;

protected:
  int_type overflow(int_type ch) override {
    if (ch != traits_type::eof()) {
      std::scoped_lock lock(mutex_);
      const char c = traits_type::to_char_type(ch);
      buf_.push_back(c);
      if ((c == '\n' || buf_.size() >= kStreamChunkBytes) && !flush_locked()) {
        return traits_type::eof();
      }
    }
    return ch;
  }

  std::streamsize xsputn(const char *s, std::streamsize count) override {
    if (count <= 0) {
      return 0;
    }
    std::scoped_lock lock(mutex_);
    buf_.append(s, static_cast<size_t>(count));
    if ((buf_.contains('\n') || buf_.size() >= kStreamChunkBytes) &&
        !flush_locked()) {
      return 0;
    }
    return count;
  }

  int sync() override {
    std::scoped_lock lock(mutex_);
    return flush_locked() ? 0 : -1;
  }

private:
  bool flush_locked() {
    if (buf_.empty()) {
      return true;
    }
    const bool ok = sink_ ? sink_(buf_) : true;
    buf_.clear();
    return ok;
  }

  std::mutex mutex_;
  SinkFn sink_;
  std::string buf_;
};

/// Redirects ONLY `std::cout` under `exec_mutex_`; never mutates global
/// `std::cerr.rdbuf()` so background `TdClient` threads log without racing.
class ScopedStdCoutRedirect {
public:
  ScopedStdCoutRedirect(std::streambuf *new_out, bool enabled)
      : enabled_(enabled) {
    if (enabled_) {
      old_out_ = std::cout.rdbuf(new_out);
    }
  }

  ~ScopedStdCoutRedirect() {
    if (enabled_) {
      std::cout.flush();
      std::cout.rdbuf(old_out_);
    }
  }

  ScopedStdCoutRedirect(const ScopedStdCoutRedirect &) = delete;
  ScopedStdCoutRedirect &operator=(const ScopedStdCoutRedirect &) = delete;
  ScopedStdCoutRedirect(ScopedStdCoutRedirect &&) = delete;
  ScopedStdCoutRedirect &operator=(ScopedStdCoutRedirect &&) = delete;

private:
  bool enabled_{false};
  std::streambuf *old_out_{nullptr};
};

struct WatchCounterGuard {
  std::atomic<uint64_t> &counter;
  explicit WatchCounterGuard(std::atomic<uint64_t> &c) noexcept : counter(c) {
    counter.fetch_add(1, std::memory_order_relaxed);
  }
  ~WatchCounterGuard() { counter.fetch_sub(1, std::memory_order_relaxed); }
  WatchCounterGuard(const WatchCounterGuard &) = delete;
  WatchCounterGuard &operator=(const WatchCounterGuard &) = delete;
  WatchCounterGuard(WatchCounterGuard &&) = delete;
  WatchCounterGuard &operator=(WatchCounterGuard &&) = delete;
};

[[nodiscard]] std::vector<std::string>
build_daemon_spawn_argv(std::string_view profile,
                        const std::filesystem::path &grm_exe,
                        const DaemonLaunchOptions &launch_opts) {
  std::vector<std::string> args;
  args.push_back(grm_exe.string());
  if (!launch_opts.custom_config_path.empty()) {
    args.emplace_back("-c");
    args.push_back(launch_opts.custom_config_path.string());
  }
  if (launch_opts.use_test_dc) {
    args.emplace_back("-T");
  }
  if (launch_opts.verbosity == log::VerbosityLevel::Debug) {
    args.emplace_back("-d");
  } else if (launch_opts.verbosity == log::VerbosityLevel::Verbose) {
    args.emplace_back("-v");
  } else if (launch_opts.verbosity == log::VerbosityLevel::Quiet) {
    args.emplace_back("-q");
  }
  args.emplace_back("--profile");
  args.emplace_back(profile);
  args.emplace_back("daemon");
  args.emplace_back("run");
  return args;
}

[[nodiscard]] std::expected<void, std::string>
spawn_detached_daemon(std::string_view profile,
                      const std::filesystem::path &grm_exe,
                      const DaemonLaunchOptions &launch_opts) {
  // Materialize argv pointers before fork() so the child performs zero heap
  // allocations prior to execvp() in a multi-threaded process.
  std::vector<std::string> argv_storage =
      build_daemon_spawn_argv(profile, grm_exe, launch_opts);
  std::vector<char *> argv_exec;
  argv_exec.reserve(argv_storage.size() + 1);
  for (auto &tok : argv_storage) {
    argv_exec.push_back(tok.data());
  }
  argv_exec.push_back(nullptr);

  const pid_t first_pid = ::fork();
  if (first_pid < 0) {
    return std::unexpected(std::format("Failed to fork daemon launcher: {}",
                                       std::strerror(errno)));
  }

  if (first_pid == 0) {
    if (::setsid() < 0) {
      ::_exit(126);
    }
    const pid_t second_pid = ::fork();
    if (second_pid < 0) {
      ::_exit(126);
    }
    if (second_pid > 0) {
      ::_exit(0);
    }

    const int dev_null = ::open("/dev/null", O_RDWR | O_CLOEXEC);
    if (dev_null >= 0) {
      (void)::dup2(dev_null, STDIN_FILENO);
      (void)::dup2(dev_null, STDOUT_FILENO);
      (void)::dup2(dev_null, STDERR_FILENO);
      if (dev_null > STDERR_FILENO) {
        ::close(dev_null);
      }
    }

    ::execvp(argv_exec[0], argv_exec.data());
    ::_exit(127);
  }

  int status = 0;
  while (::waitpid(first_pid, &status, 0) < 0) {
    if (errno != EINTR) {
      break;
    }
  }
  return {};
}

[[nodiscard]] DaemonFrame decode_status_frame(const JsonValue &parsed) {
  DaemonFrame frame;
  frame.type = DaemonFrameType::Status;
  frame.pid = parsed.get_int("pid").value_or(0);
  frame.uid = static_cast<uint32_t>(
      std::max<int64_t>(0, parsed.get_int("uid").value_or(0)));
  frame.profile = parsed.get_string("profile").value_or("");
  frame.socket_path = parsed.get_string("socket_path").value_or("");
  frame.active_watches = static_cast<uint64_t>(
      std::max<int64_t>(0, parsed.get_int("active_watches").value_or(0)));
  frame.uptime_seconds = parsed.get_int("uptime_seconds").value_or(0);
  return frame;
}

[[nodiscard]] DaemonFrame decode_request_frame(const JsonValue &parsed) {
  DaemonFrame frame;
  frame.type = DaemonFrameType::Request;
  for (const auto &arg_val : parsed.get_array("argv")) {
    if (auto s = arg_val.as_string()) {
      frame.request.argv.push_back(*s);
    }
  }
  if (auto fmt_str = parsed.get_string("format")) {
    frame.request.format =
        parse_output_format(*fmt_str).value_or(fmt::OutputFormat::Auto);
  }
  if (auto color_str = parsed.get_string("color")) {
    frame.request.color_mode =
        parse_color_mode(*color_str).value_or(fmt::ColorMode::Auto);
  }
  if (auto nf_str = parsed.get_string("name_format")) {
    frame.request.name_format =
        parse_name_format(*nf_str).value_or(NameFormat::Username);
  }
  if (auto verb = parsed.get_int("verbosity")) {
    const auto clamped = std::clamp<int64_t>(*verb, 0, 3);
    frame.request.verbosity = static_cast<log::VerbosityLevel>(clamped);
  }
  for (const auto &fld : parsed.get_array("fields")) {
    if (auto s = fld.as_string()) {
      frame.request.fields.push_back(*s);
    }
  }
  frame.request.pretty = parsed.get_bool("pretty").value_or(false);
  frame.request.dry_run = parsed.get_bool("dry_run").value_or(false);
  frame.request.is_tty = parsed.get_bool("is_tty").value_or(false);
  frame.request.no_color = parsed.get_bool("no_color").value_or(false);
  frame.request.cwd = parsed.get_string("cwd").value_or("");
  return frame;
}

[[nodiscard]] std::expected<void, std::string>
clean_stale_socket_if_needed(const std::filesystem::path &socket_path,
                             const sockaddr_un &addr) {
  std::error_code ec;
  const auto status = std::filesystem::symlink_status(socket_path, ec);
  if (ec) {
    if (ec == std::errc::no_such_file_or_directory) {
      return {};
    }
    return std::unexpected(std::format("Failed to inspect socket path '{}': {}",
                                       socket_path.string(), ec.message()));
  }
  if (std::filesystem::is_symlink(status)) {
    return std::unexpected("Socket path must not be a symlink: " +
                           socket_path.string());
  }
  if (!std::filesystem::exists(status)) {
    return {};
  }
  if (!std::filesystem::is_socket(status)) {
    return std::unexpected("Socket path exists and is not a socket: " +
                           socket_path.string());
  }

  ScopedFd probe_fd(
      ::socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0));
  if (probe_fd.fd < 0) {
    return std::unexpected(std::format(
        "Failed to create stale-socket probe: {}", std::strerror(errno)));
  }
  const int rc = ::connect(probe_fd.fd, as_sockaddr(addr), sizeof(addr));
  if (rc == 0 || errno == EINPROGRESS) {
    return std::unexpected("Daemon is already running on socket: " +
                           socket_path.string());
  }
  if (errno == ECONNREFUSED || errno == ENOENT) {
    if (::unlink(socket_path.c_str()) != 0 && errno != ENOENT) {
      return std::unexpected(
          std::format("Failed to unlink stale socket '{}': {}",
                      socket_path.string(), std::strerror(errno)));
    }
    return {};
  }
  return std::unexpected(std::format("Failed to probe existing socket '{}': {}",
                                     socket_path.string(),
                                     std::strerror(errno)));
}

[[nodiscard]] std::expected<ScopedFd, std::string>
create_listening_socket(const std::filesystem::path &socket_path,
                        const sockaddr_un &addr) {
  ScopedFd lfd(::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0));
  if (lfd.fd < 0) {
    return std::unexpected(std::format("Failed to create AF_UNIX listener: {}",
                                       std::strerror(errno)));
  }
  if (::bind(lfd.fd, as_sockaddr(addr), sizeof(addr)) != 0) {
    return std::unexpected(std::format("Failed to bind AF_UNIX socket '{}': {}",
                                       socket_path.string(),
                                       std::strerror(errno)));
  }
  if (::chmod(socket_path.c_str(), S_IRUSR | S_IWUSR) != 0) {
    (void)::unlink(socket_path.c_str());
    return std::unexpected(
        std::format("Failed to chmod 0600 on socket '{}': {}",
                    socket_path.string(), std::strerror(errno)));
  }
  struct stat st{};
  if (::lstat(socket_path.c_str(), &st) != 0 || !S_ISSOCK(st.st_mode) ||
      st.st_uid != ::geteuid()) {
    (void)::unlink(socket_path.c_str());
    return std::unexpected("Bound socket failed ownership/type check: " +
                           socket_path.string());
  }
  if (::listen(lfd.fd, 64) != 0) {
    (void)::unlink(socket_path.c_str());
    return std::unexpected(std::format("Failed to listen on socket '{}': {}",
                                       socket_path.string(),
                                       std::strerror(errno)));
  }
  return lfd;
}

} // namespace

std::filesystem::path
resolve_self_executable(const std::filesystem::path &override_path) {
  if (!override_path.empty()) {
    return override_path;
  }
  std::error_code ec;
  auto self_exe = std::filesystem::read_symlink("/proc/self/exe", ec);
  if (!ec && !self_exe.empty()) {
    return self_exe;
  }
  return "/usr/bin/grm";
}

std::expected<std::filesystem::path, std::string>
resolve_daemon_socket_path(std::string_view profile) {
  if (auto valid = Config::validate_profile_name(profile); !valid) {
    return std::unexpected(valid.error());
  }

  if (const char *xdg_rt = std::getenv("XDG_RUNTIME_DIR");
      xdg_rt != nullptr && xdg_rt[0] != '\0') {
    const std::filesystem::path rt_dir(xdg_rt);
    if (is_dir_writable(rt_dir)) {
      return rt_dir / std::format("grm-{}.sock", profile);
    }
  }

  std::filesystem::path state_base;
  if (const char *xdg_state = std::getenv("XDG_STATE_HOME");
      xdg_state != nullptr && xdg_state[0] != '\0') {
    state_base = std::filesystem::path(xdg_state) / "grm";
  } else {
    const char *home = std::getenv("HOME");
    if (home == nullptr || home[0] == '\0') {
      return std::unexpected(
          "Neither XDG_RUNTIME_DIR, XDG_STATE_HOME, nor HOME is set");
    }
    state_base = std::filesystem::path(home) / ".local" / "state" / "grm";
  }

  const std::filesystem::path profile_state_dir =
      state_base / "profiles" / std::string(profile);
  if (auto dir_res = ensure_secure_dir(profile_state_dir); !dir_res) {
    return std::unexpected(dir_res.error());
  }
  return profile_state_dir / "grm.sock";
}

std::string_view DaemonProtocol::encode_ping() { return R"({"type":"ping"})"; }

std::string DaemonProtocol::encode_pong(int64_t pid, std::string_view profile,
                                        uint64_t active_watches) {
  return std::format(
      R"({{"type":"pong","pid":{},"profile":"{}","active_watches":{}}})", pid,
      escape_json_string(profile), active_watches);
}

std::string_view DaemonProtocol::encode_status_request() {
  return R"({"type":"status"})";
}

std::string DaemonProtocol::encode_status_response(const DaemonStatus &status) {
  return std::format(
      R"({{"type":"status","pid":{},"uid":{},"profile":"{}","socket_path":"{}","active_watches":{},"uptime_seconds":{}}})",
      status.pid, status.uid, escape_json_string(status.profile),
      escape_json_string(status.socket_path), status.active_watches,
      status.uptime_seconds);
}

std::string_view DaemonProtocol::encode_shutdown_request() {
  return R"({"type":"shutdown"})";
}

std::string DaemonProtocol::encode_shutdown_response(bool ok) {
  return std::format(R"({{"type":"shutdown","ok":{}}})", ok ? "true" : "false");
}

std::string DaemonProtocol::encode_request(const DaemonRequest &req) {
  std::ostringstream oss;
  oss << R"({"type":"request","argv":[)";
  for (size_t i = 0; i < req.argv.size(); ++i) {
    if (i > 0) {
      oss << ',';
    }
    oss << '"' << escape_json_string(req.argv[i]) << '"';
  }
  oss << R"(],"format":")" << output_format_name(req.format) << '"';
  oss << R"(,"color":")" << color_mode_name(req.color_mode) << '"';
  oss << R"(,"name_format":")" << name_format_name(req.name_format) << '"';
  oss << R"(,"verbosity":)" << static_cast<int>(req.verbosity);
  oss << R"(,"fields":[)";
  for (size_t i = 0; i < req.fields.size(); ++i) {
    if (i > 0) {
      oss << ',';
    }
    oss << '"' << escape_json_string(req.fields[i]) << '"';
  }
  oss << ']';
  oss << R"(,"pretty":)" << (req.pretty ? "true" : "false");
  oss << R"(,"dry_run":)" << (req.dry_run ? "true" : "false");
  oss << R"(,"is_tty":)" << (req.is_tty ? "true" : "false");
  oss << R"(,"no_color":)" << (req.no_color ? "true" : "false");
  if (!req.cwd.empty()) {
    oss << R"(,"cwd":")" << escape_json_string(req.cwd) << '"';
  }
  oss << '}';
  return oss.str();
}

std::string DaemonProtocol::encode_stdout(std::string_view data) {
  return std::format(R"({{"type":"stdout","data":"{}"}})",
                     escape_json_string(data));
}

std::string DaemonProtocol::encode_stderr(std::string_view data) {
  return std::format(R"({{"type":"stderr","data":"{}"}})",
                     escape_json_string(data));
}

std::string DaemonProtocol::encode_exit(int code) {
  return std::format(R"({{"type":"exit","code":{}}})", code);
}

std::expected<DaemonFrame, std::string>
DaemonProtocol::decode_line(std::string_view line) {
  const std::string_view trimmed = trim(line);
  if (trimmed.empty()) {
    return std::unexpected("Empty NDJSON frame");
  }
  auto parsed = JsonValue::parse(trimmed);
  if (!parsed) {
    return std::unexpected("Invalid daemon JSON frame: " + parsed.error());
  }
  if (!parsed->is_object()) {
    return std::unexpected("Daemon frame must be a JSON object");
  }

  const auto type_str = parsed->get_string("type");
  if (!type_str || type_str->empty()) {
    return std::unexpected("Daemon frame missing 'type' field");
  }

  DaemonFrame frame;
  if (*type_str == "ping") {
    frame.type = DaemonFrameType::Ping;
    return frame;
  }
  if (*type_str == "pong") {
    frame.type = DaemonFrameType::Pong;
    frame.pid = parsed->get_int("pid").value_or(0);
    frame.profile = parsed->get_string("profile").value_or("");
    frame.active_watches = static_cast<uint64_t>(
        std::max<int64_t>(0, parsed->get_int("active_watches").value_or(0)));
    return frame;
  }
  if (*type_str == "status") {
    return decode_status_frame(*parsed);
  }
  if (*type_str == "shutdown") {
    frame.type = DaemonFrameType::Shutdown;
    frame.ok = parsed->get_bool("ok").value_or(true);
    return frame;
  }
  if (*type_str == "request") {
    return decode_request_frame(*parsed);
  }
  if (*type_str == "stdout") {
    frame.type = DaemonFrameType::Stdout;
    frame.data = parsed->get_string("data").value_or("");
    return frame;
  }
  if (*type_str == "stderr") {
    frame.type = DaemonFrameType::Stderr;
    frame.data = parsed->get_string("data").value_or("");
    return frame;
  }
  if (*type_str == "exit") {
    frame.type = DaemonFrameType::Exit;
    frame.exit_code = static_cast<int>(parsed->get_int("code").value_or(1));
    return frame;
  }

  return std::unexpected("Unknown daemon frame type: " + *type_str);
}

DaemonServer::DaemonServer(std::filesystem::path socket_path,
                           std::string profile, DaemonServerCallbacks callbacks)
    : socket_path_(std::move(socket_path)), profile_(std::move(profile)),
      callbacks_(std::move(callbacks)) {}

DaemonServer::~DaemonServer() { stop(); }

std::expected<void, std::string> DaemonServer::prepare_socket() {
  if (!socket_path_.parent_path().empty()) {
    const char *xdg_rt = std::getenv("XDG_RUNTIME_DIR");
    const bool is_xdg_rt =
        (xdg_rt != nullptr && xdg_rt[0] != '\0' &&
         socket_path_.parent_path() == std::filesystem::path(xdg_rt));
    if (!is_xdg_rt) {
      if (auto dir_res = ensure_secure_dir(socket_path_.parent_path());
          !dir_res) {
        return std::unexpected(dir_res.error());
      }
    }
  }

  auto addr_res = make_unix_addr(socket_path_);
  if (!addr_res) {
    return std::unexpected(addr_res.error());
  }

  if (auto clean_res = clean_stale_socket_if_needed(socket_path_, *addr_res);
      !clean_res) {
    return std::unexpected(clean_res.error());
  }

  auto lfd_res = create_listening_socket(socket_path_, *addr_res);
  if (!lfd_res) {
    return std::unexpected(lfd_res.error());
  }

  std::array<int, 2> wake_fds{-1, -1};
  if (::pipe2(wake_fds.data(), O_NONBLOCK | O_CLOEXEC) != 0) {
    (void)::unlink(socket_path_.c_str());
    return std::unexpected(
        std::format("Failed to create wakeup pipe: {}", std::strerror(errno)));
  }

  listen_fd_ = lfd_res->release();
  wakeup_read_fd_ = wake_fds[0];
  wakeup_write_fd_ = wake_fds[1];
  return {};
}

std::expected<void, std::string> DaemonServer::start() {
  if (running_.load()) {
    return {};
  }
  stop_requested_.store(false);
  if (auto prep = prepare_socket(); !prep) {
    return std::unexpected(prep.error());
  }
  started_at_ = std::chrono::steady_clock::now();
  running_.store(true);
  accept_thread_ = std::thread(&DaemonServer::accept_loop, this);
  return {};
}

void DaemonServer::signal_wakeup() const {
  if (wakeup_write_fd_ >= 0) {
    const char byte = 1;
    (void)::write(wakeup_write_fd_, &byte, 1);
  }
}

void DaemonServer::stop() {
  stop_requested_.store(true);
  signal_wakeup();

  if (accept_thread_.joinable()) {
    accept_thread_.join();
  }

  std::vector<WorkerEntry> to_join;
  {
    std::scoped_lock lock(workers_mutex_);
    to_join.swap(workers_);
  }
  for (auto &w : to_join) {
    if (w.thread.joinable()) {
      w.thread.join();
    }
  }

  if (listen_fd_ >= 0) {
    ::close(listen_fd_);
    listen_fd_ = -1;
    (void)::unlink(socket_path_.c_str());
  }
  if (wakeup_read_fd_ >= 0) {
    ::close(wakeup_read_fd_);
    wakeup_read_fd_ = -1;
  }
  if (wakeup_write_fd_ >= 0) {
    ::close(wakeup_write_fd_);
    wakeup_write_fd_ = -1;
  }
  running_.store(false);
}

void DaemonServer::wait() {
  if (accept_thread_.joinable()) {
    accept_thread_.join();
  }
  stop();
}

void DaemonServer::join_finished_workers() {
  std::vector<std::thread> finished;
  {
    std::scoped_lock lock(workers_mutex_);
    auto it = workers_.begin();
    while (it != workers_.end()) {
      if (it->done && it->done->load(std::memory_order_acquire)) {
        finished.push_back(std::move(it->thread));
        it = workers_.erase(it);
      } else {
        ++it;
      }
    }
  }
  // Release workers_mutex_ before joining so accept_loop never stalls.
  for (auto &t : finished) {
    if (t.joinable()) {
      t.join();
    }
  }
}

void DaemonServer::accept_loop() {
  while (!stop_requested_.load()) {
    join_finished_workers();

    std::array<pollfd, 2> pfds{};
    pfds[0].fd = listen_fd_;
    pfds[0].events = POLLIN;
    pfds[1].fd = wakeup_read_fd_;
    pfds[1].events = POLLIN;

    const int rc = ::poll(pfds.data(), 2, 250);
    if (rc < 0) {
      if (errno == EINTR) {
        continue;
      }
      break;
    }
    if (rc == 0) {
      continue;
    }
    if (has_poll_flag(pfds[1].revents, static_cast<unsigned int>(POLLIN))) {
      std::array<char, 64> drain{};
      (void)::read(wakeup_read_fd_, drain.data(), drain.size());
      if (stop_requested_.load()) {
        break;
      }
    }
    if (has_poll_flag(pfds[0].revents, static_cast<unsigned int>(POLLIN))) {
      const int client_fd =
          ::accept4(listen_fd_, nullptr, nullptr, SOCK_CLOEXEC);
      if (client_fd < 0) {
        if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
          continue;
        }
        break;
      }

      ucred cred{};
      socklen_t cred_len = sizeof(cred);
      if (::getsockopt(client_fd, SOL_SOCKET, SO_PEERCRED, &cred, &cred_len) !=
              0 ||
          cred_len != sizeof(cred) || cred.uid != ::geteuid()) {
        ::close(client_fd);
        continue;
      }

      auto done = std::make_shared<std::atomic<bool>>(false);
      std::scoped_lock lock(workers_mutex_);
      workers_.push_back(WorkerEntry{
          .thread = std::thread([this, client_fd, done] {
            struct DoneGuard {
              std::shared_ptr<std::atomic<bool>> flag;
              explicit DoneGuard(std::shared_ptr<std::atomic<bool>> f)
                  : flag(std::move(f)) {}
              ~DoneGuard() {
                if (flag) {
                  flag->store(true, std::memory_order_release);
                }
              }
              DoneGuard(const DoneGuard &) = delete;
              DoneGuard &operator=(const DoneGuard &) = delete;
              DoneGuard(DoneGuard &&) = delete;
              DoneGuard &operator=(DoneGuard &&) = delete;
            } guard{done};
            handle_client(client_fd);
          }),
          .done = std::move(done),
      });
    }
  }
  running_.store(false);
}

void DaemonServer::handle_request_frame(int client_fd, const DaemonRequest &req,
                                        std::mutex &write_mutex) {
  std::scoped_lock exec_lock(exec_mutex_);

  auto send_chunk = [&](std::string_view frame_line) -> bool {
    std::scoped_lock wlock(write_mutex);
    return send_ndjson_line(client_fd, frame_line).has_value();
  };

  FrameStreamBuf out_buf([&](std::string_view chunk) {
    return send_chunk(DaemonProtocol::encode_stdout(chunk));
  });
  FrameStreamBuf err_buf([&](std::string_view chunk) {
    return send_chunk(DaemonProtocol::encode_stderr(chunk));
  });

  std::ostream rpc_out(&out_buf);
  std::ostream rpc_err(&err_buf);

  int exit_code = 1;
  {
    ScopedStdCoutRedirect cout_redirect(&out_buf,
                                        callbacks_.redirect_std_streams);
    log::ScopedThreadLogSink log_redirect(
        [&](std::string_view line) { rpc_err << line << std::flush; },
        req.verbosity);
    if (callbacks_.handle_rpc) {
      exit_code = callbacks_.handle_rpc(req, rpc_out, rpc_err);
    }
    rpc_out.flush();
    rpc_err.flush();
  }

  (void)send_chunk(DaemonProtocol::encode_exit(exit_code));
}

void DaemonServer::handle_watch_frame(int client_fd, const DaemonRequest &req,
                                      std::mutex &write_mutex) {
  WatchCounterGuard guard(active_watches_);
  std::atomic<bool> write_failed{false};

  auto emit_out = [&](std::string_view data) -> bool {
    if (stop_requested_.load() || write_failed.load()) {
      return false;
    }
    std::scoped_lock wlock(write_mutex);
    if (!send_ndjson_line(client_fd, DaemonProtocol::encode_stdout(data))) {
      write_failed.store(true);
      return false;
    }
    return true;
  };

  auto emit_err = [&](std::string_view data) -> bool {
    if (stop_requested_.load() || write_failed.load()) {
      return false;
    }
    std::scoped_lock wlock(write_mutex);
    if (!send_ndjson_line(client_fd, DaemonProtocol::encode_stderr(data))) {
      write_failed.store(true);
      return false;
    }
    return true;
  };

  auto is_cancelled = [&] -> bool {
    return stop_requested_.load() || write_failed.load() ||
           is_client_disconnected(client_fd);
  };

  int exit_code = 0;
  if (callbacks_.handle_watch) {
    exit_code = callbacks_.handle_watch(req, emit_out, emit_err, is_cancelled);
  }

  if (!write_failed.load() && !is_client_disconnected(client_fd)) {
    std::scoped_lock wlock(write_mutex);
    send_ndjson_best_effort(client_fd, DaemonProtocol::encode_exit(exit_code));
  }
}

bool DaemonServer::dispatch_client_frame(int client_fd,
                                         const DaemonFrame &frame,
                                         std::mutex &write_mutex) {
  switch (frame.type) {
  case DaemonFrameType::Ping: {
    std::scoped_lock wlock(write_mutex);
    const std::string pong = DaemonProtocol::encode_pong(
        static_cast<int64_t>(::getpid()), profile_, active_watches_.load());
    return send_ndjson_line(client_fd, pong).has_value();
  }
  case DaemonFrameType::Status: {
    const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                             std::chrono::steady_clock::now() - started_at_)
                             .count();
    DaemonStatus st{
        .pid = static_cast<int64_t>(::getpid()),
        .uid = static_cast<uint32_t>(::geteuid()),
        .profile = profile_,
        .socket_path = socket_path_.string(),
        .active_watches = active_watches_.load(),
        .uptime_seconds = elapsed,
        .ping_latency_ms = 0.0,
    };
    std::scoped_lock wlock(write_mutex);
    return send_ndjson_line(client_fd,
                            DaemonProtocol::encode_status_response(st))
        .has_value();
  }
  case DaemonFrameType::Shutdown: {
    {
      std::scoped_lock wlock(write_mutex);
      send_ndjson_best_effort(client_fd,
                              DaemonProtocol::encode_shutdown_response(true));
    }
    stop_requested_.store(true);
    signal_wakeup();
    return false;
  }
  case DaemonFrameType::Request: {
    if (is_watch_argv(frame.request.argv)) {
      handle_watch_frame(client_fd, frame.request, write_mutex);
    } else {
      handle_request_frame(client_fd, frame.request, write_mutex);
    }
    return false;
  }
  case DaemonFrameType::Pong:
  case DaemonFrameType::Stdout:
  case DaemonFrameType::Stderr:
  case DaemonFrameType::Exit:
    return false;
  }
  return false;
}

void DaemonServer::handle_client(int client_fd) {
  ScopedFd client(client_fd);
  std::string buffer;
  std::mutex write_mutex;

  while (!stop_requested_.load()) {
    auto line_res = read_ndjson_line(client.fd, buffer, 5000);
    if (!line_res) {
      break;
    }
    auto frame_res = DaemonProtocol::decode_line(*line_res);
    if (!frame_res) {
      std::scoped_lock wlock(write_mutex);
      send_ndjson_best_effort(
          client.fd, DaemonProtocol::encode_stderr(frame_res.error() + "\n"));
      send_ndjson_best_effort(client.fd, DaemonProtocol::encode_exit(2));
      break;
    }
    if (!dispatch_client_frame(client.fd, *frame_res, write_mutex)) {
      break;
    }
  }
}

DaemonClient::DaemonClient(std::filesystem::path socket_path)
    : socket_path_(std::move(socket_path)) {}

std::expected<DaemonFrame, std::string>
DaemonClient::ping(int timeout_ms) const {
  auto fd_res = connect_unix_socket(socket_path_, timeout_ms);
  if (!fd_res) {
    return std::unexpected(fd_res.error());
  }
  if (auto wr = send_ndjson_line(fd_res->fd, DaemonProtocol::encode_ping());
      !wr) {
    return std::unexpected(wr.error());
  }
  std::string buf;
  auto line_res = read_ndjson_line(fd_res->fd, buf, timeout_ms);
  if (!line_res) {
    return std::unexpected(line_res.error());
  }
  auto frame = DaemonProtocol::decode_line(*line_res);
  if (!frame) {
    return std::unexpected(frame.error());
  }
  if (frame->type != DaemonFrameType::Pong) {
    return std::unexpected("Unexpected daemon response to ping");
  }
  return *frame;
}

std::expected<DaemonStatus, std::string>
DaemonClient::status(int timeout_ms) const {
  auto fd_res = connect_unix_socket(socket_path_, timeout_ms);
  if (!fd_res) {
    return std::unexpected(fd_res.error());
  }

  std::string buf;
  const auto t0 = std::chrono::steady_clock::now();
  if (auto wr = send_ndjson_line(fd_res->fd, DaemonProtocol::encode_ping());
      !wr) {
    return std::unexpected(wr.error());
  }
  auto pong_line = read_ndjson_line(fd_res->fd, buf, timeout_ms);
  if (!pong_line) {
    return std::unexpected(pong_line.error());
  }
  auto pong_frame = DaemonProtocol::decode_line(*pong_line);
  if (!pong_frame || pong_frame->type != DaemonFrameType::Pong) {
    return std::unexpected(pong_frame ? "Unexpected daemon response to ping"
                                      : pong_frame.error());
  }
  const auto t1 = std::chrono::steady_clock::now();
  const double rtt_ms =
      std::chrono::duration<double, std::milli>(t1 - t0).count();

  if (auto wr =
          send_ndjson_line(fd_res->fd, DaemonProtocol::encode_status_request());
      !wr) {
    return std::unexpected(wr.error());
  }
  auto st_line = read_ndjson_line(fd_res->fd, buf, timeout_ms);
  if (!st_line) {
    return std::unexpected(st_line.error());
  }
  auto frame = DaemonProtocol::decode_line(*st_line);
  if (!frame || frame->type != DaemonFrameType::Status) {
    return std::unexpected(frame ? "Unexpected daemon response to status"
                                 : frame.error());
  }
  return DaemonStatus{
      .pid = frame->pid,
      .uid = frame->uid,
      .profile = frame->profile,
      .socket_path = frame->socket_path.empty() ? socket_path_.string()
                                                : frame->socket_path,
      .active_watches = frame->active_watches,
      .uptime_seconds = frame->uptime_seconds,
      .ping_latency_ms = rtt_ms,
  };
}

std::expected<void, std::string> DaemonClient::shutdown(int timeout_ms) const {
  auto fd_res = connect_unix_socket(socket_path_, timeout_ms);
  if (!fd_res) {
    return std::unexpected(fd_res.error());
  }
  if (auto wr = send_ndjson_line(fd_res->fd,
                                 DaemonProtocol::encode_shutdown_request());
      !wr) {
    return std::unexpected(wr.error());
  }
  std::string buf;
  auto line_res = read_ndjson_line(fd_res->fd, buf, timeout_ms);
  if (!line_res) {
    return std::unexpected(line_res.error());
  }
  auto frame = DaemonProtocol::decode_line(*line_res);
  if (!frame || frame->type != DaemonFrameType::Shutdown) {
    return std::unexpected(frame ? "Unexpected daemon response to shutdown"
                                 : frame.error());
  }
  if (!frame->ok) {
    return std::unexpected("Daemon rejected shutdown request");
  }
  return {};
}

std::expected<int, std::string> DaemonClient::execute(const DaemonRequest &req,
                                                      std::ostream &out,
                                                      std::ostream &err) const {
  auto fd_res = connect_unix_socket(socket_path_, 2000);
  if (!fd_res) {
    return std::unexpected(fd_res.error());
  }

  // Restore blocking socket timeout for long-running streaming commands
  timeval tv{};
  ::setsockopt(fd_res->fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

  if (auto wr =
          send_ndjson_line(fd_res->fd, DaemonProtocol::encode_request(req));
      !wr) {
    return std::unexpected(wr.error());
  }

  std::string buf;
  for (;;) {
    auto line_res = read_ndjson_line(fd_res->fd, buf, -1);
    if (!line_res) {
      return std::unexpected("Daemon connection closed unexpectedly: " +
                             line_res.error());
    }
    auto frame_res = DaemonProtocol::decode_line(*line_res);
    if (!frame_res) {
      return std::unexpected(frame_res.error());
    }
    switch (frame_res->type) {
    case DaemonFrameType::Stdout:
      out << frame_res->data << std::flush;
      break;
    case DaemonFrameType::Stderr:
      err << frame_res->data << std::flush;
      break;
    case DaemonFrameType::Exit:
      return frame_res->exit_code;
    case DaemonFrameType::Ping:
    case DaemonFrameType::Pong:
    case DaemonFrameType::Status:
    case DaemonFrameType::Shutdown:
    case DaemonFrameType::Request:
      return std::unexpected("Unexpected protocol frame during execute");
    }
  }
}

std::expected<void, std::string>
ensure_daemon_running(std::string_view profile,
                      const std::filesystem::path &grm_exe, int timeout_ms,
                      const DaemonLaunchOptions &launch_opts) {
  auto sock_res = resolve_daemon_socket_path(profile);
  if (!sock_res) {
    return std::unexpected(sock_res.error());
  }

  DaemonClient client(*sock_res);
  if (client.ping(250)) {
    return {};
  }

  if (grm_exe.empty()) {
    return std::unexpected(
        "Executable path is empty; cannot auto-start daemon");
  }

  if (auto spawn_res = spawn_detached_daemon(profile, grm_exe, launch_opts);
      !spawn_res) {
    return std::unexpected(spawn_res.error());
  }

  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  while (std::chrono::steady_clock::now() < deadline) {
    if (client.ping(150)) {
      return {};
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(40));
  }

  return std::unexpected(
      std::format("Timed out waiting for daemon socket '{}' after {}ms",
                  sock_res->string(), timeout_ms));
}

} // namespace grm
