#include "grm/app.hpp"
#include "grm/command_registry.hpp"
#include "grm/command_specs.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/list_options.hpp"
#include "grm/string_utils.hpp"
#include <algorithm>
#include <cctype>
#include <format>
#include <iostream>
#include <limits>
#include <ranges>

namespace grm {

void App::print_search_help(fmt::OutputFormat format) {
  if (format == fmt::OutputFormat::Json || format == fmt::OutputFormat::JsonL) {
    std::cout << CommandRegistry::get_instance().render_command_help_json(
                     "search", false)
              << "\n";
  } else {
    std::cout << CommandRegistry::get_instance().render_command_help("search")
              << "\n";
  }
}

namespace {

struct CommandError {
  ExitCode code{ExitCode::Error};
  std::string message;
};

struct SearchMessageFilterSpec {
  std::string td_type;
  bool chat_only{false};
};

struct SearchArgs {
  std::string query;
  int limit{20};
  int offset{0};
  int64_t chat_id{0};
  int64_t topic_id{0};
  std::string type_filter{"doc"};
  bool type_explicit{false};
  int64_t since_timestamp{0};
  int64_t until_timestamp{0};
  std::string chat_list;
  std::string chat_type;
  bool verbose{false};
};

std::string extract_user_username(const JsonValue &u) {
  if (auto usernames_obj = u.get_object("usernames")) {
    auto active = usernames_obj->get_array("active_usernames");
    if (!active.empty()) {
      if (auto handle = active[0].as_string(); handle && !handle->empty()) {
        return *handle;
      }
    }
    if (auto editable = usernames_obj->get_string("editable_username");
        editable && !editable->empty()) {
      return *editable;
    }
  }
  return u.get_string("username").value_or("");
}

bool is_valid_search_file_type(std::string_view type) {
  const std::string lower = grm::str::to_lower_ascii(type);
  return lower == "doc" || lower == "document" || lower == "photo" ||
         lower == "image" || lower == "video" || lower == "audio" ||
         lower == "voice" || lower == "video_note" || lower == "video-note" ||
         lower == "animation" || lower == "gif" || lower == "all";
}

std::expected<SearchMessageFilterSpec, CommandError>
resolve_search_message_filter(std::string_view raw) {
  const std::string lower = grm::str::to_lower_ascii(raw);
  if (lower == "all" || lower == "empty") {
    return SearchMessageFilterSpec{"searchMessagesFilterEmpty", false};
  }
  if (lower == "doc" || lower == "document") {
    return SearchMessageFilterSpec{"searchMessagesFilterDocument", false};
  }
  if (lower == "photo" || lower == "image") {
    return SearchMessageFilterSpec{"searchMessagesFilterPhoto", false};
  }
  if (lower == "video") {
    return SearchMessageFilterSpec{"searchMessagesFilterVideo", false};
  }
  if (lower == "audio") {
    return SearchMessageFilterSpec{"searchMessagesFilterAudio", false};
  }
  if (lower == "voice" || lower == "voice_note" || lower == "voice-note") {
    return SearchMessageFilterSpec{"searchMessagesFilterVoiceNote", false};
  }
  if (lower == "video_note" || lower == "video-note" || lower == "videonote") {
    return SearchMessageFilterSpec{"searchMessagesFilterVideoNote", false};
  }
  if (lower == "animation" || lower == "gif") {
    return SearchMessageFilterSpec{"searchMessagesFilterAnimation", false};
  }
  if (lower == "poll") {
    return SearchMessageFilterSpec{"searchMessagesFilterPoll", false};
  }
  if (lower == "url") {
    return SearchMessageFilterSpec{"searchMessagesFilterUrl", false};
  }
  if (lower == "chat_photo" || lower == "chat-photo") {
    return SearchMessageFilterSpec{"searchMessagesFilterChatPhoto", false};
  }
  if (lower == "photo_and_video" || lower == "photo-and-video") {
    return SearchMessageFilterSpec{"searchMessagesFilterPhotoAndVideo", false};
  }
  if (lower == "voice_and_video_note" || lower == "voice-and-video-note") {
    return SearchMessageFilterSpec{
        "searchMessagesFilterVoiceAndVideoNote",
        false,
    };
  }
  if (lower == "mention") {
    return SearchMessageFilterSpec{"searchMessagesFilterMention", true};
  }
  if (lower == "unread_mention" || lower == "unread-mention") {
    return SearchMessageFilterSpec{"searchMessagesFilterUnreadMention", true};
  }
  if (lower == "unread_reaction" || lower == "unread-reaction") {
    return SearchMessageFilterSpec{"searchMessagesFilterUnreadReaction", true};
  }
  if (lower == "unread_poll_vote" || lower == "unread-poll-vote") {
    return SearchMessageFilterSpec{"searchMessagesFilterUnreadPollVote", true};
  }
  if (lower == "failed" || lower == "failed_to_send" ||
      lower == "failed-to-send") {
    return SearchMessageFilterSpec{"searchMessagesFilterFailedToSend", true};
  }
  if (lower == "pinned") {
    return SearchMessageFilterSpec{"searchMessagesFilterPinned", true};
  }
  return std::unexpected(CommandError{
      ExitCode::Usage,
      "Invalid message filter type '" + std::string(raw) +
          "'. Valid: all, doc, photo, video, audio, voice, video_note, "
          "animation, poll, url, photo_and_video, voice_and_video_note, "
          "mention, unread_mention, unread_reaction, unread_poll_vote, "
          "failed_to_send, pinned",
  });
}

std::expected<std::string, CommandError>
resolve_chat_list_type(std::string_view raw) {
  const std::string lower = grm::str::to_lower_ascii(raw);
  if (lower == "main") {
    return "chatListMain";
  }
  if (lower == "archive" || lower == "archived") {
    return "chatListArchive";
  }
  return std::unexpected(CommandError{
      ExitCode::Usage,
      "Invalid chat list '" + std::string(raw) + "'. Valid: main, archive",
  });
}

std::expected<std::string, CommandError>
resolve_chat_type_filter(std::string_view raw) {
  const std::string lower = grm::str::to_lower_ascii(raw);
  if (lower == "private" || lower == "dm") {
    return "searchMessagesChatTypeFilterPrivate";
  }
  if (lower == "group") {
    return "searchMessagesChatTypeFilterGroup";
  }
  if (lower == "channel") {
    return "searchMessagesChatTypeFilterChannel";
  }
  if (lower == "community") {
    return "searchMessagesChatTypeFilterCommunity";
  }
  return std::unexpected(CommandError{
      ExitCode::Usage,
      "Invalid chat type filter '" + std::string(raw) +
          "'. Valid: private, group, channel, community",
  });
}

int64_t extract_msg_topic_id(const JsonValue &msg) {
  if (auto top = msg.get_object("topic_id")) {
    return top->get_int("forum_topic_id")
        .or_else([&] { return top->get_int("message_thread_id"); })
        .or_else([&] { return top->get_int("direct_messages_chat_topic_id"); })
        .or_else([&] { return top->get_int("saved_messages_topic_id"); })
        .value_or(0);
  }
  return 0;
}

std::string extract_msg_attachment_type(const JsonValue &content,
                                        std::string_view fallback) {
  const std::string type_str = content.get_type().value_or("");
  if (type_str == "messageDocument") {
    if (auto doc_obj = content.get_object("document")) {
      return doc_obj->get_string("file_name").value_or("Document");
    }
    return "document";
  }
  if (type_str == "messagePhoto") {
    return "photo";
  }
  if (type_str == "messageVideo") {
    return "video";
  }
  if (type_str == "messageAudio") {
    return "audio";
  }
  if (type_str == "messageVoiceNote") {
    return "voice";
  }
  if (type_str == "messageVideoNote") {
    return "video_note";
  }
  if (type_str == "messageAnimation") {
    return "animation";
  }
  if (type_str == "messageSticker") {
    return "sticker";
  }
  if (type_str == "messagePoll") {
    return "poll";
  }
  return std::string(fallback);
}

fmt::MessageItem
build_search_message_item(const JsonValue &m, std::string sender,
                          std::string_view fallback_attach = "") {
  fmt::MessageItem item;
  item.id = m.get_int("id").value_or(0);
  item.chat_id = m.get_int("chat_id").value_or(0);
  item.topic_id = extract_msg_topic_id(m);
  item.date = m.get_int("date").value_or(0);
  item.sender = std::move(sender);

  if (auto content = m.get_object("content")) {
    if (auto text_obj = content->get_object("text")) {
      item.text = text_obj->get_string("text").value_or("");
    } else if (auto caption_obj = content->get_object("caption")) {
      item.text = caption_obj->get_string("text").value_or("");
    }
    const std::string attach =
        extract_msg_attachment_type(*content, fallback_attach);
    if (!attach.empty()) {
      item.has_attachment = true;
      item.attachment_type = attach;
    }
    if (item.text.empty() && !attach.empty()) {
      item.text = "[" + attach + "]";
    }
  }
  return item;
}

template <typename T>
std::vector<T> slice_results(const std::vector<T> &items,
                             const SearchArgs &sargs) {
  std::vector<T> out;
  if (sargs.offset >= 0 && items.size() > static_cast<size_t>(sargs.offset)) {
    out.assign(items.begin() + sargs.offset, items.end());
    if (sargs.limit >= 0 && out.size() > static_cast<size_t>(sargs.limit)) {
      out.resize(static_cast<size_t>(sargs.limit));
    }
  }
  return out;
}

bool is_verbose_mode(const CliOptions &opts, bool flag_verbose) {
  return flag_verbose || opts.verbosity == log::VerbosityLevel::Verbose ||
         opts.verbosity == log::VerbosityLevel::Debug;
}

std::expected<SearchArgs, std::string>
parse_search_args(const std::vector<std::string> &args,
                  int default_limit = 20) {
  SearchArgs result;
  result.limit = default_limit;
  bool end_of_options = false;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);

