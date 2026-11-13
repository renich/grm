#include "grm/app.hpp"
#include "grm/exporter.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/list_options.hpp"
#include "grm/logger.hpp"
#include "grm/payloads.hpp"
#include "grm/string_utils.hpp"
#include "grm/uploader.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <limits>
#include <regex>
#include <thread>

namespace grm {

static std::string extract_message_text(const JsonValue &m) {
  auto content = m.get_object("content");
  if (!content) {
    return "";
  }

  auto type_str = content->get_type().value_or("");
  if (type_str == "messageText") {
    if (auto text_obj = content->get_object("text")) {
      return text_obj->get_string("text").value_or("");
    }
  } else if (type_str == "messagePhoto" || type_str == "messageDocument" ||
             type_str == "messageVideo" || type_str == "messageAudio") {
    if (auto caption_obj = content->get_object("caption")) {
      std::string cap = caption_obj->get_string("text").value_or("");
      return cap.empty() ? ("[" + type_str + "]") : cap;
    }
    return "[" + type_str + "]";
  } else if (!type_str.empty()) {
    return "[" + type_str + "]";
  }

  return "";
}

SenderInfo App::resolve_sender_info(const JsonValue &message_obj) {
  auto sender_obj = message_obj.get_object("sender_id");
  if (!sender_obj) {
    return SenderInfo{};
  }

  std::string type_str = sender_obj->get_type().value_or("");
  if (type_str == "messageSenderUser") {
    int64_t user_id = sender_obj->get_int("user_id").value_or(0);
    if (user_id == 0) {
      return SenderInfo{};
    }

    {
      std::scoped_lock lock(sender_cache_mutex_);
      if (auto it = sender_cache_.find(user_id); it != sender_cache_.end()) {
        return it->second;
      }
    }

    std::string payload = std::format(R"({{"user_id": {}}})", user_id);
    auto res = client_->send_request("getUser", payload, 5.0);
    if (!res) {
      SenderInfo fallback{
          .chosen_name = std::format("User {}", user_id),
          .full_name = "",
          .username = "",
          .id = user_id,
      };
      std::scoped_lock lock(sender_cache_mutex_);
      sender_cache_[user_id] = fallback;
      return fallback;
    }

    std::string first_name = res->get_string("first_name").value_or("");
    std::string last_name = res->get_string("last_name").value_or("");
    std::string username = res->get_string("username").value_or("");
    if (username.empty()) {
      if (auto usernames_obj = res->get_object("usernames")) {
        username = usernames_obj->get_string("editable_username").value_or("");
        if (username.empty()) {
          auto active = usernames_obj->get_array("active_usernames");
          if (!active.empty()) {
            username = active[0].as_string().value_or("");
          }
        }
      }
    }

    std::string full_name = first_name;
    if (!last_name.empty()) {
      if (!full_name.empty()) {
        full_name += ' ';
      }
      full_name += last_name;
    }

    std::string chosen_name;
    if (options_.name_format == NameFormat::Username) {
      if (!username.empty()) {
        chosen_name = "@" + username;
      } else if (!full_name.empty()) {
        chosen_name = full_name;
      } else {
        chosen_name = std::format("User {}", user_id);
      }
    } else {
      if (!full_name.empty()) {
        chosen_name = full_name;
      } else if (!username.empty()) {
        chosen_name = "@" + username;
      } else {
        chosen_name = std::format("User {}", user_id);
      }
    }

    SenderInfo info{
        .chosen_name = chosen_name,
        .full_name = full_name,
        .username = username,
        .id = user_id,
    };
    {
      std::scoped_lock lock(sender_cache_mutex_);
      sender_cache_[user_id] = info;
    }
    return info;
  }

  if (type_str == "messageSenderChat") {
    int64_t sender_chat_id = sender_obj->get_int("chat_id").value_or(0);
    if (sender_chat_id == 0) {
      return SenderInfo{};
    }

    {
      std::scoped_lock lock(sender_cache_mutex_);
      if (auto it = sender_cache_.find(sender_chat_id);
          it != sender_cache_.end()) {
        return it->second;
      }
    }

    std::string payload = std::format(R"({{"chat_id": {}}})", sender_chat_id);
    auto res = client_->send_request("getChat", payload, 5.0);
    if (!res) {
      SenderInfo fallback{
          .chosen_name = std::format("Chat {}", sender_chat_id),
          .full_name = "",
          .username = "",
          .id = sender_chat_id,
      };
      std::scoped_lock lock(sender_cache_mutex_);
      sender_cache_[sender_chat_id] = fallback;
      return fallback;
    }

    std::string title = res->get_string("title").value_or("");
    std::string name =
        title.empty() ? std::format("Chat {}", sender_chat_id) : title;
    SenderInfo info{
        .chosen_name = name,
        .full_name = name,
        .username = "",
        .id = sender_chat_id,
    };
    {
      std::scoped_lock lock(sender_cache_mutex_);
      sender_cache_[sender_chat_id] = info;
    }
    return info;
  }

  return SenderInfo{};
}

std::string App::resolve_sender_name(const JsonValue &message_obj) {
  return resolve_sender_info(message_obj).chosen_name;
}

std::expected<int64_t, std::string>
App::parse_since_timestamp(std::string_view raw_str) {
  if (raw_str.empty()) {
    return std::unexpected("Empty since duration/date string");
  }

  size_t start = raw_str.find_first_not_of(" \t\n\r");
  size_t end = raw_str.find_last_not_of(" \t\n\r");
  if (start == std::string_view::npos) {
    return std::unexpected("Empty since duration/date string");
  }
  std::string str(raw_str.substr(start, end - start + 1));
  for (char &c : str) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }

  if (str.ends_with(" ago")) {
    str = str.substr(0, str.size() - 4);
    size_t e = str.find_last_not_of(" \t");
    if (e != std::string::npos) {
      str = str.substr(0, e + 1);
    }
  }

  const int64_t now_sec =
      std::chrono::duration_cast<std::chrono::seconds>(
          std::chrono::system_clock::now().time_since_epoch())
          .count();

  if (str == "yesterday") {
    return now_sec - 86400;
  }
  if (str == "today") {
    auto t_now = static_cast<std::time_t>(now_sec);
    std::tm tm_now = {};
    gmtime_r(&t_now, &tm_now);
    tm_now.tm_hour = 0;
    tm_now.tm_min = 0;
    tm_now.tm_sec = 0;
    return static_cast<int64_t>(timegm(&tm_now));
  }

  if (str.find_first_not_of("0123456789") == std::string::npos &&
      str.size() >= 9) {
    if (auto val = parse_int64(str)) {
      return *val;
    }
  }

  int64_t num = 0;
  size_t idx = 0;
  bool num_overflow = false;
  while (idx < str.size() &&
         std::isdigit(static_cast<unsigned char>(str[idx]))) {
    const auto digit = static_cast<int64_t>(str[idx] - '0');
    if (num > (std::numeric_limits<int64_t>::max() - digit) / 10) {
      num_overflow = true;
      break;
    }
    num = (num * 10) + digit;
    idx++;
  }

  if (num_overflow) {
    return std::unexpected(
        std::format("Since duration '{}' overflows integer range.", raw_str));
  }

