#include "grm/app.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/logger.hpp"
#include "grm/payloads.hpp"
#include "grm/string_utils.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <format>
#include <iostream>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <thread>
#include <unistd.h>
#include <vector>

namespace grm {

namespace {

struct InfoField {
  std::string key;
  std::string label;
  std::string value;
  bool raw_json{false};
};

struct FolderFilterFlags {
  std::optional<bool> include_groups;
  std::optional<bool> include_channels;
  std::optional<bool> include_bots;
  std::optional<bool> include_contacts;
  std::optional<bool> include_non_contacts;
  std::optional<bool> exclude_muted;
  std::optional<bool> exclude_read;
  std::optional<bool> exclude_archived;
};

struct FolderCreateOptions {
  std::string title;
  std::string icon{"Custom"};
  int32_t color_id{-1};
  bool is_shareable{false};
  FolderFilterFlags filters;
  std::vector<int64_t> included_ids;
  std::vector<int64_t> pinned_ids;
  std::vector<int64_t> excluded_ids;
};

struct FolderEditOptions {
  int32_t folder_id{0};
  std::optional<std::string> title;
  std::optional<std::string> icon;
  std::optional<int32_t> color_id;
  std::optional<bool> is_shareable;
  FolderFilterFlags filters;
  std::optional<std::vector<int64_t>> replace_included_ids;
  std::optional<std::vector<int64_t>> replace_pinned_ids;
  std::optional<std::vector<int64_t>> replace_excluded_ids;
  std::vector<int64_t> add_chats;
  std::vector<int64_t> remove_chats;
  std::vector<int64_t> pin_chats;
  std::vector<int64_t> unpin_chats;
  std::vector<int64_t> add_excluded_chats;
  std::vector<int64_t> remove_excluded_chats;
};

struct FolderInviteOptions {
  enum class Action : std::uint8_t { List, Create, Delete };
  Action action{Action::List};
  int32_t folder_id{0};
  std::string name;
  std::string invite_link;
  std::vector<int64_t> chat_ids;
};

[[nodiscard]] std::string to_lower_ascii(std::string_view input) {
  std::string out(input);
  for (char &ch : out) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return out;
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

void print_table_rows(const std::vector<std::vector<InfoField>> &rows,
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
    out << "No invite links found.\n";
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

  for (size_t r = 0; r < rows.size(); ++r) {
    if (r > 0) {
      out << "---\n";
    }
    const auto fields = filter_info_fields(rows[r], opts.fields);
    for (const auto &col : fields) {
      out << col.label << ": " << col.value << '\n';
    }
  }
}

void emit_folder_mutation(const CliOptions &opts, std::string_view action,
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

[[nodiscard]] std::string extract_folder_title(const JsonValue &item) {
  if (auto name_obj = item.get_object("name")) {
    if (auto text_obj = name_obj->get_object("text")) {
      if (auto t = text_obj->get_string("text")) {
        return *t;
      }
    }
  }
  return item.get_string("title").value_or("");
}

void push_unique_id(std::vector<int64_t> &vec, int64_t id) {
  if (std::ranges::find(vec, id) == vec.end()) {
    vec.push_back(id);
  }
}

[[nodiscard]] std::string join_ids_json(const std::vector<int64_t> &ids) {
  std::string out = "[";
  for (size_t i = 0; i < ids.size(); ++i) {
    if (i > 0) {
      out += ',';
    }
    out += std::to_string(ids[i]);
  }
  out += ']';
  return out;
}

[[nodiscard]] std::string join_ids_csv(const std::vector<int64_t> &ids) {
  std::string out;
  for (size_t i = 0; i < ids.size(); ++i) {
    if (i > 0) {
      out += ',';
    }
    out += std::to_string(ids[i]);
  }
  return out;
}

[[nodiscard]] std::expected<void, std::string>
append_csv_ids(std::string_view raw, std::vector<int64_t> &out) {
  while (!raw.empty()) {
    const auto pos = raw.find(',');
    std::string_view token =
        (pos == std::string_view::npos) ? raw : raw.substr(0, pos);
    token = trim(token);
    if (!token.empty()) {
      auto cid = parse_int64(token);
      if (!cid) {
        return std::unexpected(
            std::format("Invalid chat ID in list: '{}'", token));
      }
      push_unique_id(out, *cid);
    }
    if (pos == std::string_view::npos) {
      break;
    }
    raw.remove_prefix(pos + 1);
  }
  return {};
}

[[nodiscard]] std::expected<bool, std::string>
parse_bool_value(std::string_view raw) {
  const std::string lower = to_lower_ascii(raw);
  if (lower == "true" || lower == "1" || lower == "yes") {
    return true;
  }
  if (lower == "false" || lower == "0" || lower == "no") {
    return false;
  }
  return std::unexpected("Invalid boolean value: '" + std::string(raw) +
                         "' (expected true or false)");
}

[[nodiscard]] std::expected<int32_t, std::string>
parse_folder_color_id(std::string_view raw) {
  auto val = parse_int32(raw);
  if (!val) {
    return std::unexpected("Invalid color ID: " + std::string(raw));
  }
  // TDLib chatFolder color_id must be in [-1, 6], where -1 disables folder tag
  // color.
  if (*val < -1 || *val > 6) {
    return std::unexpected("Invalid color ID: must be between -1 and 6 (got " +
                           std::to_string(*val) + ")");
  }
  return *val;
}

[[nodiscard]] bool try_parse_filter_flag(std::string_view arg,
                                         FolderFilterFlags &filters,
                                         std::string &error) {
  struct FilterMapping {
    std::string_view long_name;
    std::string_view short_name;
    std::optional<bool> FolderFilterFlags::*member;
  };
  static constexpr std::array<FilterMapping, 8> kMappings = {
      {
          {"--include-groups", "-g", &FolderFilterFlags::include_groups},
          {"--include-channels", "-c", &FolderFilterFlags::include_channels},
          {"--include-bots", "-b", &FolderFilterFlags::include_bots},
          {"--include-contacts", "-C", &FolderFilterFlags::include_contacts},
          {
              "--include-non-contacts",
              "-N",
              &FolderFilterFlags::include_non_contacts,
          },
          {"--exclude-muted", "", &FolderFilterFlags::exclude_muted},
          {"--exclude-read", "", &FolderFilterFlags::exclude_read},
          {"--exclude-archived", "", &FolderFilterFlags::exclude_archived},
      },
  };

  for (const auto &m : kMappings) {
    if (arg == m.long_name || (!m.short_name.empty() && arg == m.short_name)) {
      filters.*m.member = true;
      return true;
    }
    if (arg.starts_with(m.long_name) && arg.size() > m.long_name.size() &&
        arg[m.long_name.size()] == '=') {
      auto b = parse_bool_value(arg.substr(m.long_name.size() + 1));
      if (!b) {
        error = b.error();
        return false;
      }
      filters.*m.member = *b;
      return true;
    }
  }
  return false;
}

[[nodiscard]] fmt::ChatFolderSummary
extract_folder_summary(int32_t fid, const JsonValue &meta,
                       const JsonValue *detail) {
  const JsonValue &src = (detail != nullptr) ? *detail : meta;
  fmt::ChatFolderSummary summary;
  summary.id = fid;
  summary.title = extract_folder_title(meta);
  if (summary.title.empty() && detail != nullptr) {
    summary.title = extract_folder_title(*detail);
  }
  if (summary.title.empty()) {
    summary.title = "Folder " + std::to_string(fid);
  }
  summary.icon = "Custom";
  if (auto icon_val = meta.get_object("icon")) {
    summary.icon = icon_val->get_string("name").value_or("Custom");
  } else if (auto icon_src = src.get_object("icon")) {
    summary.icon = icon_src->get_string("name").value_or("Custom");
  }
  summary.color_id = static_cast<int32_t>(
      src.get_int("color_id").value_or(meta.get_int("color_id").value_or(-1)));

  summary.include_groups = src.get_bool("include_groups").value_or(false);
  summary.include_channels = src.get_bool("include_channels").value_or(false);
  summary.include_bots = src.get_bool("include_bots").value_or(false);
  summary.include_contacts = src.get_bool("include_contacts").value_or(false);
  summary.include_non_contacts =
      src.get_bool("include_non_contacts").value_or(false);
  summary.exclude_muted = src.get_bool("exclude_muted").value_or(false);
  summary.exclude_read = src.get_bool("exclude_read").value_or(false);
  summary.exclude_archived = src.get_bool("exclude_archived").value_or(false);

  for (const auto &cid : src.get_array("pinned_chat_ids")) {
    if (auto id = cid.as_int64()) {
      summary.pinned_chat_ids.push_back(*id);
    }
  }
  for (const auto &cid : src.get_array("included_chat_ids")) {
    if (auto id = cid.as_int64()) {
      summary.included_chat_ids.push_back(*id);
    }
  }
  for (const auto &cid : src.get_array("excluded_chat_ids")) {
    if (auto id = cid.as_int64()) {
      summary.excluded_chat_ids.push_back(*id);
    }
  }
  return summary;
}

[[nodiscard]] std::expected<FolderCreateOptions, std::string>
parse_folder_create_args(const std::vector<std::string> &args) {
  FolderCreateOptions opts;
  bool title_set = false;
  bool end_of_options = false;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && arg.starts_with('-')) {
      std::string filter_err;
      if (try_parse_filter_flag(arg, opts.filters, filter_err)) {
        continue;
      }
      if (!filter_err.empty()) {
        return std::unexpected(filter_err);
      }

      if (arg == "-i" || arg == "--include-chats" || arg == "-p" ||
          arg == "--pinned-chats" || arg == "-e" || arg == "--exclude-chats" ||
          arg == "--icon" || arg == "--color" || arg == "--color-id") {
        if (i + 1 >= args.size()) {
          return std::unexpected(
              std::format("Missing value for {}", std::string(arg)));
        }
        const std::string_view val(args[++i]);
        if (arg == "-i" || arg == "--include-chats") {
          if (auto r = append_csv_ids(val, opts.included_ids); !r) {
            return std::unexpected(r.error());
          }
        } else if (arg == "-p" || arg == "--pinned-chats") {
          if (auto r = append_csv_ids(val, opts.pinned_ids); !r) {
            return std::unexpected(r.error());
          }
        } else if (arg == "-e" || arg == "--exclude-chats") {
          if (auto r = append_csv_ids(val, opts.excluded_ids); !r) {
            return std::unexpected(r.error());
          }
        } else if (arg == "--icon") {
          opts.icon = std::string(val);
        } else {
          auto color = parse_folder_color_id(val);
          if (!color) {
            return std::unexpected(color.error());
          }
          opts.color_id = *color;
        }
      } else if (arg.starts_with("--include-chats=")) {
        if (auto r = append_csv_ids(arg.substr(16), opts.included_ids); !r) {
          return std::unexpected(r.error());
        }
      } else if (arg.starts_with("--pinned-chats=")) {
        if (auto r = append_csv_ids(arg.substr(15), opts.pinned_ids); !r) {
          return std::unexpected(r.error());
        }
      } else if (arg.starts_with("--exclude-chats=")) {
        if (auto r = append_csv_ids(arg.substr(16), opts.excluded_ids); !r) {
          return std::unexpected(r.error());
        }
      } else if (arg.starts_with("--icon=")) {
        opts.icon = std::string(arg.substr(7));
      } else if (arg.starts_with("--color=") ||
                 arg.starts_with("--color-id=")) {
        const std::string_view val =
            arg.starts_with("--color=") ? arg.substr(8) : arg.substr(11);
        auto color = parse_folder_color_id(val);
        if (!color) {
          return std::unexpected(color.error());
        }
        opts.color_id = *color;
      } else if (arg == "--shareable" || arg == "--is-shareable") {
        opts.is_shareable = true;
      } else if (arg.starts_with("--shareable=") ||
                 arg.starts_with("--is-shareable=")) {
        const std::string_view val =
            arg.starts_with("--shareable=") ? arg.substr(12) : arg.substr(15);
        auto b = parse_bool_value(val);
        if (!b) {
          return std::unexpected(b.error());
        }
        opts.is_shareable = *b;
      } else {
        return std::unexpected("Unknown option: " + std::string(arg));
      }
      continue;
    }

    if (!title_set) {
      opts.title = args[i];
      title_set = true;
    } else {
      return std::unexpected("Unexpected extra argument: " + args[i]);
    }
  }

  if (!title_set || opts.title.empty()) {
    return std::unexpected("Usage: grm folder create <title> [options...]");
  }
  return opts;
}

[[nodiscard]] std::expected<FolderEditOptions, std::string>
parse_folder_edit_args(const std::vector<std::string> &args) {
  FolderEditOptions opts;
  bool fid_set = false;
  bool end_of_options = false;

  auto parse_value_id =
      [&](std::string_view opt,
          size_t &idx) -> std::expected<int64_t, std::string> {
    if (idx + 1 >= args.size()) {
      return std::unexpected(
          std::format("Missing value for {}", std::string(opt)));
    }
    auto cid = parse_int64(args[++idx]);
    if (!cid) {
      return std::unexpected("Invalid chat ID: " + args[idx]);
    }
    return *cid;
  };

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && arg.starts_with('-') &&
        !parse_int32(arg).has_value()) {
      std::string filter_err;
      if (try_parse_filter_flag(arg, opts.filters, filter_err)) {
        continue;
      }
      if (!filter_err.empty()) {
        return std::unexpected(filter_err);
      }

      if (arg == "-t" || arg == "--title") {
        if (i + 1 >= args.size()) {
          return std::unexpected(
              std::format("Missing value for {}", std::string(arg)));
        }
        opts.title = args[++i];
      } else if (arg.starts_with("--title=")) {
        opts.title = std::string(arg.substr(8));
      } else if (arg == "--icon") {
        if (i + 1 >= args.size()) {
          return std::unexpected("Missing value for --icon");
        }
        opts.icon = args[++i];
      } else if (arg.starts_with("--icon=")) {
        opts.icon = std::string(arg.substr(7));
      } else if (arg == "--color" || arg == "--color-id") {
        if (i + 1 >= args.size()) {
          return std::unexpected(
              std::format("Missing value for {}", std::string(arg)));
        }
        auto c = parse_folder_color_id(args[++i]);
        if (!c) {
          return std::unexpected(c.error());
        }
        opts.color_id = *c;
      } else if (arg.starts_with("--color=") ||
                 arg.starts_with("--color-id=")) {
        const std::string_view val =
            arg.starts_with("--color=") ? arg.substr(8) : arg.substr(11);
        auto c = parse_folder_color_id(val);
        if (!c) {
          return std::unexpected(c.error());
        }
        opts.color_id = *c;
      } else if (arg == "--shareable" || arg == "--is-shareable") {
        opts.is_shareable = true;
      } else if (arg == "--no-shareable") {
        opts.is_shareable = false;
      } else if (arg.starts_with("--shareable=") ||
                 arg.starts_with("--is-shareable=")) {
        const std::string_view val =
            arg.starts_with("--shareable=") ? arg.substr(12) : arg.substr(15);
        auto b = parse_bool_value(val);
        if (!b) {
          return std::unexpected(b.error());
        }
        opts.is_shareable = *b;
      } else if (arg == "-a" || arg == "--add-chat") {
        auto cid = parse_value_id(arg, i);
        if (!cid) {
          return std::unexpected(cid.error());
        }
        push_unique_id(opts.add_chats, *cid);
      } else if (arg.starts_with("--add-chat=")) {
        auto cid = parse_int64(arg.substr(11));
        if (!cid) {
          return std::unexpected("Invalid chat ID: " +
                                 std::string(arg.substr(11)));
        }
        push_unique_id(opts.add_chats, *cid);
      } else if (arg == "-r" || arg == "--remove-chat") {
        auto cid = parse_value_id(arg, i);
        if (!cid) {
          return std::unexpected(cid.error());
        }
        push_unique_id(opts.remove_chats, *cid);
      } else if (arg.starts_with("--remove-chat=")) {
        auto cid = parse_int64(arg.substr(14));
        if (!cid) {
          return std::unexpected("Invalid chat ID: " +
                                 std::string(arg.substr(14)));
        }
        push_unique_id(opts.remove_chats, *cid);
      } else if (arg == "-P" || arg == "--pin-chat") {
        auto cid = parse_value_id(arg, i);
        if (!cid) {
          return std::unexpected(cid.error());
        }
        push_unique_id(opts.pin_chats, *cid);
      } else if (arg.starts_with("--pin-chat=")) {
        auto cid = parse_int64(arg.substr(11));
        if (!cid) {
          return std::unexpected("Invalid chat ID: " +
                                 std::string(arg.substr(11)));
        }
        push_unique_id(opts.pin_chats, *cid);
      } else if (arg == "-U" || arg == "--unpin-chat") {
        auto cid = parse_value_id(arg, i);
        if (!cid) {
          return std::unexpected(cid.error());
        }
        push_unique_id(opts.unpin_chats, *cid);
      } else if (arg.starts_with("--unpin-chat=")) {
        auto cid = parse_int64(arg.substr(13));
        if (!cid) {
          return std::unexpected("Invalid chat ID: " +
                                 std::string(arg.substr(13)));
        }
        push_unique_id(opts.unpin_chats, *cid);
      } else if (arg == "--add-excluded-chat") {
        auto cid = parse_value_id(arg, i);
        if (!cid) {
          return std::unexpected(cid.error());
        }
        push_unique_id(opts.add_excluded_chats, *cid);
      } else if (arg.starts_with("--add-excluded-chat=")) {
        auto cid = parse_int64(arg.substr(20));
        if (!cid) {
          return std::unexpected("Invalid chat ID: " +
                                 std::string(arg.substr(20)));
        }
        push_unique_id(opts.add_excluded_chats, *cid);
      } else if (arg == "--remove-excluded-chat") {
        auto cid = parse_value_id(arg, i);
        if (!cid) {
          return std::unexpected(cid.error());
        }
        push_unique_id(opts.remove_excluded_chats, *cid);
      } else if (arg.starts_with("--remove-excluded-chat=")) {
        auto cid = parse_int64(arg.substr(23));
        if (!cid) {
          return std::unexpected("Invalid chat ID: " +
                                 std::string(arg.substr(23)));
        }
        push_unique_id(opts.remove_excluded_chats, *cid);
      } else if (arg == "-i" || arg == "--include-chats") {
        if (i + 1 >= args.size()) {
          return std::unexpected(
              std::format("Missing value for {}", std::string(arg)));
        }
        std::vector<int64_t> ids;
        if (auto r = append_csv_ids(args[++i], ids); !r) {
          return std::unexpected(r.error());
        }
        opts.replace_included_ids = std::move(ids);
      } else if (arg.starts_with("--include-chats=")) {
        std::vector<int64_t> ids;
        if (auto r = append_csv_ids(arg.substr(16), ids); !r) {
          return std::unexpected(r.error());
        }
        opts.replace_included_ids = std::move(ids);
      } else if (arg == "-p" || arg == "--pinned-chats") {
        if (i + 1 >= args.size()) {
          return std::unexpected(
              std::format("Missing value for {}", std::string(arg)));
        }
        std::vector<int64_t> ids;
        if (auto r = append_csv_ids(args[++i], ids); !r) {
          return std::unexpected(r.error());
        }
        opts.replace_pinned_ids = std::move(ids);
      } else if (arg.starts_with("--pinned-chats=")) {
        std::vector<int64_t> ids;
        if (auto r = append_csv_ids(arg.substr(15), ids); !r) {
          return std::unexpected(r.error());
        }
        opts.replace_pinned_ids = std::move(ids);
      } else if (arg == "-e" || arg == "--exclude-chats") {
        if (i + 1 >= args.size()) {
          return std::unexpected(
              std::format("Missing value for {}", std::string(arg)));
        }
        std::vector<int64_t> ids;
        if (auto r = append_csv_ids(args[++i], ids); !r) {
          return std::unexpected(r.error());
        }
        opts.replace_excluded_ids = std::move(ids);
      } else if (arg.starts_with("--exclude-chats=")) {
        std::vector<int64_t> ids;
        if (auto r = append_csv_ids(arg.substr(16), ids); !r) {
          return std::unexpected(r.error());
        }
        opts.replace_excluded_ids = std::move(ids);
      } else {
        return std::unexpected("Unknown option: " + std::string(arg));
      }
      continue;
    }

