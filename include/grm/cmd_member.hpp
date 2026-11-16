/// @file cmd_member.hpp
/// @brief Chat member moderation, granular admin rights, permissions, custom
/// tags, ownership transfer, and audit-log commands (TDLib 1.8.70).
#pragma once

#include "grm/cmd_admin_runtime.hpp"
#include "grm/command_registry.hpp"
#include "grm/command_specs.hpp"
#include "grm/payloads.hpp"
#include <cstdint>
#include <expected>
#include <iostream>
#include <string>
#include <vector>

namespace grm {

/// Parsed CLI options for `grm member ls`.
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

/// Parsed `<chat_id> <user_id>` target pair for `info`/`unban`/`kick`.
struct MemberPairOptions {
  int64_t chat_id{0};
  int64_t user_id{0};
};

/// Parsed CLI options for `grm member add`.
struct MemberAddOptions {
  int64_t chat_id{0};
  std::vector<int64_t> user_ids;
  int32_t forward_limit{0};
};

/// Parsed CLI options for `grm member ban`.
struct MemberBanOptions {
  int64_t chat_id{0};
  int64_t user_id{0};
  int32_t banned_until_date{0};
  bool revoke_messages{false};
};

/// Parsed CLI options for `grm member promote`.
struct MemberPromoteOptions {
  int64_t chat_id{0};
  int64_t user_id{0};
  payloads::ChatAdminRights rights{};
  bool can_be_edited{true};
  bool any_right_explicit{false};
};

/// Parsed CLI options for `grm member restrict`.
struct MemberRestrictOptions {
  int64_t chat_id{0};
  int64_t user_id{0};
  payloads::ChatPermissionsOptions permissions{};
  int32_t restricted_until_date{0};
  /// Bitmask of permissions explicitly set via CLI flags (bit `k` matches
  /// `PERMISSION_FLAG_SPECS` canonical index).
  uint32_t explicit_mask{0};
  bool has_positive_flag{false};
  bool has_negative_flag{false};
};

/// Parsed CLI options for `grm member tag`.
struct MemberTagOptions {
  int64_t chat_id{0};
  int64_t user_id{0};
  std::string tag;
  bool clear{false};
};

/// Parsed CLI options for `grm member transfer-owner`.
struct MemberTransferOwnerOptions {
  int64_t chat_id{0};
  int64_t user_id{0};
  std::string password_file;
  bool password_stdin{false};
};

/// Parsed CLI options for `grm member audit-log`.
struct MemberAuditLogOptions {
  int64_t chat_id{0};
  std::string query;
  int64_t from_event_id{0};
  int32_t limit{50};
  bool has_filters{false};
  payloads::ChatEventLogFiltersOptions filters{};
  std::vector<int64_t> user_ids;
};

/// Parses arguments for `grm member ls`.
[[nodiscard]] bool parse_member_ls_args(const std::vector<std::string> &args,
                                        MemberListOptions &opts,
                                        std::string &err);
/// Parses `<chat_id> <user_id>` arguments for `info`, `unban`, or `kick`.
[[nodiscard]] bool parse_member_pair_args(const std::vector<std::string> &args,
                                          MemberPairOptions &opts,
                                          std::string &err);
/// Parses arguments for `grm member add` (enforces positive `user_id`s and
/// clamps `forward_limit` to `[0, 100]`).
[[nodiscard]] bool parse_member_add_args(const std::vector<std::string> &args,
                                         MemberAddOptions &opts,
                                         std::string &err);
/// Parses arguments for `grm member ban`.
[[nodiscard]] bool parse_member_ban_args(const std::vector<std::string> &args,
                                         MemberBanOptions &opts,
                                         std::string &err, int64_t now_sec = 0);
/// Parses arguments for `grm member promote`.
[[nodiscard]] bool
parse_member_promote_args(const std::vector<std::string> &args,
                          MemberPromoteOptions &opts, std::string &err);
/// Parses arguments for `grm member restrict`.
[[nodiscard]] bool
parse_member_restrict_args(const std::vector<std::string> &args,
                           MemberRestrictOptions &opts, std::string &err,
                           int64_t now_sec = 0);
/// Parses arguments for `grm member tag` (enforces positive `user_id`).
[[nodiscard]] bool parse_member_tag_args(const std::vector<std::string> &args,
                                         MemberTagOptions &opts,
                                         std::string &err);
/// Parses arguments for `grm member transfer-owner` (enforces positive
/// `user_id`).
[[nodiscard]] bool
parse_member_transfer_owner_args(const std::vector<std::string> &args,
                                 MemberTransferOwnerOptions &opts,
                                 std::string &err);
/// Parses arguments for `grm member audit-log` (enforces positive `user_id`s).
[[nodiscard]] bool
parse_member_audit_log_args(const std::vector<std::string> &args,
                            MemberAuditLogOptions &opts, std::string &err);

/// Formats `chatMembers` response table or structured output.
void format_chat_members_output(const JsonValue &members_json,
                                const AdminRuntime &rt,
                                std::ostream &out = std::cout);
/// Formats a single `chatMember` key-value record.
void format_chat_member_info_output(int64_t chat_id,
                                    const JsonValue &member_json,
                                    const AdminRuntime &rt,
                                    std::ostream &out = std::cout);
/// Formats `chatEvents` audit-log table or structured output.
void format_chat_event_log_output(const JsonValue &events_json,
                                  const AdminRuntime &rt,
                                  std::ostream &out = std::cout);

/// Dispatches `grm member` subcommands.
[[nodiscard]] std::expected<int, AdminError>
cmd_member(AdminRuntime &rt, const std::vector<std::string> &args);

} // namespace grm
