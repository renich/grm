#include "grm/app.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/logger.hpp"
#include "grm/string_utils.hpp"
#include <algorithm>
#include <charconv>
#include <format>
#include <iostream>
#include <ranges>

namespace grm {

void App::print_folder_help(fmt::OutputFormat format) {
  if (format == fmt::OutputFormat::Json || format == fmt::OutputFormat::JsonL) {
    std::cout << CommandRegistry::get_instance().render_command_help_json(
                     "folder", false)
              << "\n";
  } else {
    std::cout << CommandRegistry::get_instance().render_command_help("folder")
              << "\n";
  }
}

std::expected<int, std::string>
App::cmd_folder(const std::vector<std::string> &args) {
  if (args.empty() || args[0] == "-h" || args[0] == "--help") {
    print_folder_help(options_.format);
    return 0;
  }

  const std::string &sub = args[0];
  std::vector<std::string> sub_args(args.begin() + 1, args.end());

  if (sub == "ls" || sub == "list") {
    return cmd_folder_ls(sub_args);
  }
  if (sub == "create") {
    return cmd_folder_create(sub_args);
  }
  if (sub == "edit") {
    return cmd_folder_edit(sub_args);
  }
  if (sub == "delete" || sub == "rm") {
    return cmd_folder_delete(sub_args);
  }

  print_folder_help(options_.format);
  return std::unexpected("Unknown folder subcommand: " + sub);
}

static std::string extract_folder_title(const JsonValue &item) {
  if (auto name_obj = item.get_object("name")) {
    if (auto text_obj = name_obj->get_object("text")) {
      if (auto t = text_obj->get_string("text")) {
        return *t;
      }
    }
  }
  return item.get_string("title").value_or("");
}

std::expected<int, std::string>
App::cmd_folder_ls(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("folder", "ls");
    return 0;
  }

