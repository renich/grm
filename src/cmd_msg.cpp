#include "grm/app.hpp"
#include "grm/downloader.hpp"
#include "grm/exporter.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/list_options.hpp"
#include "grm/logger.hpp"
#include "grm/payloads.hpp"
#include "grm/string_utils.hpp"
#include "grm/uploader.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <mutex>
#include <regex>
#include <sstream>
#include <thread>
#include <unordered_set>

namespace grm {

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

namespace {

std::optional<int64_t> parse_duration_unit_seconds(std::string_view unit_str) {
  if (unit_str == "s" || unit_str == "sec" || unit_str == "second" ||
      unit_str == "seconds") {
    return 1;
  }
  if (unit_str == "m" || unit_str == "min" || unit_str == "minute" ||
      unit_str == "minutes") {
    return 60;
  }
  if (unit_str == "h" || unit_str == "hr" || unit_str == "hour" ||
      unit_str == "hours") {
    return 3600;
  }
  if (unit_str == "d" || unit_str == "day" || unit_str == "days") {
    return 86400;
  }
  if (unit_str == "w" || unit_str == "week" || unit_str == "weeks") {
    return 604800;
  }
  if (unit_str == "mon" || unit_str == "month" || unit_str == "months") {
    return 2592000;
  }
  if (unit_str == "y" || unit_str == "year" || unit_str == "years") {
    return 31536000;
  }
  return std::nullopt;
}

// Parses `<N><unit>` relative durations; returns nullopt if input does not
// match a numeric duration so the caller can fall through to ISO date parsing.
std::expected<std::optional<int64_t>, std::string>
parse_relative_since_offset(std::string_view str, int64_t now_sec,
                            std::string_view raw_str) {
  int64_t num = 0;
  size_t idx = 0;
  while (idx < str.size() &&
         std::isdigit(static_cast<unsigned char>(str[idx]))) {
    const auto digit = static_cast<int64_t>(str[idx] - '0');
    if (num > (std::numeric_limits<int64_t>::max() - digit) / 10) {
      return std::unexpected(
          std::format("Since duration '{}' overflows integer range.", raw_str));
    }
    num = (num * 10) + digit;
    idx++;
  }
  if (idx == 0) {
    return std::optional<int64_t>{std::nullopt};
  }
  while (idx < str.size() && (str[idx] == ' ' || str[idx] == '\t')) {
    idx++;
  }
  if (idx >= str.size()) {
    return std::optional<int64_t>{std::nullopt};
  }

  const auto multiplier = parse_duration_unit_seconds(str.substr(idx));
  if (!multiplier) {
    return std::optional<int64_t>{std::nullopt};
  }
  if (num > std::numeric_limits<int64_t>::max() / *multiplier) {
    return std::unexpected(
        std::format("Since duration '{}' overflows integer range.", raw_str));
  }
  const int64_t delta = num * *multiplier;
  if (now_sec < std::numeric_limits<int64_t>::min() + delta) {
    return std::unexpected(
        std::format("Since duration '{}' overflows timestamp range.", raw_str));
  }
  return std::optional<int64_t>{now_sec - delta};
}

std::optional<int> parse_fixed_uint(std::string_view digits) {
  if (digits.empty()) {
    return std::nullopt;
  }
  int value = 0;
  for (char ch : digits) {
    if (std::isdigit(static_cast<unsigned char>(ch)) == 0) {
      return std::nullopt;
    }
    value = (value * 10) + (ch - '0');
  }
  return value;
}

// Parses UTC ISO-8601 date/datetime strings (`YYYY-MM-DD`, `YYYY-MM-DD
// HH:MM:SS`, or `YYYY-MM-DDTHH:MM:SS[Z]`) and rejects invalid calendar dates
// like Feb 30.
std::optional<int64_t> parse_iso_since_timestamp(std::string_view str) {
  if (str.size() < 10 || str[4] != '-' || str[7] != '-') {
    return std::nullopt;
  }
  const auto year = parse_fixed_uint(str.substr(0, 4));
  const auto mon = parse_fixed_uint(str.substr(5, 2));
  const auto day = parse_fixed_uint(str.substr(8, 2));
  if (!year || !mon || !day || *year < 1900 || *mon < 1 || *mon > 12 ||
      *day < 1 || *day > 31) {
    return std::nullopt;
  }

  std::tm tm_buf = {};
  tm_buf.tm_year = *year - 1900;
  tm_buf.tm_mon = *mon - 1;
  tm_buf.tm_mday = *day;
  bool valid_datetime = (str.size() == 10);
  if ((str.size() == 19 || (str.size() == 20 && str[19] == 'z')) &&
      (str[10] == ' ' || str[10] == 't') && str[13] == ':' && str[16] == ':') {
    const auto hour = parse_fixed_uint(str.substr(11, 2));
    const auto min = parse_fixed_uint(str.substr(14, 2));
    const auto sec = parse_fixed_uint(str.substr(17, 2));
    if (hour && min && sec && *hour <= 23 && *min <= 59 && *sec <= 59) {
      tm_buf.tm_hour = *hour;
      tm_buf.tm_min = *min;
      tm_buf.tm_sec = *sec;
      valid_datetime = true;
    }
  }
  if (!valid_datetime) {
    return std::nullopt;
  }

  std::tm check_tm = tm_buf;
  const time_t t = timegm(&check_tm);
  if (t == -1 || check_tm.tm_year != tm_buf.tm_year ||
      check_tm.tm_mon != tm_buf.tm_mon || check_tm.tm_mday != tm_buf.tm_mday) {
    return std::nullopt;
  }
  return static_cast<int64_t>(t);
}

} // namespace

std::expected<int64_t, std::string>
App::parse_since_timestamp(std::string_view raw_str) {
  const std::string_view trimmed = grm::str::trim(raw_str);
  if (trimmed.empty()) {
    return std::unexpected("Empty since duration/date string");
  }

  std::string str = grm::str::to_lower_ascii(trimmed);
  if (str.ends_with(" ago")) {
    str = std::string(
        grm::str::trim(std::string_view(str).substr(0, str.size() - 4)));
  }

  const int64_t now_sec =
      std::chrono::duration_cast<std::chrono::seconds>(
          std::chrono::system_clock::now().time_since_epoch())
          .count();

  if (str == "now") {
    return now_sec;
  }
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
    if (auto val = grm::str::parse_int64(str)) {
      return *val;
    }
  }

  auto relative = parse_relative_since_offset(str, now_sec, raw_str);
  if (!relative) {
    return std::unexpected(relative.error());
  }
  if (*relative) {
    return **relative;
  }

  if (auto iso_ts = parse_iso_since_timestamp(str)) {
    return *iso_ts;
  }

  return std::unexpected(
      std::format("Invalid since format '{}'. Expected duration (e.g. '1 day "
                  "ago', '3 days ago', '2h', '30m'), ISO date (YYYY-MM-DD), or "
                  "timestamp.",
                  raw_str));
}

namespace {

struct CommandError {
  ExitCode code{ExitCode::Error};
  std::string message;
};

struct AttachmentInfo {
  bool has_attachment{false};
  std::string type;
};

struct MessageFallback {
  int64_t chat_id{0};
  int64_t topic_id{0};
};

struct HistoryPageRequest {
  int64_t chat_id{0};
  int64_t topic_id{0};
  int64_t from_message_id{0};
  int limit{100};
};

struct ScheduleSpec {
  bool when_online{false};
  bool clear_now{false};
  int32_t schedule_date{0};
};

bool contains_icase(std::string_view haystack, std::string_view needle) {
  if (needle.empty()) {
    return true;
  }
  auto it = std::ranges::search(haystack, needle, [](char a, char b) {
    return std::tolower(static_cast<unsigned char>(a)) ==
           std::tolower(static_cast<unsigned char>(b));
  });
  return !it.empty();
}

AttachmentInfo extract_attachment_info(const JsonValue &msg) {
  auto content = msg.get_object("content");
  if (!content) {
    return {};
  }
  const std::string type_str = content->get_type().value_or("");
  if (type_str == "messageDocument") {
    return {true, "document"};
  }
  if (type_str == "messagePhoto") {
    return {true, "photo"};
  }
  if (type_str == "messageVideo") {
    return {true, "video"};
  }
  if (type_str == "messageAudio") {
    return {true, "audio"};
  }
  if (type_str == "messageAnimation") {
    return {true, "animation"};
  }
  if (type_str == "messageVoiceNote") {
    return {true, "voice"};
  }
  if (type_str == "messageVideoNote") {
    return {true, "video_note"};
  }
  if (type_str == "messageSticker") {
    return {true, "sticker"};
  }
  return {};
}

std::string extract_message_text(const JsonValue &msg) {
  auto content = msg.get_object("content");
  if (!content) {
    return "";
  }

  const std::string type_str = content->get_type().value_or("");
  if (type_str == "messageText") {
    if (auto text_obj = content->get_object("text")) {
      return text_obj->get_string("text").value_or("");
    }
    return "";
  }

  if (type_str == "messagePhoto" || type_str == "messageDocument" ||
      type_str == "messageVideo" || type_str == "messageAudio" ||
      type_str == "messageAnimation" || type_str == "messageVoiceNote") {
    if (auto caption_obj = content->get_object("caption")) {
      std::string cap = caption_obj->get_string("text").value_or("");
      return cap.empty() ? ("[" + type_str + "]") : cap;
    }
    return "[" + type_str + "]";
  }

  if (!type_str.empty()) {
    return "[" + type_str + "]";
  }
  return "";
}

// TDLib 1.8.70 removed top-level message_thread_id in favor of topic_id union.
int64_t extract_topic_id(const JsonValue &msg) {
  if (auto top_obj = msg.get_object("topic_id")) {
    return top_obj->get_int("forum_topic_id")
        .or_else([&] { return top_obj->get_int("message_thread_id"); })
        .or_else(
            [&] { return top_obj->get_int("direct_messages_chat_topic_id"); })
        .or_else([&] { return top_obj->get_int("saved_messages_topic_id"); })
        .value_or(0);
  }
  return 0;
}

fmt::MessageItem build_message_item(const JsonValue &msg,
                                    const MessageFallback &fallback,
                                    const SenderInfo &sender,
                                    std::string text) {
  const AttachmentInfo attach = extract_attachment_info(msg);
  int64_t msg_topic_id = extract_topic_id(msg);
  if (msg_topic_id == 0 && fallback.topic_id > 0) {
    msg_topic_id = fallback.topic_id;
  }
  const int64_t msg_chat_id = msg.get_int("chat_id").value_or(fallback.chat_id);
  return fmt::MessageItem{
      .id = msg.get_int("id").value_or(0),
      .chat_id = msg_chat_id != 0 ? msg_chat_id : fallback.chat_id,
      .topic_id = msg_topic_id,
      .date = msg.get_int("date").value_or(0),
      .sender = sender.chosen_name,
      .text = std::move(text),
      .has_attachment = attach.has_attachment,
      .attachment_type = attach.type,
  };
}

void sort_and_dedup_messages(std::vector<fmt::MessageItem> &items) {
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
}

std::expected<std::regex, CommandError>
compile_combined_regex(const std::vector<std::string> &patterns,
                       std::string_view label) {
  std::string combined;
  for (size_t i = 0; i < patterns.size(); ++i) {
    if (i > 0) {
      combined += '|';
    }
    combined += std::format("({})", patterns[i]);
  }
  try {
    return std::regex(combined, std::regex::icase);
  } catch (const std::regex_error &e) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        std::format("Invalid {} pattern: {}", label, e.what()),
    });
  }
}

bool sender_matches_regex(const SenderInfo &info, const std::regex &re) {
  const std::string at_user =
      info.username.empty() ? "" : ("@" + info.username);
  const std::string id_str = info.id != 0 ? std::to_string(info.id) : "";
  return std::regex_search(info.chosen_name, re) ||
         (!info.username.empty() && std::regex_search(info.username, re)) ||
         (!at_user.empty() && std::regex_search(at_user, re)) ||
         (!info.full_name.empty() && std::regex_search(info.full_name, re)) ||
         (!id_str.empty() && std::regex_search(id_str, re));
}

fmt::RenderOptions make_render_options(const CliOptions &opts) {
  return fmt::RenderOptions{
      .format = opts.format,
      .color_mode = opts.color_mode,
      .verbose = opts.verbosity >= log::VerbosityLevel::Verbose,
      .pretty = opts.pretty,
      .fields = opts.fields,
  };
}

std::string format_int64_list(const std::vector<int64_t> &ids,
                              std::string_view sep) {
  std::string out;
  for (size_t i = 0; i < ids.size(); ++i) {
    if (i > 0) {
      out += sep;
    }
    out += std::to_string(ids[i]);
  }
  return out;
}

std::string format_timestamp_iso(int64_t epoch) {
  if (epoch <= 0) {
    return "0";
  }
  const auto raw = static_cast<std::time_t>(epoch);
  std::tm utc_tm{};
  gmtime_r(&raw, &utc_tm);
  return std::format("{:04d}-{:02d}-{:02d}T{:02d}:{:02d}:{:02d}Z",
                     utc_tm.tm_year + 1900, utc_tm.tm_mon + 1, utc_tm.tm_mday,
                     utc_tm.tm_hour, utc_tm.tm_min, utc_tm.tm_sec);
}

std::string make_plain_formatted_text_json(std::string_view text) {
  return std::format(R"({{"@type":"formattedText","text":"{}","entities":[]}})",
                     escape_json_string(text));
}

struct TextFormatInput {
  std::string_view text;
  std::string_view mode;
  bool dry_run{false};
};

using TdParseTextFn = std::function<std::expected<JsonValue, std::string>(
    const std::string &, const std::string &)>;

std::expected<std::string, std::string>
format_input_text_json(const TextFormatInput &input,
                       const TdParseTextFn &parse_text) {
  if (input.text.empty()) {
    return std::string{};
  }
  if (input.mode == "plain" || input.dry_run) {
    return make_plain_formatted_text_json(input.text);
  }
  auto res = parse_text(std::string(input.text), std::string(input.mode));
  if (!res) {
    return std::unexpected(res.error());
  }
  return res->to_string();
}

bool is_valid_parse_mode(std::string_view raw) {
  const std::string lower = grm::str::to_lower_ascii(raw);
  return lower == "markdown" || lower == "md" || lower == "markdownv2" ||
         lower == "markdown_v2" || lower == "html" || lower == "plain" ||
         lower == "none";
}

std::string_view normalize_parse_mode(std::string_view raw) {
  const std::string lower = grm::str::to_lower_ascii(raw);
  if (lower == "md" || lower == "markdown") {
    return "markdown";
  }
  if (lower == "markdownv2" || lower == "markdown_v2") {
    return "markdownv2";
  }
  if (lower == "html") {
    return "html";
  }
  return "plain";
}

std::expected<MediaType, CommandError>
parse_media_type_flag(std::string_view raw) {
  const std::string lower = grm::str::to_lower_ascii(raw);
  if (lower == "auto") {
    return MediaType::Auto;
  }
  if (lower == "photo" || lower == "image") {
    return MediaType::Photo;
  }
  if (lower == "video") {
    return MediaType::Video;
  }
  if (lower == "audio") {
    return MediaType::Audio;
  }
  if (lower == "voice" || lower == "voice_note") {
    return MediaType::Voice;
  }
  if (lower == "video_note" || lower == "video-note" || lower == "videonote") {
    return MediaType::VideoNote;
  }
  if (lower == "animation" || lower == "gif") {
    return MediaType::Animation;
  }
  if (lower == "sticker") {
    return MediaType::Sticker;
  }
  if (lower == "document" || lower == "doc") {
    return MediaType::Document;
  }
  return std::unexpected(CommandError{
      ExitCode::Usage,
      "Invalid media type '" + std::string(raw) +
          "'. Valid: auto, photo, video, audio, voice, "
          "video_note, animation, sticker, document",
  });
}

std::string_view media_type_label(MediaType mt) {
  switch (mt) {
  case MediaType::Auto:
    return "auto";
  case MediaType::Photo:
    return "photo";
  case MediaType::Video:
    return "video";
  case MediaType::Audio:
    return "audio";
  case MediaType::Voice:
    return "voice";
  case MediaType::VideoNote:
    return "video_note";
  case MediaType::Animation:
    return "animation";
  case MediaType::Sticker:
    return "sticker";
  case MediaType::Document:
    return "document";
  }
  return "document";
}

