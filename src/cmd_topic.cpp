#include "grm/app.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/list_options.hpp"
#include "grm/logger.hpp"
#include <algorithm>
#include <charconv>
#include <format>
#include <iostream>
#include <regex>

namespace grm {

CommandSpec get_topic_spec() {
  return CommandSpec{
      "topic",
      "Manage supergroup forum topics",
      {SubcommandSpec{
           "ls",
           "[-n|--limit <N>] <supergroup_id>",
           "List forum topics in supergroup",
           {OptionSpec{"-n",
                       "--limit",
                       "<N>",
                       "Maximum topics to display (default: 100)",
                       {}},
            OptionSpec{
                "-h", "--help", "", "Show topic list help message", {}}}},
       SubcommandSpec{
           "create",
           "[-e|--emoji <id>] [--icon-color <color>] <supergroup_id> "
           "\"<name>\"",
           "Create a new forum topic in supergroup",
           {OptionSpec{
                "-e", "--emoji", "<id>", "Custom Telegram emoji icon ID", {}},
            OptionSpec{"",
                       "--icon-color",
                       "<color>",
                       "RGB icon color (e.g. 0x6FB9F0)",
                       {}},
            OptionSpec{
                "-h", "--help", "", "Show create topic help message", {}}}},
       SubcommandSpec{
           "info",
           "<supergroup_id> <topic_id>",
           "View topic metadata and settings",
           {OptionSpec{
               "-h", "--help", "", "Show topic info help message", {}}}},
       SubcommandSpec{
           "edit",
           "[-e|--emoji <id>] <supergroup_id> <topic_id> [\"<name>\"]",
           "Edit topic title or icon",
           {OptionSpec{
                "-e", "--emoji", "<id>", "Custom Telegram emoji icon ID", {}},
            OptionSpec{
                "-h", "--help", "", "Show edit topic help message", {}}}},
       SubcommandSpec{
           "close",
           "<supergroup_id> <topic_id>",
           "Close forum topic thread",
           {OptionSpec{"-h", "--help", "", "Show close help message", {}}}},
       SubcommandSpec{
           "reopen",
           "<supergroup_id> <topic_id>",
           "Reopen closed forum topic thread",
           {OptionSpec{"-h", "--help", "", "Show reopen help message", {}}}},
       SubcommandSpec{
           "pin",
           "<supergroup_id> <topic_id>",
           "Pin topic to top of topic list",
           {OptionSpec{"-h", "--help", "", "Show pin help message", {}}}},
       SubcommandSpec{
           "unpin",
           "<supergroup_id> <topic_id>",
           "Unpin topic from topic list",
           {OptionSpec{"-h", "--help", "", "Show unpin help message", {}}}},
       SubcommandSpec{
           "delete",
           "<supergroup_id> <topic_id>",
           "Delete topic and message thread history",
           {OptionSpec{
               "-h", "--help", "", "Show delete topic help message", {}}}}},
      {}};
}

static std::expected<int64_t, std::string> parse_int64(std::string_view str) {
  int64_t val = 0;
  auto [ptr, ec] = std::from_chars(str.data(), str.data() + str.size(), val);
  if (ec != std::errc{} || ptr != str.data() + str.size()) {
    return std::unexpected("Invalid integer: " + std::string(str));
  }
  return val;
}

static std::expected<int32_t, std::string> parse_color(std::string_view str) {
  int32_t val = 0;
  if (str.starts_with("0x") || str.starts_with("0X")) {
    str.remove_prefix(2);
    auto [ptr, ec] =
        std::from_chars(str.data(), str.data() + str.size(), val, 16);
    if (ec != std::errc{} || ptr != str.data() + str.size()) {
      return std::unexpected("Invalid hex color parameter: 0x" +
                             std::string(str));
    }
  } else {
    auto [ptr, ec] =
        std::from_chars(str.data(), str.data() + str.size(), val, 10);
    if (ec != std::errc{} || ptr != str.data() + str.size()) {
      return std::unexpected("Invalid color parameter: " + std::string(str));
    }
  }
  return val;
}

std::expected<int, std::string>
App::cmd_topic_ls(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("topic", "ls");
    return 0;
  }

