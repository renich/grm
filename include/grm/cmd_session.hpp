/// @file cmd_session.hpp
/// @brief Active Telegram session inspection and termination commands (TDLib
/// 1.8.70).
#pragma once

#include "grm/cmd_admin_runtime.hpp"
#include "grm/command_registry.hpp"
#include "grm/command_specs.hpp"
#include <cstdint>
#include <expected>
#include <iostream>
#include <string>
#include <vector>

namespace grm {

/// Parsed CLI options for `grm session terminate`.
struct SessionTerminateOptions {
  int64_t session_id{0};
};

/// Parses `<session_id>` for `grm session terminate`.
[[nodiscard]] bool
parse_session_terminate_args(const std::vector<std::string> &args,
                             SessionTerminateOptions &opts, std::string &err);

/// Formats `sessions` table or structured output.
void format_active_sessions_output(const JsonValue &sessions_json,
                                   const AdminRuntime &rt,
                                   std::ostream &out = std::cout);

/// Dispatches `grm session` subcommands.
[[nodiscard]] std::expected<int, AdminError>
cmd_session(AdminRuntime &rt, const std::vector<std::string> &args);

} // namespace grm