    if (!fid_set) {
      auto fid_res = parse_int32(arg);
      if (!fid_res || *fid_res <= 0) {
        return std::unexpected(fid_res
                                   ? ("Invalid folder ID: " + std::string(arg))
                                   : fid_res.error());
      }
      opts.folder_id = *fid_res;
      fid_set = true;
    } else {
      return std::unexpected("Unexpected extra argument: " + args[i]);
    }
  }

  if (!fid_set) {
    return std::unexpected("Usage: grm folder edit <folder_id> [options...]");
  }
  return opts;
}

[[nodiscard]] std::expected<FolderInviteOptions, std::string>
parse_folder_invite_args(const std::vector<std::string> &args) {
  if (args.empty()) {
    return std::unexpected(
        "Usage: grm folder invite <ls|create|delete> <folder_id> [options]");
  }

  FolderInviteOptions opts;
  size_t start_idx = 0;
  bool subcommand_mode = false;
  const std::string_view first(args[0]);
  if (first == "ls" || first == "list") {
    opts.action = FolderInviteOptions::Action::List;
    subcommand_mode = true;
    start_idx = 1;
  } else if (first == "create") {
    opts.action = FolderInviteOptions::Action::Create;
    subcommand_mode = true;
    start_idx = 1;
  } else if (first == "delete" || first == "rm") {
    opts.action = FolderInviteOptions::Action::Delete;
    subcommand_mode = true;
    start_idx = 1;
  }

  bool fid_set = false;
  bool action_flag_set = false;
  bool end_of_options = false;
  std::vector<std::string> extras;

  for (size_t i = start_idx; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && arg == "--create") {
      if (subcommand_mode || action_flag_set) {
        return std::unexpected("Conflicting invite link action flags");
      }
      opts.action = FolderInviteOptions::Action::Create;
      action_flag_set = true;
    } else if (!end_of_options && arg == "--delete") {
      if (subcommand_mode || action_flag_set) {
        return std::unexpected("Conflicting invite link action flags");
      }
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for --delete");
      }
      opts.action = FolderInviteOptions::Action::Delete;
      opts.invite_link = args[++i];
      action_flag_set = true;
    } else if (!end_of_options && arg.starts_with("--delete=")) {
      if (subcommand_mode || action_flag_set) {
        return std::unexpected("Conflicting invite link action flags");
      }
      opts.action = FolderInviteOptions::Action::Delete;
      opts.invite_link = std::string(arg.substr(9));
      action_flag_set = true;
    } else if (!end_of_options && (arg == "--name" || arg == "-N")) {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for --name");
      }
      opts.name = args[++i];
    } else if (!end_of_options && arg.starts_with("--name=")) {
      opts.name = std::string(arg.substr(7));
    } else if (!end_of_options && arg == "--link") {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for --link");
      }
      opts.invite_link = args[++i];
    } else if (!end_of_options && arg.starts_with("--link=")) {
      opts.invite_link = std::string(arg.substr(7));
    } else if (!end_of_options && (arg == "--chats" || arg == "-c")) {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for --chats");
      }
      if (auto r = append_csv_ids(args[++i], opts.chat_ids); !r) {
        return std::unexpected(r.error());
      }
    } else if (!end_of_options && arg.starts_with("--chats=")) {
      if (auto r = append_csv_ids(arg.substr(8), opts.chat_ids); !r) {
        return std::unexpected(r.error());
      }
    } else if (!end_of_options && arg.starts_with('-')) {
      return std::unexpected("Unknown option: " + std::string(arg));
    } else if (!fid_set) {
      auto fid = parse_int32(arg);
      if (!fid || *fid <= 0) {
        return std::unexpected("Invalid folder ID: " + std::string(arg));
      }
      opts.folder_id = *fid;
      fid_set = true;
    } else {
      extras.push_back(args[i]);
    }
  }

  if (!fid_set) {
    return std::unexpected(
        "Usage: grm folder invite <ls|create|delete> <folder_id> [options]");
  }
  if (opts.action == FolderInviteOptions::Action::Delete) {
    if (opts.invite_link.empty() && !extras.empty()) {
      opts.invite_link = extras[0];
      extras.erase(extras.begin());
    }
    if (opts.invite_link.empty()) {
      return std::unexpected(
          "Missing invite link URL for 'folder invite delete'");
    }
  }
  if (!extras.empty()) {
    return std::unexpected("Unexpected extra argument: " + extras[0]);
  }
  return opts;
}

} // namespace

