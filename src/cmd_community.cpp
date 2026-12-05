/// @file cmd_community.cpp
/// @brief Telegram Communities management suite (TDLib 1.8.71).
#include "grm/cmd_community.hpp"
#include "grm/json_utils.hpp"
#include "grm/payloads.hpp"
#include "grm/string_utils.hpp"
#include <format>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace grm {

namespace {

[[nodiscard]] std::string
humanize_community_status(const std::optional<JsonValue> &meta) {
  if (!meta) {
    return "unknown";
  }
  const auto status_obj = meta->get_object("status");
  if (!status_obj) {
    return "unknown";
  }
  std::string st = status_obj->get_type().value_or("unknown");
  if (st == "communityMemberStatusCreator") {
    return "creator";
  }
  if (st == "communityMemberStatusAdministrator") {
    return "administrator";
  }
  if (st == "communityMemberStatusMember") {
    return "member";
  }
  if (st == "communityMemberStatusLeft") {
    return "left";
  }
  if (st == "communityMemberStatusBanned") {
    return "banned";
  }
  return st;
}

[[nodiscard]] std::string
format_int64_json_array(const std::vector<int64_t> &values) {
  std::string out = "[";
  for (size_t i = 0; i < values.size(); ++i) {
    if (i > 0) {
      out += ',';
    }
    out += std::to_string(values[i]);
  }
  out += ']';
  return out;
}

[[nodiscard]] std::string
format_community_chats_json_array(const std::vector<JsonValue> &chats) {
  std::string out = "[";
  for (size_t i = 0; i < chats.size(); ++i) {
    if (i > 0) {
      out += ',';
    }
    const int64_t cid = chats[i].get_int("chat_id").value_or(0);
    const bool can_view = chats[i].get_bool("can_view_history").value_or(false);
    const bool hidden = chats[i].get_bool("is_hidden").value_or(false);
    out += std::format(
        R"({{"chat_id":{},"can_view_history":{},"is_hidden":{}}})", cid,
        can_view ? "true" : "false", hidden ? "true" : "false");
  }
  out += ']';
  return out;
}

[[nodiscard]] std::optional<JsonValue> lookup_meta(const AdminRuntime &rt,
                                                   int64_t community_id) {
  if (!rt.lookup_community) {
    return std::nullopt;
  }
  return rt.lookup_community(community_id);
}

[[nodiscard]] std::optional<JsonValue> try_rpc(const AdminRuntime &rt,
                                               const std::string &method,
                                               std::string_view payload) {
  auto res = admin_detail::send_tdlib_raw(rt, method, payload, 10.0);
  if (!res || res->get_type().value_or("") == "error") {
    return std::nullopt;
  }
  return std::move(*res);
}

void ensure_joined_communities_loaded(const AdminRuntime &rt,
                                      int64_t community_id) {
  if (community_id == 0 || lookup_meta(rt, community_id).has_value()) {
    return;
  }
  (void)try_rpc(rt, "getJoinedCommunities",
                payloads::build_get_joined_communities_payload());
}

void ensure_community_loaded(const AdminRuntime &rt, int64_t community_id) {
  if (community_id == 0 || lookup_meta(rt, community_id).has_value()) {
    return;
  }
  (void)try_rpc(rt, "getJoinedCommunities",
                payloads::build_get_joined_communities_payload());
  (void)try_rpc(rt, "getCommunityFullInfo",
                payloads::build_get_community_full_info_payload(community_id));
}

[[nodiscard]] std::expected<int, AdminError>
execute_community_mutation(AdminRuntime &rt, int64_t community_id,
                           admin_detail::MutationRequest req) {
  if (admin_detail::maybe_emit_dry_run(rt, req.action,
                                       std::move(req.dry_run_message),
                                       req.details, req.payload)) {
    return 0;
  }
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  ensure_community_loaded(rt, community_id);
  if (req.chat_id != 0 && rt.ensure_chat_loaded) {
    rt.ensure_chat_loaded(req.chat_id);
  }
  auto res = admin_detail::send_tdlib_admin(rt, req.method, req.payload,
                                            req.timeout_sec, req.error_context);
  if (!res) {
    return std::unexpected(res.error());
  }
  admin_detail::emit_mutation(admin_detail::runtime_options(rt), req.action,
                              std::move(req.success_message),
                              std::move(req.details), false);
  return 0;
}

[[nodiscard]] std::expected<int64_t, AdminError>
parse_single_community_id(const std::vector<std::string> &args,
                          std::string_view usage) {
  std::vector<std::string> pos;
  bool end_of_options = false;
  for (const auto &arg : args) {
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && admin_detail::is_flag_token(arg)) {
      return std::unexpected(AdminError{
          .code = ExitCode::Usage,
          .message = "Unknown option: " + arg,
      });
    }
    pos.push_back(arg);
  }
  if (pos.size() != 1) {
    return std::unexpected(
        AdminError{.code = ExitCode::Usage, .message = std::string(usage)});
  }
  auto cid = admin_detail::parse_nonzero_id(pos[0], "community ID");
  if (!cid) {
    return std::unexpected(
        AdminError{.code = ExitCode::Usage, .message = cid.error()});
  }
  return *cid;
}