std::expected<ScheduleSpec, CommandError>
parse_schedule_spec(std::string_view raw, bool allow_now) {
  const std::string trimmed(trim(raw));
  const std::string lower = grm::str::to_lower_ascii(trimmed);
  if (lower.empty()) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "Schedule specification cannot be empty.",
    });
  }
  if (lower == "when-online" || lower == "when_online" || lower == "online") {
    return ScheduleSpec{.when_online = true};
  }
  if (lower == "now" || lower == "clear") {
    if (!allow_now) {
      return std::unexpected(CommandError{
          ExitCode::Usage,
          "'now' is only valid when editing a scheduled message.",
      });
    }
    return ScheduleSpec{.clear_now = true};
  }

  // Relative future duration: [+]<N>(s|m|h|d|w)
  std::string_view dur = lower;
  if (dur.starts_with('+')) {
    dur.remove_prefix(1);
  }
  if (dur.size() >= 2 && std::isalpha(static_cast<unsigned char>(dur.back()))) {
    const char unit = dur.back();
    const std::string_view num_part = dur.substr(0, dur.size() - 1);
    auto val = parse_int64(num_part);
    int64_t mult = 0;
    if (unit == 's') {
      mult = 1;
    } else if (unit == 'm') {
      mult = 60;
    } else if (unit == 'h') {
      mult = 3600;
    } else if (unit == 'd') {
      mult = 86400;
    } else if (unit == 'w') {
      mult = 604800;
    }
    if (val && *val > 0 && mult > 0) {
      const auto now_sec =
          static_cast<int64_t>(std::chrono::system_clock::to_time_t(
              std::chrono::system_clock::now()));
      if (*val <= (std::numeric_limits<int64_t>::max() - now_sec) / mult) {
        const int64_t target = now_sec + (*val * mult);
        if (target <= std::numeric_limits<int32_t>::max()) {
          return ScheduleSpec{.schedule_date = static_cast<int32_t>(target)};
        }
      }
      return std::unexpected(CommandError{
          ExitCode::Usage,
          "Schedule timestamp overflows 32-bit range.",
      });
    }
  }

  // Pure positive Unix epoch timestamp
  if (auto ts = parse_int64(trimmed); ts && *ts > 0) {
    if (*ts > std::numeric_limits<int32_t>::max()) {
      return std::unexpected(CommandError{
          ExitCode::Usage,
          "Schedule timestamp overflows 32-bit range.",
      });
    }
    return ScheduleSpec{.schedule_date = static_cast<int32_t>(*ts)};
  }

  // ISO-8601 UTC date or datetime: YYYY-MM-DD[T| HH:MM[:SS][Z]]
  static const std::regex kIsoRe(
      R"(^(\d{4})-(\d{2})-(\d{2})(?:[T ](\d{2}):(\d{2})(?::(\d{2}))?Z?)?$)");
  std::smatch m;
  if (std::regex_match(trimmed, m, kIsoRe)) {
    const int yr = std::stoi(m[1].str());
    const unsigned mo = static_cast<unsigned>(std::stoi(m[2].str()));
    const unsigned dy = static_cast<unsigned>(std::stoi(m[3].str()));
    const int hh = m[4].matched ? std::stoi(m[4].str()) : 0;
    const int mm = m[5].matched ? std::stoi(m[5].str()) : 0;
    const int ss = m[6].matched ? std::stoi(m[6].str()) : 0;
    const std::chrono::year_month_day ymd{
        std::chrono::year{yr}, std::chrono::month{mo}, std::chrono::day{dy}};
    if (ymd.ok() && hh >= 0 && hh < 24 && mm >= 0 && mm < 60 && ss >= 0 &&
        ss < 60) {
      const auto day_secs = std::chrono::sys_days{ymd}.time_since_epoch();
      const int64_t epoch =
          std::chrono::duration_cast<std::chrono::seconds>(day_secs).count() +
          (static_cast<int64_t>(hh) * 3600) + (static_cast<int64_t>(mm) * 60) +
          static_cast<int64_t>(ss);
      if (epoch > 0 && epoch <= std::numeric_limits<int32_t>::max()) {
        return ScheduleSpec{.schedule_date = static_cast<int32_t>(epoch)};
      }
    }
  }

  return std::unexpected(CommandError{
      ExitCode::Usage,
      std::format("Invalid schedule '{}'. Expected Unix timestamp, relative "
                  "duration (e.g. 30m, 2h, 1d), ISO UTC date/time, or "
                  "'when-online'{}.",
                  raw, allow_now ? "/'now'" : ""),
  });
}

std::string read_stream_text(std::istream &in) {
  std::ostringstream oss;
  oss << in.rdbuf();
  std::string out = oss.str();
  while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) {
    out.pop_back();
  }
  return out;
}

std::expected<void, CommandError>
validate_existing_file(const std::filesystem::path &file_path) {
  std::error_code ec;
  if (!std::filesystem::exists(file_path, ec) ||
      !std::filesystem::is_regular_file(file_path, ec)) {
    return std::unexpected(CommandError{
        ExitCode::Error,
        "Attachment file not found: " + file_path.string(),
    });
  }
  return {};
}

std::expected<JsonValue, CommandError>
fetch_history_page(TdClient &client, const HistoryPageRequest &req) {
  const std::string method_name =
      (req.topic_id > 0) ? "getForumTopicHistory" : "getChatHistory";
  const std::string payload =
      (req.topic_id > 0)
          ? std::format(
                R"({{"chat_id":{},"forum_topic_id":{},"from_message_id":{},"offset":0,"limit":{}}})",
                req.chat_id, req.topic_id, req.from_message_id, req.limit)
          : std::format(
                R"({{"chat_id":{},"from_message_id":{},"offset":0,"limit":{},"only_local":false}})",
                req.chat_id, req.from_message_id, req.limit);

  auto res = client.send_request(method_name, payload, 15.0);
  if (!res) {
    return std::unexpected(CommandError{
        ExitCode::TdError,
        "Failed to get chat history: " + res.error(),
    });
  }
  return *res;
}

struct MsgLsArgs {
  ListOptions list_opts;
  int64_t chat_id{0};
  bool has_sender_filter{false};
  std::regex sender_regex;
};

std::expected<MsgLsArgs, CommandError>
parse_msg_ls_args(const std::vector<std::string> &args) {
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
         raw == "-t" || raw == "--topic" || raw == "-S" || raw == "--since" ||
         raw == "-U" || raw == "--until" || raw == "--sort")) {
      filtered_args.push_back(raw);
      if (i + 1 < args.size()) {
        filtered_args.push_back(args[++i]);
      }
      continue;
    }
    if (!end_of_options && raw == "--sender") {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for --sender"});
      }
      sender_patterns.push_back(args[++i]);
      continue;
    }
    if (!end_of_options && raw.starts_with("--sender=")) {
      std::string val = raw.substr(9);
      if (val.empty()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for --sender"});
      }
      sender_patterns.push_back(std::move(val));
      continue;
    }
    filtered_args.push_back(raw);
  }

  std::vector<std::string> positionals;
  auto opts_res = ListOptions::parse(filtered_args, positionals);
  if (!opts_res) {
    return std::unexpected(CommandError{ExitCode::Usage, opts_res.error()});
  }
  if (opts_res->limit <= 0) {
    return std::unexpected(
        CommandError{ExitCode::Usage, "Limit must be a positive integer."});
  }

  MsgLsArgs out;
  out.list_opts = std::move(*opts_res);
  if (!sender_patterns.empty()) {
    auto re = compile_combined_regex(sender_patterns, "sender");
    if (!re) {
      return std::unexpected(re.error());
    }
    out.sender_regex = std::move(*re);
    out.has_sender_filter = true;
  }

  if (positionals.empty()) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "Usage: grm msg ls [-t|--topic <id>] [-n|--limit <N>] "
        "[--since <duration|date>] [--until <duration|date>] "
        "[--has-media] [--unread] [-f|--filter <pattern>]... "
        "[--sender <pattern>] [--sort asc|desc] [-r|--reverse] "
        "<chat_id>",
    });
  }
  if (positionals.size() > 1) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "Unexpected extra argument: " + positionals[1],
    });
  }

  auto cid_res = parse_int64(positionals[0]);
  if (!cid_res) {
    return std::unexpected(CommandError{ExitCode::Usage, cid_res.error()});
  }
  out.chat_id = *cid_res;
  return out;
}

} // namespace

std::expected<int, std::string>
App::cmd_msg_ls(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "ls");
    return 0;
  }

  auto parsed = parse_msg_ls_args(args);
  if (!parsed) {
    if (parsed.error().message.starts_with("Usage:") ||
        parsed.error().message.starts_with("Unknown option:") ||
        parsed.error().message.starts_with("Missing")) {
      print_subcommand_help("msg", "ls");
    }
    return fail(parsed.error().code, parsed.error().message);
  }
  const auto &opts = parsed->list_opts;
  const int64_t chat_id = parsed->chat_id;
  const int64_t topic_id = opts.topic_id;

  if (auto auth = ensure_authenticated(); !auth) {
    return std::unexpected(auth.error());
  }

  ensure_chat_loaded(chat_id);

  int64_t last_read_inbox_id = 0;
  if (opts.unread_only) {
    const std::string chat_payload =
        std::format(R"({{"chat_id":{}}})", chat_id);
    if (auto chat_res = client_->send_request("getChat", chat_payload, 5.0)) {
      last_read_inbox_id =
          chat_res->get_int("last_read_inbox_message_id").value_or(0);
    }
  }

  std::vector<fmt::MessageItem> items;
  int64_t from_msg_id = 0;
  int empty_retries = 0;
  const auto target_limit = static_cast<size_t>(opts.limit);
  const bool active_filtering = parsed->has_sender_filter || opts.has_filter ||
                                opts.has_media || opts.unread_only ||
                                opts.until_timestamp > 0;
  const int max_batches = active_filtering ? 100 : 15;

  int batch_count = 0;
  bool reached_cutoff = false;
  while (!reached_cutoff && ++batch_count <= max_batches) {
    constexpr int kFetchLimit = 100;
    const int64_t prev_from_msg_id = from_msg_id;
    const HistoryPageRequest req{chat_id, topic_id, from_msg_id, kFetchLimit};

    auto res = fetch_history_page(*client_, req);
    if (!res && from_msg_id == 0 && items.empty()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(300));
      res = fetch_history_page(*client_, req);
    }
    if (!res) {
      if (items.empty()) {
        return fail(res.error().code, res.error().message);
      }
      break;
    }

    auto batch = res->get_array("messages");
    if (batch.empty()) {
      if (from_msg_id != 0 || ++empty_retries > 2) {
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(150));
      continue;
    }
    empty_retries = 0;

    for (const auto &m : batch) {
      const int64_t id = m.get_int("id").value_or(0);
      if (id != 0) {
        from_msg_id = id;
      }

      const int64_t msg_date = m.get_int("date").value_or(0);
      if (!opts.matches_since(msg_date)) {
        reached_cutoff = true;
        break;
      }
      if (!opts.matches_until(msg_date)) {
        continue;
      }

      if (opts.unread_only) {
        const bool is_outgoing = m.get_bool("is_outgoing").value_or(false);
        const bool unread_msg = !is_outgoing && id > last_read_inbox_id;
        const bool unread_mention =
            m.get_bool("contains_unread_mention").value_or(false);
        const bool unread_react = !m.get_array("unread_reactions").empty();
        if (!unread_msg && !unread_mention && !unread_react) {
          continue;
        }
      }

      const AttachmentInfo attach = extract_attachment_info(m);
      if (opts.has_media && !attach.has_attachment) {
        continue;
      }

      const SenderInfo info = resolve_sender_info(m);
      if (parsed->has_sender_filter &&
          !sender_matches_regex(info, parsed->sender_regex)) {
        continue;
      }

      std::string text = extract_message_text(m);
      if (text.empty()) {
        continue;
      }

      if (opts.has_filter) {
        const std::string at_user =
            info.username.empty() ? "" : ("@" + info.username);
        const std::string id_str = info.id != 0 ? std::to_string(info.id) : "";
        if (!opts.matches_filter_multi({
                text,
                info.chosen_name,
                info.username,
                at_user,
                info.full_name,
                id_str,
                attach.type,
            })) {
          continue;
        }
      }

      items.push_back(
          build_message_item(m, {chat_id, topic_id}, info, std::move(text)));
      if (opts.since_timestamp == 0 && items.size() >= target_limit) {
        reached_cutoff = true;
        break;
      }
    }

    if (from_msg_id == prev_from_msg_id) {
      break;
    }
  }

  sort_and_dedup_messages(items);
  if (items.size() > target_limit) {
    items.erase(items.begin(),
                items.end() - static_cast<std::ptrdiff_t>(target_limit));
  }

  const bool descend = opts.sort_explicit ? (opts.sort_order == SortOrder::Desc)
                                          : opts.reverse_order;
  if (descend) {
    std::ranges::reverse(items);
  }

  fmt::Formatter::render(items, "msg.ls", make_render_options(options_),
                         std::cout);
  return 0;
}