void App::print_folder_help(fmt::OutputFormat format) {
  if (format == fmt::OutputFormat::Json || format == fmt::OutputFormat::JsonL) {
    std::cout << CommandRegistry::get_instance().render_command_help_json(
                     "folder", false)
              << "\n";
  } else {
    std::cout << CommandRegistry::get_instance().render_command_help("folder")
              << "\n";
  }
}

std::expected<int, std::string>
App::cmd_folder(const std::vector<std::string> &args) {
  if (args.empty() || args[0] == "-h" || args[0] == "--help") {
    print_folder_help(options_.format);
    return 0;
  }

  const std::string &sub = args[0];
  std::vector<std::string> sub_args(args.begin() + 1, args.end());

  if (sub == "ls" || sub == "list") {
    return cmd_folder_ls(sub_args);
  }
  if (sub == "info") {
    return cmd_folder_info(sub_args);
  }
  if (sub == "create") {
    return cmd_folder_create(sub_args);
  }
  if (sub == "edit") {
    return cmd_folder_edit(sub_args);
  }
  if (sub == "delete" || sub == "rm") {
    return cmd_folder_delete(sub_args);
  }
  if (sub == "invite") {
    return cmd_folder_invite(sub_args);
  }

  print_folder_help(options_.format);
  return fail(ExitCode::Usage, "Unknown folder subcommand: " + sub);
}