struct ChatSummary {
  std::string title;
  std::string type;
};

[[nodiscard]] ChatSummary fetch_chat_summary(const AdminRuntime &rt,
                                             int64_t chat_id) {
  ChatSummary out;
  if (auto chat =
          try_rpc(rt, "getChat", payloads::build_get_chat_payload(chat_id))) {
    out.title = chat->get_string("title").value_or("");
    if (auto tobj = chat->get_object("type")) {
      out.type = tobj->get_type().value_or("");
    }
  }
  return out;
}

[[nodiscard]] std::expected<int, AdminError>
handle_community_ls(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "community", "ls");
    return 0;
  }
  if (!args.empty()) {
    return std::unexpected(AdminError{
        .code = ExitCode::Usage,
        .message = "Unexpected argument for 'community ls': " + args[0],
    });
  }
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }

  auto res = admin_detail::send_tdlib_admin(
      rt, "getJoinedCommunities",
      payloads::build_get_joined_communities_payload(), 15.0,
      "Failed to list joined communities");
  if (!res) {
    return std::unexpected(res.error());
  }

  const std::vector<fmt::InfoField> columns = {
      {"id", "ID", "", true},
      {"title", "TITLE", "", false},
      {"status", "STATUS", "", false},
      {"chat_count", "CHATS", "", true},
      {"chat_ids", "CHAT IDS", "", true},
      {"requests", "REQUESTS", "", true},
  };
  std::vector<std::vector<std::string>> rows;
  for (const auto &id_val : res->get_array("community_ids")) {
    const int64_t cid = id_val.as_int64().value_or(0);
    if (cid == 0) {
      continue;
    }
    const auto meta = lookup_meta(rt, cid);
    const std::string title = meta ? meta->get_string("name").value_or("") : "";
    const std::string status = humanize_community_status(meta);

    std::vector<int64_t> chat_ids;
    int64_t req_count = 0;
    if (auto full =
            try_rpc(rt, "getCommunityFullInfo",
                    payloads::build_get_community_full_info_payload(cid))) {
      for (const auto &ch : full->get_array("chats")) {
        if (const int64_t ch_id = ch.get_int("chat_id").value_or(0);
            ch_id != 0) {
          chat_ids.push_back(ch_id);
        }
      }
      req_count = full->get_int("add_chat_request_count").value_or(0);
    }

    rows.push_back({
        std::to_string(cid),
        title,
        status,
        std::to_string(chat_ids.size()),
        format_int64_json_array(chat_ids),
        std::to_string(req_count),
    });
  }

  fmt::Formatter::print_table(
      columns, rows,
      admin_detail::make_render_options(admin_detail::runtime_options(rt)),
      std::cout, "No joined communities found.");
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_community_info(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "community", "info");
    return 0;
  }
  auto cid_res = parse_single_community_id(
      args, "Usage: grm community info <community_id>");
  if (!cid_res) {
    return std::unexpected(cid_res.error());
  }
  const int64_t cid = *cid_res;
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  ensure_joined_communities_loaded(rt, cid);

  auto full = admin_detail::send_tdlib_admin(
      rt, "getCommunityFullInfo",
      payloads::build_get_community_full_info_payload(cid), 15.0,
      "Failed to fetch community info");
  if (!full) {
    return std::unexpected(full.error());
  }
  const auto meta = lookup_meta(rt, cid);

  std::vector<fmt::InfoField> fields = {
      {"id", "ID", std::to_string(cid), true},
  };
  if (meta) {
    fields.push_back(
        {"title", "Title", meta->get_string("name").value_or(""), false});
    fields.push_back(
        {"status", "Status", humanize_community_status(meta), false});
    fields.push_back({
        "have_access",
        "Have Access",
        meta->get_bool("have_access").value_or(false) ? "true" : "false",
        true,
    });
    if (const int64_t dt = meta->get_int("date").value_or(0); dt > 0) {
      fields.push_back({"date", "Date", fmt::format_iso8601(dt), false});
    }
    if (const auto perms = meta->get_object("permissions")) {
      fields.push_back({
          "can_edit_chat_list",
          "Can Edit Chat List",
          perms->get_bool("can_edit_chat_list").value_or(false) ? "true"
                                                                : "false",
          true,
      });
    }
    fields.push_back({
        "are_chats_collapsed",
        "Chats Collapsed",
        meta->get_bool("are_chats_collapsed").value_or(false) ? "true"
                                                              : "false",
        true,
    });
  }

  const auto full_photo = full->get_object("photo");
  const bool has_photo =
      full_photo.has_value() || (meta && meta->get_object("photo").has_value());
  fields.push_back(
      {"has_photo", "Has Photo", has_photo ? "true" : "false", true});
  if (full_photo) {
    std::string pid = full_photo->get_string("id").value_or("");
    if (pid.empty()) {
      if (auto n = full_photo->get_int("id"); n && *n != 0) {
        pid = std::to_string(*n);
      }
    }
    if (!pid.empty()) {
      fields.push_back({"photo_id", "Photo ID", pid, false});
    }
  }

  const auto chats = full->get_array("chats");
  fields.push_back(
      {"chat_count", "Chat Count", std::to_string(chats.size()), true});
  fields.push_back(
      {"chats", "Chats", format_community_chats_json_array(chats), true});
  fields.push_back({
      "administrator_count",
      "Administrators",
      std::to_string(full->get_int("administrator_count").value_or(0)),
      true,
  });
  fields.push_back({
      "banned_count",
      "Banned",
      std::to_string(full->get_int("banned_count").value_or(0)),
      true,
  });
  fields.push_back({
      "add_chat_request_count",
      "Add Chat Requests",
      std::to_string(full->get_int("add_chat_request_count").value_or(0)),
      true,
  });

  fmt::Formatter::print_key_value(
      fields,
      admin_detail::make_render_options(admin_detail::runtime_options(rt)),
      std::cout);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_community_create(AdminRuntime &rt,
                        const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "community", "create");
    return 0;
  }
  CommunityCreateOptions opts;
  std::string err;
  if (!parse_community_create_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  const std::string payload = payloads::build_create_community_payload(
      opts.name, opts.chat_id, opts.is_chat_hidden);
  std::vector<fmt::MutationField> details = {
      {"name", opts.name, false},
      {"chat_id", std::to_string(opts.chat_id), true},
      {"is_chat_hidden", opts.is_chat_hidden ? "true" : "false", true},
  };
  if (admin_detail::maybe_emit_dry_run(
          rt, "community.create",
          std::format("Would create community '{}'", opts.name), details,
          payload)) {
    return 0;
  }
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  if (opts.chat_id != 0 && rt.ensure_chat_loaded) {
    rt.ensure_chat_loaded(opts.chat_id);
  }
  auto res = admin_detail::send_tdlib_admin(rt, "createCommunity", payload,
                                            15.0, "Failed to create community");
  if (!res) {
    return std::unexpected(res.error());
  }
  const int64_t new_id = res->get_int("id").value_or(0);
  if (new_id != 0) {
    details.insert(details.begin(),
                   {"community_id", std::to_string(new_id), true});
  }
  admin_detail::emit_mutation(admin_detail::runtime_options(rt),
                              "community.create",
                              std::format("Created community '{}'", opts.name),
                              std::move(details), false);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_community_set_name(AdminRuntime &rt,
                          const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "community", "set-name");
    return 0;
  }
  CommunitySetNameOptions opts;
  std::string err;
  if (!parse_community_set_name_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }
  return execute_community_mutation(
      rt, opts.community_id,
      {
          .action = "community.set_name",
          .method = "setCommunityName",
          .payload = payloads::build_set_community_name_payload(
              opts.community_id, opts.name),
          .details =
              {
                  {"community_id", std::to_string(opts.community_id), true},
                  {"name", opts.name, false},
              },
          .dry_run_message = std::format("Would rename community {} to '{}'",
                                         opts.community_id, opts.name),
          .success_message = std::format("Renamed community {} to '{}'",
                                         opts.community_id, opts.name),
          .error_context = "Failed to rename community",
      });
}

