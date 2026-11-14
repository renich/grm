#include "grm/app.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/list_options.hpp"
#include "grm/logger.hpp"
#include "grm/payloads.hpp"
#include "grm/string_utils.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace grm {

namespace {

// TDLib 1.8.70 limits forumTopicIcon.color to Telegram's 6 palette RGB
// integers.
constexpr std::array<int32_t, 6> kAllowedTopicIconColors = {
    0x6FB9F0, // Blue
    0xFFD67E, // Yellow
    0xCB86DB, // Purple
    0x8EEE98, // Green
    0xFF93B2, // Pink
    0xFB6F5F, // Red
};

[[nodiscard]] fmt::RenderOptions make_render_options(const CliOptions &opts) {
  return {
      .format = opts.format,
      .color_mode = opts.color_mode,
      .verbose = (opts.verbosity >= log::VerbosityLevel::Verbose),
      .pretty = opts.pretty,
      .fields = opts.fields,
  };
}

[[nodiscard]] std::expected<int32_t, std::string>
parse_topic_icon_color(std::string_view str) {
  if (str.empty()) {
    return std::unexpected("Icon color cannot be empty");
  }
  int32_t val = 0;
  if (str.starts_with("0x") || str.starts_with("0X") || str.starts_with('#')) {
    std::string_view hex = str.starts_with('#') ? str.substr(1) : str.substr(2);
    if (hex.empty()) {
      return std::unexpected("Invalid hex color parameter: " +
                             std::string(str));
    }
    auto [ptr, ec] =
        std::from_chars(hex.data(), hex.data() + hex.size(), val, 16);
    if (ec != std::errc{} || ptr != hex.data() + hex.size()) {
      return std::unexpected("Invalid hex color parameter: " +
                             std::string(str));
    }
  } else {
    auto [ptr, ec] =
        std::from_chars(str.data(), str.data() + str.size(), val, 10);
    if (ec != std::errc{} || ptr != str.data() + str.size()) {
      return std::unexpected("Invalid color parameter: " + std::string(str));
    }
  }

  if (std::ranges::find(kAllowedTopicIconColors, val) ==
      kAllowedTopicIconColors.end()) {
    return std::unexpected(std::format(
        "Unsupported topic icon color 0x{:06X}; allowed TDLib colors: "
        "0x6FB9F0, 0xFFD67E, 0xCB86DB, 0x8EEE98, 0xFF93B2, 0xFB6F5F",
        val));
  }
  return val;
}

struct TopicIds {
  int64_t chat_id{0};
  int64_t topic_id{0};
};

[[nodiscard]] std::expected<TopicIds, std::string>
parse_chat_and_topic_ids(const std::vector<std::string> &args,
                         std::string_view usage) {
  if (args.size() < 2) {
    return std::unexpected(std::string(usage));
  }
  if (args.size() > 2) {
    if (args[2].starts_with('-') && !parse_int64(args[2]).has_value()) {
      return std::unexpected("Unknown option: " + args[2]);
    }
    return std::unexpected("Unexpected extra argument: " + args[2]);
  }
  auto cid_res = parse_int64(args[0]);
  auto tid_res = parse_int64(args[1]);
  if (!cid_res || !tid_res || *tid_res <= 0) {
    return std::unexpected("Invalid supergroup_id or topic_id");
  }
  return TopicIds{.chat_id = *cid_res, .topic_id = *tid_res};
}

struct TopicCursor {
  int32_t date{0};
  int64_t message_id{0};
  int32_t topic_id{0};
};

// Parse one TDLib forumTopic JSON object and apply ListOptions filters.
std::optional<fmt::TopicItem> parse_topic_item(const JsonValue &t,
                                               const ListOptions &opts) {
  log::debug("Topic JSON: " + t.to_string());

  int64_t topic_id = t.get_int("forum_topic_id").value_or(0);
  std::string name;
  int64_t custom_emoji_id = 0;
  int32_t icon_color = 0;

  if (auto info = t.get_object("info")) {
    if (auto fid = info->get_int("forum_topic_id")) {
      topic_id = *fid;
    }
    name = info->get_string("name").value_or("");
    if (auto icon = info->get_object("icon")) {
      custom_emoji_id = icon->get_int("custom_emoji_id").value_or(0);
      if (auto col = icon->get_int("color")) {
        icon_color = static_cast<int32_t>(*col);
      }
    }
  }
  if (name.empty()) {
    name = t.get_string("name").value_or("General");
  }

  const int64_t total_messages = t.get_int("total_message_count").value_or(0);
  const int64_t unread_count = t.get_int("unread_count").value_or(0);
  int64_t last_message_date = 0;
  if (auto last_msg = t.get_object("last_message")) {
    last_message_date = last_msg->get_int("date").value_or(0);
  }

  if (opts.unread_only && unread_count <= 0) {
    return std::nullopt;
  }
  if ((opts.since_timestamp > 0 || opts.until_timestamp > 0) &&
      !opts.matches_time_range(last_message_date)) {
    return std::nullopt;
  }
  if (!opts.matches_filter_multi({name, std::to_string(topic_id)})) {
    return std::nullopt;
  }

  return fmt::TopicItem{
      .id = topic_id,
      .name = name,
      .message_count = total_messages,
      .custom_emoji_id = custom_emoji_id,
      .icon_color = icon_color,
      .last_message_date = last_message_date,
  };
}

// Paginate getForumTopics until target_limit is satisfied or cursor stalls.
std::expected<std::vector<fmt::TopicItem>, std::string>
collect_forum_topics(TdClient &client, int64_t chat_id,
                     const ListOptions &opts) {
  std::vector<fmt::TopicItem> items;
  TopicCursor cursor;
  const auto target_limit = static_cast<size_t>(opts.limit);
  const bool defer_limit = opts.sort_explicit || opts.reverse_order;

  while (defer_limit || items.size() < target_limit) {
    const std::string payload = std::format(
        R"({{
        "chat_id": {},
        "query": "",
        "offset_date": {},
        "offset_message_id": {},
        "offset_forum_topic_id": {},
        "limit": 100
      }})",
        chat_id, cursor.date, cursor.message_id, cursor.topic_id);

    auto res = client.send_request("getForumTopics", payload, 10.0);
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
      if (!defer_limit && items.size() >= target_limit) {
        break;
      }
      if (auto parsed = parse_topic_item(t, opts)) {
        items.push_back(std::move(*parsed));
      }
    }

    const TopicCursor next{
        .date =
            static_cast<int32_t>(res->get_int("next_offset_date").value_or(0)),
        .message_id = res->get_int("next_offset_message_id").value_or(0),
        .topic_id = static_cast<int32_t>(
            res->get_int("next_offset_forum_topic_id").value_or(0)),
    };
    if ((next.date == 0 && next.message_id == 0 && next.topic_id == 0) ||
        (next.date == cursor.date && next.message_id == cursor.message_id &&
         next.topic_id == cursor.topic_id)) {
      break;
    }
    cursor = next;
  }

  return items;
}

} // namespace

