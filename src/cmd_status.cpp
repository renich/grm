#include "grm/cmd_status.hpp"
#include "grm/app.hpp"
#include "grm/command_specs.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/logger.hpp"
#include "grm/string_utils.hpp"
#include <charconv>
#include <chrono>
#include <format>
#include <iostream>
#include <json-c/json.h>
#include <unordered_map>
#include <unordered_set>

namespace grm {

static bool contains_ignore_case(std::string_view haystack,
                                 std::string_view needle) {
  if (needle.empty()) {
    return true;
  }
  const auto res =
      std::ranges::search(haystack, needle, [](char ch1, char ch2) {
        return std::tolower(static_cast<unsigned char>(ch1)) ==
               std::tolower(static_cast<unsigned char>(ch2));
      });
  return !res.empty();
}

bool parse_status_ls_args(const std::vector<std::string> &args,
                          StatusListOptions &opts, std::string &err) {
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "-r" || arg == "--recent") {
      opts.recent = true;
    } else if (arg == "-p" || arg == "--packs") {
      opts.packs = true;
    } else if (arg == "-f" || arg == "--filter") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      opts.filter = args[++i];
    } else if (arg.starts_with("--filter=")) {
      opts.filter = arg.substr(9);
    } else if (arg == "-h" || arg == "--help") {
      return false;
    } else if (!arg.starts_with('-')) {
      if (opts.filter.empty()) {
        opts.filter = arg;
      } else {
        opts.filter += ' ' + arg;
      }
    } else {
      err = "Unknown option: " + arg;
      return false;
    }
  }
  if (opts.recent && opts.packs) {
    err = "Cannot specify both --recent and --packs";
    return false;
  }
  return true;
}

std::expected<int32_t, std::string>
parse_duration_string(std::string_view str) {
  if (str.empty()) {
    return 0;
  }

  // Check simple integer seconds
  auto direct = parse_int32(str);
  if (direct && *direct >= 0) {
    return *direct;
  }

  // Parse suffix (s, m, h, d, w)
  int64_t total_secs = 0;
  size_t idx = 0;
  while (idx < str.size()) {
    size_t num_start = idx;
    while (idx < str.size() &&
           std::isdigit(static_cast<unsigned char>(str[idx]))) {
      idx++;
    }
    if (num_start == idx) {
      return std::unexpected("Invalid duration format: " + std::string(str));
    }
    std::string_view num_part = str.substr(num_start, idx - num_start);
    int32_t val = 0;
    auto [ptr, ec] = std::from_chars(num_part.data(),
                                     num_part.data() + num_part.size(), val);
    if (ec != std::errc{} || ptr != num_part.data() + num_part.size()) {
      return std::unexpected("Duration out of range: " + std::string(str));
    }

    char unit = 's';
    if (idx < str.size() &&
        !std::isdigit(static_cast<unsigned char>(str[idx]))) {
      unit =
          static_cast<char>(std::tolower(static_cast<unsigned char>(str[idx])));
      idx++;
    }

    if (unit == 's') {
      total_secs += static_cast<int64_t>(val);
    } else if (unit == 'm') {
      total_secs += static_cast<int64_t>(val) * 60;
    } else if (unit == 'h') {
      total_secs += static_cast<int64_t>(val) * 3600;
    } else if (unit == 'd') {
      total_secs += static_cast<int64_t>(val) * 86400;
    } else if (unit == 'w') {
      total_secs += static_cast<int64_t>(val) * 604800;
    } else {
      return std::unexpected("Unknown duration unit: " + std::string(1, unit));
    }

    if (total_secs < 0 || total_secs > 315360000) { // Max ~10 years
      return std::unexpected("Duration out of range");
    }
  }

  return static_cast<int32_t>(total_secs);
}