[[nodiscard]] std::expected<int, AdminError>
handle_community_set_photo(AdminRuntime &rt,
                           const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "community", "set-photo");
    return 0;
  }
  CommunitySetPhotoOptions opts;
  std::string err;
  if (!parse_community_set_photo_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  auto resolved_file = resolve_photo_file_for_runtime(rt, opts.photo.file_path);
  if (!resolved_file) {
    return std::unexpected(resolved_file.error());
  }
  const payloads::InputChatPhotoOptions photo_payload_opts =
      opts.photo.to_payload_options(*resolved_file);
  const std::string payload = payloads::build_set_community_photo_payload(
      opts.community_id, photo_payload_opts);

  std::vector<fmt::MutationField> details = {
      {"community_id", std::to_string(opts.community_id), true},
  };
  append_photo_source_details(opts.photo, details);

  const std::string dry_msg =
      opts.photo.clear
          ? std::format("Would remove photo for community {}",
                        opts.community_id)
          : std::format("Would set photo for community {}", opts.community_id);
  if (admin_detail::maybe_emit_dry_run(rt, "community.set_photo", dry_msg,
                                       details, payload)) {
    return 0;
  }
  if (!resolved_file->empty()) {
    if (auto valid = validate_local_photo_file(*resolved_file); !valid) {
      return std::unexpected(valid.error());
    }
  }
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  ensure_community_loaded(rt, opts.community_id);
  auto res = admin_detail::send_tdlib_admin(
      rt, "setCommunityPhoto", payload, 30.0,
      opts.photo.clear ? "Failed to remove community photo"
                       : "Failed to set community photo");
  if (!res) {
    return std::unexpected(res.error());
  }
  admin_detail::emit_mutation(
      admin_detail::runtime_options(rt), "community.set_photo",
      opts.photo.clear
          ? std::format("Removed photo for community {}", opts.community_id)
          : std::format("Updated photo for community {}", opts.community_id),
      std::move(details), false);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_community_chats(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "community", "chats");
    return 0;
  }
  CommunityChatsOptions opts;
  std::string err;
  if (!parse_community_chats_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }

  const auto render_opts =
      admin_detail::make_render_options(admin_detail::runtime_options(rt));
  if (opts.suitable) {
    auto res = admin_detail::send_tdlib_admin(
        rt, "getSuitableCommunityChats",
        payloads::build_get_suitable_community_chats_payload(), 15.0,
        "Failed to list suitable community chats");
    if (!res) {
      return std::unexpected(res.error());
    }
    const std::vector<fmt::InfoField> columns = {
        {"chat_id", "CHAT ID", "", true},
        {"title", "TITLE", "", false},
        {"type", "TYPE", "", false},
    };
    std::vector<std::vector<std::string>> rows;
    for (const auto &v : res->get_array("chat_ids")) {
      const int64_t cid = v.as_int64().value_or(0);
      if (cid == 0) {
        continue;
      }
      const auto info = fetch_chat_summary(rt, cid);
      rows.push_back({std::to_string(cid), info.title, info.type});
    }
    fmt::Formatter::print_table(columns, rows, render_opts, std::cout,
                                "No suitable community chats found.");
    return 0;
  }

  if (opts.member_id != 0) {
    ensure_community_loaded(rt, opts.community_id);
    auto res = admin_detail::send_tdlib_admin(
        rt, "getCommunityMemberChats",
        payloads::build_get_community_member_chats_payload(opts.community_id,
                                                           opts.member_id),
        15.0, "Failed to fetch community member chats");
    if (!res) {
      return std::unexpected(res.error());
    }
    const std::vector<fmt::InfoField> columns = {
        {"chat_id", "CHAT ID", "", true},
        {"role", "ROLE", "", false},
        {"title", "TITLE", "", false},
        {"type", "TYPE", "", false},
    };
    std::vector<std::vector<std::string>> rows;
    for (const auto &v : res->get_array("owned_chat_ids")) {
      if (const int64_t cid = v.as_int64().value_or(0); cid != 0) {
        const auto info = fetch_chat_summary(rt, cid);
        rows.push_back({std::to_string(cid), "owned", info.title, info.type});
      }
    }
    for (const auto &v : res->get_array("joined_chat_ids")) {
      if (const int64_t cid = v.as_int64().value_or(0); cid != 0) {
        const auto info = fetch_chat_summary(rt, cid);
        rows.push_back({std::to_string(cid), "joined", info.title, info.type});
      }
    }
    fmt::Formatter::print_table(columns, rows, render_opts, std::cout,
                                "No member chats found for this community.");
    return 0;
  }

  ensure_joined_communities_loaded(rt, opts.community_id);
  auto full = admin_detail::send_tdlib_admin(
      rt, "getCommunityFullInfo",
      payloads::build_get_community_full_info_payload(opts.community_id), 15.0,
      "Failed to fetch community chats");
  if (!full) {
    return std::unexpected(full.error());
  }
  const std::vector<fmt::InfoField> columns = {
      {"chat_id", "CHAT ID", "", true},
      {"title", "TITLE", "", false},
      {"type", "TYPE", "", false},
      {"can_view_history", "HISTORY", "", true},
      {"is_hidden", "HIDDEN", "", true},
  };
  std::vector<std::vector<std::string>> rows;
  for (const auto &ch : full->get_array("chats")) {
    const int64_t cid = ch.get_int("chat_id").value_or(0);
    if (cid == 0) {
      continue;
    }
    const auto info = fetch_chat_summary(rt, cid);
    rows.push_back({
        std::to_string(cid),
        info.title,
        info.type,
        ch.get_bool("can_view_history").value_or(false) ? "true" : "false",
        ch.get_bool("is_hidden").value_or(false) ? "true" : "false",
    });
  }
  fmt::Formatter::print_table(columns, rows, render_opts, std::cout,
                              "No chats found in this community.");
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_community_add_chat(AdminRuntime &rt,
                          const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "community", "add-chat");
    return 0;
  }
  CommunityChatLinkOptions opts;
  std::string err;
  if (!parse_community_add_chat_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }
  return execute_community_mutation(
      rt, opts.community_id,
      {
          .action = "community.add_chat",
          .method = "addCommunityChat",
          .payload = payloads::build_add_community_chat_payload(
              opts.community_id, opts.chat_id, opts.is_hidden),
          .details =
              {
                  {"community_id", std::to_string(opts.community_id), true},
                  {"chat_id", std::to_string(opts.chat_id), true},
                  {"is_hidden", opts.is_hidden ? "true" : "false", true},
              },
          .dry_run_message = std::format("Would add chat {} to community {}",
                                         opts.chat_id, opts.community_id),
          .success_message = std::format("Added chat {} to community {}",
                                         opts.chat_id, opts.community_id),
          .error_context = "Failed to add chat to community",
          .chat_id = opts.chat_id,
      });
}

