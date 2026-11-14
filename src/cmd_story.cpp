#include "grm/cmd_story.hpp"
#include "grm/app.hpp"
#include "grm/command_specs.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/logger.hpp"
#include "grm/string_utils.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <condition_variable>
#include <filesystem>
#include <format>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unistd.h>
#include <unordered_set>
#include <vector>

namespace grm {

static std::string safe_absolute_path(const std::string &raw_path) {
  std::error_code ec;
  std::filesystem::path abs =
      std::filesystem::absolute(std::filesystem::path(raw_path), ec);
  return ec ? raw_path : abs.string();
}

static std::string_view extract_story_content_type(const JsonValue &story_obj) {
  auto content_obj = story_obj.get_object("content");
  if (!content_obj) {
    return "Unknown";
  }
  const std::string ctype = content_obj->get_string("@type").value_or("");
  if (ctype == "storyContentPhoto") {
    return "Photo";
  }
  if (ctype == "storyContentVideo") {
    return "Video";
  }
  if (ctype == "storyContentLive") {
    return "Live";
  }
  return "Unsupported";
}

static std::string format_reaction_type_label(const JsonValue &rx_obj) {
  const std::string rtype = rx_obj.get_string("@type").value_or("");
  if (rtype == "reactionTypeCustomEmoji") {
    if (auto ce_str = rx_obj.get_string("custom_emoji_id")) {
      return "custom:" + *ce_str;
    }
    if (auto ce_num = rx_obj.get_int("custom_emoji_id")) {
      return "custom:" + std::to_string(*ce_num);
    }
    return "custom";
  }
  if (rtype == "reactionTypePaid") {
    return "paid";
  }
  if (auto emoji = rx_obj.get_string("emoji"); emoji && !emoji->empty()) {
    return *emoji;
  }
  if (auto ce_str = rx_obj.get_string("custom_emoji_id")) {
    return "custom:" + *ce_str;
  }
  if (auto ce_num = rx_obj.get_int("custom_emoji_id")) {
    return "custom:" + std::to_string(*ce_num);
  }
  return {};
}

static std::expected<int64_t, std::string>
resolve_story_target_chat_id(TdClient &client, int64_t explicit_chat_id) {
  if (explicit_chat_id != 0) {
    return explicit_chat_id;
  }
  auto me_res = client.send_request("getMe", "{}", 10.0);
  if (!me_res) {
    return std::unexpected("Failed to resolve current user profile: " +
                           me_res.error());
  }
  int64_t uid = me_res->get_int("id").value_or(0);
  if (uid == 0) {
    return std::unexpected("Failed to extract user ID from getMe response");
  }
  return uid;
}

std::string sanitize_single_line_caption(std::string_view text) {
  std::string result;
  result.reserve(text.size());
  bool in_space = false;
  for (char c : text) {
    if (c == '\r' || c == '\n' || c == '\t' || c == ' ') {
      if (!in_space && !result.empty()) {
        result.push_back(' ');
        in_space = true;
      }
    } else {
      result.push_back(c);
      in_space = false;
    }
  }
  while (!result.empty() && result.back() == ' ') {
    result.pop_back();
  }
  return result;
}

static size_t utf8_char_count(std::string_view text) {
  size_t count = 0;
  for (char ch : text) {
    auto c = static_cast<unsigned int>(static_cast<unsigned char>(ch));
    if ((c & 0xC0U) != 0x80U) {
      count++;
    }
  }
  return count;
}

std::string truncate_utf8(std::string_view text, size_t max_chars) {
  if (utf8_char_count(text) <= max_chars + 3) {
    return std::string(text);
  }
  size_t char_count = 0;
  size_t byte_idx = 0;
  while (byte_idx < text.size() && char_count < max_chars) {
    auto c =
        static_cast<unsigned int>(static_cast<unsigned char>(text[byte_idx]));
    size_t char_len = 1;
    if ((c & 0x80U) == 0U) {
      char_len = 1;
    } else if ((c & 0xE0U) == 0xC0U) {
      char_len = 2;
    } else if ((c & 0xF0U) == 0xE0U) {
      char_len = 3;
    } else if ((c & 0xF8U) == 0xF0U) {
      char_len = 4;
    }
    if (byte_idx + char_len > text.size()) {
      break;
    }
    byte_idx += char_len;
    char_count++;
  }
  return std::string(text.substr(0, byte_idx)) + "...";
}

std::expected<int32_t, std::string> parse_period_string(std::string_view str) {
  if (str.empty()) {
    return 86400;
  }
  if (str == "6h" || str == "6" || str == "21600") {
    return 21600;
  }
  if (str == "12h" || str == "12" || str == "43200") {
    return 43200;
  }
  if (str == "24h" || str == "1d" || str == "24" || str == "86400") {
    return 86400;
  }
  if (str == "48h" || str == "2d" || str == "48" || str == "172800") {
    return 172800;
  }
  auto parsed = parse_int32(str);
  if (parsed && (*parsed == 21600 || *parsed == 43200 || *parsed == 86400 ||
                 *parsed == 172800)) {
    return *parsed;
  }
  return std::unexpected(
      "Invalid story period: " + std::string(str) +
      ". Supported: 6h (21600s), 12h (43200s), 24h (86400s), 48h (172800s)");
}

bool parse_story_post_args(const std::vector<std::string> &args,
                           StoryPostOptions &opts, std::string &err) {
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "-p" || arg == "--photo") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      opts.photo_path = args[++i];
    } else if (arg.starts_with("--photo=")) {
      opts.photo_path = arg.substr(8);
    } else if (arg == "-v" || arg == "--video") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      opts.video_path = args[++i];
    } else if (arg.starts_with("--video=")) {
      opts.video_path = arg.substr(8);
    } else if (arg == "-f" || arg == "--file") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      const std::string &fpath = args[++i];
      std::string ext;
      if (auto dot = fpath.rfind('.'); dot != std::string::npos) {
        ext = fpath.substr(dot);
        std::ranges::transform(ext, ext.begin(), [](unsigned char c) {
          return static_cast<char>(std::tolower(c));
        });
      }
      if (ext == ".mp4" || ext == ".mov" || ext == ".avi" || ext == ".mkv" ||
          ext == ".webm" || ext == ".m4v" || ext == ".3gp") {
        opts.video_path = fpath;
      } else {
        opts.photo_path = fpath;
      }
    } else if (arg.starts_with("--file=")) {
      std::string fpath = arg.substr(7);
      std::string ext;
      if (auto dot = fpath.rfind('.'); dot != std::string::npos) {
        ext = fpath.substr(dot);
        std::ranges::transform(ext, ext.begin(), [](unsigned char c) {
          return static_cast<char>(std::tolower(c));
        });
      }
      if (ext == ".mp4" || ext == ".mov" || ext == ".avi" || ext == ".mkv" ||
          ext == ".webm" || ext == ".m4v" || ext == ".3gp") {
        opts.video_path = fpath;
      } else {
        opts.photo_path = fpath;
      }
    } else if (arg == "-c" || arg == "--caption") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      opts.caption = args[++i];
    } else if (arg.starts_with("--caption=")) {
      opts.caption = arg.substr(10);
    } else if (arg == "-l" || arg == "--link") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      opts.link_url = args[++i];
    } else if (arg.starts_with("--link=")) {
      opts.link_url = arg.substr(7);
    } else if (arg == "-r" || arg == "--reaction") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      opts.reaction_emoji = args[++i];
    } else if (arg.starts_with("--reaction=")) {
      opts.reaction_emoji = arg.substr(11);
    } else if (arg == "--privacy") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      opts.privacy = args[++i];
    } else if (arg.starts_with("--privacy=")) {
      opts.privacy = arg.substr(10);
    } else if (arg == "--period") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      auto p = parse_period_string(args[++i]);
      if (!p) {
        err = p.error();
        return false;
      }
      opts.active_period = *p;
    } else if (arg.starts_with("--period=")) {
      auto p = parse_period_string(arg.substr(9));
      if (!p) {
        err = p.error();
        return false;
      }
      opts.active_period = *p;
    } else if (arg == "--pinned") {
      opts.is_pinned = true;
    } else if (arg == "--protect") {
      opts.protect_content = true;
    } else if (arg == "-C" || arg == "--chat") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      auto chat_res = parse_int64(args[++i]);
      if (!chat_res) {
        err = chat_res.error();
        return false;
      }
      opts.chat_id = *chat_res;
    } else if (arg.starts_with("--chat=")) {
      auto chat_res = parse_int64(arg.substr(7));
      if (!chat_res) {
        err = chat_res.error();
        return false;
      }
      opts.chat_id = *chat_res;
    } else if (arg == "-h" || arg == "--help") {
      return false;
    } else {
      err = "Unknown option: " + arg;
      return false;
    }
  }

  if (opts.photo_path.empty() && opts.video_path.empty()) {
    err = "Either --photo <path>, --video <path>, or --file <path> must be "
          "specified";
    return false;
  }
  if (!opts.photo_path.empty() && !opts.video_path.empty()) {
    err = "Cannot specify both --photo and --video simultaneously";
    return false;
  }
  if (opts.privacy != "everyone" && opts.privacy != "contacts" &&
      opts.privacy != "close_friends") {
    err = "Invalid privacy setting: '" + opts.privacy +
          "'. Expected: everyone, contacts, close_friends";
    return false;
  }

  return true;
}

bool parse_story_ls_args(const std::vector<std::string> &args,
                         StoryListOptions &opts, std::string &err) {
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "-C" || arg == "--chat") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      auto chat_res = parse_int64(args[++i]);
      if (!chat_res) {
        err = chat_res.error();
        return false;
      }
      opts.chat_id = *chat_res;
    } else if (arg.starts_with("--chat=")) {
      auto chat_res = parse_int64(arg.substr(7));
      if (!chat_res) {
        err = chat_res.error();
        return false;
      }
      opts.chat_id = *chat_res;
    } else if (arg == "-n" || arg == "--limit") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      auto lim = parse_int32(args[++i]);
      if (!lim || *lim <= 0) {
        err = "Invalid limit: " + args[i];
        return false;
      }
      opts.limit = *lim;
    } else if (arg.starts_with("--limit=")) {
      auto lim = parse_int32(arg.substr(8));
      if (!lim || *lim <= 0) {
        err = "Invalid limit: " + arg.substr(8);
        return false;
      }
      opts.limit = *lim;
    } else if (arg == "-p" || arg == "--pinned" || arg == "--posts") {
      opts.pinned = true;
    } else if (arg == "-a" || arg == "--archived") {
      opts.archived = true;
    } else if (arg == "-A" || arg == "--all") {
      opts.all = true;
    } else if (arg == "-h" || arg == "--help") {
      return false;
    } else {
      err = "Unknown option: " + arg;
      return false;
    }
  }
  return true;
}

