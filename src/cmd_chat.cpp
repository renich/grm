#include "grm/cmd_chat.hpp"
#include "grm/app.hpp"
#include "grm/cmd_photo.hpp"
#include "grm/cmd_status.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/list_options.hpp"
#include "grm/payloads.hpp"
#include "grm/string_utils.hpp"
#include <algorithm>
#include <format>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace grm {

namespace {

[[nodiscard]] fmt::RenderOptions make_render_options(const CliOptions &opts) {
  return fmt::RenderOptions{
      .format = opts.format,
      .color_mode = opts.color_mode,
      .verbose = (opts.verbosity >= log::VerbosityLevel::Verbose),
      .pretty = opts.pretty,
      .fields = opts.fields,
  };
}

struct ParsedChatLsArgs {
  int32_t folder_id{-1};
  bool has_folder{false};
  bool archived{false};
  ListOptions list_opts;
};

struct ParsedChatCreateArgs {
  std::string kind;
  std::string title;
  std::string public_username;
  std::string description;
  bool is_private{false};
  bool is_public{false};
  bool is_forum{false};
};

[[nodiscard]] std::expected<ParsedChatLsArgs, std::string>
parse_chat_ls_args(const std::vector<std::string> &args) {
  ParsedChatLsArgs parsed;
  std::vector<std::string> filtered_args;
  filtered_args.reserve(args.size());

  bool end_of_options = false;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      filtered_args.push_back(args[i]);
      continue;
    }
    if (!end_of_options &&
        (arg == "-f" || arg == "--filter" || arg == "-n" || arg == "--limit" ||
         arg == "-t" || arg == "--topic" || arg == "-S" || arg == "--since" ||
         arg == "--until" || arg == "--sender" || arg == "--sort")) {
      filtered_args.push_back(args[i]);
      if (i + 1 < args.size()) {
        filtered_args.push_back(args[++i]);
      }
      continue;
    }
    if (!end_of_options && arg == "--archived") {
      parsed.archived = true;
      continue;
    }
    if (!end_of_options && (arg == "-F" || arg == "--folder")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto fid = parse_int32(args[++i]);
      if (!fid || *fid <= 0) {
        return std::unexpected("Invalid folder ID: " + args[i]);
      }
      parsed.folder_id = *fid;
      parsed.has_folder = true;
      continue;
    }
    if (!end_of_options &&
        (arg.starts_with("--folder=") || arg.starts_with("-F="))) {
      const std::string_view val =
          arg.starts_with("--folder=") ? arg.substr(9) : arg.substr(3);
      auto fid = parse_int32(val);
      if (!fid || *fid <= 0) {
        return std::unexpected("Invalid folder ID: " + std::string(val));
      }
      parsed.folder_id = *fid;
      parsed.has_folder = true;
      continue;
    }
    filtered_args.push_back(args[i]);
  }

  if (parsed.archived && parsed.has_folder) {
    return std::unexpected("Cannot specify both --archived and --folder");
  }

  std::vector<std::string> positionals;
  auto opts_res = ListOptions::parse(filtered_args, positionals);
  if (!opts_res) {
    return std::unexpected(opts_res.error());
  }
  if (opts_res->limit <= 0) {
    return std::unexpected("Invalid limit: must be greater than 0");
  }
  parsed.list_opts = std::move(*opts_res);
  return parsed;
}

[[nodiscard]] std::expected<ParsedChatCreateArgs, std::string>
parse_chat_create_args(const std::vector<std::string> &args) {
  ParsedChatCreateArgs parsed;
  bool end_of_options = false;
  std::vector<std::string> positionals;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && arg == "--private") {
      parsed.is_private = true;
    } else if (!end_of_options && arg == "--public") {
      parsed.is_public = true;
      if (i + 1 >= args.size() || args[i + 1].starts_with('-')) {
        return std::unexpected("Missing username value for --public");
      }
      parsed.public_username = args[++i];
    } else if (!end_of_options && arg.starts_with("--public=")) {
      parsed.is_public = true;
      parsed.public_username = arg.substr(9);
    } else if (!end_of_options && arg == "--forum") {
      parsed.is_forum = true;
    } else if (!end_of_options && (arg == "--description" || arg == "-d")) {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + arg);
      }
      parsed.description = args[++i];
    } else if (!end_of_options && arg.starts_with("--description=")) {
      parsed.description = arg.substr(14);
    } else if (!end_of_options && arg.starts_with('-')) {
      return std::unexpected("Unknown option: " + arg);
    } else {
      positionals.push_back(arg);
    }
  }

  if (parsed.is_private && parsed.is_public) {
    return std::unexpected("Cannot specify both --private and --public");
  }
  if (parsed.is_public) {
    if (parsed.public_username.starts_with('@')) {
      parsed.public_username.erase(0, 1);
    }
    if (parsed.public_username.empty()) {
      return std::unexpected("Public username cannot be empty");
    }
  }
  if (positionals.size() < 2) {
    return std::unexpected("Usage: grm chat create <group|channel> "
                           "[--private|--public <username>] "
                           "[--forum] [--description <text>] \"<title>\"");
  }
  if (positionals.size() > 2) {
    return std::unexpected("Unexpected extra argument: " + positionals[2]);
  }

  parsed.kind = positionals[0];
  parsed.title = positionals[1];
  if (parsed.kind != "group" && parsed.kind != "channel") {
    return std::unexpected("Invalid chat kind '" + parsed.kind +
                           "': expected 'group' or 'channel'");
  }
  if (parsed.title.empty()) {
    return std::unexpected("Chat title cannot be empty");
  }
  if (parsed.is_forum && parsed.kind == "channel") {
    return std::unexpected(
        "Channels cannot be forums; omit --forum or use 'group --forum'");
  }
  return parsed;
}

[[nodiscard]] std::expected<int64_t, std::string>
parse_single_chat_id(const std::vector<std::string> &args,
                     std::string_view usage) {
  if (args.empty()) {
    return std::unexpected(std::string(usage));
  }
  if (args.size() > 1) {
    if (args[1].starts_with('-')) {
      return std::unexpected("Unknown option: " + args[1]);
    }
    return std::unexpected("Unexpected extra argument: " + args[1]);
  }
  if (args[0].starts_with('-') && !parse_int64(args[0]).has_value()) {
    return std::unexpected("Unknown option: " + args[0]);
  }
  return parse_int64(args[0]);
}