  bool verbose = (options_.verbosity == log::VerbosityLevel::Verbose ||
                  options_.verbosity == log::VerbosityLevel::Debug);
  for (const auto &arg : args) {
    if (arg == "-v" || arg == "--verbose") {
      verbose = true;
    } else if (arg.starts_with('-')) {
      return std::unexpected("Unknown option: " + arg);
    } else {
      return std::unexpected("Unexpected positional argument: " + arg);
    }
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  auto folders_arr = client_->get_cached_chat_folders();
  if (folders_arr.empty()) {
    auto _ = client_->send_request("loadChats", R"({"limit": 100})", 3.0);
    (void)_;
    for (int i = 0; i < 5; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      folders_arr = client_->get_cached_chat_folders();
      if (!folders_arr.empty())
        break;
    }
  }

  std::vector<fmt::ChatFolderSummary> folders;

  if (!folders_arr.empty()) {
    for (const auto &item : folders_arr) {
      auto id_opt = item.get_int("id");
      if (!id_opt)
        continue;

      auto fid = static_cast<int32_t>(*id_opt);
      std::string title = extract_folder_title(item);
      if (title.empty())
        title = "Folder " + std::to_string(fid);
      std::string icon = "Custom";

      if (auto icon_val = item.get_object("icon")) {
        icon = icon_val->get_string("name").value_or("Custom");
      }

      fmt::ChatFolderSummary summary;
      summary.id = fid;
      summary.title = title;
      summary.icon = icon;
      summary.color_id =
          static_cast<int32_t>(item.get_int("color_id").value_or(-1));

      const std::string detail_req =
          std::format(R"({{"chat_folder_id": {}}})", fid);
      if (auto detail_res =
              client_->send_request("getChatFolder", detail_req, 5.0)) {
        summary.include_groups =
            detail_res->get_bool("include_groups").value_or(false);
        summary.include_channels =
            detail_res->get_bool("include_channels").value_or(false);
        summary.include_bots =
            detail_res->get_bool("include_bots").value_or(false);
        summary.include_contacts =
            detail_res->get_bool("include_contacts").value_or(false);
        summary.include_non_contacts =
            detail_res->get_bool("include_non_contacts").value_or(false);
        summary.exclude_muted =
            detail_res->get_bool("exclude_muted").value_or(false);
        summary.exclude_read =
            detail_res->get_bool("exclude_read").value_or(false);
        summary.exclude_archived =
            detail_res->get_bool("exclude_archived").value_or(false);

        for (const auto &cid : detail_res->get_array("pinned_chat_ids")) {
          if (auto id = cid.as_int64())
            summary.pinned_chat_ids.push_back(*id);
        }
        for (const auto &cid : detail_res->get_array("included_chat_ids")) {
          if (auto id = cid.as_int64())
            summary.included_chat_ids.push_back(*id);
        }
        for (const auto &cid : detail_res->get_array("excluded_chat_ids")) {
          if (auto id = cid.as_int64())
            summary.excluded_chat_ids.push_back(*id);
        }
      }

      folders.push_back(summary);
    }
  } else {
    for (int32_t fid = 1; fid <= 10; ++fid) {
      const std::string detail_req =
          std::format(R"({{"chat_folder_id": {}}})", fid);
      if (auto detail_res =
              client_->send_request("getChatFolder", detail_req, 0.1)) {
        fmt::ChatFolderSummary summary;
        summary.id = fid;
        summary.title = extract_folder_title(*detail_res);
        if (summary.title.empty())
          summary.title = "Folder " + std::to_string(fid);
        summary.icon = "Custom";
        if (auto icon_val = detail_res->get_object("icon")) {
          summary.icon = icon_val->get_string("name").value_or("Custom");
        }
        summary.color_id =
            static_cast<int32_t>(detail_res->get_int("color_id").value_or(-1));
        summary.include_groups =
            detail_res->get_bool("include_groups").value_or(false);
        summary.include_channels =
            detail_res->get_bool("include_channels").value_or(false);
        summary.include_bots =
            detail_res->get_bool("include_bots").value_or(false);
        summary.include_contacts =
            detail_res->get_bool("include_contacts").value_or(false);
        summary.include_non_contacts =
            detail_res->get_bool("include_non_contacts").value_or(false);
        summary.exclude_muted =
            detail_res->get_bool("exclude_muted").value_or(false);
        summary.exclude_read =
            detail_res->get_bool("exclude_read").value_or(false);
        summary.exclude_archived =
            detail_res->get_bool("exclude_archived").value_or(false);

        for (const auto &cid : detail_res->get_array("pinned_chat_ids")) {
          if (auto id = cid.as_int64())
            summary.pinned_chat_ids.push_back(*id);
        }
        for (const auto &cid : detail_res->get_array("included_chat_ids")) {
          if (auto id = cid.as_int64())
            summary.included_chat_ids.push_back(*id);
        }
        for (const auto &cid : detail_res->get_array("excluded_chat_ids")) {
          if (auto id = cid.as_int64())
            summary.excluded_chat_ids.push_back(*id);
        }

        folders.push_back(summary);
      }
    }
  }

  fmt::Formatter::print_folders(folders, options_.format, options_.color_mode,
                                std::cout, verbose);
  return 0;
}

static void push_unique_id(std::vector<int64_t> &vec, int64_t id) {
  if (std::ranges::find(vec, id) == vec.end()) {
    vec.push_back(id);
  }
}

static std::string join_ids_json(const std::vector<int64_t> &ids) {
  std::string out = "[";
  for (size_t i = 0; i < ids.size(); ++i) {
    if (i > 0) {
      out += ',';
    }
    out += std::to_string(ids[i]);
  }
  out += ']';
  return out;
}

static std::expected<void, std::string>
append_csv_ids(std::string_view raw, std::vector<int64_t> &out) {
  while (!raw.empty()) {
    auto pos = raw.find(',');
    std::string_view token =
        (pos == std::string_view::npos) ? raw : raw.substr(0, pos);
    token = trim(token);
    if (!token.empty()) {
      auto cid = parse_int64(token);
      if (!cid) {
        return std::unexpected(
            std::format("Invalid chat ID in list: '{}'", token));
      }
      push_unique_id(out, *cid);
    }
    if (pos == std::string_view::npos) {
      break;
    }
    raw.remove_prefix(pos + 1);
  }
  return {};
}

std::expected<int, std::string>
App::cmd_folder_create(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("folder", "create");
    return 0;
  }