bool parse_story_edit_args(const std::vector<std::string> &args,
                           StoryEditOptions &opts, std::string &err) {
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "-s" || arg == "--story-id") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      auto sid = parse_int32(args[++i]);
      if (!sid || *sid <= 0) {
        err = "Invalid story ID: " + args[i];
        return false;
      }
      opts.story_id = *sid;
    } else if (arg.starts_with("--story-id=")) {
      auto sid = parse_int32(arg.substr(11));
      if (!sid || *sid <= 0) {
        err = "Invalid story ID: " + arg.substr(11);
        return false;
      }
      opts.story_id = *sid;
    } else if (arg == "-p" || arg == "--photo") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      opts.photo_path = args[++i];
    } else if (arg.starts_with("--photo=")) {
      opts.photo_path = arg.substr(8);
    } else if (arg == "-v" || arg == "--video") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      opts.video_path = args[++i];
    } else if (arg.starts_with("--video=")) {
      opts.video_path = arg.substr(8);
    } else if (arg == "-c" || arg == "--caption") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      opts.caption = args[++i];
      opts.has_caption = true;
    } else if (arg.starts_with("--caption=")) {
      opts.caption = arg.substr(10);
      opts.has_caption = true;
    } else if (arg == "-l" || arg == "--link") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      opts.link_url = args[++i];
      opts.has_areas = true;
    } else if (arg.starts_with("--link=")) {
      opts.link_url = arg.substr(7);
      opts.has_areas = true;
    } else if (arg == "-r" || arg == "--reaction") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      opts.reaction_emoji = args[++i];
      opts.has_areas = true;
    } else if (arg.starts_with("--reaction=")) {
      opts.reaction_emoji = arg.substr(11);
      opts.has_areas = true;
    } else if (arg == "-C" || arg == "--chat") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      auto chat_res = parse_int64(args[++i]);
      if (!chat_res) {
        err = chat_res.error();
        return false;
      }
      opts.chat_id = *chat_res;
    } else if (arg.starts_with("--chat=")) {
      auto chat_res = parse_int64(arg.substr(7));
      if (!chat_res) {
        err = chat_res.error();
        return false;
      }
      opts.chat_id = *chat_res;
    } else if (arg == "-h" || arg == "--help") {
      return false;
    } else {
      err = "Unknown option: " + arg;
      return false;
    }
  }

  if (opts.story_id <= 0) {
    err = "Missing required option: --story-id <id>";
    return false;
  }
  if (!opts.photo_path.empty() && !opts.video_path.empty()) {
    err = "Cannot specify both --photo and --video";
    return false;
  }
  if (opts.photo_path.empty() && opts.video_path.empty() && !opts.has_caption &&
      !opts.has_areas) {
    err =
        "Must specify at least one of --photo, --video, --caption, --link, or "
        "--reaction to edit";
    return false;
  }
  if (opts.has_areas && opts.photo_path.empty() && opts.video_path.empty()) {
    err = "TDLib requires changing media (--photo or --video) when editing "
          "clickable areas (--link or --reaction)";
    return false;
  }

  return true;
}

bool parse_story_delete_args(const std::vector<std::string> &args,
                             StoryDeleteOptions &opts, std::string &err) {
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "-s" || arg == "--story-id") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      auto sid = parse_int32(args[++i]);
      if (!sid || *sid <= 0) {
        err = "Invalid story ID: " + args[i];
        return false;
      }
      opts.story_id = *sid;
    } else if (arg.starts_with("--story-id=")) {
      auto sid = parse_int32(arg.substr(11));
      if (!sid || *sid <= 0) {
        err = "Invalid story ID: " + arg.substr(11);
        return false;
      }
      opts.story_id = *sid;
    } else if (arg == "-C" || arg == "--chat") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      auto chat_res = parse_int64(args[++i]);
      if (!chat_res) {
        err = chat_res.error();
        return false;
      }
      opts.chat_id = *chat_res;
    } else if (arg.starts_with("--chat=")) {
      auto chat_res = parse_int64(arg.substr(7));
      if (!chat_res) {
        err = chat_res.error();
        return false;
      }
      opts.chat_id = *chat_res;
    } else if (arg == "-h" || arg == "--help") {
      return false;
    } else if (opts.story_id == 0) {
      auto sid = parse_int32(arg);
      if (sid && *sid > 0) {
        opts.story_id = *sid;
      } else {
        err = "Unknown option: " + arg;
        return false;
      }
    } else {
      err = "Unknown option: " + arg;
      return false;
    }
  }

  if (opts.story_id <= 0) {
    err = "Missing required option: --story-id <id>";
    return false;
  }
  return true;
}

bool parse_story_info_args(const std::vector<std::string> &args,
                           StoryInfoOptions &opts, std::string &err) {
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "-s" || arg == "--story-id") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      auto sid = parse_int32(args[++i]);
      if (!sid || *sid <= 0) {
        err = "Invalid story ID: " + args[i];
        return false;
      }
      opts.story_id = *sid;
    } else if (arg.starts_with("--story-id=")) {
      auto sid = parse_int32(arg.substr(11));
      if (!sid || *sid <= 0) {
        err = "Invalid story ID: " + arg.substr(11);
        return false;
      }
      opts.story_id = *sid;
    } else if (arg == "-C" || arg == "--chat") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      auto chat_res = parse_int64(args[++i]);
      if (!chat_res) {
        err = chat_res.error();
        return false;
      }
      opts.chat_id = *chat_res;
    } else if (arg.starts_with("--chat=")) {
      auto chat_res = parse_int64(arg.substr(7));
      if (!chat_res) {
        err = chat_res.error();
        return false;
      }
      opts.chat_id = *chat_res;
    } else if (arg == "-h" || arg == "--help") {
      return false;
    } else if (opts.story_id == 0) {
      auto sid = parse_int32(arg);
      if (sid && *sid > 0) {
        opts.story_id = *sid;
      } else {
        err = "Unknown option: " + arg;
        return false;
      }
    } else {
      err = "Unknown option: " + arg;
      return false;
    }
  }

  if (opts.story_id <= 0) {
    err = "Missing required option: --story-id <id>";
    return false;
  }
  return true;
}

bool parse_story_viewers_args(const std::vector<std::string> &args,
                              StoryViewersOptions &opts, std::string &err) {
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "-s" || arg == "--story-id") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      auto sid = parse_int32(args[++i]);
      if (!sid || *sid <= 0) {
        err = "Invalid story ID: " + args[i];
        return false;
      }
      opts.story_id = *sid;
    } else if (arg.starts_with("--story-id=")) {
      auto sid = parse_int32(arg.substr(11));
      if (!sid || *sid <= 0) {
        err = "Invalid story ID: " + arg.substr(11);
        return false;
      }
      opts.story_id = *sid;
    } else if (arg == "-n" || arg == "--limit") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      auto lim = parse_int32(args[++i]);
      if (!lim || *lim <= 0) {
        err = "Invalid limit: " + args[i];
        return false;
      }
      opts.limit = *lim;
    } else if (arg.starts_with("--limit=")) {
      auto lim = parse_int32(arg.substr(8));
      if (!lim || *lim <= 0) {
        err = "Invalid limit: " + arg.substr(8);
        return false;
      }
      opts.limit = *lim;
    } else if (arg == "-q" || arg == "--query") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      opts.query = args[++i];
    } else if (arg.starts_with("--query=")) {
      opts.query = arg.substr(8);
    } else if (arg == "-C" || arg == "--chat" || arg.starts_with("--chat=")) {
      err = "Option --chat is not supported for 'story viewers' (TDLib "
            "getStoryInteractions only supports personal stories)";
      return false;
    } else if (arg == "-h" || arg == "--help") {
      return false;
    } else if (opts.story_id == 0) {
      auto sid = parse_int32(arg);
      if (sid && *sid > 0) {
        opts.story_id = *sid;
      } else {
        err = "Unknown option: " + arg;
        return false;
      }
    } else {
      err = "Unknown option: " + arg;
      return false;
    }
  }

  if (opts.story_id <= 0) {
    err = "Missing required option: --story-id <id>";
    return false;
  }
  return true;
}

bool parse_story_pin_args(const std::vector<std::string> &args,
                          StoryPinOptions &opts, std::string &err,
                          bool default_pinned) {
  opts.is_pinned = default_pinned;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "-s" || arg == "--story-id") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      auto sid = parse_int32(args[++i]);
      if (!sid || *sid <= 0) {
        err = "Invalid story ID: " + args[i];
        return false;
      }
      opts.story_id = *sid;
    } else if (arg.starts_with("--story-id=")) {
      auto sid = parse_int32(arg.substr(11));
      if (!sid || *sid <= 0) {
        err = "Invalid story ID: " + arg.substr(11);
        return false;
      }
      opts.story_id = *sid;
    } else if (arg == "-C" || arg == "--chat") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      auto chat_res = parse_int64(args[++i]);
      if (!chat_res) {
        err = chat_res.error();
        return false;
      }
      opts.chat_id = *chat_res;
    } else if (arg.starts_with("--chat=")) {
      auto chat_res = parse_int64(arg.substr(7));
      if (!chat_res) {
        err = chat_res.error();
        return false;
      }
      opts.chat_id = *chat_res;
    } else if (arg == "-h" || arg == "--help") {
      return false;
    } else if (opts.story_id == 0) {
      auto sid = parse_int32(arg);
      if (sid && *sid > 0) {
        opts.story_id = *sid;
      } else {
        err = "Unknown option: " + arg;
        return false;
      }
    } else {
      err = "Unknown option: " + arg;
      return false;
    }
  }

  if (opts.story_id <= 0) {
    err = "Missing required option: --story-id <id>";
    return false;
  }
  return true;
}