[[nodiscard]] std::expected<int32_t, std::string>
parse_mute_duration(std::string_view val) {
  if (val == "forever") {
    return std::numeric_limits<int32_t>::max();
  }
  auto parsed = parse_duration_string(val);
  if (!parsed) {
    return std::unexpected(parsed.error());
  }
  if (*parsed <= 0) {
    return std::unexpected(
        "Mute duration must be greater than 0 (use 'chat unmute' to unmute)");
  }
  return *parsed;
}

[[nodiscard]] std::string
build_chat_list_object(const ParsedChatLsArgs &parsed) {
  if (parsed.has_folder) {
    return std::format(R"({{"@type": "chatListFolder", "chat_folder_id": {}}})",
                       parsed.folder_id);
  }
  if (parsed.archived) {
    return R"({"@type": "chatListArchive"})";
  }
  return R"({"@type": "chatListMain"})";
}

[[nodiscard]] std::expected<std::vector<int64_t>, std::string>
fetch_chat_ids_for_list(TdClient &client, const ParsedChatLsArgs &parsed) {
  const auto &opts = parsed.list_opts;
  std::string chat_query;
  if (!parsed.has_folder && !parsed.archived && opts.has_filter &&
      opts.filter_patterns.size() == 1) {
    chat_query = opts.filter_patterns[0];
  }

  std::vector<int64_t> target_chat_ids;
  if (!chat_query.empty()) {
    const std::string search_req = std::format(
        R"({{"query": "{}", "limit": 100}})", escape_json_string(chat_query));
    if (auto search_res = client.send_request("searchChats", search_req, 5.0)) {
      for (const auto &val : search_res->get_array("chat_ids")) {
        if (auto cid = val.as_int64()) {
          target_chat_ids.push_back(*cid);
        }
      }
    }
  }

  if (target_chat_ids.empty()) {
    const std::string chat_list_json = build_chat_list_object(parsed);
    const std::string list_req =
        std::format(R"({{"chat_list": {}, "limit": 100}})", chat_list_json);
    if (auto load_res = client.send_request("loadChats", list_req, 5.0);
        !load_res) {
      grm::log::debug("loadChats: " + load_res.error());
    }

    auto chats_res = client.send_request("getChats", list_req, 10.0);
    if (!chats_res) {
      return std::unexpected("Failed to get chats: " + chats_res.error());
    }
    for (const auto &id_val : chats_res->get_array("chat_ids")) {
      if (auto cid = id_val.as_int64()) {
        target_chat_ids.push_back(*cid);
      }
    }
  }

  return target_chat_ids;
}

[[nodiscard]] std::vector<fmt::ChatItem>
collect_chat_items(TdClient &client, const std::vector<int64_t> &chat_ids,
                   const ListOptions &opts) {
  std::vector<fmt::ChatItem> items;
  items.reserve(chat_ids.size());

  const bool defer_limit = opts.sort_explicit || opts.reverse_order;
  for (const int64_t cid : chat_ids) {
    if (!defer_limit && items.size() >= static_cast<size_t>(opts.limit)) {
      break;
    }
    const std::string chat_req = std::format(R"({{"chat_id": {}}})", cid);
    auto chat_info = client.send_request("getChat", chat_req, 3.0);
    if (!chat_info) {
      continue;
    }

    const std::string title =
        chat_info->get_string("title").value_or("Private");
    std::string type_name = "Chat";
    if (auto type_obj = chat_info->get_object("type")) {
      type_name = type_obj->get_type().value_or("Chat");
    }
    const auto unread =
        static_cast<int32_t>(chat_info->get_int("unread_count").value_or(0));
    const bool marked_unread =
        chat_info->get_bool("is_marked_as_unread").value_or(false);
    int64_t last_date = 0;
    if (auto last_msg = chat_info->get_object("last_message")) {
      last_date = last_msg->get_int("date").value_or(0);
    }

    if (opts.unread_only && unread <= 0 && !marked_unread) {
      continue;
    }
    if (!opts.matches_time_range(last_date)) {
      continue;
    }
    if (!opts.matches_filter_multi({title, type_name, std::to_string(cid)})) {
      continue;
    }

    items.push_back(fmt::ChatItem{
        .id = cid,
        .type = type_name,
        .title = title,
        .unread_count = unread,
        .last_message_date = last_date,
    });
  }
  return items;
}

void sort_and_limit_chats(std::vector<fmt::ChatItem> &items,
                          const ListOptions &opts) {
  if (opts.sort_explicit) {
    std::ranges::stable_sort(
        items, [&](const fmt::ChatItem &a, const fmt::ChatItem &b) {
          if (opts.sort_order == SortOrder::Asc) {
            return a.last_message_date < b.last_message_date;
          }
          return a.last_message_date > b.last_message_date;
        });
  } else if (opts.reverse_order) {
    std::ranges::reverse(items);
  }

  if (items.size() > static_cast<size_t>(opts.limit)) {
    items.resize(static_cast<size_t>(opts.limit));
  }
}

[[nodiscard]] std::expected<void, std::string>
create_chat_and_assign_username(TdClient &client,
                                const ParsedChatCreateArgs &parsed,
                                std::vector<fmt::MutationField> &details) {
  std::string method = "createNewBasicGroupChat";
  std::string payload;
  if (parsed.kind == "channel") {
    method = "createNewSupergroupChat";
    payload = payloads::build_create_channel_payload(parsed.title,
                                                     parsed.description);
  } else if (parsed.is_forum || parsed.is_public ||
             !parsed.description.empty()) {
    method = "createNewSupergroupChat";
    payload = payloads::build_create_supergroup_payload({
        .title = parsed.title,
        .is_forum = parsed.is_forum,
        .is_channel = false,
        .description = parsed.description,
    });
  } else {
    payload = payloads::build_create_group_payload(parsed.title);
  }

  auto res = client.send_request(method, payload, 10.0);
  if (!res) {
    return std::unexpected("Failed to create " + parsed.kind + ": " +
                           res.error());
  }

  const int64_t chat_id = res->get_int("id").value_or(0);
  if (chat_id != 0) {
    details.insert(details.begin(), {"chat_id", std::to_string(chat_id), true});
  }

  if (!parsed.is_public) {
    return {};
  }

  int64_t supergroup_id = 0;
  if (auto type_obj = res->get_object("type")) {
    supergroup_id = type_obj->get_int("supergroup_id").value_or(0);
  }
  if (supergroup_id <= 0) {
    return std::unexpected(
        "Created chat does not expose a supergroup_id for --public");
  }
  const std::string uname_payload =
      payloads::build_set_supergroup_username_payload(supergroup_id,
                                                      parsed.public_username);
  auto uname_res =
      client.send_request("setSupergroupUsername", uname_payload, 10.0);
  if (!uname_res) {
    return std::unexpected("Chat created but failed to assign username @" +
                           parsed.public_username + ": " + uname_res.error());
  }
  return {};
}