std::expected<int, std::string>
App::cmd_topic_ls(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("topic", "ls");
    return 0;
  }

  std::vector<std::string> positionals;
  auto opts_res = ListOptions::parse(args, positionals);
  if (!opts_res) {
    return fail(ExitCode::Usage, opts_res.error());
  }
  const auto &opts = *opts_res;

  if (opts.limit <= 0) {
    return fail(ExitCode::Usage, "Invalid limit: must be greater than 0");
  }
  if (positionals.empty()) {
    return fail(ExitCode::Usage,
                "Usage: grm topic ls <supergroup_id> [-n|--limit <N>] "
                "[--since <duration|date>] [--unread] [--sort <asc|desc>] "
                "[-f|--filter <pattern>]...");
  }
  if (positionals.size() > 1) {
    return fail(ExitCode::Usage,
                "Unexpected extra argument: " + positionals[1]);
  }

  auto cid_res = parse_int64(positionals[0]);
  if (!cid_res) {
    return fail(ExitCode::Usage, cid_res.error());
  }
  const int64_t chat_id = *cid_res;

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }
  ensure_chat_loaded(chat_id);

  auto collected = collect_forum_topics(*client_, chat_id, opts);
  if (!collected) {
    return fail(ExitCode::TdError, collected.error());
  }
  auto items = std::move(*collected);

  if (opts.sort_explicit) {
    std::ranges::stable_sort(
        items, [&](const fmt::TopicItem &a, const fmt::TopicItem &b) {
          if (opts.sort_order == SortOrder::Asc) {
            return a.last_message_date < b.last_message_date;
          }
          return a.last_message_date > b.last_message_date;
        });
  } else if (opts.reverse_order) {
    std::ranges::reverse(items);
  }

  const auto target_limit = static_cast<size_t>(opts.limit);
  if (items.size() > target_limit) {
    items.resize(target_limit);
  }

  fmt::Formatter::render(items, "topic.ls", options_.format,
                         options_.color_mode, std::cout,
                         (options_.verbosity >= log::VerbosityLevel::Verbose),
                         options_.pretty, options_.fields);
  return 0;
}