bool parse_story_react_args(const std::vector<std::string> &args,
                            StoryReactOptions &opts, std::string &err) {
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "-s" || arg == "--story-id") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      auto sid = parse_int32(args[++i]);
      if (!sid || *sid <= 0) {
        err = "Invalid story ID: " + args[i];
        return false;
      }
      opts.story_id = *sid;
    } else if (arg.starts_with("--story-id=")) {
      auto sid = parse_int32(arg.substr(11));
      if (!sid || *sid <= 0) {
        err = "Invalid story ID: " + arg.substr(11);
        return false;
      }
      opts.story_id = *sid;
    } else if (arg == "-e" || arg == "--emoji") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      opts.emoji = args[++i];
    } else if (arg.starts_with("--emoji=")) {
      opts.emoji = arg.substr(8);
    } else if (arg == "-C" || arg == "--chat") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      auto chat_res = parse_int64(args[++i]);
      if (!chat_res) {
        err = chat_res.error();
        return false;
      }
      opts.chat_id = *chat_res;
    } else if (arg.starts_with("--chat=")) {
      auto chat_res = parse_int64(arg.substr(7));
      if (!chat_res) {
        err = chat_res.error();
        return false;
      }
      opts.chat_id = *chat_res;
    } else if (arg == "-h" || arg == "--help") {
      return false;
    } else if (opts.story_id == 0) {
      auto sid = parse_int32(arg);
      if (sid && *sid > 0) {
        opts.story_id = *sid;
      } else {
        err = "Unknown option: " + arg;
        return false;
      }
    } else {
      err = "Unknown option: " + arg;
      return false;
    }
  }

  if (opts.story_id <= 0) {
    err = "Missing required option: --story-id <id>";
    return false;
  }
  return true;
}

bool parse_story_privacy_args(const std::vector<std::string> &args,
                              StoryPrivacyOptions &opts, std::string &err) {
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "-s" || arg == "--story-id") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      auto sid = parse_int32(args[++i]);
      if (!sid || *sid <= 0) {
        err = "Invalid story ID: " + args[i];
        return false;
      }
      opts.story_id = *sid;
    } else if (arg.starts_with("--story-id=")) {
      auto sid = parse_int32(arg.substr(11));
      if (!sid || *sid <= 0) {
        err = "Invalid story ID: " + arg.substr(11);
        return false;
      }
      opts.story_id = *sid;
    } else if (arg == "--privacy") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      opts.privacy = args[++i];
    } else if (arg.starts_with("--privacy=")) {
      opts.privacy = arg.substr(10);
    } else if (arg == "-C" || arg == "--chat" || arg.starts_with("--chat=")) {
      err = "Option --chat is not supported for 'story privacy' (TDLib "
            "setStoryPrivacySettings only supports personal stories)";
      return false;
    } else if (arg == "-h" || arg == "--help") {
      return false;
    } else if (opts.story_id == 0) {
      auto sid = parse_int32(arg);
      if (sid && *sid > 0) {
        opts.story_id = *sid;
      } else {
        err = "Unknown option: " + arg;
        return false;
      }
    } else {
      err = "Unknown option: " + arg;
      return false;
    }
  }

  if (opts.story_id <= 0) {
    err = "Missing required option: --story-id <id>";
    return false;
  }
  if (opts.privacy != "everyone" && opts.privacy != "contacts" &&
      opts.privacy != "close_friends") {
    err = "Invalid privacy setting: '" + opts.privacy +
          "'. Expected: everyone, contacts, close_friends";
    return false;
  }
  return true;
}

static std::string build_story_areas_json(const std::string &link_url,
                                          const std::string &reaction_emoji) {
  if (link_url.empty() && reaction_emoji.empty()) {
    return "null";
  }
  std::vector<std::string> areas_arr;
  if (!link_url.empty()) {
    areas_arr.push_back(std::format(
        R"({{
          "@type": "inputStoryArea",
          "position": {{
            "@type": "storyAreaPosition",
            "x_percentage": 50.0,
            "y_percentage": 75.0,
            "width_percentage": 70.0,
            "height_percentage": 8.0,
            "rotation_angle": 0.0,
            "corner_radius_percentage": 2.0
          }},
          "type": {{
            "@type": "inputStoryAreaTypeLink",
            "url": "{}"
          }}
        }})",
        escape_json_string(link_url)));
  }
  if (!reaction_emoji.empty()) {
    double y_pos = link_url.empty() ? 75.0 : 85.0;
    areas_arr.push_back(std::format(
        R"({{
          "@type": "inputStoryArea",
          "position": {{
            "@type": "storyAreaPosition",
            "x_percentage": 50.0,
            "y_percentage": {},
            "width_percentage": 25.0,
            "height_percentage": 8.0,
            "rotation_angle": 0.0,
            "corner_radius_percentage": 2.0
          }},
          "type": {{
            "@type": "inputStoryAreaTypeSuggestedReaction",
            "reaction_type": {{
              "@type": "reactionTypeEmoji",
              "emoji": "{}"
            }},
            "is_dark": false,
            "is_flipped": false
          }}
        }})",
        y_pos, escape_json_string(reaction_emoji)));
  }

  std::string joined;
  for (size_t i = 0; i < areas_arr.size(); ++i) {
    if (i > 0)
      joined += ',';
    joined += areas_arr[i];
  }

  return std::format(R"({{"@type":"inputStoryAreas","areas":[{}]}})", joined);
}

