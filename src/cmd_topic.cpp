#include "grm/app.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/list_options.hpp"
#include "grm/logger.hpp"
#include "grm/payloads.hpp"
#include "grm/string_utils.hpp"
#include <algorithm>
#include <charconv>
#include <format>
#include <iostream>
#include <regex>

namespace grm {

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

  if (opts.limit <= 0) {
    return std::unexpected("Invalid limit: must be greater than 0");
  }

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

  std::vector<fmt::TopicItem> items;
  int32_t offset_date = 0;
  int64_t offset_message_id = 0;
  int32_t offset_forum_topic_id = 0;
  const auto target_limit = static_cast<size_t>(opts.limit);

  while (items.size() < target_limit) {
    const std::string payload = std::format(
        R"({{
        "chat_id": {},
        "query": "",
        "offset_date": {},
        "offset_message_id": {},
        "offset_forum_topic_id": {},
        "limit": 100
      }})",
        chat_id, offset_date, offset_message_id, offset_forum_topic_id);

    auto res = client_->send_request("getForumTopics", payload, 10.0);
    if (!res) {
      if (items.empty()) {
        return std::unexpected("Failed to get forum topics: " + res.error());
      }
      break;
    }

    auto topics = res->get_array("topics");
    if (topics.empty()) {
      break;
    }

    for (const auto &t : topics) {
      if (items.size() >= target_limit) {
        break;
      }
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
          custom_emoji_id = icon->get_int("custom_emoji_id").value_or(0);
          if (custom_emoji_id == 0) {
            if (auto custom_emoji = icon->get_object("custom_emoji")) {
              custom_emoji_id =
                  custom_emoji->get_int("custom_emoji_id").value_or(0);
            }
          }
          if (auto col = icon->get_int("color")) {
            icon_color = static_cast<int32_t>(*col);
          }
        }
      }

      items.push_back(fmt::TopicItem{
          .id = thread_id,
          .name = name,
          .message_count = total_messages,
          .custom_emoji_id = custom_emoji_id,
          .icon_color = icon_color,
          .last_message_date = last_message_date,
      });
    }

    int32_t next_date =
        static_cast<int32_t>(res->get_int("next_offset_date").value_or(0));
    int64_t next_msg = res->get_int("next_offset_message_id").value_or(0);
    int32_t next_tid = static_cast<int32_t>(
        res->get_int("next_offset_forum_topic_id").value_or(0));
    if ((next_date == 0 && next_msg == 0 && next_tid == 0) ||
        (next_date == offset_date && next_msg == offset_message_id &&
         next_tid == offset_forum_topic_id)) {
      break;
    }
    offset_date = next_date;
    offset_message_id = next_msg;
    offset_forum_topic_id = next_tid;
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
  bool end_of_options = false;
  std::vector<std::string> positional;
  for (size_t i = 0; i < args.size(); ++i) {
    std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
    } else if (!end_of_options &&
               (arg == "-e" || arg == "--emoji" || arg == "--icon")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto eid = parse_int64(args[++i]);
      if (!eid) {
        return std::unexpected("Invalid emoji ID: " + args[i]);
      }
      icon_emoji_id = *eid;
    } else if (!end_of_options &&
               (arg.starts_with("--emoji=") || arg.starts_with("--icon="))) {
      std::string_view val = arg.substr(arg.find('=') + 1);
      auto eid = parse_int64(val);
      if (!eid) {
        return std::unexpected("Invalid emoji ID: " + std::string(val));
      }
      icon_emoji_id = *eid;
    } else if (!end_of_options && arg == "--icon-color") {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for --icon-color");
      }
      auto col = parse_color(args[++i]);
      if (!col) {
        return std::unexpected(col.error());
      }
      icon_color = *col;
    } else if (!end_of_options && arg.starts_with("--icon-color=")) {
      auto col = parse_color(arg.substr(13));
      if (!col) {
        return std::unexpected(col.error());
      }
      icon_color = *col;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return std::unexpected("Unknown option: " + std::string(arg));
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

  const std::string payload = payloads::build_create_topic_payload(
      *cid_res, name, icon_color, icon_emoji_id);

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

  int64_t icon_emoji_id = 0;
  bool has_icon = false;
  bool end_of_options = false;
  std::vector<std::string> positional;
  for (size_t i = 0; i < args.size(); ++i) {
    std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
    } else if (!end_of_options &&
               (arg == "-e" || arg == "--emoji" || arg == "--icon")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto eid = parse_int64(args[++i]);
      if (!eid) {
        return std::unexpected("Invalid emoji ID: " + args[i]);
      }
      icon_emoji_id = *eid;
      has_icon = true;
    } else if (!end_of_options &&
               (arg.starts_with("--emoji=") || arg.starts_with("--icon="))) {
      std::string_view val = arg.substr(arg.find('=') + 1);
      auto eid = parse_int64(val);
      if (!eid) {
        return std::unexpected("Invalid emoji ID: " + std::string(val));
      }
      icon_emoji_id = *eid;
      has_icon = true;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return std::unexpected("Unknown option: " + std::string(arg));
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
  ensure_chat_loaded(*cid_res);

  const std::string payload = payloads::build_edit_topic_payload(
      *cid_res, *tid_res, new_name, has_icon, icon_emoji_id);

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
  ensure_chat_loaded(*cid_res);

  const std::string payload =
      payloads::build_toggle_topic_close_payload(*cid_res, *tid_res, close);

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
  ensure_chat_loaded(*cid_res);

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
  ensure_chat_loaded(*cid_res);

  const std::string payload =
      payloads::build_delete_topic_payload(*cid_res, *tid_res);

  auto res = client_->send_request("deleteForumTopic", payload, 10.0);
  if (!res) {
    return std::unexpected("Failed to delete topic: " + res.error());
  }

  grm::log::info("Forum topic deleted successfully.");
  return 0;
}

std::expected<int, std::string>
App::cmd_topic_link(const std::vector<std::string> & /*args*/) {
  return fail(ExitCode::Error, "topic link is not implemented yet");
}

} // namespace grm