  std::vector<std::string> positionals;
  auto opts_res = ListOptions::parse(args, positionals);
  if (!opts_res) {
    print_subcommand_help("topic", "ls");
    return std::unexpected(opts_res.error());
  }
  const auto &opts = *opts_res;

  if (positionals.empty()) {
    print_subcommand_help("topic", "ls");
    return std::unexpected(
        "Usage: grm topic ls <supergroup_id> [-n|--limit <N>] [--since "
        "<duration|date>] [-f|--filter <pattern>]...");
  }

  auto cid_res = parse_int64(positionals[0]);
  if (!cid_res) {
    return std::unexpected(cid_res.error());
  }
  const int64_t chat_id = *cid_res;

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  ensure_chat_loaded(chat_id);

  std::string topic_query;
  if (opts.has_filter && !opts.filter_patterns.empty()) {
    topic_query = opts.filter_patterns[0];
  }

  const std::string payload = std::format(
      R"({{
        "chat_id": {},
        "query": "{}",
        "offset_date": 0,
        "offset_message_id": 0,
        "offset_message_thread_id": 0,
        "limit": 100
      }})",
      chat_id, escape_json_string(topic_query));

  auto res = client_->send_request("getForumTopics", payload, 10.0);
  if (!res) {
    return std::unexpected("Failed to get forum topics: " + res.error());
  }

  auto topics = res->get_array("topics");
  std::vector<fmt::TopicItem> items;
  items.reserve(topics.size());

  for (const auto &t : topics) {
    log::debug("Topic JSON: " + t.to_string());
    int64_t thread_id = 0;
    std::string name;
    int64_t total_messages = t.get_int("total_message_count").value_or(0);
    int64_t last_message_date = 0;

    if (auto last_msg = t.get_object("last_message")) {
      last_message_date = last_msg->get_int("date").value_or(0);
    }

    if (auto info = t.get_object("info")) {
      if (auto tid = info->get_int("message_thread_id")) {
        thread_id = *tid;
      } else if (auto fid = info->get_int("forum_topic_id")) {
        thread_id = *fid;
      }
      name = info->get_string("name").value_or("");
    }

    if (thread_id == 0) {
      if (auto fid = t.get_int("forum_topic_id")) {
        thread_id = *fid;
      } else if (auto tid = t.get_int("message_thread_id")) {
        thread_id = *tid;
      }
    }

    if (name.empty()) {
      name = t.get_string("name").value_or("General");
    }

    if (last_message_date > 0 && !opts.matches_since(last_message_date)) {
      continue;
    }

    if (!opts.matches_filter_multi({name, std::to_string(thread_id)})) {
      continue;
    }

    int64_t custom_emoji_id = 0;
    int32_t icon_color = 0;
    if (auto info = t.get_object("info")) {
      if (auto icon = info->get_object("icon")) {
        if (auto custom_emoji = icon->get_object("custom_emoji")) {
          custom_emoji_id =
              custom_emoji->get_int("custom_emoji_id").value_or(0);
        }
        if (auto col = icon->get_int("color")) {
          icon_color = static_cast<int32_t>(*col);
        }
      }
    }

    items.push_back(fmt::TopicItem{.id = thread_id,
                                   .name = name,
                                   .message_count = total_messages,
                                   .custom_emoji_id = custom_emoji_id,
                                   .icon_color = icon_color,
                                   .last_message_date = last_message_date});
    if (items.size() >= static_cast<size_t>(opts.limit)) {
      break;
    }
  }

  if (opts.reverse_order) {
    std::ranges::reverse(items);
  }

  fmt::Formatter::render(items, "topic.ls", options_.format,
                         options_.color_mode, std::cout,
                         (options_.verbosity >= log::VerbosityLevel::Verbose));
  return 0;
}

