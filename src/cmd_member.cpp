/// @file cmd_member.cpp
/// @brief Chat member listing, moderation, rights, permissions, tags,
/// ownership transfer, and audit-log commands.
#include "grm/cmd_member.hpp"
#include "grm/json_utils.hpp"
#include "grm/payloads.hpp"
#include "grm/string_utils.hpp"
#include <algorithm>
#include <array>
#include <format>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

namespace grm {

namespace {

using payloads::ChatAdminRights;
using payloads::ChatEventLogFiltersOptions;
using payloads::ChatMemberFilterKind;
using payloads::ChatPermissionsOptions;
using payloads::SupergroupMemberFilterKind;

struct AdminRightFlagEntry {
  std::string_view name;
  bool ChatAdminRights::*field;
};

constexpr std::array<AdminRightFlagEntry, 20> ADMIN_RIGHT_FLAGS = {
    {
        {"manage-chat", &ChatAdminRights::can_manage_chat},
        {"change-info", &ChatAdminRights::can_change_info},
        {"post-messages", &ChatAdminRights::can_post_messages},
        {"edit-messages", &ChatAdminRights::can_edit_messages},
        {"delete-messages", &ChatAdminRights::can_delete_messages},
        {"invite-users", &ChatAdminRights::can_invite_users},
        {"restrict-members", &ChatAdminRights::can_restrict_members},
        {"pin-messages", &ChatAdminRights::can_pin_messages},
        {"manage-topics", &ChatAdminRights::can_manage_topics},
        {"promote-members", &ChatAdminRights::can_promote_members},
        {"manage-video-chats", &ChatAdminRights::can_manage_video_chats},
        {"post-stories", &ChatAdminRights::can_post_stories},
        {"edit-stories", &ChatAdminRights::can_edit_stories},
        {"delete-stories", &ChatAdminRights::can_delete_stories},
        {
            "manage-direct-messages",
            &ChatAdminRights::can_manage_direct_messages,
        },
        {"manage-tags", &ChatAdminRights::can_manage_tags},
        {"send-welcome", &ChatAdminRights::can_send_welcome_messages},
        {"send-welcome-messages", &ChatAdminRights::can_send_welcome_messages},
        {"anonymous", &ChatAdminRights::is_anonymous},
        {"is-anonymous", &ChatAdminRights::is_anonymous},
    },
};

struct PermissionFlagEntry {
  std::string_view name;
  std::string_view json_key;
  bool ChatPermissionsOptions::*field;
  uint8_t bit_index;
};

constexpr std::array<PermissionFlagEntry, 20> PERMISSION_FLAGS = {
    {
        {
            "send-messages",
            "can_send_basic_messages",
            &ChatPermissionsOptions::can_send_basic_messages,
            0,
        },
        {
            "send-basic-messages",
            "can_send_basic_messages",
            &ChatPermissionsOptions::can_send_basic_messages,
            0,
        },
        {
            "send-audios",
            "can_send_audios",
            &ChatPermissionsOptions::can_send_audios,
            1,
        },
        {
            "send-documents",
            "can_send_documents",
            &ChatPermissionsOptions::can_send_documents,
            2,
        },
        {
            "send-photos",
            "can_send_photos",
            &ChatPermissionsOptions::can_send_photos,
            3,
        },
        {
            "send-videos",
            "can_send_videos",
            &ChatPermissionsOptions::can_send_videos,
            4,
        },
        {
            "send-video-notes",
            "can_send_video_notes",
            &ChatPermissionsOptions::can_send_video_notes,
            5,
        },
        {
            "send-voice-notes",
            "can_send_voice_notes",
            &ChatPermissionsOptions::can_send_voice_notes,
            6,
        },
        {
            "send-polls",
            "can_send_polls",
            &ChatPermissionsOptions::can_send_polls,
            7,
        },
        {
            "send-other",
            "can_send_other_messages",
            &ChatPermissionsOptions::can_send_other_messages,
            8,
        },
        {
            "send-other-messages",
            "can_send_other_messages",
            &ChatPermissionsOptions::can_send_other_messages,
            8,
        },
        {
            "add-previews",
            "can_add_link_previews",
            &ChatPermissionsOptions::can_add_link_previews,
            9,
        },
        {
            "add-link-previews",
            "can_add_link_previews",
            &ChatPermissionsOptions::can_add_link_previews,
            9,
        },
        {
            "react",
            "can_react_to_messages",
            &ChatPermissionsOptions::can_react_to_messages,
            10,
        },
        {
            "react-to-messages",
            "can_react_to_messages",
            &ChatPermissionsOptions::can_react_to_messages,
            10,
        },
        {"edit-tag", "can_edit_tag", &ChatPermissionsOptions::can_edit_tag, 11},
        {
            "change-info",
            "can_change_info",
            &ChatPermissionsOptions::can_change_info,
            12,
        },
        {
            "invite-users",
            "can_invite_users",
            &ChatPermissionsOptions::can_invite_users,
            13,
        },
        {
            "pin-messages",
            "can_pin_messages",
            &ChatPermissionsOptions::can_pin_messages,
            14,
        },
        {
            "create-topics",
            "can_create_topics",
            &ChatPermissionsOptions::can_create_topics,
            15,
        },
    },
};

struct AuditFilterEntry {
  std::string_view name;
  bool ChatEventLogFiltersOptions::*field;
};

constexpr std::array<AuditFilterEntry, 30> AUDIT_FILTER_ENTRIES = {
    {
        {"message_edits", &ChatEventLogFiltersOptions::message_edits},
        {"edits", &ChatEventLogFiltersOptions::message_edits},
        {"message_deletions", &ChatEventLogFiltersOptions::message_deletions},
        {"deletions", &ChatEventLogFiltersOptions::message_deletions},
        {"message_pins", &ChatEventLogFiltersOptions::message_pins},
        {"pins", &ChatEventLogFiltersOptions::message_pins},
        {"member_joins", &ChatEventLogFiltersOptions::member_joins},
        {"joins", &ChatEventLogFiltersOptions::member_joins},
        {"member_leaves", &ChatEventLogFiltersOptions::member_leaves},
        {"leaves", &ChatEventLogFiltersOptions::member_leaves},
        {"member_invites", &ChatEventLogFiltersOptions::member_invites},
        {"invites", &ChatEventLogFiltersOptions::member_invites},
        {"member_promotions", &ChatEventLogFiltersOptions::member_promotions},
        {"promotions", &ChatEventLogFiltersOptions::member_promotions},
        {
            "member_restrictions",
            &ChatEventLogFiltersOptions::member_restrictions,
        },
        {"restrictions", &ChatEventLogFiltersOptions::member_restrictions},
        {"member_tag_changes", &ChatEventLogFiltersOptions::member_tag_changes},
        {"tags", &ChatEventLogFiltersOptions::member_tag_changes},
        {"info_changes", &ChatEventLogFiltersOptions::info_changes},
        {"info", &ChatEventLogFiltersOptions::info_changes},
        {"setting_changes", &ChatEventLogFiltersOptions::setting_changes},
        {"settings", &ChatEventLogFiltersOptions::setting_changes},
        {
            "invite_link_changes",
            &ChatEventLogFiltersOptions::invite_link_changes,
        },
        {"invite_links", &ChatEventLogFiltersOptions::invite_link_changes},
        {"video_chat_changes", &ChatEventLogFiltersOptions::video_chat_changes},
        {"video_chats", &ChatEventLogFiltersOptions::video_chat_changes},
        {"forum_changes", &ChatEventLogFiltersOptions::forum_changes},
        {"forums", &ChatEventLogFiltersOptions::forum_changes},
        {
            "subscription_extensions",
            &ChatEventLogFiltersOptions::subscription_extensions,
        },
        {"subscriptions", &ChatEventLogFiltersOptions::subscription_extensions},
    },
};

struct FailedAddMemberEntry {
  int64_t user_id{0};
  std::string reason;
};

[[nodiscard]] bool parse_bool_flag_token(std::string_view arg,
                                         std::string_view &flag_name,
                                         bool &value, std::string &err) {
  if (!arg.starts_with("--")) {
    return false;
  }
  flag_name = arg.substr(2);
  value = true;
  if (const size_t eq = flag_name.find('='); eq != std::string_view::npos) {
    auto parsed = admin_detail::parse_bool_flag(flag_name.substr(eq + 1));
    if (!parsed) {
      err = parsed.error();
      return false;
    }
    value = *parsed;
    flag_name = flag_name.substr(0, eq);
  } else if (flag_name.starts_with("no-")) {
    value = false;
    flag_name.remove_prefix(3);
  }
  return true;
}

[[nodiscard]] bool try_apply_admin_right_flag(std::string_view arg,
                                              ChatAdminRights &rights,
                                              bool &matched, std::string &err) {
  matched = false;
  std::string_view name;
  bool value = true;
  if (!parse_bool_flag_token(arg, name, value, err)) {
    return err.empty();
  }
  for (const auto &entry : ADMIN_RIGHT_FLAGS) {
    if (entry.name == name) {
      rights.*entry.field = value;
      matched = true;
      return true;
    }
  }
  return true;
}

[[nodiscard]] bool try_apply_permission_flag(std::string_view arg,
                                             MemberRestrictOptions &opts,
                                             bool &matched, std::string &err) {
  matched = false;
  std::string_view name;
  bool value = true;
  if (!parse_bool_flag_token(arg, name, value, err)) {
    return err.empty();
  }
  for (const auto &entry : PERMISSION_FLAGS) {
    if (entry.name == name) {
      opts.permissions.*entry.field = value;
      opts.explicit_mask |= (uint32_t{1} << entry.bit_index);
      if (value) {
        opts.has_positive_flag = true;
      } else {
        opts.has_negative_flag = true;
      }
      matched = true;
      return true;
    }
  }
  return true;
}

[[nodiscard]] std::optional<SupergroupMemberFilterKind>
parse_supergroup_filter_name(std::string_view name) {
  const std::string lower = str::to_lower_ascii(name);
  if (lower == "recent") {
    return SupergroupMemberFilterKind::Recent;
  }
  if (lower == "admins" || lower == "administrators") {
    return SupergroupMemberFilterKind::Administrators;
  }
  if (lower == "banned") {
    return SupergroupMemberFilterKind::Banned;
  }
  if (lower == "restricted") {
    return SupergroupMemberFilterKind::Restricted;
  }
  if (lower == "bots") {
    return SupergroupMemberFilterKind::Bots;
  }
  if (lower == "contacts") {
    return SupergroupMemberFilterKind::Contacts;
  }
  if (lower == "mention") {
    return SupergroupMemberFilterKind::Mention;
  }
  if (lower == "search") {
    return SupergroupMemberFilterKind::Search;
  }
  return std::nullopt;
}

[[nodiscard]] ChatMemberFilterKind
to_chat_member_filter(SupergroupMemberFilterKind kind) noexcept {
  switch (kind) {
  case SupergroupMemberFilterKind::Recent:
  case SupergroupMemberFilterKind::Search:
    return ChatMemberFilterKind::All;
  case SupergroupMemberFilterKind::Contacts:
    return ChatMemberFilterKind::Contacts;
  case SupergroupMemberFilterKind::Administrators:
    return ChatMemberFilterKind::Administrators;
  case SupergroupMemberFilterKind::Restricted:
    return ChatMemberFilterKind::Restricted;
  case SupergroupMemberFilterKind::Banned:
    return ChatMemberFilterKind::Banned;
  case SupergroupMemberFilterKind::Mention:
    return ChatMemberFilterKind::Mention;
  case SupergroupMemberFilterKind::Bots:
    return ChatMemberFilterKind::Bots;
  }
  return ChatMemberFilterKind::All;
}

[[nodiscard]] std::expected<void, std::string>
apply_audit_filter_tokens(std::string_view raw, ChatEventLogFiltersOptions &f) {
  while (!raw.empty()) {
    const size_t comma = raw.find(',');
    std::string_view token =
        (comma == std::string_view::npos) ? raw : raw.substr(0, comma);
    token = trim(token);
    if (!token.empty()) {
      const std::string lower = str::to_lower_ascii(token);
      if (lower == "all") {
        for (const auto &entry : AUDIT_FILTER_ENTRIES) {
          f.*entry.field = true;
        }
      } else {
        bool found = false;
        for (const auto &entry : AUDIT_FILTER_ENTRIES) {
          if (entry.name == lower) {
            f.*entry.field = true;
            found = true;
            break;
          }
        }
        if (!found) {
          return std::unexpected(
              std::format("Unknown audit-log filter '{}'", token));
        }
      }
    }
    if (comma == std::string_view::npos) {
      break;
    }
    raw.remove_prefix(comma + 1);
  }
  return {};
}

[[nodiscard]] std::string humanize_member_status(const JsonValue &status) {
  std::string type = status.get_type().value_or("unknown");
  if (type == "chatMemberStatusCreator") {
    return status.get_bool("is_anonymous").value_or(false)
               ? "creator (anonymous)"
               : "creator";
  }
  if (type == "chatMemberStatusAdministrator") {
    return "administrator";
  }
  if (type == "chatMemberStatusMember") {
    return "member";
  }
  if (type == "chatMemberStatusRestricted") {
    return "restricted";
  }
  if (type == "chatMemberStatusLeft") {
    return "left";
  }
  if (type == "chatMemberStatusBanned") {
    return "banned";
  }
  return type;
}

template <size_t N>
[[nodiscard]] std::string
join_true_bool_keys(const JsonValue &obj,
                    const std::array<std::string_view, N> &keys) {
  std::string out;
  for (std::string_view key : keys) {
    if (obj.get_bool(std::string(key)).value_or(false)) {
      if (!out.empty()) {
        out += ", ";
      }
      out += key;
    }
  }
  return out.empty() ? "none" : out;
}

[[nodiscard]] std::string format_admin_rights_summary(const JsonValue &rights) {
  static constexpr std::array<std::string_view, 18> RIGHT_KEYS = {
      "can_manage_chat",
      "can_change_info",
      "can_post_messages",
      "can_edit_messages",
      "can_delete_messages",
      "can_invite_users",
      "can_restrict_members",
      "can_pin_messages",
      "can_manage_topics",
      "can_promote_members",
      "can_manage_video_chats",
      "can_post_stories",
      "can_edit_stories",
      "can_delete_stories",
      "can_manage_direct_messages",
      "can_manage_tags",
      "can_send_welcome_messages",
      "is_anonymous",
  };
  return join_true_bool_keys(rights, RIGHT_KEYS);
}

[[nodiscard]] std::string format_permissions_summary(const JsonValue &perms) {
  static constexpr std::array<std::string_view, 16> PERM_KEYS = {
      "can_send_basic_messages", "can_send_audios",
      "can_send_documents",      "can_send_photos",
      "can_send_videos",         "can_send_video_notes",
      "can_send_voice_notes",    "can_send_polls",
      "can_send_other_messages", "can_add_link_previews",
      "can_react_to_messages",   "can_edit_tag",
      "can_change_info",         "can_invite_users",
      "can_pin_messages",        "can_create_topics",
  };
  return join_true_bool_keys(perms, PERM_KEYS);
}

[[nodiscard]] std::string format_event_action_summary(const JsonValue &action) {
  const std::string type = action.get_type().value_or("unknown");
  std::vector<std::string> parts;
  if (auto uid = action.get_int("user_id")) {
    parts.push_back(std::format("user_id={}", *uid));
  }
  if (auto old_t = action.get_string("old_title")) {
    if (auto new_t = action.get_string("new_title")) {
      parts.push_back(std::format("'{}' -> '{}'", *old_t, *new_t));
    }
  }
  if (auto old_tag = action.get_string("old_tag")) {
    if (auto new_tag = action.get_string("new_tag")) {
      parts.push_back(std::format("tag '{}' -> '{}'", *old_tag, *new_tag));
    }
  }
  if (auto link = action.get_object("invite_link")) {
    if (auto url = link->get_string("invite_link")) {
      parts.push_back(*url);
    }
  }
  if (auto msg = action.get_object("message")) {
    if (auto mid = msg->get_int("id")) {
      parts.push_back(std::format("msg_id={}", *mid));
    }
  }
  if (parts.empty()) {
    return type.starts_with("chatEvent") ? type.substr(9) : type;
  }
  std::string joined;
  for (size_t i = 0; i < parts.size(); ++i) {
    if (i > 0) {
      joined += "; ";
    }
    joined += parts[i];
  }
  return joined;
}

struct MemberPairTokens {
  std::string_view chat_tok;
  std::string_view member_tok;
};

[[nodiscard]] std::expected<MemberPairOptions, std::string>
parse_chat_and_member_pair(MemberPairTokens tokens,
                           bool require_positive_user) {
  auto cid = admin_detail::parse_nonzero_id(tokens.chat_tok, "chat ID");
  if (!cid) {
    return std::unexpected(cid.error());
  }
  auto uid = require_positive_user
                 ? admin_detail::parse_positive_id(tokens.member_tok, "user ID")
                 : admin_detail::parse_nonzero_id(tokens.member_tok, "user ID");
  if (!uid) {
    return std::unexpected(uid.error());
  }
  return MemberPairOptions{.chat_id = *cid, .user_id = *uid};
}

[[nodiscard]] std::expected<JsonValue, AdminError>
fetch_chat_members_response(const AdminRuntime &rt,
                            const MemberListOptions &opts) {
  auto chat_res = admin_detail::send_tdlib_admin(
      rt, "getChat", payloads::build_get_chat_payload(opts.chat_id), 5.0,
      "Failed to inspect chat type");
  if (!chat_res) {
    return std::unexpected(chat_res.error());
  }

  const auto chat_type = chat_res->get_object("type");
  const std::string kind = chat_type ? chat_type->get_type().value_or("") : "";

  if (chat_type && kind == "chatTypeSupergroup") {
    const int64_t sg_id = chat_type->get_int("supergroup_id").value_or(0);
    const std::string req = payloads::build_get_supergroup_members_payload({
        .supergroup_id = sg_id,
        .filter = opts.filter,
        .query = opts.query,
        .topic_id = opts.topic_id,
        .offset = opts.offset,
        .limit = opts.limit,
    });
    return admin_detail::send_tdlib_admin(rt, "getSupergroupMembers", req, 10.0,
                                          "Failed to list members");
  }

  if (chat_type && kind == "chatTypeBasicGroup" &&
      opts.filter == SupergroupMemberFilterKind::Recent && opts.query.empty()) {
    const int64_t bg_id = chat_type->get_int("basic_group_id").value_or(0);
    return admin_detail::send_tdlib_admin(
        rt, "getBasicGroupFullInfo",
        payloads::build_get_basic_group_full_info_payload(bg_id), 10.0,
        "Failed to fetch basic group members");
  }

  const std::string req = payloads::build_search_chat_members_payload({
      .chat_id = opts.chat_id,
      .query = opts.query,
      .limit = opts.limit,
      .filter = to_chat_member_filter(opts.filter),
      .topic_id = opts.topic_id,
  });
  return admin_detail::send_tdlib_admin(rt, "searchChatMembers", req, 10.0,
                                        "Failed to search chat members");
}

[[nodiscard]] std::expected<int, AdminError>
handle_member_ls(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "member", "ls");
    return 0;
  }
  MemberListOptions opts;
  std::string err;
  if (!parse_member_ls_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  if (rt.ensure_chat_loaded) {
    rt.ensure_chat_loaded(opts.chat_id);
  }
  auto res = fetch_chat_members_response(rt, opts);
  if (!res) {
    return std::unexpected(res.error());
  }
  format_chat_members_output(*res, rt, std::cout);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_member_info(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "member", "info");
    return 0;
  }
  MemberPairOptions opts;
  std::string err;
  if (!parse_member_pair_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  if (rt.ensure_chat_loaded) {
    rt.ensure_chat_loaded(opts.chat_id);
  }
  const std::string req =
      payloads::build_get_chat_member_payload(opts.chat_id, opts.user_id);
  auto res = admin_detail::send_tdlib_admin(rt, "getChatMember", req, 10.0,
                                            "Failed to get chat member");
  if (!res) {
    return std::unexpected(res.error());
  }
  format_chat_member_info_output(opts.chat_id, *res, rt, std::cout);
  return 0;
}

[[nodiscard]] std::string
build_member_add_dry_run_payloads(const MemberAddOptions &opts,
                                  bool &is_multi_payload) {
  if (opts.user_ids.size() > 1 && opts.forward_limit == 0) {
    is_multi_payload = false;
    return payloads::build_add_chat_members_payload(opts.chat_id,
                                                    opts.user_ids);
  }
  if (opts.user_ids.size() == 1) {
    is_multi_payload = false;
    return payloads::build_add_chat_member_payload(
        opts.chat_id, opts.user_ids.front(), opts.forward_limit);
  }
  is_multi_payload = true;
  std::string arr = "[";
  for (size_t i = 0; i < opts.user_ids.size(); ++i) {
    if (i > 0) {
      arr += ", ";
    }
    arr += payloads::build_add_chat_member_payload(
        opts.chat_id, opts.user_ids[i], opts.forward_limit);
  }
  arr += ']';
  return arr;
}

void collect_failed_add_members(const JsonValue &res, int64_t fallback_uid,
                                std::vector<FailedAddMemberEntry> &failed) {
  for (const auto &item : res.get_array("failed_to_add_members")) {
    const int64_t uid = item.get_int("user_id").value_or(fallback_uid);
    std::string reason = "rejected";
    if (item.get_bool("premium_would_allow_invite").value_or(false)) {
      reason = "premium_required_to_invite";
    } else if (item.get_bool("premium_required_to_send_messages")
                   .value_or(false)) {
      reason = "premium_required_to_send_messages";
    }
    failed.push_back({uid, std::move(reason)});
  }
}

[[nodiscard]] std::string
format_failed_add_members_error(const std::vector<FailedAddMemberEntry> &failed,
                                size_t total_count) {
  std::string ids;
  for (size_t i = 0; i < failed.size(); ++i) {
    if (i > 0) {
      ids += ", ";
    }
    ids += std::format("{} ({})", failed[i].user_id, failed[i].reason);
  }
  const size_t succeeded =
      total_count > failed.size() ? total_count - failed.size() : 0;
  return std::format("Failed to add {} of {} user(s) ({} succeeded): [{}]",
                     failed.size(), total_count, succeeded, ids);
}

[[nodiscard]] std::expected<int, AdminError>
execute_member_add_live(const AdminRuntime &rt, const MemberAddOptions &opts,
                        std::vector<fmt::MutationField> details) {
  std::vector<FailedAddMemberEntry> failed;
  const bool use_batch = (opts.user_ids.size() > 1 && opts.forward_limit == 0);
  if (use_batch) {
    const std::string payload =
        payloads::build_add_chat_members_payload(opts.chat_id, opts.user_ids);
    auto res = admin_detail::send_tdlib_admin(
        rt, "addChatMembers", payload, 15.0, "Failed to add chat members");
    if (!res) {
      return std::unexpected(res.error());
    }
    collect_failed_add_members(*res, 0, failed);
  } else {
    for (int64_t uid : opts.user_ids) {
      const std::string single_req = payloads::build_add_chat_member_payload(
          opts.chat_id, uid, opts.forward_limit);
      auto res = admin_detail::send_tdlib_admin(
          rt, "addChatMember", single_req, 15.0,
          std::format("Failed to add member {}", uid));
      if (!res) {
        if (opts.user_ids.size() == 1) {
          return std::unexpected(res.error());
        }
        failed.push_back({uid, res.error().message});
      } else {
        collect_failed_add_members(*res, uid, failed);
      }
    }
  }

  if (!failed.empty()) {
    const ExitCode code = (failed.size() < opts.user_ids.size())
                              ? ExitCode::PartialBatch
                              : ExitCode::TdError;
    return std::unexpected(AdminError{
        .code = code,
        .message =
            format_failed_add_members_error(failed, opts.user_ids.size()),
    });
  }

  admin_detail::emit_mutation(admin_detail::runtime_options(rt), "member.add",
                              std::format("Added {} user(s) to chat {}",
                                          opts.user_ids.size(), opts.chat_id),
                              std::move(details), false);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_member_add(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "member", "add");
    return 0;
  }
  MemberAddOptions opts;
  std::string err;
  if (!parse_member_add_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(opts.chat_id), true},
      {"user_count", std::to_string(opts.user_ids.size()), true},
      {"forward_limit", std::to_string(opts.forward_limit), true},
  };
  if (admin_detail::runtime_options(rt).dry_run) {
    bool is_multi_payload = false;
    const std::string preview =
        build_member_add_dry_run_payloads(opts, is_multi_payload);
    details.push_back(
        {is_multi_payload ? "payloads" : "payload", preview, true});
    admin_detail::emit_mutation(admin_detail::runtime_options(rt), "member.add",
                                std::format("Would add {} user(s) to chat {}",
                                            opts.user_ids.size(), opts.chat_id),
                                std::move(details), true);
    return 0;
  }

  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  if (rt.ensure_chat_loaded) {
    rt.ensure_chat_loaded(opts.chat_id);
  }
  return execute_member_add_live(rt, opts, std::move(details));
}