  if (idx > 0) {
    while (idx < str.size() && (str[idx] == ' ' || str[idx] == '\t')) {
      idx++;
    }

    if (idx < str.size()) {
      std::string_view unit_str = std::string_view(str).substr(idx);
      int64_t multiplier = 0;
      if (unit_str == "s" || unit_str == "sec" || unit_str == "second" ||
          unit_str == "seconds") {
        multiplier = 1;
      } else if (unit_str == "m" || unit_str == "min" || unit_str == "minute" ||
                 unit_str == "minutes") {
        multiplier = 60;
      } else if (unit_str == "h" || unit_str == "hr" || unit_str == "hour" ||
                 unit_str == "hours") {
        multiplier = 3600;
      } else if (unit_str == "d" || unit_str == "day" || unit_str == "days") {
        multiplier = 86400;
      } else if (unit_str == "w" || unit_str == "week" || unit_str == "weeks") {
        multiplier = 604800;
      } else if (unit_str == "mon" || unit_str == "month" ||
                 unit_str == "months") {
        multiplier = 2592000;
      } else if (unit_str == "y" || unit_str == "year" || unit_str == "years") {
        multiplier = 31536000;
      }

      if (multiplier > 0) {
        if (num > std::numeric_limits<int64_t>::max() / multiplier) {
          return std::unexpected(std::format(
              "Since duration '{}' overflows integer range.", raw_str));
        }
        const int64_t delta = num * multiplier;
        if (now_sec < std::numeric_limits<int64_t>::min() + delta) {
          return std::unexpected(std::format(
              "Since duration '{}' overflows timestamp range.", raw_str));
        }
        return now_sec - delta;
      }
    }
  }

  if (str.size() >= 10 && str[4] == '-' && str[7] == '-') {
    int year = 0;
    int mon = 0;
    int day = 0;
    auto r1 = std::from_chars(str.data(), str.data() + 4, year);
    auto r2 = std::from_chars(str.data() + 5, str.data() + 7, mon);
    auto r3 = std::from_chars(str.data() + 8, str.data() + 10, day);
    const bool date_parsed =
        (r1.ec == std::errc{} && r1.ptr == str.data() + 4) &&
        (r2.ec == std::errc{} && r2.ptr == str.data() + 7) &&
        (r3.ec == std::errc{} && r3.ptr == str.data() + 10);
    if (date_parsed && year >= 1900 && mon >= 1 && mon <= 12 && day >= 1 &&
        day <= 31) {
      std::tm tm_buf = {};
      tm_buf.tm_year = year - 1900;
      tm_buf.tm_mon = mon - 1;
      tm_buf.tm_mday = day;
      bool valid_datetime = (str.size() == 10);
      if ((str.size() == 19 || (str.size() == 20 && str[19] == 'z')) &&
          (str[10] == ' ' || str[10] == 't') && str[13] == ':' &&
          str[16] == ':') {
        int hour = 0;
        int min = 0;
        int sec = 0;
        auto rh = std::from_chars(str.data() + 11, str.data() + 13, hour);
        auto rm = std::from_chars(str.data() + 14, str.data() + 16, min);
        auto rs = std::from_chars(str.data() + 17, str.data() + 19, sec);
        if (rh.ec == std::errc{} && rh.ptr == str.data() + 13 &&
            rm.ec == std::errc{} && rm.ptr == str.data() + 16 &&
            rs.ec == std::errc{} && rs.ptr == str.data() + 19 && hour >= 0 &&
            hour <= 23 && min >= 0 && min <= 59 && sec >= 0 && sec <= 59) {
          tm_buf.tm_hour = hour;
          tm_buf.tm_min = min;
          tm_buf.tm_sec = sec;
          valid_datetime = true;
        }
      }
      if (valid_datetime) {
        std::tm check_tm = tm_buf;
        time_t t = timegm(&check_tm);
        if (t != -1 && check_tm.tm_year == tm_buf.tm_year &&
            check_tm.tm_mon == tm_buf.tm_mon &&
            check_tm.tm_mday == tm_buf.tm_mday) {
          return static_cast<int64_t>(t);
        }
      }
    }
  }

  return std::unexpected(
      std::format("Invalid since format '{}'. Expected duration (e.g. '1 day "
                  "ago', '3 days ago', '2h', '30m'), ISO date (YYYY-MM-DD), or "
                  "timestamp.",
                  raw_str));
}

static bool contains_icase(std::string_view haystack, std::string_view needle) {
  if (needle.empty()) {
    return true;
  }
  auto it = std::ranges::search(haystack, needle, [](char a, char b) {
    return std::tolower(static_cast<unsigned char>(a)) ==
           std::tolower(static_cast<unsigned char>(b));
  });
  return !it.empty();
}

