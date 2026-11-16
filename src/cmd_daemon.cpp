/// @file cmd_daemon.cpp
/// @brief Implementation of `grm daemon <run|start|stop|status|systemd>` and
/// signal-safe daemon lifecycle orchestration.
#include "grm/cmd_daemon.hpp"

#include "grm/formatter.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <format>
#include <iostream>
#include <system_error>
#include <thread>
#include <unistd.h>

namespace grm {

namespace {

static_assert(std::atomic<std::sig_atomic_t>::is_always_lock_free,
              "sig_atomic_t atomic must be lock-free for signal safety");

std::atomic<std::sig_atomic_t> &daemon_stop_signal() noexcept {
  static std::atomic<std::sig_atomic_t> flag{0};
  return flag;
}

extern "C" void on_daemon_signal(int /*sig*/) {
  daemon_stop_signal().store(1, std::memory_order_relaxed);
}

class ScopedDaemonSignals {
public:
  ScopedDaemonSignals() {
    daemon_stop_signal().store(0, std::memory_order_relaxed);
    struct sigaction sa{};
    sa.sa_handler = on_daemon_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    ::sigaction(SIGINT, &sa, &old_int_);
    ::sigaction(SIGTERM, &sa, &old_term_);
  }

  ~ScopedDaemonSignals() {
    ::sigaction(SIGINT, &old_int_, nullptr);
    ::sigaction(SIGTERM, &old_term_, nullptr);
  }