[[nodiscard]] std::expected<int, AdminError>
handle_member_ban(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "member", "ban");
    return 0;
  }
  MemberBanOptions opts;
  std::string err;
  if (!parse_member_ban_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  const std::string until_str = std::to_string(opts.banned_until_date);
  const std::string revoke_str = opts.revoke_messages ? "true" : "false";
  return admin_detail::execute_tdlib_mutation(
      rt, {
              .action = "member.ban",
              .method = "banChatMember",
              .payload = payloads::build_ban_chat_member_payload(
                  opts.chat_id, opts.user_id, opts.banned_until_date,
                  opts.revoke_messages),
              .details =
                  {
                      {"chat_id", std::to_string(opts.chat_id), true},
                      {"user_id", std::to_string(opts.user_id), true},
                      {"banned_until_date", until_str, true},
                      {"revoke_messages", revoke_str, true},
                  },
              .dry_run_message = std::format("Would ban user {} from chat {}",
                                             opts.user_id, opts.chat_id),
              .success_message = std::format("Banned user {} from chat {}",
                                             opts.user_id, opts.chat_id),
              .error_context = "Failed to ban chat member",
              .chat_id = opts.chat_id,
          });
}

[[nodiscard]] std::expected<int, AdminError> handle_member_unban_or_kick(
    AdminRuntime &rt, const std::vector<std::string> &args, bool is_kick) {
  const std::string_view sub = is_kick ? "kick" : "unban";
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "member", sub);
    return 0;
  }
  MemberPairOptions opts;
  std::string err;
  if (!parse_member_pair_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  const std::string unban_payload =
      payloads::build_unban_chat_member_payload(opts.chat_id, opts.user_id);
  const std::string ban_payload = payloads::build_ban_chat_member_payload(
      opts.chat_id, opts.user_id, 0, false);
  const std::string action = is_kick ? "member.kick" : "member.unban";
  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(opts.chat_id), true},
      {"user_id", std::to_string(opts.user_id), true},
  };
  if (admin_detail::runtime_options(rt).dry_run) {
    details.push_back({"payload", is_kick ? ban_payload : unban_payload, true});
    if (is_kick) {
      details.push_back({"follow_up_payload", unban_payload, true});
    }
    admin_detail::emit_mutation(admin_detail::runtime_options(rt), action,
                                std::format("Would {} user {} in chat {}", sub,
                                            opts.user_id, opts.chat_id),
                                std::move(details), true);
    return 0;
  }

  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  if (rt.ensure_chat_loaded) {
    rt.ensure_chat_loaded(opts.chat_id);
  }
  if (is_kick) {
    auto ban_res = admin_detail::send_tdlib_admin(
        rt, "banChatMember", ban_payload, 15.0, "Failed to remove chat member");
    if (!ban_res) {
      return std::unexpected(ban_res.error());
    }
  }
  auto unban_res = admin_detail::send_tdlib_admin(
      rt, "setChatMemberStatus", unban_payload, 15.0,
      is_kick ? "Failed to clear ban after kick" : "Failed to unban member");
  if (!unban_res) {
    return std::unexpected(unban_res.error());
  }
  admin_detail::emit_mutation(admin_detail::runtime_options(rt), action,
                              std::format("{} user {} in chat {}",
                                          is_kick ? "Kicked" : "Unbanned",
                                          opts.user_id, opts.chat_id),
                              std::move(details), false);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_member_promote(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "member", "promote");
    return 0;
  }
  MemberPromoteOptions opts;
  std::string err;
  if (!parse_member_promote_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  const std::string editable_str = opts.can_be_edited ? "true" : "false";
  return admin_detail::execute_tdlib_mutation(
      rt, {
              .action = "member.promote",
              .method = "setChatMemberStatus",
              .payload = payloads::build_promote_chat_member_payload(
                  opts.chat_id, opts.user_id, opts.rights, opts.can_be_edited),
              .details =
                  {
                      {"chat_id", std::to_string(opts.chat_id), true},
                      {"user_id", std::to_string(opts.user_id), true},
                      {"can_be_edited", editable_str, true},
                  },
              .dry_run_message = std::format("Would promote user {} in chat {}",
                                             opts.user_id, opts.chat_id),
              .success_message = std::format(
                  "Updated administrator rights for user {} in chat {}",
                  opts.user_id, opts.chat_id),
              .error_context = "Failed to promote chat member",
              .chat_id = opts.chat_id,
          });
}

