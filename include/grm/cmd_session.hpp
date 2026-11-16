/// @file cmd_session.hpp
/// @brief Active Telegram session inspection and termination commands (TDLib
/// 1.8.70).
#pragma once

#include "grm/cmd_admin_runtime.hpp"
#include "grm/command_registry.hpp"
#include <cstdint>
#include <expected>
#include <iostream>
#include <string>
#include <vector>

namespace grm {

struct SessionTerminateOptions {
  int64_t session_id{0};
};

[[nodiscard]] CommandSpec get_session_spec();

[[nodiscard]] bool
parse_session_terminate_args(const std::vector<std::string> &args,
                             SessionTerminateOptions &opts, std::string &err);

void format_active_sessions_output(const JsonValue &sessions_json,
                                   const AdminRuntime &rt,
                                   std::ostream &out = std::cout);

[[nodiscard]] std::expected<int, AdminError>
cmd_session(AdminRuntime &rt, const std::vector<std::string> &args);

} // namespace grm