[[nodiscard]] std::expected<int, AdminError>
handle_community_rm_chat(AdminRuntime &rt,
                         const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "community", "rm-chat");
    return 0;
  }
  CommunityChatLinkOptions opts;
  std::string err;
  if (!parse_community_rm_chat_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }
  return execute_community_mutation(
      rt, opts.community_id,
      {
          .action = "community.rm_chat",
          .method = "removeCommunityChat",
          .payload = payloads::build_remove_community_chat_payload(
              opts.community_id, opts.chat_id),
          .details =
              {
                  {"community_id", std::to_string(opts.community_id), true},
                  {"chat_id", std::to_string(opts.chat_id), true},
              },
          .dry_run_message =
              std::format("Would remove chat {} from community {}",
                          opts.chat_id, opts.community_id),
          .success_message = std::format("Removed chat {} from community {}",
                                         opts.chat_id, opts.community_id),
          .error_context = "Failed to remove chat from community",
          .chat_id = opts.chat_id,
      });
}

[[nodiscard]] std::expected<int, AdminError>
handle_community_requests(AdminRuntime &rt,
                          const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "community", "requests");
    return 0;
  }
  CommunityRequestsOptions opts;
  std::string err;
  if (!parse_community_requests_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  ensure_community_loaded(rt, opts.community_id);

  auto res = admin_detail::send_tdlib_admin(
      rt, "getCommunityAddChatRequests",
      payloads::build_get_community_add_chat_requests_payload(
          opts.community_id, opts.offset, opts.limit),
      15.0, "Failed to fetch community add-chat requests");
  if (!res) {
    return std::unexpected(res.error());
  }

  const std::string next_offset = res->get_string("next_offset").value_or("");
  const std::vector<fmt::InfoField> columns = {
      {"chat_id", "CHAT ID", "", true},
      {"sender_user_id", "SENDER USER ID", "", true},
      {"is_hidden", "HIDDEN", "", true},
      {"date", "DATE", "", false},
      {"next_offset", "NEXT OFFSET", "", false},
  };
  std::vector<std::vector<std::string>> rows;
  for (const auto &r : res->get_array("requests")) {
    const int64_t dt = r.get_int("date").value_or(0);
    rows.push_back({
        std::to_string(r.get_int("chat_id").value_or(0)),
        std::to_string(r.get_int("sender_user_id").value_or(0)),
        r.get_bool("is_hidden").value_or(false) ? "true" : "false",
        dt > 0 ? fmt::format_iso8601(dt) : "-",
        next_offset,
    });
  }
  fmt::Formatter::print_table(
      columns, rows,
      admin_detail::make_render_options(admin_detail::runtime_options(rt)),
      std::cout, "No pending community add-chat requests.");
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_community_process(AdminRuntime &rt, const std::vector<std::string> &args,
                         bool approve) {
  const std::string_view sub = approve ? "approve" : "deny";
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "community", sub);
    return 0;
  }
  CommunityProcessRequestOptions opts;
  std::string err;
  if (!parse_community_process_args(args, opts, approve, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  std::vector<fmt::MutationField> details = {
      {"community_id", std::to_string(opts.community_id), true},
      {"all", opts.all ? "true" : "false", true},
      {"approve", approve ? "true" : "false", true},
  };
  if (!opts.all) {
    details.push_back({"chat_id", std::to_string(opts.chat_id), true});
  }

  return execute_community_mutation(
      rt, opts.community_id,
      {
          .action = approve ? "community.approve" : "community.deny",
          .method = opts.all ? "processCommunityAddChatRequests"
                             : "processCommunityAddChatRequest",
          .payload =
              opts.all
                  ? payloads::build_process_community_add_chat_requests_payload(
                        opts.community_id, approve)
                  : payloads::build_process_community_add_chat_request_payload(
                        opts.community_id, opts.chat_id, approve),
          .details = std::move(details),
          .dry_run_message =
              opts.all
                  ? std::format("Would {} all add-chat requests for community "
                                "{}",
                                sub, opts.community_id)
                  : std::format("Would {} add-chat request for chat {} in "
                                "community {}",
                                sub, opts.chat_id, opts.community_id),
          .success_message =
              opts.all
                  ? std::format("{}d all add-chat requests for community {}",
                                approve ? "Approve" : "Denie",
                                opts.community_id)
                  : std::format("{}d add-chat request for chat {} in community "
                                "{}",
                                approve ? "Approve" : "Denie", opts.chat_id,
                                opts.community_id),
          .error_context = approve
                               ? "Failed to approve community add-chat request"
                               : "Failed to deny community add-chat request",
          .chat_id = opts.all ? 0 : opts.chat_id,
      });
}

[[nodiscard]] std::expected<int, AdminError>
handle_community_delete(AdminRuntime &rt,
                        const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "community", "delete");
    return 0;
  }
  auto cid_res = parse_single_community_id(
      args, "Usage: grm community delete <community_id>");
  if (!cid_res) {
    return std::unexpected(cid_res.error());
  }
  const int64_t cid = *cid_res;
  return execute_community_mutation(
      rt, cid,
      {
          .action = "community.delete",
          .method = "deleteCommunity",
          .payload = payloads::build_delete_community_payload(cid),
          .details = {{"community_id", std::to_string(cid), true}},
          .dry_run_message = std::format("Would delete community {}", cid),
          .success_message = std::format("Deleted community {}", cid),
          .error_context = "Failed to delete community",
      });
}

} // namespace