[[nodiscard]] ChatPermissionsOptions
parse_chat_permissions_json(const JsonValue &perms_obj) {
  ChatPermissionsOptions out{};
  for (const auto &entry : PERMISSION_FLAGS) {
    out.*entry.field =
        perms_obj.get_bool(std::string(entry.json_key)).value_or(false);
  }
  return out;
}

[[nodiscard]] std::expected<ChatPermissionsOptions, AdminError>
resolve_effective_restrict_permissions(const AdminRuntime &rt,
                                       const MemberRestrictOptions &opts) {
  // Negative-only flags (e.g., `--no-send-messages`) intend to revoke specific
  // rights from the member/chat baseline rather than zeroing all 16 fields.
  if (opts.has_positive_flag || !opts.has_negative_flag) {
    return opts.permissions;
  }

  ChatPermissionsOptions base{};
  bool loaded_base = false;
  if (auto member_res = admin_detail::send_tdlib_raw(
          rt, "getChatMember",
          payloads::build_get_chat_member_payload(opts.chat_id, opts.user_id),
          5.0);
      member_res && member_res->get_type().value_or("") != "error") {
    if (auto st = member_res->get_object("status");
        st && st->get_type().value_or("") == "chatMemberStatusRestricted") {
      if (auto perms = st->get_object("permissions")) {
        base = parse_chat_permissions_json(*perms);
        loaded_base = true;
      }
    }
  }
  if (!loaded_base) {
    auto chat_res = admin_detail::send_tdlib_admin(
        rt, "getChat", payloads::build_get_chat_payload(opts.chat_id), 5.0,
        "Failed to inspect existing chat permissions");
    if (!chat_res) {
      return std::unexpected(chat_res.error());
    }
    if (auto perms = chat_res->get_object("permissions")) {
      base = parse_chat_permissions_json(*perms);
    }
  }

  for (const auto &entry : PERMISSION_FLAGS) {
    if ((opts.explicit_mask & (uint32_t{1} << entry.bit_index)) != 0) {
      base.*entry.field = opts.permissions.*entry.field;
    }
  }
  return base;
}

