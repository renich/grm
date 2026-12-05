/// @file cmd_chat.hpp
/// @brief Chat inspection and supergroup username management handlers.
#pragma once

#include "grm/cmd_admin_runtime.hpp"
#include <cstdint>
#include <expected>
#include <string>
#include <vector>

namespace grm {

/// Parsed CLI options for `grm chat set-username`.
struct ChatSetUsernameOptions {
  int64_t chat_id{0};
  std::string username;
  bool clear{false};
};

/// Parses arguments for `grm chat set-username [--clear] <chat_id>
/// [<username>]`.
[[nodiscard]] bool
parse_chat_set_username_args(const std::vector<std::string> &args,
                             ChatSetUsernameOptions &opts, std::string &err);

/// Executes `grm chat set-username` via `AdminRuntime`.
[[nodiscard]] std::expected<int, AdminError>
execute_chat_set_username(AdminRuntime &rt, const ChatSetUsernameOptions &opts);

/// Executes `grm chat info <chat_id>` via `AdminRuntime`.
[[nodiscard]] std::expected<int, AdminError> execute_chat_info(AdminRuntime &rt,
                                                               int64_t chat_id);

} // namespace grm