namespace {

struct MsgExportOptions {
  int64_t chat_id{0};
  int64_t topic_id{0};
  std::string format_type{"json"};
  std::filesystem::path out_path;
  std::filesystem::path with_media_dir;
  int export_limit{1000};
  int64_t since_timestamp{0};
  int64_t until_timestamp{0};
  std::vector<std::string> filter_patterns;
  std::vector<std::string> sender_patterns;
  bool has_filter{false};
  std::regex filter_regex;
  bool has_sender_filter{false};
  std::regex sender_regex;
  bool reverse_order{false};
};

struct ExportMediaRef {
  int32_t file_id{0};
  std::string content_type;
  std::string file_name;
};

struct ExportedMessage {
  fmt::MessageItem item;
  std::string media_path;
  std::string media_type;
};

bool is_supported_export_format(std::string_view fmt) {
  const std::string lower = grm::str::to_lower_ascii(fmt);
  return lower == "csv" || lower == "json" || lower == "jsonl" ||
         lower == "ndjson" || lower == "markdown" || lower == "md" ||
         lower == "html" || lower == "txt";
}

bool text_or_meta_matches_regex(const SenderInfo &info, std::string_view text,
                                std::string_view attach_type,
                                const std::regex &re) {
  const std::string at_user =
      info.username.empty() ? "" : ("@" + info.username);
  const std::string id_str = info.id != 0 ? std::to_string(info.id) : "";
  const std::array<std::string_view, 7> fields = {
      text,           info.chosen_name, info.username, at_user,
      info.full_name, id_str,           attach_type,
  };
  return std::ranges::any_of(fields, [&re](std::string_view val) {
    return !val.empty() && std::regex_search(val.begin(), val.end(), re);
  });
}

ExportMediaRef extract_export_media_ref(const JsonValue &msg) {
  ExportMediaRef media;
  auto content = msg.get_object("content");
  if (!content) {
    return media;
  }

  media.content_type = content->get_string("@type").value_or("");
  if (media.content_type == "messagePhoto") {
    if (auto photo = content->get_object("photo")) {
      auto sizes = photo->get_array("sizes");
      if (!sizes.empty()) {
        if (auto pf = sizes.back().get_object("photo")) {
          media.file_id = static_cast<int32_t>(pf->get_int("id").value_or(0));
        }
      }
    }
  } else if (media.content_type == "messageVideo") {
    if (auto video = content->get_object("video")) {
      media.file_name = video->get_string("file_name").value_or("");
      if (auto vf = video->get_object("video")) {
        media.file_id = static_cast<int32_t>(vf->get_int("id").value_or(0));
      }
    }
  } else if (media.content_type == "messageDocument") {
    if (auto doc = content->get_object("document")) {
      media.file_name = doc->get_string("file_name").value_or("");
      if (auto df = doc->get_object("document")) {
        media.file_id = static_cast<int32_t>(df->get_int("id").value_or(0));
      }
    }
  } else if (media.content_type == "messageAudio") {
    if (auto audio = content->get_object("audio")) {
      media.file_name = audio->get_string("file_name").value_or("");
      if (auto af = audio->get_object("audio")) {
        media.file_id = static_cast<int32_t>(af->get_int("id").value_or(0));
      }
    }
  } else if (media.content_type == "messageAnimation") {
    if (auto anim = content->get_object("animation")) {
      media.file_name = anim->get_string("file_name").value_or("");
      if (auto af = anim->get_object("animation")) {
        media.file_id = static_cast<int32_t>(af->get_int("id").value_or(0));
      }
    }
  } else if (media.content_type == "messageVoiceNote") {
    if (auto voice = content->get_object("voice_note")) {
      if (auto vf = voice->get_object("voice")) {
        media.file_id = static_cast<int32_t>(vf->get_int("id").value_or(0));
      }
    }
  } else if (media.content_type == "messageVideoNote") {
    if (auto vnote = content->get_object("video_note")) {
      if (auto vf = vnote->get_object("video")) {
        media.file_id = static_cast<int32_t>(vf->get_int("id").value_or(0));
      }
    }
  } else if (media.content_type == "messageSticker") {
    if (auto sticker = content->get_object("sticker")) {
      if (auto sf = sticker->get_object("sticker")) {
        media.file_id = static_cast<int32_t>(sf->get_int("id").value_or(0));
      }
    }
  }
  return media;
}

std::string_view default_extension_for_media(std::string_view content_type) {
  if (content_type == "messagePhoto") {
    return ".jpg";
  }
  if (content_type == "messageVideo" || content_type == "messageVideoNote" ||
      content_type == "messageAnimation") {
    return ".mp4";
  }
  if (content_type == "messageAudio") {
    return ".mp3";
  }
  if (content_type == "messageVoiceNote") {
    return ".ogg";
  }
  if (content_type == "messageSticker") {
    return ".webp";
  }
  return "";
}

struct ExportFilenameSeed {
  std::string_view raw_name;
  std::string_view content_type;
  int64_t msg_id{0};
  int32_t file_id{0};
};

std::string
sanitize_export_filename(const ExportFilenameSeed &seed,
                         std::unordered_set<std::string> &used_names) {
  std::string leaf = std::filesystem::path(seed.raw_name).filename().string();
  std::string clean;
  clean.reserve(leaf.size());
  for (char ch : leaf) {
    const auto uch = static_cast<unsigned char>(ch);
    if (std::isalnum(uch) != 0 || ch == '.' || ch == '_' || ch == '-') {
      clean.push_back(ch);
    } else {
      clean.push_back('_');
    }
  }
  while (!clean.empty() && clean.front() == '.') {
    clean.erase(clean.begin());
  }
  if (clean.empty()) {
    clean = std::format("file_{}{}", seed.file_id,
                        default_extension_for_media(seed.content_type));
  }

  std::string candidate = std::format("{}_{}", seed.msg_id, clean);
  if (used_names.insert(candidate).second) {
    return candidate;
  }

  const std::filesystem::path p(candidate);
  const std::string stem = p.stem().string();
  const std::string ext = p.extension().string();
  for (size_t suffix = 1;; ++suffix) {
    std::string next = std::format("{}_{}{}", stem, suffix, ext);
    if (used_names.insert(next).second) {
      return next;
    }
  }
}

std::expected<std::string, std::string>
download_export_media(TdClient &client, const JsonValue &msg, int64_t msg_id,
                      const MsgExportOptions &opts,
                      std::unordered_set<std::string> &used_names) {
  const ExportMediaRef media = extract_export_media_ref(msg);
  if (media.file_id <= 0) {
    return std::string{};
  }

  auto dl_payload = Downloader::build_download_file_payload(media.file_id, 3);
  if (!dl_payload) {
    return std::unexpected(dl_payload.error());
  }

  auto dl_res = client.send_request("downloadFile", *dl_payload, 120.0);
  if (!dl_res) {
    return std::unexpected(dl_res.error());
  }

  std::string local_path;
  if (auto local_obj = dl_res->get_object("local")) {
    local_path = local_obj->get_string("path").value_or("");
  }
  std::error_code ec;
  if (local_path.empty() || !std::filesystem::exists(local_path, ec)) {
    return std::unexpected(
        std::format("Downloaded file {} missing local path", media.file_id));
  }

  std::string raw_name = media.file_name;
  if (raw_name.empty()) {
    raw_name = std::filesystem::path(local_path).filename().string();
  }
  const std::string unique_name = sanitize_export_filename(
      {raw_name, media.content_type, msg_id, media.file_id}, used_names);

  auto dest_res =
      Downloader::resolve_destination(opts.with_media_dir, unique_name);
  if (!dest_res) {
    return std::unexpected(dest_res.error());
  }

  const auto src_canon = std::filesystem::weakly_canonical(local_path, ec);
  const auto dst_canon = std::filesystem::weakly_canonical(*dest_res, ec);
  if (src_canon != dst_canon &&
      !std::filesystem::copy_file(
          local_path, *dest_res,
          std::filesystem::copy_options::overwrite_existing, ec)) {
    return std::unexpected(std::format("Failed to copy '{}' to '{}': {}",
                                       local_path, dest_res->string(),
                                       ec.message()));
  }

  std::filesystem::path rel_path = *dest_res;
  if (!opts.out_path.empty()) {
    const std::filesystem::path base_dir = opts.out_path.has_parent_path()
                                               ? opts.out_path.parent_path()
                                               : std::filesystem::path(".");
    auto computed = std::filesystem::relative(*dest_res, base_dir, ec);
    if (!ec && !computed.empty()) {
      rel_path = std::move(computed);
    }
  }
  return rel_path.lexically_normal().string();
}

std::expected<MsgExportOptions, CommandError>
parse_msg_export_args(const std::vector<std::string> &args) {
  MsgExportOptions opts;
  bool chat_id_set = false;
  bool end_of_options = false;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && (arg == "-f" || arg == "--format")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + args[i]});
      }
      opts.format_type = grm::str::to_lower_ascii(args[++i]);
    } else if (!end_of_options && arg.starts_with("--format=")) {
      opts.format_type = grm::str::to_lower_ascii(arg.substr(9));
    } else if (!end_of_options && (arg == "-o" || arg == "--output")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + args[i]});
      }
      opts.out_path = args[++i];
    } else if (!end_of_options && arg.starts_with("--output=")) {
      opts.out_path = std::string(arg.substr(9));
    } else if (!end_of_options && (arg == "-t" || arg == "--topic")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + args[i]});
      }
      auto tid = parse_int64(args[++i]);
      if (!tid) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Invalid topic ID: " + args[i]});
      }
      opts.topic_id = *tid;
    } else if (!end_of_options && arg.starts_with("--topic=")) {
      const std::string_view val = arg.substr(8);
      auto tid = parse_int64(val);
      if (!tid) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid topic ID: " + std::string(val),
        });
      }
      opts.topic_id = *tid;
    } else if (!end_of_options && (arg == "-n" || arg == "--limit")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + args[i]});
      }
      auto lim = parse_int32(args[++i]);
      if (!lim) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Invalid limit: " + args[i]});
      }
      opts.export_limit = *lim;
    } else if (!end_of_options && arg.starts_with("--limit=")) {
      const std::string_view val = arg.substr(8);
      auto lim = parse_int32(val);
      if (!lim) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid limit: " + std::string(val),
        });
      }
      opts.export_limit = *lim;
    } else if (!end_of_options && (arg == "-S" || arg == "--since")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + args[i]});
      }
      auto ts = App::parse_since_timestamp(args[++i]);
      if (!ts) {
        return std::unexpected(CommandError{ExitCode::Usage, ts.error()});
      }
      opts.since_timestamp = *ts;
    } else if (!end_of_options && arg.starts_with("--since=")) {
      auto ts = App::parse_since_timestamp(arg.substr(8));
      if (!ts) {
        return std::unexpected(CommandError{ExitCode::Usage, ts.error()});
      }
      opts.since_timestamp = *ts;
    } else if (!end_of_options && (arg == "-U" || arg == "--until")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + args[i]});
      }
      auto ts = App::parse_since_timestamp(args[++i]);
      if (!ts) {
        return std::unexpected(CommandError{ExitCode::Usage, ts.error()});
      }
      opts.until_timestamp = *ts;
    } else if (!end_of_options && arg.starts_with("--until=")) {
      auto ts = App::parse_since_timestamp(arg.substr(8));
      if (!ts) {
        return std::unexpected(CommandError{ExitCode::Usage, ts.error()});
      }
      opts.until_timestamp = *ts;
    } else if (!end_of_options && (arg == "-F" || arg == "--filter")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + args[i]});
      }
      opts.filter_patterns.emplace_back(args[++i]);
    } else if (!end_of_options &&
               (arg.starts_with("-F=") || arg.starts_with("--filter="))) {
      const size_t eq = arg.find('=');
      opts.filter_patterns.emplace_back(arg.substr(eq + 1));
    } else if (!end_of_options && arg == "--sender") {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for --sender"});
      }
      opts.sender_patterns.emplace_back(args[++i]);
    } else if (!end_of_options && arg.starts_with("--sender=")) {
      const std::string_view val = arg.substr(9);
      if (val.empty()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for --sender"});
      }
      opts.sender_patterns.emplace_back(val);
    } else if (!end_of_options && arg == "--with-media") {
      if (i + 1 >= args.size() || args[i + 1].empty()) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Missing directory for --with-media",
        });
      }
      opts.with_media_dir = args[++i];
    } else if (!end_of_options && arg.starts_with("--with-media=")) {
      const std::string_view val = arg.substr(13);
      if (val.empty()) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Missing directory for --with-media",
        });
      }
      opts.with_media_dir = val;
    } else if (!end_of_options && (arg == "-r" || arg == "--reverse")) {
      opts.reverse_order = true;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return std::unexpected(
          CommandError{ExitCode::Usage, "Unknown option: " + std::string(arg)});
    } else if (!chat_id_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid chat ID: " + std::string(arg),
        });
      }
      opts.chat_id = *cid;
      chat_id_set = true;
    } else if (is_supported_export_format(arg)) {
      opts.format_type = grm::str::to_lower_ascii(arg);
    } else if (opts.out_path.empty()) {
      opts.out_path = std::string(arg);
    } else {
      return std::unexpected(CommandError{
          ExitCode::Usage,
          "Unexpected extra argument: " + std::string(arg),
      });
    }
  }

  if (!chat_id_set) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "Usage: grm msg export [-f csv|json|jsonl|markdown|html|txt] [-o file] "
        "[-t topic_id] [-n limit] [-S|--since time] [--until time] "
        "[-F|--filter pattern] [--sender pattern] [--with-media dir] "
        "[-r|--reverse] <chat_id>",
    });
  }
  if (opts.export_limit <= 0) {
    return std::unexpected(
        CommandError{ExitCode::Usage, "Limit must be a positive integer."});
  }
  if (!is_supported_export_format(opts.format_type)) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "Unsupported export format: " + opts.format_type,
    });
  }
  if (opts.since_timestamp > 0 && opts.until_timestamp > 0 &&
      opts.since_timestamp > opts.until_timestamp) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "--since cannot be later than --until",
    });
  }
  if (!opts.filter_patterns.empty()) {
    auto re = compile_combined_regex(opts.filter_patterns, "filter");
    if (!re) {
      return std::unexpected(re.error());
    }
    opts.filter_regex = std::move(*re);
    opts.has_filter = true;
  }
  if (!opts.sender_patterns.empty()) {
    auto re = compile_combined_regex(opts.sender_patterns, "sender");
    if (!re) {
      return std::unexpected(re.error());
    }
    opts.sender_regex = std::move(*re);
    opts.has_sender_filter = true;
  }
  return opts;
}

std::expected<std::vector<ExportedMessage>, CommandError>
collect_export_messages(
    TdClient &client, const MsgExportOptions &opts,
    const std::function<SenderInfo(const JsonValue &)> &resolve_sender) {
  std::vector<ExportedMessage> items;
  std::unordered_set<std::string> used_media_names;
  int64_t from_msg_id = 0;
  int empty_retries = 0;
  const bool active_filtering = opts.has_filter || opts.has_sender_filter ||
                                opts.since_timestamp > 0 ||
                                opts.until_timestamp > 0;
  const int max_batches = active_filtering ? 200 : 100;
  int batch_count = 0;
  bool reached_cutoff = false;

  while (!reached_cutoff && ++batch_count <= max_batches) {
    const int64_t prev_from_msg_id = from_msg_id;
    auto res = fetch_history_page(
        client, {opts.chat_id, opts.topic_id, from_msg_id, 100});
    if (!res) {
      if (items.empty()) {
        return std::unexpected(res.error());
      }
      break;
    }

    auto batch = res->get_array("messages");
    if (batch.empty()) {
      if (from_msg_id != 0 || ++empty_retries > 2) {
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(150));
      continue;
    }
    empty_retries = 0;

    for (const auto &m : batch) {
      const int64_t id = m.get_int("id").value_or(0);
      if (id != 0) {
        from_msg_id = id;
      }
      const int64_t msg_date = m.get_int("date").value_or(0);
      if (opts.since_timestamp > 0 && msg_date < opts.since_timestamp) {
        reached_cutoff = true;
        break;
      }
      if (opts.until_timestamp > 0 && msg_date > opts.until_timestamp) {
        continue;
      }

      int64_t msg_topic_id = extract_topic_id(m);
      if (msg_topic_id == 0 && opts.topic_id > 0) {
        msg_topic_id = opts.topic_id;
      }
      if (opts.topic_id > 0 && msg_topic_id != opts.topic_id) {
        continue;
      }

      const AttachmentInfo attach = extract_attachment_info(m);
      std::string text = extract_message_text(m);
      if (text.empty() && !attach.has_attachment) {
        continue;
      }

      const SenderInfo sender = resolve_sender(m);
      if (opts.has_sender_filter &&
          !sender_matches_regex(sender, opts.sender_regex)) {
        continue;
      }
      if (opts.has_filter &&
          !text_or_meta_matches_regex(sender, text, attach.type,
                                      opts.filter_regex)) {
        continue;
      }

      ExportedMessage exported;
      exported.item = build_message_item(m, {opts.chat_id, opts.topic_id},
                                         sender, std::move(text));
      exported.media_type = attach.type;
      if (!opts.with_media_dir.empty() && attach.has_attachment) {
        auto dl = download_export_media(client, m, exported.item.id, opts,
                                        used_media_names);
        if (dl) {
          exported.media_path = *dl;
        } else {
          grm::log::warn(std::format("Skipping media for message {}: {}",
                                     exported.item.id, dl.error()));
        }
      }

      items.push_back(std::move(exported));
      if (opts.since_timestamp == 0 &&
          items.size() >= static_cast<size_t>(opts.export_limit)) {
        reached_cutoff = true;
        break;
      }
    }

    if (from_msg_id == prev_from_msg_id) {
      break;
    }
  }

  std::ranges::sort(items,
                    [](const ExportedMessage &a, const ExportedMessage &b) {
                      if (a.item.date != b.item.date) {
                        return a.item.date < b.item.date;
                      }
                      return a.item.id < b.item.id;
                    });
  auto dup_range = std::ranges::unique(
      items, [](const ExportedMessage &a, const ExportedMessage &b) {
        return a.item.id == b.item.id;
      });
  items.erase(dup_range.begin(), dup_range.end());

  const auto target_limit = static_cast<size_t>(opts.export_limit);
  if (items.size() > target_limit) {
    items.erase(items.begin(),
                items.end() - static_cast<std::ptrdiff_t>(target_limit));
  }
  if (opts.reverse_order) {
    std::ranges::reverse(items);
  }
  return items;
}

std::expected<void, CommandError>
write_exported_messages(const std::vector<ExportedMessage> &items,
                        const MsgExportOptions &opts,
                        const CliOptions &cli_opts) {
  std::ofstream out_file;
  std::ostream *out_stream = &std::cout;
  if (!opts.out_path.empty()) {
    out_file.open(opts.out_path, std::ios::trunc);
    if (!out_file.is_open()) {
      return std::unexpected(CommandError{
          ExitCode::Error,
          "Failed to open output file: " + opts.out_path.string(),
      });
    }
    out_stream = &out_file;
  }

  std::vector<MessageRecord> records;
  records.reserve(items.size());
  for (const auto &entry : items) {
    records.push_back(MessageRecord{
        .id = entry.item.id,
        .chat_id = entry.item.chat_id,
        .date = entry.item.date,
        .sender = entry.item.sender,
        .text = entry.item.text,
        .media_path = entry.media_path,
        .media_type = entry.media_type,
    });
  }

  if (opts.format_type == "csv") {
    Exporter::write_csv(records, *out_stream);
  } else if (opts.format_type == "html") {
    Exporter::write_html(records, *out_stream);
  } else if (opts.format_type == "txt") {
    Exporter::write_txt(records, *out_stream);
  } else if (!opts.with_media_dir.empty() && opts.format_type == "json") {
    Exporter::write_json(records, *out_stream);
  } else if (!opts.with_media_dir.empty() &&
             (opts.format_type == "jsonl" || opts.format_type == "ndjson")) {
    for (const auto &r : records) {
      *out_stream << std::format(
          R"({{"id":{},"chat_id":{},"date":{},"sender":"{}","text":"{}","media_path":"{}","media_type":"{}"}})"
          "\n",
          r.id, r.chat_id, r.date, escape_json_string(r.sender),
          escape_json_string(r.text), escape_json_string(r.media_path),
          escape_json_string(r.media_type));
    }
  } else {
    std::vector<fmt::MessageItem> fmt_items;
    fmt_items.reserve(items.size());
    for (const auto &entry : items) {
      fmt::MessageItem copy = entry.item;
      if (!entry.media_path.empty()) {
        if (!copy.text.empty()) {
          copy.text += '\n';
        }
        copy.text += std::format("[media: {}]", entry.media_path);
      }
      fmt_items.push_back(std::move(copy));
    }
    fmt::RenderOptions render_opts = make_render_options(cli_opts);
    render_opts.format = fmt::OutputFormat::Json;
    if (opts.format_type == "jsonl" || opts.format_type == "ndjson") {
      render_opts.format = fmt::OutputFormat::JsonL;
    } else if (opts.format_type == "markdown" || opts.format_type == "md") {
      render_opts.format = fmt::OutputFormat::Markdown;
    }
    fmt::Formatter::render(fmt_items, "msg.export", render_opts, *out_stream);
  }

  out_stream->flush();
  if (!opts.out_path.empty() && !out_file.good()) {
    return std::unexpected(CommandError{
        ExitCode::Error,
        "Failed to write output file: " + opts.out_path.string(),
    });
  }
  return {};
}

} // namespace