CommandSpec get_community_spec() {
  return CommandSpec{
      "community",
      "Manage Telegram Communities, member chats, and add-chat requests",
      {
          SubcommandSpec{
              "ls",
              "[-h|--help]",
              "List joined Telegram Communities",
              {OptionSpec{"-h", "--help", "", "Show community ls help", {}}},
          },
          SubcommandSpec{
              "info",
              "<community_id>",
              "Display detailed Telegram Community metadata and member chats",
              {OptionSpec{"-h", "--help", "", "Show community info help", {}}},
          },
          SubcommandSpec{
              "create",
              "[--chat <chat_id>] [--hidden] \"<name>\" [<chat_id>]",
              "Create a new Telegram Community",
              {
                  OptionSpec{
                      "",
                      "--chat",
                      "<chat_id>",
                      "Initial channel or supergroup chat ID to attach",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--hidden",
                      "",
                      "Mark the initial attached chat as hidden in the "
                      "community",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show community create help",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "set-name",
              "<community_id> \"<name>\"",
              "Rename an existing Telegram Community",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show community set-name help",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "set-photo",
              "[--animation|--static] [--timestamp <sec>] "
              "[--custom-emoji-id <id>] [--sticker <set_id:sticker_id>] "
              "[--bg-color <hex>] [--clear|--delete] <community_id> [<file>]",
              "Set or clear a Telegram Community logo photo",
              {
                  OptionSpec{
                      "",
                      "--animation",
                      "",
                      "Treat file as square MP4 photo animation",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--static",
                      "",
                      "Treat file as static JPEG photo",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--timestamp",
                      "<sec>",
                      "Main frame timestamp in seconds for animation",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--custom-emoji-id",
                      "<id>",
                      "Create logo from custom emoji ID",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--sticker",
                      "<set:id>",
                      "Create logo from sticker_set_id:sticker_id",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--bg-color",
                      "<hex>",
                      "RGB hex background color for sticker logo (e.g. "
                      "#1E88E5)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--clear",
                      "",
                      "Remove the community logo photo",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--delete",
                      "",
                      "Alias for --clear",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show community set-photo help",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "chats",
              "[--suitable] [--member <user_id|chat_id>] [<community_id>]",
              "List member chats in a community or suitable chats to add",
              {
                  OptionSpec{
                      "",
                      "--suitable",
                      "",
                      "List chats eligible to be added to a community",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--member",
                      "<id>",
                      "List owned and joined community chats for a member ID",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show community chats help",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "add-chat",
              "[--hidden] <community_id> <chat_id>",
              "Add a channel or supergroup to a Telegram Community",
              {
                  OptionSpec{
                      "",
                      "--hidden",
                      "",
                      "Hide the chat from non-admin community members",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show community add-chat help",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "rm-chat",
              "<community_id> <chat_id>",
              "Remove a chat from a Telegram Community",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show community rm-chat help",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "requests",
              "[--offset <token>] [-n|--limit <N>] <community_id>",
              "List pending add-chat requests for a Telegram Community",
              {
                  OptionSpec{
                      "",
                      "--offset",
                      "<token>",
                      "Pagination offset token from previous page",
                      {},
                  },
                  OptionSpec{
                      "-n",
                      "--limit",
                      "<N>",
                      "Maximum requests to return (1..100, default: 50)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show community requests help",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "approve",
              "[--all] <community_id> [<chat_id>]",
              "Approve one or all pending community add-chat requests",
              {
                  OptionSpec{
                      "",
                      "--all",
                      "",
                      "Approve all pending add-chat requests in the community",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show community approve help",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "deny",
              "[--all] <community_id> [<chat_id>]",
              "Deny one or all pending community add-chat requests",
              {
                  OptionSpec{
                      "",
                      "--all",
                      "",
                      "Deny all pending add-chat requests in the community",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show community deny help",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "delete",
              "<community_id>",
              "Delete a Telegram Community",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show community delete help",
                      {},
                  },
              },
          },
      },
      {},
  };
}

bool parse_community_create_args(const std::vector<std::string> &args,
                                 CommunityCreateOptions &opts,
                                 std::string &err) {
  opts = CommunityCreateOptions{};
  bool has_flag_chat = false;
  bool end_of_options = false;
  std::vector<std::string> pos;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && (arg == "--chat" || arg.starts_with("--chat="))) {
      auto raw = admin_detail::extract_flag_value(args, i, "--chat");
      if (!raw) {
        err = raw.error();
        return false;
      }
      auto cid = admin_detail::parse_nonzero_id(*raw, "chat ID");
      if (!cid) {
        err = cid.error();
        return false;
      }
      opts.chat_id = *cid;
      has_flag_chat = true;
      continue;
    }
    if (!end_of_options && arg == "--hidden") {
      opts.is_chat_hidden = true;
      continue;
    }
    if (!end_of_options && admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    }
    pos.push_back(arg);
  }

  if (pos.empty()) {
    err = "Usage: grm community create [--chat <chat_id>] [--hidden] "
          "\"<name>\" [<chat_id>]";
    return false;
  }
  if (pos.size() > 2) {
    err = "Unexpected extra argument: " + pos[2];
    return false;
  }
  opts.name = pos[0];
  if (opts.name.empty()) {
    err = "Community name cannot be empty";
    return false;
  }
  if (pos.size() == 2) {
    if (has_flag_chat) {
      err = "Cannot specify both --chat and positional <chat_id>";
      return false;
    }
    auto cid = admin_detail::parse_nonzero_id(pos[1], "chat ID");
    if (!cid) {
      err = cid.error();
      return false;
    }
    opts.chat_id = *cid;
  }
  if (opts.is_chat_hidden && opts.chat_id == 0) {
    err = "--hidden requires an initial --chat <chat_id> or <chat_id>";
    return false;
  }
  return true;
}

bool parse_community_set_name_args(const std::vector<std::string> &args,
                                   CommunitySetNameOptions &opts,
                                   std::string &err) {
  opts = CommunitySetNameOptions{};
  bool end_of_options = false;
  std::vector<std::string> pos;
  for (const auto &arg : args) {
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    }
    pos.push_back(arg);
  }
  if (pos.size() != 2) {
    err = "Usage: grm community set-name <community_id> \"<name>\"";
    return false;
  }
  auto cid = admin_detail::parse_nonzero_id(pos[0], "community ID");
  if (!cid) {
    err = cid.error();
    return false;
  }
  if (pos[1].empty()) {
    err = "Community name cannot be empty";
    return false;
  }
  opts.community_id = *cid;
  opts.name = pos[1];
  return true;
}

bool parse_community_set_photo_args(const std::vector<std::string> &args,
                                    CommunitySetPhotoOptions &opts,
                                    std::string &err) {
  opts = CommunitySetPhotoOptions{};
  bool end_of_options = false;
  std::vector<std::string> pos;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options) {
      bool handled = false;
      if (!parse_photo_source_flag(args, i, opts.photo, handled, err)) {
        return false;
      }
      if (handled) {
        continue;
      }
      if (admin_detail::is_flag_token(arg)) {
        err = "Unknown option: " + arg;
        return false;
      }
    }
    pos.push_back(arg);
  }

  if (pos.empty()) {
    err = "Usage: grm community set-photo [--animation|--static] "
          "[--timestamp <sec>] [--custom-emoji-id <id>] "
          "[--sticker <set:id>] [--bg-color <hex>] [--clear|--delete] "
          "<community_id> [<file>]";
    return false;
  }
  auto cid = admin_detail::parse_nonzero_id(pos[0], "community ID");
  if (!cid) {
    err = cid.error();
    return false;
  }
  opts.community_id = *cid;
  if (has_non_file_photo_source(opts.photo)) {
    if (pos.size() > 1) {
      err = "Unexpected extra argument: " + pos[1];
      return false;
    }
  } else {
    if (pos.size() < 2) {
      err = "Missing photo file path (or specify --custom-emoji-id, --sticker, "
            "or --clear)";
      return false;
    }
    if (pos.size() > 2) {
      err = "Unexpected extra argument: " + pos[2];
      return false;
    }
    opts.photo.file_path = pos[1];
  }
  if (!finalize_photo_source_options(opts.photo, err)) {
    return false;
  }
  if (opts.photo.kind == payloads::ChatPhotoKind::Previous) {
    err = "--previous is not supported for community photos";
    return false;
  }
  return true;
}

bool parse_community_chats_args(const std::vector<std::string> &args,
                                CommunityChatsOptions &opts, std::string &err) {
  opts = CommunityChatsOptions{};
  bool end_of_options = false;
  std::vector<std::string> pos;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && arg == "--suitable") {
      opts.suitable = true;
      continue;
    }
    if (!end_of_options &&
        (arg == "--member" || arg.starts_with("--member="))) {
      auto raw = admin_detail::extract_flag_value(args, i, "--member");
      if (!raw) {
        err = raw.error();
        return false;
      }
      auto mid = admin_detail::parse_nonzero_id(*raw, "member ID");
      if (!mid) {
        err = mid.error();
        return false;
      }
      opts.member_id = *mid;
      continue;
    }
    if (!end_of_options && admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    }
    pos.push_back(arg);
  }

  if (opts.suitable) {
    if (opts.member_id != 0) {
      err = "Cannot combine --suitable and --member";
      return false;
    }
    if (!pos.empty()) {
      err = "Unexpected community ID with --suitable";
      return false;
    }
    return true;
  }
  if (pos.size() != 1) {
    err = "Usage: grm community chats [--suitable] "
          "[--member <user_id|chat_id>] [<community_id>]";
    return false;
  }
  auto cid = admin_detail::parse_nonzero_id(pos[0], "community ID");
  if (!cid) {
    err = cid.error();
    return false;
  }
  opts.community_id = *cid;
  return true;
}

bool parse_community_add_chat_args(const std::vector<std::string> &args,
                                   CommunityChatLinkOptions &opts,
                                   std::string &err) {
  opts = CommunityChatLinkOptions{};
  bool end_of_options = false;
  std::vector<std::string> pos;
  for (const auto &arg : args) {
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && arg == "--hidden") {
      opts.is_hidden = true;
      continue;
    }
    if (!end_of_options && admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    }
    pos.push_back(arg);
  }
  if (pos.size() != 2) {
    err = "Usage: grm community add-chat [--hidden] <community_id> <chat_id>";
    return false;
  }
  auto comm = admin_detail::parse_nonzero_id(pos[0], "community ID");
  if (!comm) {
    err = comm.error();
    return false;
  }
  auto chat = admin_detail::parse_nonzero_id(pos[1], "chat ID");
  if (!chat) {
    err = chat.error();
    return false;
  }
  opts.community_id = *comm;
  opts.chat_id = *chat;
  return true;
}

bool parse_community_rm_chat_args(const std::vector<std::string> &args,
                                  CommunityChatLinkOptions &opts,
                                  std::string &err) {
  opts = CommunityChatLinkOptions{};
  bool end_of_options = false;
  std::vector<std::string> pos;
  for (const auto &arg : args) {
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    }
    pos.push_back(arg);
  }
  if (pos.size() != 2) {
    err = "Usage: grm community rm-chat <community_id> <chat_id>";
    return false;
  }
  auto comm = admin_detail::parse_nonzero_id(pos[0], "community ID");
  if (!comm) {
    err = comm.error();
    return false;
  }
  auto chat = admin_detail::parse_nonzero_id(pos[1], "chat ID");
  if (!chat) {
    err = chat.error();
    return false;
  }
  opts.community_id = *comm;
  opts.chat_id = *chat;
  return true;
}

bool parse_community_requests_args(const std::vector<std::string> &args,
                                   CommunityRequestsOptions &opts,
                                   std::string &err) {
  opts = CommunityRequestsOptions{};
  bool end_of_options = false;
  std::vector<std::string> pos;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options &&
        (arg == "--offset" || arg.starts_with("--offset="))) {
      auto raw = admin_detail::extract_flag_value(args, i, "--offset");
      if (!raw) {
        err = raw.error();
        return false;
      }
      opts.offset = *raw;
      continue;
    }
    if (!end_of_options &&
        (arg == "-n" || arg == "--limit" || arg.starts_with("--limit="))) {
      const std::string_view flag = (arg == "-n") ? "-n" : "--limit";
      auto lim = admin_detail::parse_flag_int32(
          args, i, flag, {.min = 1, .max = 100},
          "Invalid --limit: must be between 1 and 100");
      if (!lim) {
        err = lim.error();
        return false;
      }
      opts.limit = *lim;
      continue;
    }
    if (!end_of_options && admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    }
    pos.push_back(arg);
  }

  if (pos.size() != 1) {
    err = "Usage: grm community requests [--offset <token>] [-n|--limit <N>] "
          "<community_id>";
    return false;
  }
  auto cid = admin_detail::parse_nonzero_id(pos[0], "community ID");
  if (!cid) {
    err = cid.error();
    return false;
  }
  opts.community_id = *cid;
  return true;
}

bool parse_community_process_args(const std::vector<std::string> &args,
                                  CommunityProcessRequestOptions &opts,
                                  bool approve, std::string &err) {
  opts = CommunityProcessRequestOptions{};
  bool end_of_options = false;
  std::vector<std::string> pos;
  const std::string_view sub = approve ? "approve" : "deny";

  for (const auto &arg : args) {
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && arg == "--all") {
      opts.all = true;
      continue;
    }
    if (!end_of_options && admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    }
    pos.push_back(arg);
  }

  if (pos.empty()) {
    err = std::format("Usage: grm community {} [--all] <community_id> "
                      "[<chat_id>]",
                      sub);
    return false;
  }
  auto comm = admin_detail::parse_nonzero_id(pos[0], "community ID");
  if (!comm) {
    err = comm.error();
    return false;
  }
  opts.community_id = *comm;

  if (opts.all) {
    if (pos.size() > 1) {
      err = "Cannot specify both --all and <chat_id>";
      return false;
    }
    return true;
  }
  if (pos.size() != 2) {
    err = std::format("Usage: grm community {} [--all] <community_id> "
                      "[<chat_id>]",
                      sub);
    return false;
  }
  auto chat = admin_detail::parse_nonzero_id(pos[1], "chat ID");
  if (!chat) {
    err = chat.error();
    return false;
  }
  opts.chat_id = *chat;
  return true;
}