std::expected<int, std::string>
App::cmd_folder_ls(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("folder", "ls");
    return 0;
  }

  bool verbose = (options_.verbosity == log::VerbosityLevel::Verbose ||
                  options_.verbosity == log::VerbosityLevel::Debug);
  for (const auto &arg : args) {
    if (arg == "-v" || arg == "--verbose") {
      verbose = true;
    } else if (arg.starts_with('-')) {
      return fail(ExitCode::Usage, "Unknown option: " + arg);
    } else {
      return fail(ExitCode::Usage, "Unexpected positional argument: " + arg);
    }
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  auto folders_arr = client_->get_cached_chat_folders();
  if (folders_arr.empty()) {
    if (auto _ = client_->send_request("loadChats", R"({"limit": 100})", 3.0);
        !_) {
      grm::log::debug("loadChats before folder ls: " + _.error());
    }
    for (int i = 0; i < 5; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      folders_arr = client_->get_cached_chat_folders();
      if (!folders_arr.empty()) {
        break;
      }
    }
  }

  std::vector<fmt::ChatFolderSummary> folders;
  if (!folders_arr.empty()) {
    for (const auto &item : folders_arr) {
      auto id_opt = item.get_int("id");
      if (!id_opt) {
        continue;
      }
      const auto fid = static_cast<int32_t>(*id_opt);
      const std::string detail_req =
          std::format(R"({{"chat_folder_id": {}}})", fid);
      auto detail_res = client_->send_request("getChatFolder", detail_req, 5.0);
      folders.push_back(extract_folder_summary(
          fid, item, detail_res ? &(*detail_res) : nullptr));
    }
  } else {
    for (int32_t fid = 1; fid <= 10; ++fid) {
      const std::string detail_req =
          std::format(R"({{"chat_folder_id": {}}})", fid);
      if (auto detail_res =
              client_->send_request("getChatFolder", detail_req, 0.1)) {
        folders.push_back(
            extract_folder_summary(fid, *detail_res, &(*detail_res)));
      }
    }
  }

  fmt::Formatter::print_folders(folders, options_.format, options_.color_mode,
                                std::cout, verbose, options_.pretty,
                                options_.fields);
  return 0;
}