std::expected<int, std::string>
App::cmd_msg_ls(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "ls");
    return 0;
  }

  std::vector<std::string> filtered_args;
  std::vector<std::string> sender_patterns;
  bool end_of_options = false;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &raw = args[i];
    if (!end_of_options && raw == "--") {
      end_of_options = true;
      filtered_args.push_back(raw);
      continue;
    }
    if (!end_of_options &&
        (raw == "-f" || raw == "--filter" || raw == "-n" || raw == "--limit" ||
         raw == "-t" || raw == "--topic" || raw == "-S" || raw == "--since")) {
      filtered_args.push_back(raw);
      if (i + 1 < args.size()) {
        filtered_args.push_back(args[++i]);
      }
      continue;
    }
    if (!end_of_options && raw == "--sender") {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for --sender");
      }
      sender_patterns.push_back(args[++i]);
      continue;
    }
    if (!end_of_options && raw.starts_with("--sender=")) {
      std::string val = raw.substr(9);
      if (val.empty()) {
        return std::unexpected("Missing value for --sender");
      }
      sender_patterns.push_back(std::move(val));
      continue;
    }
    filtered_args.push_back(raw);
  }

  std::vector<std::string> positionals;
  auto opts_res = ListOptions::parse(filtered_args, positionals);
  if (!opts_res) {
    print_subcommand_help("msg", "ls");
    return std::unexpected(opts_res.error());
  }
  const auto &opts = *opts_res;

  if (opts.limit <= 0) {
    return std::unexpected("Limit must be a positive integer.");
  }

  std::regex sender_regex;
  bool has_sender_filter = false;
  if (!sender_patterns.empty()) {
    std::string combined;
    for (size_t i = 0; i < sender_patterns.size(); ++i) {
      if (i > 0) {
        combined += '|';
      }
      combined += std::format("({})", sender_patterns[i]);
    }
    try {
      sender_regex = std::regex(combined, std::regex::icase);
      has_sender_filter = true;
    } catch (const std::regex_error &e) {
      return std::unexpected("Invalid sender pattern: " +
                             std::string(e.what()));
    }
  }

  if (positionals.empty()) {
    print_subcommand_help("msg", "ls");
    return std::unexpected(
        "Usage: grm msg ls [-t|--topic <id>] [-n|--limit <N>] [--since "
        "<duration|date>] [-f|--filter <pattern>]... [--sender <pattern>] "
        "[-r|--reverse] <chat_id>");
  }
  if (positionals.size() > 1) {
    return std::unexpected("Unexpected extra argument: " + positionals[1]);
  }

  auto cid_res = parse_int64(positionals[0]);
  if (!cid_res) {
    return std::unexpected(cid_res.error());
  }
  const int64_t chat_id = *cid_res;
  const int64_t topic_id = opts.topic_id;

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  ensure_chat_loaded(chat_id);

  std::vector<fmt::MessageItem> items;
  int64_t from_msg_id = 0;
  int empty_retries = 0;
  const auto target_limit = static_cast<size_t>(opts.limit);
  const int max_batches = (has_sender_filter || opts.has_filter) ? 100 : 15;

  int batch_count = 0;
  bool reached_since_cutoff = false;
  while (!reached_since_cutoff) {
    if (++batch_count > max_batches) {
      break;
    }
    constexpr int fetch_limit = 100;
    const int64_t prev_from_msg_id = from_msg_id;

    std::string method_name;
    std::string payload;
    if (topic_id > 0) {
      method_name = "getForumTopicHistory";
      payload = std::format(
          R"({{
            "chat_id": {},
            "forum_topic_id": {},
            "from_message_id": {},
            "offset": 0,
            "limit": {}
          }})",
          chat_id, topic_id, from_msg_id, fetch_limit);
    } else {
      method_name = "getChatHistory";
      payload = std::format(
          R"({{
            "chat_id": {},
            "from_message_id": {},
            "offset": 0,
            "limit": {},
            "only_local": false
          }})",
          chat_id, from_msg_id, fetch_limit);
    }

    auto res = client_->send_request(method_name, payload, 15.0);
    if (!res && from_msg_id == 0 && items.empty()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(300));
      res = client_->send_request(method_name, payload, 15.0);
    }

    if (!res) {
      if (items.empty()) {
        return std::unexpected("Failed to get chat history: " + res.error());
      }
      break;
    }

    auto batch = res->get_array("messages");
    if (batch.empty()) {
      if (from_msg_id != 0) {
        break;
      }
      empty_retries++;
      if (empty_retries > 2) {
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(150));
      continue;
    }

    empty_retries = 0;

    for (const auto &m : batch) {
      auto id = m.get_int("id").value_or(0);
      if (id != 0) {
        from_msg_id = id;
      }

      int64_t msg_date = m.get_int("date").value_or(0);
      if (!opts.matches_since(msg_date)) {
        reached_since_cutoff = true;
        break;
      }

      SenderInfo info = resolve_sender_info(m);
      if (has_sender_filter) {
        const std::string at_user =
            info.username.empty() ? "" : ("@" + info.username);
        const std::string id_str = info.id != 0 ? std::to_string(info.id) : "";
        bool matches_sender =
            std::regex_search(info.chosen_name, sender_regex) ||
            (!info.username.empty() &&
             std::regex_search(info.username, sender_regex)) ||
            (!at_user.empty() && std::regex_search(at_user, sender_regex)) ||
            (!info.full_name.empty() &&
             std::regex_search(info.full_name, sender_regex)) ||
            (!id_str.empty() && std::regex_search(id_str, sender_regex));
        if (!matches_sender) {
          continue;
        }
      }

      std::string text = extract_message_text(m);
      if (!text.empty()) {
        bool has_attach = false;
        std::string attach_type;
        if (auto content = m.get_object("content")) {
          std::string type_str = content->get_type().value_or("");
          if (type_str == "messageDocument") {
            has_attach = true;
            attach_type = "document";
          } else if (type_str == "messagePhoto") {
            has_attach = true;
            attach_type = "photo";
          } else if (type_str == "messageVideo") {
            has_attach = true;
            attach_type = "video";
          } else if (type_str == "messageAudio") {
            has_attach = true;
            attach_type = "audio";
          } else if (type_str == "messageAnimation") {
            has_attach = true;
            attach_type = "animation";
          } else if (type_str == "messageVoiceNote") {
            has_attach = true;
            attach_type = "voice";
          } else if (type_str == "messageVideoNote") {
            has_attach = true;
            attach_type = "video_note";
          } else if (type_str == "messageSticker") {
            has_attach = true;
            attach_type = "sticker";
          }
        }
        if (opts.has_filter) {
          const std::string at_user =
              info.username.empty() ? "" : ("@" + info.username);
          const std::string id_str =
              info.id != 0 ? std::to_string(info.id) : "";
          bool matches_filter = opts.matches_filter_multi({
              text,
              info.chosen_name,
              info.username,
              at_user,
              info.full_name,
              id_str,
              attach_type,
          });
          if (!matches_filter) {
            continue;
          }
        }
        items.push_back(fmt::MessageItem{
            .id = id,
            .chat_id = chat_id,
            .topic_id = topic_id,
            .date = msg_date,
            .sender = info.chosen_name,
            .text = text,
            .has_attachment = has_attach,
            .attachment_type = attach_type,
        });
        if (opts.since_timestamp == 0 && items.size() >= target_limit) {
          reached_since_cutoff = true;
          break;
        }
      }
    }

    if (from_msg_id == prev_from_msg_id) {
      break;
    }
  }

  std::ranges::sort(items,
                    [](const fmt::MessageItem &a, const fmt::MessageItem &b) {
                      if (a.date != b.date) {
                        return a.date < b.date;
                      }
                      return a.id < b.id;
                    });
  auto last = std::ranges::unique(
      items, [](const fmt::MessageItem &a, const fmt::MessageItem &b) {
        return a.id == b.id;
      });
  items.erase(last.begin(), items.end());

  if (items.size() > target_limit) {
    items.erase(items.begin(),
                items.end() - static_cast<std::ptrdiff_t>(target_limit));
  }

  if (opts.reverse_order) {
    std::ranges::reverse(items);
  }

  fmt::Formatter::render(items, "msg.ls", options_.format, options_.color_mode,
                         std::cout,
                         (options_.verbosity >= log::VerbosityLevel::Verbose));
  return 0;
}