struct ChatGroupRefs {
  int64_t basic_group_id{0};
  int64_t supergroup_id{0};
};

struct GroupFullDetails {
  std::string description;
  std::string invite_link;
  int64_t member_count{0};
  bool has_member_count{false};
  int64_t slow_mode_delay{0};
  int64_t linked_chat_id{0};
  int64_t community_id{0};
  std::string primary_username;
  std::vector<std::string> active_usernames;
  bool has_photo{false};
  std::string photo_id;
  int32_t photo_file_id{0};
};

[[nodiscard]] std::string
format_json_string_array(const std::vector<std::string> &items) {
  std::string out = "[";
  for (size_t i = 0; i < items.size(); ++i) {
    if (i > 0) {
      out += ',';
    }
    out += '"';
    out += escape_json_string(items[i]);
    out += '"';
  }
  out += ']';
  return out;
}

[[nodiscard]] std::string extract_json_id_string(const JsonValue &obj) {
  if (auto s = obj.get_string("id"); s && !s->empty()) {
    return *s;
  }
  if (auto n = obj.get_int("id"); n && *n != 0) {
    return std::to_string(*n);
  }
  return {};
}

void extract_chat_photo_metadata(const JsonValue &chat_res,
                                 const std::optional<JsonValue> &full_photo,
                                 GroupFullDetails &out) {
  const auto chat_photo = chat_res.get_object("photo");
  out.has_photo = chat_photo.has_value() || full_photo.has_value();
  if (full_photo) {
    out.photo_id = extract_json_id_string(*full_photo);
    int64_t best_area = -1;
    for (const auto &sz : full_photo->get_array("sizes")) {
      const auto file_obj = sz.get_object("photo");
      const int32_t fid =
          file_obj ? static_cast<int32_t>(file_obj->get_int("id").value_or(0))
                   : 0;
      if (fid <= 0) {
        continue;
      }
      const int64_t w = sz.get_int("width").value_or(0);
      const int64_t h = sz.get_int("height").value_or(0);
      const int64_t area = w * h;
      if (area >= best_area) {
        best_area = area;
        out.photo_file_id = fid;
      }
    }
  }
  if (out.photo_file_id <= 0 && chat_photo) {
    if (const auto big = chat_photo->get_object("big")) {
      out.photo_file_id = static_cast<int32_t>(big->get_int("id").value_or(0));
    }
    if (out.photo_file_id <= 0) {
      if (const auto small = chat_photo->get_object("small")) {
        out.photo_file_id =
            static_cast<int32_t>(small->get_int("id").value_or(0));
      }
    }
  }
}

void extract_supergroup_usernames(const JsonValue &sg_res,
                                  GroupFullDetails &out) {
  const auto unames = sg_res.get_object("usernames");
  if (!unames) {
    return;
  }
  for (const auto &entry : unames->get_array("active_usernames")) {
    if (auto u = entry.as_string(); u && !u->empty()) {
      out.active_usernames.push_back(std::move(*u));
    }
  }
  const std::string editable =
      unames->get_string("editable_username").value_or("");
  if (!out.active_usernames.empty()) {
    out.primary_username = out.active_usernames.front();
  } else if (!editable.empty()) {
    out.primary_username = editable;
  }
}

[[nodiscard]] std::optional<JsonValue>
try_send_info_rpc(const AdminRuntime &rt, const std::string &method,
                  std::string_view payload) {
  auto res = admin_detail::send_tdlib_raw(rt, method, payload, 5.0);
  if (!res || res->get_type().value_or("") == "error") {
    return std::nullopt;
  }
  return std::move(*res);
}

[[nodiscard]] GroupFullDetails
fetch_group_full_details(const AdminRuntime &rt, const ChatGroupRefs &refs,
                         const JsonValue &chat_res) {
  GroupFullDetails out;
  std::optional<JsonValue> full_photo;
  if (refs.basic_group_id > 0) {
    if (auto full =
            try_send_info_rpc(rt, "getBasicGroupFullInfo",
                              payloads::build_get_basic_group_full_info_payload(
                                  refs.basic_group_id))) {
      out.description = full->get_string("description").value_or("");
      out.member_count =
          static_cast<int64_t>(full->get_array("members").size());
      out.has_member_count = true;
      full_photo = full->get_object("photo");
      if (auto link_obj = full->get_object("invite_link")) {
        out.invite_link = link_obj->get_string("invite_link").value_or("");
      }
    }
  } else if (refs.supergroup_id > 0) {
    if (auto full =
            try_send_info_rpc(rt, "getSupergroupFullInfo",
                              payloads::build_get_supergroup_full_info_payload(
                                  refs.supergroup_id))) {
      out.description = full->get_string("description").value_or("");
      out.member_count = full->get_int("member_count").value_or(0);
      out.has_member_count = true;
      out.slow_mode_delay = full->get_int("slow_mode_delay").value_or(0);
      out.linked_chat_id = full->get_int("linked_chat_id").value_or(0);
      out.community_id = full->get_int("community_id").value_or(0);
      full_photo = full->get_object("photo");
      if (auto link_obj = full->get_object("invite_link")) {
        out.invite_link = link_obj->get_string("invite_link").value_or("");
      }
    }
    if (auto sg = try_send_info_rpc(
            rt, "getSupergroup",
            payloads::build_get_supergroup_payload(refs.supergroup_id))) {
      extract_supergroup_usernames(*sg, out);
    }
  }
  extract_chat_photo_metadata(chat_res, full_photo, out);
  return out;
}

