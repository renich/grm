#include "grm/cmd_status.hpp"
#include "grm/app.hpp"
#include "grm/command_specs.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/logger.hpp"
#include "grm/string_utils.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <format>
#include <iostream>
#include <ranges>
#include <string>
#include <string_view>
#include <unistd.h>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace grm {

namespace {

struct InfoField {
  std::string key;
  std::string label;
  std::string value;
  bool raw_json{false};
};

[[nodiscard]] std::string to_lower_ascii(std::string_view input) {
  std::string out(input);
  for (char &ch : out) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return out;
}

[[nodiscard]] bool contains_ignore_case(std::string_view haystack,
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

void print_status_rows(const std::vector<std::vector<InfoField>> &rows,
                       const CliOptions &opts, std::ostream &out) {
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
    out << "No emoji statuses found.\n";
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
    out << std::format("{:<20}", header[c].label);
  }
  out << '\n' << std::string(65, '-') << '\n';
  for (const auto &row : rows) {
    const auto fields = filter_info_fields(row, opts.fields);
    for (size_t c = 0; c < fields.size(); ++c) {
      if (c > 0) {
        out << "  ";
      }
      out << std::format("{:<20}",
                         fields[c].value.empty() ? "-" : fields[c].value);
    }
    out << '\n';
  }
}

void emit_status_mutation(const CliOptions &opts, std::string_view action,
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

[[nodiscard]] std::string get_sticker_custom_emoji_id(const JsonValue &st) {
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

[[nodiscard]] std::expected<JsonValue, std::string>
send_tdlib_checked(TdClient &client, const std::string &method,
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
    return std::unexpected(
        std::format("{}: TDLib Error [{}]: {}", context, code, msg));
  }
  return *res;
}

[[nodiscard]] std::expected<void, std::string> collect_custom_emoji_pack_ids(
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
    const int64_t set_id = s.get_int("id").value_or(0);
    const std::string title = s.get_string("title").value_or("");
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
      const std::string cid = get_sticker_custom_emoji_id(st);
      if (!cid.empty()) {
        emoji_ids.push_back(cid);
      }
    }
  }
  return {};
}

} // namespace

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

  auto direct = parse_int32(str);
  if (direct && *direct >= 0) {
    return *direct;
  }

  int64_t total_secs = 0;
  size_t idx = 0;
  while (idx < str.size()) {
    const size_t num_start = idx;
    while (idx < str.size() &&
           std::isdigit(static_cast<unsigned char>(str[idx]))) {
      idx++;
    }
    if (num_start == idx) {
      return std::unexpected("Invalid duration format: " + std::string(str));
    }
    const std::string_view num_part = str.substr(num_start, idx - num_start);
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

    if (total_secs < 0 || total_secs > 315360000) {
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
    return std::format(R"({{"chat_id": {}, "emoji_status": null}})", chat_id);
  }
  return R"({"emoji_status": null})";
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
  const std::vector<std::string> sub_opts(args.begin() + 1, args.end());

  if (sub == "ls" || sub == "list") {
    return cmd_status_ls(sub_opts);
  }
  if (sub == "current") {
    return cmd_status_current(sub_opts);
  }
  if (sub == "set") {
    return cmd_status_set(sub_opts);
  }
  if (sub == "clear" || sub == "unset" || sub == "rm") {
    return cmd_status_clear(sub_opts);
  }

  print_status_help(options_.format);
  return fail(ExitCode::Usage, "Unknown status subcommand: " + sub);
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
    return fail(ExitCode::Usage,
                err.empty() ? "Invalid arguments for status ls" : err);
  }

  if (auto auth_res = ensure_authenticated(); !auth_res) {
    return std::unexpected(auth_res.error());
  }

  std::vector<std::string> emoji_ids;
  std::unordered_map<int64_t, std::string> pack_titles;

  if (opts.recent) {
    auto res =
        send_tdlib_checked(*client_, "getRecentEmojiStatuses", "{}", 10.0,
                           "Failed to fetch recent emoji statuses");
    if (!res) {
      return fail(ExitCode::TdError, res.error());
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
    if (auto pack_res =
            collect_custom_emoji_pack_ids(*client_, emoji_ids, pack_titles);
        !pack_res) {
      return fail(ExitCode::TdError, pack_res.error());
    }
  } else {
    if (auto pack_res =
            collect_custom_emoji_pack_ids(*client_, emoji_ids, pack_titles);
        !pack_res) {
      return fail(ExitCode::TdError, pack_res.error());
    }

    auto res =
        send_tdlib_checked(*client_, "getDefaultEmojiStatuses", "{}", 10.0,
                           "Failed to fetch default emoji statuses");
    if (!res) {
      return fail(ExitCode::TdError, res.error());
    }
    for (const auto &id_val : res->get_array("custom_emoji_ids")) {
      if (auto s = id_val.as_string()) {
        emoji_ids.push_back(*s);
      } else if (auto n = id_val.as_int64()) {
        emoji_ids.push_back(std::to_string(*n));
      }
    }
  }

  std::vector<std::string> unique_ids;
  std::unordered_set<std::string> seen;
  for (const auto &id : emoji_ids) {
    if (!id.empty() && seen.insert(id).second) {
      unique_ids.push_back(id);
    }
  }

  struct EmojiDetail {
    std::string id;
    std::string emoji;
    int64_t set_id{0};
    std::string pack_title;
  };
  std::vector<EmojiDetail> details;

  for (size_t i = 0; i < unique_ids.size(); i += 50) {
    const size_t end = std::min(i + 50, unique_ids.size());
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

    const std::string req =
        std::format(R"({{"custom_emoji_ids": {}}})", ids_json);
    auto stickers_res =
        send_tdlib_checked(*client_, "getCustomEmojiStickers", req, 10.0,
                           "Failed to resolve custom emoji stickers");
    if (!stickers_res) {
      return fail(ExitCode::TdError, stickers_res.error());
    }
    for (const auto &st : stickers_res->get_array("stickers")) {
      const std::string id = get_sticker_custom_emoji_id(st);
      if (id.empty()) {
        continue;
      }
      details.push_back(EmojiDetail{
          .id = id,
          .emoji = st.get_string("emoji").value_or(""),
          .set_id = st.get_int("set_id").value_or(0),
          .pack_title = "",
      });
    }
  }

  for (auto &d : details) {
    if (d.set_id == 0) {
      continue;
    }
    if (auto it = pack_titles.find(d.set_id); it != pack_titles.end()) {
      d.pack_title = it->second;
      continue;
    }
    auto set_res = client_->send_request(
        "getStickerSet", std::format(R"({{"set_id": {}}})", d.set_id), 5.0);
    if (set_res && set_res->get_string("@type").value_or("") != "error") {
      const std::string t = set_res->get_string("title").value_or("");
      pack_titles[d.set_id] = t;
      d.pack_title = t;
    }
  }

  if (!opts.filter.empty()) {
    std::erase_if(details, [&](const EmojiDetail &d) {
      return !contains_ignore_case(d.id, opts.filter) &&
             !contains_ignore_case(d.emoji, opts.filter) &&
             !contains_ignore_case(d.pack_title, opts.filter);
    });
  }

  std::vector<std::vector<InfoField>> rows;
  rows.reserve(details.size());
  for (const auto &d : details) {
    rows.push_back({
        {"custom_emoji_id", "EMOJI ID", d.id, false},
        {"emoji", "EMOJI", d.emoji, false},
        {"set_id", "SET ID", std::to_string(d.set_id), true},
        {"pack_title", "PACK/TITLE", d.pack_title, false},
    });
  }
  print_status_rows(rows, options_, std::cout);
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
    return fail(ExitCode::Usage,
                err.empty() ? "Invalid arguments for status set" : err);
  }

  std::vector<fmt::MutationField> details = {
      {"custom_emoji_id", opts.custom_emoji_id, false},
      {"duration_seconds", std::to_string(opts.duration_seconds), true},
      {"scope", opts.chat_id != 0 ? "chat" : "user", false},
  };
  if (opts.chat_id != 0) {
    details.push_back({"chat_id", std::to_string(opts.chat_id), true});
  }

  if (options_.dry_run) {
    emit_status_mutation(
        options_, "status.set",
        std::format("Would set emoji status {}", opts.custom_emoji_id),
        std::move(details));
    return 0;
  }

  if (auto auth_res = ensure_authenticated(); !auth_res) {
    return std::unexpected(auth_res.error());
  }
  if (opts.chat_id != 0) {
    ensure_chat_loaded(opts.chat_id);
  }

  const std::string method =
      (opts.chat_id != 0) ? "setChatEmojiStatus" : "setEmojiStatus";
  const std::string req = build_set_emoji_status_json(opts);
  auto res = send_tdlib_checked(*client_, method, req, 15.0,
                                "Failed to set emoji status");
  if (!res) {
    return fail(ExitCode::TdError, res.error());
  }

  emit_status_mutation(options_, "status.set",
                       std::format("Set emoji status {}", opts.custom_emoji_id),
                       std::move(details));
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
    return fail(ExitCode::Usage,
                err.empty() ? "Invalid arguments for status clear" : err);
  }

  std::vector<fmt::MutationField> details = {
      {"scope", opts.chat_id != 0 ? "chat" : "user", false},
  };
  if (opts.chat_id != 0) {
    details.push_back({"chat_id", std::to_string(opts.chat_id), true});
  }

  if (options_.dry_run) {
    emit_status_mutation(options_, "status.clear", "Would clear emoji status",
                         std::move(details));
    return 0;
  }

  if (auto auth_res = ensure_authenticated(); !auth_res) {
    return std::unexpected(auth_res.error());
  }
  if (opts.chat_id != 0) {
    ensure_chat_loaded(opts.chat_id);
  }

  const std::string method =
      (opts.chat_id != 0) ? "setChatEmojiStatus" : "setEmojiStatus";
  const std::string req = build_clear_emoji_status_json(opts.chat_id);
  auto res = send_tdlib_checked(*client_, method, req, 15.0,
                                "Failed to clear emoji status");
  if (!res) {
    return fail(ExitCode::TdError, res.error());
  }

  emit_status_mutation(options_, "status.clear", "Cleared emoji status",
                       std::move(details));
  return 0;
}