std::expected<int, std::string>
App::cmd_msg_export(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "export");
    return 0;
  }

  int64_t chat_id = 0;
  bool chat_id_set = false;
  int64_t topic_id = 0;

  std::string format_type = "json";
  std::filesystem::path out_path;
  int export_limit = 1000;
  bool end_of_options = false;

  for (size_t i = 0; i < args.size(); ++i) {
    std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && (arg == "-f" || arg == "--format")) {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + args[i]);
      }
      format_type = args[++i];
    } else if (!end_of_options && arg.starts_with("--format=")) {
      format_type = std::string(arg.substr(9));
    } else if (!end_of_options && (arg == "-o" || arg == "--output")) {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + args[i]);
      }
      out_path = args[++i];
    } else if (!end_of_options && arg.starts_with("--output=")) {
      out_path = std::string(arg.substr(9));
    } else if (!end_of_options && (arg == "-t" || arg == "--topic")) {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + args[i]);
      }
      auto tid = parse_int64(args[++i]);
      if (!tid) {
        return std::unexpected("Invalid topic ID: " + args[i]);
      }
      topic_id = *tid;
    } else if (!end_of_options && arg.starts_with("--topic=")) {
      std::string_view val = arg.substr(8);
      auto tid = parse_int64(val);
      if (!tid) {
        return std::unexpected("Invalid topic ID: " + std::string(val));
      }
      topic_id = *tid;
    } else if (!end_of_options && (arg == "-n" || arg == "--limit")) {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + args[i]);
      }
      auto lim = parse_int32(args[++i]);
      if (!lim) {
        return std::unexpected("Invalid limit: " + args[i]);
      }
      export_limit = *lim;
    } else if (!end_of_options && arg.starts_with("--limit=")) {
      std::string_view val = arg.substr(8);
      auto lim = parse_int32(val);
      if (!lim) {
        return std::unexpected("Invalid limit: " + std::string(val));
      }
      export_limit = *lim;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return std::unexpected("Unknown option: " + std::string(arg));
    } else if (!chat_id_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return std::unexpected("Invalid chat ID: " + std::string(arg));
      }
      chat_id = *cid;
      chat_id_set = true;
    } else if (arg == "csv" || arg == "json" || arg == "jsonl" ||
               arg == "ndjson" || arg == "markdown" || arg == "md") {
      format_type = std::string(arg);
    } else if (out_path.empty()) {
      out_path = std::string(arg);
    } else {
      return std::unexpected("Unexpected extra argument: " + std::string(arg));
    }
  }

  if (!chat_id_set) {
    print_subcommand_help("msg", "export");
    return std::unexpected(
        "Usage: grm msg export [-f csv|json|jsonl|markdown] [-o file] "
        "[-t topic_id] [-n limit] <chat_id>");
  }

  if (export_limit <= 0) {
    return std::unexpected("Limit must be a positive integer.");
  }

  if (format_type != "csv" && format_type != "json" && format_type != "jsonl" &&
      format_type != "ndjson" && format_type != "markdown" &&
      format_type != "md") {
    return std::unexpected("Unsupported export format: " + format_type);
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  ensure_chat_loaded(chat_id);

  std::vector<fmt::MessageItem> items;
  int64_t from_msg_id = 0;
  int empty_retries = 0;

  while (items.size() < static_cast<size_t>(export_limit)) {
    const int64_t prev_from_msg_id = from_msg_id;
    const std::string method_name =
        (topic_id > 0) ? "getForumTopicHistory" : "getChatHistory";
    const std::string payload = (topic_id > 0)
                                    ? std::format(
                                          R"({{
                    "chat_id": {},
                    "forum_topic_id": {},
                    "from_message_id": {},
                    "offset": 0,
                    "limit": 100
                  }})",
                                          chat_id, topic_id, from_msg_id)
                                    : std::format(
                                          R"({{
                    "chat_id": {},
                    "from_message_id": {},
                    "offset": 0,
                    "limit": 100,
                    "only_local": false
                  }})",
                                          chat_id, from_msg_id);

    auto res = client_->send_request(method_name, payload, 10.0);
    if (!res) {
      if (items.empty()) {
        return std::unexpected("Failed to get chat history: " + res.error());
      }
      break;
    }

    auto batch = res->get_array("messages");
    if (batch.empty()) {
      if (from_msg_id != 0) {
        break;
      }
      empty_retries++;
      if (empty_retries > 2) {
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(150));
      continue;
    }

    empty_retries = 0;
    for (const auto &m : batch) {
      auto id = m.get_int("id").value_or(0);
      if (id != 0) {
        from_msg_id = id;
      }
      int64_t msg_topic_id = m.get_int("message_thread_id").value_or(0);
      if (msg_topic_id == 0) {
        if (auto top_obj = m.get_object("topic_id")) {
          msg_topic_id = top_obj->get_int("forum_topic_id")
                             .or_else([&] {
                               return top_obj->get_int("message_thread_id");
                             })
                             .value_or(0);
        }
      }
      if (msg_topic_id == 0 && topic_id > 0) {
        msg_topic_id = topic_id;
      }
      if (topic_id > 0 && msg_topic_id != topic_id) {
        continue;
      }
      std::string text = extract_message_text(m);
      if (!text.empty()) {
        int64_t msg_date = m.get_int("date").value_or(0);
        items.push_back(fmt::MessageItem{
            .id = id,
            .chat_id = chat_id,
            .topic_id = msg_topic_id,
            .date = msg_date,
            .sender = resolve_sender_name(m),
            .text = text,
            .has_attachment = false,
            .attachment_type = "",
        });
        if (items.size() >= static_cast<size_t>(export_limit)) {
          break;
        }
      }
    }

    if (from_msg_id == prev_from_msg_id) {
      break;
    }
  }

  std::ranges::sort(items,
                    [](const fmt::MessageItem &a, const fmt::MessageItem &b) {
                      if (a.date != b.date) {
                        return a.date < b.date;
                      }
                      return a.id < b.id;
                    });
  auto dup_range = std::ranges::unique(
      items, [](const fmt::MessageItem &a, const fmt::MessageItem &b) {
        return a.id == b.id;
      });
  items.erase(dup_range.begin(), items.end());

  std::ofstream out_file;
  std::ostream *out_stream = &std::cout;
  if (!out_path.empty()) {
    out_file.open(out_path, std::ios::trunc);
    if (!out_file.is_open()) {
      return std::unexpected("Failed to open output file: " +
                             out_path.string());
    }
    out_stream = &out_file;
  }

  if (format_type == "csv") {
    std::vector<MessageRecord> records;
    records.reserve(items.size());
    for (const auto &item : items) {
      records.push_back(MessageRecord{
          .id = item.id,
          .chat_id = item.chat_id,
          .date = item.date,
          .sender = item.sender,
          .text = item.text,
      });
    }
    Exporter::write_csv(records, *out_stream);
  } else {
    fmt::OutputFormat format = fmt::OutputFormat::Json;
    if (format_type == "jsonl" || format_type == "ndjson") {
      format = fmt::OutputFormat::JsonL;
    } else if (format_type == "markdown" || format_type == "md") {
      format = fmt::OutputFormat::Markdown;
    }
    fmt::Formatter::render(
        items, "msg.export", format, options_.color_mode, *out_stream,
        (options_.verbosity >= log::VerbosityLevel::Verbose));
  }

  out_stream->flush();
  if (!out_path.empty() && !out_file.good()) {
    return std::unexpected("Failed to write output file: " + out_path.string());
  }
  grm::log::info(std::format("Exported {} messages.", items.size()));
  return 0;
}