    if (!end_of_options && arg == "--") {
      end_of_options = true;
    } else if (!end_of_options && (arg == "-n" || arg == "--limit")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto parsed = parse_int32(args[++i]);
      if (!parsed || *parsed <= 0) {
        return std::unexpected("Invalid limit (must be > 0): " + args[i]);
      }
      result.limit = *parsed;
    } else if (!end_of_options &&
               (arg.starts_with("--limit=") || arg.starts_with("-n="))) {
      const std::string_view val = arg.substr(arg.find('=') + 1);
      auto parsed = parse_int32(val);
      if (!parsed || *parsed <= 0) {
        return std::unexpected("Invalid limit (must be > 0): " +
                               std::string(val));
      }
      result.limit = *parsed;
    } else if (!end_of_options && (arg == "-o" || arg == "--offset")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto parsed = parse_int32(args[++i]);
      if (!parsed || *parsed < 0) {
        return std::unexpected("Invalid offset (must be >= 0): " + args[i]);
      }
      result.offset = *parsed;
    } else if (!end_of_options &&
               (arg.starts_with("--offset=") || arg.starts_with("-o="))) {
      const std::string_view val = arg.substr(arg.find('=') + 1);
      auto parsed = parse_int32(val);
      if (!parsed || *parsed < 0) {
        return std::unexpected("Invalid offset (must be >= 0): " +
                               std::string(val));
      }
      result.offset = *parsed;
    } else if (!end_of_options && (arg == "-c" || arg == "--chat")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto cid_res = parse_int64(args[++i]);
      if (!cid_res) {
        return std::unexpected("Invalid chat ID: " + args[i]);
      }
      result.chat_id = *cid_res;
    } else if (!end_of_options && arg.starts_with("--chat=")) {
      const std::string_view val = arg.substr(7);
      auto cid_res = parse_int64(val);
      if (!cid_res) {
        return std::unexpected("Invalid chat ID: " + std::string(val));
      }
      result.chat_id = *cid_res;
    } else if (!end_of_options && arg == "--topic") {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for --topic");
      }
      auto tid_res = parse_int64(args[++i]);
      if (!tid_res || *tid_res <= 0) {
        return std::unexpected("Invalid topic ID: " + args[i]);
      }
      result.topic_id = *tid_res;
    } else if (!end_of_options && arg.starts_with("--topic=")) {
      const std::string_view val = arg.substr(8);
      auto tid_res = parse_int64(val);
      if (!tid_res || *tid_res <= 0) {
        return std::unexpected("Invalid topic ID: " + std::string(val));
      }
      result.topic_id = *tid_res;
    } else if (!end_of_options && (arg == "-t" || arg == "--type")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      result.type_filter = args[++i];
      result.type_explicit = true;
    } else if (!end_of_options && arg.starts_with("--type=")) {
      result.type_filter = std::string(arg.substr(7));
      result.type_explicit = true;
    } else if (!end_of_options && (arg == "-S" || arg == "--since")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto ts = App::parse_since_timestamp(args[++i]);
      if (!ts) {
        return std::unexpected(ts.error());
      }
      result.since_timestamp = *ts;
    } else if (!end_of_options && arg.starts_with("--since=")) {
      auto ts = App::parse_since_timestamp(arg.substr(8));
      if (!ts) {
        return std::unexpected(ts.error());
      }
      result.since_timestamp = *ts;
    } else if (!end_of_options && (arg == "-U" || arg == "--until")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto ts = App::parse_since_timestamp(args[++i]);
      if (!ts) {
        return std::unexpected(ts.error());
      }
      result.until_timestamp = *ts;
    } else if (!end_of_options && arg.starts_with("--until=")) {
      auto ts = App::parse_since_timestamp(arg.substr(8));
      if (!ts) {
        return std::unexpected(ts.error());
      }
      result.until_timestamp = *ts;
    } else if (!end_of_options && arg == "--chat-list") {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for --chat-list");
      }
      auto cl = resolve_chat_list_type(args[++i]);
      if (!cl) {
        return std::unexpected(cl.error().message);
      }
      result.chat_list = *cl;
    } else if (!end_of_options && arg.starts_with("--chat-list=")) {
      auto cl = resolve_chat_list_type(arg.substr(12));
      if (!cl) {
        return std::unexpected(cl.error().message);
      }
      result.chat_list = *cl;
    } else if (!end_of_options && arg == "--chat-type") {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for --chat-type");
      }
      auto ct = resolve_chat_type_filter(args[++i]);
      if (!ct) {
        return std::unexpected(ct.error().message);
      }
      result.chat_type = *ct;
    } else if (!end_of_options && arg.starts_with("--chat-type=")) {
      auto ct = resolve_chat_type_filter(arg.substr(12));
      if (!ct) {
        return std::unexpected(ct.error().message);
      }
      result.chat_type = *ct;
    } else if (!end_of_options && (arg == "-v" || arg == "--verbose")) {
      result.verbose = true;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return std::unexpected("Unknown option: " + std::string(arg));
    } else if (result.query.empty()) {
      result.query = args[i];
    } else {
      return std::unexpected("Unexpected extra argument: " + args[i]);
    }
  }

  return result;
}