  if (args.empty()) {
    print_subcommand_help("folder", "create");
    return std::unexpected("Usage: grm folder create <title> [options...]");
  }

  std::string title;
  bool title_set = false;
  bool inc_groups = false;
  bool inc_channels = false;
  bool inc_bots = false;
  bool inc_contacts = false;
  bool inc_non_contacts = false;
  bool exc_muted = false;
  bool exc_read = false;
  bool exc_archived = false;
  bool end_of_options = false;

  std::vector<int64_t> included_ids;
  std::vector<int64_t> pinned_ids;

  for (size_t i = 0; i < args.size(); ++i) {
    std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
    } else if (!end_of_options && (arg == "-g" || arg == "--include-groups")) {
      inc_groups = true;
    } else if (!end_of_options &&
               (arg == "-c" || arg == "--include-channels")) {
      inc_channels = true;
    } else if (!end_of_options && (arg == "-b" || arg == "--include-bots")) {
      inc_bots = true;
    } else if (!end_of_options &&
               (arg == "-C" || arg == "--include-contacts")) {
      inc_contacts = true;
    } else if (!end_of_options &&
               (arg == "-N" || arg == "--include-non-contacts")) {
      inc_non_contacts = true;
    } else if (!end_of_options && arg == "--exclude-muted") {
      exc_muted = true;
    } else if (!end_of_options && arg == "--exclude-read") {
      exc_read = true;
    } else if (!end_of_options && arg == "--exclude-archived") {
      exc_archived = true;
    } else if (!end_of_options && (arg == "-i" || arg == "--include-chats")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      if (auto r = append_csv_ids(args[++i], included_ids); !r) {
        return std::unexpected(r.error());
      }
    } else if (!end_of_options && arg.starts_with("--include-chats=")) {
      if (auto r = append_csv_ids(arg.substr(16), included_ids); !r) {
        return std::unexpected(r.error());
      }
    } else if (!end_of_options && (arg == "-p" || arg == "--pinned-chats")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      if (auto r = append_csv_ids(args[++i], pinned_ids); !r) {
        return std::unexpected(r.error());
      }
    } else if (!end_of_options && arg.starts_with("--pinned-chats=")) {
      if (auto r = append_csv_ids(arg.substr(15), pinned_ids); !r) {
        return std::unexpected(r.error());
      }
    } else if (!end_of_options && arg.starts_with('-')) {
      return std::unexpected("Unknown option: " + std::string(arg));
    } else if (!title_set) {
      title = args[i];
      title_set = true;
    } else {
      return std::unexpected("Unexpected extra argument: " + args[i]);
    }
  }

  if (!title_set || title.empty()) {
    print_subcommand_help("folder", "create");
    return std::unexpected("Usage: grm folder create <title> [options...]");
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const std::string inc_json = join_ids_json(included_ids);
  const std::string pin_json = join_ids_json(pinned_ids);

  const std::string escaped_title = escape_json_string(title);
  const std::string payload = std::format(
      R"({{
    "folder": {{
      "@type": "chatFolder",
      "name": {{
        "@type": "chatFolderName",
        "text": {{"@type": "formattedText", "text": "{}", "entities": []}},
        "animate_custom_emoji": true
      }},
      "icon": {{"@type": "chatFolderIcon", "name": "Custom"}},
      "color_id": -1,
      "pinned_chat_ids": {},
      "included_chat_ids": {},
      "excluded_chat_ids": [],
      "exclude_muted": {},
      "exclude_read": {},
      "exclude_archived": {},
      "include_contacts": {},
      "include_non_contacts": {},
      "include_bots": {},
      "include_groups": {},
      "include_channels": {}
    }}
  }})",
      escaped_title, pin_json, inc_json, exc_muted ? "true" : "false",
      exc_read ? "true" : "false", exc_archived ? "true" : "false",
      inc_contacts ? "true" : "false", inc_non_contacts ? "true" : "false",
      inc_bots ? "true" : "false", inc_groups ? "true" : "false",
      inc_channels ? "true" : "false");

  auto res = client_->send_request("createChatFolder", payload, 10.0);
  if (!res) {
    return std::unexpected("Failed to create chat folder: " + res.error());
  }

  int32_t new_id = static_cast<int32_t>(res->get_int("id").value_or(0));

  if (options_.format == fmt::OutputFormat::Json ||
      options_.format == fmt::OutputFormat::JsonL) {
    std::cout << std::format(
                     R"({{"ok":true,"action":"create","id":{},"title":"{}"}})",
                     new_id, escaped_title)
              << "\n";
  } else {
    std::cout << std::format(
        "[INFO] Chat folder '{}' created successfully (ID: {})\n", title,
        new_id);
  }

  return 0;
}