std::expected<int, std::string>
App::cmd_topic_create(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("topic", "create");
    return 0;
  }

  int64_t icon_emoji_id = 0;
  int32_t icon_color = 0x6FB9F0;
  bool end_of_options = false;
  std::vector<std::string> positional;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
    } else if (!end_of_options &&
               (arg == "-e" || arg == "--emoji" || arg == "--icon")) {
      if (i + 1 >= args.size()) {
        return fail(ExitCode::Usage,
                    std::format("Missing value for {}", std::string(arg)));
      }
      auto eid = parse_int64(args[++i]);
      if (!eid) {
        return fail(ExitCode::Usage, "Invalid emoji ID: " + args[i]);
      }
      icon_emoji_id = *eid;
    } else if (!end_of_options &&
               (arg.starts_with("--emoji=") || arg.starts_with("--icon="))) {
      const std::string_view val = arg.substr(arg.find('=') + 1);
      auto eid = parse_int64(val);
      if (!eid) {
        return fail(ExitCode::Usage, "Invalid emoji ID: " + std::string(val));
      }
      icon_emoji_id = *eid;
    } else if (!end_of_options && arg == "--icon-color") {
      if (i + 1 >= args.size()) {
        return fail(ExitCode::Usage, "Missing value for --icon-color");
      }
      auto col = parse_topic_icon_color(args[++i]);
      if (!col) {
        return fail(ExitCode::Usage, col.error());
      }
      icon_color = *col;
    } else if (!end_of_options && arg.starts_with("--icon-color=")) {
      auto col = parse_topic_icon_color(arg.substr(13));
      if (!col) {
        return fail(ExitCode::Usage, col.error());
      }
      icon_color = *col;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return fail(ExitCode::Usage, "Unknown option: " + std::string(arg));
    } else {
      positional.push_back(args[i]);
    }
  }

  if (positional.size() < 2) {
    return fail(
        ExitCode::Usage,
        "Usage: grm topic create [-e|--emoji <id>] [--icon-color <color>] "
        "<supergroup_id> \"<topic_name>\"");
  }
  if (positional.size() > 2) {
    return fail(ExitCode::Usage, "Unexpected extra argument: " + positional[2]);
  }

  auto cid_res = parse_int64(positional[0]);
  if (!cid_res) {
    return fail(ExitCode::Usage, cid_res.error());
  }
  const int64_t chat_id = *cid_res;
  const std::string &name = positional[1];
  if (name.empty()) {
    return fail(ExitCode::Usage, "Topic name cannot be empty");
  }

  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(chat_id), true},
      {"name", name, false},
      {"icon_color", std::format("0x{:06X}", icon_color), false},
      {"icon_emoji_id", std::to_string(icon_emoji_id), true},
  };

  if (options_.dry_run) {
    fmt::Formatter::print_mutation_result(
        fmt::MutationResult{
            .status = "dry_run",
            .action = "topic.create",
            .message = std::format("Would create forum topic '{}' in chat {}",
                                   name, chat_id),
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

  const std::string payload = payloads::build_create_topic_payload(
      chat_id, name, icon_color, icon_emoji_id);
  auto res = client_->send_request("createForumTopic", payload, 10.0);
  if (!res) {
    return fail(ExitCode::TdError, "Failed to create topic: " + res.error());
  }

  if (auto fid = res->get_int("forum_topic_id")) {
    details.push_back({"forum_topic_id", std::to_string(*fid), true});
  }
  fmt::Formatter::print_mutation_result(
      fmt::MutationResult{
          .status = "success",
          .action = "topic.create",
          .message =
              std::format("Created forum topic '{}' in chat {}", name, chat_id),
          .details = std::move(details),
          .dry_run = false,
      },
      make_render_options(options_), std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_topic_info(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("topic", "info");
    return 0;
  }

  auto ids_res = parse_chat_and_topic_ids(
      args, "Usage: grm topic info <supergroup_id> <topic_id>");
  if (!ids_res) {
    return fail(ExitCode::Usage, ids_res.error());
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }
  ensure_chat_loaded(ids_res->chat_id);

  const std::string payload =
      std::format(R"({{"chat_id": {}, "forum_topic_id": {}}})",
                  ids_res->chat_id, ids_res->topic_id);
  auto res = client_->send_request("getForumTopic", payload, 5.0);
  if (!res) {
    return fail(ExitCode::TdError, "Failed to get topic info: " + res.error());
  }

  std::string name;
  int32_t icon_color = 0;
  int64_t custom_emoji_id = 0;
  int64_t creation_date = 0;
  bool is_general = false;
  bool is_closed = false;
  bool is_hidden = false;
  bool is_outgoing = false;

  if (auto info = res->get_object("info")) {
    name = info->get_string("name").value_or("");
    creation_date = info->get_int("creation_date").value_or(0);
    is_general = info->get_bool("is_general").value_or(false);
    is_closed = info->get_bool("is_closed").value_or(false);
    is_hidden = info->get_bool("is_hidden").value_or(false);
    is_outgoing = info->get_bool("is_outgoing").value_or(false);
    if (auto icon = info->get_object("icon")) {
      icon_color = static_cast<int32_t>(icon->get_int("color").value_or(0));
      custom_emoji_id = icon->get_int("custom_emoji_id").value_or(0);
    }
  }

  std::vector<fmt::InfoField> fields = {
      {"chat_id", "Chat ID", std::to_string(ids_res->chat_id), true},
      {"forum_topic_id", "Topic ID", std::to_string(ids_res->topic_id), true},
      {"name", "Name", name, false},
      {"is_closed", "Closed", is_closed ? "true" : "false", true},
      {
          "is_pinned",
          "Pinned",
          res->get_bool("is_pinned").value_or(false) ? "true" : "false",
          true,
      },
      {"is_general", "General", is_general ? "true" : "false", true},
      {"is_hidden", "Hidden", is_hidden ? "true" : "false", true},
      {"is_outgoing", "Outgoing", is_outgoing ? "true" : "false", true},
      {
          "unread_count",
          "Unread Count",
          std::to_string(res->get_int("unread_count").value_or(0)),
          true,
      },
      {
          "unread_mention_count",
          "Unread Mentions",
          std::to_string(res->get_int("unread_mention_count").value_or(0)),
          true,
      },
      {"icon_color", "Icon Color", std::format("0x{:06X}", icon_color), false},
      {"icon_emoji_id", "Icon Emoji ID", std::to_string(custom_emoji_id), true},
      {
          "created_at",
          "Created At",
          creation_date > 0 ? fmt::format_iso8601(creation_date) : "",
          false,
      },
  };

  fmt::Formatter::print_key_value(fields, make_render_options(options_),
                                  std::cout);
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
  std::string new_name;
  bool has_name_flag = false;
  bool end_of_options = false;
  std::vector<std::string> positional;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
    } else if (!end_of_options &&
               (arg == "--icon-color" || arg.starts_with("--icon-color="))) {
      // TDLib 1.8.70 editForumTopic schema exposes name and custom emoji only.
      return fail(ExitCode::Usage,
                  "TDLib editForumTopic does not support changing --icon-color "
                  "after creation");
    } else if (!end_of_options &&
               (arg == "-e" || arg == "--emoji" || arg == "--icon")) {
      if (i + 1 >= args.size()) {
        return fail(ExitCode::Usage,
                    std::format("Missing value for {}", std::string(arg)));
      }
      auto eid = parse_int64(args[++i]);
      if (!eid) {
        return fail(ExitCode::Usage, "Invalid emoji ID: " + args[i]);
      }
      icon_emoji_id = *eid;
      has_icon = true;
    } else if (!end_of_options &&
               (arg.starts_with("--emoji=") || arg.starts_with("--icon="))) {
      const std::string_view val = arg.substr(arg.find('=') + 1);
      auto eid = parse_int64(val);
      if (!eid) {
        return fail(ExitCode::Usage, "Invalid emoji ID: " + std::string(val));
      }
      icon_emoji_id = *eid;
      has_icon = true;
    } else if (!end_of_options && arg == "--name") {
      if (i + 1 >= args.size()) {
        return fail(ExitCode::Usage, "Missing value for --name");
      }
      new_name = args[++i];
      has_name_flag = true;
    } else if (!end_of_options && arg.starts_with("--name=")) {
      new_name = std::string(arg.substr(7));
      has_name_flag = true;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return fail(ExitCode::Usage, "Unknown option: " + std::string(arg));
    } else {
      positional.push_back(args[i]);
    }
  }

  if (positional.size() < 2) {
    return fail(
        ExitCode::Usage,
        "Usage: grm topic edit [-e|--emoji <custom_emoji_id>] [--name <name>] "
        "<supergroup_id> <topic_id> [\"<new_name>\"]");
  }
  if (positional.size() > 3) {
    return fail(ExitCode::Usage, "Unexpected extra argument: " + positional[3]);
  }
  if (!has_name_flag && positional.size() == 3) {
    new_name = positional[2];
  } else if (has_name_flag && positional.size() == 3) {
    return fail(ExitCode::Usage,
                "Cannot specify both --name and positional <new_name>");
  }

  auto cid_res = parse_int64(positional[0]);
  auto tid_res = parse_int64(positional[1]);
  if (!cid_res || !tid_res || *tid_res <= 0) {
    return fail(ExitCode::Usage, "Invalid supergroup_id or topic_id");
  }
  if (new_name.empty() && !has_icon) {
    return fail(ExitCode::Usage,
                "Specify a new name or --emoji to edit the topic");
  }

  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(*cid_res), true},
      {"forum_topic_id", std::to_string(*tid_res), true},
      {"name", new_name, false},
      {"edit_icon_custom_emoji", has_icon ? "true" : "false", true},
      {"icon_custom_emoji_id", std::to_string(icon_emoji_id), true},
  };

  const fmt::RenderOptions render_opts = make_render_options(options_);
  if (options_.dry_run) {
    fmt::Formatter::print_mutation_result(
        fmt::MutationResult{
            .status = "dry_run",
            .action = "topic.edit",
            .message = std::format("Would edit forum topic {} in chat {}",
                                   *tid_res, *cid_res),
            .details = std::move(details),
            .dry_run = true,
        },
        render_opts, std::cout);
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }
  ensure_chat_loaded(*cid_res);

  const std::string payload = payloads::build_edit_topic_payload(
      *cid_res, *tid_res, new_name, has_icon, icon_emoji_id);
  if (auto res = client_->send_request("editForumTopic", payload, 10.0); !res) {
    return fail(ExitCode::TdError, "Failed to edit topic: " + res.error());
  }

  fmt::Formatter::print_mutation_result(
      fmt::MutationResult{
          .status = "success",
          .action = "topic.edit",
          .message = std::format("Updated forum topic {} in chat {}", *tid_res,
                                 *cid_res),
          .details = std::move(details),
          .dry_run = false,
      },
      render_opts, std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_topic_toggle_close(const std::vector<std::string> &args, bool close) {
  if (is_help_requested(args)) {
    print_subcommand_help("topic", close ? "close" : "reopen");
    return 0;
  }

  auto ids_res = parse_chat_and_topic_ids(
      args, "Usage: grm topic <close|reopen> <supergroup_id> <topic_id>");
  if (!ids_res) {
    return fail(ExitCode::Usage, ids_res.error());
  }

  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(ids_res->chat_id), true},
      {"forum_topic_id", std::to_string(ids_res->topic_id), true},
      {"is_closed", close ? "true" : "false", true},
  };
  const std::string action = close ? "topic.close" : "topic.reopen";
  const fmt::RenderOptions render_opts = make_render_options(options_);

  if (options_.dry_run) {
    fmt::Formatter::print_mutation_result(
        fmt::MutationResult{
            .status = "dry_run",
            .action = action,
            .message = std::format("Would {} topic {} in chat {}",
                                   close ? "close" : "reopen",
                                   ids_res->topic_id, ids_res->chat_id),
            .details = std::move(details),
            .dry_run = true,
        },
        render_opts, std::cout);
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }
  ensure_chat_loaded(ids_res->chat_id);

  const std::string payload = payloads::build_toggle_topic_close_payload(
      ids_res->chat_id, ids_res->topic_id, close);
  if (auto res =
          client_->send_request("toggleForumTopicIsClosed", payload, 10.0);
      !res) {
    return fail(ExitCode::TdError,
                "Failed to toggle topic closed state: " + res.error());
  }

  fmt::Formatter::print_mutation_result(
      fmt::MutationResult{
          .status = "success",
          .action = action,
          .message = std::format("{} topic {} in chat {}",
                                 close ? "Closed" : "Reopened",
                                 ids_res->topic_id, ids_res->chat_id),
          .details = std::move(details),
          .dry_run = false,
      },
      render_opts, std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_topic_toggle_pin(const std::vector<std::string> &args, bool pin) {
  if (is_help_requested(args)) {
    print_subcommand_help("topic", pin ? "pin" : "unpin");
    return 0;
  }

  auto ids_res = parse_chat_and_topic_ids(
      args, "Usage: grm topic <pin|unpin> <supergroup_id> <topic_id>");
  if (!ids_res) {
    return fail(ExitCode::Usage, ids_res.error());
  }

  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(ids_res->chat_id), true},
      {"forum_topic_id", std::to_string(ids_res->topic_id), true},
      {"is_pinned", pin ? "true" : "false", true},
  };
  const std::string action = pin ? "topic.pin" : "topic.unpin";
  const fmt::RenderOptions render_opts = make_render_options(options_);

  if (options_.dry_run) {
    fmt::Formatter::print_mutation_result(
        fmt::MutationResult{
            .status = "dry_run",
            .action = action,
            .message = std::format("Would {} topic {} in chat {}",
                                   pin ? "pin" : "unpin", ids_res->topic_id,
                                   ids_res->chat_id),
            .details = std::move(details),
            .dry_run = true,
        },
        render_opts, std::cout);
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }
  ensure_chat_loaded(ids_res->chat_id);

  const std::string payload =
      std::format(R"({{"chat_id": {}, "forum_topic_id": {}, "is_pinned": {}}})",
                  ids_res->chat_id, ids_res->topic_id, pin ? "true" : "false");
  if (auto res =
          client_->send_request("toggleForumTopicIsPinned", payload, 10.0);
      !res) {
    return fail(ExitCode::TdError,
                "Failed to toggle topic pinned state: " + res.error());
  }

  fmt::Formatter::print_mutation_result(
      fmt::MutationResult{
          .status = "success",
          .action = action,
          .message =
              std::format("{} topic {} in chat {}", pin ? "Pinned" : "Unpinned",
                          ids_res->topic_id, ids_res->chat_id),
          .details = std::move(details),
          .dry_run = false,
      },
      render_opts, std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_topic_delete(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("topic", "delete");
    return 0;
  }

  auto ids_res = parse_chat_and_topic_ids(
      args, "Usage: grm topic delete <supergroup_id> <topic_id>");
  if (!ids_res) {
    return fail(ExitCode::Usage, ids_res.error());
  }

  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(ids_res->chat_id), true},
      {"forum_topic_id", std::to_string(ids_res->topic_id), true},
  };
  const fmt::RenderOptions render_opts = make_render_options(options_);

  if (options_.dry_run) {
    fmt::Formatter::print_mutation_result(
        fmt::MutationResult{
            .status = "dry_run",
            .action = "topic.delete",
            .message = std::format("Would delete topic {} in chat {}",
                                   ids_res->topic_id, ids_res->chat_id),
            .details = std::move(details),
            .dry_run = true,
        },
        render_opts, std::cout);
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }
  ensure_chat_loaded(ids_res->chat_id);

  const std::string payload =
      payloads::build_delete_topic_payload(ids_res->chat_id, ids_res->topic_id);
  if (auto res = client_->send_request("deleteForumTopic", payload, 10.0);
      !res) {
    return fail(ExitCode::TdError, "Failed to delete topic: " + res.error());
  }

  fmt::Formatter::print_mutation_result(
      fmt::MutationResult{
          .status = "success",
          .action = "topic.delete",
          .message = std::format("Deleted topic {} in chat {}",
                                 ids_res->topic_id, ids_res->chat_id),
          .details = std::move(details),
          .dry_run = false,
      },
      render_opts, std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_topic_link(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("topic", "link");
    return 0;
  }

  auto ids_res = parse_chat_and_topic_ids(
      args, "Usage: grm topic link <supergroup_id> <topic_id>");
  if (!ids_res) {
    return fail(ExitCode::Usage, ids_res.error());
  }
  if (ids_res->topic_id > std::numeric_limits<int32_t>::max()) {
    return fail(ExitCode::Usage, "Topic ID out of int32 range: " +
                                     std::to_string(ids_res->topic_id));
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }
  ensure_chat_loaded(ids_res->chat_id);

  const std::string payload = payloads::build_get_forum_topic_link_payload(
      ids_res->chat_id, static_cast<int32_t>(ids_res->topic_id));
  auto res = client_->send_request("getForumTopicLink", payload, 5.0);
  if (!res) {
    return fail(ExitCode::TdError, "Failed to get topic link: " + res.error());
  }

  const std::vector<fmt::InfoField> fields = {
      {"chat_id", "Chat ID", std::to_string(ids_res->chat_id), true},
      {"forum_topic_id", "Topic ID", std::to_string(ids_res->topic_id), true},
      {"link", "Link", res->get_string("link").value_or(""), false},
      {
          "is_public",
          "Public",
          res->get_bool("is_public").value_or(false) ? "true" : "false",
          true,
      },
  };
  fmt::Formatter::print_key_value(fields, make_render_options(options_),
                                  std::cout);
  return 0;
}

} // namespace grm