[[nodiscard]] std::expected<int, AdminError>
handle_member_restrict(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "member", "restrict");
    return 0;
  }
  MemberRestrictOptions opts;
  std::string err;
  if (!parse_member_restrict_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  const std::string mode_str =
      (!opts.has_positive_flag && opts.has_negative_flag)
          ? "merge_existing"
          : "explicit_allowlist";
  const std::string until_str = std::to_string(opts.restricted_until_date);
  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(opts.chat_id), true},
      {"user_id", std::to_string(opts.user_id), true},
      {"restricted_until_date", until_str, true},
      {"permissions_mode", mode_str, false},
  };
  if (admin_detail::runtime_options(rt).dry_run) {
    const std::string preview = payloads::build_restrict_chat_member_payload(
        opts.chat_id, opts.user_id, opts.permissions,
        opts.restricted_until_date, true);
    details.push_back({"payload", preview, true});
    admin_detail::emit_mutation(admin_detail::runtime_options(rt),
                                "member.restrict",
                                std::format("Would restrict user {} in chat {}",
                                            opts.user_id, opts.chat_id),
                                std::move(details), true);
    return 0;
  }

  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  if (rt.ensure_chat_loaded) {
    rt.ensure_chat_loaded(opts.chat_id);
  }
  auto resolved_perms = resolve_effective_restrict_permissions(rt, opts);
  if (!resolved_perms) {
    return std::unexpected(resolved_perms.error());
  }
  const std::string payload = payloads::build_restrict_chat_member_payload(
      opts.chat_id, opts.user_id, *resolved_perms, opts.restricted_until_date,
      true);
  auto res =
      admin_detail::send_tdlib_admin(rt, "setChatMemberStatus", payload, 15.0,
                                     "Failed to restrict chat member");
  if (!res) {
    return std::unexpected(res.error());
  }
  admin_detail::emit_mutation(
      admin_detail::runtime_options(rt), "member.restrict",
      std::format("Updated restrictions for user {} in chat {}", opts.user_id,
                  opts.chat_id),
      std::move(details), false);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_member_tag(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "member", "tag");
    return 0;
  }
  MemberTagOptions opts;
  std::string err;
  if (!parse_member_tag_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  return admin_detail::execute_tdlib_mutation(
      rt, {
              .action = "member.tag",
              .method = "setChatMemberTag",
              .payload = payloads::build_set_chat_member_tag_payload(
                  opts.chat_id, opts.user_id, opts.tag),
              .details =
                  {
                      {"chat_id", std::to_string(opts.chat_id), true},
                      {"user_id", std::to_string(opts.user_id), true},
                      {"tag", opts.tag, false},
                  },
              .dry_run_message =
                  opts.tag.empty()
                      ? std::format("Would clear tag for user {} in chat {}",
                                    opts.user_id, opts.chat_id)
                      : std::format("Would set tag '{}' for user {} in chat {}",
                                    opts.tag, opts.user_id, opts.chat_id),
              .success_message =
                  opts.tag.empty()
                      ? std::format("Cleared tag for user {} in chat {}",
                                    opts.user_id, opts.chat_id)
                      : std::format("Set tag '{}' for user {} in chat {}",
                                    opts.tag, opts.user_id, opts.chat_id),
              .error_context = "Failed to update member tag",
              .chat_id = opts.chat_id,
          });
}