std::expected<int, std::string>
App::cmd_folder_edit(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("folder", "edit");
    return 0;
  }

  if (args.empty()) {
    print_subcommand_help("folder", "edit");
    return std::unexpected("Usage: grm folder edit <folder_id> [options...]");
  }

  int32_t fid = 0;
  bool fid_set = false;
  std::string new_title;
  bool has_new_title = false;
  std::vector<int64_t> add_chats;
  std::vector<int64_t> remove_chats;
  std::vector<int64_t> pin_chats;
  std::vector<int64_t> unpin_chats;
  bool end_of_options = false;

  for (size_t i = 0; i < args.size(); ++i) {
    std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
    } else if (!end_of_options && (arg == "-t" || arg == "--title")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      new_title = args[++i];
      has_new_title = true;
    } else if (!end_of_options && arg.starts_with("--title=")) {
      new_title = std::string(arg.substr(8));
      has_new_title = true;
    } else if (!end_of_options && (arg == "-a" || arg == "--add-chat")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto cid = parse_int64(args[++i]);
      if (!cid) {
        return std::unexpected("Invalid chat ID: " + args[i]);
      }
      push_unique_id(add_chats, *cid);
    } else if (!end_of_options && arg.starts_with("--add-chat=")) {
      std::string_view val = arg.substr(11);
      auto cid = parse_int64(val);
      if (!cid) {
        return std::unexpected("Invalid chat ID: " + std::string(val));
      }
      push_unique_id(add_chats, *cid);
    } else if (!end_of_options && (arg == "-r" || arg == "--remove-chat")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto cid = parse_int64(args[++i]);
      if (!cid) {
        return std::unexpected("Invalid chat ID: " + args[i]);
      }
      push_unique_id(remove_chats, *cid);
    } else if (!end_of_options && arg.starts_with("--remove-chat=")) {
      std::string_view val = arg.substr(14);
      auto cid = parse_int64(val);
      if (!cid) {
        return std::unexpected("Invalid chat ID: " + std::string(val));
      }
      push_unique_id(remove_chats, *cid);
    } else if (!end_of_options && (arg == "-P" || arg == "--pin-chat")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto cid = parse_int64(args[++i]);
      if (!cid) {
        return std::unexpected("Invalid chat ID: " + args[i]);
      }
      push_unique_id(pin_chats, *cid);
    } else if (!end_of_options && arg.starts_with("--pin-chat=")) {
      std::string_view val = arg.substr(11);
      auto cid = parse_int64(val);
      if (!cid) {
        return std::unexpected("Invalid chat ID: " + std::string(val));
      }
      push_unique_id(pin_chats, *cid);
    } else if (!end_of_options && (arg == "-U" || arg == "--unpin-chat")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto cid = parse_int64(args[++i]);
      if (!cid) {
        return std::unexpected("Invalid chat ID: " + args[i]);
      }
      push_unique_id(unpin_chats, *cid);
    } else if (!end_of_options && arg.starts_with("--unpin-chat=")) {
      std::string_view val = arg.substr(13);
      auto cid = parse_int64(val);
      if (!cid) {
        return std::unexpected("Invalid chat ID: " + std::string(val));
      }
      push_unique_id(unpin_chats, *cid);
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int32(arg).has_value()) {
      return std::unexpected("Unknown option: " + std::string(arg));
    } else if (!fid_set) {
      auto fid_res = parse_int32(arg);
      if (!fid_res) {
        return std::unexpected(fid_res.error());
      }
      fid = *fid_res;
      fid_set = true;
    } else {
      return std::unexpected("Unexpected extra argument: " + args[i]);
    }
  }

  if (!fid_set) {
    print_subcommand_help("folder", "edit");
    return std::unexpected("Usage: grm folder edit <folder_id> [options...]");
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  // Fetch existing folder configuration first
  const std::string get_req = std::format(R"({{"chat_folder_id": {}}})", fid);
  auto curr_res = client_->send_request("getChatFolder", get_req, 5.0);
  if (!curr_res) {
    return std::unexpected(
        std::format("Folder ID {} not found: {}", fid, curr_res.error()));
  }

  std::string title =
      has_new_title ? new_title : extract_folder_title(*curr_res);
  if (title.empty()) {
    title = "Folder " + std::to_string(fid);
  }
  bool inc_groups = curr_res->get_bool("include_groups").value_or(false);
  bool inc_channels = curr_res->get_bool("include_channels").value_or(false);
  bool inc_bots = curr_res->get_bool("include_bots").value_or(false);
  bool inc_contacts = curr_res->get_bool("include_contacts").value_or(false);
  bool inc_non_contacts =
      curr_res->get_bool("include_non_contacts").value_or(false);
  bool exc_muted = curr_res->get_bool("exclude_muted").value_or(false);
  bool exc_read = curr_res->get_bool("exclude_read").value_or(false);
  bool exc_archived = curr_res->get_bool("exclude_archived").value_or(false);
  int64_t color_id = curr_res->get_int("color_id").value_or(-1);
  bool is_shareable = curr_res->get_bool("is_shareable").value_or(false);

  std::string icon_json = "null";
  if (auto icon_obj = curr_res->get_object("icon");
      icon_obj && !icon_obj->is_null()) {
    icon_json = icon_obj->to_string();
  }

  std::string name_json;
  if (!has_new_title) {
    if (auto name_obj = curr_res->get_object("name");
        name_obj && !name_obj->is_null()) {
      name_json = name_obj->to_string();
    }
  }
  const std::string escaped_title = escape_json_string(title);
  if (name_json.empty()) {
    bool animate = true;
    if (auto name_obj = curr_res->get_object("name")) {
      animate = name_obj->get_bool("animate_custom_emoji").value_or(true);
    }
    name_json = std::format(
        R"({{"@type": "chatFolderName", "text": {{"@type": "formattedText", "text": "{}", "entities": []}}, "animate_custom_emoji": {}}})",
        escaped_title, animate ? "true" : "false");
  }

  std::vector<int64_t> included_ids;
  std::vector<int64_t> pinned_ids;
  std::vector<int64_t> excluded_ids;

  for (const auto &val : curr_res->get_array("included_chat_ids")) {
    if (auto id = val.as_int64())
      push_unique_id(included_ids, *id);
  }
  for (const auto &val : curr_res->get_array("pinned_chat_ids")) {
    if (auto id = val.as_int64())
      push_unique_id(pinned_ids, *id);
  }
  for (const auto &val : curr_res->get_array("excluded_chat_ids")) {
    if (auto id = val.as_int64())
      push_unique_id(excluded_ids, *id);
  }

  for (int64_t cid : add_chats) {
    push_unique_id(included_ids, cid);
  }
  for (int64_t cid : remove_chats) {
    std::erase(included_ids, cid);
    std::erase(pinned_ids, cid);
  }
  for (int64_t cid : pin_chats) {
    push_unique_id(pinned_ids, cid);
  }
  for (int64_t cid : unpin_chats) {
    std::erase(pinned_ids, cid);
  }

  const std::string inc_json = join_ids_json(included_ids);
  const std::string pin_json = join_ids_json(pinned_ids);
  const std::string exc_json = join_ids_json(excluded_ids);

  const std::string payload = std::format(
      R"({{
    "chat_folder_id": {},
    "folder": {{
      "@type": "chatFolder",
      "name": {},
      "icon": {},
      "color_id": {},
      "is_shareable": {},
      "pinned_chat_ids": {},
      "included_chat_ids": {},
      "excluded_chat_ids": {},
      "exclude_muted": {},
      "exclude_read": {},
      "exclude_archived": {},
      "include_contacts": {},
      "include_non_contacts": {},
      "include_bots": {},
      "include_groups": {},
      "include_channels": {}
    }}
  }})",
      fid, name_json, icon_json, color_id, is_shareable ? "true" : "false",
      pin_json, inc_json, exc_json, exc_muted ? "true" : "false",
      exc_read ? "true" : "false", exc_archived ? "true" : "false",
      inc_contacts ? "true" : "false", inc_non_contacts ? "true" : "false",
      inc_bots ? "true" : "false", inc_groups ? "true" : "false",
      inc_channels ? "true" : "false");

  auto res = client_->send_request("editChatFolder", payload, 10.0);
  if (!res) {
    return std::unexpected("Failed to edit chat folder: " + res.error());
  }

  if (options_.format == fmt::OutputFormat::Json ||
      options_.format == fmt::OutputFormat::JsonL) {
    std::cout << std::format(
                     R"({{"ok":true,"action":"edit","id":{},"title":"{}"}})",
                     fid, escaped_title)
              << "\n";
  } else {
    std::cout << std::format(
        "[INFO] Chat folder ID {} ('{}') updated successfully\n", fid, title);
  }

  return 0;
}