std::expected<int, std::string>
App::cmd_folder_info(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("folder", "info");
    return 0;
  }

  if (args.empty()) {
    return fail(ExitCode::Usage, "Usage: grm folder info <folder_id>");
  }
  if (args.size() > 1) {
    if (args[1].starts_with('-')) {
      return fail(ExitCode::Usage, "Unknown option: " + args[1]);
    }
    return fail(ExitCode::Usage, "Unexpected extra argument: " + args[1]);
  }
  auto fid_res = parse_int32(args[0]);
  if (!fid_res || *fid_res <= 0) {
    return fail(ExitCode::Usage, "Invalid folder ID: " + args[0]);
  }
  const int32_t fid = *fid_res;

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const std::string req = std::format(R"({{"chat_folder_id": {}}})", fid);
  auto res = client_->send_request("getChatFolder", req, 5.0);
  if (!res) {
    return fail(ExitCode::TdError,
                std::format("Failed to get folder {}: {}", fid, res.error()));
  }

  const fmt::ChatFolderSummary summary =
      extract_folder_summary(fid, *res, &(*res));
  const bool is_shareable = res->get_bool("is_shareable").value_or(false);

  std::vector<InfoField> fields = {
      {"id", "ID", std::to_string(fid), true},
      {"title", "Title", summary.title, false},
      {"icon", "Icon", summary.icon, false},
      {"color_id", "Color ID", std::to_string(summary.color_id), true},
      {"is_shareable", "Shareable", is_shareable ? "true" : "false", true},
      {
          "include_groups",
          "Include Groups",
          summary.include_groups ? "true" : "false",
          true,
      },
      {
          "include_channels",
          "Include Channels",
          summary.include_channels ? "true" : "false",
          true,
      },
      {
          "include_bots",
          "Include Bots",
          summary.include_bots ? "true" : "false",
          true,
      },
      {
          "include_contacts",
          "Include Contacts",
          summary.include_contacts ? "true" : "false",
          true,
      },
      {
          "include_non_contacts",
          "Include Non-Contacts",
          summary.include_non_contacts ? "true" : "false",
          true,
      },
      {
          "exclude_muted",
          "Exclude Muted",
          summary.exclude_muted ? "true" : "false",
          true,
      },
      {
          "exclude_read",
          "Exclude Read",
          summary.exclude_read ? "true" : "false",
          true,
      },
      {
          "exclude_archived",
          "Exclude Archived",
          summary.exclude_archived ? "true" : "false",
          true,
      },
      {
          "pinned_chat_ids",
          "Pinned Chats",
          join_ids_csv(summary.pinned_chat_ids),
          false,
      },
      {
          "included_chat_ids",
          "Included Chats",
          join_ids_csv(summary.included_chat_ids),
          false,
      },
      {
          "excluded_chat_ids",
          "Excluded Chats",
          join_ids_csv(summary.excluded_chat_ids),
          false,
      },
  };

  print_info_record(fields, options_, std::cout);
  return 0;
}