std::expected<int, AdminError>
cmd_community(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (args.empty() || args[0] == "-h" || args[0] == "--help") {
    admin_detail::invoke_help(rt, "community");
    return 0;
  }

  const std::string &sub = args[0];
  const std::vector<std::string> sub_args(args.begin() + 1, args.end());

  if (sub == "ls" || sub == "list") {
    return handle_community_ls(rt, sub_args);
  }
  if (sub == "info") {
    return handle_community_info(rt, sub_args);
  }
  if (sub == "create") {
    return handle_community_create(rt, sub_args);
  }
  if (sub == "set-name") {
    return handle_community_set_name(rt, sub_args);
  }
  if (sub == "set-photo") {
    return handle_community_set_photo(rt, sub_args);
  }
  if (sub == "chats") {
    return handle_community_chats(rt, sub_args);
  }
  if (sub == "add-chat") {
    return handle_community_add_chat(rt, sub_args);
  }
  if (sub == "rm-chat") {
    return handle_community_rm_chat(rt, sub_args);
  }
  if (sub == "requests") {
    return handle_community_requests(rt, sub_args);
  }
  if (sub == "approve") {
    return handle_community_process(rt, sub_args, true);
  }
  if (sub == "deny") {
    return handle_community_process(rt, sub_args, false);
  }
  if (sub == "delete") {
    return handle_community_delete(rt, sub_args);
  }

  admin_detail::invoke_help(rt, "community");
  return std::unexpected(AdminError{
      .code = ExitCode::Usage,
      .message = "Unknown community subcommand: " + sub,
  });
}

} // namespace grm