std::expected<int, std::string>
App::cmd_msg_search(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "search");
    return 0;
  }

  int64_t chat_id = 0;
  bool chat_id_set = false;
  int64_t topic_id = 0;

  std::string query;
  int search_limit = 100;

  int64_t since_timestamp = 0;
  std::vector<std::string> filter_patterns;
  bool end_of_options = false;

  for (size_t i = 0; i < args.size(); ++i) {
    std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && (arg == "-q" || arg == "--query")) {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + args[i]);
      }
      query = args[++i];
    } else if (!end_of_options && arg.starts_with("--query=")) {
      query = std::string(arg.substr(8));
    } else if (!end_of_options && (arg == "-t" || arg == "--topic")) {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + args[i]);
      }
      auto tid = parse_int64(args[++i]);
      if (!tid) {
        return std::unexpected("Invalid topic ID: " + args[i]);
      }
      topic_id = *tid;
    } else if (!end_of_options && arg.starts_with("--topic=")) {
      std::string_view val = arg.substr(8);
      auto tid = parse_int64(val);
      if (!tid) {
        return std::unexpected("Invalid topic ID: " + std::string(val));
      }
      topic_id = *tid;
    } else if (!end_of_options && (arg == "-n" || arg == "--limit")) {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + args[i]);
      }
      auto lim = parse_int32(args[++i]);
      if (!lim) {
        return std::unexpected("Invalid limit: " + args[i]);
      }
      search_limit = *lim;
    } else if (!end_of_options && arg.starts_with("--limit=")) {
      std::string_view val = arg.substr(8);
      auto lim = parse_int32(val);
      if (!lim) {
        return std::unexpected("Invalid limit: " + std::string(val));
      }
      search_limit = *lim;
    } else if (!end_of_options && (arg == "-S" || arg == "--since")) {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + args[i]);
      }
      if (auto ts = parse_since_timestamp(args[++i])) {
        since_timestamp = *ts;
      } else {
        return std::unexpected(ts.error());
      }
    } else if (!end_of_options && arg.starts_with("--since=")) {
      if (auto ts = parse_since_timestamp(arg.substr(8))) {
        since_timestamp = *ts;
      } else {
        return std::unexpected(ts.error());
      }
    } else if (!end_of_options &&
               (arg == "-f" || arg == "--filter" || arg == "--sender")) {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + args[i]);
      }
      filter_patterns.emplace_back(args[++i]);
    } else if (!end_of_options &&
               (arg.starts_with("--filter=") || arg.starts_with("--sender="))) {
      const size_t eq = arg.find('=');
      filter_patterns.emplace_back(arg.substr(eq + 1));
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return std::unexpected("Unknown option: " + std::string(arg));
    } else if (!chat_id_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return std::unexpected("Invalid chat ID: " + std::string(arg));
      }
      chat_id = *cid;
      chat_id_set = true;
    } else if (query.empty()) {
      query = std::string(arg);
    } else {
      return std::unexpected("Unexpected extra argument: " + std::string(arg));
    }
  }

  if (!chat_id_set || query.empty()) {
    print_subcommand_help("msg", "search");
    return std::unexpected(
        "Usage: grm msg search <chat_id> [-t|--topic <id>] [-q|--query "
        "\"<query>\"] [-n|--limit "
        "<N>] [--since <duration|date>] [-f|--filter <pattern>]...");
  }

  if (search_limit <= 0) {
    return std::unexpected("Limit must be a positive integer.");
  }
  const int tdlib_limit = std::clamp(search_limit, 1, 100);

  std::regex filter_regex;
  bool has_filter = false;
  if (!filter_patterns.empty()) {
    std::string combined;
    for (size_t i = 0; i < filter_patterns.size(); ++i) {
      if (i > 0) {
        combined += '|';
      }
      combined += std::format("({})", filter_patterns[i]);
    }
    try {
      filter_regex = std::regex(combined, std::regex::icase);
      has_filter = true;
    } catch (const std::regex_error &e) {
      return std::unexpected("Invalid filter pattern: " +
                             std::string(e.what()));
    }
  }

  std::regex search_regex;
  bool use_search_regex = false;
  try {
    search_regex = std::regex(query, std::regex::icase);
    use_search_regex = true;
  } catch (const std::regex_error &) {
    use_search_regex = false;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  ensure_chat_loaded(chat_id);

  std::string topic_part =
      (topic_id > 0)
          ? std::format(
                R"(, "topic_id": {{"@type": "messageTopicForum", "forum_topic_id": {}}})",
                topic_id)
          : "";
  const std::string payload = std::format(
      R"({{"chat_id": {}, "query": "{}", "from_message_id": 0, "offset": 0, "limit": {}{}}})",
      chat_id, escape_json_string(query), tdlib_limit, topic_part);

  auto res = client_->send_request("searchChatMessages", payload, 15.0);
  if (!res) {
    return std::unexpected("Failed to search chat messages: " + res.error());
  }

  auto msgs = res->get_array("messages");
  int match_count = 0;
  std::vector<fmt::MessageItem> items;
  for (const auto &m : msgs) {
    auto id = m.get_int("id").value_or(0);
    int64_t msg_date = m.get_int("date").value_or(0);
    if (since_timestamp > 0 && msg_date < since_timestamp) {
      continue;
    }

    SenderInfo info = resolve_sender_info(m);
    if (has_filter) {
      bool matches_filter =
          std::regex_search(info.chosen_name, filter_regex) ||
          (!info.username.empty() &&
           std::regex_search(info.username, filter_regex)) ||
          (!info.username.empty() &&
           std::regex_search("@" + info.username, filter_regex)) ||
          (!info.full_name.empty() &&
           std::regex_search(info.full_name, filter_regex)) ||
          (info.id != 0 &&
           std::regex_search(std::to_string(info.id), filter_regex));
      if (!matches_filter) {
        continue;
      }
    }

    std::string sender_name = info.chosen_name;

    std::string text = extract_message_text(m);
    const bool matches_query =
        !text.empty() &&
        (use_search_regex ? std::regex_search(text, search_regex)
                          : contains_icase(text, query));
    if (matches_query) {
      bool has_attach = false;
      std::string attach_type;
      if (auto content = m.get_object("content")) {
        std::string type_str = content->get_type().value_or("");
        if (type_str == "messageDocument") {
          has_attach = true;
          attach_type = "document";
        } else if (type_str == "messagePhoto") {
          has_attach = true;
          attach_type = "photo";
        } else if (type_str == "messageVideo") {
          has_attach = true;
          attach_type = "video";
        } else if (type_str == "messageAudio") {
          has_attach = true;
          attach_type = "audio";
        }
      }
      items.push_back(fmt::MessageItem{
          .id = id,
          .chat_id = chat_id,
          .topic_id = topic_id,
          .date = msg_date,
          .sender = sender_name,
          .text = text,
          .has_attachment = has_attach,
          .attachment_type = attach_type,
      });
      match_count++;
    }
  }

  fmt::Formatter::render(items, "msg.search", options_.format,
                         options_.color_mode, std::cout,
                         (options_.verbosity >= log::VerbosityLevel::Verbose));
  grm::log::info(std::format("Found {} matching messages.", match_count));
  return 0;
}