std::expected<int, std::string>
App::cmd_topic_create(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("topic", "create");
    return 0;
  }

  int64_t icon_emoji_id = 0;
  int32_t icon_color = 0x6FB9F0; // Default Telegram topic blue
  std::vector<std::string> positional;
  for (size_t i = 0; i < args.size(); ++i) {
    std::string_view arg(args[i]);
    if ((arg == "-e" || arg == "--emoji" || arg == "--icon") &&
        i + 1 < args.size()) {
      auto eid = parse_int64(args[++i]);
      if (!eid) {
        return std::unexpected("Invalid emoji ID: " + args[i]);
      }
      icon_emoji_id = *eid;
    } else if (arg.starts_with("--emoji=")) {
      auto eid = parse_int64(arg.substr(8));
      if (!eid) {
        return std::unexpected("Invalid emoji ID: " +
                               std::string(arg.substr(8)));
      }
      icon_emoji_id = *eid;
    } else if (arg == "--icon-color" && i + 1 < args.size()) {
      auto col = parse_color(args[++i]);
      if (!col) {
        return std::unexpected(col.error());
      }
      icon_color = *col;
    } else if (arg.starts_with("--icon-color=")) {
      auto col = parse_color(arg.substr(13));
      if (!col) {
        return std::unexpected(col.error());
      }
      icon_color = *col;
    } else {
      positional.push_back(args[i]);
    }
  }

  if (positional.size() < 2) {
    print_subcommand_help("topic", "create");
    return std::unexpected(
        "Usage: grm topic create [-e|--emoji <id>] [--icon-color <color>] "
        "<supergroup_id> \"<topic_name>\"");
  }

  auto cid_res = parse_int64(positional[0]);
  if (!cid_res)
    return std::unexpected(cid_res.error());
  const std::string &name = positional[1];

  if (auto res = ensure_authenticated(); !res)
    return std::unexpected(res.error());
  ensure_chat_loaded(*cid_res);

  const std::string payload = std::format(
      R"({{
        "chat_id": {},
        "name": "{}",
        "is_name_implicit": false,
        "icon": {{
          "@type": "forumTopicIcon",
          "color": {},
          "custom_emoji_id": {}
        }}
      }})",
      *cid_res, escape_json_string(name), icon_color, icon_emoji_id);

  auto res = client_->send_request("createForumTopic", payload, 10.0);
  if (!res) {
    return std::unexpected("Failed to create topic: " + res.error());
  }

  grm::log::info("Forum topic created successfully: " + name);
  return 0;
}

std::expected<int, std::string>
App::cmd_topic_info(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("topic", "info");
    return 0;
  }

  if (args.size() < 2) {
    print_subcommand_help("topic", "info");
    return std::unexpected("Usage: grm topic info <supergroup_id> <topic_id>");
  }

  auto cid_res = parse_int64(args[0]);
  auto tid_res = parse_int64(args[1]);
  if (!cid_res || !tid_res)
    return std::unexpected("Invalid supergroup_id or topic_id");

  if (auto res = ensure_authenticated(); !res)
    return std::unexpected(res.error());
  ensure_chat_loaded(*cid_res);

  const std::string payload = std::format(
      R"({{
        "chat_id": {},
        "message_thread_id": {},
        "forum_topic_id": {}
      }})",
      *cid_res, *tid_res, *tid_res);

  auto res = client_->send_request("getForumTopic", payload, 5.0);
  if (!res) {
    return std::unexpected("Failed to get topic info: " + res.error());
  }

  std::cout << res->to_string() << '\n';
  return 0;
}

std::expected<int, std::string>
App::cmd_topic_edit(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("topic", "edit");
    return 0;
  }

  std::string icon_emoji_id = "0";
  bool has_icon = false;
  std::vector<std::string> positional;
  for (size_t i = 0; i < args.size(); ++i) {
    if ((args[i] == "-e" || args[i] == "--emoji" || args[i] == "--icon") &&
        i + 1 < args.size()) {
      icon_emoji_id = args[++i];
      has_icon = true;
    } else {
      positional.push_back(args[i]);
    }
  }

  if (positional.size() < 2) {
    print_subcommand_help("topic", "edit");
    return std::unexpected(
        "Usage: grm topic edit [-e|--emoji <custom_emoji_id>] <supergroup_id> "
        "<topic_id> [\"<new_name>\"]");
  }

  auto cid_res = parse_int64(positional[0]);
  auto tid_res = parse_int64(positional[1]);
  if (!cid_res || !tid_res)
    return std::unexpected("Invalid supergroup_id or topic_id");
  const std::string new_name = positional.size() >= 3 ? positional[2] : "";

  if (auto res = ensure_authenticated(); !res)
    return std::unexpected(res.error());

  const std::string payload = std::format(
      R"({{
        "chat_id": {},
        "message_thread_id": {},
        "forum_topic_id": {},
        "name": "{}",
        "edit_icon_custom_emoji": {},
        "icon_custom_emoji_id": "{}"
      }})",
      *cid_res, *tid_res, *tid_res, escape_json_string(new_name),
      has_icon ? "true" : "false", icon_emoji_id.empty() ? "0" : icon_emoji_id);

  auto res = client_->send_request("editForumTopic", payload, 10.0);
  if (!res) {
    return std::unexpected("Failed to edit topic: " + res.error());
  }

  grm::log::info("Forum topic updated successfully.");
  return 0;
}