[[nodiscard]] std::vector<fmt::InfoField>
build_chat_info_fields(int64_t chat_id, const JsonValue &chat_res,
                       std::string_view type_name, bool is_channel,
                       const GroupFullDetails &full) {
  std::vector<fmt::InfoField> fields = {
      {"id", "ID", std::to_string(chat_id), true},
      {"title", "Title", chat_res.get_string("title").value_or(""), false},
      {"type", "Type", std::string(type_name), false},
      {"is_channel", "Is Channel", is_channel ? "true" : "false", true},
      {
          "unread_count",
          "Unread Count",
          std::to_string(chat_res.get_int("unread_count").value_or(0)),
          true,
      },
      {
          "is_marked_as_unread",
          "Marked Unread",
          chat_res.get_bool("is_marked_as_unread").value_or(false) ? "true"
                                                                   : "false",
          true,
      },
      {
          "view_as_topics",
          "Forum / View as Topics",
          chat_res.get_bool("view_as_topics").value_or(false) ? "true"
                                                              : "false",
          true,
      },
      {
          "has_protected_content",
          "Protected Content",
          chat_res.get_bool("has_protected_content").value_or(false) ? "true"
                                                                     : "false",
          true,
      },
      {"has_photo", "Has Photo", full.has_photo ? "true" : "false", true},
  };
  if (!full.photo_id.empty()) {
    fields.push_back({"photo_id", "Photo ID", full.photo_id, false});
  }
  if (full.photo_file_id > 0) {
    fields.push_back({
        "photo_file_id",
        "Photo File ID",
        std::to_string(full.photo_file_id),
        true,
    });
  }
  if (!full.primary_username.empty()) {
    fields.push_back({"username", "Username", full.primary_username, false});
  }
  if (!full.active_usernames.empty()) {
    fields.push_back({
        "usernames",
        "Active Usernames",
        format_json_string_array(full.active_usernames),
        true,
    });
  }
  if (full.has_member_count) {
    fields.push_back(
        {"member_count", "Members", std::to_string(full.member_count), true});
  }
  if (!full.description.empty()) {
    fields.push_back({"description", "Description", full.description, false});
  }
  if (!full.invite_link.empty()) {
    fields.push_back({"invite_link", "Invite Link", full.invite_link, false});
  }
  if (full.slow_mode_delay > 0) {
    fields.push_back({
        "slow_mode_delay",
        "Slow Mode (s)",
        std::to_string(full.slow_mode_delay),
        true,
    });
  }
  if (full.linked_chat_id != 0) {
    fields.push_back({
        "linked_chat_id",
        "Linked Chat ID",
        std::to_string(full.linked_chat_id),
        true,
    });
  }
  if (full.community_id != 0) {
    fields.push_back({
        "community_id",
        "Community ID",
        std::to_string(full.community_id),
        true,
    });
  }
  return fields;
}

} // namespace

bool parse_chat_set_username_args(const std::vector<std::string> &args,
                                  ChatSetUsernameOptions &opts,
                                  std::string &err) {
  opts = ChatSetUsernameOptions{};
  std::vector<std::string> pos;
  bool end_of_options = false;
  for (const auto &arg : args) {
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && arg == "--clear") {
      opts.clear = true;
      continue;
    }
    if (!end_of_options && admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    }
    pos.push_back(arg);
  }
  if (pos.empty()) {
    err = "Usage: grm chat set-username [--clear] <chat_id> [<username>]";
    return false;
  }
  auto cid = admin_detail::parse_nonzero_id(pos[0], "chat ID");
  if (!cid) {
    err = cid.error();
    return false;
  }
  opts.chat_id = *cid;
  if (opts.clear) {
    if (pos.size() > 1) {
      err = "Cannot pass a username alongside --clear";
      return false;
    }
    opts.username.clear();
    return true;
  }
  if (pos.size() < 2) {
    err = "Usage: grm chat set-username [--clear] <chat_id> [<username>]";
    return false;
  }
  if (pos.size() > 2) {
    err = "Unexpected extra argument: " + pos[2];
    return false;
  }
  opts.username = pos[1];
  if (opts.username.starts_with('@')) {
    opts.username.erase(0, 1);
  }
  if (opts.username.empty()) {
    err = "Username cannot be empty (use --clear to remove username)";
    return false;
  }
  return true;
}

std::expected<int, AdminError>
execute_chat_set_username(AdminRuntime &rt,
                          const ChatSetUsernameOptions &opts) {
  const std::string effective_username = opts.clear ? "" : opts.username;
  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(opts.chat_id), true},
      {"username", effective_username, false},
      {"clear", opts.clear ? "true" : "false", true},
  };
  std::string preview_payload;
  if (opts.chat_id < -1000000000000LL) {
    const int64_t guessed_sg = -opts.chat_id - 1000000000000LL;
    details.push_back({"supergroup_id", std::to_string(guessed_sg), true});
    preview_payload = payloads::build_set_supergroup_username_payload(
        guessed_sg, effective_username);
  }
  const std::string dry_msg =
      opts.clear ? std::format("Would clear username for chat {}", opts.chat_id)
                 : std::format("Would set username @{} for chat {}",
                               effective_username, opts.chat_id);
  if (admin_detail::maybe_emit_dry_run(rt, "chat.set_username", dry_msg,
                                       details, preview_payload)) {
    return 0;
  }

  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  if (rt.ensure_chat_loaded) {
    rt.ensure_chat_loaded(opts.chat_id);
  }

  auto chat_res = admin_detail::send_tdlib_admin(
      rt, "getChat", payloads::build_get_chat_payload(opts.chat_id), 10.0,
      "Failed to inspect target chat");
  if (!chat_res) {
    return std::unexpected(chat_res.error());
  }
  const auto type_obj = chat_res->get_object("type");
  const std::string chat_type =
      type_obj ? type_obj->get_type().value_or("") : "";
  const int64_t supergroup_id =
      type_obj ? type_obj->get_int("supergroup_id").value_or(0) : 0;
  if (chat_type != "chatTypeSupergroup" || supergroup_id <= 0) {
    return std::unexpected(AdminError{
        .code = ExitCode::Usage,
        .message = std::format(
            "Chat {} (type '{}') is not a supergroup or channel; usernames "
            "require a supergroup or channel",
            opts.chat_id, chat_type.empty() ? "unknown" : chat_type),
    });
  }

  const std::string payload = payloads::build_set_supergroup_username_payload(
      supergroup_id, effective_username);
  auto res = admin_detail::send_tdlib_admin(
      rt, "setSupergroupUsername", payload, 15.0,
      opts.clear ? "Failed to clear chat username"
                 : "Failed to set chat username");
  if (!res) {
    return std::unexpected(res.error());
  }

  std::vector<fmt::MutationField> out_details = {
      {"chat_id", std::to_string(opts.chat_id), true},
      {"supergroup_id", std::to_string(supergroup_id), true},
      {"username", effective_username, false},
      {"clear", opts.clear ? "true" : "false", true},
  };
  admin_detail::emit_mutation(
      admin_detail::runtime_options(rt), "chat.set_username",
      opts.clear ? std::format("Cleared username for chat {}", opts.chat_id)
                 : std::format("Updated username to @{} for chat {}",
                               effective_username, opts.chat_id),
      std::move(out_details), false);
  return 0;
}