std::expected<int, std::string>
App::cmd_msg_send(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "send");
    return 0;
  }

  int64_t chat_id = 0;
  bool chat_id_set = false;
  std::string message_text;
  std::string caption;
  std::vector<std::filesystem::path> attachments;
  [[maybe_unused]] bool is_media = false;
  int64_t message_thread_id = 0;
  int64_t reply_to_message_id = 0;

  bool end_of_options = false;
  for (size_t i = 0; i < args.size(); ++i) {
    std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && (arg == "-a" || arg == "--attach" || arg == "-A" ||
                            arg == "--attachment")) {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + args[i]);
      }
      attachments.emplace_back(args[++i]);
    } else if (!end_of_options && arg.starts_with("--attach=")) {
      attachments.emplace_back(arg.substr(9));
    } else if (!end_of_options && arg.starts_with("--attachment=")) {
      attachments.emplace_back(arg.substr(13));
    } else if (!end_of_options && (arg == "-m" || arg == "--media")) {
      is_media = true;
    } else if (!end_of_options && (arg == "-C" || arg == "--caption")) {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + args[i]);
      }
      caption = args[++i];
    } else if (!end_of_options && arg.starts_with("--caption=")) {
      caption = arg.substr(10);
    } else if (!end_of_options && (arg == "-t" || arg == "--topic")) {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + args[i]);
      }
      auto tid = parse_int64(args[++i]);
      if (!tid) {
        return std::unexpected("Invalid topic ID: " + args[i]);
      }
      message_thread_id = *tid;
    } else if (!end_of_options && arg.starts_with("--topic=")) {
      auto tid = parse_int64(arg.substr(8));
      if (!tid) {
        return std::unexpected("Invalid topic ID: " +
                               std::string(arg.substr(8)));
      }
      message_thread_id = *tid;
    } else if (!end_of_options && (arg == "-r" || arg == "--reply-to")) {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + args[i]);
      }
      auto rid = parse_int64(args[++i]);
      if (!rid) {
        return std::unexpected("Invalid reply-to message ID: " + args[i]);
      }
      reply_to_message_id = *rid;
    } else if (!end_of_options && arg.starts_with("--reply-to=")) {
      auto rid = parse_int64(arg.substr(11));
      if (!rid) {
        return std::unexpected("Invalid reply-to message ID: " +
                               std::string(arg.substr(11)));
      }
      reply_to_message_id = *rid;
    } else if (!end_of_options &&
               (arg.starts_with("--") ||
                (arg.size() >= 2 && arg[0] == '-' &&
                 std::isalpha(static_cast<unsigned char>(arg[1])) != 0))) {
      return std::unexpected("Unknown option: " + std::string(arg));
    } else if (!chat_id_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return std::unexpected("Invalid chat ID: " + std::string(arg));
      }
      chat_id = *cid;
      chat_id_set = true;
    } else if (message_text.empty()) {
      message_text = std::string(arg);
    } else {
      return std::unexpected("Unexpected extra argument: " + std::string(arg));
    }
  }

  if (!chat_id_set) {
    print_subcommand_help("msg", "send");
    return std::unexpected(
        "Usage: grm msg send [-a|--attach <file>] [-m|--media] [-C|--caption "
        "\"<text>\"] [-t|--topic <id>] [-r|--reply-to <id>] <chat_id> "
        "[\"<message>\"]");
  }

  if (!attachments.empty() && !caption.empty() && !message_text.empty() &&
      caption != message_text) {
    return std::unexpected("Cannot specify both -C/--caption and trailing "
                           "message text when sending attachment(s).");
  }

  if (caption.empty() && !message_text.empty()) {
    caption = message_text;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  ensure_chat_loaded(chat_id);

  std::string thread_part =
      (message_thread_id > 0)
          ? std::format(
                R"("topic_id": {{"@type": "messageTopicForum", "forum_topic_id": {}}}, "message_thread_id": {},)",
                message_thread_id, message_thread_id)
          : "";

  std::string reply_part =
      (reply_to_message_id > 0)
          ? std::format(
                R"("reply_to": {{"@type": "inputMessageReplyToMessage", "message_id": {}}},)",
                reply_to_message_id)
          : "";

  if (attachments.empty()) {
    if (message_text.empty()) {
      return std::unexpected(
          "Cannot send message: no text payload or file attachments provided.");
    }
    auto text_obj = parse_formatted_text(message_text, "markdown");
    std::string text_json =
        text_obj
            ? text_obj->to_string()
            : std::format(
                  R"({{"@type":"formattedText","text":"{}","entities":[]}})",
                  escape_json_string(message_text));
    const std::string payload = std::format(
        R"({{
          "chat_id": {},
          {}
          {}
          "input_message_content": {{
            "@type": "inputMessageText",
            "text": {}
          }}
        }})",
        chat_id, thread_part, reply_part, text_json);

    auto res = send_message_and_wait(payload, 15.0);
    if (!res) {
      return std::unexpected("Failed to send message: " + res.error());
    }
    grm::log::info(std::format("Message sent successfully (ID: {}).", *res));
    return 0;
  }

  for (size_t idx = 0; idx < attachments.size(); ++idx) {
    const auto &file_path = attachments[idx];
    const std::string file_caption = (idx == 0) ? caption : "";

    std::error_code ec;
    if (!std::filesystem::exists(file_path, ec) ||
        !std::filesystem::is_regular_file(file_path, ec)) {
      return std::unexpected("Attachment file not found: " +
                             file_path.string());
    }

    const std::string abs_path =
        std::filesystem::absolute(file_path, ec).string();
    grm::log::info(
        std::format("Uploading {} to chat {}...", file_path.string(), chat_id));

    std::string caption_part;
    if (!file_caption.empty()) {
      auto caption_obj = parse_formatted_text(file_caption, "markdown");
      std::string caption_json =
          caption_obj
              ? caption_obj->to_string()
              : std::format(
                    R"({{"@type":"formattedText","text":"{}","entities":[]}})",
                    escape_json_string(file_caption));
      caption_part = std::format(R"(, "caption": {})", caption_json);
    }

    std::string thread_part_attachment;
    if (message_thread_id > 0) {
      thread_part_attachment = std::format(
          R"(, "topic_id": {{"@type": "messageTopicForum", "forum_topic_id": {}}}, "message_thread_id": {})",
          message_thread_id, message_thread_id);
    }

    std::string reply_part_attachment;
    if (reply_to_message_id > 0) {
      reply_part_attachment = std::format(
          R"(, "reply_to": {{"@type": "inputMessageReplyToMessage", "message_id": {}}})",
          reply_to_message_id);
    }

    std::string msg_payload;
    if (is_media) {
      msg_payload = std::format(
          R"({{
            "chat_id": {}{}{},
            "input_message_content": {{
              "@type": "inputMessagePhoto",
              "photo": {{
                "@type": "inputPhoto",
                "photo": {{
                  "@type": "inputFileLocal",
                  "path": "{}"
                }}
              }}{}
            }}
          }})",
          chat_id, thread_part_attachment, reply_part_attachment,
          escape_json_string(abs_path), caption_part);
    } else {
      msg_payload = std::format(
          R"({{
            "chat_id": {}{}{},
            "input_message_content": {{
              "@type": "inputMessageDocument",
              "document": {{
                "@type": "inputDocument",
                "document": {{
                  "@type": "inputFileLocal",
                  "path": "{}"
                }}
              }}{}
            }}
          }})",
          chat_id, thread_part_attachment, reply_part_attachment,
          escape_json_string(abs_path), caption_part);
    }

    auto res = send_message_and_wait(msg_payload, 30.0);
    if (!res) {
      return std::unexpected("Failed to send file " + file_path.string() +
                             ": " + res.error());
    }
  }

  grm::log::info("Attachment(s) sent successfully.");
  return 0;
}

std::expected<int, std::string>
App::cmd_msg_info(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "info");
    return 0;
  }

  int64_t chat_id = 0;
  int64_t message_id = 0;
  bool chat_set = false;
  bool msg_set = false;

  bool end_of_options = false;
  for (const auto &raw_arg : args) {
    std::string_view arg(raw_arg);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && arg.starts_with('-') &&
        !parse_int64(arg).has_value()) {
      return std::unexpected("Unknown option: " + raw_arg);
    }
    if (!chat_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return std::unexpected("Invalid chat ID: " + raw_arg);
      }
      chat_id = *cid;
      chat_set = true;
    } else if (!msg_set) {
      auto mid = parse_int64(arg);
      if (!mid) {
        return std::unexpected("Invalid message ID: " + raw_arg);
      }
      message_id = *mid;
      msg_set = true;
    } else {
      return std::unexpected("Unexpected extra argument: " + raw_arg);
    }
  }

  if (!chat_set || !msg_set) {
    print_subcommand_help("msg", "info");
    return std::unexpected("Usage: grm msg info <chat_id> <message_id>");
  }

  if (auto res = ensure_authenticated(); !res)
    return std::unexpected(res.error());
  ensure_chat_loaded(chat_id);

  const std::string payload = std::format(
      R"({{
        "chat_id": {},
        "message_id": {}
      }})",
      chat_id, message_id);

  auto res = client_->send_request("getMessage", payload, 5.0);
  if (!res) {
    return std::unexpected("Failed to get message info: " + res.error());
  }

  std::cout << res->to_string() << '\n';
  return 0;
}

