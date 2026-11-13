#include "grm/app.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/list_options.hpp"
#include <algorithm>
#include <charconv>
#include <format>
#include <iostream>
#include <regex>

#include "grm/payloads.hpp"
#include "grm/string_utils.hpp"

namespace grm {

std::expected<int, std::string>
App::cmd_chat_ls(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "ls");
    return 0;
  }

  int32_t folder_id = -1;
  bool has_folder = false;
  std::vector<std::string> filtered_args;
  filtered_args.reserve(args.size());

  bool end_of_options = false;
  for (size_t i = 0; i < args.size(); ++i) {
    std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      filtered_args.push_back(args[i]);
    } else if (!end_of_options &&
               (arg == "-f" || arg == "--filter" || arg == "-n" ||
                arg == "--limit" || arg == "-t" || arg == "--topic" ||
                arg == "-S" || arg == "--since" || arg == "--sender")) {
      filtered_args.push_back(args[i]);
      if (i + 1 < args.size()) {
        filtered_args.push_back(args[++i]);
      }
    } else if (!end_of_options && (arg == "-F" || arg == "--folder")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto fid = parse_int32(args[++i]);
      if (!fid || *fid <= 0) {
        return std::unexpected("Invalid folder ID: " + args[i]);
      }
      folder_id = *fid;
      has_folder = true;
    } else if (!end_of_options && arg.starts_with("--folder=")) {
      std::string_view val = arg.substr(9);
      auto fid = parse_int32(val);
      if (!fid || *fid <= 0) {
        return std::unexpected("Invalid folder ID: " + std::string(val));
      }
      folder_id = *fid;
      has_folder = true;
    } else if (!end_of_options && arg.starts_with("-F=")) {
      std::string_view val = arg.substr(3);
      auto fid = parse_int32(val);
      if (!fid || *fid <= 0) {
        return std::unexpected("Invalid folder ID: " + std::string(val));
      }
      folder_id = *fid;
      has_folder = true;
    } else {
      filtered_args.push_back(args[i]);
    }
  }

  std::vector<std::string> positionals;
  auto opts_res = ListOptions::parse(filtered_args, positionals);
  if (!opts_res) {
    print_subcommand_help("chat", "ls");
    return std::unexpected(opts_res.error());
  }
  const auto &opts = *opts_res;

  if (opts.limit <= 0) {
    return std::unexpected("Invalid limit: must be greater than 0");
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  std::string chat_query;
  if (!has_folder && opts.has_filter && opts.filter_patterns.size() == 1) {
    chat_query = opts.filter_patterns[0];
  }

  std::vector<int64_t> target_chat_ids;
  if (!chat_query.empty()) {
    const std::string search_req = std::format(
        R"({{"query": "{}", "limit": 100}})", escape_json_string(chat_query));
    if (auto search_res =
            client_->send_request("searchChats", search_req, 5.0)) {
      auto found_ids = search_res->get_array("chat_ids");
      for (const auto &val : found_ids) {
        if (auto cid = val.as_int64()) {
          target_chat_ids.push_back(*cid);
        }
      }
    }
  }

  if (target_chat_ids.empty()) {
    std::string load_req =
        has_folder
            ? std::format(
                  R"({{"chat_list": {{"@type": "chatListFolder", "chat_folder_id": {}}}, "limit": 100}})",
                  folder_id)
            : R"({"limit": 100})";
    auto load_res = client_->send_request("loadChats", load_req, 5.0);
    if (!load_res) {
      grm::log::debug("loadChats: " + load_res.error());
    }

    std::string chats_req =
        has_folder
            ? std::format(
                  R"({{"chat_list": {{"@type": "chatListFolder", "chat_folder_id": {}}}, "limit": 100}})",
                  folder_id)
            : R"({"limit": 100})";
    auto chats_res = client_->send_request("getChats", chats_req, 10.0);
    if (!chats_res) {
      return std::unexpected("Failed to get chats: " + chats_res.error());
    }

    auto chat_ids = chats_res->get_array("chat_ids");
    for (const auto &id_val : chat_ids) {
      if (auto cid = id_val.as_int64()) {
        target_chat_ids.push_back(*cid);
      }
    }
  }

  std::vector<fmt::ChatItem> items;
  items.reserve(
      std::min(target_chat_ids.size(), static_cast<size_t>(opts.limit)));

  for (const int64_t cid : target_chat_ids) {
    if (items.size() >= static_cast<size_t>(opts.limit)) {
      break;
    }
    const std::string chat_req = std::format(R"({{"chat_id": {}}})", cid);
    auto chat_info = client_->send_request("getChat", chat_req, 3.0);
    if (chat_info) {
      std::string title = chat_info->get_string("title").value_or("Private");
      std::string type_name = "Chat";
      if (auto type_obj = chat_info->get_object("type")) {
        type_name = type_obj->get_type().value_or("Chat");
      }
      int32_t unread =
          static_cast<int32_t>(chat_info->get_int("unread_count").value_or(0));
      int64_t last_date = 0;
      if (auto last_msg = chat_info->get_object("last_message")) {
        last_date = last_msg->get_int("date").value_or(0);
      }

      if (!opts.matches_since(last_date)) {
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
  }

  if (opts.reverse_order) {
    std::ranges::reverse(items);
  }

  fmt::Formatter::render(items, "chat.ls", options_.format, options_.color_mode,
                         std::cout,
                         (options_.verbosity >= log::VerbosityLevel::Verbose));
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_create(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "create");
    return 0;
  }

  bool is_private = false;
  bool is_public = false;
  bool end_of_options = false;
  std::vector<std::string> positionals;

  for (const auto &arg : args) {
    if (!end_of_options && arg == "--") {
      end_of_options = true;
    } else if (!end_of_options && arg == "--private") {
      is_private = true;
    } else if (!end_of_options && arg == "--public") {
      is_public = true;
    } else if (!end_of_options && arg.starts_with('-')) {
      return std::unexpected("Unknown option: " + arg);
    } else {
      positionals.push_back(arg);
    }
  }

  if (is_private && is_public) {
    return std::unexpected("Cannot specify both --private and --public");
  }

  if (positionals.size() < 2) {
    print_subcommand_help("chat", "create");
    return std::unexpected("Usage: grm chat create <group|channel> "
                           "[--private] \"<title>\"");
  }
  if (positionals.size() > 2) {
    return std::unexpected("Unexpected extra argument: " + positionals[2]);
  }

  const std::string &kind = positionals[0];
  const std::string &title = positionals[1];

  if (kind != "group" && kind != "channel") {
    return std::unexpected("Invalid chat kind '" + kind +
                           "': expected 'group' or 'channel'");
  }
  if (title.empty()) {
    return std::unexpected("Chat title cannot be empty");
  }
  if (is_public) {
    return std::unexpected(
        "Creating a public " + kind +
        " requires assigning a @username (not supported by 'chat create'; "
        "use --private or omit --public)");
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  std::string method = (kind == "channel") ? "createNewSupergroupChat"
                                           : "createNewBasicGroupChat";
  std::string payload = (kind == "channel")
                            ? payloads::build_create_channel_payload(title)
                            : payloads::build_create_group_payload(title);

  auto res = client_->send_request(method, payload, 10.0);
  if (!res) {
    return std::unexpected("Failed to create " + kind + ": " + res.error());
  }

  grm::log::info(kind + " created successfully: " + title);
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_info(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "info");
    return 0;
  }

  if (args.empty()) {
    print_subcommand_help("chat", "info");
    return std::unexpected("Usage: grm chat info <chat_id>");
  }

  auto cid_res = parse_int64(args[0]);
  if (!cid_res)
    return std::unexpected(cid_res.error());
  const int64_t chat_id = *cid_res;

  if (auto res = ensure_authenticated(); !res)
    return std::unexpected(res.error());
  ensure_chat_loaded(chat_id);

  const std::string req = std::format(R"({{"chat_id": {}}})", chat_id);
  auto chat_res = client_->send_request("getChat", req, 5.0);
  if (!chat_res) {
    return std::unexpected("Failed to get chat info: " + chat_res.error());
  }

  std::cout << chat_res->to_string() << '\n';
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_set_title(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "set-title");
    return 0;
  }

  if (args.size() < 2) {
    print_subcommand_help("chat", "set-title");
    return std::unexpected(
        "Usage: grm chat set-title <chat_id> \"<new_title>\"");
  }

  auto cid_res = parse_int64(args[0]);
  if (!cid_res)
    return std::unexpected(cid_res.error());
  const int64_t chat_id = *cid_res;
  const std::string &title = args[1];

  if (auto res = ensure_authenticated(); !res)
    return std::unexpected(res.error());
  ensure_chat_loaded(chat_id);

  const std::string payload =
      payloads::build_set_chat_title_payload(chat_id, title);

  auto res = client_->send_request("setChatTitle", payload, 10.0);
  if (!res) {
    return std::unexpected("Failed to set chat title: " + res.error());
  }

  grm::log::info("Chat title updated successfully.");
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_set_desc(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "set-desc");
    return 0;
  }

  if (args.size() < 2) {
    print_subcommand_help("chat", "set-desc");
    return std::unexpected(
        "Usage: grm chat set-desc <chat_id> \"<description>\"");
  }

  auto cid_res = parse_int64(args[0]);
  if (!cid_res)
    return std::unexpected(cid_res.error());
  const int64_t chat_id = *cid_res;
  const std::string &desc = args[1];

  if (auto res = ensure_authenticated(); !res)
    return std::unexpected(res.error());
  ensure_chat_loaded(chat_id);

  const std::string payload = std::format(
      R"({{
        "chat_id": {},
        "description": "{}"
      }})",
      chat_id, escape_json_string(desc));

  auto res = client_->send_request("setChatDescription", payload, 10.0);
  if (!res) {
    return std::unexpected("Failed to set chat description: " + res.error());
  }

  grm::log::info("Chat description updated successfully.");
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_delete(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "delete");
    return 0;
  }

  if (args.empty()) {
    print_subcommand_help("chat", "delete");
    return std::unexpected("Usage: grm chat delete <chat_id>");
  }

  auto cid_res = parse_int64(args[0]);
  if (!cid_res)
    return std::unexpected(cid_res.error());

  if (auto res = ensure_authenticated(); !res)
    return std::unexpected(res.error());
  ensure_chat_loaded(*cid_res);

  const std::string payload = std::format(
      R"({{
        "chat_id": {},
        "remove_from_chat_list": true,
        "revoke": false
      }})",
      *cid_res);

  auto res = client_->send_request("deleteChatHistory", payload, 10.0);
  if (!res) {
    return std::unexpected("Failed to delete chat history: " + res.error());
  }

  grm::log::info("Chat deleted successfully.");
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_pin(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "pin");
    return 0;
  }

  if (args.empty()) {
    print_subcommand_help("chat", "pin");
    return std::unexpected("Usage: grm chat pin <chat_id>");
  }

  auto cid_res = parse_int64(args[0]);
  if (!cid_res)
    return std::unexpected(cid_res.error());

  if (auto res = ensure_authenticated(); !res)
    return std::unexpected(res.error());
  ensure_chat_loaded(*cid_res);

  const std::string payload = std::format(
      R"({{
        "chat_list": {{"@type": "chatListMain"}},
        "chat_id": {},
        "is_pinned": true
      }})",
      *cid_res);

  auto res = client_->send_request("toggleChatIsPinned", payload, 5.0);
  if (!res) {
    return std::unexpected("Failed to pin chat: " + res.error());
  }

  grm::log::info("Chat " + std::to_string(*cid_res) + " pinned successfully.");
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_unpin(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("chat", "unpin");
    return 0;
  }

  if (args.empty()) {
    print_subcommand_help("chat", "unpin");
    return std::unexpected("Usage: grm chat unpin <chat_id>");
  }

  auto cid_res = parse_int64(args[0]);
  if (!cid_res)
    return std::unexpected(cid_res.error());

  if (auto res = ensure_authenticated(); !res)
    return std::unexpected(res.error());
  ensure_chat_loaded(*cid_res);

  const std::string payload = std::format(
      R"({{
        "chat_list": {{"@type": "chatListMain"}},
        "chat_id": {},
        "is_pinned": false
      }})",
      *cid_res);

  auto res = client_->send_request("toggleChatIsPinned", payload, 5.0);
  if (!res) {
    return std::unexpected("Failed to unpin chat: " + res.error());
  }

  grm::log::info("Chat " + std::to_string(*cid_res) +
                 " unpinned successfully.");
  return 0;
}

std::expected<int, std::string>
App::cmd_chat_leave(const std::vector<std::string> & /*args*/) {
  return fail(ExitCode::Error, "chat leave is not implemented yet");
}

std::expected<int, std::string>
App::cmd_chat_archive(const std::vector<std::string> & /*args*/) {
  return fail(ExitCode::Error, "chat archive is not implemented yet");
}

std::expected<int, std::string>
App::cmd_chat_unarchive(const std::vector<std::string> & /*args*/) {
  return fail(ExitCode::Error, "chat unarchive is not implemented yet");
}

std::expected<int, std::string>
App::cmd_chat_mute(const std::vector<std::string> & /*args*/) {
  return fail(ExitCode::Error, "chat mute is not implemented yet");
}

std::expected<int, std::string>
App::cmd_chat_unmute(const std::vector<std::string> & /*args*/) {
  return fail(ExitCode::Error, "chat unmute is not implemented yet");
}

std::expected<int, std::string>
App::cmd_chat_unread(const std::vector<std::string> & /*args*/) {
  return fail(ExitCode::Error, "chat unread is not implemented yet");
}

} // namespace grm