[[nodiscard]] std::expected<std::string, AdminError>
acquire_transfer_password(const AdminRuntime &rt,
                          const std::string &effective_file,
                          bool effective_stdin) {
  if (!effective_file.empty() || effective_stdin) {
    return admin_detail::read_password_file_or_stdin(effective_file,
                                                     effective_stdin);
  }
  if (rt.read_password) {
    return rt.read_password("Enter 2FA cloud password: ");
  }
  return std::unexpected(AdminError{
      .code = ExitCode::Auth,
      .message = "Password required; pass --password-file or --password-stdin",
  });
}

[[nodiscard]] std::expected<int, AdminError>
handle_member_transfer_owner(AdminRuntime &rt,
                             const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "member", "transfer-owner");
    return 0;
  }
  MemberTransferOwnerOptions opts;
  std::string err;
  if (!parse_member_transfer_owner_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  const CliOptions &cli_opts = admin_detail::runtime_options(rt);
  const std::string effective_file =
      opts.password_file.empty() ? cli_opts.password_file : opts.password_file;
  const bool effective_stdin = opts.password_stdin || cli_opts.password_stdin;
  if (!effective_file.empty() && effective_stdin) {
    return std::unexpected(AdminError{
        .code = ExitCode::Usage,
        .message = "Cannot specify both --password-file and --password-stdin",
    });
  }

  std::string pw_source = "prompt";
  if (!effective_file.empty()) {
    pw_source = "file";
  } else if (effective_stdin) {
    pw_source = "stdin";
  }
  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(opts.chat_id), true},
      {"user_id", std::to_string(opts.user_id), true},
      {"password_source", pw_source, false},
  };
  if (admin_detail::maybe_emit_dry_run(
          rt, "member.transfer_owner",
          std::format("Would transfer ownership of chat {} to user {}",
                      opts.chat_id, opts.user_id),
          details,
          payloads::build_transfer_chat_ownership_payload(
              opts.chat_id, opts.user_id, "[REDACTED]"))) {
    return 0;
  }

  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  auto pw_res = acquire_transfer_password(rt, effective_file, effective_stdin);
  if (!pw_res) {
    return std::unexpected(pw_res.error());
  }
  if (rt.ensure_chat_loaded) {
    rt.ensure_chat_loaded(opts.chat_id);
  }
  const std::string payload = payloads::build_transfer_chat_ownership_payload(
      opts.chat_id, opts.user_id, *pw_res);
  auto res =
      admin_detail::send_tdlib_admin(rt, "transferChatOwnership", payload, 15.0,
                                     "Failed to transfer chat ownership");
  if (!res) {
    return std::unexpected(res.error());
  }
  admin_detail::emit_mutation(
      cli_opts, "member.transfer_owner",
      std::format("Transferred ownership of chat {} to user {}", opts.chat_id,
                  opts.user_id),
      std::move(details), false);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_member_audit_log(AdminRuntime &rt,
                        const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "member", "audit-log");
    return 0;
  }
  MemberAuditLogOptions opts;
  std::string err;
  if (!parse_member_audit_log_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  if (rt.ensure_chat_loaded) {
    rt.ensure_chat_loaded(opts.chat_id);
  }
  const std::string payload = payloads::build_get_chat_event_log_payload({
      .chat_id = opts.chat_id,
      .query = opts.query,
      .from_event_id = opts.from_event_id,
      .limit = opts.limit,
      .has_filters = opts.has_filters,
      .filters = opts.filters,
      .user_ids = opts.user_ids,
  });
  auto res = admin_detail::send_tdlib_admin(
      rt, "getChatEventLog", payload, 15.0, "Failed to fetch chat audit log");
  if (!res) {
    return std::unexpected(res.error());
  }
  format_chat_event_log_output(*res, rt, std::cout);
  return 0;
}

void append_member_status_details(const JsonValue &status_obj,
                                  std::vector<fmt::InfoField> &fields) {
  const std::string status_type = status_obj.get_type().value_or("unknown");
  if (status_type == "chatMemberStatusAdministrator") {
    if (auto rights = status_obj.get_object("rights")) {
      const std::string summary = format_admin_rights_summary(*rights);
      fields.push_back({"rights", "Admin Rights", summary, false});
    }
    return;
  }
  if (status_type == "chatMemberStatusRestricted") {
    const int64_t until =
        status_obj.get_int("restricted_until_date").value_or(0);
    const std::string until_str =
        until > 0 ? fmt::format_iso8601(until) : "forever";
    fields.push_back(
        {"restricted_until", "Restricted Until", until_str, false});
    if (auto perms = status_obj.get_object("permissions")) {
      const std::string summary = format_permissions_summary(*perms);
      fields.push_back({"permissions", "Permissions", summary, false});
    }
    return;
  }
  if (status_type == "chatMemberStatusBanned") {
    const int64_t until = status_obj.get_int("banned_until_date").value_or(0);
    const std::string until_str =
        until > 0 ? fmt::format_iso8601(until) : "forever";
    fields.push_back({"banned_until", "Banned Until", until_str, false});
  }
}

} // namespace

