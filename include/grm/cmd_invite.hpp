/// @file cmd_invite.hpp
/// @brief Chat invite link lifecycle and pending join-request management
/// commands (TDLib 1.8.70).
#pragma once

#include "grm/cmd_admin_runtime.hpp"
#include "grm/command_registry.hpp"
#include "grm/command_specs.hpp"
#include <cstdint>
#include <expected>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace grm {

/// Parsed CLI options for `grm invite ls`.
struct InviteListOptions {
  int64_t chat_id{0};
  int64_t creator_user_id{0};
  bool is_revoked{false};
  int32_t limit{50};
};

/// Parsed CLI options for `grm invite create`.
struct InviteCreateOptions {
  int64_t chat_id{0};
  std::string name;
  int32_t expiration_date{0};
  int32_t member_limit{0};
  bool creates_join_request{false};
};

/// Parsed CLI options for `grm invite edit`.
struct InviteEditOptions {
  int64_t chat_id{0};
  std::string invite_link;
  std::optional<std::string> name;
  std::optional<int32_t> expiration_date;
  std::optional<int32_t> member_limit;
  std::optional<bool> creates_join_request;
};

/// Parsed CLI options for `grm invite revoke`.
struct InviteRevokeOptions {
  int64_t chat_id{0};
  std::string invite_link;
};

/// Parsed CLI options for `grm invite check` and `grm invite join`.
struct InviteLinkTargetOptions {
  std::string invite_link;
};

/// Parsed CLI options for `grm invite requests`.
struct InviteRequestsOptions {
  int64_t chat_id{0};
  std::string invite_link;
  std::string query;
  int32_t limit{50};
};

/// Parsed CLI options for `grm invite approve` and `grm invite deny`.
struct InviteProcessRequestOptions {
  int64_t chat_id{0};
  int64_t user_id{0};
  std::string invite_link;
  bool all{false};
  bool approve{true};
};

/// Parses arguments for `grm invite ls` (enforces positive `--creator` ID).
[[nodiscard]] bool parse_invite_ls_args(const std::vector<std::string> &args,
                                        InviteListOptions &opts,
                                        std::string &err);
/// Parses arguments for `grm invite create`.
[[nodiscard]] bool
parse_invite_create_args(const std::vector<std::string> &args,
                         InviteCreateOptions &opts, std::string &err,
                         int64_t now_sec = 0);
/// Parses arguments for `grm invite edit`.
[[nodiscard]] bool parse_invite_edit_args(const std::vector<std::string> &args,
                                          InviteEditOptions &opts,
                                          std::string &err,
                                          int64_t now_sec = 0);
/// Parses arguments for `grm invite revoke`.
[[nodiscard]] bool
parse_invite_revoke_args(const std::vector<std::string> &args,
                         InviteRevokeOptions &opts, std::string &err);
/// Parses `<invite_link>` argument for `check` and `join`.
[[nodiscard]] bool
parse_invite_link_target_args(const std::vector<std::string> &args,
                              InviteLinkTargetOptions &opts, std::string &err);
/// Parses arguments for `grm invite requests`.
[[nodiscard]] bool
parse_invite_requests_args(const std::vector<std::string> &args,
                           InviteRequestsOptions &opts, std::string &err);
/// Parses arguments for `grm invite approve` and `grm invite deny` (enforces
/// positive `user_id` when `--all` is not set).
[[nodiscard]] bool
parse_invite_process_args(const std::vector<std::string> &args,
                          InviteProcessRequestOptions &opts, bool approve,
                          std::string &err);

/// Formats `chatInviteLinks` response table or structured output.
void format_invite_links_output(const JsonValue &links_json,
                                const AdminRuntime &rt,
                                std::ostream &out = std::cout);
/// Formats `chatInviteLinkInfo` key-value output.
void format_invite_check_output(const JsonValue &info_json,
                                const AdminRuntime &rt,
                                std::ostream &out = std::cout);
/// Formats `chatJoinRequests` table or structured output.
void format_join_requests_output(const JsonValue &requests_json,
                                 const AdminRuntime &rt,
                                 std::ostream &out = std::cout);

/// Dispatches `grm invite` subcommands.
[[nodiscard]] std::expected<int, AdminError>
cmd_invite(AdminRuntime &rt, const std::vector<std::string> &args);

} // namespace grm