std::expected<int, std::string>
App::cmd_msg_export(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "export");
    return 0;
  }

  auto opts = parse_msg_export_args(args);
  if (!opts) {
    if (opts.error().message.starts_with("Usage:")) {
      print_subcommand_help("msg", "export");
    }
    return fail(opts.error().code, opts.error().message);
  }

  if (options_.dry_run) {
    fmt::MutationResult out;
    out.status = "dry_run";
    out.action = "msg.export";
    out.dry_run = true;
    out.message =
        std::format("Would export up to {} messages from chat {} as {}",
                    opts->export_limit, opts->chat_id, opts->format_type);
    out.details = {
        {"chat_id", std::to_string(opts->chat_id), true},
        {"topic_id", std::to_string(opts->topic_id), true},
        {"format", opts->format_type, false},
        {
            "output",
            opts->out_path.empty() ? "stdout" : opts->out_path.string(),
            false,
        },
        {"limit", std::to_string(opts->export_limit), true},
        {"since", std::to_string(opts->since_timestamp), true},
        {"until", std::to_string(opts->until_timestamp), true},
        {"with_media", opts->with_media_dir.string(), false},
        {"reverse", opts->reverse_order ? "true" : "false", true},
    };
    fmt::Formatter::print_mutation_result(out, make_render_options(options_),
                                          std::cout);
    return 0;
  }

  if (auto auth = ensure_authenticated(); !auth) {
    return std::unexpected(auth.error());
  }

  ensure_chat_loaded(opts->chat_id);

  auto items =
      collect_export_messages(*client_, *opts, [this](const JsonValue &m) {
        return resolve_sender_info(m);
      });
  if (!items) {
    return fail(items.error().code, items.error().message);
  }

  if (auto written = write_exported_messages(*items, *opts, options_);
      !written) {
    return fail(written.error().code, written.error().message);
  }

  grm::log::info(std::format("Exported {} messages.", items->size()));
  return 0;
}

namespace {

struct MsgSearchOptions {
  int64_t chat_id{0};
  int64_t topic_id{0};
  std::string query;
  int search_limit{100};
  int64_t since_timestamp{0};
  std::vector<std::string> filter_patterns;
};

std::expected<MsgSearchOptions, CommandError>
parse_msg_search_args(const std::vector<std::string> &args) {
  MsgSearchOptions opts;
  bool chat_id_set = false;
  bool end_of_options = false;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && (arg == "-q" || arg == "--query")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + args[i]});
      }
      opts.query = args[++i];
    } else if (!end_of_options && arg.starts_with("--query=")) {
      opts.query = std::string(arg.substr(8));
    } else if (!end_of_options && (arg == "-t" || arg == "--topic")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + args[i]});
      }
      auto tid = parse_int64(args[++i]);
      if (!tid) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Invalid topic ID: " + args[i]});
      }
      opts.topic_id = *tid;
    } else if (!end_of_options && arg.starts_with("--topic=")) {
      const std::string_view val = arg.substr(8);
      auto tid = parse_int64(val);
      if (!tid) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid topic ID: " + std::string(val),
        });
      }
      opts.topic_id = *tid;
    } else if (!end_of_options && (arg == "-n" || arg == "--limit")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + args[i]});
      }
      auto lim = parse_int32(args[++i]);
      if (!lim) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Invalid limit: " + args[i]});
      }
      opts.search_limit = *lim;
    } else if (!end_of_options && arg.starts_with("--limit=")) {
      const std::string_view val = arg.substr(8);
      auto lim = parse_int32(val);
      if (!lim) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid limit: " + std::string(val),
        });
      }
      opts.search_limit = *lim;
    } else if (!end_of_options && (arg == "-S" || arg == "--since")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + args[i]});
      }
      auto ts = App::parse_since_timestamp(args[++i]);
      if (!ts) {
        return std::unexpected(CommandError{ExitCode::Usage, ts.error()});
      }
      opts.since_timestamp = *ts;
    } else if (!end_of_options && arg.starts_with("--since=")) {
      auto ts = App::parse_since_timestamp(arg.substr(8));
      if (!ts) {
        return std::unexpected(CommandError{ExitCode::Usage, ts.error()});
      }
      opts.since_timestamp = *ts;
    } else if (!end_of_options &&
               (arg == "-f" || arg == "--filter" || arg == "--sender")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + args[i]});
      }
      opts.filter_patterns.emplace_back(args[++i]);
    } else if (!end_of_options &&
               (arg.starts_with("--filter=") || arg.starts_with("--sender="))) {
      const size_t eq = arg.find('=');
      opts.filter_patterns.emplace_back(arg.substr(eq + 1));
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return std::unexpected(
          CommandError{ExitCode::Usage, "Unknown option: " + std::string(arg)});
    } else if (!chat_id_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid chat ID: " + std::string(arg),
        });
      }
      opts.chat_id = *cid;
      chat_id_set = true;
    } else if (opts.query.empty()) {
      opts.query = std::string(arg);
    } else {
      return std::unexpected(CommandError{
          ExitCode::Usage,
          "Unexpected extra argument: " + std::string(arg),
      });
    }
  }

  if (!chat_id_set || opts.query.empty()) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "Usage: grm msg search <chat_id> [-t|--topic <id>] "
        "[-q|--query \"<query>\"] [-n|--limit <N>] "
        "[--since <duration|date>] [-f|--filter <pattern>]...",
    });
  }
  if (opts.search_limit <= 0) {
    return std::unexpected(
        CommandError{ExitCode::Usage, "Limit must be a positive integer."});
  }
  return opts;
}

std::expected<std::vector<fmt::MessageItem>, CommandError>
collect_msg_search_results(
    TdClient &client, const MsgSearchOptions &opts,
    const std::regex *filter_regex,
    const std::function<SenderInfo(const JsonValue &)> &resolve_sender) {
  std::regex search_regex;
  bool use_search_regex = false;
  try {
    search_regex = std::regex(opts.query, std::regex::icase);
    use_search_regex = true;
  } catch (const std::regex_error &) {
    use_search_regex = false;
  }

  const int tdlib_limit = std::clamp(opts.search_limit, 1, 100);
  const std::string topic_part =
      (opts.topic_id > 0)
          ? std::format(
                R"(, "topic_id": {{"@type": "messageTopicForum", "forum_topic_id": {}}})",
                opts.topic_id)
          : "";
  const std::string payload = std::format(
      R"({{"chat_id": {}, "query": "{}", "from_message_id": 0, "offset": 0, "limit": {}{}}})",
      opts.chat_id, escape_json_string(opts.query), tdlib_limit, topic_part);

  auto res = client.send_request("searchChatMessages", payload, 15.0);
  if (!res) {
    return std::unexpected(CommandError{
        ExitCode::TdError,
        "Failed to search chat messages: " + res.error(),
    });
  }

  auto msgs = res->get_array("messages");
  std::vector<fmt::MessageItem> items;
  for (const auto &m : msgs) {
    const int64_t msg_date = m.get_int("date").value_or(0);
    if (opts.since_timestamp > 0 && msg_date < opts.since_timestamp) {
      continue;
    }
    const SenderInfo info = resolve_sender(m);
    if (filter_regex != nullptr && !sender_matches_regex(info, *filter_regex)) {
      continue;
    }

    std::string text = extract_message_text(m);
    const bool matches_query =
        !text.empty() &&
        (use_search_regex ? std::regex_search(text, search_regex)
                          : contains_icase(text, opts.query));
    if (matches_query) {
      items.push_back(build_message_item(m, {opts.chat_id, opts.topic_id}, info,
                                         std::move(text)));
    }
  }
  return items;
}

} // namespace

std::expected<int, std::string>
App::cmd_msg_search(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "search");
    return 0;
  }

  auto opts = parse_msg_search_args(args);
  if (!opts) {
    if (opts.error().message.starts_with("Usage:")) {
      print_subcommand_help("msg", "search");
    }
    return fail(opts.error().code, opts.error().message);
  }

  std::regex filter_regex;
  const std::regex *filter_ptr = nullptr;
  if (!opts->filter_patterns.empty()) {
    auto re = compile_combined_regex(opts->filter_patterns, "filter");
    if (!re) {
      return fail(re.error().code, re.error().message);
    }
    filter_regex = std::move(*re);
    filter_ptr = &filter_regex;
  }

  if (auto auth = ensure_authenticated(); !auth) {
    return std::unexpected(auth.error());
  }

  ensure_chat_loaded(opts->chat_id);

  auto items = collect_msg_search_results(
      *client_, *opts, filter_ptr,
      [this](const JsonValue &m) { return resolve_sender_info(m); });
  if (!items) {
    return fail(items.error().code, items.error().message);
  }

  fmt::Formatter::render(*items, "msg.search", make_render_options(options_),
                         std::cout);
  grm::log::info(std::format("Found {} matching messages.", items->size()));
  return 0;
}

namespace {

using ParseTextFn = std::function<std::expected<std::string, std::string>(
    std::string_view, std::string_view)>;

struct MsgSendOptions {
  int64_t chat_id{0};
  bool chat_id_set{false};
  std::string message_text;
  std::string caption;
  std::vector<std::filesystem::path> attachments;
  bool is_media{false};
  bool type_explicit{false};
  MediaType media_type{MediaType::Auto};
  int64_t topic_id{0};
  int64_t reply_to_message_id{0};
  std::string parse_mode{"markdown"};
  ScheduleSpec schedule{};
  bool has_schedule{false};
  bool silent{false};
  bool protect{false};
  bool spoiler{false};
  int32_t ttl{0};
  bool once{false};
  bool caption_above{false};
  bool use_stdin{false};
  bool batch_mode{false};
};

std::expected<MsgSendOptions, CommandError>
parse_msg_send_args(const std::vector<std::string> &args) {
  MsgSendOptions opts;
  bool end_of_options = false;

  auto next_val =
      [&](size_t &i,
          const std::string &flag) -> std::expected<std::string, CommandError> {
    if (i + 1 >= args.size()) {
      return std::unexpected(
          CommandError{ExitCode::Usage, "Missing value for " + flag});
    }
    return args[++i];
  };

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && (arg == "-a" || arg == "--attach" || arg == "-A" ||
                            arg == "--attachment")) {
      auto v = next_val(i, args[i]);
      if (!v) {
        return std::unexpected(v.error());
      }
      opts.attachments.emplace_back(*v);
    } else if (!end_of_options && arg.starts_with("--attach=")) {
      opts.attachments.emplace_back(arg.substr(9));
    } else if (!end_of_options && arg.starts_with("--attachment=")) {
      opts.attachments.emplace_back(arg.substr(13));
    } else if (!end_of_options && (arg == "-m" || arg == "--media")) {
      opts.is_media = true;
    } else if (!end_of_options &&
               (arg == "-T" || arg == "--type" || arg == "--media-type")) {
      auto v = next_val(i, args[i]);
      if (!v) {
        return std::unexpected(v.error());
      }
      auto mt = parse_media_type_flag(*v);
      if (!mt) {
        return std::unexpected(mt.error());
      }
      opts.media_type = *mt;
      opts.type_explicit = true;
    } else if (!end_of_options && (arg.starts_with("--type=") ||
                                   arg.starts_with("--media-type="))) {
      const size_t eq = arg.find('=');
      auto mt = parse_media_type_flag(arg.substr(eq + 1));
      if (!mt) {
        return std::unexpected(mt.error());
      }
      opts.media_type = *mt;
      opts.type_explicit = true;
    } else if (!end_of_options && (arg == "-C" || arg == "--caption")) {
      auto v = next_val(i, args[i]);
      if (!v) {
        return std::unexpected(v.error());
      }
      opts.caption = *v;
    } else if (!end_of_options && arg.starts_with("--caption=")) {
      opts.caption = std::string(arg.substr(10));
    } else if (!end_of_options && arg == "--caption-above") {
      opts.caption_above = true;
    } else if (!end_of_options && arg == "--spoiler") {
      opts.spoiler = true;
    } else if (!end_of_options && arg == "--once") {
      opts.once = true;
    } else if (!end_of_options && arg == "--ttl") {
      auto v = next_val(i, args[i]);
      if (!v) {
        return std::unexpected(v.error());
      }
      auto ttl = parse_int32(*v);
      if (!ttl || *ttl <= 0) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "TTL must be a positive integer."});
      }
      opts.ttl = *ttl;
    } else if (!end_of_options && arg.starts_with("--ttl=")) {
      auto ttl = parse_int32(arg.substr(6));
      if (!ttl || *ttl <= 0) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "TTL must be a positive integer."});
      }
      opts.ttl = *ttl;
    } else if (!end_of_options && (arg == "-t" || arg == "--topic")) {
      auto v = next_val(i, args[i]);
      if (!v) {
        return std::unexpected(v.error());
      }
      auto tid = parse_int64(*v);
      if (!tid) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Invalid topic ID: " + *v});
      }
      opts.topic_id = *tid;
    } else if (!end_of_options && arg.starts_with("--topic=")) {
      auto tid = parse_int64(arg.substr(8));
      if (!tid) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid topic ID: " + std::string(arg.substr(8)),
        });
      }
      opts.topic_id = *tid;
    } else if (!end_of_options && (arg == "-r" || arg == "--reply-to")) {
      auto v = next_val(i, args[i]);
      if (!v) {
        return std::unexpected(v.error());
      }
      auto rid = parse_int64(*v);
      if (!rid) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid reply-to message ID: " + *v,
        });
      }
      opts.reply_to_message_id = *rid;
    } else if (!end_of_options && arg.starts_with("--reply-to=")) {
      auto rid = parse_int64(arg.substr(11));
      if (!rid) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid reply-to message ID: " + std::string(arg.substr(11)),
        });
      }
      opts.reply_to_message_id = *rid;
    } else if (!end_of_options && arg == "--parse-mode") {
      auto v = next_val(i, args[i]);
      if (!v) {
        return std::unexpected(v.error());
      }
      if (!is_valid_parse_mode(*v)) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid parse mode '" + *v +
                "'. Valid: markdown, markdownv2, html, plain",
        });
      }
      opts.parse_mode = normalize_parse_mode(*v);
    } else if (!end_of_options && arg.starts_with("--parse-mode=")) {
      const std::string_view val = arg.substr(13);
      if (!is_valid_parse_mode(val)) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid parse mode '" + std::string(val) +
                "'. Valid: markdown, markdownv2, html, plain",
        });
      }
      opts.parse_mode = normalize_parse_mode(val);
    } else if (!end_of_options && arg == "--schedule") {
      auto v = next_val(i, args[i]);
      if (!v) {
        return std::unexpected(v.error());
      }
      auto sched = parse_schedule_spec(*v, false);
      if (!sched) {
        return std::unexpected(sched.error());
      }
      opts.schedule = *sched;
      opts.has_schedule = true;
    } else if (!end_of_options && arg.starts_with("--schedule=")) {
      auto sched = parse_schedule_spec(arg.substr(11), false);
      if (!sched) {
        return std::unexpected(sched.error());
      }
      opts.schedule = *sched;
      opts.has_schedule = true;
    } else if (!end_of_options && arg == "--silent") {
      opts.silent = true;
    } else if (!end_of_options && arg == "--protect") {
      opts.protect = true;
    } else if ((!end_of_options && arg == "--stdin") ||
               (opts.chat_id_set && arg == "-")) {
      opts.use_stdin = true;
    } else if (!end_of_options && arg == "--batch") {
      opts.batch_mode = true;
    } else if (!end_of_options &&
               (arg.starts_with("--") ||
                (arg.size() >= 2 && arg[0] == '-' &&
                 std::isalpha(static_cast<unsigned char>(arg[1])) != 0))) {
      return std::unexpected(
          CommandError{ExitCode::Usage, "Unknown option: " + std::string(arg)});
    } else if (!opts.chat_id_set && arg != "-") {
      auto cid = parse_int64(arg);
      if (!cid) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid chat ID: " + std::string(arg),
        });
      }
      opts.chat_id = *cid;
      opts.chat_id_set = true;
    } else if (opts.message_text.empty() && !opts.batch_mode) {
      opts.message_text = std::string(arg);
    } else {
      return std::unexpected(CommandError{
          ExitCode::Usage,
          "Unexpected extra argument: " + std::string(arg),
      });
    }
  }

  if (opts.ttl > 0 && opts.once) {
    return std::unexpected(
        CommandError{ExitCode::Usage, "Cannot combine --ttl with --once."});
  }
  if (opts.use_stdin && opts.batch_mode) {
    return std::unexpected(
        CommandError{ExitCode::Usage, "Cannot combine --stdin with --batch."});
  }
  if (opts.use_stdin && !opts.message_text.empty()) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "Cannot specify both --stdin/- and positional message text.",
    });
  }
  if (!opts.batch_mode && !opts.chat_id_set) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "Usage: grm msg send [-a|--attach <file>] [-m|--media] "
        "[--type <kind>] [-C|--caption \"<text>\"] [--parse-mode <mode>] "
        "[--schedule <ts|when-online>] [--silent] [--protect] [--stdin] "
        "[--batch] [-t|--topic <id>] [-r|--reply-to <id>] <chat_id> "
        "[\"<message>\"|-]",
    });
  }
  return opts;
}

struct SendExecutionResult {
  std::vector<int64_t> message_ids;
  std::string mode_label{"text"};
};

