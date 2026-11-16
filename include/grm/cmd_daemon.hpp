/// @file cmd_daemon.hpp
/// @brief Profile daemon lifecycle commands (`run`, `start`, `stop`, `status`,
/// `systemd`) and systemd user unit rendering.
#pragma once

#include "grm/app.hpp"
#include "grm/config.hpp"
#include "grm/daemon.hpp"
#include <expected>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace grm {

/// Lifecycle hooks decoupling `cmd_daemon` from `App` internals.
struct DaemonCallbacks {
  std::function<std::expected<void, std::string>()> start_tdlib;
  std::function<void()> stop_tdlib;
  DaemonServerCallbacks::RpcHandler handle_rpc;
  DaemonServerCallbacks::WatchHandler handle_watch;
  std::filesystem::path executable_path;
};

/// Renders a `systemd` user unit (`Type=simple`) for `profile`.
[[nodiscard]] std::expected<std::string, std::string>
render_systemd_unit(std::string_view profile,
                    std::string_view exec_path = "/usr/bin/grm");

/// Executes `grm daemon <run|start|stop|status|systemd>`.
[[nodiscard]] std::expected<int, std::string>
run_daemon_command(const Config &config, const CliOptions &options,
                   const std::vector<std::string> &args,
                   DaemonCallbacks callbacks, ExitCode &out_exit_code);

} // namespace grm