std::expected<int, std::string>
App::cmd_topic_toggle_close(const std::vector<std::string> &args, bool close) {
  if (is_help_requested(args)) {
    print_subcommand_help("topic", close ? "close" : "reopen");
    return 0;
  }

  if (args.size() < 2) {
    print_subcommand_help("topic", close ? "close" : "reopen");
    return std::unexpected(
        "Usage: grm topic <close|reopen> <supergroup_id> <topic_id>");
  }

  auto cid_res = parse_int64(args[0]);
  auto tid_res = parse_int64(args[1]);
  if (!cid_res || !tid_res)
    return std::unexpected("Invalid supergroup_id or topic_id");

  if (auto res = ensure_authenticated(); !res)
    return std::unexpected(res.error());

  const std::string payload = std::format(
      R"({{
        "chat_id": {},
        "message_thread_id": {},
        "forum_topic_id": {},
        "is_closed": {}
      }})",
      *cid_res, *tid_res, *tid_res, close ? "true" : "false");

  auto res = client_->send_request("toggleForumTopicIsClosed", payload, 10.0);
  if (!res) {
    return std::unexpected("Failed to toggle topic closed state: " +
                           res.error());
  }

  grm::log::info("Forum topic closed state updated successfully.");
  return 0;
}

std::expected<int, std::string>
App::cmd_topic_toggle_pin(const std::vector<std::string> &args, bool pin) {
  if (is_help_requested(args)) {
    print_subcommand_help("topic", pin ? "pin" : "unpin");
    return 0;
  }

  if (args.size() < 2) {
    print_subcommand_help("topic", pin ? "pin" : "unpin");
    return std::unexpected(
        "Usage: grm topic <pin|unpin> <supergroup_id> <topic_id>");
  }

  auto cid_res = parse_int64(args[0]);
  auto tid_res = parse_int64(args[1]);
  if (!cid_res || !tid_res)
    return std::unexpected("Invalid supergroup_id or topic_id");

  if (auto res = ensure_authenticated(); !res)
    return std::unexpected(res.error());

  const std::string payload = std::format(
      R"({{
        "chat_id": {},
        "message_thread_id": {},
        "forum_topic_id": {},
        "is_pinned": {}
      }})",
      *cid_res, *tid_res, *tid_res, pin ? "true" : "false");

  auto res = client_->send_request("toggleForumTopicIsPinned", payload, 10.0);
  if (!res) {
    return std::unexpected("Failed to toggle topic pinned state: " +
                           res.error());
  }

  grm::log::info("Forum topic pin state updated successfully.");
  return 0;
}

std::expected<int, std::string>
App::cmd_topic_delete(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("topic", "delete");
    return 0;
  }

  if (args.size() < 2) {
    print_subcommand_help("topic", "delete");
    return std::unexpected(
        "Usage: grm topic delete <supergroup_id> <topic_id>");
  }

  auto cid_res = parse_int64(args[0]);
  auto tid_res = parse_int64(args[1]);
  if (!cid_res || !tid_res)
    return std::unexpected("Invalid supergroup_id or topic_id");

  if (auto res = ensure_authenticated(); !res)
    return std::unexpected(res.error());

  const std::string payload = std::format(
      R"({{
        "chat_id": {},
        "message_thread_id": {},
        "forum_topic_id": {}
      }})",
      *cid_res, *tid_res, *tid_res);

  auto res = client_->send_request("deleteForumTopic", payload, 10.0);
  if (!res) {
    return std::unexpected("Failed to delete topic: " + res.error());
  }

  grm::log::info("Forum topic deleted successfully.");
  return 0;
}

} // namespace grm