bool parse_status_set_args(const std::vector<std::string> &args,
                           StatusSetOptions &opts, std::string &err) {
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "-e" || arg == "--emoji") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      opts.custom_emoji_id = args[++i];
    } else if (arg.starts_with("--emoji=")) {
      opts.custom_emoji_id = arg.substr(8);
    } else if (arg == "-d" || arg == "--duration") {
      if (i + 1 >= args.size()) {
        err = "Missing argument for " + arg;
        return false;
      }
      auto dur = parse_duration_string(args[++i]);
      if (!dur) {
        err = dur.error();
        return false;
      }
      opts.duration_seconds = *dur;
    } else if (arg.starts_with("--duration=")) {
      auto dur = parse_duration_string(arg.substr(11));
      if (!dur) {
        err = dur.error();
        return false;
      }
      opts.duration_seconds = *dur;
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

  if (opts.custom_emoji_id.empty()) {
    err = "Missing required option: --emoji <id>";
    return false;
  }
  auto eid_res = parse_int64(opts.custom_emoji_id);
  if (!eid_res || *eid_res == 0) {
    err = "Invalid custom emoji ID: " + opts.custom_emoji_id;
    return false;
  }

  return true;
}

bool parse_status_clear_args(const std::vector<std::string> &args,
                             StatusClearOptions &opts, std::string &err) {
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
    } else if (arg == "-h" || arg == "--help") {
      return false;
    } else {
      err = "Unknown option: " + arg;
      return false;
    }
  }
  return true;
}

std::string build_set_emoji_status_json(const StatusSetOptions &opts,
                                        int64_t current_time) {
  int64_t expiration_ts = 0;
  if (opts.duration_seconds > 0) {
    if (current_time == 0) {
      current_time = std::chrono::duration_cast<std::chrono::seconds>(
                         std::chrono::system_clock::now().time_since_epoch())
                         .count();
    }
    expiration_ts = current_time + opts.duration_seconds;
  }

  if (opts.chat_id != 0) {
    return std::format(
        R"({{
          "chat_id": {},
          "emoji_status": {{
            "@type": "emojiStatus",
            "type": {{"@type": "emojiStatusTypeCustomEmoji", "custom_emoji_id": "{}"}},
            "expiration_date": {}
          }}
        }})",
        opts.chat_id, escape_json_string(opts.custom_emoji_id), expiration_ts);
  }

  return std::format(
      R"({{
        "emoji_status": {{
          "@type": "emojiStatus",
          "type": {{"@type": "emojiStatusTypeCustomEmoji", "custom_emoji_id": "{}"}},
          "expiration_date": {}
        }}
      }})",
      escape_json_string(opts.custom_emoji_id), expiration_ts);
}

std::string build_clear_emoji_status_json(int64_t chat_id) {
  if (chat_id != 0) {
    return std::format(
        R"({{
          "chat_id": {},
          "emoji_status": null
        }})",
        chat_id);
  }

  return R"({
    "emoji_status": null
  })";
}

void App::print_status_help(fmt::OutputFormat format) {
  if (format == fmt::OutputFormat::Json || format == fmt::OutputFormat::JsonL) {
    std::cout << CommandRegistry::get_instance().render_command_help_json(
        "status");
  } else {
    std::cout << CommandRegistry::get_instance().render_command_help("status");
  }
}

std::expected<int, std::string>
App::cmd_status(const std::vector<std::string> &args) {
  if (args.empty() || args[0] == "-h" || args[0] == "--help") {
    print_status_help(options_.format);
    return 0;
  }

  const std::string &sub = args[0];
  std::vector<std::string> sub_opts(args.begin() + 1, args.end());

  if (sub == "ls" || sub == "list") {
    return cmd_status_ls(sub_opts);
  }
  if (sub == "set") {
    return cmd_status_set(sub_opts);
  }
  if (sub == "clear" || sub == "unset" || sub == "rm") {
    return cmd_status_clear(sub_opts);
  }

  print_status_help(options_.format);
  return std::unexpected("Unknown status subcommand: " + sub);
}

static std::string get_sticker_custom_emoji_id(const JsonValue &st) {
  if (auto ft = st.get_object("full_type")) {
    if (auto ce_id = ft->get_string("custom_emoji_id")) {
      return *ce_id;
    }
    if (auto ce_num = ft->get_int("custom_emoji_id")) {
      return std::to_string(*ce_num);
    }
  }
  if (auto ce_id = st.get_string("custom_emoji_id")) {
    return *ce_id;
  }
  if (auto ce_num = st.get_int("custom_emoji_id")) {
    return std::to_string(*ce_num);
  }
  return {};
}