std::expected<int, std::string>
App::cmd_folder_create(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("folder", "create");
    return 0;
  }

  auto opts_res = parse_folder_create_args(args);
  if (!opts_res) {
    return fail(ExitCode::Usage, opts_res.error());
  }
  const auto &opts = *opts_res;

  std::vector<fmt::MutationField> details = {
      {"title", opts.title, false},
      {"icon", opts.icon, false},
      {"color_id", std::to_string(opts.color_id), true},
      {"is_shareable", opts.is_shareable ? "true" : "false", true},
  };

  if (options_.dry_run) {
    emit_folder_mutation(
        options_, "folder.create",
        std::format("Would create chat folder '{}'", opts.title),
        std::move(details));
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const std::string escaped_title = escape_json_string(opts.title);
  const std::string escaped_icon = escape_json_string(opts.icon);
  const std::string payload = std::format(
      R"({{
    "folder": {{
      "@type": "chatFolder",
      "name": {{
        "@type": "chatFolderName",
        "text": {{"@type": "formattedText", "text": "{}", "entities": []}},
        "animate_custom_emoji": true
      }},
      "icon": {{"@type": "chatFolderIcon", "name": "{}"}},
      "color_id": {},
      "is_shareable": {},
      "pinned_chat_ids": {},
      "included_chat_ids": {},
      "excluded_chat_ids": {},
      "exclude_muted": {},
      "exclude_read": {},
      "exclude_archived": {},
      "include_contacts": {},
      "include_non_contacts": {},
      "include_bots": {},
      "include_groups": {},
      "include_channels": {}
    }}
  }})",
      escaped_title, escaped_icon, opts.color_id,
      opts.is_shareable ? "true" : "false", join_ids_json(opts.pinned_ids),
      join_ids_json(opts.included_ids), join_ids_json(opts.excluded_ids),
      opts.filters.exclude_muted.value_or(false) ? "true" : "false",
      opts.filters.exclude_read.value_or(false) ? "true" : "false",
      opts.filters.exclude_archived.value_or(false) ? "true" : "false",
      opts.filters.include_contacts.value_or(false) ? "true" : "false",
      opts.filters.include_non_contacts.value_or(false) ? "true" : "false",
      opts.filters.include_bots.value_or(false) ? "true" : "false",
      opts.filters.include_groups.value_or(false) ? "true" : "false",
      opts.filters.include_channels.value_or(false) ? "true" : "false");

  auto res = client_->send_request("createChatFolder", payload, 10.0);
  if (!res) {
    return fail(ExitCode::TdError,
                "Failed to create chat folder: " + res.error());
  }

  const auto new_id = static_cast<int32_t>(res->get_int("id").value_or(0));
  details.insert(details.begin(), {"id", std::to_string(new_id), true});
  emit_folder_mutation(
      options_, "folder.create",
      std::format("Created chat folder '{}' (ID: {})", opts.title, new_id),
      std::move(details));
  return 0;
}