std::expected<SendExecutionResult, CommandError>
execute_single_send(const MsgSendOptions &opts, bool dry_run, TdClient *client,
                    const ParseTextFn &parse_text,
                    const std::function<std::expected<int64_t, std::string>(
                        const std::string &)> &send_single) {
  if (!opts.attachments.empty() && !opts.caption.empty() &&
      !opts.message_text.empty() && opts.caption != opts.message_text) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "Cannot specify both -C/--caption and trailing message text when "
        "sending attachment(s).",
    });
  }

  const std::string effective_caption =
      !opts.caption.empty() ? opts.caption : opts.message_text;

  if (opts.attachments.empty() && opts.message_text.empty()) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "Cannot send message: no text payload or file attachments provided.",
    });
  }
  if (opts.attachments.size() > 10) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "Telegram albums support at most 10 attachments per send.",
    });
  }
  for (const auto &file_path : opts.attachments) {
    if (auto ok = validate_existing_file(file_path); !ok) {
      return std::unexpected(ok.error());
    }
  }

  const SendOptions send_opts{
      .topic_id = opts.topic_id,
      .reply_to_message_id = opts.reply_to_message_id,
      .disable_notification = opts.silent,
      .protect_content = opts.protect,
      .schedule_date = opts.has_schedule ? opts.schedule.schedule_date : 0,
      .schedule_when_online =
          opts.has_schedule ? opts.schedule.when_online : false,
  };

  if (opts.attachments.empty()) {
    auto formatted = parse_text(opts.message_text, opts.parse_mode);
    if (!formatted) {
      return std::unexpected(CommandError{
          ExitCode::TdError,
          "Failed to format text: " + formatted.error(),
      });
    }
    const std::string payload = payloads::build_send_message_payload(
        opts.chat_id, *formatted, send_opts);
    if (dry_run) {
      return SendExecutionResult{{}, "text"};
    }
    auto mid = send_single(payload);
    if (!mid) {
      return std::unexpected(CommandError{
          ExitCode::TdError,
          "Failed to send message: " + mid.error(),
      });
    }
    return SendExecutionResult{{*mid}, "text"};
  }

  std::string caption_json;
  if (!effective_caption.empty()) {
    auto formatted = parse_text(effective_caption, opts.parse_mode);
    if (!formatted) {
      return std::unexpected(CommandError{
          ExitCode::TdError,
          "Failed to format caption: " + formatted.error(),
      });
    }
    caption_json = std::move(*formatted);
  }

  // Respect non-media default (document) unless -m or explicit --type is set.
  MediaType resolved_type = MediaType::Document;
  if (opts.type_explicit) {
    resolved_type = opts.media_type;
  } else if (opts.is_media) {
    resolved_type = MediaType::Auto;
  }

  MediaUploadOptions upload_opts;
  upload_opts.media_type = resolved_type;
  upload_opts.topic_id = opts.topic_id;
  upload_opts.reply_to_message_id = opts.reply_to_message_id;
  upload_opts.disable_notification = opts.silent;
  upload_opts.protect_content = opts.protect;
  upload_opts.schedule_date = send_opts.schedule_date;
  upload_opts.schedule_when_online = send_opts.schedule_when_online;
  upload_opts.has_spoiler = opts.spoiler;
  upload_opts.self_destruct_seconds = opts.ttl;
  upload_opts.self_destruct_once = opts.once;
  upload_opts.show_caption_above_media = opts.caption_above;
  upload_opts.caption_json = caption_json;

  if (opts.attachments.size() == 1) {
    auto payload = Uploader::build_send_media_payload(
        opts.chat_id, opts.attachments[0], upload_opts);
    if (!payload) {
      return std::unexpected(CommandError{ExitCode::Error, payload.error()});
    }
    if (dry_run) {
      return SendExecutionResult{
          {},
          std::string(media_type_label(
              Uploader::detect_media_type(opts.attachments[0], resolved_type))),
      };
    }
    auto mid = send_single(*payload);
    if (!mid) {
      return std::unexpected(CommandError{
          ExitCode::TdError,
          "Failed to send file " + opts.attachments[0].string() + ": " +
              mid.error(),
      });
    }
    return SendExecutionResult{{*mid}, "media"};
  }

  auto album_payload = Uploader::build_send_album_payload(
      opts.chat_id, opts.attachments, upload_opts);
  if (!album_payload) {
    return std::unexpected(
        CommandError{ExitCode::Usage, album_payload.error()});
  }
  if (dry_run) {
    return SendExecutionResult{{}, "album"};
  }
  if (!client) {
    return std::unexpected(
        CommandError{ExitCode::Error, "TDLib client is not initialized"});
  }
  auto mids = App::wait_for_batch_send(*client, "sendMessageAlbum",
                                       *album_payload, 60.0);
  if (!mids) {
    return std::unexpected(
        CommandError{ExitCode::TdError, std::move(mids.error())});
  }
  return SendExecutionResult{std::move(*mids), "album"};
}

std::expected<MsgSendOptions, CommandError>
parse_batch_line_options(const std::string &line, const MsgSendOptions &base) {
  auto json = JsonValue::parse(line);
  if (!json) {
    return std::unexpected(
        CommandError{ExitCode::Usage, "Invalid NDJSON line: " + json.error()});
  }
  MsgSendOptions item = base;
  item.batch_mode = false;
  item.use_stdin = false;
  item.attachments.clear();
  item.message_text.clear();
  item.caption.clear();

  if (auto cid = json->get_int("chat_id")) {
    item.chat_id = *cid;
    item.chat_id_set = true;
  }
  if (!item.chat_id_set) {
    return std::unexpected(
        CommandError{ExitCode::Usage, "Batch item missing chat_id"});
  }

  if (auto txt = json->get_string("text")) {
    item.message_text = *txt;
  }
  if (auto cap = json->get_string("caption")) {
    item.caption = *cap;
  }
  if (auto tid = json->get_int("topic_id")) {
    item.topic_id = *tid;
  }
  if (auto rid = json->get_int("reply_to")) {
    item.reply_to_message_id = *rid;
  } else if (auto rid2 = json->get_int("reply_to_message_id")) {
    item.reply_to_message_id = *rid2;
  }
  if (auto pm = json->get_string("parse_mode")) {
    if (!is_valid_parse_mode(*pm)) {
      return std::unexpected(CommandError{
          ExitCode::Usage,
          "Invalid parse_mode in batch item: " + *pm,
      });
    }
    item.parse_mode = normalize_parse_mode(*pm);
  }
  if (auto s = json->get_bool("silent")) {
    item.silent = *s;
  }
  if (auto p = json->get_bool("protect")) {
    item.protect = *p;
  }
  if (auto m = json->get_bool("media")) {
    item.is_media = *m;
  }
  if (auto sp = json->get_bool("spoiler")) {
    item.spoiler = *sp;
  }
  if (auto on = json->get_bool("once")) {
    item.once = *on;
  }
  if (auto ca = json->get_bool("caption_above")) {
    item.caption_above = *ca;
  }
  if (auto ttl = json->get_int("ttl")) {
    if (*ttl <= 0) {
      return std::unexpected(
          CommandError{ExitCode::Usage, "TTL must be positive in batch item"});
    }
    item.ttl = static_cast<int32_t>(*ttl);
  }
  if (item.ttl > 0 && item.once) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "Cannot combine ttl and once in batch item",
    });
  }

  if (auto mt_str = json->get_string("type").or_else(
          [&] { return json->get_string("media_type"); })) {
    auto mt = parse_media_type_flag(*mt_str);
    if (!mt) {
      return std::unexpected(mt.error());
    }
    item.media_type = *mt;
    item.type_explicit = true;
  }

  if (auto sched_str = json->get_string("schedule")) {
    auto sched = parse_schedule_spec(*sched_str, false);
    if (!sched) {
      return std::unexpected(sched.error());
    }
    item.schedule = *sched;
    item.has_schedule = true;
  } else if (auto sched_int = json->get_int("schedule")) {
    auto sched = parse_schedule_spec(std::to_string(*sched_int), false);
    if (!sched) {
      return std::unexpected(sched.error());
    }
    item.schedule = *sched;
    item.has_schedule = true;
  }

  if (auto f = json->get_string("file")) {
    item.attachments.emplace_back(*f);
  } else if (auto a = json->get_string("attach")) {
    item.attachments.emplace_back(*a);
  } else {
    auto arr = json->get_array("attachments");
    if (arr.empty()) {
      arr = json->get_array("attach");
    }
    for (const auto &elem : arr) {
      if (auto s = elem.as_string()) {
        item.attachments.emplace_back(*s);
      }
    }
  }
  return item;
}

std::vector<fmt::MutationField>
build_send_details(const MsgSendOptions &opts, const SendExecutionResult &res) {
  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(opts.chat_id), true},
      {"mode", res.mode_label, false},
      {"parse_mode", opts.parse_mode, false},
  };
  if (!res.message_ids.empty()) {
    if (res.message_ids.size() == 1) {
      details.push_back(
          {"message_id", std::to_string(res.message_ids[0]), true});
    } else {
      details.push_back({
          "message_ids",
          "[" + format_int64_list(res.message_ids, ",") + "]",
          true,
      });
    }
  }
  if (opts.topic_id > 0) {
    details.push_back({"topic_id", std::to_string(opts.topic_id), true});
  }
  if (opts.reply_to_message_id > 0) {
    details.push_back(
        {"reply_to", std::to_string(opts.reply_to_message_id), true});
  }
  if (opts.silent) {
    details.push_back({"silent", "true", true});
  }
  if (opts.protect) {
    details.push_back({"protect", "true", true});
  }
  if (opts.has_schedule) {
    details.push_back({
        "schedule",
        opts.schedule.when_online ? "when-online"
                                  : std::to_string(opts.schedule.schedule_date),
        !opts.schedule.when_online,
    });
  }
  if (!opts.attachments.empty()) {
    details.push_back(
        {"attachment_count", std::to_string(opts.attachments.size()), true});
  }
  return details;
}

struct MsgEditOptions {
  int64_t chat_id{0};
  int64_t message_id{0};
  std::string new_text;
  std::string caption;
  bool caption_set{false};
  std::filesystem::path media_path;
  bool media_set{false};
  bool type_explicit{false};
  MediaType media_type{MediaType::Auto};
  std::string parse_mode{"markdown"};
  ScheduleSpec schedule{};
  bool has_schedule{false};
  bool spoiler{false};
  int32_t ttl{0};
  bool once{false};
  bool caption_above{false};
  bool use_stdin{false};
};

std::expected<MsgEditOptions, CommandError>
parse_msg_edit_args(const std::vector<std::string> &args) {
  MsgEditOptions opts;
  bool chat_set = false;
  bool msg_set = false;
  bool text_set = false;
  bool end_of_options = false;

  auto next_val =
      [&](size_t &i,
          const std::string &flag) -> std::expected<std::string, CommandError> {
    if (i + 1 >= args.size()) {
      return std::unexpected(
          CommandError{ExitCode::Usage, "Missing value for " + flag});
    }
    return args[++i];
  };

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && (arg == "-C" || arg == "--caption")) {
      auto v = next_val(i, args[i]);
      if (!v) {
        return std::unexpected(v.error());
      }
      opts.caption = *v;
      opts.caption_set = true;
    } else if (!end_of_options && arg.starts_with("--caption=")) {
      opts.caption = std::string(arg.substr(10));
      opts.caption_set = true;
    } else if (!end_of_options && arg == "--media") {
      auto v = next_val(i, args[i]);
      if (!v) {
        return std::unexpected(v.error());
      }
      opts.media_path = *v;
      opts.media_set = true;
    } else if (!end_of_options && arg.starts_with("--media=")) {
      opts.media_path = std::string(arg.substr(8));
      opts.media_set = true;
    } else if (!end_of_options &&
               (arg == "-T" || arg == "--type" || arg == "--media-type")) {
      auto v = next_val(i, args[i]);
      if (!v) {
        return std::unexpected(v.error());
      }
      auto mt = parse_media_type_flag(*v);
      if (!mt) {
        return std::unexpected(mt.error());
      }
      opts.media_type = *mt;
      opts.type_explicit = true;
    } else if (!end_of_options && (arg.starts_with("--type=") ||
                                   arg.starts_with("--media-type="))) {
      const size_t eq = arg.find('=');
      auto mt = parse_media_type_flag(arg.substr(eq + 1));
      if (!mt) {
        return std::unexpected(mt.error());
      }
      opts.media_type = *mt;
      opts.type_explicit = true;
    } else if (!end_of_options && arg == "--parse-mode") {
      auto v = next_val(i, args[i]);
      if (!v) {
        return std::unexpected(v.error());
      }
      if (!is_valid_parse_mode(*v)) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid parse mode '" + *v +
                "'. Valid: markdown, markdownv2, html, plain",
        });
      }
      opts.parse_mode = normalize_parse_mode(*v);
    } else if (!end_of_options && arg.starts_with("--parse-mode=")) {
      const std::string_view val = arg.substr(13);
      if (!is_valid_parse_mode(val)) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid parse mode '" + std::string(val) +
                "'. Valid: markdown, markdownv2, html, plain",
        });
      }
      opts.parse_mode = normalize_parse_mode(val);
    } else if (!end_of_options && arg == "--schedule") {
      auto v = next_val(i, args[i]);
      if (!v) {
        return std::unexpected(v.error());
      }
      auto sched = parse_schedule_spec(*v, true);
      if (!sched) {
        return std::unexpected(sched.error());
      }
      opts.schedule = *sched;
      opts.has_schedule = true;
    } else if (!end_of_options && arg.starts_with("--schedule=")) {
      auto sched = parse_schedule_spec(arg.substr(11), true);
      if (!sched) {
        return std::unexpected(sched.error());
      }
      opts.schedule = *sched;
      opts.has_schedule = true;
    } else if (!end_of_options && arg == "--caption-above") {
      opts.caption_above = true;
    } else if (!end_of_options && arg == "--spoiler") {
      opts.spoiler = true;
    } else if (!end_of_options && arg == "--once") {
      opts.once = true;
    } else if (!end_of_options && arg == "--ttl") {
      auto v = next_val(i, args[i]);
      if (!v) {
        return std::unexpected(v.error());
      }
      auto ttl = parse_int32(*v);
      if (!ttl || *ttl <= 0) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "TTL must be a positive integer."});
      }
      opts.ttl = *ttl;
    } else if (!end_of_options && arg.starts_with("--ttl=")) {
      auto ttl = parse_int32(arg.substr(6));
      if (!ttl || *ttl <= 0) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "TTL must be a positive integer."});
      }
      opts.ttl = *ttl;
    } else if ((!end_of_options && arg == "--stdin") ||
               (msg_set && arg == "-" && !text_set)) {
      opts.use_stdin = true;
    } else if (!end_of_options &&
               (arg.starts_with("--") ||
                (arg.size() >= 2 && arg[0] == '-' &&
                 std::isalpha(static_cast<unsigned char>(arg[1])) != 0))) {
      return std::unexpected(
          CommandError{ExitCode::Usage, "Unknown option: " + std::string(arg)});
    } else if (!chat_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid chat ID: " + std::string(arg),
        });
      }
      opts.chat_id = *cid;
      chat_set = true;
    } else if (!msg_set) {
      auto mid = parse_int64(arg);
      if (!mid) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid message ID: " + std::string(arg),
        });
      }
      opts.message_id = *mid;
      msg_set = true;
    } else if (!text_set) {
      opts.new_text = std::string(arg);
      text_set = true;
    } else {
      return std::unexpected(CommandError{
          ExitCode::Usage,
          "Unexpected extra argument: " + std::string(arg),
      });
    }
  }

  if (opts.ttl > 0 && opts.once) {
    return std::unexpected(
        CommandError{ExitCode::Usage, "Cannot combine --ttl with --once."});
  }
  if (!opts.media_set && opts.caption_set && (text_set || opts.use_stdin)) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "Cannot specify both positional text/--stdin and --caption without "
        "--media.",
    });
  }
  if (!chat_set || !msg_set) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "Usage: grm msg edit [-C|--caption \"<text>\"] [--media <file>] "
        "[--type <kind>] [--parse-mode <mode>] [--schedule "
        "<ts|when-online|now>] "
        "<chat_id> <message_id> [\"<new_text>\"|-]",
    });
  }
  return opts;
}

std::string extract_reaction_label(const JsonValue &type_obj) {
  const std::string t = type_obj.get_type().value_or("");
  if (t == "reactionTypeEmoji") {
    return type_obj.get_string("emoji").value_or("?");
  }
  if (t == "reactionTypeCustomEmoji") {
    return std::format("custom:{}",
                       type_obj.get_int("custom_emoji_id").value_or(0));
  }
  if (t == "reactionTypePaid") {
    return "paid";
  }
  return t.empty() ? "unknown" : t;
}

} // namespace