static std::expected<JsonValue, std::string>
send_tdlib_checked(TdClient &client, const std::string &method,
                   const std::string &payload, double timeout_sec,
                   std::string_view context) {
  auto res = client.send_request(method, payload, timeout_sec);
  if (!res) {
    return std::unexpected(std::format("{}: {}", context, res.error()));
  }
  if (res->get_string("@type").value_or("") == "error") {
    int64_t code = res->get_int("code").value_or(0);
    std::string msg = res->get_string("message").value_or("Unknown error");
    return std::unexpected(
        std::format("{}: TDLib Error [{}]: {}", context, code, msg));
  }
  return *res;
}

static std::expected<void, std::string> collect_custom_emoji_pack_ids(
    TdClient &client, std::vector<std::string> &emoji_ids,
    std::unordered_map<int64_t, std::string> &pack_titles) {
  auto packs_res = send_tdlib_checked(
      client, "getInstalledStickerSets",
      R"({"sticker_type": {"@type": "stickerTypeCustomEmoji"}})", 15.0,
      "Failed to fetch installed custom emoji packs");
  if (!packs_res) {
    return std::unexpected(packs_res.error());
  }

  for (const auto &s : packs_res->get_array("sets")) {
    int64_t set_id = s.get_int("id").value_or(0);
    std::string title = s.get_string("title").value_or("");
    if (set_id == 0) {
      continue;
    }
    pack_titles[set_id] = title;
    auto set_res = send_tdlib_checked(
        client, "getStickerSet", std::format(R"({{"set_id": {}}})", set_id),
        10.0, "Failed to fetch custom emoji sticker set");
    if (!set_res) {
      return std::unexpected(set_res.error());
    }
    for (const auto &st : set_res->get_array("stickers")) {
      std::string cid = get_sticker_custom_emoji_id(st);
      if (!cid.empty()) {
        emoji_ids.push_back(cid);
      }
    }
  }
  return {};
}