namespace {

struct InfoField {
  std::string key;
  std::string label;
  std::string value;
  bool raw_json{false};
};

struct StoryItem {
  int64_t id{0};
  int64_t date{0};
  bool is_pinned{false};
  std::string content_type{"Photo"};
  std::string caption;
};

struct StoryEditState {
  std::mutex mutex;
  std::condition_variable cv;
  bool edit_dispatched{false};
  bool completed{false};
  bool failed{false};
  int64_t story_id{0};
  int64_t chat_id{0};
  std::string error_message;
  JsonValue final_story_json;
};

[[nodiscard]] std::string to_lower_ascii(std::string_view input) {
  std::string out(input);
  for (char &ch : out) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return out;
}

[[nodiscard]] std::string_view privacy_to_tdlib_type(std::string_view privacy) {
  if (privacy == "contacts") {
    return "storyPrivacySettingsContacts";
  }
  if (privacy == "close_friends") {
    return "storyPrivacySettingsCloseFriends";
  }
  return "storyPrivacySettingsEveryone";
}

[[nodiscard]] std::string
build_story_content_json(const std::string &photo_path,
                         const std::string &video_path) {
  if (!photo_path.empty()) {
    const std::string abs_path = safe_absolute_path(photo_path);
    return std::format(
        R"({{"@type":"inputStoryContentPhoto","photo":{{"@type":"inputFileLocal","path":"{}"}},)"
        R"("added_sticker_file_ids":[],"is_animation":false}})",
        escape_json_string(abs_path));
  }
  if (!video_path.empty()) {
    const std::string abs_path = safe_absolute_path(video_path);
    return std::format(
        R"({{"@type":"inputStoryContentVideo","video":{{"@type":"inputFileLocal","path":"{}"}},)"
        R"("added_sticker_file_ids":[],"is_animation":false}})",
        escape_json_string(abs_path));
  }
  return "null";
}

[[nodiscard]] std::string
build_plain_formatted_text_json(std::string_view text) {
  return std::format(R"({{"@type":"formattedText","text":"{}","entities":[]}})",
                     escape_json_string(text));
}

[[nodiscard]] std::vector<InfoField>
filter_info_fields(const std::vector<InfoField> &fields,
                   const std::vector<std::string> &requested) {
  if (requested.empty()) {
    return fields;
  }
  std::vector<InfoField> filtered;
  filtered.reserve(requested.size());
  for (const auto &req : requested) {
    const std::string req_lower = to_lower_ascii(req);
    for (const auto &field : fields) {
      if (to_lower_ascii(field.key) == req_lower) {
        filtered.push_back(field);
        break;
      }
    }
  }
  return filtered;
}

void print_info_record(const std::vector<InfoField> &all_fields,
                       const CliOptions &opts, std::ostream &out) {
  const auto fields = filter_info_fields(all_fields, opts.fields);
  const fmt::OutputFormat resolved =
      fmt::resolve_format(opts.format, isatty(STDOUT_FILENO) == 1);

  if (resolved == fmt::OutputFormat::Json ||
      resolved == fmt::OutputFormat::JsonL) {
    const bool pretty = opts.pretty && resolved == fmt::OutputFormat::Json;
    out << '{';
    for (size_t i = 0; i < fields.size(); ++i) {
      if (i > 0) {
        out << ',';
      }
      if (pretty) {
        out << "\n  ";
      }
      out << '"' << escape_json_string(fields[i].key) << "\":";
      if (pretty) {
        out << ' ';
      }
      if (fields[i].raw_json) {
        out << fields[i].value;
      } else {
        out << '"' << escape_json_string(fields[i].value) << '"';
      }
    }
    if (pretty && !fields.empty()) {
      out << '\n';
    }
    out << "}\n";
    return;
  }

  if (resolved == fmt::OutputFormat::Csv) {
    for (size_t i = 0; i < fields.size(); ++i) {
      if (i > 0) {
        out << ',';
      }
      out << fmt::escape_csv_cell(fields[i].key);
    }
    out << '\n';
    for (size_t i = 0; i < fields.size(); ++i) {
      if (i > 0) {
        out << ',';
      }
      out << fmt::escape_csv_cell(fields[i].value);
    }
    out << '\n';
    return;
  }

  if (resolved == fmt::OutputFormat::Markdown) {
    out << "| Field | Value |\n| --- | --- |\n";
    for (const auto &f : fields) {
      out << "| " << fmt::escape_markdown_table_cell(f.label) << " | "
          << fmt::escape_markdown_table_cell(f.value) << " |\n";
    }
    return;
  }

  if (resolved == fmt::OutputFormat::Plain) {
    for (const auto &f : fields) {
      out << f.key << '=' << f.value << '\n';
    }
    return;
  }

  for (const auto &f : fields) {
    out << f.label << ": " << f.value << '\n';
  }
}

void print_story_rows(const std::vector<std::vector<InfoField>> &rows,
                      const CliOptions &opts, std::ostream &out,
                      std::string_view empty_msg) {
  const fmt::OutputFormat resolved =
      fmt::resolve_format(opts.format, isatty(STDOUT_FILENO) == 1);

  if (resolved == fmt::OutputFormat::Json) {
    out << '[';
    for (size_t r = 0; r < rows.size(); ++r) {
      if (r > 0) {
        out << ',';
      }
      if (opts.pretty) {
        out << "\n  ";
      }
      const auto fields = filter_info_fields(rows[r], opts.fields);
      out << '{';
      for (size_t c = 0; c < fields.size(); ++c) {
        if (c > 0) {
          out << ',';
        }
        out << '"' << escape_json_string(fields[c].key) << "\":";
        if (fields[c].raw_json) {
          out << fields[c].value;
        } else {
          out << '"' << escape_json_string(fields[c].value) << '"';
        }
      }
      out << '}';
    }
    if (opts.pretty && !rows.empty()) {
      out << '\n';
    }
    out << "]\n";
    return;
  }

  if (resolved == fmt::OutputFormat::JsonL) {
    for (const auto &row : rows) {
      const auto fields = filter_info_fields(row, opts.fields);
      out << '{';
      for (size_t c = 0; c < fields.size(); ++c) {
        if (c > 0) {
          out << ',';
        }
        out << '"' << escape_json_string(fields[c].key) << "\":";
        if (fields[c].raw_json) {
          out << fields[c].value;
        } else {
          out << '"' << escape_json_string(fields[c].value) << '"';
        }
      }
      out << "}\n";
    }
    return;
  }

  if (rows.empty()) {
    if (resolved == fmt::OutputFormat::Plain ||
        resolved == fmt::OutputFormat::Csv) {
      return;
    }
    out << empty_msg << '\n';
    return;
  }

  const auto header = filter_info_fields(rows.front(), opts.fields);
  if (resolved == fmt::OutputFormat::Csv) {
    for (size_t c = 0; c < header.size(); ++c) {
      if (c > 0) {
        out << ',';
      }
      out << fmt::escape_csv_cell(header[c].key);
    }
    out << '\n';
    for (const auto &row : rows) {
      const auto fields = filter_info_fields(row, opts.fields);
      for (size_t c = 0; c < fields.size(); ++c) {
        if (c > 0) {
          out << ',';
        }
        out << fmt::escape_csv_cell(fields[c].value);
      }
      out << '\n';
    }
    return;
  }

  if (resolved == fmt::OutputFormat::Markdown) {
    out << '|';
    for (const auto &col : header) {
      out << ' ' << fmt::escape_markdown_table_cell(col.label) << " |";
    }
    out << "\n|";
    for (size_t c = 0; c < header.size(); ++c) {
      out << " --- |";
    }
    out << '\n';
    for (const auto &row : rows) {
      const auto fields = filter_info_fields(row, opts.fields);
      out << '|';
      for (const auto &col : fields) {
        out << ' ' << fmt::escape_markdown_table_cell(col.value) << " |";
      }
      out << '\n';
    }
    return;
  }

  if (resolved == fmt::OutputFormat::Plain) {
    for (const auto &row : rows) {
      const auto fields = filter_info_fields(row, opts.fields);
      for (size_t c = 0; c < fields.size(); ++c) {
        if (c > 0) {
          out << '\t';
        }
        out << fields[c].value;
      }
      out << '\n';
    }
    return;
  }

  for (size_t c = 0; c < header.size(); ++c) {
    if (c > 0) {
      out << "  ";
    }
    out << std::format("{:<16}", header[c].label);
  }
  out << '\n' << std::string(78, '-') << '\n';
  for (const auto &row : rows) {
    const auto fields = filter_info_fields(row, opts.fields);
    for (size_t c = 0; c < fields.size(); ++c) {
      if (c > 0) {
        out << "  ";
      }
      out << std::format("{:<16}", fields[c].value);
    }
    out << '\n';
  }
}

void emit_story_mutation(const CliOptions &opts, std::string_view action,
                         std::string message,
                         std::vector<fmt::MutationField> details) {
  fmt::MutationResult result;
  result.status = opts.dry_run ? "dry_run" : "success";
  result.action = std::string(action);
  result.message = std::move(message);
  result.details = std::move(details);
  result.dry_run = opts.dry_run;
  fmt::Formatter::print_mutation_result(result, opts.format, opts.color_mode,
                                        std::cout, opts.pretty, opts.fields);
}

[[nodiscard]] bool extract_parse_mode(const std::vector<std::string> &args,
                                      std::vector<std::string> &clean_args,
                                      std::string &parse_mode,
                                      std::string &err) {
  parse_mode = "markdown";
  clean_args.reserve(args.size());
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (arg == "--parse-mode") {
      if (i + 1 >= args.size()) {
        err = "Missing value for --parse-mode";
        return false;
      }
      parse_mode = to_lower_ascii(args[++i]);
    } else if (arg.starts_with("--parse-mode=")) {
      parse_mode = to_lower_ascii(arg.substr(13));
    } else {
      clean_args.push_back(args[i]);
    }
  }
  if (parse_mode != "markdown" && parse_mode != "markdownv2" &&
      parse_mode != "html" && parse_mode != "plain") {
    err = "Invalid parse mode '" + parse_mode +
          "': expected markdown, markdownv2, html, or plain";
    return false;
  }
  return true;
}

[[nodiscard]] std::expected<JsonValue, std::string>
send_story_checked(TdClient &client, const std::string &method,
                   const std::string &payload, double timeout_sec,
                   std::string_view context) {
  auto res = client.send_request(method, payload, timeout_sec);
  if (!res) {
    return std::unexpected(std::format("{}: {}", context, res.error()));
  }
  if (res->get_string("@type").value_or("") == "error") {
    const int64_t code = res->get_int("code").value_or(0);
    const std::string msg =
        res->get_string("message").value_or("Unknown error");
    return std::unexpected(std::format("TDLib Error [{}]: {}", code, msg));
  }
  return *res;
}

void prefetch_story(TdClient &client, int64_t chat_id, int32_t story_id) {
  const std::string req = std::format(
      R"({{"story_poster_chat_id": {}, "story_id": {}, "only_local": false}})",
      chat_id, story_id);
  [[maybe_unused]] auto _ = client.send_request("getStory", req, 10.0);
}

void process_story_edit_update(StoryEditState &state, const JsonValue &update) {
  const auto type_opt = update.get_type();
  if (!type_opt) {
    return;
  }
  const std::string &type = *type_opt;

  auto matches_target = [&](int64_t sid, int64_t poster_chat_id) {
    return state.edit_dispatched && state.story_id == sid &&
           (state.chat_id == 0 || poster_chat_id == 0 ||
            state.chat_id == poster_chat_id);
  };

  if (type == "updateStory") {
    if (auto story_obj = update.get_object("story")) {
      const int64_t sid = story_obj->get_int("id").value_or(0);
      const int64_t poster =
          story_obj->get_int("poster_chat_id")
              .value_or(story_obj->get_int("sender_chat_id").value_or(0));
      const bool editing =
          story_obj->get_bool("is_being_edited").value_or(false);
      std::scoped_lock lock(state.mutex);
      if (!matches_target(sid, poster)) {
        return;
      }
      if (editing) {
        state.completed = false;
      } else {
        state.final_story_json = *story_obj;
        state.completed = true;
        state.cv.notify_all();
      }
    }
    return;
  }

  if (type == "updateStoryDeleted") {
    const int64_t sid = update.get_int("story_id").value_or(0);
    const int64_t poster = update.get_int("story_poster_chat_id")
                               .value_or(update.get_int("chat_id").value_or(0));
    std::scoped_lock lock(state.mutex);
    if (matches_target(sid, poster)) {
      state.failed = true;
      state.error_message = "Story edit was canceled or story was deleted";
      state.cv.notify_all();
    }
    return;
  }

  if (type == "updateStoryPostFailed" || type == "updateStorySendFailed") {
    int64_t sid = 0;
    int64_t poster = 0;
    if (auto story_obj = update.get_object("story")) {
      sid = story_obj->get_int("id").value_or(0);
      poster = story_obj->get_int("poster_chat_id")
                   .value_or(story_obj->get_int("sender_chat_id").value_or(0));
    }
    std::scoped_lock lock(state.mutex);
    if (!matches_target(sid, poster)) {
      return;
    }
    state.failed = true;
    if (auto err_obj = update.get_object("error")) {
      const int64_t code = err_obj->get_int("code").value_or(0);
      const std::string msg =
          err_obj->get_string("message").value_or("Story edit failed");
      state.error_message = std::format("TDLib Error [{}]: {}", code, msg);
    } else {
      state.error_message = "Story edit failed";
    }
    state.cv.notify_all();
  }
}

void append_story_object(const JsonValue &story_obj, int64_t sid,
                         int64_t date_ts, std::vector<StoryItem> &out) {
  const bool is_pinned =
      story_obj.get_bool("is_posted_to_chat_page")
          .value_or(story_obj.get_bool("is_pinned").value_or(false));
  std::string caption_text;
  if (auto caption_obj = story_obj.get_object("caption")) {
    caption_text = caption_obj->get_string("text").value_or("");
  }
  out.push_back(StoryItem{
      .id = sid,
      .date = date_ts,
      .is_pinned = is_pinned,
      .content_type = std::string(extract_story_content_type(story_obj)),
      .caption = caption_text,
  });
}