std::expected<int, AdminError> execute_chat_info(AdminRuntime &rt,
                                                 int64_t chat_id) {
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  if (rt.ensure_chat_loaded) {
    rt.ensure_chat_loaded(chat_id);
  }

  auto chat_res = admin_detail::send_tdlib_admin(
      rt, "getChat", payloads::build_get_chat_payload(chat_id), 5.0,
      "Failed to get chat info");
  if (!chat_res) {
    return std::unexpected(chat_res.error());
  }

  std::string type_name = "unknown";
  ChatGroupRefs refs;
  bool is_channel = false;
  if (auto type_obj = chat_res->get_object("type")) {
    type_name = type_obj->get_type().value_or("unknown");
    refs.basic_group_id = type_obj->get_int("basic_group_id").value_or(0);
    refs.supergroup_id = type_obj->get_int("supergroup_id").value_or(0);
    is_channel = type_obj->get_bool("is_channel").value_or(false);
  }

  const GroupFullDetails full = fetch_group_full_details(rt, refs, *chat_res);
  const auto fields =
      build_chat_info_fields(chat_id, *chat_res, type_name, is_channel, full);

  fmt::Formatter::print_key_value(
      fields,
      admin_detail::make_render_options(admin_detail::runtime_options(rt)),
      std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_ls(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "ls");
    return 0;
  }

  auto parsed_res = parse_chat_ls_args(args);
  if (!parsed_res) {
    return fail(ExitCode::Usage, parsed_res.error());
  }
  const auto &parsed = *parsed_res;
  const auto &opts = parsed.list_opts;

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  auto chat_ids_res = fetch_chat_ids_for_list(*client_, parsed);
  if (!chat_ids_res) {
    return fail(ExitCode::TdError, chat_ids_res.error());
  }

  auto items = collect_chat_items(*client_, *chat_ids_res, opts);
  sort_and_limit_chats(items, opts);

  fmt::Formatter::render(items, "chat.ls", options_.format, options_.color_mode,
                         std::cout,
                         (options_.verbosity >= log::VerbosityLevel::Verbose),
                         options_.pretty, options_.fields);
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_create(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "create");
    return 0;
  }

  auto parsed_res = parse_chat_create_args(args);
  if (!parsed_res) {
    return fail(ExitCode::Usage, parsed_res.error());
  }
  const auto &parsed = *parsed_res;

  std::vector<fmt::MutationField> details = {
      {"kind", parsed.kind, false},
      {"title", parsed.title, false},
      {"is_forum", parsed.is_forum ? "true" : "false", true},
  };
  if (parsed.is_public) {
    details.push_back({"username", parsed.public_username, false});
  }
  if (!parsed.description.empty()) {
    details.push_back({"description", parsed.description, false});
  }

  const fmt::RenderOptions render_opts = make_render_options(options_);
  if (options_.dry_run) {
    fmt::Formatter::print_mutation_result(
        fmt::MutationResult{
            .status = "dry_run",
            .action = "chat.create",
            .message =
                std::format("Would create {} '{}'", parsed.kind, parsed.title),
            .details = std::move(details),
            .dry_run = true,
        },
        render_opts, std::cout);
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  if (auto res = create_chat_and_assign_username(*client_, parsed, details);
      !res) {
    return fail(ExitCode::TdError, res.error());
  }

  fmt::Formatter::print_mutation_result(
      fmt::MutationResult{
          .status = "success",
          .action = "chat.create",
          .message = std::format("Created {} '{}'", parsed.kind, parsed.title),
          .details = std::move(details),
          .dry_run = false,
      },
      render_opts, std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_info(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "info");
    return 0;
  }

  auto cid_res = parse_single_chat_id(args, "Usage: grm chat info <chat_id>");
  if (!cid_res) {
    return fail(ExitCode::Usage, cid_res.error());
  }

  AdminRuntime rt = make_admin_runtime();
  auto res = execute_chat_info(rt, *cid_res);
  if (!res) {
    return fail(res.error().code, res.error().message);
  }
  return *res;
}