std::expected<int, std::string>
App::cmd_msg_send(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "send");
    return 0;
  }

  auto parsed = parse_msg_send_args(args);
  if (!parsed) {
    if (parsed.error().message.starts_with("Usage:")) {
      print_subcommand_help("msg", "send");
    }
    return fail(parsed.error().code, parsed.error().message);
  }

  MsgSendOptions opts = std::move(*parsed);
  if (opts.use_stdin) {
    opts.message_text = read_stream_text(std::cin);
  }

  const ParseTextFn format_text_fn =
      [this](std::string_view text,
             std::string_view mode) -> std::expected<std::string, std::string> {
    return format_input_text_json(
        {text, mode, options_.dry_run || !client_},
        [this](const std::string &input, const std::string &parse_mode) {
          return parse_formatted_text(input, parse_mode);
        });
  };

  const auto send_single_fn =
      [this](
          const std::string &payload) -> std::expected<int64_t, std::string> {
    return send_message_and_wait(payload, 30.0);
  };

  if (opts.batch_mode) {
    std::vector<std::string> lines;
    std::string raw_line;
    while (std::getline(std::cin, raw_line)) {
      const std::string trimmed(trim(raw_line));
      if (!trimmed.empty()) {
        lines.push_back(trimmed);
      }
    }
    if (lines.empty()) {
      return fail(ExitCode::Usage,
                  "No NDJSON items provided on stdin for --batch.");
    }

    if (!options_.dry_run) {
      if (auto auth = ensure_authenticated(); !auth) {
        return std::unexpected(auth.error());
      }
    }

    size_t succeeded = 0;
    size_t failed = 0;
    ExitCode first_err_code = ExitCode::TdError;
    std::string first_err_msg;
    std::unordered_set<int64_t> loaded_chats;

    for (size_t idx = 0; idx < lines.size(); ++idx) {
      auto item_opts = parse_batch_line_options(lines[idx], opts);
      if (!item_opts) {
        ++failed;
        if (first_err_msg.empty()) {
          first_err_code = item_opts.error().code;
          first_err_msg = item_opts.error().message;
        }
        std::cout << std::format(R"({{"ok":false,"line":{},"error":"{}"}})",
                                 idx + 1,
                                 escape_json_string(item_opts.error().message))
                  << '\n';
        continue;
      }

      if (!options_.dry_run && loaded_chats.insert(item_opts->chat_id).second) {
        ensure_chat_loaded(item_opts->chat_id);
      }

      auto sent =
          execute_single_send(*item_opts, options_.dry_run, client_.get(),
                              format_text_fn, send_single_fn);
      if (!sent) {
        ++failed;
        if (first_err_msg.empty()) {
          first_err_code = sent.error().code;
          first_err_msg = sent.error().message;
        }
        std::cout
            << std::format(
                   R"({{"ok":false,"line":{},"chat_id":{},"error":"{}"}})",
                   idx + 1, item_opts->chat_id,
                   escape_json_string(sent.error().message))
            << '\n';
        continue;
      }

      ++succeeded;
      std::cout
          << std::format(
                 R"({{"ok":true,"dry_run":{},"line":{},"chat_id":{},"mode":"{}","message_ids":[{}]}})",
                 options_.dry_run ? "true" : "false", idx + 1,
                 item_opts->chat_id, sent->mode_label,
                 format_int64_list(sent->message_ids, ","))
          << '\n';
    }

    if (failed > 0 && succeeded > 0) {
      return fail(ExitCode::PartialBatch,
                  std::format("Batch send partially failed: {}/{} succeeded, "
                              "{} failed ({})",
                              succeeded, lines.size(), failed, first_err_msg));
    }
    if (failed > 0) {
      return fail(first_err_code,
                  std::format("Batch send failed for all {} item(s): {}",
                              failed, first_err_msg));
    }
    return 0;
  }

  if (!options_.dry_run) {
    if (auto auth = ensure_authenticated(); !auth) {
      return std::unexpected(auth.error());
    }
    ensure_chat_loaded(opts.chat_id);
  }

  auto sent = execute_single_send(opts, options_.dry_run, client_.get(),
                                  format_text_fn, send_single_fn);
  if (!sent) {
    return fail(sent.error().code, sent.error().message);
  }

  fmt::MutationResult res;
  res.status = options_.dry_run ? "dry_run" : "success";
  res.action = "msg.send";
  res.dry_run = options_.dry_run;
  if (options_.dry_run) {
    res.message = std::format("Would send {} message to chat {}",
                              sent->mode_label, opts.chat_id);
  } else if (sent->message_ids.size() == 1) {
    res.message =
        std::format("Message sent successfully (ID: {})", sent->message_ids[0]);
  } else {
    res.message = std::format("Album sent successfully ({} messages)",
                              sent->message_ids.size());
  }
  res.details = build_send_details(opts, *sent);
  fmt::Formatter::print_mutation_result(res, make_render_options(options_),
                                        std::cout);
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
    const std::string_view arg(raw_arg);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && arg.starts_with('-') &&
        !parse_int64(arg).has_value()) {
      return fail(ExitCode::Usage, "Unknown option: " + raw_arg);
    }
    if (!chat_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return fail(ExitCode::Usage, "Invalid chat ID: " + raw_arg);
      }
      chat_id = *cid;
      chat_set = true;
    } else if (!msg_set) {
      auto mid = parse_int64(arg);
      if (!mid) {
        return fail(ExitCode::Usage, "Invalid message ID: " + raw_arg);
      }
      message_id = *mid;
      msg_set = true;
    } else {
      return fail(ExitCode::Usage, "Unexpected extra argument: " + raw_arg);
    }
  }

  if (!chat_set || !msg_set) {
    print_subcommand_help("msg", "info");
    return fail(ExitCode::Usage, "Usage: grm msg info <chat_id> <message_id>");
  }

  if (auto auth = ensure_authenticated(); !auth) {
    return std::unexpected(auth.error());
  }
  ensure_chat_loaded(chat_id);

  const std::string payload =
      std::format(R"({{"chat_id":{},"message_id":{}}})", chat_id, message_id);
  auto res = client_->send_request("getMessage", payload, 5.0);
  if (!res) {
    return fail(ExitCode::TdError,
                "Failed to get message info: " + res.error());
  }

  const SenderInfo sender = resolve_sender_info(*res);
  const int64_t topic_id = extract_topic_id(*res);
  const int64_t msg_date = res->get_int("date").value_or(0);
  const int64_t edit_date = res->get_int("edit_date").value_or(0);
  const AttachmentInfo attach = extract_attachment_info(*res);
  const std::string text = extract_message_text(*res);

  int64_t views = 0;
  int64_t forwards = 0;
  int64_t replies = 0;
  std::string reactions_summary;
  if (auto inter = res->get_object("interaction_info")) {
    views = inter->get_int("view_count").value_or(0);
    forwards = inter->get_int("forward_count").value_or(0);
    if (auto rep = inter->get_object("reply_info")) {
      replies = rep->get_int("reply_count").value_or(0);
    }
    if (auto reacts_obj = inter->get_object("reactions")) {
      for (const auto &r : reacts_obj->get_array("reactions")) {
        auto rtype = r.get_object("type");
        const std::string label =
            rtype ? extract_reaction_label(*rtype) : "unknown";
        const int64_t cnt = r.get_int("total_count").value_or(0);
        if (!reactions_summary.empty()) {
          reactions_summary += ' ';
        }
        reactions_summary += std::format("{}:{}", label, cnt);
      }
    }
  }

  std::vector<fmt::MutationField> details = {
      {"id", std::to_string(res->get_int("id").value_or(message_id)), true},
      {
          "chat_id",
          std::to_string(res->get_int("chat_id").value_or(chat_id)),
          true,
      },
      {"topic_id", std::to_string(topic_id), true},
      {"sender", sender.chosen_name, false},
      {"sender_id", std::to_string(sender.id), true},
      {"date", std::to_string(msg_date), true},
      {"date_iso", format_timestamp_iso(msg_date), false},
      {"edit_date", std::to_string(edit_date), true},
      {
          "is_outgoing",
          res->get_bool("is_outgoing").value_or(false) ? "true" : "false",
          true,
      },
      {
          "is_pinned",
          res->get_bool("is_pinned").value_or(false) ? "true" : "false",
          true,
      },
      {
          "can_be_saved",
          res->get_bool("can_be_saved").value_or(false) ? "true" : "false",
          true,
      },
      {"views", std::to_string(views), true},
      {"forwards", std::to_string(forwards), true},
      {"replies", std::to_string(replies), true},
      {"reactions", reactions_summary.empty() ? "-" : reactions_summary, false},
      {"media_type", attach.has_attachment ? attach.type : "none", false},
      {"text", text, false},
  };

  fmt::MutationResult out;
  out.status = "success";
  out.action = "msg.info";
  out.message = std::format("Message {} in chat {}", message_id, chat_id);
  out.details = std::move(details);
  fmt::Formatter::print_mutation_result(out, make_render_options(options_),
                                        std::cout);
  return 0;
}

namespace {

std::expected<std::string, CommandError>
execute_msg_edit_content(TdClient *client, const MsgEditOptions &opts,
                         bool dry_run, const TdParseTextFn &parse_text) {
  if (opts.media_set) {
    const std::string effective_caption =
        opts.caption_set ? opts.caption : opts.new_text;
    auto formatted = format_input_text_json(
        {effective_caption, opts.parse_mode, dry_run}, parse_text);
    if (!formatted) {
      return std::unexpected(CommandError{
          ExitCode::TdError,
          "Failed to format caption: " + formatted.error(),
      });
    }

    MediaUploadOptions upload_opts;
    upload_opts.media_type =
        opts.type_explicit ? opts.media_type : MediaType::Auto;
    upload_opts.has_spoiler = opts.spoiler;
    upload_opts.self_destruct_seconds = opts.ttl;
    upload_opts.self_destruct_once = opts.once;
    upload_opts.show_caption_above_media = opts.caption_above;
    upload_opts.caption_json = *formatted;

    auto content_json =
        Uploader::build_input_message_content(opts.media_path, upload_opts);
    if (!content_json) {
      return std::unexpected(
          CommandError{ExitCode::Error, content_json.error()});
    }
    if (!dry_run && client != nullptr) {
      const std::string payload = payloads::build_edit_message_media_payload(
          opts.chat_id, opts.message_id, *content_json);
      auto res = client->send_request("editMessageMedia", payload, 30.0);
      if (!res) {
        return std::unexpected(CommandError{
            ExitCode::TdError,
            "Failed to edit message media: " + res.error(),
        });
      }
    }
    return "media";
  }

  if (opts.caption_set) {
    auto formatted = format_input_text_json(
        {opts.caption, opts.parse_mode, dry_run}, parse_text);
    if (!formatted) {
      return std::unexpected(CommandError{
          ExitCode::TdError,
          "Failed to format caption: " + formatted.error(),
      });
    }
    if (!dry_run && client != nullptr) {
      const std::string payload = payloads::build_edit_message_caption_payload(
          opts.chat_id, opts.message_id, *formatted, opts.caption_above);
      auto res = client->send_request("editMessageCaption", payload, 10.0);
      if (!res) {
        return std::unexpected(CommandError{
            ExitCode::TdError,
            "Failed to edit message caption: " + res.error(),
        });
      }
    }
    return "caption";
  }

  if (!opts.new_text.empty()) {
    auto formatted = format_input_text_json(
        {opts.new_text, opts.parse_mode, dry_run}, parse_text);
    if (!formatted) {
      return std::unexpected(CommandError{
          ExitCode::TdError,
          "Failed to format text: " + formatted.error(),
      });
    }
    if (!dry_run && client != nullptr) {
      const std::string payload = payloads::build_edit_message_payload(
          opts.chat_id, opts.message_id, *formatted);
      auto res = client->send_request("editMessageText", payload, 10.0);
      if (!res) {
        return std::unexpected(CommandError{
            ExitCode::TdError,
            "Failed to edit message: " + res.error(),
        });
      }
    }
    return "text";
  }

  return "";
}

std::expected<void, CommandError>
execute_msg_edit_schedule(TdClient *client, const MsgEditOptions &opts,
                          bool dry_run) {
  if (!opts.has_schedule || dry_run || client == nullptr) {
    return {};
  }
  const int32_t sdate =
      opts.schedule.clear_now ? 0 : opts.schedule.schedule_date;
  const bool wonline =
      opts.schedule.clear_now ? false : opts.schedule.when_online;
  const std::string payload =
      payloads::build_edit_message_scheduling_state_payload(
          opts.chat_id, opts.message_id, sdate, wonline);
  auto res = client->send_request("editMessageSchedulingState", payload, 10.0);
  if (!res) {
    return std::unexpected(CommandError{
        ExitCode::TdError,
        "Failed to edit message schedule: " + res.error(),
    });
  }
  return {};
}

} // namespace

std::expected<int, std::string>
App::cmd_msg_edit(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "edit");
    return 0;
  }

  auto parsed = parse_msg_edit_args(args);
  if (!parsed) {
    if (parsed.error().message.starts_with("Usage:")) {
      print_subcommand_help("msg", "edit");
    }
    return fail(parsed.error().code, parsed.error().message);
  }

  MsgEditOptions opts = std::move(*parsed);
  if (opts.use_stdin) {
    opts.new_text = read_stream_text(std::cin);
  }

  if (opts.new_text.empty() && !opts.caption_set && !opts.media_set &&
      !opts.has_schedule) {
    print_subcommand_help("msg", "edit");
    return fail(ExitCode::Usage,
                "Specify new text, --caption, --media, or --schedule to edit.");
  }

  if (opts.media_set) {
    if (auto ok = validate_existing_file(opts.media_path); !ok) {
      return fail(ok.error().code, ok.error().message);
    }
  }

  if (!options_.dry_run) {
    if (auto auth = ensure_authenticated(); !auth) {
      return std::unexpected(auth.error());
    }
    ensure_chat_loaded(opts.chat_id);
  }

  const bool dry_run_format = options_.dry_run || !client_;
  const TdParseTextFn parse_text = [this](const std::string &input,
                                          const std::string &mode) {
    return parse_formatted_text(input, mode);
  };

  auto content_kind =
      execute_msg_edit_content(client_.get(), opts, dry_run_format, parse_text);
  if (!content_kind) {
    return fail(content_kind.error().code, content_kind.error().message);
  }

  std::string edit_kind = std::move(*content_kind);
  if (opts.has_schedule) {
    edit_kind = edit_kind.empty() ? "schedule" : (edit_kind + "+schedule");
    if (auto sched_res =
            execute_msg_edit_schedule(client_.get(), opts, options_.dry_run);
        !sched_res) {
      return fail(sched_res.error().code, sched_res.error().message);
    }
  }

  fmt::MutationResult out;
  out.status = options_.dry_run ? "dry_run" : "success";
  out.action = "msg.edit";
  out.dry_run = options_.dry_run;
  out.message = options_.dry_run
                    ? std::format("Would edit message {} ({}) in chat {}",
                                  opts.message_id, edit_kind, opts.chat_id)
                    : std::format("Message {} edited successfully ({})",
                                  opts.message_id, edit_kind);
  out.details = {
      {"chat_id", std::to_string(opts.chat_id), true},
      {"message_id", std::to_string(opts.message_id), true},
      {"edit_kind", edit_kind, false},
      {"parse_mode", opts.parse_mode, false},
  };
  fmt::Formatter::print_mutation_result(out, make_render_options(options_),
                                        std::cout);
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
    return fail(ExitCode::Usage,
                "Usage: grm msg delete [--for-everyone] <chat_id> "
                "<message_ids...>");
  }

  bool revoke = false;
  int64_t chat_id = 0;
  bool chat_set = false;
  std::vector<int64_t> message_ids;
  bool end_of_options = false;

  for (const auto &raw_arg : args) {
    const std::string_view arg(raw_arg);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && (arg == "--for-everyone" || arg == "-e")) {
      revoke = true;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return fail(ExitCode::Usage, "Unknown option: " + raw_arg);
    } else if (!chat_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return fail(ExitCode::Usage, "Invalid chat ID: " + raw_arg);
      }
      chat_id = *cid;
      chat_set = true;
    } else {
      auto mid = parse_int64(arg);
      if (!mid) {
        return fail(ExitCode::Usage, "Invalid message ID: " + raw_arg);
      }
      message_ids.push_back(*mid);
    }
  }

  if (!chat_set || message_ids.empty()) {
    print_subcommand_help("msg", "delete");
    return fail(ExitCode::Usage,
                "Usage: grm msg delete [--for-everyone] <chat_id> "
                "<message_ids...>");
  }

  if (!options_.dry_run) {
    if (auto auth = ensure_authenticated(); !auth) {
      return std::unexpected(auth.error());
    }
    ensure_chat_loaded(chat_id);

    const std::string payload =
        payloads::build_delete_messages_payload(chat_id, message_ids, revoke);
    auto res = client_->send_request("deleteMessages", payload, 5.0);
    if (!res) {
      return fail(ExitCode::TdError, res.error());
    }
  }

  fmt::MutationResult out;
  out.status = options_.dry_run ? "dry_run" : "success";
  out.action = "msg.delete";
  out.dry_run = options_.dry_run;
  out.message = options_.dry_run
                    ? std::format("Would delete {} message(s) in chat {}",
                                  message_ids.size(), chat_id)
                    : std::format("Deleted {} message(s) in chat {}",
                                  message_ids.size(), chat_id);
  out.details = {
      {"chat_id", std::to_string(chat_id), true},
      {"message_ids", "[" + format_int64_list(message_ids, ",") + "]", true},
      {"for_everyone", revoke ? "true" : "false", true},
  };
  fmt::Formatter::print_mutation_result(out, make_render_options(options_),
                                        std::cout);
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
  bool silent = false;
  bool only_for_self = false;
  bool end_of_options = false;

  for (const auto &raw_arg : args) {
    const std::string_view arg(raw_arg);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && arg == "--silent") {
      silent = true;
    } else if (!end_of_options &&
               (arg == "--only-for-self" || arg == "--self")) {
      only_for_self = true;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return fail(ExitCode::Usage, "Unknown option: " + raw_arg);
    } else if (!chat_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return fail(ExitCode::Usage, "Invalid chat ID: " + raw_arg);
      }
      chat_id = *cid;
      chat_set = true;
    } else if (!msg_set) {
      auto mid = parse_int64(arg);
      if (!mid) {
        return fail(ExitCode::Usage, "Invalid message ID: " + raw_arg);
      }
      message_id = *mid;
      msg_set = true;
    } else {
      return fail(ExitCode::Usage, "Unexpected extra argument: " + raw_arg);
    }
  }

  if (!chat_set || !msg_set) {
    print_subcommand_help("msg", "pin");
    return fail(ExitCode::Usage,
                "Usage: grm msg pin [--silent] [--only-for-self] <chat_id> "
                "<message_id>");
  }

  if (!options_.dry_run) {
    if (auto auth = ensure_authenticated(); !auth) {
      return std::unexpected(auth.error());
    }
    ensure_chat_loaded(chat_id);

    const std::string payload = payloads::build_pin_chat_message_payload(
        chat_id, message_id, silent, only_for_self);
    auto res = client_->send_request("pinChatMessage", payload, 5.0);
    if (!res) {
      return fail(ExitCode::TdError, "Failed to pin message: " + res.error());
    }
  }

  fmt::MutationResult out;
  out.status = options_.dry_run ? "dry_run" : "success";
  out.action = "msg.pin";
  out.dry_run = options_.dry_run;
  out.message =
      options_.dry_run
          ? std::format("Would pin message {} in chat {}", message_id, chat_id)
          : std::format("Message {} in chat {} pinned successfully", message_id,
                        chat_id);
  out.details = {
      {"chat_id", std::to_string(chat_id), true},
      {"message_id", std::to_string(message_id), true},
      {"silent", silent ? "true" : "false", true},
      {"only_for_self", only_for_self ? "true" : "false", true},
  };
  fmt::Formatter::print_mutation_result(out, make_render_options(options_),
                                        std::cout);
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
    return fail(ExitCode::Usage,
                "Usage: grm msg unpin [-a|--all] <chat_id> [<message_ids...>]");
  }

  bool unpin_all = false;
  int64_t chat_id = 0;
  bool chat_set = false;
  std::vector<int64_t> message_ids;
  bool end_of_options = false;

  for (const auto &raw_arg : args) {
    const std::string_view arg(raw_arg);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && (arg == "-a" || arg == "--all")) {
      unpin_all = true;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return fail(ExitCode::Usage, "Unknown option: " + raw_arg);
    } else if (!chat_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return fail(ExitCode::Usage, "Invalid chat ID: " + raw_arg);
      }
      chat_id = *cid;
      chat_set = true;
    } else {
      auto mid = parse_int64(arg);
      if (!mid) {
        return fail(ExitCode::Usage, "Invalid message ID: " + raw_arg);
      }
      if (std::ranges::find(message_ids, *mid) == message_ids.end()) {
        message_ids.push_back(*mid);
      }
    }
  }

  if (!chat_set) {
    print_subcommand_help("msg", "unpin");
    return fail(ExitCode::Usage,
                "Usage: grm msg unpin [-a|--all] <chat_id> [<message_ids...>]");
  }
  if (unpin_all && !message_ids.empty()) {
    return fail(ExitCode::Usage, "Cannot specify message IDs with -a/--all.");
  }
  if (!unpin_all && message_ids.empty()) {
    return fail(ExitCode::Usage,
                "Specify message ID(s) to unpin or pass -a/--all.");
  }

  if (!options_.dry_run) {
    if (auto auth = ensure_authenticated(); !auth) {
      return std::unexpected(auth.error());
    }
    ensure_chat_loaded(chat_id);

    if (unpin_all) {
      const std::string payload =
          payloads::build_unpin_all_chat_messages_payload(chat_id);
      auto res = client_->send_request("unpinAllChatMessages", payload, 5.0);
      if (!res) {
        return fail(ExitCode::TdError,
                    "Failed to unpin all messages: " + res.error());
      }
    } else {
      for (int64_t mid : message_ids) {
        const std::string payload =
            payloads::build_unpin_chat_message_payload(chat_id, mid);
        auto res = client_->send_request("unpinChatMessage", payload, 5.0);
        if (!res) {
          return fail(ExitCode::TdError, "Failed to unpin message " +
                                             std::to_string(mid) + ": " +
                                             res.error());
        }
      }
    }
  }

  fmt::MutationResult out;
  out.status = options_.dry_run ? "dry_run" : "success";
  out.action = "msg.unpin";
  out.dry_run = options_.dry_run;
  if (unpin_all) {
    out.message =
        options_.dry_run
            ? std::format("Would unpin all messages in chat {}", chat_id)
            : std::format("All messages in chat {} unpinned", chat_id);
  } else {
    out.message = options_.dry_run
                      ? std::format("Would unpin {} message(s) in chat {}",
                                    message_ids.size(), chat_id)
                      : std::format("Unpinned {} message(s) in chat {}",
                                    message_ids.size(), chat_id);
  }
  out.details = {
      {"chat_id", std::to_string(chat_id), true},
      {"all", unpin_all ? "true" : "false", true},
      {"message_ids", "[" + format_int64_list(message_ids, ",") + "]", true},
  };
  fmt::Formatter::print_mutation_result(out, make_render_options(options_),
                                        std::cout);
  return 0;
}