std::expected<int, std::string>
App::cmd_status_ls(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("status", "ls");
    return 0;
  }

  StatusListOptions opts;
  std::string err;
  if (!parse_status_ls_args(args, opts, err)) {
    print_subcommand_help("status", "ls");
    return std::unexpected(err.empty() ? "Invalid arguments for status ls"
                                       : err);
  }

  auto auth_res = ensure_authenticated();
  if (!auth_res) {
    return std::unexpected(auth_res.error());
  }

  std::vector<std::string> emoji_ids;
  std::unordered_map<int64_t, std::string> pack_titles;

  if (opts.recent) {
    auto res =
        send_tdlib_checked(*client_, "getRecentEmojiStatuses", "{}", 10.0,
                           "Failed to fetch recent emoji statuses");
    if (!res) {
      return std::unexpected(res.error());
    }
    for (const auto &st : res->get_array("emoji_statuses")) {
      if (auto type_obj = st.get_object("type")) {
        if (type_obj->get_string("@type").value_or("") ==
            "emojiStatusTypeCustomEmoji") {
          if (auto id_str = type_obj->get_string("custom_emoji_id")) {
            emoji_ids.push_back(*id_str);
          } else if (auto id_num = type_obj->get_int("custom_emoji_id")) {
            emoji_ids.push_back(std::to_string(*id_num));
          }
        }
      }
    }
  } else if (opts.packs) {
    auto pack_res =
        collect_custom_emoji_pack_ids(*client_, emoji_ids, pack_titles);
    if (!pack_res) {
      return std::unexpected(pack_res.error());
    }
  } else {
    auto pack_res =
        collect_custom_emoji_pack_ids(*client_, emoji_ids, pack_titles);
    if (!pack_res) {
      return std::unexpected(pack_res.error());
    }

    auto res =
        send_tdlib_checked(*client_, "getDefaultEmojiStatuses", "{}", 10.0,
                           "Failed to fetch default emoji statuses");
    if (!res) {
      return std::unexpected(res.error());
    }
    for (const auto &id_val : res->get_array("custom_emoji_ids")) {
      if (auto s = id_val.as_string()) {
        emoji_ids.push_back(*s);
      } else if (auto n = id_val.as_int64()) {
        emoji_ids.push_back(std::to_string(*n));
      }
    }
  }

  // Deduplicate emoji IDs while preserving order
  std::vector<std::string> unique_ids;
  std::unordered_set<std::string> seen;
  for (const auto &id : emoji_ids) {
    if (!id.empty() && seen.insert(id).second) {
      unique_ids.push_back(id);
    }
  }

  // Fetch emoji details using getCustomEmojiStickers
  struct EmojiDetail {
    std::string id;
    std::string emoji;
    int64_t set_id{0};
    std::string pack_title;
  };
  std::vector<EmojiDetail> details;

  if (!unique_ids.empty()) {
    // Batch in chunks of 50
    for (size_t i = 0; i < unique_ids.size(); i += 50) {
      size_t end = std::min(i + 50, unique_ids.size());
      std::string ids_json = "[";
      for (size_t j = i; j < end; ++j) {
        if (j > i) {
          ids_json += ", ";
        }
        ids_json += '"';
        ids_json += escape_json_string(unique_ids[j]);
        ids_json += '"';
      }
      ids_json += ']';

      std::string req = std::format(R"({{"custom_emoji_ids": {}}})", ids_json);
      auto stickers_res =
          send_tdlib_checked(*client_, "getCustomEmojiStickers", req, 10.0,
                             "Failed to resolve custom emoji stickers");
      if (!stickers_res) {
        return std::unexpected(stickers_res.error());
      }
      for (const auto &st : stickers_res->get_array("stickers")) {
        std::string id = get_sticker_custom_emoji_id(st);
        if (id.empty()) {
          continue;
        }
        std::string em = st.get_string("emoji").value_or("");
        int64_t set_id = st.get_int("set_id").value_or(0);
        details.push_back(EmojiDetail{
            .id = id,
            .emoji = em,
            .set_id = set_id,
            .pack_title = "",
        });
      }
    }
  }

  // Resolve pack titles
  for (auto &d : details) {
    if (d.set_id != 0) {
      auto it = pack_titles.find(d.set_id);
      if (it != pack_titles.end()) {
        d.pack_title = it->second;
      } else {
        auto set_res = client_->send_request(
            "getStickerSet", std::format(R"({{"set_id": {}}})", d.set_id), 5.0);
        if (set_res && set_res->get_string("@type").value_or("") != "error") {
          std::string t = set_res->get_string("title").value_or("");
          pack_titles[d.set_id] = t;
          d.pack_title = t;
        }
      }
    }
  }

  if (!opts.filter.empty()) {
    std::vector<EmojiDetail> filtered;
    for (const auto &d : details) {
      if (contains_ignore_case(d.id, opts.filter) ||
          contains_ignore_case(d.emoji, opts.filter) ||
          contains_ignore_case(d.pack_title, opts.filter)) {
        filtered.push_back(d);
      }
    }
    details = std::move(filtered);
  }

  auto build_status_item_json_obj = [](const EmojiDetail &d) {
    json_object *item_obj = json_object_new_object();
    json_object_object_add(item_obj, "custom_emoji_id",
                           json_object_new_string(d.id.c_str()));
    json_object_object_add(item_obj, "emoji",
                           json_object_new_string(d.emoji.c_str()));
    json_object_object_add(item_obj, "set_id", json_object_new_int64(d.set_id));
    json_object_object_add(item_obj, "pack_title",
                           json_object_new_string(d.pack_title.c_str()));
    return item_obj;
  };

  // Render output
  if (options_.format == fmt::OutputFormat::JsonL) {
    for (const auto &d : details) {
      json_object *item_obj = build_status_item_json_obj(d);
      std::cout << json_object_to_json_string_ext(item_obj,
                                                  JSON_C_TO_STRING_PLAIN)
                << "\n";
      json_object_put(item_obj);
    }
  } else if (options_.format == fmt::OutputFormat::Json) {
    json_object *arr = json_object_new_array();
    for (const auto &d : details) {
      // NOLINTNEXTLINE(readability-suspicious-call-argument)
      json_object_array_add(arr, build_status_item_json_obj(d));
    }
    int flags = options_.pretty
                    ? (JSON_C_TO_STRING_PRETTY | JSON_C_TO_STRING_SPACED)
                    : JSON_C_TO_STRING_PLAIN;
    std::cout << json_object_to_json_string_ext(arr, flags) << "\n";
    json_object_put(arr);
  } else if (options_.format == fmt::OutputFormat::Markdown) {
    std::cout << "| Custom Emoji ID | Emoji | Sticker Pack |\n";
    std::cout << "| :--- | :---: | :--- |\n";
    for (const auto &d : details) {
      std::cout << std::format(
          "| `{}` | {} | {} |\n", d.id, d.emoji.empty() ? "-" : d.emoji,
          d.pack_title.empty() ? "Standard" : d.pack_title);
    }
  } else {
    // Human format
    std::cout << std::format("{:<22} {:<8} {}\n", "EMOJI ID", "EMOJI",
                             "PACK/TITLE");
    std::cout << std::string(65, '-') << "\n";
    for (const auto &d : details) {
      std::cout << std::format(
          "{:<22} {:<8} {}\n", d.id, d.emoji.empty() ? "-" : d.emoji,
          d.pack_title.empty() ? "Telegram Status" : d.pack_title);
    }
  }

  return 0;
}