std::expected<int, std::string>
App::cmd_chat_set_title(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "set-title");
    return 0;
  }

  if (args.size() < 2) {
    return fail(ExitCode::Usage,
                "Usage: grm chat set-title <chat_id> \"<new_title>\"");
  }
  if (args.size() > 2) {
    return fail(ExitCode::Usage, "Unexpected extra argument: " + args[2]);
  }

  auto cid_res = parse_int64(args[0]);
  if (!cid_res) {
    return fail(ExitCode::Usage, cid_res.error());
  }
  const int64_t chat_id = *cid_res;
  const std::string &title = args[1];
  if (title.empty()) {
    return fail(ExitCode::Usage, "Chat title cannot be empty");
  }

  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(chat_id), true},
      {"title", title, false},
  };
  if (options_.dry_run) {
    fmt::Formatter::print_mutation_result(
        fmt::MutationResult{
            .status = "dry_run",
            .action = "chat.set_title",
            .message = std::format("Would set title of chat {}", chat_id),
            .details = std::move(details),
            .dry_run = true,
        },
        make_render_options(options_), std::cout);
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }
  ensure_chat_loaded(chat_id);

  const std::string payload =
      payloads::build_set_chat_title_payload(chat_id, title);
  if (auto res = client_->send_request("setChatTitle", payload, 10.0); !res) {
    return fail(ExitCode::TdError, "Failed to set chat title: " + res.error());
  }

  fmt::Formatter::print_mutation_result(
      fmt::MutationResult{
          .status = "success",
          .action = "chat.set_title",
          .message = std::format("Updated title for chat {}", chat_id),
          .details = std::move(details),
          .dry_run = false,
      },
      make_render_options(options_), std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_set_desc(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "set-desc");
    return 0;
  }

  if (args.size() < 2) {
    return fail(ExitCode::Usage,
                "Usage: grm chat set-desc <chat_id> \"<description>\"");
  }
  if (args.size() > 2) {
    return fail(ExitCode::Usage, "Unexpected extra argument: " + args[2]);
  }

  auto cid_res = parse_int64(args[0]);
  if (!cid_res) {
    return fail(ExitCode::Usage, cid_res.error());
  }
  const int64_t chat_id = *cid_res;
  const std::string &desc = args[1];

  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(chat_id), true},
      {"description", desc, false},
  };
  const fmt::RenderOptions render_opts = make_render_options(options_);
  if (options_.dry_run) {
    fmt::Formatter::print_mutation_result(
        fmt::MutationResult{
            .status = "dry_run",
            .action = "chat.set_desc",
            .message = std::format("Would set description of chat {}", chat_id),
            .details = std::move(details),
            .dry_run = true,
        },
        render_opts, std::cout);
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }
  ensure_chat_loaded(chat_id);

  const std::string payload =
      std::format(R"({{"chat_id": {}, "description": "{}"}})", chat_id,
                  escape_json_string(desc));
  if (auto res = client_->send_request("setChatDescription", payload, 10.0);
      !res) {
    return fail(ExitCode::TdError,
                "Failed to set chat description: " + res.error());
  }

  fmt::Formatter::print_mutation_result(
      fmt::MutationResult{
          .status = "success",
          .action = "chat.set_desc",
          .message = std::format("Updated description for chat {}", chat_id),
          .details = std::move(details),
          .dry_run = false,
      },
      render_opts, std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_set_username(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "set-username");
    return 0;
  }
  ChatSetUsernameOptions opts;
  std::string err;
  if (!parse_chat_set_username_args(args, opts, err)) {
    return fail(ExitCode::Usage, err);
  }
  AdminRuntime rt = make_admin_runtime();
  auto res = execute_chat_set_username(rt, opts);
  if (!res) {
    return fail(res.error().code, res.error().message);
  }
  return *res;
}

std::expected<int, std::string>
App::cmd_chat_set_photo(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "set-photo");
    return 0;
  }
  ChatSetPhotoOptions opts;
  std::string err;
  if (!parse_chat_set_photo_args(args, opts, err)) {
    return fail(ExitCode::Usage, err);
  }
  AdminRuntime rt = make_admin_runtime();
  auto res = execute_chat_set_photo(rt, opts, false);
  if (!res) {
    return fail(res.error().code, res.error().message);
  }
  return *res;
}

std::expected<int, std::string>
App::cmd_chat_get_photo(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "get-photo");
    return 0;
  }
  ChatGetPhotoOptions opts;
  std::string err;
  if (!parse_chat_get_photo_args(args, opts, err)) {
    return fail(ExitCode::Usage, err);
  }
  AdminRuntime rt = make_admin_runtime();
  auto res = execute_chat_get_photo(rt, opts);
  if (!res) {
    return fail(res.error().code, res.error().message);
  }
  return *res;
}

std::expected<int, std::string>
App::cmd_chat_rm_photo(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "rm-photo");
    return 0;
  }
  ChatSetPhotoOptions opts;
  std::string err;
  if (!parse_chat_rm_photo_args(args, opts, err)) {
    return fail(ExitCode::Usage, err);
  }
  AdminRuntime rt = make_admin_runtime();
  auto res = execute_chat_set_photo(rt, opts, true);
  if (!res) {
    return fail(res.error().code, res.error().message);
  }
  return *res;
}

