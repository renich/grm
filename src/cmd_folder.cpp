#include "grm/app.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/logger.hpp"
#include "grm/string_utils.hpp"
#include <charconv>
#include <format>
#include <iostream>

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

static void append_csv_ids(std::string_view raw, std::vector<int64_t> &out) {
  while (!raw.empty()) {
    auto pos = raw.find(',');
    std::string_view token =
        (pos == std::string_view::npos) ? raw : raw.substr(0, pos);
    token = trim(token);
    if (!token.empty()) {
      if (auto cid = parse_int64(token)) {
        out.push_back(*cid);
      }
    }
    if (pos == std::string_view::npos) {
      break;
    }
    raw.remove_prefix(pos + 1);
  }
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

  std::string title = args[0];
  bool inc_groups = false;
  bool inc_channels = false;
  bool inc_bots = false;
  bool inc_contacts = false;
  bool inc_non_contacts = false;
  bool exc_muted = false;
  bool exc_read = false;
  bool exc_archived = false;

  std::vector<int64_t> included_ids;
  std::vector<int64_t> pinned_ids;

  for (size_t i = 1; i < args.size(); ++i) {
    const auto &arg = args[i];
    if (arg == "-g" || arg == "--include-groups") {
      inc_groups = true;
    } else if (arg == "-c" || arg == "--include-channels") {
      inc_channels = true;
    } else if (arg == "-b" || arg == "--include-bots") {
      inc_bots = true;
    } else if (arg == "-C" || arg == "--include-contacts") {
      inc_contacts = true;
    } else if (arg == "-N" || arg == "--include-non-contacts") {
      inc_non_contacts = true;
    } else if (arg == "--exclude-muted") {
      exc_muted = true;
    } else if (arg == "--exclude-read") {
      exc_read = true;
    } else if (arg == "--exclude-archived") {
      exc_archived = true;
    } else if ((arg == "-i" || arg == "--include-chats") &&
               i + 1 < args.size()) {
      append_csv_ids(args[++i], included_ids);
    } else if ((arg == "-p" || arg == "--pinned-chats") &&
               i + 1 < args.size()) {
      append_csv_ids(args[++i], pinned_ids);
    }
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  std::string inc_json = "[";
  for (size_t i = 0; i < included_ids.size(); ++i) {
    if (i > 0)
      inc_json += ",";
    inc_json += std::to_string(included_ids[i]);
  }
  inc_json += "]";

  std::string pin_json = "[";
  for (size_t i = 0; i < pinned_ids.size(); ++i) {
    if (i > 0)
      pin_json += ",";
    pin_json += std::to_string(pinned_ids[i]);
  }
  pin_json += "]";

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
      "title": "{}",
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
      escaped_title, escaped_title, pin_json, inc_json,
      exc_muted ? "true" : "false", exc_read ? "true" : "false",
      exc_archived ? "true" : "false", inc_contacts ? "true" : "false",
      inc_non_contacts ? "true" : "false", inc_bots ? "true" : "false",
      inc_groups ? "true" : "false", inc_channels ? "true" : "false");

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

  auto fid_res = parse_int32(args[0]);
  if (!fid_res) {
    return std::unexpected(fid_res.error());
  }
  int32_t fid = *fid_res;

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

  std::string title = extract_folder_title(*curr_res);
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

  std::vector<int64_t> included_ids;
  std::vector<int64_t> pinned_ids;
  std::vector<int64_t> excluded_ids;

  for (const auto &val : curr_res->get_array("included_chat_ids")) {
    if (auto id = val.as_int64())
      included_ids.push_back(*id);
  }
  for (const auto &val : curr_res->get_array("pinned_chat_ids")) {
    if (auto id = val.as_int64())
      pinned_ids.push_back(*id);
  }
  for (const auto &val : curr_res->get_array("excluded_chat_ids")) {
    if (auto id = val.as_int64())
      excluded_ids.push_back(*id);
  }

  for (size_t i = 1; i < args.size(); ++i) {
    const auto &arg = args[i];
    if ((arg == "-t" || arg == "--title") && i + 1 < args.size()) {
      title = args[++i];
    } else if ((arg == "-a" || arg == "--add-chat") && i + 1 < args.size()) {
      if (auto cid = parse_int64(args[++i]))
        included_ids.push_back(*cid);
    } else if ((arg == "-r" || arg == "--remove-chat") && i + 1 < args.size()) {
      if (auto cid = parse_int64(args[++i])) {
        std::erase(included_ids, *cid);
        std::erase(pinned_ids, *cid);
      }
    } else if ((arg == "-P" || arg == "--pin-chat") && i + 1 < args.size()) {
      if (auto cid = parse_int64(args[++i]))
        pinned_ids.push_back(*cid);
    } else if ((arg == "-U" || arg == "--unpin-chat") && i + 1 < args.size()) {
      if (auto cid = parse_int64(args[++i]))
        std::erase(pinned_ids, *cid);
    }
  }

  std::string inc_json = "[";
  for (size_t i = 0; i < included_ids.size(); ++i) {
    if (i > 0)
      inc_json += ",";
    inc_json += std::to_string(included_ids[i]);
  }
  inc_json += "]";

  std::string pin_json = "[";
  for (size_t i = 0; i < pinned_ids.size(); ++i) {
    if (i > 0)
      pin_json += ",";
    pin_json += std::to_string(pinned_ids[i]);
  }
  pin_json += "]";

  std::string exc_json = "[";
  for (size_t i = 0; i < excluded_ids.size(); ++i) {
    if (i > 0)
      exc_json += ",";
    exc_json += std::to_string(excluded_ids[i]);
  }
  exc_json += "]";

  const std::string escaped_title = escape_json_string(title);
  const std::string payload = std::format(
      R"({{
    "chat_folder_id": {},
    "folder": {{
      "@type": "chatFolder",
      "name": {{
        "@type": "chatFolderName",
        "text": {{"@type": "formattedText", "text": "{}", "entities": []}},
        "animate_custom_emoji": true
      }},
      "title": "{}",
      "icon": {{"@type": "chatFolderIcon", "name": "Custom"}},
      "color_id": -1,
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
      fid, escaped_title, escaped_title, pin_json, inc_json, exc_json,
      exc_muted ? "true" : "false", exc_read ? "true" : "false",
      exc_archived ? "true" : "false", inc_contacts ? "true" : "false",
      inc_non_contacts ? "true" : "false", inc_bots ? "true" : "false",
      inc_groups ? "true" : "false", inc_channels ? "true" : "false");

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

} // namespace grm