std::expected<int, std::string>
App::cmd_folder_delete(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("folder", "delete");
    return 0;
  }

  if (args.empty()) {
    print_subcommand_help("folder", "delete");
    return std::unexpected("Usage: grm folder delete <folder_id>");
  }

  if (args.size() > 1) {
    const std::string &extra = args[1];
    if (extra.starts_with('-') && !parse_int32(extra).has_value()) {
      return std::unexpected("Unknown option: " + extra);
    }
    return std::unexpected("Unexpected extra argument: " + extra);
  }

  auto fid_res = parse_int32(args[0]);
  if (!fid_res) {
    return std::unexpected(fid_res.error());
  }
  int32_t fid = *fid_res;

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const std::string payload = std::format(R"({{"chat_folder_id": {}}})", fid);
  auto res = client_->send_request("deleteChatFolder", payload, 10.0);
  if (!res) {
    return std::unexpected(std::format("Failed to delete chat folder ID {}: {}",
                                       fid, res.error()));
  }

  if (options_.format == fmt::OutputFormat::Json ||
      options_.format == fmt::OutputFormat::JsonL) {
    std::cout << std::format(R"({{"ok":true,"action":"delete","id":{}}})", fid)
              << "\n";
  } else {
    std::cout << std::format("[INFO] Chat folder ID {} deleted successfully\n",
                             fid);
  }

  return 0;
}

std::expected<int, std::string>
App::cmd_folder_info(const std::vector<std::string> & /*args*/) {
  return fail(ExitCode::Error, "folder info is not implemented yet");
}

std::expected<int, std::string>
App::cmd_folder_invite(const std::vector<std::string> & /*args*/) {
  return fail(ExitCode::Error, "folder invite is not implemented yet");
}

} // namespace grm