void collect_paged_stories(TdClient &client, const std::string &method,
                           int64_t chat_id, int32_t limit,
                           std::unordered_set<int64_t> &seen_ids,
                           std::vector<StoryItem> &out) {
  const std::string req = std::format(
      R"({{"chat_id": {}, "from_story_id": 0, "limit": {}}})", chat_id, limit);
  auto res = client.send_request(method, req, 15.0);
  if (!res || res->get_string("@type").value_or("") == "error") {
    return;
  }
  for (const auto &story_obj : res->get_array("stories")) {
    const int64_t sid = story_obj.get_int("id").value_or(0);
    if (sid > 0 && seen_ids.insert(sid).second) {
      append_story_object(story_obj, sid, story_obj.get_int("date").value_or(0),
                          out);
    }
  }
}

struct StoryInfoTarget {
  int64_t chat_id{0};
  int32_t story_id{0};
};

[[nodiscard]] std::vector<InfoField>
extract_story_info_fields(const JsonValue &res, StoryInfoTarget target) {
  const int64_t story_id = res.get_int("id").value_or(target.story_id);
  const int64_t poster_id =
      res.get_int("poster_chat_id")
          .value_or(res.get_int("sender_chat_id").value_or(target.chat_id));
  const int64_t date_ts = res.get_int("date").value_or(0);
  const bool is_pinned =
      res.get_bool("is_posted_to_chat_page")
          .value_or(res.get_bool("is_pinned").value_or(false));

  std::string caption_text;
  if (auto caption_obj = res.get_object("caption")) {
    caption_text = caption_obj->get_string("text").value_or("");
  }

  int64_t view_count = 0;
  int64_t forward_count = 0;
  int64_t reaction_count = 0;
  if (auto info_obj = res.get_object("interaction_info")) {
    view_count = info_obj->get_int("view_count").value_or(0);
    forward_count = info_obj->get_int("forward_count").value_or(0);
    reaction_count = info_obj->get_int("reaction_count").value_or(0);
  }

  std::string privacy_str = "Everyone";
  if (auto priv_obj = res.get_object("privacy_settings")) {
    const std::string ptype = priv_obj->get_string("@type").value_or("");
    if (ptype == "storyPrivacySettingsContacts") {
      privacy_str = "Contacts";
    } else if (ptype == "storyPrivacySettingsCloseFriends") {
      privacy_str = "Close Friends";
    } else if (ptype == "storyPrivacySettingsSelectedUsers") {
      privacy_str = "Selected Users";
    }
  }

  return {
      {"story_id", "Story ID", std::to_string(story_id), true},
      {"poster_chat_id", "Poster Chat ID", std::to_string(poster_id), true},
      {
          "date",
          "Published At",
          date_ts > 0 ? fmt::format_iso8601(date_ts) : "",
          false,
      },
      {
          "content_type",
          "Media Content",
          std::string(extract_story_content_type(res)),
          false,
      },
      {"is_pinned", "Pinned to Page", is_pinned ? "true" : "false", true},
      {"privacy", "Privacy", privacy_str, false},
      {"view_count", "Views", std::to_string(view_count), true},
      {"forward_count", "Forwards", std::to_string(forward_count), true},
      {"reaction_count", "Reactions", std::to_string(reaction_count), true},
      {
          "can_be_edited",
          "Can Edit",
          res.get_bool("can_be_edited").value_or(false) ? "true" : "false",
          true,
      },
      {
          "can_be_deleted",
          "Can Delete",
          res.get_bool("can_be_deleted").value_or(false) ? "true" : "false",
          true,
      },
      {
          "can_be_forwarded",
          "Can Forward",
          res.get_bool("can_be_forwarded").value_or(false) ? "true" : "false",
          true,
      },
      {
          "is_edited",
          "Edited",
          res.get_bool("is_edited").value_or(false) ? "true" : "false",
          true,
      },
      {"caption", "Caption", caption_text, false},
  };
}

} // namespace

std::string build_post_story_json(const StoryPostOptions &opts,
                                  int64_t resolved_chat_id,
                                  const std::string &formatted_caption_json) {
  const std::string_view privacy_type = privacy_to_tdlib_type(opts.privacy);
  const std::string content_json =
      build_story_content_json(opts.photo_path, opts.video_path);
  const std::string caption_part =
      formatted_caption_json.empty()
          ? R"({"@type":"formattedText","text":"","entities":[]})"
          : formatted_caption_json;
  const std::string areas_part =
      build_story_areas_json(opts.link_url, opts.reaction_emoji);

  return std::format(
      R"({{
        "chat_id": {},
        "content": {},
        "areas": {},
        "caption": {},
        "privacy_settings": {{"@type":"{}"}},
        "album_ids": [],
        "active_period": {},
        "from_story_full_id": null,
        "is_posted_to_chat_page": {},
        "protect_content": {}
      }})",
      resolved_chat_id, content_json, areas_part, caption_part, privacy_type,
      opts.active_period, opts.is_pinned ? "true" : "false",
      opts.protect_content ? "true" : "false");
}

std::string build_edit_story_json(int64_t chat_id, int32_t story_id,
                                  const StoryEditOptions &opts,
                                  const std::string &formatted_caption_json) {
  const std::string content_json =
      build_story_content_json(opts.photo_path, opts.video_path);
  std::string caption_json = "null";
  if (opts.has_caption) {
    caption_json = formatted_caption_json.empty()
                       ? R"({"@type":"formattedText","text":"","entities":[]})"
                       : formatted_caption_json;
  }
  const std::string areas_json =
      opts.has_areas
          ? build_story_areas_json(opts.link_url, opts.reaction_emoji)
          : "null";

  return std::format(
      R"({{
        "story_poster_chat_id": {},
        "story_id": {},
        "content": {},
        "areas": {},
        "caption": {}
      }})",
      chat_id, story_id, content_json, areas_json, caption_json);
}

std::string build_get_chat_active_stories_json(int64_t chat_id) {
  return std::format(R"({{"chat_id": {}}})", chat_id);
}

std::string build_delete_story_json(int64_t chat_id, int32_t story_id) {
  return std::format(R"({{"story_poster_chat_id": {}, "story_id": {}}})",
                     chat_id, story_id);
}

std::string build_toggle_story_is_posted_to_chat_page_json(
    int64_t chat_id, int32_t story_id, bool is_posted_to_chat_page) {
  return std::format(
      R"({{"story_poster_chat_id": {}, "story_id": {}, "is_posted_to_chat_page": {}}})",
      chat_id, story_id, is_posted_to_chat_page ? "true" : "false");
}

std::string build_set_story_reaction_json(int64_t chat_id, int32_t story_id,
                                          const std::string &emoji) {
  const std::string reaction_type_json =
      emoji.empty()
          ? "null"
          : std::format(R"({{"@type":"reactionTypeEmoji","emoji":"{}"}})",
                        escape_json_string(emoji));
  return std::format(
      R"({{"story_poster_chat_id": {}, "story_id": {}, "reaction_type": {}, "update_recent_reactions": true}})",
      chat_id, story_id, reaction_type_json);
}

std::string build_set_story_privacy_settings_json(int32_t story_id,
                                                  const std::string &privacy) {
  return std::format(
      R"({{"story_id": {}, "privacy_settings": {{"@type":"{}"}}}})", story_id,
      privacy_to_tdlib_type(privacy));
}

void App::print_story_help(fmt::OutputFormat format) {
  if (format == fmt::OutputFormat::Json || format == fmt::OutputFormat::JsonL) {
    std::cout << CommandRegistry::get_instance().render_command_help_json(
        "story");
  } else {
    std::cout << CommandRegistry::get_instance().render_command_help("story");
  }
}

std::expected<int, std::string>
App::cmd_story(const std::vector<std::string> &args) {
  if (args.empty() || args[0] == "-h" || args[0] == "--help") {
    print_story_help(options_.format);
    return 0;
  }

  const std::string &sub = args[0];
  std::vector<std::string> sub_opts(args.begin() + 1, args.end());

  if (sub == "post") {
    return cmd_story_post(sub_opts);
  }
  if (sub == "edit" || sub == "update") {
    return cmd_story_edit(sub_opts);
  }
  if (sub == "info") {
    return cmd_story_info(sub_opts);
  }
  if (sub == "viewers" || sub == "interactions") {
    return cmd_story_viewers(sub_opts);
  }
  if (sub == "pin") {
    return cmd_story_pin(sub_opts);
  }
  if (sub == "unpin") {
    return cmd_story_unpin(sub_opts);
  }
  if (sub == "react") {
    return cmd_story_react(sub_opts);
  }
  if (sub == "privacy") {
    return cmd_story_privacy(sub_opts);
  }
  if (sub == "stealth") {
    return cmd_story_stealth(sub_opts);
  }
  if (sub == "ls" || sub == "list") {
    return cmd_story_ls(sub_opts);
  }
  if (sub == "delete" || sub == "rm") {
    return cmd_story_delete(sub_opts);
  }

  print_story_help(options_.format);
  return fail(ExitCode::Usage, "Unknown story subcommand: " + sub);
}