CommandSpec get_member_spec() {
  return CommandSpec{
      "member",
      "Inspect and moderate chat members, rights, tags, ownership, and audit "
      "logs",
      {
          SubcommandSpec{
              "ls",
              "[-f|--filter "
              "recent|admins|banned|restricted|bots|contacts|mention|search] "
              "[-q|--query <text>] [-t|--topic <id>] [-o|--offset <N>] "
              "[-n|--limit <N>] <chat_id>",
              "List or search chat members",
              {
                  OptionSpec{
                      "-f",
                      "--filter",
                      "<type>",
                      "Member filter",
                      {
                          "recent",
                          "admins",
                          "banned",
                          "restricted",
                          "bots",
                          "contacts",
                          "mention",
                          "search",
                      },
                  },
                  OptionSpec{"-q", "--query", "<text>", "Search query", {}},
                  OptionSpec{"-t", "--topic", "<id>", "Forum topic ID", {}},
                  OptionSpec{"-o", "--offset", "<N>", "Pagination offset", {}},
                  OptionSpec{
                      "-n",
                      "--limit",
                      "<N>",
                      "Maximum results (1-200)",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show member ls help", {}},
              },
          },
          SubcommandSpec{
              "info",
              "<chat_id> <user_id>",
              "Inspect member status, tag, and rights",
              {OptionSpec{"-h", "--help", "", "Show member info help", {}}},
          },
          SubcommandSpec{
              "add",
              "[-f|--forward-limit <N>] <chat_id> <user_ids...>",
              "Add one or more users to a chat",
              {
                  OptionSpec{
                      "-f",
                      "--forward-limit",
                      "<N>",
                      "Messages to forward to new member (0-100)",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show member add help", {}},
              },
          },
          SubcommandSpec{
              "ban",
              "[--until <ts|duration>] [--revoke] <chat_id> <user_id>",
              "Ban a member permanently or until a timestamp",
              {
                  OptionSpec{
                      "",
                      "--until",
                      "<ts|duration>",
                      "Expiration timestamp or duration",
                      {},
                  },
                  OptionSpec{"", "--revoke", "", "Delete recent messages", {}},
                  OptionSpec{"", "--no-revoke", "", "Keep recent messages", {}},
                  OptionSpec{"-h", "--help", "", "Show member ban help", {}},
              },
          },
          SubcommandSpec{
              "unban",
              "<chat_id> <user_id>",
              "Lift a ban on a member",
              {OptionSpec{"-h", "--help", "", "Show member unban help", {}}},
          },
          SubcommandSpec{
              "kick",
              "<chat_id> <user_id>",
              "Remove a member without permanent ban",
              {OptionSpec{"-h", "--help", "", "Show member kick help", {}}},
          },
          SubcommandSpec{
              "promote",
              "[rights...] <chat_id> <user_id>",
              "Grant or update administrator rights",
              {
                  OptionSpec{"", "--all", "", "Grant all admin rights", {}},
                  OptionSpec{
                      "",
                      "--can-be-edited",
                      "",
                      "Allow editing admin rights",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--no-can-be-edited",
                      "",
                      "Disallow editing admin rights",
                      {},
                  },
                  OptionSpec{"", "--manage-chat", "", "Manage chat access", {}},
                  OptionSpec{"", "--change-info", "", "Edit chat info", {}},
                  OptionSpec{"", "--post-messages", "", "Post messages", {}},
                  OptionSpec{"", "--edit-messages", "", "Edit messages", {}},
                  OptionSpec{
                      "",
                      "--delete-messages",
                      "",
                      "Delete messages",
                      {},
                  },
                  OptionSpec{"", "--invite-users", "", "Invite users", {}},
                  OptionSpec{
                      "",
                      "--restrict-members",
                      "",
                      "Restrict members",
                      {},
                  },
                  OptionSpec{"", "--pin-messages", "", "Pin messages", {}},
                  OptionSpec{
                      "",
                      "--manage-topics",
                      "",
                      "Manage forum topics",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--promote-members",
                      "",
                      "Promote members",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--manage-video-chats",
                      "",
                      "Manage video chats",
                      {},
                  },
                  OptionSpec{"", "--post-stories", "", "Post stories", {}},
                  OptionSpec{"", "--edit-stories", "", "Edit stories", {}},
                  OptionSpec{"", "--delete-stories", "", "Delete stories", {}},
                  OptionSpec{
                      "",
                      "--manage-direct-messages",
                      "",
                      "Manage direct messages",
                      {},
                  },
                  OptionSpec{"", "--manage-tags", "", "Manage member tags", {}},
                  OptionSpec{
                      "",
                      "--send-welcome",
                      "",
                      "Send welcome messages",
                      {},
                  },
                  OptionSpec{"", "--anonymous", "", "Remain anonymous", {}},
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show member promote help",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "restrict",
              "[permissions...] [--until <ts|duration>] <chat_id> <user_id>",
              "Restrict member permissions",
              {
                  OptionSpec{
                      "",
                      "--until",
                      "<ts|duration>",
                      "Restriction expiration timestamp or duration",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--send-messages",
                      "",
                      "Allow basic messages",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--send-audios",
                      "",
                      "Allow sending audios",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--send-documents",
                      "",
                      "Allow sending documents",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--send-photos",
                      "",
                      "Allow sending photos",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--send-videos",
                      "",
                      "Allow sending videos",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--send-video-notes",
                      "",
                      "Allow sending video notes",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--send-voice-notes",
                      "",
                      "Allow sending voice notes",
                      {},
                  },
                  OptionSpec{"", "--send-polls", "", "Allow sending polls", {}},
                  OptionSpec{"", "--send-other", "", "Allow stickers/GIFs", {}},
                  OptionSpec{
                      "",
                      "--add-previews",
                      "",
                      "Allow link previews",
                      {},
                  },
                  OptionSpec{"", "--react", "", "Allow message reactions", {}},
                  OptionSpec{"", "--edit-tag", "", "Allow editing own tag", {}},
                  OptionSpec{
                      "",
                      "--change-info",
                      "",
                      "Allow changing info",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--invite-users",
                      "",
                      "Allow inviting users",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--pin-messages",
                      "",
                      "Allow pinning messages",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--create-topics",
                      "",
                      "Allow creating topics",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show member restrict help",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "tag",
              "[--clear] <chat_id> <user_id> [<tag>]",
              "Assign or clear a member custom tag",
              {
                  OptionSpec{
                      "",
                      "--clear",
                      "",
                      "Clear existing custom tag",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show member tag help", {}},
              },
          },
          SubcommandSpec{
              "transfer-owner",
              "[--password-file <path>|--password-stdin] <chat_id> <user_id>",
              "Transfer chat ownership using 2FA cloud password",
              {
                  OptionSpec{
                      "",
                      "--password-file",
                      "<path>",
                      "Read 2FA password from file",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--password-stdin",
                      "",
                      "Read 2FA password from stdin",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show member transfer-owner help",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "audit-log",
              "[-q|--query <text>] [-f|--filter <types>] [-u|--user <id>] "
              "[--from-event <id>] [-n|--limit <N>] <chat_id>",
              "Query chat administrative audit log",
              {
                  OptionSpec{"-q", "--query", "<text>", "Search query", {}},
                  OptionSpec{
                      "-f",
                      "--filter",
                      "<types>",
                      "Comma-separated event filter types",
                      {},
                  },
                  OptionSpec{
                      "-u",
                      "--user",
                      "<id>",
                      "Filter by actor user ID(s)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--from-event",
                      "<id>",
                      "Pagination starting event ID",
                      {},
                  },
                  OptionSpec{
                      "-n",
                      "--limit",
                      "<N>",
                      "Maximum events (1-100)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show member audit-log help",
                      {},
                  },
              },
          },
      },
      {},
  };
}

namespace {

[[nodiscard]] bool parse_member_ls_flag(const std::vector<std::string> &args,
                                        size_t &i, MemberListOptions &opts,
                                        std::string &err) {
  const std::string &arg = args[i];
  if (arg == "-f" || arg == "--filter" || arg.starts_with("--filter=")) {
    auto val = admin_detail::extract_flag_value(args, i, "--filter");
    if (!val) {
      err = val.error();
      return false;
    }
    auto fk = parse_supergroup_filter_name(*val);
    if (!fk) {
      err = std::format("Invalid member filter: '{}'", *val);
      return false;
    }
    opts.filter = *fk;
    opts.filter_name = str::to_lower_ascii(*val);
    return true;
  }
  if (arg == "-q" || arg == "--query" || arg.starts_with("--query=")) {
    auto val = admin_detail::extract_flag_value(args, i, "--query");
    if (!val) {
      err = val.error();
      return false;
    }
    opts.query = *val;
    return true;
  }
  if (arg == "-t" || arg == "--topic" || arg.starts_with("--topic=")) {
    auto tid = admin_detail::parse_flag_positive_id(
        args, i, {.long_flag = "--topic", .label = "topic ID"});
    if (!tid) {
      err = tid.error();
      return false;
    }
    opts.topic_id = *tid;
    return true;
  }
  if (arg == "-o" || arg == "--offset" || arg.starts_with("--offset=")) {
    auto off = admin_detail::parse_flag_int32(args, i, "--offset", {.min = 0},
                                              "Invalid offset");
    if (!off) {
      err = off.error();
      return false;
    }
    opts.offset = *off;
    return true;
  }
  if (arg == "-n" || arg == "--limit" || arg.starts_with("--limit=")) {
    auto lim = admin_detail::parse_flag_int32(
        args, i, "--limit", {.min = 1, .max = 200},
        "Limit must be between 1 and 200");
    if (!lim) {
      err = lim.error();
      return false;
    }
    opts.limit = *lim;
    return true;
  }
  err = "Unknown option: " + arg;
  return false;
}

} // namespace

bool parse_member_ls_args(const std::vector<std::string> &args,
                          MemberListOptions &opts, std::string &err) {
  std::vector<std::string> pos;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "-f" || arg == "--filter" || arg.starts_with("--filter=") ||
        arg == "-q" || arg == "--query" || arg.starts_with("--query=") ||
        arg == "-t" || arg == "--topic" || arg.starts_with("--topic=") ||
        arg == "-o" || arg == "--offset" || arg.starts_with("--offset=") ||
        arg == "-n" || arg == "--limit" || arg.starts_with("--limit=")) {
      if (!parse_member_ls_flag(args, i, opts, err)) {
        return false;
      }
    } else if (admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      pos.push_back(arg);
    }
  }
  if (pos.size() != 1) {
    err = "Usage: grm member ls [options] <chat_id>";
    return false;
  }
  auto cid = admin_detail::parse_nonzero_id(pos[0], "chat ID");
  if (!cid) {
    err = cid.error();
    return false;
  }
  opts.chat_id = *cid;
  return true;
}

bool parse_member_pair_args(const std::vector<std::string> &args,
                            MemberPairOptions &opts, std::string &err) {
  std::vector<std::string> pos;
  for (const auto &arg : args) {
    if (admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    }
    pos.push_back(arg);
  }
  if (pos.size() != 2) {
    err = "Expected <chat_id> <user_id>";
    return false;
  }
  auto pair = parse_chat_and_member_pair({pos[0], pos[1]}, false);
  if (!pair) {
    err = pair.error();
    return false;
  }
  opts = *pair;
  return true;
}

bool parse_member_add_args(const std::vector<std::string> &args,
                           MemberAddOptions &opts, std::string &err) {
  std::vector<std::string> pos;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "-f" || arg == "--forward-limit" ||
        arg.starts_with("--forward-limit=")) {
      auto fl = admin_detail::parse_flag_int32(
          args, i, "--forward-limit", {.min = 0}, "Invalid forward-limit");
      if (!fl) {
        err = fl.error();
        return false;
      }
      opts.forward_limit = std::min(*fl, 100);
    } else if (admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      pos.push_back(arg);
    }
  }
  if (pos.size() < 2) {
    err = "Usage: grm member add [-f|--forward-limit <N>] <chat_id> "
          "<user_ids...>";
    return false;
  }
  auto cid = admin_detail::parse_nonzero_id(pos[0], "chat ID");
  if (!cid) {
    err = cid.error();
    return false;
  }
  opts.chat_id = *cid;
  for (size_t i = 1; i < pos.size(); ++i) {
    auto res = admin_detail::append_csv_int64_tokens(pos[i], opts.user_ids,
                                                     "user ID", true);
    if (!res) {
      err = res.error();
      return false;
    }
  }
  if (opts.user_ids.empty()) {
    err = "At least one user ID is required";
    return false;
  }
  return true;
}

bool parse_member_ban_args(const std::vector<std::string> &args,
                           MemberBanOptions &opts, std::string &err,
                           int64_t now_sec) {
  std::vector<std::string> pos;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "--until" || arg.starts_with("--until=")) {
      auto ts = admin_detail::parse_flag_timestamp(args, i, "--until", now_sec);
      if (!ts) {
        err = ts.error();
        return false;
      }
      opts.banned_until_date = *ts;
    } else if (arg == "--revoke") {
      opts.revoke_messages = true;
    } else if (arg == "--no-revoke") {
      opts.revoke_messages = false;
    } else if (admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      pos.push_back(arg);
    }
  }
  if (pos.size() != 2) {
    err = "Usage: grm member ban [--until <ts|duration>] [--revoke] <chat_id> "
          "<user_id>";
    return false;
  }
  auto pair = parse_chat_and_member_pair({pos[0], pos[1]}, false);
  if (!pair) {
    err = pair.error();
    return false;
  }
  opts.chat_id = pair->chat_id;
  opts.user_id = pair->user_id;
  return true;
}

bool parse_member_promote_args(const std::vector<std::string> &args,
                               MemberPromoteOptions &opts, std::string &err) {
  std::vector<std::string> pos;
  for (const auto &arg : args) {
    if (arg == "--all") {
      for (const auto &entry : ADMIN_RIGHT_FLAGS) {
        if (entry.name != "anonymous" && entry.name != "is-anonymous") {
          opts.rights.*entry.field = true;
        }
      }
      opts.any_right_explicit = true;
    } else if (arg == "--can-be-edited") {
      opts.can_be_edited = true;
    } else if (arg == "--no-can-be-edited") {
      opts.can_be_edited = false;
    } else if (admin_detail::is_flag_token(arg)) {
      bool matched = false;
      if (!try_apply_admin_right_flag(arg, opts.rights, matched, err)) {
        return false;
      }
      if (!matched) {
        err = "Unknown option: " + arg;
        return false;
      }
      opts.any_right_explicit = true;
    } else {
      pos.push_back(arg);
    }
  }
  if (pos.size() != 2) {
    err = "Usage: grm member promote [rights...] <chat_id> <user_id>";
    return false;
  }
  auto pair = parse_chat_and_member_pair({pos[0], pos[1]}, false);
  if (!pair) {
    err = pair.error();
    return false;
  }
  opts.chat_id = pair->chat_id;
  opts.user_id = pair->user_id;
  if (!opts.any_right_explicit) {
    opts.rights.can_manage_chat = true;
  }
  return true;
}

bool parse_member_restrict_args(const std::vector<std::string> &args,
                                MemberRestrictOptions &opts, std::string &err,
                                int64_t now_sec) {
  std::vector<std::string> pos;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "--until" || arg.starts_with("--until=")) {
      auto ts = admin_detail::parse_flag_timestamp(args, i, "--until", now_sec);
      if (!ts) {
        err = ts.error();
        return false;
      }
      opts.restricted_until_date = *ts;
    } else if (admin_detail::is_flag_token(arg)) {
      bool matched = false;
      if (!try_apply_permission_flag(arg, opts, matched, err)) {
        return false;
      }
      if (!matched) {
        err = "Unknown option: " + arg;
        return false;
      }
    } else {
      pos.push_back(arg);
    }
  }
  if (pos.size() != 2) {
    err = "Usage: grm member restrict [permissions...] [--until <ts|duration>] "
          "<chat_id> <user_id>";
    return false;
  }
  auto pair = parse_chat_and_member_pair({pos[0], pos[1]}, false);
  if (!pair) {
    err = pair.error();
    return false;
  }
  opts.chat_id = pair->chat_id;
  opts.user_id = pair->user_id;
  return true;
}

