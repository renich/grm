/// @file cmd_invite.hpp
/// @brief Chat invite link lifecycle and pending join-request management
/// commands (TDLib 1.8.70).
#pragma once

#include "grm/cmd_admin_runtime.hpp"
#include "grm/command_registry.hpp"
#include <cstdint>
#include <expected>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace grm {

struct InviteListOptions {
  int64_t chat_id{0};
  int64_t creator_user_id{0};
  bool is_revoked{false};
  int32_t limit{50};
};

struct InviteCreateOptions {
  int64_t chat_id{0};
  std::string name;
  int32_t expiration_date{0};
  int32_t member_limit{0};
  bool creates_join_request{false};
};

struct InviteEditOptions {
  int64_t chat_id{0};
  std::string invite_link;
  std::optional<std::string> name;
  std::optional<int32_t> expiration_date;
  std::optional<int32_t> member_limit;
  std::optional<bool> creates_join_request;
};

struct InviteRevokeOptions {
  int64_t chat_id{0};
  std::string invite_link;
};

struct InviteLinkTargetOptions {
  std::string invite_link;
};

struct InviteRequestsOptions {
  int64_t chat_id{0};
  std::string invite_link;
  std::string query;
  int32_t limit{50};
};

struct InviteProcessRequestOptions {
  int64_t chat_id{0};
  int64_t user_id{0};
  std::string invite_link;
  bool all{false};
  bool approve{true};
};

[[nodiscard]] CommandSpec get_invite_spec();

[[nodiscard]] bool parse_invite_ls_args(const std::vector<std::string> &args,
                                        InviteListOptions &opts,
                                        std::string &err);
[[nodiscard]] bool
parse_invite_create_args(const std::vector<std::string> &args,
                         InviteCreateOptions &opts, std::string &err,
                         int64_t now_sec = 0);
[[nodiscard]] bool parse_invite_edit_args(const std::vector<std::string> &args,
                                          InviteEditOptions &opts,
                                          std::string &err,
                                          int64_t now_sec = 0);
[[nodiscard]] bool
parse_invite_revoke_args(const std::vector<std::string> &args,
                         InviteRevokeOptions &opts, std::string &err);
[[nodiscard]] bool
parse_invite_link_target_args(const std::vector<std::string> &args,
                              InviteLinkTargetOptions &opts, std::string &err);
[[nodiscard]] bool
parse_invite_requests_args(const std::vector<std::string> &args,
                           InviteRequestsOptions &opts, std::string &err);
[[nodiscard]] bool
parse_invite_process_args(const std::vector<std::string> &args,
                          InviteProcessRequestOptions &opts, bool approve,
                          std::string &err);

void format_invite_links_output(const JsonValue &links_json,
                                const AdminRuntime &rt,
                                std::ostream &out = std::cout);
void format_invite_check_output(const JsonValue &info_json,
                                const AdminRuntime &rt,
                                std::ostream &out = std::cout);
void format_join_requests_output(const JsonValue &requests_json,
                                 const AdminRuntime &rt,
                                 std::ostream &out = std::cout);

[[nodiscard]] std::expected<int, AdminError>
cmd_invite(AdminRuntime &rt, const std::vector<std::string> &args);

} // namespace grm