std::expected<int, std::string>
App::cmd_folder_edit(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("folder", "edit");
    return 0;
  }

  auto opts_res = parse_folder_edit_args(args);
  if (!opts_res) {
    return fail(ExitCode::Usage, opts_res.error());
  }
  const auto &opts = *opts_res;

  if (options_.dry_run) {
    std::vector<fmt::MutationField> details = {
        {"id", std::to_string(opts.folder_id), true},
    };
    if (opts.title) {
      details.push_back({"title", *opts.title, false});
    }
    if (opts.icon) {
      details.push_back({"icon", *opts.icon, false});
    }
    if (opts.color_id) {
      details.push_back({"color_id", std::to_string(*opts.color_id), true});
    }
    if (opts.is_shareable) {
      details.push_back(
          {"is_shareable", *opts.is_shareable ? "true" : "false", true});
    }
    emit_folder_mutation(
        options_, "folder.edit",
        std::format("Would update chat folder {}", opts.folder_id),
        std::move(details));
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const std::string get_req =
      std::format(R"({{"chat_folder_id": {}}})", opts.folder_id);
  auto curr_res = client_->send_request("getChatFolder", get_req, 5.0);
  if (!curr_res) {
    return fail(ExitCode::TdError,
                std::format("Folder ID {} not found: {}", opts.folder_id,
                            curr_res.error()));
  }

  std::string title =
      opts.title.has_value() ? *opts.title : extract_folder_title(*curr_res);
  if (title.empty()) {
    title = "Folder " + std::to_string(opts.folder_id);
  }
  const bool inc_groups = opts.filters.include_groups.value_or(
      curr_res->get_bool("include_groups").value_or(false));
  const bool inc_channels = opts.filters.include_channels.value_or(
      curr_res->get_bool("include_channels").value_or(false));
  const bool inc_bots = opts.filters.include_bots.value_or(
      curr_res->get_bool("include_bots").value_or(false));
  const bool inc_contacts = opts.filters.include_contacts.value_or(
      curr_res->get_bool("include_contacts").value_or(false));
  const bool inc_non_contacts = opts.filters.include_non_contacts.value_or(
      curr_res->get_bool("include_non_contacts").value_or(false));
  const bool exc_muted = opts.filters.exclude_muted.value_or(
      curr_res->get_bool("exclude_muted").value_or(false));
  const bool exc_read = opts.filters.exclude_read.value_or(
      curr_res->get_bool("exclude_read").value_or(false));
  const bool exc_archived = opts.filters.exclude_archived.value_or(
      curr_res->get_bool("exclude_archived").value_or(false));
  const int64_t color_id = opts.color_id.has_value()
                               ? *opts.color_id
                               : curr_res->get_int("color_id").value_or(-1);
  const bool is_shareable = opts.is_shareable.value_or(
      curr_res->get_bool("is_shareable").value_or(false));

  std::string icon_json = "null";
  if (opts.icon) {
    icon_json = std::format(R"({{"@type": "chatFolderIcon", "name": "{}"}})",
                            escape_json_string(*opts.icon));
  } else if (auto icon_obj = curr_res->get_object("icon");
             icon_obj && !icon_obj->is_null()) {
    icon_json = icon_obj->to_string();
  }

  std::string name_json;
  if (!opts.title.has_value()) {
    if (auto name_obj = curr_res->get_object("name");
        name_obj && !name_obj->is_null()) {
      name_json = name_obj->to_string();
    }
  }
  const std::string escaped_title = escape_json_string(title);
  if (name_json.empty()) {
    bool animate = true;
    if (auto name_obj = curr_res->get_object("name")) {
      animate = name_obj->get_bool("animate_custom_emoji").value_or(true);
    }
    name_json = std::format(
        R"({{"@type": "chatFolderName", "text": {{"@type": "formattedText", "text": "{}", "entities": []}}, "animate_custom_emoji": {}}})",
        escaped_title, animate ? "true" : "false");
  }

  std::vector<int64_t> included_ids;
  std::vector<int64_t> pinned_ids;
  std::vector<int64_t> excluded_ids;

  if (opts.replace_included_ids) {
    included_ids = *opts.replace_included_ids;
  } else {
    for (const auto &val : curr_res->get_array("included_chat_ids")) {
      if (auto id = val.as_int64()) {
        push_unique_id(included_ids, *id);
      }
    }
  }
  if (opts.replace_pinned_ids) {
    pinned_ids = *opts.replace_pinned_ids;
  } else {
    for (const auto &val : curr_res->get_array("pinned_chat_ids")) {
      if (auto id = val.as_int64()) {
        push_unique_id(pinned_ids, *id);
      }
    }
  }
  if (opts.replace_excluded_ids) {
    excluded_ids = *opts.replace_excluded_ids;
  } else {
    for (const auto &val : curr_res->get_array("excluded_chat_ids")) {
      if (auto id = val.as_int64()) {
        push_unique_id(excluded_ids, *id);
      }
    }
  }

  for (int64_t cid : opts.add_chats) {
    push_unique_id(included_ids, cid);
  }
  for (int64_t cid : opts.remove_chats) {
    std::erase(included_ids, cid);
    std::erase(pinned_ids, cid);
  }
  for (int64_t cid : opts.pin_chats) {
    push_unique_id(pinned_ids, cid);
  }
  for (int64_t cid : opts.unpin_chats) {
    std::erase(pinned_ids, cid);
  }
  for (int64_t cid : opts.add_excluded_chats) {
    push_unique_id(excluded_ids, cid);
  }
  for (int64_t cid : opts.remove_excluded_chats) {
    std::erase(excluded_ids, cid);
  }

  const std::string payload = std::format(
      R"({{
    "chat_folder_id": {},
    "folder": {{
      "@type": "chatFolder",
      "name": {},
      "icon": {},
      "color_id": {},
      "is_shareable": {},
      "pinned_chat_ids": {},
      "included_chat_ids": {},
      "excluded_chat_ids": {},
      "exclude_muted": {},
      "exclude_read": {},
      "exclude_archived": {},
      "include_contacts": {},
      "include_non_contacts": {},
      "include_bots": {},
      "include_groups": {},
      "include_channels": {}
    }}
  }})",
      opts.folder_id, name_json, icon_json, color_id,
      is_shareable ? "true" : "false", join_ids_json(pinned_ids),
      join_ids_json(included_ids), join_ids_json(excluded_ids),
      exc_muted ? "true" : "false", exc_read ? "true" : "false",
      exc_archived ? "true" : "false", inc_contacts ? "true" : "false",
      inc_non_contacts ? "true" : "false", inc_bots ? "true" : "false",
      inc_groups ? "true" : "false", inc_channels ? "true" : "false");

  if (auto res = client_->send_request("editChatFolder", payload, 10.0); !res) {
    return fail(ExitCode::TdError,
                "Failed to edit chat folder: " + res.error());
  }

  emit_folder_mutation(
      options_, "folder.edit",
      std::format("Updated chat folder {} ('{}')", opts.folder_id, title),
      {
          {"id", std::to_string(opts.folder_id), true},
          {"title", title, false},
          {"color_id", std::to_string(color_id), true},
          {"is_shareable", is_shareable ? "true" : "false", true},
      });
  return 0;
}