std::expected<int, std::string>
App::cmd_chat_delete(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "delete");
    return 0;
  }

  bool revoke = false;
  bool end_of_options = false;
  std::vector<std::string> positionals;
  for (const auto &arg : args) {
    if (!end_of_options && arg == "--") {
      end_of_options = true;
    } else if (!end_of_options && arg == "--revoke") {
      revoke = true;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return fail(ExitCode::Usage, "Unknown option: " + arg);
    } else {
      positionals.push_back(arg);
    }
  }

  auto cid_res = parse_single_chat_id(
      positionals, "Usage: grm chat delete <chat_id> [--revoke]");
  if (!cid_res) {
    return fail(ExitCode::Usage, cid_res.error());
  }
  const int64_t chat_id = *cid_res;

  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(chat_id), true},
      {"revoke", revoke ? "true" : "false", true},
  };
  const fmt::RenderOptions render_opts = make_render_options(options_);
  if (options_.dry_run) {
    fmt::Formatter::print_mutation_result(
        fmt::MutationResult{
            .status = "dry_run",
            .action = "chat.delete",
            .message = std::format("Would delete chat {}", chat_id),
            .details = std::move(details),
            .dry_run = true,
        },
        render_opts, std::cout);
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }
  ensure_chat_loaded(chat_id);

  const std::string payload = std::format(
      R"({{"chat_id": {}, "remove_from_chat_list": true, "revoke": {}}})",
      chat_id, revoke ? "true" : "false");
  if (auto res = client_->send_request("deleteChatHistory", payload, 10.0);
      !res) {
    return fail(ExitCode::TdError,
                "Failed to delete chat history: " + res.error());
  }

  fmt::Formatter::print_mutation_result(
      fmt::MutationResult{
          .status = "success",
          .action = "chat.delete",
          .message = std::format("Deleted chat {}", chat_id),
          .details = std::move(details),
          .dry_run = false,
      },
      render_opts, std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_pin(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "pin");
    return 0;
  }

  auto cid_res = parse_single_chat_id(args, "Usage: grm chat pin <chat_id>");
  if (!cid_res) {
    return fail(ExitCode::Usage, cid_res.error());
  }
  const int64_t chat_id = *cid_res;

  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(chat_id), true},
      {"is_pinned", "true", true},
  };
  const fmt::RenderOptions render_opts = make_render_options(options_);
  if (options_.dry_run) {
    fmt::Formatter::print_mutation_result(
        fmt::MutationResult{
            .status = "dry_run",
            .action = "chat.pin",
            .message = std::format("Would pin chat {}", chat_id),
            .details = std::move(details),
            .dry_run = true,
        },
        render_opts, std::cout);
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }
  ensure_chat_loaded(chat_id);

  const std::string payload = std::format(
      R"({{"chat_list": {{"@type": "chatListMain"}}, "chat_id": {}, "is_pinned": true}})",
      chat_id);
  if (auto res = client_->send_request("toggleChatIsPinned", payload, 5.0);
      !res) {
    return fail(ExitCode::TdError, "Failed to pin chat: " + res.error());
  }

  fmt::Formatter::print_mutation_result(
      fmt::MutationResult{
          .status = "success",
          .action = "chat.pin",
          .message = std::format("Pinned chat {}", chat_id),
          .details = std::move(details),
          .dry_run = false,
      },
      render_opts, std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_unpin(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "unpin");
    return 0;
  }

  auto cid_res = parse_single_chat_id(args, "Usage: grm chat unpin <chat_id>");
  if (!cid_res) {
    return fail(ExitCode::Usage, cid_res.error());
  }
  const int64_t chat_id = *cid_res;

  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(chat_id), true},
      {"is_pinned", "false", true},
  };
  const fmt::RenderOptions render_opts = make_render_options(options_);
  if (options_.dry_run) {
    fmt::Formatter::print_mutation_result(
        fmt::MutationResult{
            .status = "dry_run",
            .action = "chat.unpin",
            .message = std::format("Would unpin chat {}", chat_id),
            .details = std::move(details),
            .dry_run = true,
        },
        render_opts, std::cout);
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }
  ensure_chat_loaded(chat_id);

  const std::string payload = std::format(
      R"({{"chat_list": {{"@type": "chatListMain"}}, "chat_id": {}, "is_pinned": false}})",
      chat_id);
  if (auto res = client_->send_request("toggleChatIsPinned", payload, 5.0);
      !res) {
    return fail(ExitCode::TdError, "Failed to unpin chat: " + res.error());
  }

  fmt::Formatter::print_mutation_result(
      fmt::MutationResult{
          .status = "success",
          .action = "chat.unpin",
          .message = std::format("Unpinned chat {}", chat_id),
          .details = std::move(details),
          .dry_run = false,
      },
      render_opts, std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_leave(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "leave");
    return 0;
  }

  auto cid_res = parse_single_chat_id(args, "Usage: grm chat leave <chat_id>");
  if (!cid_res) {
    return fail(ExitCode::Usage, cid_res.error());
  }
  const int64_t chat_id = *cid_res;

  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(chat_id), true},
  };
  const fmt::RenderOptions render_opts = make_render_options(options_);
  if (options_.dry_run) {
    fmt::Formatter::print_mutation_result(
        fmt::MutationResult{
            .status = "dry_run",
            .action = "chat.leave",
            .message = std::format("Would leave chat {}", chat_id),
            .details = std::move(details),
            .dry_run = true,
        },
        render_opts, std::cout);
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }
  ensure_chat_loaded(chat_id);

  if (auto res = client_->send_request(
          "leaveChat", payloads::build_leave_chat_payload(chat_id), 10.0);
      !res) {
    return fail(ExitCode::TdError, "Failed to leave chat: " + res.error());
  }

  fmt::Formatter::print_mutation_result(
      fmt::MutationResult{
          .status = "success",
          .action = "chat.leave",
          .message = std::format("Left chat {}", chat_id),
          .details = std::move(details),
          .dry_run = false,
      },
      render_opts, std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_archive(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "archive");
    return 0;
  }

  auto cid_res =
      parse_single_chat_id(args, "Usage: grm chat archive <chat_id>");
  if (!cid_res) {
    return fail(ExitCode::Usage, cid_res.error());
  }
  const int64_t chat_id = *cid_res;

  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(chat_id), true},
      {"chat_list", "chatListArchive", false},
  };
  const fmt::RenderOptions render_opts = make_render_options(options_);
  if (options_.dry_run) {
    fmt::Formatter::print_mutation_result(
        fmt::MutationResult{
            .status = "dry_run",
            .action = "chat.archive",
            .message = std::format("Would archive chat {}", chat_id),
            .details = std::move(details),
            .dry_run = true,
        },
        render_opts, std::cout);
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }
  ensure_chat_loaded(chat_id);

  if (auto res = client_->send_request(
          "addChatToList",
          payloads::build_add_chat_to_archive_payload(chat_id, true), 5.0);
      !res) {
    return fail(ExitCode::TdError, "Failed to archive chat: " + res.error());
  }

  fmt::Formatter::print_mutation_result(
      fmt::MutationResult{
          .status = "success",
          .action = "chat.archive",
          .message = std::format("Archived chat {}", chat_id),
          .details = std::move(details),
          .dry_run = false,
      },
      render_opts, std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_unarchive(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "unarchive");
    return 0;
  }

  auto cid_res =
      parse_single_chat_id(args, "Usage: grm chat unarchive <chat_id>");
  if (!cid_res) {
    return fail(ExitCode::Usage, cid_res.error());
  }
  const int64_t chat_id = *cid_res;

  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(chat_id), true},
      {"chat_list", "chatListMain", false},
  };
  const fmt::RenderOptions render_opts = make_render_options(options_);
  if (options_.dry_run) {
    fmt::Formatter::print_mutation_result(
        fmt::MutationResult{
            .status = "dry_run",
            .action = "chat.unarchive",
            .message = std::format("Would unarchive chat {}", chat_id),
            .details = std::move(details),
            .dry_run = true,
        },
        render_opts, std::cout);
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }
  ensure_chat_loaded(chat_id);

  if (auto res = client_->send_request(
          "addChatToList",
          payloads::build_add_chat_to_archive_payload(chat_id, false), 5.0);
      !res) {
    return fail(ExitCode::TdError, "Failed to unarchive chat: " + res.error());
  }

  fmt::Formatter::print_mutation_result(
      fmt::MutationResult{
          .status = "success",
          .action = "chat.unarchive",
          .message = std::format("Unarchived chat {}", chat_id),
          .details = std::move(details),
          .dry_run = false,
      },
      render_opts, std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_mute(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "mute");
    return 0;
  }

  int32_t mute_for = std::numeric_limits<int32_t>::max();
  bool has_duration = false;
  bool end_of_options = false;
  std::vector<std::string> positionals;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (!end_of_options && arg == "--") {
      end_of_options = true;
    } else if (!end_of_options && (arg == "--for" || arg == "--duration")) {
      if (i + 1 >= args.size()) {
        return fail(ExitCode::Usage, "Missing value for " + arg);
      }
      auto dur = parse_mute_duration(args[++i]);
      if (!dur) {
        return fail(ExitCode::Usage, dur.error());
      }
      mute_for = *dur;
      has_duration = true;
    } else if (!end_of_options &&
               (arg.starts_with("--for=") || arg.starts_with("--duration="))) {
      const std::string_view val = arg.starts_with("--for=")
                                       ? std::string_view(arg).substr(6)
                                       : std::string_view(arg).substr(11);
      auto dur = parse_mute_duration(val);
      if (!dur) {
        return fail(ExitCode::Usage, dur.error());
      }
      mute_for = *dur;
      has_duration = true;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return fail(ExitCode::Usage, "Unknown option: " + arg);
    } else {
      positionals.push_back(arg);
    }
  }

  auto cid_res = parse_single_chat_id(
      positionals, "Usage: grm chat mute <chat_id> [--for <duration>]");
  if (!cid_res) {
    return fail(ExitCode::Usage, cid_res.error());
  }
  const int64_t chat_id = *cid_res;

  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(chat_id), true},
      {"mute_for", std::to_string(mute_for), true},
      {"forever", has_duration ? "false" : "true", true},
  };
  const fmt::RenderOptions render_opts = make_render_options(options_);
  if (options_.dry_run) {
    fmt::Formatter::print_mutation_result(
        fmt::MutationResult{
            .status = "dry_run",
            .action = "chat.mute",
            .message = std::format("Would mute chat {}", chat_id),
            .details = std::move(details),
            .dry_run = true,
        },
        render_opts, std::cout);
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }
  ensure_chat_loaded(chat_id);

  if (auto res = client_->send_request(
          "setChatNotificationSettings",
          payloads::build_set_chat_mute_payload(chat_id, mute_for), 5.0);
      !res) {
    return fail(ExitCode::TdError, "Failed to mute chat: " + res.error());
  }

  fmt::Formatter::print_mutation_result(
      fmt::MutationResult{
          .status = "success",
          .action = "chat.mute",
          .message = std::format("Muted chat {}", chat_id),
          .details = std::move(details),
          .dry_run = false,
      },
      render_opts, std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_unmute(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "unmute");
    return 0;
  }

  auto cid_res = parse_single_chat_id(args, "Usage: grm chat unmute <chat_id>");
  if (!cid_res) {
    return fail(ExitCode::Usage, cid_res.error());
  }
  const int64_t chat_id = *cid_res;

  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(chat_id), true},
      {"mute_for", "0", true},
  };
  const fmt::RenderOptions render_opts = make_render_options(options_);
  if (options_.dry_run) {
    fmt::Formatter::print_mutation_result(
        fmt::MutationResult{
            .status = "dry_run",
            .action = "chat.unmute",
            .message = std::format("Would unmute chat {}", chat_id),
            .details = std::move(details),
            .dry_run = true,
        },
        render_opts, std::cout);
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }
  ensure_chat_loaded(chat_id);

  if (auto res = client_->send_request(
          "setChatNotificationSettings",
          payloads::build_set_chat_mute_payload(chat_id, 0), 5.0);
      !res) {
    return fail(ExitCode::TdError, "Failed to unmute chat: " + res.error());
  }

  fmt::Formatter::print_mutation_result(
      fmt::MutationResult{
          .status = "success",
          .action = "chat.unmute",
          .message = std::format("Unmuted chat {}", chat_id),
          .details = std::move(details),
          .dry_run = false,
      },
      render_opts, std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_unread(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "unread");
    return 0;
  }

  bool saw_clear = false;
  bool saw_unread = false;
  bool end_of_options = false;
  std::vector<std::string> positionals;

  for (const auto &arg : args) {
    if (!end_of_options && arg == "--") {
      end_of_options = true;
    } else if (!end_of_options && (arg == "--clear" || arg == "--read")) {
      saw_clear = true;
    } else if (!end_of_options && arg == "--unread") {
      saw_unread = true;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return fail(ExitCode::Usage, "Unknown option: " + arg);
    } else {
      positionals.push_back(arg);
    }
  }

  if (saw_clear && saw_unread) {
    return fail(ExitCode::Usage,
                "Cannot specify both --clear/--read and --unread");
  }

  auto cid_res = parse_single_chat_id(
      positionals,
      "Usage: grm chat unread <chat_id> [--clear|--read|--unread]");
  if (!cid_res) {
    return fail(ExitCode::Usage, cid_res.error());
  }
  const int64_t chat_id = *cid_res;
  const bool mark_as_unread = !saw_clear;

  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(chat_id), true},
      {"is_marked_as_unread", mark_as_unread ? "true" : "false", true},
  };
  const fmt::RenderOptions render_opts = make_render_options(options_);
  if (options_.dry_run) {
    fmt::Formatter::print_mutation_result(
        fmt::MutationResult{
            .status = "dry_run",
            .action = "chat.unread",
            .message = std::format("Would mark chat {} as {}", chat_id,
                                   mark_as_unread ? "unread" : "read"),
            .details = std::move(details),
            .dry_run = true,
        },
        render_opts, std::cout);
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }
  ensure_chat_loaded(chat_id);

  if (auto res = client_->send_request(
          "toggleChatIsMarkedAsUnread",
          payloads::build_toggle_chat_unread_payload(chat_id, mark_as_unread),
          5.0);
      !res) {
    return fail(ExitCode::TdError,
                "Failed to update unread state: " + res.error());
  }

  fmt::Formatter::print_mutation_result(
      fmt::MutationResult{
          .status = "success",
          .action = "chat.unread",
          .message = std::format("Marked chat {} as {}", chat_id,
                                 mark_as_unread ? "unread" : "read"),
          .details = std::move(details),
          .dry_run = false,
      },
      render_opts, std::cout);
  return 0;
}

} // namespace grm