bool parse_member_tag_args(const std::vector<std::string> &args,
                           MemberTagOptions &opts, std::string &err) {
  std::vector<std::string> pos;
  for (const auto &arg : args) {
    if (arg == "--clear") {
      opts.clear = true;
    } else if (admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      pos.push_back(arg);
    }
  }
  if (pos.size() < 2 || pos.size() > 3) {
    err = "Usage: grm member tag [--clear] <chat_id> <user_id> [<tag>]";
    return false;
  }
  auto pair = parse_chat_and_member_pair({pos[0], pos[1]}, true);
  if (!pair) {
    err = pair.error();
    return false;
  }
  opts.chat_id = pair->chat_id;
  opts.user_id = pair->user_id;
  if (pos.size() == 3) {
    if (opts.clear && !pos[2].empty()) {
      err = "Cannot specify both --clear and a non-empty tag";
      return false;
    }
    opts.tag = pos[2];
  }
  return true;
}

bool parse_member_transfer_owner_args(const std::vector<std::string> &args,
                                      MemberTransferOwnerOptions &opts,
                                      std::string &err) {
  std::vector<std::string> pos;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "--password-file" || arg.starts_with("--password-file=")) {
      auto val = admin_detail::extract_flag_value(args, i, "--password-file");
      if (!val) {
        err = val.error();
        return false;
      }
      if (val->empty()) {
        err = "Password file path cannot be empty";
        return false;
      }
      opts.password_file = *val;
    } else if (arg == "--password-stdin") {
      opts.password_stdin = true;
    } else if (admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      pos.push_back(arg);
    }
  }
  if (!opts.password_file.empty() && opts.password_stdin) {
    err = "Cannot specify both --password-file and --password-stdin";
    return false;
  }
  if (pos.size() != 2) {
    err = "Usage: grm member transfer-owner [--password-file <path>|"
          "--password-stdin] <chat_id> <user_id>";
    return false;
  }
  auto pair = parse_chat_and_member_pair({pos[0], pos[1]}, true);
  if (!pair) {
    err = pair.error();
    return false;
  }
  opts.chat_id = pair->chat_id;
  opts.user_id = pair->user_id;
  return true;
}