std::expected<int, std::string>
App::cmd_folder_delete(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("folder", "delete");
    return 0;
  }

  if (args.empty()) {
    return fail(ExitCode::Usage, "Usage: grm folder delete <folder_id>");
  }
  if (args.size() > 1) {
    const std::string &extra = args[1];
    if (extra.starts_with('-') && !parse_int32(extra).has_value()) {
      return fail(ExitCode::Usage, "Unknown option: " + extra);
    }
    return fail(ExitCode::Usage, "Unexpected extra argument: " + extra);
  }

  auto fid_res = parse_int32(args[0]);
  if (!fid_res || *fid_res <= 0) {
    return fail(ExitCode::Usage, "Invalid folder ID: " + args[0]);
  }
  const int32_t fid = *fid_res;

  std::vector<fmt::MutationField> details = {
      {"id", std::to_string(fid), true},
  };
  if (options_.dry_run) {
    emit_folder_mutation(options_, "folder.delete",
                         std::format("Would delete chat folder {}", fid),
                         std::move(details));
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const std::string payload = std::format(R"({{"chat_folder_id": {}}})", fid);
  if (auto res = client_->send_request("deleteChatFolder", payload, 10.0);
      !res) {
    return fail(ExitCode::TdError,
                std::format("Failed to delete chat folder ID {}: {}", fid,
                            res.error()));
  }

  emit_folder_mutation(options_, "folder.delete",
                       std::format("Deleted chat folder {}", fid),
                       std::move(details));
  return 0;
}

std::expected<int, std::string>
App::cmd_folder_invite(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("folder", "invite");
    return 0;
  }

  auto opts_res = parse_folder_invite_args(args);
  if (!opts_res) {
    return fail(ExitCode::Usage, opts_res.error());
  }
  const auto &opts = *opts_res;

  if (opts.action == FolderInviteOptions::Action::Create) {
    std::vector<fmt::MutationField> details = {
        {"folder_id", std::to_string(opts.folder_id), true},
        {"name", opts.name, false},
        {"chat_ids", join_ids_csv(opts.chat_ids), false},
    };
    if (options_.dry_run) {
      emit_folder_mutation(
          options_, "folder.invite.create",
          std::format("Would create invite link for folder {}", opts.folder_id),
          std::move(details));
      return 0;
    }
    if (auto res = ensure_authenticated(); !res) {
      return std::unexpected(res.error());
    }
    const std::string payload =
        payloads::build_create_chat_folder_invite_link_payload(
            opts.folder_id, opts.name, opts.chat_ids);
    auto res =
        client_->send_request("createChatFolderInviteLink", payload, 10.0);
    if (!res) {
      return fail(ExitCode::TdError,
                  "Failed to create folder invite link: " + res.error());
    }
    const std::string url = res->get_string("invite_link").value_or("");
    details.push_back({"invite_link", url, false});
    emit_folder_mutation(options_, "folder.invite.create",
                         std::format("Created invite link for folder {}: {}",
                                     opts.folder_id, url),
                         std::move(details));
    return 0;
  }

  if (opts.action == FolderInviteOptions::Action::Delete) {
    std::vector<fmt::MutationField> details = {
        {"folder_id", std::to_string(opts.folder_id), true},
        {"invite_link", opts.invite_link, false},
    };
    if (options_.dry_run) {
      emit_folder_mutation(
          options_, "folder.invite.delete",
          std::format("Would delete invite link from folder {}",
                      opts.folder_id),
          std::move(details));
      return 0;
    }
    if (auto res = ensure_authenticated(); !res) {
      return std::unexpected(res.error());
    }
    const std::string payload =
        std::format(R"({{"chat_folder_id": {}, "invite_link": "{}"}})",
                    opts.folder_id, escape_json_string(opts.invite_link));
    if (auto res =
            client_->send_request("deleteChatFolderInviteLink", payload, 10.0);
        !res) {
      return fail(ExitCode::TdError,
                  "Failed to delete folder invite link: " + res.error());
    }
    emit_folder_mutation(
        options_, "folder.invite.delete",
        std::format("Deleted invite link from folder {}", opts.folder_id),
        std::move(details));
    return 0;
  }

  if (auto res = ensure_authenticated(); !res) {
    return std::unexpected(res.error());
  }

  const std::string payload =
      payloads::build_get_chat_folder_invite_links_payload(opts.folder_id);
  auto res = client_->send_request("getChatFolderInviteLinks", payload, 10.0);
  if (!res) {
    return fail(ExitCode::TdError,
                "Failed to list folder invite links: " + res.error());
  }

  std::vector<std::vector<InfoField>> rows;
  for (const auto &item : res->get_array("invite_links")) {
    std::vector<int64_t> cids;
    for (const auto &id_val : item.get_array("chat_ids")) {
      if (auto cid = id_val.as_int64()) {
        cids.push_back(*cid);
      }
    }
    rows.push_back({
        {"name", "Name", item.get_string("name").value_or(""), false},
        {
            "invite_link",
            "Invite Link",
            item.get_string("invite_link").value_or(""),
            false,
        },
        {"chat_ids", "Chat IDs", join_ids_csv(cids), false},
    });
  }

  print_table_rows(rows, options_, std::cout);
  return 0;
}

} // namespace grm