std::expected<int, std::string>
App::cmd_msg_edit(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "edit");
    return 0;
  }

  int64_t chat_id = 0;
  int64_t message_id = 0;
  std::string new_text;
  bool chat_set = false;
  bool msg_set = false;
  bool end_of_options = false;

  for (const auto &raw_arg : args) {
    std::string_view arg(raw_arg);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options &&
        (arg.starts_with("--") ||
         (arg.size() >= 2 && arg[0] == '-' &&
          std::isalpha(static_cast<unsigned char>(arg[1])) != 0))) {
      return std::unexpected("Unknown option: " + raw_arg);
    }
    if (!chat_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return std::unexpected("Invalid chat ID: " + raw_arg);
      }
      chat_id = *cid;
      chat_set = true;
    } else if (!msg_set) {
      auto mid = parse_int64(arg);
      if (!mid) {
        return std::unexpected("Invalid message ID: " + raw_arg);
      }
      message_id = *mid;
      msg_set = true;
    } else if (new_text.empty()) {
      new_text = raw_arg;
    } else {
      return std::unexpected("Unexpected extra argument: " + raw_arg);
    }
  }

  if (!chat_set || !msg_set || new_text.empty()) {
    print_subcommand_help("msg", "edit");
    return std::unexpected("Usage: grm msg edit <chat_id> "
                           "<message_id> \"<new_text>\"");
  }

  if (auto res = ensure_authenticated(); !res)
    return std::unexpected(res.error());

  ensure_chat_loaded(chat_id);

  auto text_obj = parse_formatted_text(new_text, "markdown");
  std::string text_json =
      text_obj ? text_obj->to_string()
               : std::format(
                     R"({{"@type":"formattedText","text":"{}","entities":[]}})",
                     escape_json_string(new_text));

  const std::string payload =
      payloads::build_edit_message_payload(chat_id, message_id, text_json);

  auto res = client_->send_request("editMessageText", payload, 10.0);
  if (!res) {
    return std::unexpected("Failed to edit message: " + res.error());
  }

  grm::log::info("Message edited successfully.");
  return 0;
}

std::expected<int, std::string>
App::cmd_msg_delete(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "delete");
    return 0;
  }

  if (args.empty()) {
    print_subcommand_help("msg", "delete");
    return std::unexpected(
        "Usage: grm msg delete [--for-everyone] <chat_id> <message_ids...>");
  }

  bool revoke = false;
  int64_t chat_id = 0;
  bool chat_set = false;
  std::vector<int64_t> message_ids;
  bool end_of_options = false;

  for (const auto &raw_arg : args) {
    std::string_view arg(raw_arg);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && (arg == "--for-everyone" || arg == "-e")) {
      revoke = true;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return std::unexpected("Unknown option: " + raw_arg);
    } else if (!chat_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return std::unexpected("Invalid chat ID: " + raw_arg);
      }
      chat_id = *cid;
      chat_set = true;
    } else {
      auto mid = parse_int64(arg);
      if (!mid) {
        return std::unexpected("Invalid message ID: " + raw_arg);
      }
      message_ids.push_back(*mid);
    }
  }

  if (!chat_set || message_ids.empty()) {
    print_subcommand_help("msg", "delete");
    return std::unexpected(
        "Usage: grm msg delete [--for-everyone] <chat_id> <message_ids...>");
  }

  if (auto res = ensure_authenticated(); !res)
    return std::unexpected(res.error());

  ensure_chat_loaded(chat_id);

  const std::string payload =
      payloads::build_delete_messages_payload(chat_id, message_ids, revoke);

  auto res = client_->send_request("deleteMessages", payload, 5.0);
  if (!res) {
    return std::unexpected(res.error());
  }

  grm::log::info("Message(s) deleted successfully.");
  return 0;
}

std::expected<int, std::string>
App::cmd_msg_pin(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "pin");
    return 0;
  }

  int64_t chat_id = 0;
  int64_t message_id = 0;
  bool chat_set = false;
  bool msg_set = false;
  bool end_of_options = false;

  for (const auto &raw_arg : args) {
    std::string_view arg(raw_arg);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && arg.starts_with('-') &&
        !parse_int64(arg).has_value()) {
      return std::unexpected("Unknown option: " + raw_arg);
    }
    if (!chat_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return std::unexpected("Invalid chat ID: " + raw_arg);
      }
      chat_id = *cid;
      chat_set = true;
    } else if (!msg_set) {
      auto mid = parse_int64(arg);
      if (!mid) {
        return std::unexpected("Invalid message ID: " + raw_arg);
      }
      message_id = *mid;
      msg_set = true;
    } else {
      return std::unexpected("Unexpected extra argument: " + raw_arg);
    }
  }

  if (!chat_set || !msg_set) {
    print_subcommand_help("msg", "pin");
    return std::unexpected("Usage: grm msg pin <chat_id> <message_id>");
  }

  if (auto res = ensure_authenticated(); !res)
    return std::unexpected(res.error());

  ensure_chat_loaded(chat_id);

  const std::string payload =
      payloads::build_pin_chat_message_payload(chat_id, message_id);

  auto res = client_->send_request("pinChatMessage", payload, 5.0);
  if (!res) {
    return std::unexpected("Failed to pin message: " + res.error());
  }

  grm::log::info("Message " + std::to_string(message_id) + " in chat " +
                 std::to_string(chat_id) + " pinned successfully.");
  return 0;
}

std::expected<int, std::string>
App::cmd_msg_unpin(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "unpin");
    return 0;
  }

  if (args.empty()) {
    print_subcommand_help("msg", "unpin");
    return std::unexpected("Usage: grm msg unpin [-a|--all] "
                           "<chat_id> [<message_ids...>]");
  }

  bool unpin_all = false;
  int64_t chat_id = 0;
  bool chat_set = false;
  std::vector<int64_t> message_ids;
  bool end_of_options = false;

  for (const auto &raw_arg : args) {
    std::string_view arg(raw_arg);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && (arg == "-a" || arg == "--all")) {
      unpin_all = true;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return std::unexpected("Unknown option: " + raw_arg);
    } else if (!chat_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return std::unexpected("Invalid chat ID: " + raw_arg);
      }
      chat_id = *cid;
      chat_set = true;
    } else {
      auto mid = parse_int64(arg);
      if (!mid) {
        return std::unexpected("Invalid message ID: " + raw_arg);
      }
      if (std::ranges::find(message_ids, *mid) == message_ids.end()) {
        message_ids.push_back(*mid);
      }
    }
  }

  if (!chat_set) {
    print_subcommand_help("msg", "unpin");
    return std::unexpected("Usage: grm msg unpin [-a|--all] "
                           "<chat_id> [<message_ids...>]");
  }

  if (unpin_all && !message_ids.empty()) {
    return std::unexpected("Cannot specify message IDs with -a/--all.");
  }

  if (!unpin_all && message_ids.empty()) {
    return std::unexpected("Specify message ID(s) to unpin or pass -a/--all.");
  }

  if (auto res = ensure_authenticated(); !res)
    return std::unexpected(res.error());

  ensure_chat_loaded(chat_id);

  if (unpin_all) {
    const std::string payload =
        payloads::build_unpin_all_chat_messages_payload(chat_id);

    auto res = client_->send_request("unpinAllChatMessages", payload, 5.0);
    if (!res) {
      return std::unexpected("Failed to unpin all messages: " + res.error());
    }

    grm::log::info("All messages in chat " + std::to_string(chat_id) +
                   " unpinned successfully.");
    return 0;
  }

  for (int64_t mid : message_ids) {
    const std::string payload =
        payloads::build_unpin_chat_message_payload(chat_id, mid);

    auto res = client_->send_request("unpinChatMessage", payload, 5.0);
    if (!res) {
      return std::unexpected("Failed to unpin message " + std::to_string(mid) +
                             ": " + res.error());
    }

    grm::log::info("Message " + std::to_string(mid) + " in chat " +
                   std::to_string(chat_id) + " unpinned successfully.");
  }
  return 0;
}