struct SearchMessagesQuery {
  std::string query;
  int64_t chat_id{0};
  int64_t topic_id{0};
  int64_t from_message_id{0};
  std::string next_offset;
  std::string filter_td_type;
  std::string chat_list_td_type;
  std::string chat_type_td_type;
  int64_t since_timestamp{0};
  int64_t until_timestamp{0};
  int limit{100};
};

struct SearchScopeValidation {
  std::string chat_list_td_type;
  std::string chat_type_td_type;
};

std::expected<SearchScopeValidation, CommandError>
validate_search_scope(const SearchArgs &sargs) {
  SearchScopeValidation out;
  if (sargs.topic_id != 0 && sargs.chat_id == 0) {
    return std::unexpected(
        CommandError{ExitCode::Usage, "--topic requires -c/--chat"});
  }
  if (!sargs.chat_list.empty()) {
    if (sargs.chat_id != 0) {
      return std::unexpected(CommandError{
          ExitCode::Usage,
          "--chat-list cannot be combined with -c/--chat",
      });
    }
    out.chat_list_td_type = sargs.chat_list;
  }
  if (!sargs.chat_type.empty()) {
    if (sargs.chat_id != 0) {
      return std::unexpected(CommandError{
          ExitCode::Usage,
          "--chat-type cannot be combined with -c/--chat",
      });
    }
    out.chat_type_td_type = sargs.chat_type;
  }
  if (sargs.since_timestamp > 0 && sargs.until_timestamp > 0 &&
      sargs.since_timestamp > sargs.until_timestamp) {
    return std::unexpected(
        CommandError{ExitCode::Usage, "--since cannot be later than --until"});
  }
  return out;
}

std::string build_search_msgs_request(const SearchMessagesQuery &q) {
  std::string json = "{";
  if (q.chat_id != 0) {
    json += std::format(
        R"("chat_id": {}, "query": "{}", "from_message_id": {}, "offset": 0, "limit": {})",
        q.chat_id, escape_json_string(q.query), q.from_message_id, q.limit);
    if (q.topic_id != 0) {
      json += std::format(
          R"(, "topic_id": {{"@type": "messageTopicForum", "forum_topic_id": {}}})",
          q.topic_id);
    }
  } else {
    json += std::format(R"("query": "{}", "offset": "{}", "limit": {})",
                        escape_json_string(q.query),
                        escape_json_string(q.next_offset), q.limit);
    if (!q.chat_list_td_type.empty()) {
      json += std::format(R"(, "chat_list": {{"@type": "{}"}})",
                          q.chat_list_td_type);
    }
    if (!q.chat_type_td_type.empty()) {
      json += std::format(R"(, "chat_type_filter": {{"@type": "{}"}})",
                          q.chat_type_td_type);
    }
    if (q.since_timestamp > 0) {
      json += std::format(R"(, "min_date": {})", q.since_timestamp);
    }
    if (q.until_timestamp > 0) {
      json += std::format(R"(, "max_date": {})", q.until_timestamp);
    }
  }
  if (!q.filter_td_type.empty()) {
    json += std::format(R"(, "filter": {{"@type": "{}"}})", q.filter_td_type);
  }
  json += '}';
  return json;
}

} // namespace

