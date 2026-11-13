#include "grm/app.hpp"
#include "grm/command_registry.hpp"
#include "grm/command_specs.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/list_options.hpp"
#include "grm/string_utils.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <format>
#include <iostream>
#include <limits>
#include <ranges>
#include <thread>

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

struct SearchArgs {
  std::string query;
  int limit{20};
  int offset{0};
  int64_t chat_id{0};
  std::string type_filter{"doc"};
  bool type_explicit{false};
  bool verbose{false};
};

static std::string extract_user_username(const JsonValue &u) {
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

static bool is_valid_search_file_type(std::string_view type) {
  return type == "doc" || type == "document" || type == "photo" ||
         type == "image" || type == "video" || type == "audio" || type == "all";
}

static std::expected<SearchArgs, std::string>
parse_search_args(const std::vector<std::string> &args,
                  int default_limit = 20) {
  SearchArgs result;
  result.limit = default_limit;
  bool end_of_options = false;

  for (size_t i = 0; i < args.size(); ++i) {
    std::string_view arg(args[i]);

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
      std::string_view val = arg.substr(arg.find('=') + 1);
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
      std::string_view val = arg.substr(arg.find('=') + 1);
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
      std::string_view val = arg.substr(7);
      auto cid_res = parse_int64(val);
      if (!cid_res) {
        return std::unexpected("Invalid chat ID: " + std::string(val));
      }
      result.chat_id = *cid_res;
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
    return std::unexpected(sargs_res.error());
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
  bool verbose =
      sargs.verbose || (options_.verbosity == log::VerbosityLevel::Verbose ||
                        options_.verbosity == log::VerbosityLevel::Debug);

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
                                       options_.color_mode, std::cout, verbose);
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

  std::string lower = query;
  std::ranges::transform(lower, lower.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });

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
    std::string lower_q = query;
    std::ranges::transform(lower_q, lower_q.begin(), [](unsigned char c) {
      return static_cast<char>(std::tolower(c));
    });
    std::string stem = lower_q;
    if (stem.ends_with('s') && stem.length() > 3) {
      stem = stem.substr(0, stem.length() - 1);
    }

    for (const auto &id_val : res_get->get_array("chat_ids")) {
      if (auto id = id_val.as_int64();
          id && std::ranges::find(candidate_ids, *id) == candidate_ids.end()) {
        const std::string info_req = std::format(R"({{"chat_id": {}}})", *id);
        if (auto info_res = client->send_request("getChat", info_req, 0.1)) {
          std::string title = info_res->get_string("title").value_or("");
          std::string lower_title = title;
          std::ranges::transform(lower_title, lower_title.begin(),
                                 [](unsigned char c) {
                                   return static_cast<char>(std::tolower(c));
                                 });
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

  std::string lower_query = query.starts_with('@') ? query.substr(1) : query;
  std::ranges::transform(lower_query, lower_query.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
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

      std::string lower_title = item.title;
      std::ranges::transform(
          lower_title, lower_title.begin(),
          [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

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
    return std::unexpected(sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;
  if (sargs.query.empty()) {
    print_subcommand_help("search", "chats");
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  bool verbose =
      sargs.verbose || (options_.verbosity == log::VerbosityLevel::Verbose ||
                        options_.verbosity == log::VerbosityLevel::Debug);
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

  std::vector<fmt::ChatItem> sliced;
  if (sargs.offset >= 0 &&
      combined.size() > static_cast<size_t>(sargs.offset)) {
    sliced = std::vector<fmt::ChatItem>(combined.begin() + sargs.offset,
                                        combined.end());
    if (sliced.size() > static_cast<size_t>(sargs.limit)) {
      sliced.resize(static_cast<size_t>(sargs.limit));
    }
  }

  fmt::Formatter::print_chats(sliced, options_.format, options_.color_mode,
                              std::cout, verbose);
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
    return std::unexpected(sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;
  if (sargs.query.empty()) {
    print_subcommand_help("search", "supergroups");
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  bool verbose =
      sargs.verbose || (options_.verbosity == log::VerbosityLevel::Verbose ||
                        options_.verbosity == log::VerbosityLevel::Debug);
  const size_t needed =
      static_cast<size_t>(sargs.offset) + static_cast<size_t>(sargs.limit);
  ResolvedChatItems res_items =
      resolve_chat_candidates(client_.get(), sargs.query, needed,
                              [this](int64_t id) { ensure_chat_loaded(id); });

  std::vector<fmt::ChatItem> supergroup_list = res_items.supergroups;
  supergroup_list.insert(supergroup_list.end(), res_items.channels.begin(),
                         res_items.channels.end());

  std::vector<fmt::ChatItem> sliced;
  if (sargs.offset >= 0 &&
      supergroup_list.size() > static_cast<size_t>(sargs.offset)) {
    sliced = std::vector<fmt::ChatItem>(supergroup_list.begin() + sargs.offset,
                                        supergroup_list.end());
    if (sliced.size() > static_cast<size_t>(sargs.limit)) {
      sliced.resize(static_cast<size_t>(sargs.limit));
    }
  }

  fmt::Formatter::print_chats(sliced, options_.format, options_.color_mode,
                              std::cout, verbose);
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
    return std::unexpected(sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;
  if (sargs.query.empty()) {
    print_subcommand_help("search", "msgs");
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const std::string &query = sargs.query;
  const int64_t chat_id = sargs.chat_id;
  if (chat_id != 0) {
    ensure_chat_loaded(chat_id);
  }
  const size_t target_needed =
      static_cast<size_t>(sargs.offset) + static_cast<size_t>(sargs.limit);
  bool verbose =
      sargs.verbose || (options_.verbosity == log::VerbosityLevel::Verbose ||
                        options_.verbosity == log::VerbosityLevel::Debug);

  std::vector<fmt::MessageItem> all_messages;
  int64_t from_message_id = 0;
  std::string next_offset;

  while (target_needed > 0 && all_messages.size() < target_needed) {
    std::string req;
    if (chat_id != 0) {
      req = std::format(
          R"({{"chat_id": {}, "query": "{}", "from_message_id": {}, "offset": 0, "limit": 100}})",
          chat_id, escape_json_string(query), from_message_id);
    } else {
      req = std::format(R"({{"query": "{}", "offset": "{}", "limit": 100}})",
                        escape_json_string(query),
                        escape_json_string(next_offset));
    }

    auto call = client_->send_request(
        chat_id != 0 ? "searchChatMessages" : "searchMessages", req, 5.0);
    if (!call) {
      break;
    }

    auto msgs_arr = call->get_array("messages");
    if (msgs_arr.empty()) {
      break;
    }

    const int64_t prev_from_id = from_message_id;
    for (const auto &m : msgs_arr) {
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

      all_messages.push_back(item);
      if (item.id != 0) {
        from_message_id = item.id;
      }
    }

    if (chat_id != 0) {
      if (from_message_id == prev_from_id) {
        break;
      }
    } else {
      next_offset = call->get_string("next_offset").value_or("");
      if (next_offset.empty()) {
        break;
      }
    }
  }

  std::vector<fmt::MessageItem> result_messages;
  if (sargs.offset >= 0 &&
      all_messages.size() > static_cast<size_t>(sargs.offset)) {
    result_messages = std::vector<fmt::MessageItem>(
        all_messages.begin() + sargs.offset, all_messages.end());
    if (sargs.limit >= 0 &&
        result_messages.size() > static_cast<size_t>(sargs.limit)) {
      result_messages.resize(static_cast<size_t>(sargs.limit));
    }
  }

  fmt::Formatter::print_messages(result_messages, options_.format,
                                 options_.color_mode, std::cout, verbose);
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
    return std::unexpected(sargs_res.error());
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
  bool verbose =
      sargs.verbose || (options_.verbosity == log::VerbosityLevel::Verbose ||
                        options_.verbosity == log::VerbosityLevel::Debug);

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
                              std::cout, verbose);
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
    return std::unexpected(sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;
  if (sargs.query.empty()) {
    print_subcommand_help("search", "channels");
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  bool verbose =
      sargs.verbose || (options_.verbosity == log::VerbosityLevel::Verbose ||
                        options_.verbosity == log::VerbosityLevel::Debug);
  const size_t needed =
      static_cast<size_t>(sargs.offset) + static_cast<size_t>(sargs.limit);
  ResolvedChatItems res_items =
      resolve_chat_candidates(client_.get(), sargs.query, needed,
                              [this](int64_t id) { ensure_chat_loaded(id); });

  std::vector<fmt::ChatItem> sliced;
  if (sargs.offset >= 0 &&
      res_items.channels.size() > static_cast<size_t>(sargs.offset)) {
    sliced = std::vector<fmt::ChatItem>(
        res_items.channels.begin() + sargs.offset, res_items.channels.end());
    if (sargs.limit >= 0 && sliced.size() > static_cast<size_t>(sargs.limit)) {
      sliced.resize(static_cast<size_t>(sargs.limit));
    }
  }

  fmt::Formatter::print_chats(sliced, options_.format, options_.color_mode,
                              std::cout, verbose);
  return 0;
}

std::expected<int, std::string>
App::cmd_search_files(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("search", "files");
    return 0;
  }

  auto sargs_res = parse_search_args(args, 20);
  if (!sargs_res) {
    return std::unexpected(sargs_res.error());
  }
  const SearchArgs &sargs = *sargs_res;
  const std::string &type = sargs.type_filter;
  if (!is_valid_search_file_type(type)) {
    return std::unexpected(
        "Invalid file type '" + type +
        "': expected doc, document, photo, image, video, audio, or all");
  }
  if (sargs.query.empty()) {
    print_subcommand_help("search", "files");
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const std::string &query = sargs.query;
  const size_t target_needed =
      static_cast<size_t>(sargs.offset) + static_cast<size_t>(sargs.limit);
  bool verbose =
      sargs.verbose || (options_.verbosity == log::VerbosityLevel::Verbose ||
                        options_.verbosity == log::VerbosityLevel::Debug);

  std::vector<std::string> filter_types;
  if (type == "photo" || type == "image") {
    filter_types = {"searchMessagesFilterPhoto"};
  } else if (type == "video") {
    filter_types = {"searchMessagesFilterVideo"};
  } else if (type == "audio") {
    filter_types = {"searchMessagesFilterAudio"};
  } else if (type == "all") {
    filter_types = {
        "searchMessagesFilterDocument",
        "searchMessagesFilterPhoto",
        "searchMessagesFilterVideo",
        "searchMessagesFilterAudio",
    };
  } else {
    filter_types = {"searchMessagesFilterDocument"};
  }

  std::vector<fmt::MessageItem> all_files;
  const std::string escaped_query = escape_json_string(query);

  for (const auto &ft : filter_types) {
    std::string next_offset;

    while (target_needed > 0 && all_files.size() < target_needed) {
      const std::string file_req = std::format(
          R"({{"query": "{}", "filter": {{"@type": "{}"}}, "offset": "{}", "limit": 100}})",
          escaped_query, ft, escape_json_string(next_offset));
      auto file_res = client_->send_request("searchMessages", file_req, 5.0);
      if (!file_res) {
        break;
      }

      auto msgs_arr = file_res->get_array("messages");
      if (msgs_arr.empty()) {
        break;
      }

      for (const auto &m : msgs_arr) {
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
            item.attachment_type = ft.substr(20);
          }
          if (auto text_obj = content->get_object("caption")) {
            item.text = text_obj->get_string("text").value_or("");
          }
        }

        all_files.push_back(item);
      }

      next_offset = file_res->get_string("next_offset").value_or("");
      if (next_offset.empty()) {
        break;
      }
    }

    if (target_needed > 0 && all_files.size() >= target_needed) {
      break;
    }
  }

  std::vector<fmt::MessageItem> result_files;
  if (sargs.offset >= 0 &&
      all_files.size() > static_cast<size_t>(sargs.offset)) {
    result_files = std::vector<fmt::MessageItem>(
        all_files.begin() + sargs.offset, all_files.end());
    if (sargs.limit >= 0 &&
        result_files.size() > static_cast<size_t>(sargs.limit)) {
      result_files.resize(static_cast<size_t>(sargs.limit));
    }
  }

  fmt::Formatter::print_messages(result_files, options_.format,
                                 options_.color_mode, std::cout, verbose);
  return 0;
}

} // namespace grm