std::expected<int, std::string>
App::cmd_status_set(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("status", "set");
    return 0;
  }

  StatusSetOptions opts;
  std::string err;
  if (!parse_status_set_args(args, opts, err)) {
    print_subcommand_help("status", "set");
    return std::unexpected(err.empty() ? "Invalid arguments for status set"
                                       : err);
  }

  auto auth_res = ensure_authenticated();
  if (!auth_res) {
    return std::unexpected(auth_res.error());
  }

  if (opts.chat_id != 0) {
    ensure_chat_loaded(opts.chat_id);
  }

  std::string method =
      (opts.chat_id != 0) ? "setChatEmojiStatus" : "setEmojiStatus";
  std::string req = build_set_emoji_status_json(opts);
  auto res = client_->send_request(method, req, 15.0);
  if (!res) {
    return std::unexpected("Failed to set emoji status: " + res.error());
  }

  if (res->get_string("@type").value_or("") == "error") {
    int64_t code = res->get_int("code").value_or(0);
    std::string msg = res->get_string("message").value_or("Unknown error");
    return std::unexpected(std::format("TDLib Error [{}]: {}", code, msg));
  }

  if (options_.format == fmt::OutputFormat::Json ||
      options_.format == fmt::OutputFormat::JsonL) {
    std::cout << res->to_string() << "\n";
  } else {
    if (opts.duration_seconds > 0) {
      std::cout << std::format("✓ Custom emoji status set successfully (Emoji "
                               "ID: {}, Duration: {}s)\n",
                               opts.custom_emoji_id, opts.duration_seconds);
    } else {
      std::cout << std::format(
          "✓ Custom emoji status set successfully (Emoji ID: {}, Indefinite)\n",
          opts.custom_emoji_id);
    }
  }

  return 0;
}

std::expected<int, std::string>
App::cmd_status_clear(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("status", "clear");
    return 0;
  }

  StatusClearOptions opts;
  std::string err;
  if (!parse_status_clear_args(args, opts, err)) {
    print_subcommand_help("status", "clear");
    return std::unexpected(err.empty() ? "Invalid arguments for status clear"
                                       : err);
  }

  auto auth_res = ensure_authenticated();
  if (!auth_res) {
    return std::unexpected(auth_res.error());
  }

  if (opts.chat_id != 0) {
    ensure_chat_loaded(opts.chat_id);
  }

  std::string method =
      (opts.chat_id != 0) ? "setChatEmojiStatus" : "setEmojiStatus";
  std::string req = build_clear_emoji_status_json(opts.chat_id);
  auto res = client_->send_request(method, req, 15.0);
  if (!res) {
    return std::unexpected("Failed to clear emoji status: " + res.error());
  }

  if (res->get_string("@type").value_or("") == "error") {
    int64_t code = res->get_int("code").value_or(0);
    std::string msg = res->get_string("message").value_or("Unknown error");
    return std::unexpected(std::format("TDLib Error [{}]: {}", code, msg));
  }

  if (options_.format == fmt::OutputFormat::Json ||
      options_.format == fmt::OutputFormat::JsonL) {
    std::cout << res->to_string() << "\n";
  } else {
    std::cout << "✓ Custom emoji status cleared successfully\n";
  }

  return 0;
}

std::expected<int, std::string>
App::cmd_status_current(const std::vector<std::string> & /*args*/) {
  return fail(ExitCode::Error, "status current is not implemented yet");
}

} // namespace grm