namespace {

[[nodiscard]] bool parse_audit_log_flag(const std::vector<std::string> &args,
                                        size_t &i, MemberAuditLogOptions &opts,
                                        std::string &err) {
  const std::string &arg = args[i];
  if (arg == "-q" || arg == "--query" || arg.starts_with("--query=")) {
    auto val = admin_detail::extract_flag_value(args, i, "--query");
    if (!val) {
      err = val.error();
      return false;
    }
    opts.query = *val;
    return true;
  }
  if (arg == "-f" || arg == "--filter" || arg.starts_with("--filter=")) {
    auto val = admin_detail::extract_flag_value(args, i, "--filter");
    if (!val) {
      err = val.error();
      return false;
    }
    auto res = apply_audit_filter_tokens(*val, opts.filters);
    if (!res) {
      err = res.error();
      return false;
    }
    opts.has_filters = true;
    return true;
  }
  if (arg == "-u" || arg == "--user" || arg.starts_with("--user=")) {
    auto val = admin_detail::extract_flag_value(args, i, "--user");
    if (!val) {
      err = val.error();
      return false;
    }
    auto res = admin_detail::append_csv_int64_tokens(*val, opts.user_ids,
                                                     "user ID", true);
    if (!res) {
      err = res.error();
      return false;
    }
    return true;
  }
  if (arg == "--from-event" || arg.starts_with("--from-event=")) {
    auto ev =
        admin_detail::parse_flag_int64(args, i, "--from-event", 0, "event ID");
    if (!ev) {
      err = ev.error();
      return false;
    }
    opts.from_event_id = *ev;
    return true;
  }
  if (arg == "-n" || arg == "--limit" || arg.starts_with("--limit=")) {
    auto lim = admin_detail::parse_flag_int32(
        args, i, "--limit", {.min = 1, .max = 100},
        "Audit-log limit must be between 1 and 100");
    if (!lim) {
      err = lim.error();
      return false;
    }
    opts.limit = *lim;
    return true;
  }
  err = "Unknown option: " + arg;
  return false;
}

} // namespace

bool parse_member_audit_log_args(const std::vector<std::string> &args,
                                 MemberAuditLogOptions &opts,
                                 std::string &err) {
  std::vector<std::string> pos;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "-q" || arg == "--query" || arg.starts_with("--query=") ||
        arg == "-f" || arg == "--filter" || arg.starts_with("--filter=") ||
        arg == "-u" || arg == "--user" || arg.starts_with("--user=") ||
        arg == "--from-event" || arg.starts_with("--from-event=") ||
        arg == "-n" || arg == "--limit" || arg.starts_with("--limit=")) {
      if (!parse_audit_log_flag(args, i, opts, err)) {
        return false;
      }
    } else if (admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      pos.push_back(arg);
    }
  }
  if (pos.size() != 1) {
    err = "Usage: grm member audit-log [options] <chat_id>";
    return false;
  }
  auto cid = admin_detail::parse_nonzero_id(pos[0], "chat ID");
  if (!cid) {
    err = cid.error();
    return false;
  }
  opts.chat_id = *cid;
  return true;
}

void format_chat_members_output(const JsonValue &members_json,
                                const AdminRuntime &rt, std::ostream &out) {
  const std::vector<fmt::InfoField> columns = {
      {"user_id", "ID", "", true},
      {"name", "NAME", "", false},
      {"username", "USERNAME", "", false},
      {"status", "STATUS", "", false},
      {"tag", "TAG", "", false},
      {"joined_at", "JOINED AT", "", false},
  };
  std::vector<std::vector<std::string>> rows;
  for (const auto &m : members_json.get_array("members")) {
    SenderInfo sender;
    if (auto mid = m.get_object("member_id")) {
      sender = admin_detail::resolve_sender_object(rt, *mid);
    }
    const auto status_obj = m.get_object("status");
    const int64_t joined_ts = m.get_int("joined_chat_date").value_or(0);
    rows.push_back({
        std::to_string(sender.id),
        sender.full_name.empty() ? sender.chosen_name : sender.full_name,
        sender.username.empty() ? "" : "@" + sender.username,
        status_obj ? humanize_member_status(*status_obj) : "unknown",
        m.get_string("tag").value_or(""),
        joined_ts > 0 ? fmt::format_iso8601(joined_ts) : "-",
    });
  }
  fmt::Formatter::print_table(
      columns, rows,
      admin_detail::make_render_options(admin_detail::runtime_options(rt)), out,
      "No chat members found.");
}

void format_chat_member_info_output(int64_t chat_id,
                                    const JsonValue &member_json,
                                    const AdminRuntime &rt, std::ostream &out) {
  SenderInfo sender;
  if (auto mid = member_json.get_object("member_id")) {
    sender = admin_detail::resolve_sender_object(rt, *mid);
  }
  const auto status_obj = member_json.get_object("status");
  const int64_t inviter = member_json.get_int("inviter_user_id").value_or(0);
  const int64_t joined = member_json.get_int("joined_chat_date").value_or(0);

  const std::string display_name =
      sender.full_name.empty() ? sender.chosen_name : sender.full_name;
  const std::string handle =
      sender.username.empty() ? "" : "@" + sender.username;
  const std::string status_str =
      status_obj ? humanize_member_status(*status_obj) : "unknown";
  const std::string joined_str = joined > 0 ? fmt::format_iso8601(joined) : "-";

  std::vector<fmt::InfoField> fields = {
      {"chat_id", "Chat ID", std::to_string(chat_id), true},
      {"user_id", "User ID", std::to_string(sender.id), true},
      {"name", "Name", display_name, false},
      {"username", "Username", handle, false},
      {"status", "Status", status_str, false},
      {"tag", "Tag", member_json.get_string("tag").value_or(""), false},
      {"inviter_user_id", "Inviter ID", std::to_string(inviter), true},
      {"joined_date", "Joined Date", joined_str, false},
  };
  if (status_obj) {
    append_member_status_details(*status_obj, fields);
  }
  fmt::Formatter::print_key_value(
      fields,
      admin_detail::make_render_options(admin_detail::runtime_options(rt)),
      out);
}

void format_chat_event_log_output(const JsonValue &events_json,
                                  const AdminRuntime &rt, std::ostream &out) {
  const std::vector<fmt::InfoField> columns = {
      {"event_id", "EVENT ID", "", false}, {"date", "DATE", "", false},
      {"actor", "ACTOR", "", false},       {"action", "ACTION", "", false},
      {"details", "DETAILS", "", false},
  };
  std::vector<std::vector<std::string>> rows;
  for (const auto &ev : events_json.get_array("events")) {
    SenderInfo actor;
    if (auto mid = ev.get_object("member_id")) {
      actor = admin_detail::resolve_sender_object(rt, *mid);
    }
    const auto action = ev.get_object("action");
    const std::string action_type =
        action ? action->get_type().value_or("unknown") : "unknown";
    const int64_t date_ts = ev.get_int("date").value_or(0);
    rows.push_back({
        ev.get_string("id").value_or("0"),
        date_ts > 0 ? fmt::format_iso8601(date_ts) : "-",
        actor.chosen_name.empty() ? std::to_string(actor.id)
                                  : actor.chosen_name,
        action_type.starts_with("chatEvent") ? action_type.substr(9)
                                             : action_type,
        action ? format_event_action_summary(*action) : "",
    });
  }
  fmt::Formatter::print_table(
      columns, rows,
      admin_detail::make_render_options(admin_detail::runtime_options(rt)), out,
      "No audit log events found.");
}

std::expected<int, AdminError>
cmd_member(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (args.empty() || args[0] == "-h" || args[0] == "--help") {
    admin_detail::invoke_help(rt, "member");
    return 0;
  }

  const std::string &sub = args[0];
  const std::vector<std::string> sub_args(args.begin() + 1, args.end());

  if (sub == "ls" || sub == "list") {
    return handle_member_ls(rt, sub_args);
  }
  if (sub == "info") {
    return handle_member_info(rt, sub_args);
  }
  if (sub == "add") {
    return handle_member_add(rt, sub_args);
  }
  if (sub == "ban") {
    return handle_member_ban(rt, sub_args);
  }
  if (sub == "unban") {
    return handle_member_unban_or_kick(rt, sub_args, false);
  }
  if (sub == "kick") {
    return handle_member_unban_or_kick(rt, sub_args, true);
  }
  if (sub == "promote") {
    return handle_member_promote(rt, sub_args);
  }
  if (sub == "restrict") {
    return handle_member_restrict(rt, sub_args);
  }
  if (sub == "tag") {
    return handle_member_tag(rt, sub_args);
  }
  if (sub == "transfer-owner") {
    return handle_member_transfer_owner(rt, sub_args);
  }
  if (sub == "audit-log") {
    return handle_member_audit_log(rt, sub_args);
  }

  admin_detail::invoke_help(rt, "member");
  return std::unexpected(AdminError{
      .code = ExitCode::Usage,
      .message = "Unknown member subcommand: " + sub,
  });
}

} // namespace grm