std::expected<int, std::string>
App::cmd_msg_forward(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "forward");
    return 0;
  }

  int64_t from_chat_id = 0;
  int64_t to_chat_id = 0;
  bool from_chat_set = false;
  bool to_chat_set = false;
  int64_t topic_id = 0;
  bool send_copy = false;
  bool remove_caption = false;
  bool end_of_options = false;
  std::vector<int64_t> message_ids;
  std::vector<int64_t> positional_ids;

  for (size_t i = 0; i < args.size(); ++i) {
    const auto &arg = args[i];
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && (arg == "-t" || arg == "--topic")) {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + arg);
      }
      auto tid = parse_int64(args[++i]);
      if (!tid) {
        return std::unexpected("Invalid topic ID: " + args[i]);
      }
      topic_id = *tid;
    } else if (!end_of_options && arg.starts_with("--topic=")) {
      std::string val = arg.substr(8);
      auto tid = parse_int64(val);
      if (!tid) {
        return std::unexpected("Invalid topic ID: " + val);
      }
      topic_id = *tid;
    } else if (!end_of_options && (arg == "-f" || arg == "--from")) {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + arg);
      }
      auto cid = parse_int64(args[++i]);
      if (!cid) {
        return std::unexpected("Invalid source chat ID: " + args[i]);
      }
      from_chat_id = *cid;
      from_chat_set = true;
    } else if (!end_of_options && arg.starts_with("--from=")) {
      std::string val = arg.substr(7);
      auto cid = parse_int64(val);
      if (!cid) {
        return std::unexpected("Invalid source chat ID: " + val);
      }
      from_chat_id = *cid;
      from_chat_set = true;
    } else if (!end_of_options && (arg == "-c" || arg == "--copy")) {
      send_copy = true;
    } else if (!end_of_options && arg == "--remove-caption") {
      remove_caption = true;
    } else if (!end_of_options && arg == "--to") {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for --to");
      }
      auto cid = parse_int64(args[++i]);
      if (!cid) {
        return std::unexpected("Invalid target chat ID: " + args[i]);
      }
      to_chat_id = *cid;
      to_chat_set = true;
    } else if (!end_of_options && arg.starts_with("--to=")) {
      std::string val = arg.substr(5);
      auto cid = parse_int64(val);
      if (!cid) {
        return std::unexpected("Invalid target chat ID: " + val);
      }
      to_chat_id = *cid;
      to_chat_set = true;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return std::unexpected("Unknown option: " + arg);
    } else if (auto val = parse_int64(arg)) {
      positional_ids.push_back(*val);
    } else {
      return std::unexpected("Invalid numerical parameter: " + arg);
    }
  }

  if (to_chat_set && from_chat_set) {
    if (positional_ids.empty()) {
      print_subcommand_help("msg", "forward");
      return std::unexpected("Usage: grm msg forward --from <source_chat_id> "
                             "--to <target_chat_id> <message_ids...>");
    }
    message_ids = positional_ids;
  } else if (from_chat_set) {
    if (positional_ids.size() < 2) {
      print_subcommand_help("msg", "forward");
      return std::unexpected(
          "Usage: grm msg forward --from <source_chat_id> [-t|--topic <id>] "
          "[-c|--copy] "
          "[--remove-caption] <target_chat_id> <message_ids...>");
    }
    to_chat_id = positional_ids[0];
    message_ids.assign(positional_ids.begin() + 1, positional_ids.end());
  } else if (to_chat_set) {
    if (positional_ids.size() < 2) {
      print_subcommand_help("msg", "forward");
      return std::unexpected(
          "Usage: grm msg forward --to <target_chat_id> [-t|--topic <id>] "
          "[-c|--copy] "
          "[--remove-caption] <source_chat_id> <message_ids...>");
    }
    from_chat_id = positional_ids[0];
    message_ids.assign(positional_ids.begin() + 1, positional_ids.end());
  } else {
    if (positional_ids.size() < 3) {
      print_subcommand_help("msg", "forward");
      return std::unexpected("Usage: grm msg forward [--from <source_chat_id>] "
                             "[-t|--topic <id>] [-c|--copy] "
                             "[--remove-caption] <source_chat_id> "
                             "<target_chat_id> <message_ids...>");
    }
    from_chat_id = positional_ids[0];
    to_chat_id = positional_ids[1];
    message_ids.assign(positional_ids.begin() + 2, positional_ids.end());
  }

  // Deduplicate and sort in strictly increasing order (TDLib requirement)
  std::ranges::sort(message_ids);
  auto [first, last] = std::ranges::unique(message_ids);
  message_ids.erase(first, last);

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  ensure_chat_loaded(from_chat_id);
  ensure_chat_loaded(to_chat_id);

  auto res = forward_messages_and_wait(from_chat_id, to_chat_id, message_ids,
                                       topic_id, send_copy, remove_caption);
  if (!res) {
    return std::unexpected("Failed to forward message(s): " + res.error());
  }

  if (options_.format == fmt::OutputFormat::Json ||
      options_.format == fmt::OutputFormat::JsonL) {
    std::string msg_ids_json;
    for (size_t i = 0; i < message_ids.size(); ++i) {
      if (i > 0) {
        msg_ids_json += ',';
      }
      msg_ids_json += std::to_string(message_ids[i]);
    }
    std::string fwd_ids_json;
    for (size_t i = 0; i < res->size(); ++i) {
      if (i > 0) {
        fwd_ids_json += ',';
      }
      fwd_ids_json += std::to_string((*res)[i]);
    }
    std::cout
        << std::format(
               R"({{"ok":true,"action":"forward","from_chat_id":{},"to_chat_id":{},)"
               R"("topic_id":{},"source_message_ids":[{}],"forwarded_message_ids":[{}]}})",
               from_chat_id, to_chat_id, topic_id, msg_ids_json, fwd_ids_json)
        << "\n";
  } else {
    std::string new_ids_str;
    for (size_t i = 0; i < res->size(); ++i) {
      if (i > 0) {
        new_ids_str += ", ";
      }
      new_ids_str += std::to_string((*res)[i]);
    }
    grm::log::info(std::format("Successfully forwarded {} message(s) from chat "
                               "{} to chat {} (New ID(s): {}).",
                               res->size(), from_chat_id, to_chat_id,
                               new_ids_str));
  }

  return 0;
}

std::expected<int, std::string>
App::cmd_msg_react(const std::vector<std::string> & /*args*/) {
  return fail(ExitCode::Error, "msg react is not implemented yet");
}

std::expected<int, std::string>
App::cmd_msg_reactions(const std::vector<std::string> & /*args*/) {
  return fail(ExitCode::Error, "msg reactions is not implemented yet");
}

std::expected<int, std::string>
App::cmd_msg_scheduled(const std::vector<std::string> & /*args*/) {
  return fail(ExitCode::Error, "msg scheduled is not implemented yet");
}

std::expected<int, std::string>
App::cmd_msg_read(const std::vector<std::string> & /*args*/) {
  return fail(ExitCode::Error, "msg read is not implemented yet");
}

std::expected<int, std::string>
App::cmd_msg_draft(const std::vector<std::string> & /*args*/) {
  return fail(ExitCode::Error, "msg draft is not implemented yet");
}

std::expected<int, std::string>
App::cmd_msg_link(const std::vector<std::string> & /*args*/) {
  return fail(ExitCode::Error, "msg link is not implemented yet");
}

} // namespace grm
