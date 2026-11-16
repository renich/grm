/// @file cmd_member.hpp
/// @brief Chat member moderation, granular admin rights, permissions, custom
/// tags, ownership transfer, and audit-log commands (TDLib 1.8.70).
#pragma once

#include "grm/cmd_admin_runtime.hpp"
#include "grm/command_registry.hpp"
#include "grm/payloads.hpp"
#include <cstdint>
#include <expected>
#include <iostream>
#include <string>
#include <vector>

namespace grm {

struct MemberListOptions {
  int64_t chat_id{0};
  payloads::SupergroupMemberFilterKind filter{
      payloads::SupergroupMemberFilterKind::Recent,
  };
  std::string filter_name{"recent"};
  std::string query;
  int64_t topic_id{0};
  int32_t offset{0};
  int32_t limit{50};
};

struct MemberPairOptions {
  int64_t chat_id{0};
  int64_t user_id{0};
};

struct MemberAddOptions {
  int64_t chat_id{0};
  std::vector<int64_t> user_ids;
  int32_t forward_limit{0};
};

struct MemberBanOptions {
  int64_t chat_id{0};
  int64_t user_id{0};
  int32_t banned_until_date{0};
  bool revoke_messages{false};
};

struct MemberPromoteOptions {
  int64_t chat_id{0};
  int64_t user_id{0};
  payloads::ChatAdminRights rights{};
  bool can_be_edited{true};
  bool any_right_explicit{false};
};

struct MemberRestrictOptions {
  int64_t chat_id{0};
  int64_t user_id{0};
  payloads::ChatPermissionsOptions permissions{};
  int32_t restricted_until_date{0};
};

struct MemberTagOptions {
  int64_t chat_id{0};
  int64_t user_id{0};
  std::string tag;
  bool clear{false};
};

struct MemberTransferOwnerOptions {
  int64_t chat_id{0};
  int64_t user_id{0};
  std::string password_file;
  bool password_stdin{false};
};

struct MemberAuditLogOptions {
  int64_t chat_id{0};
  std::string query;
  int64_t from_event_id{0};
  int32_t limit{50};
  bool has_filters{false};
  payloads::ChatEventLogFiltersOptions filters{};
  std::vector<int64_t> user_ids;
};

[[nodiscard]] CommandSpec get_member_spec();

[[nodiscard]] bool parse_member_ls_args(const std::vector<std::string> &args,
                                        MemberListOptions &opts,
                                        std::string &err);
[[nodiscard]] bool parse_member_pair_args(const std::vector<std::string> &args,
                                          MemberPairOptions &opts,
                                          std::string &err);
[[nodiscard]] bool parse_member_add_args(const std::vector<std::string> &args,
                                         MemberAddOptions &opts,
                                         std::string &err);
[[nodiscard]] bool parse_member_ban_args(const std::vector<std::string> &args,
                                         MemberBanOptions &opts,
                                         std::string &err, int64_t now_sec = 0);
[[nodiscard]] bool
parse_member_promote_args(const std::vector<std::string> &args,
                          MemberPromoteOptions &opts, std::string &err);
[[nodiscard]] bool
parse_member_restrict_args(const std::vector<std::string> &args,
                           MemberRestrictOptions &opts, std::string &err,
                           int64_t now_sec = 0);
[[nodiscard]] bool parse_member_tag_args(const std::vector<std::string> &args,
                                         MemberTagOptions &opts,
                                         std::string &err);
[[nodiscard]] bool
parse_member_transfer_owner_args(const std::vector<std::string> &args,
                                 MemberTransferOwnerOptions &opts,
                                 std::string &err);
[[nodiscard]] bool
parse_member_audit_log_args(const std::vector<std::string> &args,
                            MemberAuditLogOptions &opts, std::string &err);

void format_chat_members_output(const JsonValue &members_json,
                                const AdminRuntime &rt,
                                std::ostream &out = std::cout);
void format_chat_member_info_output(int64_t chat_id,
                                    const JsonValue &member_json,
                                    const AdminRuntime &rt,
                                    std::ostream &out = std::cout);
void format_chat_event_log_output(const JsonValue &events_json,
                                  const AdminRuntime &rt,
                                  std::ostream &out = std::cout);

[[nodiscard]] std::expected<int, AdminError>
cmd_member(AdminRuntime &rt, const std::vector<std::string> &args);

} // namespace grm