bool process_story_send_update(StorySendState &state, const JsonValue &update) {
  auto type_opt = update.get_type();
  if (!type_opt) {
    return false;
  }
  const std::string &type = *type_opt;

  if (type == "updateStoryPostSucceeded" ||
      type == "updateStorySendSucceeded") {
    int64_t old_id = update.get_int("old_story_id").value_or(0);
    int64_t new_id = 0;
    int64_t poster_chat_id = 0;
    JsonValue story_copy;
    if (auto story_obj = update.get_object("story")) {
      new_id = story_obj->get_int("id").value_or(0);
      poster_chat_id =
          story_obj->get_int("poster_chat_id")
              .value_or(story_obj->get_int("sender_chat_id").value_or(0));
      story_copy = *story_obj;
    }

    std::scoped_lock lock(state.mutex);
    bool chat_matches = (state.chat_id == 0 || poster_chat_id == 0 ||
                         state.chat_id == poster_chat_id);

    if (state.temp_story_id != 0) {
      if ((old_id == state.temp_story_id || new_id == state.temp_story_id) &&
          chat_matches) {
        state.final_story_id = new_id > 0 ? new_id : state.temp_story_id;
        state.final_story_json = std::move(story_copy);
        state.completed = true;
        state.cv.notify_all();
        return true;
      }
    } else if (old_id > 0 && chat_matches) {
      state.early_succeeded[old_id] =
          std::make_pair(new_id, std::move(story_copy));
    }
  } else if (type == "updateStoryPostFailed" ||
             type == "updateStorySendFailed") {
    int64_t sid = 0;
    int64_t poster_chat_id = 0;
    if (auto story_obj = update.get_object("story")) {
      sid = story_obj->get_int("id").value_or(0);
      poster_chat_id =
          story_obj->get_int("poster_chat_id")
              .value_or(story_obj->get_int("sender_chat_id").value_or(0));
    }
    int64_t old_id = update.get_int("old_story_id").value_or(sid);
    std::string err_msg = "Story upload failed";
    if (auto err_obj = update.get_object("error")) {
      int64_t code = err_obj->get_int("code").value_or(0);
      std::string msg =
          err_obj->get_string("message").value_or("Story upload failed");
      err_msg = std::format("TDLib Error [{}]: {}", code, msg);
    }

    std::scoped_lock lock(state.mutex);
    bool chat_matches = (state.chat_id == 0 || poster_chat_id == 0 ||
                         state.chat_id == poster_chat_id);

    if (state.temp_story_id != 0) {
      if ((old_id == state.temp_story_id || sid == state.temp_story_id) &&
          chat_matches) {
        state.failed = true;
        state.error_message = err_msg;
        state.cv.notify_all();
        return true;
      }
    } else if (old_id > 0 && chat_matches) {
      state.early_failed[old_id] = err_msg;
    }
  } else if (type == "updateStory") {
    if (auto story_obj = update.get_object("story")) {
      int64_t sid = story_obj->get_int("id").value_or(0);
      int64_t poster_chat_id =
          story_obj->get_int("poster_chat_id")
              .value_or(story_obj->get_int("sender_chat_id").value_or(0));
      bool is_being_posted =
          story_obj->get_bool("is_being_posted").value_or(false);
      bool is_being_edited =
          story_obj->get_bool("is_being_edited").value_or(false);

      std::scoped_lock lock(state.mutex);
      bool chat_matches = (state.chat_id == 0 || poster_chat_id == 0 ||
                           state.chat_id == poster_chat_id);

      if (state.temp_story_id != 0 && chat_matches &&
          sid == state.temp_story_id && !is_being_posted && !is_being_edited) {
        state.final_story_id = sid;
        state.final_story_json = *story_obj;
        state.completed = true;
        state.cv.notify_all();
        return true;
      }
    }
  } else if (type == "updateStoryDeleted") {
    int64_t del_story_id = update.get_int("story_id").value_or(0);
    int64_t poster_chat_id = update.get_int("story_poster_chat_id").value_or(0);
    std::scoped_lock lock(state.mutex);
    bool chat_matches = (state.chat_id == 0 || poster_chat_id == 0 ||
                         state.chat_id == poster_chat_id);
    if (state.temp_story_id != 0 && state.temp_story_id == del_story_id &&
        chat_matches && !state.completed) {
      state.failed = true;
      state.error_message = "Story upload was canceled or deleted by server";
      state.cv.notify_all();
      return true;
    }
  }

  return false;
}

std::expected<int, std::string>
App::cmd_story_post(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("story", "post");
    return 0;
  }

  std::vector<std::string> clean_args;
  std::string parse_mode;
  std::string err;
  if (!extract_parse_mode(args, clean_args, parse_mode, err)) {
    return fail(ExitCode::Usage, err);
  }

  StoryPostOptions opts;
  if (!parse_story_post_args(clean_args, opts, err)) {
    return fail(ExitCode::Usage,
                err.empty() ? "Invalid arguments for story post" : err);
  }

  const std::string &media_path =
      !opts.photo_path.empty() ? opts.photo_path : opts.video_path;
  std::vector<fmt::MutationField> details = {
      {"media_path", media_path, false},
      {"media_type", !opts.photo_path.empty() ? "photo" : "video", false},
      {"privacy", opts.privacy, false},
      {"active_period", std::to_string(opts.active_period), true},
      {"parse_mode", parse_mode, false},
      {"is_pinned", opts.is_pinned ? "true" : "false", true},
      {"protect_content", opts.protect_content ? "true" : "false", true},
  };
  if (opts.chat_id != 0) {
    details.push_back({"chat_id", std::to_string(opts.chat_id), true});
  }

  if (options_.dry_run) {
    emit_story_mutation(options_, "story.post", "Would publish story",
                        std::move(details));
    return 0;
  }

  std::error_code fs_ec;
  if (!std::filesystem::exists(media_path, fs_ec) || fs_ec) {
    return fail(ExitCode::Usage,
                "Media file not found: " + media_path +
                    (fs_ec ? " (" + fs_ec.message() + ")" : ""));
  }

  if (auto auth_res = ensure_authenticated(); !auth_res) {
    return std::unexpected(auth_res.error());
  }

  auto cid_res = resolve_story_target_chat_id(*client_, opts.chat_id);
  if (!cid_res) {
    return fail(ExitCode::TdError, cid_res.error());
  }
  const int64_t target_chat_id = *cid_res;
  ensure_chat_loaded(target_chat_id);

  std::string formatted_caption_json;
  if (!opts.caption.empty()) {
    if (parse_mode == "plain") {
      formatted_caption_json = build_plain_formatted_text_json(opts.caption);
    } else {
      auto parsed_caption = parse_formatted_text(opts.caption, parse_mode);
      if (!parsed_caption) {
        return fail(ExitCode::Usage, "Failed to parse caption entities: " +
                                         parsed_caption.error());
      }
      formatted_caption_json = parsed_caption->to_string();
    }
  }

  auto send_state = std::make_shared<StorySendState>();
  send_state->chat_id = target_chat_id;
  auto update_guard =
      client_->subscribe_update([send_state](const JsonValue &update) {
        process_story_send_update(*send_state, update);
      });

  const std::string post_req =
      build_post_story_json(opts, target_chat_id, formatted_caption_json);
  auto post_res = send_story_checked(*client_, "postStory", post_req, 30.0,
                                     "Failed to post story");
  if (!post_res) {
    return fail(ExitCode::TdError, post_res.error());
  }

  const int64_t initial_story_id = post_res->get_int("id").value_or(0);
  const bool is_being_posted =
      post_res->get_bool("is_being_posted").value_or(false);
  int64_t final_id = initial_story_id;

  if (is_being_posted || initial_story_id >= 2000000000) {
    {
      std::scoped_lock lock(send_state->mutex);
      send_state->temp_story_id = initial_story_id;
      if (auto it = send_state->early_succeeded.find(initial_story_id);
          it != send_state->early_succeeded.end()) {
        send_state->final_story_id = it->second.first;
        send_state->final_story_json = it->second.second;
        send_state->completed = true;
      } else if (auto it_fail = send_state->early_failed.find(initial_story_id);
                 it_fail != send_state->early_failed.end()) {
        send_state->failed = true;
        send_state->error_message = it_fail->second;
      }
    }

    if (!send_state->completed && !send_state->failed) {
      std::unique_lock<std::mutex> lock(send_state->mutex);
      const bool ok =
          send_state->cv.wait_for(lock, std::chrono::seconds(120), [&] {
            return send_state->completed || send_state->failed;
          });
      if (!ok) {
        return fail(
            ExitCode::Timeout,
            std::format("Story upload timed out (provisional Story ID: {})",
                        initial_story_id));
      }
    }

    if (send_state->failed) {
      return fail(ExitCode::TdError, send_state->error_message.empty()
                                         ? "Story upload failed"
                                         : send_state->error_message);
    }
    if (send_state->final_story_id > 0) {
      final_id = send_state->final_story_id;
    }
  }

  emit_story_mutation(
      options_, "story.post",
      std::format("Published story {} in chat {}", final_id, target_chat_id),
      {
          {"story_id", std::to_string(final_id), true},
          {"chat_id", std::to_string(target_chat_id), true},
          {"privacy", opts.privacy, false},
          {"active_period", std::to_string(opts.active_period), true},
          {"parse_mode", parse_mode, false},
      });
  return 0;
}