namespace {

struct MsgForwardOptions {
  int64_t from_chat_id{0};
  int64_t to_chat_id{0};
  int64_t topic_id{0};
  bool send_copy{false};
  bool remove_caption{false};
  bool silent{false};
  ScheduleSpec schedule{};
  bool has_schedule{false};
  std::vector<int64_t> message_ids;
};

std::expected<MsgForwardOptions, CommandError>
parse_msg_forward_args(const std::vector<std::string> &args) {
  MsgForwardOptions opts;
  bool from_chat_set = false;
  bool to_chat_set = false;
  bool end_of_options = false;
  std::vector<int64_t> positional_ids;

  for (size_t i = 0; i < args.size(); ++i) {
    const auto &arg = args[i];
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && (arg == "-t" || arg == "--topic")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + arg});
      }
      auto tid = parse_int64(args[++i]);
      if (!tid) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Invalid topic ID: " + args[i]});
      }
      opts.topic_id = *tid;
    } else if (!end_of_options && arg.starts_with("--topic=")) {
      const std::string val = arg.substr(8);
      auto tid = parse_int64(val);
      if (!tid) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Invalid topic ID: " + val});
      }
      opts.topic_id = *tid;
    } else if (!end_of_options && (arg == "-f" || arg == "--from")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + arg});
      }
      auto cid = parse_int64(args[++i]);
      if (!cid) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid source chat ID: " + args[i],
        });
      }
      opts.from_chat_id = *cid;
      from_chat_set = true;
    } else if (!end_of_options && arg.starts_with("--from=")) {
      const std::string val = arg.substr(7);
      auto cid = parse_int64(val);
      if (!cid) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Invalid source chat ID: " + val});
      }
      opts.from_chat_id = *cid;
      from_chat_set = true;
    } else if (!end_of_options && (arg == "-c" || arg == "--copy")) {
      opts.send_copy = true;
    } else if (!end_of_options && arg == "--remove-caption") {
      opts.remove_caption = true;
    } else if (!end_of_options && arg == "--silent") {
      opts.silent = true;
    } else if (!end_of_options && arg == "--schedule") {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for --schedule"});
      }
      auto sched = parse_schedule_spec(args[++i], false);
      if (!sched) {
        return std::unexpected(sched.error());
      }
      opts.schedule = *sched;
      opts.has_schedule = true;
    } else if (!end_of_options && arg.starts_with("--schedule=")) {
      auto sched = parse_schedule_spec(arg.substr(11), false);
      if (!sched) {
        return std::unexpected(sched.error());
      }
      opts.schedule = *sched;
      opts.has_schedule = true;
    } else if (!end_of_options && arg == "--to") {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for --to"});
      }
      auto cid = parse_int64(args[++i]);
      if (!cid) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid target chat ID: " + args[i],
        });
      }
      opts.to_chat_id = *cid;
      to_chat_set = true;
    } else if (!end_of_options && arg.starts_with("--to=")) {
      const std::string val = arg.substr(5);
      auto cid = parse_int64(val);
      if (!cid) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Invalid target chat ID: " + val});
      }
      opts.to_chat_id = *cid;
      to_chat_set = true;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return std::unexpected(
          CommandError{ExitCode::Usage, "Unknown option: " + arg});
    } else if (auto val = parse_int64(arg)) {
      positional_ids.push_back(*val);
    } else {
      return std::unexpected(
          CommandError{ExitCode::Usage, "Invalid numerical parameter: " + arg});
    }
  }

  if (to_chat_set && from_chat_set) {
    if (positional_ids.empty()) {
      return std::unexpected(CommandError{
          ExitCode::Usage,
          "Usage: grm msg forward --from <source_chat_id> "
          "--to <target_chat_id> <message_ids...>",
      });
    }
    opts.message_ids = std::move(positional_ids);
  } else if (from_chat_set) {
    if (positional_ids.size() < 2) {
      return std::unexpected(CommandError{
          ExitCode::Usage,
          "Usage: grm msg forward --from <source_chat_id> "
          "[-t|--topic <id>] [-c|--copy] [--remove-caption] "
          "<target_chat_id> <message_ids...>",
      });
    }
    opts.to_chat_id = positional_ids[0];
    opts.message_ids.assign(positional_ids.begin() + 1, positional_ids.end());
  } else if (to_chat_set) {
    if (positional_ids.size() < 2) {
      return std::unexpected(CommandError{
          ExitCode::Usage,
          "Usage: grm msg forward --to <target_chat_id> "
          "[-t|--topic <id>] [-c|--copy] [--remove-caption] "
          "<source_chat_id> <message_ids...>",
      });
    }
    opts.from_chat_id = positional_ids[0];
    opts.message_ids.assign(positional_ids.begin() + 1, positional_ids.end());
  } else {
    if (positional_ids.size() < 3) {
      return std::unexpected(CommandError{
          ExitCode::Usage,
          "Usage: grm msg forward [--from <source_chat_id>] "
          "[-t|--topic <id>] [-c|--copy] [--remove-caption] "
          "<source_chat_id> <target_chat_id> <message_ids...>",
      });
    }
    opts.from_chat_id = positional_ids[0];
    opts.to_chat_id = positional_ids[1];
    opts.message_ids.assign(positional_ids.begin() + 2, positional_ids.end());
  }

  // Deduplicate and sort in strictly increasing order (TDLib requirement).
  std::ranges::sort(opts.message_ids);
  auto [first, last] = std::ranges::unique(opts.message_ids);
  opts.message_ids.erase(first, last);
  return opts;
}

} // namespace