std::expected<int, std::string>
App::cmd_status_current(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("status", "current");
    return 0;
  }

  StatusClearOptions opts;
  std::string err;
  if (!parse_status_clear_args(args, opts, err)) {
    return fail(ExitCode::Usage,
                err.empty() ? "Invalid arguments for status current" : err);
  }

  if (auto auth_res = ensure_authenticated(); !auth_res) {
    return std::unexpected(auth_res.error());
  }

  JsonValue entity;
  if (opts.chat_id != 0) {
    ensure_chat_loaded(opts.chat_id);
    auto chat_res = send_tdlib_checked(
        *client_, "getChat", std::format(R"({{"chat_id": {}}})", opts.chat_id),
        5.0, "Failed to fetch chat");
    if (!chat_res) {
      return fail(ExitCode::TdError, chat_res.error());
    }
    entity = std::move(*chat_res);
  } else {
    auto me_res = send_tdlib_checked(*client_, "getMe", "{}", 5.0,
                                     "Failed to fetch user");
    if (!me_res) {
      return fail(ExitCode::TdError, me_res.error());
    }
    entity = std::move(*me_res);
  }

  const int64_t entity_id =
      (opts.chat_id != 0) ? opts.chat_id : entity.get_int("id").value_or(0);
  bool active = false;
  std::string status_type = "none";
  std::string custom_emoji_id;
  std::string gift_title;
  std::string gift_name;
  int64_t expiration_date = 0;

  if (auto st = entity.get_object("emoji_status"); st && !st->is_null()) {
    active = true;
    expiration_date = st->get_int("expiration_date").value_or(0);
    if (auto t = st->get_object("type")) {
      status_type = t->get_type().value_or("unknown");
      if (auto s = t->get_string("custom_emoji_id")) {
        custom_emoji_id = *s;
      } else if (auto n = t->get_int("custom_emoji_id")) {
        custom_emoji_id = std::to_string(*n);
      } else if (auto ms = t->get_string("model_custom_emoji_id")) {
        custom_emoji_id = *ms;
      } else if (auto mn = t->get_int("model_custom_emoji_id")) {
        custom_emoji_id = std::to_string(*mn);
      }
      gift_title = t->get_string("gift_title").value_or("");
      gift_name = t->get_string("gift_name").value_or("");
    }
  }

  std::string fallback_emoji;
  if (!custom_emoji_id.empty()) {
    const std::string req = std::format(R"({{"custom_emoji_ids": ["{}"]}})",
                                        escape_json_string(custom_emoji_id));
    if (auto stickers =
            client_->send_request("getCustomEmojiStickers", req, 5.0)) {
      const auto arr = stickers->get_array("stickers");
      if (!arr.empty()) {
        fallback_emoji = arr.front().get_string("emoji").value_or("");
      }
    }
  }

  std::vector<InfoField> fields = {
      {"scope", "Scope", opts.chat_id != 0 ? "chat" : "user", false},
      {"target_id", "Target ID", std::to_string(entity_id), true},
      {"active", "Active", active ? "true" : "false", true},
      {"type", "Type", status_type, false},
      {"custom_emoji_id", "Custom Emoji ID", custom_emoji_id, false},
      {"emoji", "Emoji", fallback_emoji, false},
      {
          "expiration_date",
          "Expiration Timestamp",
          std::to_string(expiration_date),
          true,
      },
      {
          "expires_at",
          "Expires At",
          expiration_date > 0 ? fmt::format_iso8601(expiration_date) : "never",
          false,
      },
  };
  if (!gift_title.empty()) {
    fields.push_back({"gift_title", "Gift Title", gift_title, false});
  }
  if (!gift_name.empty()) {
    fields.push_back({"gift_name", "Gift Name", gift_name, false});
  }

  print_info_record(fields, options_, std::cout);
  return 0;
}

} // namespace grm