std::expected<int, std::string>
App::cmd_story_edit(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("story", "edit");
    return 0;
  }

  std::vector<std::string> clean_args;
  std::string parse_mode;
  std::string err;
  if (!extract_parse_mode(args, clean_args, parse_mode, err)) {
    return fail(ExitCode::Usage, err);
  }

  StoryEditOptions opts;
  if (!parse_story_edit_args(clean_args, opts, err)) {
    return fail(ExitCode::Usage,
                err.empty() ? "Invalid arguments for story edit" : err);
  }

  std::vector<fmt::MutationField> details = {
      {"story_id", std::to_string(opts.story_id), true},
      {"has_caption", opts.has_caption ? "true" : "false", true},
      {"has_areas", opts.has_areas ? "true" : "false", true},
      {"parse_mode", parse_mode, false},
  };
  if (opts.chat_id != 0) {
    details.push_back({"chat_id", std::to_string(opts.chat_id), true});
  }

  if (options_.dry_run) {
    emit_story_mutation(options_, "story.edit",
                        std::format("Would edit story {}", opts.story_id),
                        std::move(details));
    return 0;
  }

  std::error_code fs_ec;
  if (!opts.photo_path.empty() &&
      (!std::filesystem::exists(opts.photo_path, fs_ec) || fs_ec)) {
    return fail(ExitCode::Usage,
                "Photo file not found: " + opts.photo_path +
                    (fs_ec ? " (" + fs_ec.message() + ")" : ""));
  }
  if (!opts.video_path.empty() &&
      (!std::filesystem::exists(opts.video_path, fs_ec) || fs_ec)) {
    return fail(ExitCode::Usage,
                "Video file not found: " + opts.video_path +
                    (fs_ec ? " (" + fs_ec.message() + ")" : ""));
  }

  if (auto auth_res = ensure_authenticated(); !auth_res) {
    return std::unexpected(auth_res.error());
  }

  auto cid_res = resolve_story_target_chat_id(*client_, opts.chat_id);
  if (!cid_res) {
    return fail(ExitCode::TdError, cid_res.error());
  }
  const int64_t target_chat_id = *cid_res;
  ensure_chat_loaded(target_chat_id);

  std::string formatted_caption_json;
  if (opts.has_caption && !opts.caption.empty()) {
    if (parse_mode == "plain") {
      formatted_caption_json = build_plain_formatted_text_json(opts.caption);
    } else {
      auto parsed_caption = parse_formatted_text(opts.caption, parse_mode);
      if (!parsed_caption) {
        return fail(ExitCode::Usage, "Failed to parse caption entities: " +
                                         parsed_caption.error());
      }
      formatted_caption_json = parsed_caption->to_string();
    }
  }

  prefetch_story(*client_, target_chat_id, opts.story_id);

  auto edit_state = std::make_shared<StoryEditState>();
  edit_state->story_id = opts.story_id;
  edit_state->chat_id = target_chat_id;
  auto update_guard =
      client_->subscribe_update([edit_state](const JsonValue &update) {
        process_story_edit_update(*edit_state, update);
      });

  const std::string edit_req = build_edit_story_json(
      target_chat_id, opts.story_id, opts, formatted_caption_json);
  {
    std::scoped_lock lock(edit_state->mutex);
    edit_state->edit_dispatched = true;
  }
  auto edit_res = send_story_checked(*client_, "editStory", edit_req, 30.0,
                                     "Failed to edit story");
  if (!edit_res) {
    return fail(ExitCode::TdError, edit_res.error());
  }

  const bool has_media = !opts.photo_path.empty() || !opts.video_path.empty();
  if (has_media) {
    std::unique_lock<std::mutex> lock(edit_state->mutex);
    const bool ok =
        edit_state->cv.wait_for(lock, std::chrono::seconds(120), [&] {
          return edit_state->completed || edit_state->failed;
        });
    if (!ok) {
      return fail(
          ExitCode::Timeout,
          std::format("Story edit timed out (Story ID: {})", opts.story_id));
    }
  }

  {
    std::scoped_lock lock(edit_state->mutex);
    if (edit_state->failed) {
      return fail(ExitCode::TdError, edit_state->error_message.empty()
                                         ? "Story edit failed"
                                         : edit_state->error_message);
    }
  }

  emit_story_mutation(
      options_, "story.edit",
      std::format("Edited story {} in chat {}", opts.story_id, target_chat_id),
      {
          {"story_id", std::to_string(opts.story_id), true},
          {"chat_id", std::to_string(target_chat_id), true},
          {"parse_mode", parse_mode, false},
      });
  return 0;
}

std::expected<int, std::string>
App::cmd_story_ls(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("story", "ls");
    return 0;
  }

  StoryListOptions opts;
  std::string err;
  if (!parse_story_ls_args(args, opts, err)) {
    return fail(ExitCode::Usage,
                err.empty() ? "Invalid arguments for story ls" : err);
  }

  if (auto auth_res = ensure_authenticated(); !auth_res) {
    return std::unexpected(auth_res.error());
  }

  auto cid_res = resolve_story_target_chat_id(*client_, opts.chat_id);
  if (!cid_res) {
    return fail(ExitCode::TdError, cid_res.error());
  }
  const int64_t target_chat_id = *cid_res;
  ensure_chat_loaded(target_chat_id);

  std::vector<StoryItem> collected_stories;
  std::unordered_set<int64_t> seen_ids;

  if (opts.all || (!opts.pinned && !opts.archived)) {
    const std::string req = build_get_chat_active_stories_json(target_chat_id);
    if (auto res = client_->send_request("getChatActiveStories", req, 15.0);
        res && res->get_string("@type").value_or("") != "error") {
      for (const auto &story_info : res->get_array("stories")) {
        const int64_t sid = story_info.get_int("story_id")
                                .value_or(story_info.get_int("id").value_or(0));
        if (sid <= 0 || !seen_ids.insert(sid).second) {
          continue;
        }
        const int64_t date_ts = story_info.get_int("date").value_or(0);
        const std::string full_req =
            std::format(R"({{"story_poster_chat_id": {}, "story_id": {}}})",
                        target_chat_id, sid);
        auto detail = client_->send_request("getStory", full_req, 5.0);
        const JsonValue &detail_ref =
            (detail && detail->get_string("@type").value_or("") != "error")
                ? *detail
                : story_info;
        append_story_object(detail_ref, sid, date_ts, collected_stories);
      }
    }
  }

  if (opts.all || opts.pinned ||
      (!opts.archived && collected_stories.empty())) {
    collect_paged_stories(*client_, "getChatPostedToChatPageStories",
                          target_chat_id, opts.limit, seen_ids,
                          collected_stories);
  }
  if (opts.all || opts.archived) {
    collect_paged_stories(*client_, "getChatArchivedStories", target_chat_id,
                          opts.limit, seen_ids, collected_stories);
  }

  std::ranges::sort(collected_stories,
                    [](const StoryItem &a, const StoryItem &b) {
                      if (a.date != b.date) {
                        return a.date > b.date;
                      }
                      return a.id > b.id;
                    });
  if (collected_stories.size() > static_cast<size_t>(opts.limit)) {
    collected_stories.resize(static_cast<size_t>(opts.limit));
  }

  std::vector<std::vector<InfoField>> rows;
  rows.reserve(collected_stories.size());
  for (const auto &item : collected_stories) {
    const std::string clean_caption =
        truncate_utf8(sanitize_single_line_caption(item.caption), 64);
    rows.push_back({
        {"story_id", "STORY ID", std::to_string(item.id), true},
        {
            "date",
            "DATE",
            item.date > 0 ? fmt::format_iso8601(item.date) : "",
            false,
        },
        {"is_pinned", "PINNED", item.is_pinned ? "true" : "false", true},
        {"content_type", "CONTENT", item.content_type, false},
        {"caption", "CAPTION", clean_caption, false},
    });
  }

  print_story_rows(
      rows, options_, std::cout,
      std::format("No stories found for chat ID {}.", target_chat_id));
  return 0;
}

std::expected<int, std::string>
App::cmd_story_delete(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("story", "delete");
    return 0;
  }

  StoryDeleteOptions opts;
  std::string err;
  if (!parse_story_delete_args(args, opts, err)) {
    return fail(ExitCode::Usage,
                err.empty() ? "Invalid arguments for story delete" : err);
  }

  std::vector<fmt::MutationField> details = {
      {"story_id", std::to_string(opts.story_id), true},
  };
  if (opts.chat_id != 0) {
    details.push_back({"chat_id", std::to_string(opts.chat_id), true});
  }
  if (options_.dry_run) {
    emit_story_mutation(options_, "story.delete",
                        std::format("Would delete story {}", opts.story_id),
                        std::move(details));
    return 0;
  }

  if (auto auth_res = ensure_authenticated(); !auth_res) {
    return std::unexpected(auth_res.error());
  }

  auto cid_res = resolve_story_target_chat_id(*client_, opts.chat_id);
  if (!cid_res) {
    return fail(ExitCode::TdError, cid_res.error());
  }
  const int64_t target_chat_id = *cid_res;
  ensure_chat_loaded(target_chat_id);

  const std::string req =
      build_delete_story_json(target_chat_id, opts.story_id);
  auto res = send_story_checked(*client_, "deleteStory", req, 15.0,
                                "Failed to delete story");
  if (!res) {
    return fail(ExitCode::TdError, res.error());
  }

  emit_story_mutation(options_, "story.delete",
                      std::format("Deleted story {} from chat {}",
                                  opts.story_id, target_chat_id),
                      {
                          {"story_id", std::to_string(opts.story_id), true},
                          {"chat_id", std::to_string(target_chat_id), true},
                      });
  return 0;
}

std::expected<int, std::string>
App::cmd_story_info(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("story", "info");
    return 0;
  }

  StoryInfoOptions opts;
  std::string err;
  if (!parse_story_info_args(args, opts, err)) {
    return fail(ExitCode::Usage,
                err.empty() ? "Invalid arguments for story info" : err);
  }

  if (auto auth_res = ensure_authenticated(); !auth_res) {
    return std::unexpected(auth_res.error());
  }

  auto cid_res = resolve_story_target_chat_id(*client_, opts.chat_id);
  if (!cid_res) {
    return fail(ExitCode::TdError, cid_res.error());
  }
  const int64_t target_chat_id = *cid_res;
  ensure_chat_loaded(target_chat_id);

  const std::string req = std::format(
      R"({{"story_poster_chat_id": {}, "story_id": {}, "only_local": false}})",
      target_chat_id, opts.story_id);
  auto res = send_story_checked(*client_, "getStory", req, 15.0,
                                "Failed to fetch story details");
  if (!res) {
    return fail(ExitCode::TdError, res.error());
  }

  const auto fields = extract_story_info_fields(
      *res, {.chat_id = target_chat_id, .story_id = opts.story_id});
  print_info_record(fields, options_, std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_story_viewers(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("story", "viewers");
    return 0;
  }

  StoryViewersOptions opts;
  std::string err;
  if (!parse_story_viewers_args(args, opts, err)) {
    return fail(ExitCode::Usage,
                err.empty() ? "Invalid arguments for story viewers" : err);
  }

  if (auto auth_res = ensure_authenticated(); !auth_res) {
    return std::unexpected(auth_res.error());
  }

  const std::string req = std::format(
      R"({{"story_id": {}, "query": "{}", "only_contacts": false, "prefer_forwards": true, "prefer_with_reaction": true, "offset": "", "limit": {}}})",
      opts.story_id, escape_json_string(opts.query), opts.limit);
  auto res = send_story_checked(*client_, "getStoryInteractions", req, 15.0,
                                "Failed to get story interactions");
  if (!res) {
    return fail(ExitCode::TdError, res.error());
  }

  std::vector<std::vector<InfoField>> rows;
  for (const auto &item : res->get_array("interactions")) {
    int64_t actor_id = 0;
    if (auto actor_obj = item.get_object("actor_id")) {
      actor_id = actor_obj->get_int("user_id").value_or(
          actor_obj->get_int("chat_id").value_or(0));
    }
    const int64_t date_ts = item.get_int("interaction_date").value_or(0);
    std::string itype_str = "View";
    std::string reaction_str = "-";
    if (auto type_obj = item.get_object("type")) {
      const std::string tname = type_obj->get_string("@type").value_or("");
      if (tname == "storyInteractionTypeForward") {
        itype_str = "Forward";
      } else if (tname == "storyInteractionTypeRepost") {
        itype_str = "Repost";
      } else if (auto rx_obj = type_obj->get_object("chosen_reaction_type")) {
        const std::string label = format_reaction_type_label(*rx_obj);
        if (!label.empty()) {
          reaction_str = label;
        }
      }
    }
    rows.push_back({
        {"actor_id", "ACTOR ID", std::to_string(actor_id), true},
        {
            "date",
            "DATE",
            date_ts > 0 ? fmt::format_iso8601(date_ts) : "",
            false,
        },
        {"reaction", "REACTION", reaction_str, false},
        {"type", "TYPE", itype_str, false},
    });
  }

  print_story_rows(rows, options_, std::cout,
                   "No viewers or interactions found.");
  return 0;
}