std::expected<int, std::string>
App::cmd_msg_forward(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "forward");
    return 0;
  }

  auto opts = parse_msg_forward_args(args);
  if (!opts) {
    if (opts.error().message.starts_with("Usage:")) {
      print_subcommand_help("msg", "forward");
    }
    return fail(opts.error().code, opts.error().message);
  }

  std::vector<int64_t> forwarded_ids;
  if (!options_.dry_run) {
    if (auto auth = ensure_authenticated(); !auth) {
      return std::unexpected(auth.error());
    }
    ensure_chat_loaded(opts->from_chat_id);
    ensure_chat_loaded(opts->to_chat_id);

    if (opts->silent || opts->has_schedule) {
      const payloads::ForwardOptions fopts{
          .to_chat_id = opts->to_chat_id,
          .from_chat_id = opts->from_chat_id,
          .message_ids = opts->message_ids,
          .send_options =
              {
                  .topic_id = opts->topic_id,
                  .disable_notification = opts->silent,
                  .schedule_date =
                      opts->has_schedule ? opts->schedule.schedule_date : 0,
                  .schedule_when_online =
                      opts->has_schedule ? opts->schedule.when_online : false,
              },
          .send_copy = opts->send_copy,
          .remove_caption = opts->remove_caption,
      };
      const std::string payload =
          payloads::build_forward_messages_payload(fopts);
      auto res =
          wait_for_batch_send(*client_, "forwardMessages", payload, 30.0);
      if (!res) {
        return fail(ExitCode::TdError,
                    "Failed to forward message(s): " + res.error());
      }
      forwarded_ids = std::move(*res);
    } else {
      auto res = forward_messages_and_wait(
          opts->from_chat_id, opts->to_chat_id, opts->message_ids,
          opts->topic_id, opts->send_copy, opts->remove_caption);
      if (!res) {
        return fail(ExitCode::TdError,
                    "Failed to forward message(s): " + res.error());
      }
      forwarded_ids = std::move(*res);
    }
  }

  fmt::MutationResult out;
  out.status = options_.dry_run ? "dry_run" : "success";
  out.action = "msg.forward";
  out.dry_run = options_.dry_run;
  out.message = options_.dry_run
                    ? std::format("Would forward {} message(s) from {} to {}",
                                  opts->message_ids.size(), opts->from_chat_id,
                                  opts->to_chat_id)
                    : std::format("Forwarded {} message(s) from {} to {}",
                                  forwarded_ids.size(), opts->from_chat_id,
                                  opts->to_chat_id);
  out.details = {
      {"from_chat_id", std::to_string(opts->from_chat_id), true},
      {"to_chat_id", std::to_string(opts->to_chat_id), true},
      {"topic_id", std::to_string(opts->topic_id), true},
      {
          "source_message_ids",
          "[" + format_int64_list(opts->message_ids, ",") + "]",
          true,
      },
      {
          "forwarded_message_ids",
          "[" + format_int64_list(forwarded_ids, ",") + "]",
          true,
      },
  };
  fmt::Formatter::print_mutation_result(out, make_render_options(options_),
                                        std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_msg_react(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "react");
    return 0;
  }

  bool remove = false;
  bool is_big = false;
  int64_t custom_emoji_id = 0;
  int64_t chat_id = 0;
  int64_t message_id = 0;
  bool chat_set = false;
  bool msg_set = false;
  std::string emoji;
  bool end_of_options = false;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && arg == "--remove") {
      remove = true;
    } else if (!end_of_options && arg == "--big") {
      is_big = true;
    } else if (!end_of_options && arg == "--custom-emoji") {
      if (i + 1 >= args.size()) {
        return fail(ExitCode::Usage, "Missing value for --custom-emoji");
      }
      auto ceid = parse_int64(args[++i]);
      if (!ceid || *ceid <= 0) {
        return fail(ExitCode::Usage, "Invalid custom emoji ID: " + args[i]);
      }
      custom_emoji_id = *ceid;
    } else if (!end_of_options && arg.starts_with("--custom-emoji=")) {
      auto ceid = parse_int64(arg.substr(15));
      if (!ceid || *ceid <= 0) {
        return fail(ExitCode::Usage,
                    "Invalid custom emoji ID: " + std::string(arg.substr(15)));
      }
      custom_emoji_id = *ceid;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return fail(ExitCode::Usage, "Unknown option: " + args[i]);
    } else if (!chat_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return fail(ExitCode::Usage, "Invalid chat ID: " + args[i]);
      }
      chat_id = *cid;
      chat_set = true;
    } else if (!msg_set) {
      auto mid = parse_int64(arg);
      if (!mid) {
        return fail(ExitCode::Usage, "Invalid message ID: " + args[i]);
      }
      message_id = *mid;
      msg_set = true;
    } else if (emoji.empty()) {
      emoji = std::string(arg);
    } else {
      return fail(ExitCode::Usage, "Unexpected extra argument: " + args[i]);
    }
  }

  if (!chat_set || !msg_set || (emoji.empty() && custom_emoji_id == 0)) {
    print_subcommand_help("msg", "react");
    return fail(ExitCode::Usage,
                "Usage: grm msg react [--remove] [--big] <chat_id> "
                "<message_id> <emoji>");
  }

  const payloads::ReactionOptions ropts{
      .chat_id = chat_id,
      .message_id = message_id,
      .emoji = emoji,
      .custom_emoji_id = custom_emoji_id,
      .is_big = is_big,
      .update_recent_reactions = true,
  };
  const std::string method =
      remove ? "removeMessageReaction" : "addMessageReaction";
  const std::string payload =
      remove ? payloads::build_remove_message_reaction_payload(ropts)
             : payloads::build_add_message_reaction_payload(ropts);

  if (!options_.dry_run) {
    if (auto auth = ensure_authenticated(); !auth) {
      return std::unexpected(auth.error());
    }
    ensure_chat_loaded(chat_id);

    auto res = client_->send_request(method, payload, 10.0);
    if (!res) {
      return fail(ExitCode::TdError,
                  "Failed to update message reaction: " + res.error());
    }
  }

  const std::string react_label =
      !emoji.empty() ? emoji : std::format("custom:{}", custom_emoji_id);
  fmt::MutationResult out;
  out.status = options_.dry_run ? "dry_run" : "success";
  out.action = "msg.react";
  out.dry_run = options_.dry_run;
  out.message =
      options_.dry_run
          ? std::format("Would {} reaction '{}' on message {}",
                        remove ? "remove" : "add", react_label, message_id)
          : std::format("{} reaction '{}' on message {}",
                        remove ? "Removed" : "Added", react_label, message_id);
  out.details = {
      {"chat_id", std::to_string(chat_id), true},
      {"message_id", std::to_string(message_id), true},
      {"reaction", react_label, false},
      {"removed", remove ? "true" : "false", true},
      {"big", is_big ? "true" : "false", true},
  };
  fmt::Formatter::print_mutation_result(out, make_render_options(options_),
                                        std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_msg_reactions(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "reactions");
    return 0;
  }

  int32_t limit = 50;
  std::string emoji;
  std::string offset;
  int64_t chat_id = 0;
  int64_t message_id = 0;
  bool chat_set = false;
  bool msg_set = false;
  bool end_of_options = false;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && (arg == "-n" || arg == "--limit")) {
      if (i + 1 >= args.size()) {
        return fail(ExitCode::Usage, "Missing value for " + args[i]);
      }
      auto lim = parse_int32(args[++i]);
      if (!lim || *lim <= 0) {
        return fail(ExitCode::Usage, "Limit must be a positive integer.");
      }
      limit = *lim;
    } else if (!end_of_options && arg.starts_with("--limit=")) {
      auto lim = parse_int32(arg.substr(8));
      if (!lim || *lim <= 0) {
        return fail(ExitCode::Usage, "Limit must be a positive integer.");
      }
      limit = *lim;
    } else if (!end_of_options && arg == "--emoji") {
      if (i + 1 >= args.size()) {
        return fail(ExitCode::Usage, "Missing value for --emoji");
      }
      emoji = args[++i];
    } else if (!end_of_options && arg.starts_with("--emoji=")) {
      emoji = std::string(arg.substr(8));
    } else if (!end_of_options && arg == "--offset") {
      if (i + 1 >= args.size()) {
        return fail(ExitCode::Usage, "Missing value for --offset");
      }
      offset = args[++i];
    } else if (!end_of_options && arg.starts_with("--offset=")) {
      offset = std::string(arg.substr(9));
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return fail(ExitCode::Usage, "Unknown option: " + args[i]);
    } else if (!chat_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return fail(ExitCode::Usage, "Invalid chat ID: " + args[i]);
      }
      chat_id = *cid;
      chat_set = true;
    } else if (!msg_set) {
      auto mid = parse_int64(arg);
      if (!mid) {
        return fail(ExitCode::Usage, "Invalid message ID: " + args[i]);
      }
      message_id = *mid;
      msg_set = true;
    } else {
      return fail(ExitCode::Usage, "Unexpected extra argument: " + args[i]);
    }
  }

  if (!chat_set || !msg_set) {
    print_subcommand_help("msg", "reactions");
    return fail(ExitCode::Usage,
                "Usage: grm msg reactions [-n|--limit <N>] [--emoji <emoji>] "
                "<chat_id> <message_id>");
  }

  if (auto auth = ensure_authenticated(); !auth) {
    return std::unexpected(auth.error());
  }
  ensure_chat_loaded(chat_id);

  const std::string payload =
      payloads::build_get_message_added_reactions_payload(
          chat_id, message_id, emoji, 0, offset, limit);
  auto res = client_->send_request("getMessageAddedReactions", payload, 10.0);
  if (!res) {
    return fail(ExitCode::TdError,
                "Failed to fetch message reactions: " + res.error());
  }

  const int64_t total_count = res->get_int("total_count").value_or(0);
  const std::string next_offset = res->get_string("next_offset").value_or("");
  const auto reactions = res->get_array("reactions");

  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(chat_id), true},
      {"message_id", std::to_string(message_id), true},
      {"total_count", std::to_string(total_count), true},
  };
  if (!next_offset.empty()) {
    details.push_back({"next_offset", next_offset, false});
  }
  for (size_t idx = 0; idx < reactions.size(); ++idx) {
    const auto &r = reactions[idx];
    const auto rtype = r.get_object("type");
    const std::string rlabel =
        rtype ? extract_reaction_label(*rtype) : "unknown";
    const SenderInfo sender = resolve_sender_info(r);
    const int64_t rdate = r.get_int("date").value_or(0);
    details.push_back({
        std::format("reaction_{}", idx),
        std::format("{} by {} ({})", rlabel, sender.chosen_name,
                    format_timestamp_iso(rdate)),
        false,
    });
  }

  fmt::MutationResult out;
  out.status = "success";
  out.action = "msg.reactions";
  out.message = std::format("{} reaction(s) on message {} (total {})",
                            reactions.size(), message_id, total_count);
  out.details = std::move(details);
  fmt::Formatter::print_mutation_result(out, make_render_options(options_),
                                        std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_msg_scheduled(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "scheduled");
    return 0;
  }

  int64_t chat_id = 0;
  bool chat_set = false;
  bool end_of_options = false;
  for (const auto &raw_arg : args) {
    const std::string_view arg(raw_arg);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && arg.starts_with('-') &&
        !parse_int64(arg).has_value()) {
      return fail(ExitCode::Usage, "Unknown option: " + raw_arg);
    }
    if (!chat_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return fail(ExitCode::Usage, "Invalid chat ID: " + raw_arg);
      }
      chat_id = *cid;
      chat_set = true;
    } else {
      return fail(ExitCode::Usage, "Unexpected extra argument: " + raw_arg);
    }
  }

  if (!chat_set) {
    print_subcommand_help("msg", "scheduled");
    return fail(ExitCode::Usage, "Usage: grm msg scheduled <chat_id>");
  }

  if (auto auth = ensure_authenticated(); !auth) {
    return std::unexpected(auth.error());
  }
  ensure_chat_loaded(chat_id);

  const std::string payload =
      payloads::build_get_chat_scheduled_messages_payload(chat_id);
  auto res = client_->send_request("getChatScheduledMessages", payload, 10.0);
  if (!res) {
    return fail(ExitCode::TdError,
                "Failed to fetch scheduled messages: " + res.error());
  }

  std::vector<fmt::MessageItem> items;
  for (const auto &m : res->get_array("messages")) {
    const SenderInfo sender = resolve_sender_info(m);
    std::string text = extract_message_text(m);
    items.push_back(
        build_message_item(m, {chat_id, 0}, sender, std::move(text)));
  }

  sort_and_dedup_messages(items);
  fmt::Formatter::render(items, "msg.scheduled", make_render_options(options_),
                         std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_msg_read(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "read");
    return 0;
  }

  int64_t chat_id = 0;
  bool chat_set = false;
  std::vector<int64_t> message_ids;
  bool end_of_options = false;

  for (const auto &raw_arg : args) {
    const std::string_view arg(raw_arg);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && arg.starts_with('-') &&
        !parse_int64(arg).has_value()) {
      return fail(ExitCode::Usage, "Unknown option: " + raw_arg);
    }
    if (!chat_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return fail(ExitCode::Usage, "Invalid chat ID: " + raw_arg);
      }
      chat_id = *cid;
      chat_set = true;
    } else {
      auto mid = parse_int64(arg);
      if (!mid) {
        return fail(ExitCode::Usage, "Invalid message ID: " + raw_arg);
      }
      message_ids.push_back(*mid);
    }
  }

  if (!chat_set || message_ids.empty()) {
    print_subcommand_help("msg", "read");
    return fail(ExitCode::Usage,
                "Usage: grm msg read <chat_id> <message_ids...>");
  }

  if (!options_.dry_run) {
    if (auto auth = ensure_authenticated(); !auth) {
      return std::unexpected(auth.error());
    }
    ensure_chat_loaded(chat_id);

    const std::string view_payload =
        payloads::build_view_messages_payload(chat_id, message_ids, true);
    auto res = client_->send_request("viewMessages", view_payload, 5.0);
    if (!res) {
      return fail(ExitCode::TdError,
                  "Failed to mark messages as read: " + res.error());
    }
    const std::string close_payload =
        payloads::build_close_chat_payload(chat_id);
    [[maybe_unused]] auto closed =
        client_->send_request("closeChat", close_payload, 5.0);
  }

  fmt::MutationResult out;
  out.status = options_.dry_run ? "dry_run" : "success";
  out.action = "msg.read";
  out.dry_run = options_.dry_run;
  out.message = options_.dry_run
                    ? std::format("Would mark {} message(s) as read in chat {}",
                                  message_ids.size(), chat_id)
                    : std::format("Marked {} message(s) as read in chat {}",
                                  message_ids.size(), chat_id);
  out.details = {
      {"chat_id", std::to_string(chat_id), true},
      {"message_ids", "[" + format_int64_list(message_ids, ",") + "]", true},
  };
  fmt::Formatter::print_mutation_result(out, make_render_options(options_),
                                        std::cout);
  return 0;
}

namespace {

struct MsgDraftOptions {
  int64_t chat_id{0};
  bool chat_set{false};
  int64_t topic_id{0};
  int64_t reply_to_message_id{0};
  bool clear{false};
  bool use_stdin{false};
  std::string parse_mode{"markdown"};
  std::string draft_text;
};

std::expected<MsgDraftOptions, CommandError>
parse_msg_draft_args(const std::vector<std::string> &args) {
  MsgDraftOptions opts;
  bool end_of_options = false;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && arg == "--clear") {
      opts.clear = true;
    } else if ((!end_of_options && arg == "--stdin") ||
               (opts.chat_set && arg == "-" && opts.draft_text.empty())) {
      opts.use_stdin = true;
    } else if (!end_of_options && (arg == "-t" || arg == "--topic")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + args[i]});
      }
      auto tid = parse_int64(args[++i]);
      if (!tid) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Invalid topic ID: " + args[i]});
      }
      opts.topic_id = *tid;
    } else if (!end_of_options && arg.starts_with("--topic=")) {
      auto tid = parse_int64(arg.substr(8));
      if (!tid) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid topic ID: " + std::string(arg.substr(8)),
        });
      }
      opts.topic_id = *tid;
    } else if (!end_of_options && (arg == "-r" || arg == "--reply-to")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + args[i]});
      }
      auto rid = parse_int64(args[++i]);
      if (!rid) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid reply-to message ID: " + args[i],
        });
      }
      opts.reply_to_message_id = *rid;
    } else if (!end_of_options && arg.starts_with("--reply-to=")) {
      auto rid = parse_int64(arg.substr(11));
      if (!rid) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid reply-to message ID: " + std::string(arg.substr(11)),
        });
      }
      opts.reply_to_message_id = *rid;
    } else if (!end_of_options && arg == "--parse-mode") {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for --parse-mode"});
      }
      if (!is_valid_parse_mode(args[++i])) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Invalid parse mode: " + args[i]});
      }
      opts.parse_mode = normalize_parse_mode(args[i]);
    } else if (!end_of_options && arg.starts_with("--parse-mode=")) {
      const std::string_view val = arg.substr(13);
      if (!is_valid_parse_mode(val)) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid parse mode: " + std::string(val),
        });
      }
      opts.parse_mode = normalize_parse_mode(val);
    } else if (!end_of_options &&
               (arg.starts_with("--") ||
                (arg.size() >= 2 && arg[0] == '-' &&
                 std::isalpha(static_cast<unsigned char>(arg[1])) != 0))) {
      return std::unexpected(
          CommandError{ExitCode::Usage, "Unknown option: " + args[i]});
    } else if (!opts.chat_set && arg != "-") {
      auto cid = parse_int64(arg);
      if (!cid) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Invalid chat ID: " + args[i]});
      }
      opts.chat_id = *cid;
      opts.chat_set = true;
    } else if (opts.draft_text.empty()) {
      opts.draft_text = std::string(arg);
    } else {
      return std::unexpected(CommandError{
          ExitCode::Usage,
          "Unexpected extra argument: " + args[i],
      });
    }
  }

  if (opts.use_stdin && !opts.draft_text.empty()) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "Cannot specify both --stdin/- and positional draft text.",
    });
  }
  return opts;
}

std::expected<std::string, CommandError>
build_msg_draft_payload(const MsgDraftOptions &opts,
                        const TdParseTextFn &parse_text) {
  if (opts.clear) {
    return payloads::build_clear_chat_draft_message_payload(opts.chat_id,
                                                            opts.topic_id);
  }
  auto formatted = format_input_text_json(
      {opts.draft_text, opts.parse_mode, false}, parse_text);
  if (!formatted) {
    return std::unexpected(CommandError{
        ExitCode::TdError,
        "Failed to format draft text: " + formatted.error(),
    });
  }
  return payloads::build_set_chat_draft_message_payload(
      opts.chat_id, *formatted, {opts.topic_id, opts.reply_to_message_id});
}

} // namespace

std::expected<int, std::string>
App::cmd_msg_draft(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "draft");
    return 0;
  }

  auto parsed = parse_msg_draft_args(args);
  if (!parsed) {
    return fail(parsed.error().code, parsed.error().message);
  }

  MsgDraftOptions opts = std::move(*parsed);
  if (opts.use_stdin) {
    opts.draft_text = read_stream_text(std::cin);
  }

  if (!opts.chat_set || (!opts.clear && opts.draft_text.empty()) ||
      (opts.clear && !opts.draft_text.empty())) {
    print_subcommand_help("msg", "draft");
    return fail(ExitCode::Usage,
                "Usage: grm msg draft [-t|--topic <id>] [-r|--reply-to <id>] "
                "[--parse-mode <mode>] [--clear] <chat_id> [\"<text>\"|-]");
  }

  if (!options_.dry_run) {
    if (auto auth = ensure_authenticated(); !auth) {
      return std::unexpected(auth.error());
    }
    ensure_chat_loaded(opts.chat_id);

    const TdParseTextFn parse_text = [this](const std::string &input,
                                            const std::string &mode) {
      return parse_formatted_text(input, mode);
    };
    auto payload = build_msg_draft_payload(opts, parse_text);
    if (!payload) {
      return fail(payload.error().code, payload.error().message);
    }

    auto res = client_->send_request("setChatDraftMessage", *payload, 5.0);
    if (!res) {
      return fail(ExitCode::TdError,
                  "Failed to update draft message: " + res.error());
    }
  }

  fmt::MutationResult out;
  out.status = options_.dry_run ? "dry_run" : "success";
  out.action = "msg.draft";
  out.dry_run = options_.dry_run;
  if (opts.clear) {
    out.message =
        options_.dry_run
            ? std::format("Would clear draft in chat {}", opts.chat_id)
            : std::format("Cleared draft in chat {}", opts.chat_id);
  } else {
    out.message = options_.dry_run
                      ? std::format("Would set draft in chat {}", opts.chat_id)
                      : std::format("Updated draft in chat {}", opts.chat_id);
  }
  out.details = {
      {"chat_id", std::to_string(opts.chat_id), true},
      {"topic_id", std::to_string(opts.topic_id), true},
      {"cleared", opts.clear ? "true" : "false", true},
  };
  fmt::Formatter::print_mutation_result(out, make_render_options(options_),
                                        std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_msg_link(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("msg", "link");
    return 0;
  }

  bool in_thread = false;
  bool for_album = false;
  int64_t chat_id = 0;
  int64_t message_id = 0;
  bool chat_set = false;
  bool msg_set = false;
  bool end_of_options = false;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && arg == "--thread") {
      in_thread = true;
    } else if (!end_of_options && (arg == "-t" || arg == "--topic")) {
      if (i + 1 >= args.size()) {
        return fail(ExitCode::Usage, "Missing value for " + args[i]);
      }
      auto tid = parse_int64(args[++i]);
      if (!tid || *tid <= 0) {
        return fail(ExitCode::Usage, "Invalid topic ID: " + args[i]);
      }
      in_thread = true;
    } else if (!end_of_options && arg.starts_with("--topic=")) {
      auto tid = parse_int64(arg.substr(8));
      if (!tid || *tid <= 0) {
        return fail(ExitCode::Usage,
                    "Invalid topic ID: " + std::string(arg.substr(8)));
      }
      in_thread = true;
    } else if (!end_of_options && arg == "--album") {
      for_album = true;
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return fail(ExitCode::Usage, "Unknown option: " + args[i]);
    } else if (!chat_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return fail(ExitCode::Usage, "Invalid chat ID: " + args[i]);
      }
      chat_id = *cid;
      chat_set = true;
    } else if (!msg_set) {
      auto mid = parse_int64(arg);
      if (!mid) {
        return fail(ExitCode::Usage, "Invalid message ID: " + args[i]);
      }
      message_id = *mid;
      msg_set = true;
    } else {
      return fail(ExitCode::Usage, "Unexpected extra argument: " + args[i]);
    }
  }

  if (!chat_set || !msg_set) {
    print_subcommand_help("msg", "link");
    return fail(ExitCode::Usage,
                "Usage: grm msg link [--thread] [--album] <chat_id> "
                "<message_id>");
  }

  if (auto auth = ensure_authenticated(); !auth) {
    return std::unexpected(auth.error());
  }
  ensure_chat_loaded(chat_id);

  const std::string payload = payloads::build_get_message_link_payload(
      {chat_id, message_id, for_album, in_thread});
  auto res = client_->send_request("getMessageLink", payload, 5.0);
  if (!res) {
    return fail(ExitCode::TdError,
                "Failed to get message link: " + res.error());
  }

  const std::string link = res->get_string("link").value_or("");
  const bool is_public = res->get_bool("is_public").value_or(false);

  fmt::MutationResult out;
  out.status = "success";
  out.action = "msg.link";
  out.message = link;
  out.details = {
      {"chat_id", std::to_string(chat_id), true},
      {"message_id", std::to_string(message_id), true},
      {"link", link, false},
      {"is_public", is_public ? "true" : "false", true},
  };
  fmt::Formatter::print_mutation_result(out, make_render_options(options_),
                                        std::cout);
  return 0;
}

} // namespace grm