std::expected<int, std::string>
App::cmd_search(const std::vector<std::string> &args) {
  if (args.empty() || args[0] == "-h" || args[0] == "--help") {
    print_search_help(options_.format);
    return 0;
  }

  // Scan args for subcommand keyword
  std::string sub;
  std::vector<std::string> sub_args;
  for (const auto &arg : args) {
    if (sub.empty() &&
        (arg == "chats" || arg == "supergroups" || arg == "supergroup" ||
         arg == "groups" || arg == "channels" || arg == "channel" ||
         arg == "msgs" || arg == "messages" || arg == "users" ||
         arg == "contacts" || arg == "files")) {
      sub = arg;
    } else {
      sub_args.push_back(arg);
    }
  }

  if (sub == "chats") {
    return cmd_search_chats(sub_args);
  }
  if (sub == "supergroups" || sub == "supergroup" || sub == "groups") {
    return cmd_search_supergroups(sub_args);
  }
  if (sub == "channels" || sub == "channel") {
    return cmd_search_channels(sub_args);
  }
  if (sub == "msgs" || sub == "messages") {
    return cmd_search_msgs(sub_args);
  }
  if (sub == "users" || sub == "contacts") {
    return cmd_search_users(sub_args);
  }
  if (sub == "files") {
    return cmd_search_files(sub_args);
  }

  // Universal multi-domain query
  auto sargs_res = parse_search_args(args, 10);
  if (!sargs_res) {
    return fail(ExitCode::Usage, sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;
  if (sargs.query.empty()) {
    print_search_help(options_.format);
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const std::string &query = sargs.query;
  const std::string escaped_query = escape_json_string(query);
  const int limit = sargs.limit;
  const int chat_fetch_limit =
      static_cast<int>(std::min<size_t>(static_cast<size_t>(limit) * 2, 100));
  const int msg_fetch_limit = std::min(limit, 100);
  const bool verbose = is_verbose_mode(options_, sargs.verbose);

  fmt::SearchSummary summary;
  summary.query = query;

  // 1. Search chats & supergroups
  std::vector<int64_t> candidate_chat_ids;
  const std::string chat_req = std::format(R"({{"query": "{}", "limit": {}}})",
                                           escaped_query, chat_fetch_limit);
  if (auto chat_res = client_->send_request("searchChats", chat_req, 5.0)) {
    for (const auto &id_val : chat_res->get_array("chat_ids")) {
      if (auto id = id_val.as_int64()) {
        candidate_chat_ids.push_back(*id);
      }
    }
  }
  const std::string pub_req =
      std::format(R"({{"query": "{}"}})", escaped_query);
  if (auto pub_res = client_->send_request("searchPublicChats", pub_req, 5.0)) {
    for (const auto &id_val : pub_res->get_array("chat_ids")) {
      if (auto id = id_val.as_int64()) {
        if (std::ranges::find(candidate_chat_ids, *id) ==
            candidate_chat_ids.end()) {
          candidate_chat_ids.push_back(*id);
        }
      }
    }
  }

  for (int64_t id : candidate_chat_ids) {
    ensure_chat_loaded(id);
    const std::string info_req = std::format(R"({{"chat_id": {}}})", id);
    if (auto info_res = client_->send_request("getChat", info_req, 3.0)) {
      fmt::ChatItem item;
      item.id = id;
      item.title =
          info_res->get_string("title").value_or("Chat " + std::to_string(id));
      std::string type_name = "chat";
      bool is_supergroup = false;

      if (auto type_obj = info_res->get_object("type")) {
        type_name = type_obj->get_string("@type").value_or("chat");
        if (type_name == "chatTypeSupergroup") {
          bool is_channel = type_obj->get_bool("is_channel").value_or(false);
          if (!is_channel) {
            is_supergroup = true;
            item.type = type_obj->get_bool("is_forum").value_or(false)
                            ? "Forum Supergroup"
                            : "Supergroup";
          } else {
            item.type = "Channel";
          }
        } else if (type_name == "chatTypeBasicGroup") {
          item.type = "Basic Group";
        } else if (type_name == "chatTypePrivate") {
          item.type = "Private Chat";
        }
      }
      item.unread_count =
          static_cast<int32_t>(info_res->get_int("unread_count").value_or(0));

      if (is_supergroup) {
        if (summary.supergroups.size() < static_cast<size_t>(limit)) {
          summary.supergroups.push_back(item);
        }
      } else {
        if (summary.chats.size() < static_cast<size_t>(limit)) {
          summary.chats.push_back(item);
        }
      }
    }
  }

  // 2. Search users & contacts
  const std::string user_req = std::format(R"({{"query": "{}", "limit": {}}})",
                                           escaped_query, msg_fetch_limit);
  if (auto user_res = client_->send_request("searchContacts", user_req, 5.0)) {
    for (const auto &user_val : user_res->get_array("user_ids")) {
      if (auto uid = user_val.as_int64()) {
        const std::string info_req = std::format(R"({{"user_id": {}}})", *uid);
        if (auto u = client_->send_request("getUser", info_req, 3.0)) {
          fmt::UserItem item;
          item.id = *uid;
          item.first_name = u->get_string("first_name").value_or("");
          item.last_name = u->get_string("last_name").value_or("");
          item.username = extract_user_username(*u);
          item.phone_number = u->get_string("phone_number").value_or("");
          summary.users.push_back(item);
        }
      }
    }
  }

  // 3. Search messages
  const std::string msg_req =
      std::format(R"({{"query": "{}", "offset": "", "limit": {}}})",
                  escaped_query, msg_fetch_limit);
  if (auto msg_res = client_->send_request("searchMessages", msg_req, 5.0)) {
    for (const auto &m : msg_res->get_array("messages")) {
      fmt::MessageItem item;
      item.id = m.get_int("id").value_or(0);
      item.chat_id = m.get_int("chat_id").value_or(0);
      item.date = m.get_int("date").value_or(0);
      item.sender = resolve_sender_name(m);

      if (auto content = m.get_object("content")) {
        if (auto text_obj = content->get_object("text")) {
          item.text = text_obj->get_string("text").value_or("");
        } else if (auto caption_obj = content->get_object("caption")) {
          item.text = caption_obj->get_string("text").value_or("");
        }
      }

      summary.messages.push_back(item);
    }
  }

  // 4. Search files & document attachments
  const std::string file_req = std::format(
      R"({{"query": "{}", "filter": {{"@type": "searchMessagesFilterDocument"}}, "offset": "", "limit": {}}})",
      escaped_query, msg_fetch_limit);
  if (auto file_res = client_->send_request("searchMessages", file_req, 5.0)) {
    for (const auto &m : file_res->get_array("messages")) {
      fmt::MessageItem item;
      item.id = m.get_int("id").value_or(0);
      item.chat_id = m.get_int("chat_id").value_or(0);
      item.date = m.get_int("date").value_or(0);
      item.sender = resolve_sender_name(m);
      item.has_attachment = true;

      if (auto content = m.get_object("content")) {
        if (auto doc_obj = content->get_object("document")) {
          item.attachment_type =
              doc_obj->get_string("file_name").value_or("Document");
        } else {
          item.attachment_type = "Document";
        }
        if (auto text_obj = content->get_object("caption")) {
          item.text = text_obj->get_string("text").value_or("");
        }
      }

      summary.files.push_back(item);
    }
  }

  fmt::Formatter::print_search_summary(summary, options_.format,
                                       options_.color_mode, std::cout, verbose,
                                       options_.pretty, options_.fields);
  return 0;
}

struct ResolvedChatItems {
  std::vector<fmt::ChatItem> chats;
  std::vector<fmt::ChatItem> supergroups;
  std::vector<fmt::ChatItem> channels;
};

static std::vector<std::string>
expand_search_query_variants(const std::string &query, int limit) {
  std::vector<std::string> variants;
  variants.push_back(query);

  const std::string lower = grm::str::to_lower_ascii(query);

  if (lower.ends_with('s') && lower.length() > 3) {
    std::string stem = lower.substr(0, lower.length() - 1);
    variants.push_back(stem);
  } else if (!lower.ends_with('s') && lower.length() >= 3) {
    variants.push_back(lower + "s");
  }

  if (lower == "bit") {
    variants.emplace_back("bitcoin");
    variants.emplace_back("bits");
    variants.emplace_back("btc");
  } else if (lower == "eth") {
    variants.emplace_back("ethereum");
    variants.emplace_back("ether");
  } else if (lower == "dev") {
    variants.emplace_back("developer");
    variants.emplace_back("development");
    variants.emplace_back("devops");
  } else if (lower == "doc") {
    variants.emplace_back("document");
    variants.emplace_back("documentation");
    variants.emplace_back("docs");
  }

  // Suffix/Prefix probes without spaces for global public handle/username
  // directory search
  if (limit >= 20 && !lower.contains(' ') && !lower.empty()) {
    variants.push_back(lower + "_");
    variants.push_back(lower + "bot");
    variants.push_back(lower + "hub");
    variants.push_back(lower + "link");
    variants.push_back(lower + "club");
    variants.push_back(lower + "hd");
    for (char c = 'a'; c <= 'z'; ++c) {
      variants.push_back(lower + c);
      if (variants.size() >= static_cast<size_t>(std::min(limit, 35))) {
        break;
      }
    }
  }

  return variants;
}

static ResolvedChatItems resolve_chat_candidates(
    TdClient *client, const std::string &query, size_t limit,
    const std::function<void(int64_t)> &ensure_chat_loaded_fn) {

  auto _ = client->send_request("loadChats", R"({"limit": 500})", 1.0);
  (void)_;

  const std::string escaped_query = escape_json_string(query);
  const size_t candidate_cap =
      (limit > std::numeric_limits<size_t>::max() / 3) ? limit : (limit * 3);
  const int td_chat_limit =
      static_cast<int>(std::min<size_t>(candidate_cap, 200));
  std::vector<int64_t> candidate_ids;
  std::vector<int64_t> direct_username_ids;

  // 1. Query searchChats (local database)
  const std::string req_local = std::format(R"({{"query": "{}", "limit": {}}})",
                                            escaped_query, td_chat_limit);
  if (auto res_local = client->send_request("searchChats", req_local, 2.0)) {
    for (const auto &id_val : res_local->get_array("chat_ids")) {
      if (auto id = id_val.as_int64()) {
        candidate_ids.push_back(*id);
      }
    }
  }

  // 2. Query searchChatsOnServer (server-side joined chat search)
  const std::string req_server = std::format(
      R"({{"query": "{}", "limit": {}}})", escaped_query, td_chat_limit);
  if (auto res_server =
          client->send_request("searchChatsOnServer", req_server, 2.0)) {
    for (const auto &id_val : res_server->get_array("chat_ids")) {
      if (auto id = id_val.as_int64()) {
        if (std::ranges::find(candidate_ids, *id) == candidate_ids.end()) {
          candidate_ids.push_back(*id);
        }
      }
    }
  }

  // 3. Scan getChats (all joined chats in memory) to guarantee joined matching
  // chats are never missed
  if (auto res_get =
          client->send_request("getChats", R"({"limit": 300})", 1.0)) {
    const std::string lower_q = grm::str::to_lower_ascii(query);
    std::string stem = lower_q;
    if (stem.ends_with('s') && stem.length() > 3) {
      stem = stem.substr(0, stem.length() - 1);
    }

    for (const auto &id_val : res_get->get_array("chat_ids")) {
      if (auto id = id_val.as_int64();
          id && std::ranges::find(candidate_ids, *id) == candidate_ids.end()) {
        const std::string info_req = std::format(R"({{"chat_id": {}}})", *id);
        if (auto info_res = client->send_request("getChat", info_req, 0.1)) {
          const std::string title = info_res->get_string("title").value_or("");
          const std::string lower_title = grm::str::to_lower_ascii(title);
          if (lower_title.contains(lower_q) || lower_title.contains(stem)) {
            candidate_ids.push_back(*id);
          }
        }
      }
    }
  }

  // 4. Query searchPublicChats with query variants for global public
  // chats/channels/supergroups
  const int variant_limit = static_cast<int>(std::min<size_t>(limit, 100));
  std::vector<std::string> search_variants =
      expand_search_query_variants(query, variant_limit);
  for (const auto &var : search_variants) {
    if (candidate_ids.size() >= candidate_cap) {
      break;
    }
    const std::string req_pub =
        std::format(R"({{"query": "{}"}})", escape_json_string(var));
    if (auto res_pub =
            client->send_request("searchPublicChats", req_pub, 0.15)) {
      for (const auto &id_val : res_pub->get_array("chat_ids")) {
        if (auto id = id_val.as_int64();
            id &&
            std::ranges::find(candidate_ids, *id) == candidate_ids.end()) {
          candidate_ids.push_back(*id);
        }
      }
    }
  }

  // 5. Query searchPublicChat if single word or handle provided
  std::string handle = query;
  if (handle.starts_with('@')) {
    handle = handle.substr(1);
  }
  if (!handle.empty() && !handle.contains(' ')) {
    const std::string pub_chat_req =
        std::format(R"({{"username": "{}"}})", escape_json_string(handle));
    if (auto chat_res =
            client->send_request("searchPublicChat", pub_chat_req, 0.5)) {
      if (auto id = chat_res->get_int("id")) {
        if (std::ranges::find(candidate_ids, *id) == candidate_ids.end()) {
          candidate_ids.push_back(*id);
        }
        if (std::ranges::find(direct_username_ids, *id) ==
            direct_username_ids.end()) {
          direct_username_ids.push_back(*id);
        }
      }
    }
  }

  // 6. Global Message Discovery: Paginate searchMessages to discover active
  // chats & channels discussing query
  std::string next_offset;
  for (int p = 0; p < 3; ++p) {
    if (candidate_ids.size() >= candidate_cap) {
      break;
    }
    const std::string msg_req =
        std::format(R"({{"query": "{}", "offset": "{}", "limit": 100}})",
                    escaped_query, escape_json_string(next_offset));
    auto res_msg = client->send_request("searchMessages", msg_req, 1.5);
    if (!res_msg) {
      break;
    }

    auto msgs_arr = res_msg->get_array("messages");
    if (msgs_arr.empty()) {
      break;
    }

    for (const auto &m : msgs_arr) {
      if (auto cid = m.get_int("chat_id");
          cid &&
          std::ranges::find(candidate_ids, *cid) == candidate_ids.end()) {
        candidate_ids.push_back(*cid);
      }

      std::string text;
      if (auto content = m.get_object("content")) {
        if (auto text_obj = content->get_object("text")) {
          text = text_obj->get_string("text").value_or("");
        } else if (auto caption_obj = content->get_object("caption")) {
          text = caption_obj->get_string("text").value_or("");
        }
      }

      // Extract @username handles mentioned in messages
      size_t pos = 0;
      while ((pos = text.find('@', pos)) != std::string::npos) {
        size_t end = pos + 1;
        while (end < text.length() &&
               (std::isalnum(static_cast<unsigned char>(text[end])) ||
                text[end] == '_')) {
          end++;
        }
        if (end - pos > 4 && end - pos < 33) {
          std::string h = text.substr(pos + 1, end - pos - 1);
          const std::string pub_h_req =
              std::format(R"({{"username": "{}"}})", escape_json_string(h));
          if (auto pub_res =
                  client->send_request("searchPublicChat", pub_h_req, 0.2)) {
            if (auto pid = pub_res->get_int("id");
                pid &&
                std::ranges::find(candidate_ids, *pid) == candidate_ids.end()) {
              candidate_ids.push_back(*pid);
            }
          }
        }
        pos = end;
      }
    }

    next_offset = res_msg->get_string("next_offset").value_or("");
    if (next_offset.empty()) {
      break;
    }
  }

  const std::string lower_query = grm::str::to_lower_ascii(
      query.starts_with('@') ? std::string_view(query).substr(1)
                             : std::string_view(query));
  std::string stem = lower_query;
  if (stem.ends_with('s') && stem.length() > 3) {
    stem = stem.substr(0, stem.length() - 1);
  }

  ResolvedChatItems result;
  for (int64_t id : candidate_ids) {
    ensure_chat_loaded_fn(id);
    const std::string info_req = std::format(R"({{"chat_id": {}}})", id);
    if (auto info_res = client->send_request("getChat", info_req, 0.5)) {
      fmt::ChatItem item;
      item.id = id;
      item.title =
          info_res->get_string("title").value_or("Chat " + std::to_string(id));
      bool is_supergroup = false;
      bool is_channel = false;

      if (auto type_obj = info_res->get_object("type")) {
        std::string t = type_obj->get_string("@type").value_or("chat");
        if (t == "chatTypeSupergroup") {
          bool ch = type_obj->get_bool("is_channel").value_or(false);
          if (!ch) {
            is_supergroup = true;
            item.type = type_obj->get_bool("is_forum").value_or(false)
                            ? "Forum Supergroup"
                            : "Supergroup";
          } else {
            is_channel = true;
            item.type = "Channel";
          }
        } else if (t == "chatTypeBasicGroup") {
          item.type = "Basic Group";
        } else if (t == "chatTypePrivate") {
          item.type = "Private Chat";
        } else {
          item.type = t;
        }
      }
      item.unread_count =
          static_cast<int32_t>(info_res->get_int("unread_count").value_or(0));

      const std::string lower_title = grm::str::to_lower_ascii(item.title);

      const bool is_direct_username =
          std::ranges::find(direct_username_ids, id) !=
          direct_username_ids.end();
      if (is_direct_username || lower_title.contains(lower_query) ||
          lower_title.contains(stem)) {
        if (is_supergroup) {
          result.supergroups.push_back(item);
        } else if (is_channel) {
          result.channels.push_back(item);
        } else {
          result.chats.push_back(item);
        }
      }
    }
  }

  return result;
}

std::expected<int, std::string>
App::cmd_search_chats(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("search", "chats");
    return 0;
  }

  auto sargs_res = parse_search_args(args, 20);
  if (!sargs_res) {
    return fail(ExitCode::Usage, sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;
  if (sargs.query.empty()) {
    print_subcommand_help("search", "chats");
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const bool verbose = is_verbose_mode(options_, sargs.verbose);
  const size_t needed =
      static_cast<size_t>(sargs.offset) + static_cast<size_t>(sargs.limit);
  ResolvedChatItems res_items =
      resolve_chat_candidates(client_.get(), sargs.query, needed,
                              [this](int64_t id) { ensure_chat_loaded(id); });

  std::vector<fmt::ChatItem> combined = res_items.chats;
  combined.insert(combined.end(), res_items.supergroups.begin(),
                  res_items.supergroups.end());
  combined.insert(combined.end(), res_items.channels.begin(),
                  res_items.channels.end());

  auto sliced = slice_results(combined, sargs);
  fmt::Formatter::print_chats(sliced, options_.format, options_.color_mode,
                              std::cout, verbose, options_.pretty,
                              options_.fields);
  return 0;
}

std::expected<int, std::string>
App::cmd_search_supergroups(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("search", "supergroups");
    return 0;
  }

  auto sargs_res = parse_search_args(args, 20);
  if (!sargs_res) {
    return fail(ExitCode::Usage, sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;
  if (sargs.query.empty()) {
    print_subcommand_help("search", "supergroups");
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const bool verbose = is_verbose_mode(options_, sargs.verbose);
  const size_t needed =
      static_cast<size_t>(sargs.offset) + static_cast<size_t>(sargs.limit);
  ResolvedChatItems res_items =
      resolve_chat_candidates(client_.get(), sargs.query, needed,
                              [this](int64_t id) { ensure_chat_loaded(id); });

  std::vector<fmt::ChatItem> supergroup_list = res_items.supergroups;
  supergroup_list.insert(supergroup_list.end(), res_items.channels.begin(),
                         res_items.channels.end());

  auto sliced = slice_results(supergroup_list, sargs);
  fmt::Formatter::print_chats(sliced, options_.format, options_.color_mode,
                              std::cout, verbose, options_.pretty,
                              options_.fields);
  return 0;
}

std::expected<int, std::string>
App::cmd_search_msgs(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("search", "msgs");
    return 0;
  }

  auto sargs_res = parse_search_args(args, 20);
  if (!sargs_res) {
    return fail(ExitCode::Usage, sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;

  SearchMessageFilterSpec filter_spec;
  if (sargs.type_explicit) {
    auto resolved_filter = resolve_search_message_filter(sargs.type_filter);
    if (!resolved_filter) {
      return fail(resolved_filter.error().code,
                  resolved_filter.error().message);
    }
    filter_spec = *resolved_filter;
    if (filter_spec.chat_only && sargs.chat_id == 0) {
      return fail(ExitCode::Usage,
                  "Filter type '" + sargs.type_filter +
                      "' requires -c/--chat (unsupported in global search)");
    }
  }

  auto scope_res = validate_search_scope(sargs);
  if (!scope_res) {
    return fail(scope_res.error().code, scope_res.error().message);
  }

  if (sargs.query.empty() && !sargs.type_explicit &&
      sargs.since_timestamp == 0 && sargs.until_timestamp == 0) {
    print_subcommand_help("search", "msgs");
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const int64_t chat_id = sargs.chat_id;
  if (chat_id != 0) {
    ensure_chat_loaded(chat_id);
  }
  const size_t target_needed =
      static_cast<size_t>(sargs.offset) + static_cast<size_t>(sargs.limit);
  const bool verbose = is_verbose_mode(options_, sargs.verbose);

  std::vector<fmt::MessageItem> all_messages;
  int64_t from_message_id = 0;
  std::string next_offset;
  bool first_page = true;

  while (target_needed > 0 && all_messages.size() < target_needed) {
    SearchMessagesQuery q;
    q.query = sargs.query;
    q.chat_id = chat_id;
    q.topic_id = sargs.topic_id;
    q.from_message_id = from_message_id;
    q.next_offset = next_offset;
    q.filter_td_type = filter_spec.td_type;
    q.chat_list_td_type = scope_res->chat_list_td_type;
    q.chat_type_td_type = scope_res->chat_type_td_type;
    q.since_timestamp = sargs.since_timestamp;
    q.until_timestamp = sargs.until_timestamp;
    q.limit = 100;

    const std::string req = build_search_msgs_request(q);
    auto call = client_->send_request(
        chat_id != 0 ? "searchChatMessages" : "searchMessages", req, 5.0);
    if (!call) {
      if (first_page) {
        return fail(ExitCode::TdError, call.error());
      }
      break;
    }
    first_page = false;

    auto msgs_arr = call->get_array("messages");
    if (msgs_arr.empty()) {
      break;
    }

    const int64_t prev_from_id = from_message_id;
    bool saw_in_or_above_since = (sargs.since_timestamp == 0);
    for (const auto &m : msgs_arr) {
      auto item = build_search_message_item(m, resolve_sender_name(m));
      if (item.id != 0) {
        from_message_id = item.id;
      }
      if (sargs.since_timestamp > 0 && item.date >= sargs.since_timestamp) {
        saw_in_or_above_since = true;
      }
      if (chat_id != 0) {
        if (sargs.since_timestamp > 0 && item.date < sargs.since_timestamp) {
          continue;
        }
        if (sargs.until_timestamp > 0 && item.date > sargs.until_timestamp) {
          continue;
        }
      }
      all_messages.push_back(std::move(item));
    }

    if (chat_id != 0) {
      if (from_message_id == prev_from_id || !saw_in_or_above_since) {
        break;
      }
    } else {
      next_offset = call->get_string("next_offset").value_or("");
      if (next_offset.empty()) {
        break;
      }
    }
  }

  auto result_messages = slice_results(all_messages, sargs);
  fmt::Formatter::print_messages(result_messages, options_.format,
                                 options_.color_mode, std::cout, verbose,
                                 options_.pretty, options_.fields);
  return 0;
}

std::expected<int, std::string>
App::cmd_search_users(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("search", "users");
    return 0;
  }

  auto sargs_res = parse_search_args(args, 20);
  if (!sargs_res) {
    return fail(ExitCode::Usage, sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;
  if (sargs.query.empty()) {
    print_subcommand_help("search", "users");
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const std::string &query = sargs.query;
  const size_t target_needed =
      static_cast<size_t>(sargs.offset) + static_cast<size_t>(sargs.limit);
  const size_t double_needed =
      (target_needed > std::numeric_limits<size_t>::max() / 2)
          ? target_needed
          : (target_needed * 2);
  const int td_user_limit =
      static_cast<int>(std::min<size_t>(double_needed, 100));
  const bool verbose = is_verbose_mode(options_, sargs.verbose);

  // 1. Warm TDLib chat cache
  auto _ = client_->send_request("loadChats", R"({"limit": 500})", 0.5);
  (void)_;

  std::vector<int64_t> candidate_user_ids;
  const std::string escaped_query = escape_json_string(query);

  // 2. Search local contacts
  const std::string req = std::format(R"({{"query": "{}", "limit": {}}})",
                                      escaped_query, td_user_limit);
  if (auto res_contacts = client_->send_request("searchContacts", req, 1.5)) {
    for (const auto &user_val : res_contacts->get_array("user_ids")) {
      if (auto id = user_val.as_int64()) {
        candidate_user_ids.push_back(*id);
      }
    }
  }

  // 3. Query searchChatsOnServer for private user chats
  const std::string req_server = std::format(
      R"({{"query": "{}", "limit": {}}})", escaped_query, td_user_limit);
  if (auto res_server =
          client_->send_request("searchChatsOnServer", req_server, 1.5)) {
    for (const auto &id_val : res_server->get_array("chat_ids")) {
      if (auto cid = id_val.as_int64()) {
        const std::string info_req = std::format(R"({{"chat_id": {}}})", *cid);
        if (auto info_res = client_->send_request("getChat", info_req, 3.0)) {
          if (auto type_obj = info_res->get_object("type")) {
            if (type_obj->get_string("@type").value_or("") ==
                "chatTypePrivate") {
              if (auto uid = type_obj->get_int("user_id");
                  uid && std::ranges::find(candidate_user_ids, *uid) ==
                             candidate_user_ids.end()) {
                candidate_user_ids.push_back(*uid);
              }
            }
          }
        }
      }
    }
  }

  // 4. Query searchPublicChat if handle provided or single word
  std::string handle = query;
  if (handle.starts_with('@')) {
    handle = handle.substr(1);
  }
  if (!handle.empty() && !handle.contains(' ')) {
    const std::string pub_user_req =
        std::format(R"({{"username": "{}"}})", escape_json_string(handle));
    if (auto chat_res =
            client_->send_request("searchPublicChat", pub_user_req, 3.0)) {
      if (auto type_obj = chat_res->get_object("type")) {
        if (type_obj->get_string("@type").value_or("") == "chatTypePrivate") {
          if (auto uid = type_obj->get_int("user_id");
              uid && std::ranges::find(candidate_user_ids, *uid) ==
                         candidate_user_ids.end()) {
            candidate_user_ids.push_back(*uid);
          }
        }
      }
    }
  }

  // 5. Query searchPublicChats with query variants for public user profiles
  const int variant_limit =
      static_cast<int>(std::min<size_t>(target_needed, 100));
  std::vector<std::string> user_variants =
      expand_search_query_variants(query, variant_limit);
  for (const auto &var : user_variants) {
    if (target_needed > 0 && candidate_user_ids.size() >= double_needed) {
      break;
    }
    const std::string pub_chats_req =
        std::format(R"({{"query": "{}"}})", escape_json_string(var));
    if (auto pub_chats_res =
            client_->send_request("searchPublicChats", pub_chats_req, 1.0)) {
      for (const auto &id_val : pub_chats_res->get_array("chat_ids")) {
        if (auto id = id_val.as_int64()) {
          const std::string info_req = std::format(R"({{"chat_id": {}}})", *id);
          if (auto info_res = client_->send_request("getChat", info_req, 0.3)) {
            if (auto type_obj = info_res->get_object("type")) {
              if (type_obj->get_string("@type").value_or("") ==
                  "chatTypePrivate") {
                if (auto uid = type_obj->get_int("user_id");
                    uid && std::ranges::find(candidate_user_ids, *uid) ==
                               candidate_user_ids.end()) {
                  candidate_user_ids.push_back(*uid);
                }
              }
            }
          }
        }
      }
    }
  }

  // 6. Global Message Sender Discovery: Extract user IDs from senders of
  // messages matching query
  if (target_needed > 0 && candidate_user_ids.size() < target_needed) {
    const int msg_limit =
        static_cast<int>(std::clamp<size_t>(double_needed, 50, 100));
    const std::string msg_req =
        std::format(R"({{"query": "{}", "offset": "", "limit": {}}})",
                    escaped_query, msg_limit);
    if (auto res_msg = client_->send_request("searchMessages", msg_req, 2.0)) {
      for (const auto &m : res_msg->get_array("messages")) {
        if (auto sender_obj = m.get_object("sender_id");
            sender_obj && sender_obj->get_string("@type").value_or("") ==
                              "messageSenderUser") {
          if (auto uid = sender_obj->get_int("user_id");
              uid && std::ranges::find(candidate_user_ids, *uid) ==
                         candidate_user_ids.end()) {
            candidate_user_ids.push_back(*uid);
          }
        }
      }
    }
  }

  // 7. Search members inside joined supergroups dynamically until target limit
  // is reached
  if (target_needed > 0 && candidate_user_ids.size() < target_needed) {
    if (auto res_chats =
            client_->send_request("getChats", R"({"limit": 100})", 0.5)) {
      const int mem_limit =
          static_cast<int>(std::min<size_t>(target_needed, 200));
      for (const auto &id_val : res_chats->get_array("chat_ids")) {
        if (target_needed > 0 && candidate_user_ids.size() >= double_needed) {
          break;
        }
        if (auto cid = id_val.as_int64()) {
          const std::string info_req =
              std::format(R"({{"chat_id": {}}})", *cid);
          if (auto info_res = client_->send_request("getChat", info_req, 0.1)) {
            if (auto type_obj = info_res->get_object("type");
                type_obj &&
                type_obj->get_string("@type").value_or("") ==
                    "chatTypeSupergroup" &&
                !type_obj->get_bool("is_channel").value_or(false)) {
              const std::string mem_req = std::format(
                  R"({{"chat_id": {}, "query": "{}", "limit": {}}})", *cid,
                  escaped_query, mem_limit);
              if (auto mem_res = client_->send_request("searchChatMembers",
                                                       mem_req, 0.2)) {
                for (const auto &m : mem_res->get_array("members")) {
                  if (auto member_id = m.get_object("member_id");
                      member_id && member_id->get_string("@type").value_or(
                                       "") == "messageSenderUser") {
                    if (auto uid = member_id->get_int("user_id");
                        uid && std::ranges::find(candidate_user_ids, *uid) ==
                                   candidate_user_ids.end()) {
                      candidate_user_ids.push_back(*uid);
                    }
                  }
                }
              }
            }
          }
        }
      }
    }
  }

  std::vector<fmt::UserItem> users;
  if (sargs.offset >= 0 &&
      candidate_user_ids.size() > static_cast<size_t>(sargs.offset)) {
    std::vector<int64_t> sliced_ids(candidate_user_ids.begin() + sargs.offset,
                                    candidate_user_ids.end());
    if (sargs.limit >= 0 &&
        sliced_ids.size() > static_cast<size_t>(sargs.limit)) {
      sliced_ids.resize(static_cast<size_t>(sargs.limit));
    }
    for (int64_t id : sliced_ids) {
      const std::string info_req = std::format(R"({{"user_id": {}}})", id);
      if (auto u = client_->send_request("getUser", info_req, 3.0)) {
        fmt::UserItem item;
        item.id = id;
        item.first_name = u->get_string("first_name").value_or("");
        item.last_name = u->get_string("last_name").value_or("");
        item.username = extract_user_username(*u);
        item.phone_number = u->get_string("phone_number").value_or("");

        if (auto status_obj = u->get_object("status")) {
          item.status = status_obj->get_string("@type").value_or("Unknown");
        }

        users.push_back(item);
      }
    }
  }

  fmt::Formatter::print_users(users, options_.format, options_.color_mode,
                              std::cout, verbose, options_.pretty,
                              options_.fields);
  return 0;
}

std::expected<int, std::string>
App::cmd_search_channels(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("search", "channels");
    return 0;
  }

  auto sargs_res = parse_search_args(args, 20);
  if (!sargs_res) {
    return fail(ExitCode::Usage, sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;
  if (sargs.query.empty()) {
    print_subcommand_help("search", "channels");
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const bool verbose = is_verbose_mode(options_, sargs.verbose);
  const size_t needed =
      static_cast<size_t>(sargs.offset) + static_cast<size_t>(sargs.limit);
  ResolvedChatItems res_items =
      resolve_chat_candidates(client_.get(), sargs.query, needed,
                              [this](int64_t id) { ensure_chat_loaded(id); });

  auto sliced = slice_results(res_items.channels, sargs);
  fmt::Formatter::print_chats(sliced, options_.format, options_.color_mode,
                              std::cout, verbose, options_.pretty,
                              options_.fields);
  return 0;
}

namespace {

std::vector<std::string> resolve_file_search_filters(std::string_view type) {
  if (type == "photo" || type == "image") {
    return {"searchMessagesFilterPhoto"};
  }
  if (type == "video") {
    return {"searchMessagesFilterVideo"};
  }
  if (type == "audio") {
    return {"searchMessagesFilterAudio"};
  }
  if (type == "voice") {
    return {"searchMessagesFilterVoiceNote"};
  }
  if (type == "video_note" || type == "video-note") {
    return {"searchMessagesFilterVideoNote"};
  }
  if (type == "animation" || type == "gif") {
    return {"searchMessagesFilterAnimation"};
  }
  if (type == "all") {
    return {
        "searchMessagesFilterDocument",  "searchMessagesFilterPhoto",
        "searchMessagesFilterVideo",     "searchMessagesFilterAudio",
        "searchMessagesFilterVoiceNote", "searchMessagesFilterVideoNote",
        "searchMessagesFilterAnimation",
    };
  }
  return {"searchMessagesFilterDocument"};
}

// Sort across all file filter streams newest-first, deduplicate by
// (chat_id, id), and apply offset/limit slicing.
std::vector<fmt::MessageItem>
merge_and_slice_file_results(std::vector<fmt::MessageItem> &all_files,
                             const SearchArgs &sargs) {
  std::ranges::sort(all_files,
                    [](const fmt::MessageItem &a, const fmt::MessageItem &b) {
                      if (a.date != b.date) {
                        return a.date > b.date;
                      }
                      if (a.id != b.id) {
                        return a.id > b.id;
                      }
                      return a.chat_id > b.chat_id;
                    });
  auto dup_range = std::ranges::unique(
      all_files, [](const fmt::MessageItem &a, const fmt::MessageItem &b) {
        return a.chat_id == b.chat_id && a.id == b.id;
      });
  all_files.erase(dup_range.begin(), dup_range.end());
  return slice_results(all_files, sargs);
}

} // namespace

std::expected<int, std::string>
App::cmd_search_files(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("search", "files");
    return 0;
  }

  auto sargs_res = parse_search_args(args, 20);
  if (!sargs_res) {
    return fail(ExitCode::Usage, sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;
  const std::string type = grm::str::to_lower_ascii(sargs.type_filter);
  if (!is_valid_search_file_type(type)) {
    return fail(ExitCode::Usage,
                "Invalid file type '" + sargs.type_filter +
                    "': expected doc, document, photo, image, video, audio, "
                    "voice, video_note, animation, gif, or all");
  }

  auto scope_res = validate_search_scope(sargs);
  if (!scope_res) {
    return fail(scope_res.error().code, scope_res.error().message);
  }

  if (sargs.query.empty()) {
    print_subcommand_help("search", "files");
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const int64_t chat_id = sargs.chat_id;
  if (chat_id != 0) {
    ensure_chat_loaded(chat_id);
  }
  const size_t target_needed =
      static_cast<size_t>(sargs.offset) + static_cast<size_t>(sargs.limit);
  const bool verbose = is_verbose_mode(options_, sargs.verbose);
  const std::vector<std::string> filter_types =
      resolve_file_search_filters(type);

  std::vector<fmt::MessageItem> all_files;
  bool any_success = false;
  std::string last_error;

  // Gather up to target_needed per filter so --type all never starves later
  // media filters when earlier ones (e.g. documents) already satisfy limit.
  for (const auto &ft : filter_types) {
    int64_t from_message_id = 0;
    std::string next_offset;
    size_t filter_collected = 0;

    while (target_needed > 0 && filter_collected < target_needed) {
      SearchMessagesQuery q;
      q.query = sargs.query;
      q.chat_id = chat_id;
      q.topic_id = sargs.topic_id;
      q.from_message_id = from_message_id;
      q.next_offset = next_offset;
      q.filter_td_type = ft;
      q.chat_list_td_type = scope_res->chat_list_td_type;
      q.chat_type_td_type = scope_res->chat_type_td_type;
      q.since_timestamp = sargs.since_timestamp;
      q.until_timestamp = sargs.until_timestamp;
      q.limit = 100;

      const std::string file_req = build_search_msgs_request(q);
      auto file_res = client_->send_request(chat_id != 0 ? "searchChatMessages"
                                                         : "searchMessages",
                                            file_req, 5.0);
      if (!file_res) {
        last_error = file_res.error();
        break;
      }
      any_success = true;

      auto msgs_arr = file_res->get_array("messages");
      if (msgs_arr.empty()) {
        break;
      }

      const int64_t prev_from_id = from_message_id;
      bool saw_in_or_above_since = (sargs.since_timestamp == 0);
      for (const auto &m : msgs_arr) {
        auto item =
            build_search_message_item(m, resolve_sender_name(m), ft.substr(20));
        if (item.id != 0) {
          from_message_id = item.id;
        }
        if (sargs.since_timestamp > 0 && item.date >= sargs.since_timestamp) {
          saw_in_or_above_since = true;
        }
        if (chat_id != 0) {
          if (sargs.since_timestamp > 0 && item.date < sargs.since_timestamp) {
            continue;
          }
          if (sargs.until_timestamp > 0 && item.date > sargs.until_timestamp) {
            continue;
          }
        }
        item.has_attachment = true;
        all_files.push_back(std::move(item));
        ++filter_collected;
      }

      if (chat_id != 0) {
        if (from_message_id == prev_from_id || !saw_in_or_above_since) {
          break;
        }
      } else {
        next_offset = file_res->get_string("next_offset").value_or("");
        if (next_offset.empty()) {
          break;
        }
      }
    }
  }

  if (!any_success && !last_error.empty()) {
    return fail(ExitCode::TdError, last_error);
  }

  auto result_files = merge_and_slice_file_results(all_files, sargs);
  fmt::Formatter::print_messages(result_files, options_.format,
                                 options_.color_mode, std::cout, verbose,
                                 options_.pretty, options_.fields);
  return 0;
}

} // namespace grm