std::expected<int, std::string>
App::cmd_story_pin(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("story", "pin");
    return 0;
  }

  StoryPinOptions opts;
  std::string err;
  if (!parse_story_pin_args(args, opts, err, true)) {
    return fail(ExitCode::Usage,
                err.empty() ? "Invalid arguments for story pin" : err);
  }

  std::vector<fmt::MutationField> details = {
      {"story_id", std::to_string(opts.story_id), true},
      {"is_pinned", "true", true},
  };
  if (opts.chat_id != 0) {
    details.push_back({"chat_id", std::to_string(opts.chat_id), true});
  }
  if (options_.dry_run) {
    emit_story_mutation(options_, "story.pin",
                        std::format("Would pin story {}", opts.story_id),
                        std::move(details));
    return 0;
  }

  if (auto auth_res = ensure_authenticated(); !auth_res) {
    return std::unexpected(auth_res.error());
  }

  auto cid_res = resolve_story_target_chat_id(*client_, opts.chat_id);
  if (!cid_res) {
    return fail(ExitCode::TdError, cid_res.error());
  }
  const int64_t target_chat_id = *cid_res;
  ensure_chat_loaded(target_chat_id);
  prefetch_story(*client_, target_chat_id, opts.story_id);

  const std::string req = build_toggle_story_is_posted_to_chat_page_json(
      target_chat_id, opts.story_id, true);
  if (auto res = send_story_checked(*client_, "toggleStoryIsPostedToChatPage",
                                    req, 15.0, "Failed to pin story");
      !res) {
    return fail(ExitCode::TdError, res.error());
  }

  emit_story_mutation(
      options_, "story.pin",
      std::format("Pinned story {} to profile/chat page", opts.story_id),
      {
          {"story_id", std::to_string(opts.story_id), true},
          {"chat_id", std::to_string(target_chat_id), true},
          {"is_pinned", "true", true},
      });
  return 0;
}

std::expected<int, std::string>
App::cmd_story_unpin(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("story", "unpin");
    return 0;
  }

  StoryPinOptions opts;
  std::string err;
  if (!parse_story_pin_args(args, opts, err, false)) {
    return fail(ExitCode::Usage,
                err.empty() ? "Invalid arguments for story unpin" : err);
  }

  std::vector<fmt::MutationField> details = {
      {"story_id", std::to_string(opts.story_id), true},
      {"is_pinned", "false", true},
  };
  if (opts.chat_id != 0) {
    details.push_back({"chat_id", std::to_string(opts.chat_id), true});
  }
  if (options_.dry_run) {
    emit_story_mutation(options_, "story.unpin",
                        std::format("Would unpin story {}", opts.story_id),
                        std::move(details));
    return 0;
  }

  if (auto auth_res = ensure_authenticated(); !auth_res) {
    return std::unexpected(auth_res.error());
  }

  auto cid_res = resolve_story_target_chat_id(*client_, opts.chat_id);
  if (!cid_res) {
    return fail(ExitCode::TdError, cid_res.error());
  }
  const int64_t target_chat_id = *cid_res;
  ensure_chat_loaded(target_chat_id);
  prefetch_story(*client_, target_chat_id, opts.story_id);

  const std::string req = build_toggle_story_is_posted_to_chat_page_json(
      target_chat_id, opts.story_id, false);
  if (auto res = send_story_checked(*client_, "toggleStoryIsPostedToChatPage",
                                    req, 15.0, "Failed to unpin story");
      !res) {
    return fail(ExitCode::TdError, res.error());
  }

  emit_story_mutation(
      options_, "story.unpin",
      std::format("Unpinned story {} from profile/chat page", opts.story_id),
      {
          {"story_id", std::to_string(opts.story_id), true},
          {"chat_id", std::to_string(target_chat_id), true},
          {"is_pinned", "false", true},
      });
  return 0;
}

std::expected<int, std::string>
App::cmd_story_react(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("story", "react");
    return 0;
  }

  StoryReactOptions opts;
  std::string err;
  if (!parse_story_react_args(args, opts, err)) {
    return fail(ExitCode::Usage,
                err.empty() ? "Invalid arguments for story react" : err);
  }

  std::vector<fmt::MutationField> details = {
      {"story_id", std::to_string(opts.story_id), true},
      {"emoji", opts.emoji, false},
  };
  if (opts.chat_id != 0) {
    details.push_back({"chat_id", std::to_string(opts.chat_id), true});
  }
  if (options_.dry_run) {
    emit_story_mutation(
        options_, "story.react",
        opts.emoji.empty()
            ? std::format("Would remove reaction from story {}", opts.story_id)
            : std::format("Would react '{}' on story {}", opts.emoji,
                          opts.story_id),
        std::move(details));
    return 0;
  }

  if (auto auth_res = ensure_authenticated(); !auth_res) {
    return std::unexpected(auth_res.error());
  }

  auto cid_res = resolve_story_target_chat_id(*client_, opts.chat_id);
  if (!cid_res) {
    return fail(ExitCode::TdError, cid_res.error());
  }
  const int64_t target_chat_id = *cid_res;
  ensure_chat_loaded(target_chat_id);
  prefetch_story(*client_, target_chat_id, opts.story_id);

  const std::string req =
      build_set_story_reaction_json(target_chat_id, opts.story_id, opts.emoji);
  if (auto res = send_story_checked(*client_, "setStoryReaction", req, 15.0,
                                    "Failed to set story reaction");
      !res) {
    return fail(ExitCode::TdError, res.error());
  }

  emit_story_mutation(
      options_, "story.react",
      opts.emoji.empty()
          ? std::format("Removed reaction from story {}", opts.story_id)
          : std::format("Set reaction '{}' on story {}", opts.emoji,
                        opts.story_id),
      {
          {"story_id", std::to_string(opts.story_id), true},
          {"chat_id", std::to_string(target_chat_id), true},
          {"emoji", opts.emoji, false},
      });
  return 0;
}

std::expected<int, std::string>
App::cmd_story_privacy(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("story", "privacy");
    return 0;
  }

  StoryPrivacyOptions opts;
  std::string err;
  if (!parse_story_privacy_args(args, opts, err)) {
    return fail(ExitCode::Usage,
                err.empty() ? "Invalid arguments for story privacy" : err);
  }

  std::vector<fmt::MutationField> details = {
      {"story_id", std::to_string(opts.story_id), true},
      {"privacy", opts.privacy, false},
  };
  if (opts.chat_id != 0) {
    details.push_back({"chat_id", std::to_string(opts.chat_id), true});
  }
  if (options_.dry_run) {
    emit_story_mutation(options_, "story.privacy",
                        std::format("Would update story {} privacy to {}",
                                    opts.story_id, opts.privacy),
                        std::move(details));
    return 0;
  }

  if (auto auth_res = ensure_authenticated(); !auth_res) {
    return std::unexpected(auth_res.error());
  }

  auto cid_res = resolve_story_target_chat_id(*client_, opts.chat_id);
  if (!cid_res) {
    return fail(ExitCode::TdError, cid_res.error());
  }
  const int64_t target_chat_id = *cid_res;
  ensure_chat_loaded(target_chat_id);
  prefetch_story(*client_, target_chat_id, opts.story_id);

  const std::string req =
      build_set_story_privacy_settings_json(opts.story_id, opts.privacy);
  if (auto res = send_story_checked(*client_, "setStoryPrivacySettings", req,
                                    15.0, "Failed to update story privacy");
      !res) {
    return fail(ExitCode::TdError, res.error());
  }

  emit_story_mutation(options_, "story.privacy",
                      std::format("Updated story {} privacy to {}",
                                  opts.story_id, opts.privacy),
                      {
                          {"story_id", std::to_string(opts.story_id), true},
                          {"chat_id", std::to_string(target_chat_id), true},
                          {"privacy", opts.privacy, false},
                      });
  return 0;
}

std::expected<int, std::string>
App::cmd_story_stealth(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("story", "stealth");
    return 0;
  }

  if (!args.empty()) {
    if (args[0].starts_with('-')) {
      return fail(ExitCode::Usage, "Unknown option: " + args[0]);
    }
    return fail(ExitCode::Usage, "Unexpected positional argument: " + args[0]);
  }

  std::vector<fmt::MutationField> details = {
      {"duration_minutes", "25", true},
  };
  if (options_.dry_run) {
    emit_story_mutation(options_, "story.stealth",
                        "Would activate story stealth mode for 25 minutes",
                        std::move(details));
    return 0;
  }

  if (auto auth_res = ensure_authenticated(); !auth_res) {
    return std::unexpected(auth_res.error());
  }

  if (auto res = send_story_checked(*client_, "activateStoryStealthMode", "{}",
                                    15.0, "Failed to activate stealth mode");
      !res) {
    return fail(ExitCode::TdError, res.error());
  }

  emit_story_mutation(options_, "story.stealth",
                      "Activated story stealth mode for 25 minutes",
                      std::move(details));
  return 0;
}

} // namespace grm