  ScopedDaemonSignals(const ScopedDaemonSignals &) = delete;
  ScopedDaemonSignals &operator=(const ScopedDaemonSignals &) = delete;
  ScopedDaemonSignals(ScopedDaemonSignals &&) = delete;
  ScopedDaemonSignals &operator=(ScopedDaemonSignals &&) = delete;

private:
  struct sigaction old_int_{};
  struct sigaction old_term_{};
};

[[nodiscard]] fmt::RenderOptions make_render_opts(const CliOptions &options) {
  return fmt::RenderOptions{
      .format = options.format,
      .color_mode = options.color_mode,
      .verbose = false,
      .pretty = options.pretty,
      .fields = options.fields,
  };
}

void print_daemon_usage() {
  std::cout
      << "Usage: grm daemon <subcommand> [options]\n\n"
      << "Subcommands:\n"
      << "  run       Run profile daemon in the foreground\n"
      << "  start     Start detached profile daemon and await readiness\n"
      << "  stop      Stop running profile daemon gracefully\n"
      << "  status    Display daemon reachability, PID, socket, and "
         "active watches\n"
      << "  systemd   Print systemd user unit template for this profile\n";
}

[[nodiscard]] std::expected<int, std::string>
fail_with(ExitCode &out_code, ExitCode code, std::string msg) {
  out_code = code;
  return std::unexpected(std::move(msg));
}

[[nodiscard]] std::expected<int, std::string>
cmd_daemon_run(const Config &config, const std::vector<std::string> &args,
               DaemonCallbacks &callbacks, ExitCode &out_code) {
  if (!args.empty()) {
    return fail_with(out_code, ExitCode::Usage,
                     "Unknown option for daemon run: " + args[0]);
  }

  auto sock_res = resolve_daemon_socket_path(config.profile);
  if (!sock_res) {
    return fail_with(out_code, ExitCode::Error, sock_res.error());
  }

  if (callbacks.start_tdlib) {
    if (auto td_res = callbacks.start_tdlib(); !td_res) {
      return fail_with(out_code, ExitCode::TdError, td_res.error());
    }
  }

  DaemonServerCallbacks srv_cb{
      .handle_rpc = std::move(callbacks.handle_rpc),
      .handle_watch = std::move(callbacks.handle_watch),
      .redirect_std_streams = true,
  };
  DaemonServer server(*sock_res, config.profile, std::move(srv_cb));
  if (auto start_res = server.start(); !start_res) {
    if (callbacks.stop_tdlib) {
      callbacks.stop_tdlib();
    }
    return fail_with(out_code, ExitCode::Error, start_res.error());
  }

  bool unexpected_exit = false;
  {
    ScopedDaemonSignals sig_guard;
    while (daemon_stop_signal().load(std::memory_order_relaxed) == 0 &&
           server.is_running() && !server.stop_requested()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    unexpected_exit =
        daemon_stop_signal().load(std::memory_order_relaxed) == 0 &&
        !server.stop_requested() && !server.is_running();
  }

  server.stop();
  if (callbacks.stop_tdlib) {
    callbacks.stop_tdlib();
  }
  if (unexpected_exit) {
    return fail_with(out_code, ExitCode::Error,
                     "Daemon accept loop exited unexpectedly");
  }
  out_code = ExitCode::Ok;
  return 0;
}

[[nodiscard]] std::expected<int, std::string>
cmd_daemon_start(const Config &config, const CliOptions &options,
                 const std::vector<std::string> &args,
                 const DaemonCallbacks &callbacks, ExitCode &out_code) {
  if (!args.empty()) {
    return fail_with(out_code, ExitCode::Usage,
                     "Unknown option for daemon start: " + args[0]);
  }

  auto sock_res = resolve_daemon_socket_path(config.profile);
  if (!sock_res) {
    return fail_with(out_code, ExitCode::Error, sock_res.error());
  }

  const std::filesystem::path exe =
      resolve_self_executable(callbacks.executable_path);

  if (options.dry_run) {
    fmt::MutationResult res;
    res.status = "dry_run";
    res.action = "daemon.start";
    res.dry_run = true;
    res.message = "Would start daemon for profile " + config.profile;
    res.details = {
        {"profile", config.profile, false},
        {"socket_path", sock_res->string(), false},
        {"executable", exe.string(), false},
    };
    fmt::Formatter::print_mutation_result(res, make_render_opts(options));
    out_code = ExitCode::Ok;
    return 0;
  }

  const DaemonLaunchOptions launch_opts{
      .custom_config_path = options.custom_config_path,
      .use_test_dc = options.use_test_dc,
      .verbosity = options.verbosity,
  };
  if (auto ensure_res =
          ensure_daemon_running(config.profile, exe, 5000, launch_opts);
      !ensure_res) {
    return fail_with(out_code, ExitCode::Timeout, ensure_res.error());
  }

  const DaemonClient client(*sock_res);
  auto ping_res = client.ping(500);
  const int64_t daemon_pid = ping_res ? ping_res->pid : 0;

  fmt::MutationResult res;
  res.status = "success";
  res.action = "daemon.start";
  res.message = "Daemon running for profile " + config.profile;
  res.details = {
      {"profile", config.profile, false},
      {"socket_path", sock_res->string(), false},
      {"pid", std::to_string(daemon_pid), true},
  };
  fmt::Formatter::print_mutation_result(res, make_render_opts(options));
  out_code = ExitCode::Ok;
  return 0;
}

[[nodiscard]] std::expected<int, std::string>
cmd_daemon_stop(const Config &config, const CliOptions &options,
                const std::vector<std::string> &args, ExitCode &out_code) {
  if (!args.empty()) {
    return fail_with(out_code, ExitCode::Usage,
                     "Unknown option for daemon stop: " + args[0]);
  }

  auto sock_res = resolve_daemon_socket_path(config.profile);
  if (!sock_res) {
    return fail_with(out_code, ExitCode::Error, sock_res.error());
  }

  if (options.dry_run) {
    fmt::MutationResult res;
    res.status = "dry_run";
    res.action = "daemon.stop";
    res.dry_run = true;
    res.message = "Would stop daemon for profile " + config.profile;
    res.details = {
        {"profile", config.profile, false},
        {"socket_path", sock_res->string(), false},
    };
    fmt::Formatter::print_mutation_result(res, make_render_opts(options));
    out_code = ExitCode::Ok;
    return 0;
  }

  const DaemonClient client(*sock_res);
  if (auto shut_res = client.shutdown(5000); !shut_res) {
    return fail_with(out_code, ExitCode::Error, shut_res.error());
  }

  // Wait briefly for socket cleanup after shutdown ack.
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(2000);
  std::error_code ec;
  while (std::chrono::steady_clock::now() < deadline &&
         std::filesystem::exists(*sock_res, ec)) {
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
  }

  fmt::MutationResult res;
  res.status = "success";
  res.action = "daemon.stop";
  res.message = "Daemon stopped for profile " + config.profile;
  res.details = {
      {"profile", config.profile, false},
      {"socket_path", sock_res->string(), false},
  };
  fmt::Formatter::print_mutation_result(res, make_render_opts(options));
  out_code = ExitCode::Ok;
  return 0;
}

[[nodiscard]] std::expected<int, std::string>
cmd_daemon_status(const Config &config, const CliOptions &options,
                  const std::vector<std::string> &args, ExitCode &out_code) {
  if (!args.empty()) {
    return fail_with(out_code, ExitCode::Usage,
                     "Unknown option for daemon status: " + args[0]);
  }

  auto sock_res = resolve_daemon_socket_path(config.profile);
  if (!sock_res) {
    return fail_with(out_code, ExitCode::Error, sock_res.error());
  }

  const DaemonClient client(*sock_res);
  auto st_res = client.status(1000);
  const bool reachable = st_res.has_value();

  std::vector<fmt::InfoField> fields = {
      {"reachable", "Reachable", reachable ? "true" : "false", true},
      {"profile", "Profile", config.profile, false},
      {"socket_path", "Socket Path", sock_res->string(), false},
      {"pid", "PID", std::to_string(reachable ? st_res->pid : 0), true},
      {
          "uid",
          "UID",
          std::to_string(reachable ? st_res->uid
                                   : static_cast<uint32_t>(::geteuid())),
          true,
      },
      {
          "ping_latency_ms",
          "Ping Latency (ms)",
          reachable ? std::format("{:.2f}", st_res->ping_latency_ms) : "0.00",
          true,
      },
      {
          "active_watches",
          "Active Watches",
          std::to_string(reachable ? st_res->active_watches : 0ULL),
          true,
      },
      {
          "uptime_seconds",
          "Uptime (s)",
          std::to_string(reachable ? st_res->uptime_seconds : 0LL),
          true,
      },
  };

  fmt::Formatter::print_key_value(fields, make_render_opts(options));
  out_code = reachable ? ExitCode::Ok : ExitCode::Error;
  return reachable ? 0 : 1;
}

[[nodiscard]] std::expected<int, std::string>
cmd_daemon_systemd(const Config &config, const CliOptions &options,
                   const std::vector<std::string> &args,
                   const DaemonCallbacks &callbacks, ExitCode &out_code) {
  std::string exec_path = callbacks.executable_path.empty()
                              ? "/usr/bin/grm"
                              : callbacks.executable_path.string();
  for (size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--exec-path") {
      if (i + 1 >= args.size()) {
        return fail_with(out_code, ExitCode::Usage,
                         "--exec-path requires a value");
      }
      exec_path = args[++i];
    } else if (args[i].starts_with("--exec-path=")) {
      exec_path = args[i].substr(12);
    } else {
      return fail_with(out_code, ExitCode::Usage,
                       "Unknown option for daemon systemd: " + args[i]);
    }
  }

  auto unit_res = render_systemd_unit(config.profile, exec_path);
  if (!unit_res) {
    return fail_with(out_code, ExitCode::Usage, unit_res.error());
  }

  const auto resolved_fmt = fmt::resolve_format(options.format);
  if (resolved_fmt == fmt::OutputFormat::Json ||
      resolved_fmt == fmt::OutputFormat::JsonL) {
    fmt::MutationResult res;
    res.status = "success";
    res.action = "daemon.systemd";
    res.message = "Generated systemd user unit";
    res.details = {
        {"profile", config.profile, false},
        {"exec_path", exec_path, false},
        {"unit", *unit_res, false},
    };
    fmt::Formatter::print_mutation_result(res, make_render_opts(options));
  } else {
    std::cout << *unit_res;
  }

  out_code = ExitCode::Ok;
  return 0;
}

} // namespace

std::expected<std::string, std::string>
render_systemd_unit(std::string_view profile, std::string_view exec_path) {
  const std::string_view effective_profile =
      profile.empty() ? std::string_view("default") : profile;
  if (effective_profile != "%i") {
    if (auto valid = Config::validate_profile_name(effective_profile); !valid) {
      return std::unexpected(valid.error());
    }
  }
  const std::string_view effective_exec =
      exec_path.empty() ? std::string_view("/usr/bin/grm") : exec_path;
  if (effective_exec.contains('\n') || effective_exec.contains('\r')) {
    return std::unexpected("Executable path must not contain newlines");
  }

  return std::format("[Unit]\n"
                     "Description=grm Telegram TDLib Daemon ({0})\n"
                     "After=network-online.target\n"
                     "Wants=network-online.target\n"
                     "\n"
                     "[Service]\n"
                     "Type=simple\n"
                     "ExecStart={1} --profile {0} daemon run\n"
                     "Restart=on-failure\n"
                     "RestartSec=3\n"
                     "NoNewPrivileges=true\n"
                     "PrivateTmp=true\n"
                     "\n"
                     "[Install]\n"
                     "WantedBy=default.target\n",
                     effective_profile, effective_exec);
}

std::expected<int, std::string>
run_daemon_command(const Config &config, const CliOptions &options,
                   const std::vector<std::string> &args,
                   DaemonCallbacks callbacks, ExitCode &out_exit_code) {
  if (args.empty() || App::is_help_requested(args)) {
    print_daemon_usage();
    out_exit_code = ExitCode::Ok;
    return 0;
  }

  const std::string &sub = args[0];
  const std::vector<std::string> sub_args(args.begin() + 1, args.end());

  if (sub == "run") {
    return cmd_daemon_run(config, sub_args, callbacks, out_exit_code);
  }
  if (sub == "start") {
    return cmd_daemon_start(config, options, sub_args, callbacks,
                            out_exit_code);
  }
  if (sub == "stop") {
    return cmd_daemon_stop(config, options, sub_args, out_exit_code);
  }
  if (sub == "status") {
    return cmd_daemon_status(config, options, sub_args, out_exit_code);
  }
  if (sub == "systemd") {
    return cmd_daemon_systemd(config, options, sub_args, callbacks,
                              out_exit_code);
  }

  return fail_with(out_exit_code, ExitCode::Usage,
                   "Unknown daemon subcommand '" + sub +
                       "'. Expected: run, start, stop, status, or systemd");
}

} // namespace grm
