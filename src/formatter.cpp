#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/logger.hpp"
#include "grm/string_utils.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <format>
#include <iomanip>
#include <iostream>
#include <ranges>
#include <sstream>
#include <unistd.h>

namespace grm::fmt {

namespace {

// ANSI escape sequences
constexpr std::string_view COLOR_RESET = "\033[0m";
constexpr std::string_view COLOR_BOLD = "\033[1m";
constexpr std::string_view COLOR_DIM = "\033[2m";
constexpr std::string_view COLOR_CYAN = "\033[36m";
constexpr std::string_view COLOR_GREEN = "\033[32m";
constexpr std::string_view COLOR_YELLOW = "\033[33m";
constexpr std::string_view COLOR_RED = "\033[31m";
constexpr std::string_view COLOR_GRAY = "\033[90m";

using RenderedField = InfoField;

[[nodiscard]] std::vector<std::string_view> split_lines(std::string_view text) {
  std::vector<std::string_view> lines;
  size_t start = 0;
  size_t pos = 0;
  while ((pos = text.find('\n', start)) != std::string_view::npos) {
    lines.push_back(text.substr(start, pos - start));
    start = pos + 1;
  }
  lines.push_back(text.substr(start));
  return lines;
}

[[nodiscard]] bool field_wanted(std::string_view key,
                                const std::vector<std::string> &fields) {
  if (fields.empty()) {
    return true;
  }
  return std::ranges::any_of(fields, [&](std::string_view req) {
    return grm::str::iequals_ascii(grm::trim(req), key);
  });
}

[[nodiscard]] std::vector<InfoField>
project_fields(const std::vector<InfoField> &all_fields,
               const std::vector<std::string> &requested,
               bool warn_if_all_unknown = false) {
  if (requested.empty()) {
    return all_fields;
  }
  std::vector<InfoField> selected;
  selected.reserve(requested.size());
  std::vector<std::string> seen_lower;
  seen_lower.reserve(requested.size());

  for (const auto &req : requested) {
    const std::string req_lower = grm::str::to_lower_ascii(grm::trim(req));
    if (req_lower.empty() || std::ranges::contains(seen_lower, req_lower)) {
      continue;
    }
    auto it = std::ranges::find_if(all_fields, [&](const InfoField &f) {
      return grm::str::iequals_ascii(f.key, req_lower);
    });
    if (it != all_fields.end()) {
      seen_lower.push_back(req_lower);
      selected.push_back(*it);
    }
  }

  if (selected.empty() && !all_fields.empty()) {
    if (warn_if_all_unknown) {
      grm::log::warn("None of the requested --fields matched available keys; "
                     "rendering all fields");
    }
    return all_fields;
  }
  return selected;
}

[[nodiscard]] std::string sanitize_table_cell(std::string_view text) {
  std::string clean;
  clean.reserve(text.size());
  for (size_t i = 0; i < text.size(); ++i) {
    const auto ch = static_cast<unsigned char>(text[i]);
    if (ch == '\r' && i + 1 < text.size() && text[i + 1] == '\n') {
      clean.push_back(' ');
      ++i;
    } else if (ch < 0x20U || ch == 0x7FU) {
      clean.push_back(' ');
    } else {
      clean.push_back(text[i]);
    }
  }
  return clean;
}

[[nodiscard]] size_t utf8_display_width(std::string_view text) noexcept {
  size_t count = 0;
  for (const char ch : text) {
    if ((static_cast<unsigned char>(ch) & 0xC0U) != 0x80U) {
      ++count;
    }
  }
  return count;
}

void write_padded_cell(std::ostream &out, std::string_view text, size_t width,
                       bool is_last) {
  out << text;
  if (!is_last) {
    const size_t w = utf8_display_width(text);
    if (width > w) {
      out << std::string(width - w, ' ');
    }
    out << "  ";
  }
}

void write_json_fields(std::ostream &out,
                       const std::vector<RenderedField> &fields, bool pretty,
                       size_t indent) {
  const std::string pad(indent, ' ');
  const std::string inner_pad(indent + 2, ' ');
  out << '{';
  if (pretty && !fields.empty()) {
    out << '\n';
  }
  for (size_t i = 0; i < fields.size(); ++i) {
    const auto &f = fields[i];
    if (pretty) {
      out << inner_pad << '"' << escape_json_string(f.key) << "\": ";
    } else {
      out << '"' << escape_json_string(f.key) << "\":";
    }
    if (f.raw_json) {
      out << f.value;
    } else {
      out << '"' << escape_json_string(f.value) << '"';
    }
    if (i + 1 < fields.size()) {
      out << (pretty ? ",\n" : ",");
    } else if (pretty) {
      out << '\n';
    }
  }
  if (pretty && !fields.empty()) {
    out << pad;
  }
  out << '}';
}

void write_json_envelope(std::ostream &out,
                         const std::vector<std::vector<RenderedField>> &rows,
                         bool pretty, bool envelope) {
  if (envelope) {
    if (pretty) {
      out << "{\n  \"status\": \"success\",\n  \"count\": " << rows.size()
          << ",\n  \"data\": [";
      if (!rows.empty()) {
        out << '\n';
      }
    } else {
      out << R"({"status":"success","count":)" << rows.size() << R"(,"data":[)";
    }
  } else {
    out << '[';
    if (pretty && !rows.empty()) {
      out << '\n';
    }
  }

  const size_t item_indent = envelope ? 4 : 2;
  const std::string item_pad = pretty ? std::string(item_indent, ' ') : "";
  for (size_t i = 0; i < rows.size(); ++i) {
    if (pretty) {
      out << item_pad;
    }
    write_json_fields(out, rows[i], pretty, item_indent);
    if (i + 1 < rows.size()) {
      out << (pretty ? ",\n" : ",");
    } else if (pretty) {
      out << '\n';
    }
  }

  if (envelope) {
    if (pretty) {
      out << (rows.empty() ? "]\n}\n" : "  ]\n}\n");
    } else {
      out << "]}\n";
    }
  } else {
    out << "]\n";
  }
}

void write_jsonl_rows(std::ostream &out,
                      const std::vector<std::vector<RenderedField>> &rows) {
  for (const auto &row : rows) {
    write_json_fields(out, row, false, 0);
    out << '\n';
  }
}

void write_csv_rows(std::ostream &out,
                    const std::vector<std::vector<RenderedField>> &rows,
                    const std::vector<RenderedField> &schema_fields) {
  for (size_t i = 0; i < schema_fields.size(); ++i) {
    if (i > 0) {
      out << ',';
    }
    out << escape_csv_cell(schema_fields[i].key);
  }
  out << '\n';
  for (const auto &row : rows) {
    for (size_t i = 0; i < row.size(); ++i) {
      if (i > 0) {
        out << ',';
      }
      out << escape_csv_cell(row[i].value);
    }
    out << '\n';
  }
}

void write_markdown_projected(
    std::ostream &out, const std::vector<std::vector<RenderedField>> &rows,
    const std::vector<RenderedField> &schema_fields) {
  out << '|';
  for (const auto &f : schema_fields) {
    out << ' ' << f.label << " |";
  }
  out << "\n|";
  for (size_t i = 0; i < schema_fields.size(); ++i) {
    out << " :--- |";
  }
  out << '\n';
  for (const auto &row : rows) {
    out << '|';
    for (const auto &f : row) {
      out << ' ' << escape_markdown_table_cell(f.value) << " |";
    }
    out << '\n';
  }
}

void write_table_projected(std::ostream &out,
                           const std::vector<std::vector<RenderedField>> &rows,
                           const std::vector<RenderedField> &schema_fields,
                           bool use_color) {
  std::vector<std::string> clean_labels;
  clean_labels.reserve(schema_fields.size());
  std::vector<size_t> widths(schema_fields.size(), 0);
  for (size_t i = 0; i < schema_fields.size(); ++i) {
    clean_labels.push_back(sanitize_table_cell(schema_fields[i].label));
    widths[i] = utf8_display_width(clean_labels.back());
  }

  std::vector<std::vector<std::string>> clean_rows;
  clean_rows.reserve(rows.size());
  for (const auto &row : rows) {
    std::vector<std::string> clean_row;
    clean_row.reserve(row.size());
    for (size_t i = 0; i < row.size() && i < widths.size(); ++i) {
      clean_row.push_back(sanitize_table_cell(row[i].value));
      widths[i] = std::max(widths[i], utf8_display_width(clean_row.back()));
    }
    clean_rows.push_back(std::move(clean_row));
  }

  if (use_color) {
    out << COLOR_BOLD;
  }
  size_t total_width = 0;
  for (size_t i = 0; i < clean_labels.size(); ++i) {
    if (i > 0) {
      total_width += 2;
    }
    write_padded_cell(out, clean_labels[i], widths[i],
                      i + 1 == clean_labels.size());
    total_width += widths[i];
  }
  if (use_color) {
    out << COLOR_RESET;
  }
  out << '\n';
  if (use_color) {
    out << COLOR_GRAY << std::string(total_width, '-') << COLOR_RESET << '\n';
  } else {
    out << std::string(total_width, '-') << '\n';
  }

  for (const auto &clean_row : clean_rows) {
    for (size_t i = 0; i < clean_row.size() && i < widths.size(); ++i) {
      write_padded_cell(out, clean_row[i], widths[i],
                        i + 1 == clean_row.size());
    }
    out << '\n';
  }
}

void emit_projected_rows(std::ostream &out, OutputFormat fmt, bool use_color,
                         bool pretty, bool envelope,
                         const std::vector<std::vector<InfoField>> &rows,
                         const std::vector<InfoField> &schema) {
  if (fmt == OutputFormat::Json) {
    write_json_envelope(out, rows, pretty, envelope);
    return;
  }
  if (fmt == OutputFormat::JsonL) {
    write_jsonl_rows(out, rows);
    return;
  }
  if (fmt == OutputFormat::Csv) {
    write_csv_rows(out, rows, schema);
    return;
  }
  if (fmt == OutputFormat::Markdown) {
    write_markdown_projected(out, rows, schema);
    return;
  }
  write_table_projected(out, rows, schema, use_color);
}

template <typename Item, typename RowBuilder>
void emit_projected_collection(const std::vector<Item> &items,
                               const std::vector<InfoField> &base_schema,
                               const RowBuilder &build_row, OutputFormat fmt,
                               bool use_color, bool pretty, bool envelope,
                               const std::vector<std::string> &fields,
                               std::ostream &out) {
  const auto schema = project_fields(base_schema, fields, true);
  std::vector<std::vector<InfoField>> rows;
  rows.reserve(items.size());
  for (const auto &item : items) {
    rows.push_back(build_row(item));
  }
  emit_projected_rows(out, fmt, use_color, pretty, envelope, rows, schema);
}

[[nodiscard]] std::vector<RenderedField>
chat_schema_fields(const ChatItem &c = {}) {
  return {
      {"id", "CHAT ID", std::to_string(c.id), true},
      {"type", "TYPE", std::string(humanize_chat_type(c.type)), false},
      {"title", "TITLE", c.title, false},
      {"unread_count", "UNREAD", std::to_string(c.unread_count), true},
      {
          "last_message_date",
          "LAST DATE",
          std::to_string(c.last_message_date),
          true,
      },
      {
          "last_message_iso",
          "LAST ACTIVITY",
          format_iso8601(c.last_message_date),
          false,
      },
  };
}

[[nodiscard]] std::vector<RenderedField>
topic_schema_fields(const TopicItem &t = {}) {
  return {
      {"id", "TOPIC ID", std::to_string(t.id), true},
      {"name", "NAME", t.name, false},
      {
          "messages_count",
          "MESSAGES COUNT",
          std::to_string(t.message_count),
          true,
      },
      {
          "custom_emoji_id",
          "CUSTOM EMOJI ID",
          std::to_string(t.custom_emoji_id),
          true,
      },
      {"icon_color", "ICON COLOR", std::to_string(t.icon_color), true},
      {
          "last_message_date",
          "LAST DATE",
          std::to_string(t.last_message_date),
          true,
      },
      {
          "last_message_iso",
          "LAST ACTIVITY",
          format_iso8601(t.last_message_date),
          false,
      },
  };
}

[[nodiscard]] std::vector<RenderedField>
message_schema_fields(const MessageItem &m = {}) {
  return {
      {"id", "MESSAGE ID", std::to_string(m.id), true},
      {"chat_id", "CHAT ID", std::to_string(m.chat_id), true},
      {"topic_id", "TOPIC ID", std::to_string(m.topic_id), true},
      {"date", "DATE", std::to_string(m.date), true},
      {"date_iso", "DATE ISO", format_iso8601(m.date), false},
      {"sender", "SENDER", m.sender, false},
      {"text", "TEXT", m.text, false},
      {
          "has_attachment",
          "HAS ATTACHMENT",
          m.has_attachment ? "true" : "false",
          true,
      },
      {"attachment_type", "ATTACHMENT TYPE", m.attachment_type, false},
  };
}

[[nodiscard]] std::vector<RenderedField>
folder_schema_fields(const ChatFolderSummary &f = {}) {
  return {
      {"id", "ID", std::to_string(f.id), true},
      {"title", "TITLE", f.title, false},
      {"icon", "ICON", f.icon, false},
      {"color_id", "COLOR ID", std::to_string(f.color_id), true},
      {"include_groups", "GROUPS", f.include_groups ? "true" : "false", true},
      {
          "include_channels",
          "CHANNELS",
          f.include_channels ? "true" : "false",
          true,
      },
      {"include_bots", "BOTS", f.include_bots ? "true" : "false", true},
      {
          "include_contacts",
          "CONTACTS",
          f.include_contacts ? "true" : "false",
          true,
      },
      {
          "include_non_contacts",
          "NON-CONTACTS",
          f.include_non_contacts ? "true" : "false",
          true,
      },
      {"exclude_muted", "EXCL MUTED", f.exclude_muted ? "true" : "false", true},
      {"exclude_read", "EXCL READ", f.exclude_read ? "true" : "false", true},
      {
          "exclude_archived",
          "EXCL ARCHIVED",
          f.exclude_archived ? "true" : "false",
          true,
      },
  };
}

[[nodiscard]] std::vector<RenderedField>
user_schema_fields(const UserItem &u = {}) {
  return {
      {"id", "USER ID", std::to_string(u.id), true},
      {"first_name", "FIRST NAME", u.first_name, false},
      {"last_name", "LAST NAME", u.last_name, false},
      {"username", "USERNAME", u.username, false},
      {"phone_number", "PHONE", u.phone_number, false},
      {"status", "STATUS", u.status, false},
  };
}

} // namespace

std::string_view humanize_chat_type(std::string_view tdlib_type) {
  if (tdlib_type == "chatTypeSupergroup") {
    return "Supergroup";
  }
  if (tdlib_type == "chatTypeBasicGroup") {
    return "Basic Group";
  }
  if (tdlib_type == "chatTypePrivate") {
    return "Private Chat";
  }
  if (tdlib_type == "chatTypeSecret") {
    return "Secret Chat";
  }
  if (tdlib_type.starts_with("chatType")) {
    return tdlib_type.substr(8);
  }
  return tdlib_type;
}

std::string_view humanize_auth_code_type(std::string_view tdlib_type) {
  if (tdlib_type == "authenticationCodeTypeTelegramMessage") {
    return "In-App Message";
  }
  if (tdlib_type == "authenticationCodeTypeSms") {
    return "SMS";
  }
  if (tdlib_type == "authenticationCodeTypeCall") {
    return "Phone Call";
  }
  if (tdlib_type.starts_with("authenticationCodeType")) {
    return tdlib_type.substr(22);
  }
  return tdlib_type;
}

std::string humanize_bytes(int64_t bytes) {
  if (bytes < 0) {
    return "0 B";
  }
  if (bytes < 1024) {
    return std::format("{} B", bytes);
  }
  constexpr double kKiB = 1024.0;
  constexpr double kMiB = 1024.0 * 1024.0;
  constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;

  const auto val = static_cast<double>(bytes);
  if (val < kMiB) {
    return std::format("{:.1f} KiB", val / kKiB);
  }
  if (val < kGiB) {
    return std::format("{:.1f} MiB", val / kMiB);
  }
  return std::format("{:.2f} GiB", val / kGiB);
}

std::string humanize_relative_time(int64_t timestamp_sec, int64_t now_sec) {
  if (timestamp_sec <= 0) {
    return "Never";
  }
  if (now_sec <= 0) {
    now_sec = std::chrono::duration_cast<std::chrono::seconds>(
                  std::chrono::system_clock::now().time_since_epoch())
                  .count();
  }

  const int64_t diff = now_sec - timestamp_sec;
  if (diff < -5) {
    return "In the future";
  }
  if (diff < 30) {
    return "Just now";
  }
  if (diff < 60) {
    return std::format("{}s ago", diff);
  }
  if (diff < 3600) {
    return std::format("{}m ago", diff / 60);
  }
  if (diff < 86400) {
    return std::format("{}h ago", diff / 3600);
  }
  if (diff < 604800) {
    return std::format("{}d ago", diff / 86400);
  }

  return format_iso8601(timestamp_sec);
}

std::string format_iso8601(int64_t timestamp_sec) {
  if (timestamp_sec <= 0) {
    return "";
  }
  const auto t = static_cast<std::time_t>(timestamp_sec);
  std::tm tm_buf{};
#if defined(_POSIX_C_SOURCE) || defined(_GNU_SOURCE)
  gmtime_r(&t, &tm_buf);
#else
  tm_buf = *std::gmtime(&t);
#endif
  std::ostringstream ss;
  ss << std::put_time(&tm_buf, "%Y-%m-%dT%H:%M:%SZ");
  return ss.str();
}

std::string escape_markdown_table_cell(std::string_view text) {
  std::string escaped;
  escaped.reserve(text.size() * 2);
  for (const char c : text) {
    if (c == '\n') {
      escaped += "<br>";
    } else if (c == '|') {
      escaped += "\\|";
    } else {
      escaped += c;
    }
  }
  return escaped;
}

std::string escape_csv_cell(std::string_view text) {
  const bool needs_quotes = text.contains(',') || text.contains('"') ||
                            text.contains('\n') || text.contains('\r');
  if (!needs_quotes) {
    return std::string(text);
  }
  std::string out;
  out.reserve(text.size() + 4);
  out += '"';
  for (const char c : text) {
    if (c == '"') {
      out += "\"\"";
    } else {
      out += c;
    }
  }
  out += '"';
  return out;
}

bool should_use_color(ColorMode mode) {
  if (mode == ColorMode::Never) {
    return false;
  }
  if (mode == ColorMode::Always) {
    return true;
  }
  const char *no_color = std::getenv("NO_COLOR");
  if (no_color != nullptr && no_color[0] != '\0') {
    return false;
  }
  return isatty(STDOUT_FILENO) != 0;
}

OutputFormat resolve_format(OutputFormat requested_format, bool is_tty_stream) {
  if (requested_format == OutputFormat::Auto) {
    return is_tty_stream ? OutputFormat::Human : OutputFormat::Plain;
  }
  return requested_format;
}

void Formatter::print_chats(const std::vector<ChatItem> &chats,
                            OutputFormat format, ColorMode color_mode,
                            std::ostream &out, bool verbose, bool pretty,
                            const std::vector<std::string> &fields) {
  const bool is_tty =
      (out.rdbuf() == std::cout.rdbuf() && isatty(STDOUT_FILENO) != 0);
  const OutputFormat fmt = resolve_format(format, is_tty);
  const bool use_color = should_use_color(color_mode);

  if (fmt == OutputFormat::Json || fmt == OutputFormat::JsonL ||
      fmt == OutputFormat::Csv || !fields.empty()) {
    emit_projected_collection(
        chats, chat_schema_fields(),
        [&](const ChatItem &c) {
          return project_fields(chat_schema_fields(c), fields);
        },
        fmt, use_color, pretty, true, fields, out);
    return;
  }

  if (fmt == OutputFormat::Markdown) {
    out << "| Chat ID | Type | Title | Unread | Last Activity |\n";
    out << "| :--- | :--- | :--- | :--- | :--- |\n";
    for (const auto &c : chats) {
      out << std::format("| {} | {} | {} | {} | {} |\n", c.id,
                         humanize_chat_type(c.type),
                         escape_markdown_table_cell(c.title), c.unread_count,
                         format_iso8601(c.last_message_date));
    }
    return;
  }

  // Human/Plain mode
  if (verbose) {
    if (use_color) {
      out << std::format("{}{:<20} {:<15} {:<30} {:<8} {}{}\n", COLOR_BOLD,
                         "CHAT ID", "TYPE", "TITLE", "UNREAD", "LAST ACTIVITY",
                         COLOR_RESET);
      out << COLOR_GRAY << std::string(95, '-') << COLOR_RESET << "\n";
    } else {
      out << std::format("{:<20} {:<15} {:<30} {:<8} {}\n", "CHAT ID", "TYPE",
                         "TITLE", "UNREAD", "LAST ACTIVITY");
      out << std::string(95, '-') << "\n";
    }

    for (const auto &c : chats) {
      const auto human_type = humanize_chat_type(c.type);
      const auto rel_time = humanize_relative_time(c.last_message_date);
      if (use_color) {
        out << std::format(
            "{}{:<20}{} {}{:<15}{} {}{:<30}{} {}{:<8}{} {}{}{}\n", COLOR_CYAN,
            c.id, COLOR_RESET, COLOR_YELLOW, human_type, COLOR_RESET,
            COLOR_GREEN, c.title, COLOR_RESET, COLOR_RED, c.unread_count,
            COLOR_RESET, COLOR_GRAY, rel_time, COLOR_RESET);
      } else {
        out << std::format("{:<20} {:<15} {:<30} {:<8} {}\n", c.id, human_type,
                           c.title, c.unread_count, rel_time);
      }
    }
  } else {
    if (use_color) {
      out << std::format("{}{:<20} {:<15} {:<30} {}{}\n", COLOR_BOLD, "CHAT ID",
                         "TYPE", "TITLE", "UNREAD", COLOR_RESET);
      out << COLOR_GRAY << std::string(75, '-') << COLOR_RESET << "\n";
    } else {
      out << std::format("{:<20} {:<15} {:<30} {}\n", "CHAT ID", "TYPE",
                         "TITLE", "UNREAD");
      out << std::string(75, '-') << "\n";
    }

    for (const auto &c : chats) {
      const auto human_type = humanize_chat_type(c.type);
      if (use_color) {
        out << std::format("{}{:<20}{} {}{:<15}{} {}{:<30}{} {}{}{}\n",
                           COLOR_CYAN, c.id, COLOR_RESET, COLOR_YELLOW,
                           human_type, COLOR_RESET, COLOR_GREEN, c.title,
                           COLOR_RESET, COLOR_RED, c.unread_count, COLOR_RESET);
      } else {
        out << std::format("{:<20} {:<15} {:<30} {}\n", c.id, human_type,
                           c.title, c.unread_count);
      }
    }
  }
}

void Formatter::print_topics(const std::vector<TopicItem> &topics,
                             OutputFormat format, ColorMode color_mode,
                             std::ostream &out, bool verbose, bool pretty,
                             const std::vector<std::string> &fields) {
  const bool is_tty =
      (out.rdbuf() == std::cout.rdbuf() && isatty(STDOUT_FILENO) != 0);
  const OutputFormat fmt = resolve_format(format, is_tty);
  const bool use_color = should_use_color(color_mode);

  if (fmt == OutputFormat::Json || fmt == OutputFormat::JsonL ||
      fmt == OutputFormat::Csv || !fields.empty()) {
    emit_projected_collection(
        topics, topic_schema_fields(),
        [&](const TopicItem &t) -> std::vector<InfoField> {
          // Preserve historical JSON fields when no --fields specified
          if (fields.empty() &&
              (fmt == OutputFormat::Json || fmt == OutputFormat::JsonL)) {
            return {
                {"id", "TOPIC ID", std::to_string(t.id), true},
                {"name", "NAME", t.name, false},
                {
                    "messages_count",
                    "MESSAGES COUNT",
                    std::to_string(t.message_count),
                    true,
                },
                {
                    "custom_emoji_id",
                    "CUSTOM EMOJI ID",
                    std::to_string(t.custom_emoji_id),
                    true,
                },
                {
                    "last_message_date",
                    "LAST DATE",
                    std::to_string(t.last_message_date),
                    true,
                },
                {
                    "last_message_iso",
                    "LAST ACTIVITY",
                    format_iso8601(t.last_message_date),
                    false,
                },
            };
          }
          return project_fields(topic_schema_fields(t), fields);
        },
        fmt, use_color, pretty, true, fields, out);
    return;
  }

  if (fmt == OutputFormat::Markdown) {
    out << "| Topic ID | Name | Message Count | Last Activity |\n";
    out << "| :--- | :--- | :--- | :--- |\n";
    for (const auto &t : topics) {
      out << std::format("| {} | {} | {} | {} |\n", t.id,
                         escape_markdown_table_cell(t.name), t.message_count,
                         format_iso8601(t.last_message_date));
    }
    return;
  }

  // Human/Plain mode
  if (verbose) {
    if (use_color) {
      out << std::format("{}{:<15} {:<30} {:<15} {}{}\n", COLOR_BOLD,
                         "TOPIC ID", "NAME", "MESSAGES COUNT", "LAST ACTIVITY",
                         COLOR_RESET);
      out << COLOR_GRAY << std::string(85, '-') << COLOR_RESET << "\n";
    } else {
      out << std::format("{:<15} {:<30} {:<15} {}\n", "TOPIC ID", "NAME",
                         "MESSAGES COUNT", "LAST ACTIVITY");
      out << std::string(85, '-') << "\n";
    }

    for (const auto &t : topics) {
      const auto rel_time = humanize_relative_time(t.last_message_date);
      if (use_color) {
        out << std::format("{}{:<15}{} {}{:<30}{} {}{:<15}{} {}{}{}\n",
                           COLOR_CYAN, t.id, COLOR_RESET, COLOR_GREEN, t.name,
                           COLOR_RESET, COLOR_YELLOW, t.message_count,
                           COLOR_RESET, COLOR_GRAY, rel_time, COLOR_RESET);
      } else {
        out << std::format("{:<15} {:<30} {:<15} {}\n", t.id, t.name,
                           t.message_count, rel_time);
      }
    }
  } else {
    if (use_color) {
      out << std::format("{}{:<15} {:<30} {}{}\n", COLOR_BOLD, "TOPIC ID",
                         "NAME", "MESSAGES COUNT", COLOR_RESET);
      out << COLOR_GRAY << std::string(65, '-') << COLOR_RESET << "\n";
    } else {
      out << std::format("{:<15} {:<30} {}\n", "TOPIC ID", "NAME",
                         "MESSAGES COUNT");
      out << std::string(65, '-') << "\n";
    }

    for (const auto &t : topics) {
      if (use_color) {
        out << std::format("{}{:<15}{} {}{:<30}{} {}{}{}\n", COLOR_CYAN, t.id,
                           COLOR_RESET, COLOR_GREEN, t.name, COLOR_RESET,
                           COLOR_YELLOW, t.message_count, COLOR_RESET);
      } else {
        out << std::format("{:<15} {:<30} {}\n", t.id, t.name, t.message_count);
      }
    }
  }
}

void Formatter::print_messages(const std::vector<MessageItem> &messages,
                               OutputFormat format, ColorMode color_mode,
                               std::ostream &out, bool verbose, bool pretty,
                               const std::vector<std::string> &fields) {
  const bool is_tty =
      (out.rdbuf() == std::cout.rdbuf() && isatty(STDOUT_FILENO) != 0);
  const OutputFormat fmt = resolve_format(format, is_tty);
  const bool use_color = should_use_color(color_mode);

  if (fmt == OutputFormat::Json || fmt == OutputFormat::JsonL ||
      fmt == OutputFormat::Csv || !fields.empty()) {
    emit_projected_collection(
        messages, message_schema_fields(),
        [&](const MessageItem &m) {
          return project_fields(message_schema_fields(m), fields);
        },
        fmt, use_color, pretty, true, fields, out);
    return;
  }

  if (fmt == OutputFormat::Markdown) {
    out << "| Message ID | Date | Sender | Text |\n";
    out << "| :--- | :--- | :--- | :--- |\n";
    for (const auto &m : messages) {
      out << std::format("| {} | {} | {} | {} |\n", m.id,
                         format_iso8601(m.date),
                         escape_markdown_table_cell(m.sender),
                         escape_markdown_table_cell(m.text));
    }
    return;
  }

  // Human/Plain mode
  for (const auto &m : messages) {
    const auto lines = split_lines(m.text);
    if (lines.empty()) {
      continue;
    }

    const std::string date_str = humanize_relative_time(m.date);
    const std::string sender_plain =
        m.sender.empty() ? std::string{} : std::format("<{}>: ", m.sender);
    const std::string prefix_plain =
        (verbose ? std::format("[MsgID {} | {}] ", m.id, date_str)
                 : std::format("({}) ", date_str)) +
        sender_plain;
    const std::string indent(prefix_plain.size(), ' ');

    if (use_color) {
      const std::string sender_colored =
          m.sender.empty()
              ? std::string{}
              : std::format("{}<{}>:{} ", COLOR_YELLOW, m.sender, COLOR_RESET);
      if (verbose) {
        out << std::format("{}[MsgID {}]{} {}({}){} {}{}\n", COLOR_CYAN, m.id,
                           COLOR_RESET, COLOR_DIM, date_str, COLOR_RESET,
                           sender_colored, lines[0]);
      } else {
        out << std::format("{}({}){} {}{}\n", COLOR_DIM, date_str, COLOR_RESET,
                           sender_colored, lines[0]);
      }
    } else {
      out << std::format("{}{}\n", prefix_plain, lines[0]);
    }
    for (size_t i = 1; i < lines.size(); ++i) {
      out << std::format("{}{}\n", indent, lines[i]);
    }
  }
}

void Formatter::print_folders(const std::vector<ChatFolderSummary> &folders,
                              OutputFormat format, ColorMode color_mode,
                              std::ostream &out, bool verbose, bool pretty,
                              const std::vector<std::string> &fields) {
  const bool is_tty =
      (out.rdbuf() == std::cout.rdbuf() && isatty(STDOUT_FILENO) != 0);
  const OutputFormat fmt = resolve_format(format, is_tty);
  const bool use_color = should_use_color(color_mode);

  if (fmt == OutputFormat::Json || fmt == OutputFormat::JsonL ||
      fmt == OutputFormat::Csv || !fields.empty()) {
    emit_projected_collection(
        folders, folder_schema_fields(),
        [&](const ChatFolderSummary &f) {
          return project_fields(folder_schema_fields(f), fields);
        },
        fmt, use_color, pretty, false, fields, out);
    return;
  }

  if (fmt == OutputFormat::Markdown) {
    out << "| Folder ID | Title | Categories | Pinned Chats | Included Chats "
           "|\n";
    out << "|---|---|---|---|---|\n";
    for (const auto &f : folders) {
      std::string cats;
      if (f.include_groups) {
        cats += "Groups ";
      }
      if (f.include_channels) {
        cats += "Channels ";
      }
      if (f.include_bots) {
        cats += "Bots ";
      }
      if (f.include_contacts) {
        cats += "Contacts ";
      }
      if (f.include_non_contacts) {
        cats += "Non-Contacts ";
      }
      if (cats.empty()) {
        cats = "Explicit IDs";
      }

      out << std::format("| {} | {} | {} | {} | {} |\n", f.id,
                         escape_markdown_table_cell(f.title), cats,
                         f.pinned_chat_ids.size(), f.included_chat_ids.size());
    }
    return;
  }

  if (folders.empty()) {
    out << "[INFO] No chat folders configured.\n";
    return;
  }

  out << std::format("{:<6} {:<24} {:<32} {:<12}\n", "ID", "TITLE",
                     "CATEGORIES", "CHATS");
  out << std::string(76, '-') << "\n";

  for (const auto &f : folders) {
    std::string cats;
    if (f.include_groups) {
      cats += "[Groups] ";
    }
    if (f.include_channels) {
      cats += "[Channels] ";
    }
    if (f.include_bots) {
      cats += "[Bots] ";
    }
    if (f.include_contacts) {
      cats += "[Contacts] ";
    }
    if (f.include_non_contacts) {
      cats += "[NonContacts] ";
    }
    if (cats.empty()) {
      cats = "[Custom]";
    }

    const std::string counts =
        std::format("{} pinned/{} incl", f.pinned_chat_ids.size(),
                    f.included_chat_ids.size());

    if (use_color) {
      out << std::format("{}{:<6}{} {}{:<24}{} {}{:<32}{} {}{:<12}{}\n",
                         COLOR_CYAN, f.id, COLOR_RESET, COLOR_BOLD, f.title,
                         COLOR_RESET, COLOR_GREEN, cats, COLOR_RESET, COLOR_DIM,
                         counts, COLOR_RESET);
    } else {
      out << std::format("{:<6} {:<24} {:<32} {:<12}\n", f.id, f.title, cats,
                         counts);
    }

    if (verbose &&
        (!f.pinned_chat_ids.empty() || !f.included_chat_ids.empty())) {
      if (!f.pinned_chat_ids.empty()) {
        out << "       Pinned Chat IDs: ";
        for (size_t i = 0; i < f.pinned_chat_ids.size(); ++i) {
          out << (i > 0 ? ", " : "") << f.pinned_chat_ids[i];
        }
        out << "\n";
      }
      if (!f.included_chat_ids.empty()) {
        out << "       Included Chat IDs: ";
        for (size_t i = 0; i < f.included_chat_ids.size(); ++i) {
          out << (i > 0 ? ", " : "") << f.included_chat_ids[i];
        }
        out << "\n";
      }
    }
  }
}

void Formatter::print_users(const std::vector<UserItem> &users,
                            OutputFormat format, ColorMode color_mode,
                            std::ostream &out, bool verbose, bool pretty,
                            const std::vector<std::string> &fields) {
  (void)verbose;
  const bool is_tty =
      (out.rdbuf() == std::cout.rdbuf() && isatty(STDOUT_FILENO) != 0);
  const OutputFormat fmt = resolve_format(format, is_tty);
  const bool use_color = should_use_color(color_mode);

  if (fmt == OutputFormat::Json || fmt == OutputFormat::JsonL ||
      fmt == OutputFormat::Csv || !fields.empty()) {
    emit_projected_collection(
        users, user_schema_fields(),
        [&](const UserItem &u) {
          return project_fields(user_schema_fields(u), fields);
        },
        fmt, use_color, pretty, false, fields, out);
    return;
  }

  if (fmt == OutputFormat::Markdown) {
    out << "| User ID | Name | Username | Phone | Status |\n";
    out << "|---|---|---|---|---|\n";
    for (const auto &u : users) {
      const std::string fullname =
          u.first_name + (u.last_name.empty() ? "" : " " + u.last_name);
      out << std::format("| {} | {} | {} | {} | {} |\n", u.id,
                         escape_markdown_table_cell(fullname),
                         escape_markdown_table_cell(u.username),
                         escape_markdown_table_cell(u.phone_number),
                         escape_markdown_table_cell(u.status));
    }
    return;
  }

  if (users.empty()) {
    out << "[INFO] No users found.\n";
    return;
  }

  out << std::format("{:<15} {:<25} {:<20} {:<15}\n", "USER ID", "NAME",
                     "USERNAME", "STATUS");
  out << std::string(75, '-') << "\n";

  for (const auto &u : users) {
    const std::string fullname =
        u.first_name + (u.last_name.empty() ? "" : " " + u.last_name);
    const std::string uname = u.username.empty() ? "-" : "@" + u.username;
    if (use_color) {
      out << std::format("{}{:<15}{} {}{:<25}{} {}{:<20}{} {}{:<15}{}\n",
                         COLOR_CYAN, u.id, COLOR_RESET, COLOR_BOLD, fullname,
                         COLOR_RESET, COLOR_GREEN, uname, COLOR_RESET,
                         COLOR_DIM, u.status, COLOR_RESET);
    } else {
      out << std::format("{:<15} {:<25} {:<20} {:<15}\n", u.id, fullname, uname,
                         u.status);
    }
  }
}

namespace {

template <typename Item, typename SchemaFn>
[[nodiscard]] std::string render_json_array_str(const std::vector<Item> &items,
                                                const SchemaFn &to_fields,
                                                bool compact) {
  std::ostringstream ss;
  ss << '[';
  for (size_t i = 0; i < items.size(); ++i) {
    if (!compact && i == 0) {
      ss << '\n';
    }
    if (!compact) {
      ss << "    ";
    }
    write_json_fields(ss, to_fields(items[i]), false, 0);
    if (i + 1 < items.size()) {
      ss << (compact ? "," : ",\n");
    } else if (!compact) {
      ss << "\n  ";
    }
  }
  ss << ']';
  return ss.str();
}

void print_search_csv(const SearchSummary &summary,
                      const std::vector<std::string> &fields,
                      std::ostream &out) {
  const std::vector<InfoField> schema = {
      {"kind", "KIND", "", false},     {"id", "ID", "", false},
      {"title", "TITLE", "", false},   {"sender", "SENDER", "", false},
      {"date_iso", "DATE", "", false}, {"text", "TEXT", "", false},
  };
  const auto active_schema = project_fields(schema, fields, true);
  std::vector<std::vector<InfoField>> rows;

  const auto add_chats = [&](std::string_view kind,
                             const std::vector<ChatItem> &items) {
    for (const auto &c : items) {
      rows.push_back(project_fields(
          {
              {"kind", "KIND", std::string(kind), false},
              {"id", "ID", std::to_string(c.id), true},
              {"title", "TITLE", c.title, false},
              {
                  "sender",
                  "SENDER",
                  std::string(humanize_chat_type(c.type)),
                  false,
              },
              {
                  "date_iso",
                  "DATE",
                  format_iso8601(c.last_message_date),
                  false,
              },
              {"text", "TEXT", "", false},
          },
          fields));
    }
  };
  const auto add_msgs = [&](std::string_view kind,
                            const std::vector<MessageItem> &items) {
    for (const auto &m : items) {
      rows.push_back(project_fields(
          {
              {"kind", "KIND", std::string(kind), false},
              {"id", "ID", std::to_string(m.id), true},
              {"title", "TITLE", std::to_string(m.chat_id), true},
              {"sender", "SENDER", m.sender, false},
              {"date_iso", "DATE", format_iso8601(m.date), false},
              {"text", "TEXT", m.text, false},
          },
          fields));
    }
  };

  add_chats("chat", summary.chats);
  add_chats("supergroup", summary.supergroups);
  for (const auto &u : summary.users) {
    const std::string fullname =
        u.first_name + (u.last_name.empty() ? "" : " " + u.last_name);
    rows.push_back(project_fields(
        {
            {"kind", "KIND", "user", false},
            {"id", "ID", std::to_string(u.id), true},
            {"title", "TITLE", fullname, false},
            {"sender", "SENDER", u.username, false},
            {"date_iso", "DATE", "", false},
            {"text", "TEXT", u.status, false},
        },
        fields));
  }
  add_msgs("message", summary.messages);
  add_msgs("file", summary.files);
  write_csv_rows(out, rows, active_schema);
}

void print_search_json(const SearchSummary &summary, OutputFormat fmt,
                       bool pretty, const std::vector<std::string> &fields,
                       std::ostream &out) {
  const bool compact = (fmt == OutputFormat::JsonL) || !pretty;
  const auto chat_fn = [](const ChatItem &c) { return chat_schema_fields(c); };
  const auto user_fn = [](const UserItem &u) { return user_schema_fields(u); };
  const auto msg_fn = [](const MessageItem &m) {
    return message_schema_fields(m);
  };

  const std::vector<InfoField> top_fields = project_fields(
      {
          {"query", "QUERY", summary.query, false},
          {
              "chats_count",
              "CHATS",
              std::to_string(summary.chats.size()),
              true,
          },
          {
              "supergroups_count",
              "SUPERGROUPS",
              std::to_string(summary.supergroups.size()),
              true,
          },
          {
              "users_count",
              "USERS",
              std::to_string(summary.users.size()),
              true,
          },
          {
              "messages_count",
              "MESSAGES",
              std::to_string(summary.messages.size()),
              true,
          },
          {
              "files_count",
              "FILES",
              std::to_string(summary.files.size()),
              true,
          },
          {
              "chats",
              "CHATS",
              render_json_array_str(summary.chats, chat_fn, compact),
              true,
          },
          {
              "supergroups",
              "SUPERGROUPS",
              render_json_array_str(summary.supergroups, chat_fn, compact),
              true,
          },
          {
              "users",
              "USERS",
              render_json_array_str(summary.users, user_fn, compact),
              true,
          },
          {
              "messages",
              "MESSAGES",
              render_json_array_str(summary.messages, msg_fn, compact),
              true,
          },
          {
              "files",
              "FILES",
              render_json_array_str(summary.files, msg_fn, compact),
              true,
          },
      },
      fields, true);
  write_json_fields(out, top_fields, !compact, 0);
  out << '\n';
}

void print_search_text(const SearchSummary &summary, OutputFormat format,
                       ColorMode color_mode, bool verbose, bool pretty,
                       const std::vector<std::string> &fields,
                       std::ostream &out) {
  out << "=== SEARCH RESULTS FOR: \"" << summary.query << "\" ===\n\n";
  if (!summary.chats.empty() && field_wanted("chats", fields)) {
    out << "--- CHATS (" << summary.chats.size() << ") ---\n";
    Formatter::print_chats(summary.chats, format, color_mode, out, verbose,
                           pretty);
    out << "\n";
  }
  if (!summary.supergroups.empty() && field_wanted("supergroups", fields)) {
    out << "--- SUPERGROUPS (" << summary.supergroups.size() << ") ---\n";
    Formatter::print_chats(summary.supergroups, format, color_mode, out,
                           verbose, pretty);
    out << "\n";
  }
  if (!summary.users.empty() && field_wanted("users", fields)) {
    out << "--- USERS (" << summary.users.size() << ") ---\n";
    Formatter::print_users(summary.users, format, color_mode, out, verbose,
                           pretty);
    out << "\n";
  }
  if (!summary.messages.empty() && field_wanted("messages", fields)) {
    out << "--- MESSAGES (" << summary.messages.size() << ") ---\n";
    Formatter::print_messages(summary.messages, format, color_mode, out,
                              verbose, pretty);
    out << "\n";
  }
  if (!summary.files.empty() && field_wanted("files", fields)) {
    out << "--- FILES & ATTACHMENTS (" << summary.files.size() << ") ---\n";
    Formatter::print_messages(summary.files, format, color_mode, out, verbose,
                              pretty);
    out << "\n";
  }

  if (summary.chats.empty() && summary.supergroups.empty() &&
      summary.users.empty() && summary.messages.empty() &&
      summary.files.empty()) {
    out << "[INFO] No search results matching query.\n";
  }
}

} // namespace

void Formatter::print_search_summary(const SearchSummary &summary,
                                     OutputFormat format, ColorMode color_mode,
                                     std::ostream &out, bool verbose,
                                     bool pretty,
                                     const std::vector<std::string> &fields) {
  const bool is_tty =
      (out.rdbuf() == std::cout.rdbuf() && isatty(STDOUT_FILENO) != 0);
  const OutputFormat fmt = resolve_format(format, is_tty);

  if (fmt == OutputFormat::Csv) {
    print_search_csv(summary, fields, out);
    return;
  }
  if (fmt == OutputFormat::Json || fmt == OutputFormat::JsonL) {
    print_search_json(summary, fmt, pretty, fields, out);
    return;
  }
  print_search_text(summary, format, color_mode, verbose, pretty, fields, out);
}

void Formatter::print_error(const ErrorPayload &err, OutputFormat format,
                            ColorMode color_mode, std::ostream &out,
                            bool pretty) {
  const bool is_tty =
      (out.rdbuf() == std::cerr.rdbuf() && isatty(STDERR_FILENO) != 0);
  const OutputFormat fmt = resolve_format(format, is_tty);
  const bool use_color = should_use_color(color_mode);

  const std::vector<RenderedField> err_fields = {
      {"status", "STATUS", "error", false},
      {"code", "CODE", std::to_string(err.code), true},
      {"error_type", "ERROR TYPE", err.error_type, false},
      {"message", "MESSAGE", err.message, false},
      {"remediation", "REMEDIATION", err.remediation, false},
  };

  if (fmt == OutputFormat::Json) {
    write_json_fields(out, err_fields, pretty, 0);
    out << '\n';
    return;
  }

  if (fmt == OutputFormat::JsonL) {
    write_json_fields(out, err_fields, false, 0);
    out << '\n';
    return;
  }

  if (fmt == OutputFormat::Csv) {
    write_csv_rows(out, {err_fields}, err_fields);
    return;
  }

  if (use_color) {
    out << std::format("{}[ERROR {}]{} {}: {}\n", COLOR_RED, err.code,
                       COLOR_RESET, err.error_type, err.message);
    if (!err.remediation.empty()) {
      out << std::format("{}[TIP]{} {}\n", COLOR_YELLOW, COLOR_RESET,
                         err.remediation);
    }
  } else {
    out << std::format("[ERROR {}] {}: {}\n", err.code, err.error_type,
                       err.message);
    if (!err.remediation.empty()) {
      out << std::format("[TIP] {}\n", err.remediation);
    }
  }
}

void Formatter::print_mutation_result(const MutationResult &result,
                                      OutputFormat format, ColorMode color_mode,
                                      std::ostream &out, bool pretty,
                                      const std::vector<std::string> &fields) {
  const bool is_tty =
      (out.rdbuf() == std::cout.rdbuf() && isatty(STDOUT_FILENO) != 0);
  const OutputFormat fmt = resolve_format(format, is_tty);
  const bool use_color = should_use_color(color_mode);

  std::vector<RenderedField> all_fields = {
      {"status", "STATUS", result.status, false},
      {"action", "ACTION", result.action, false},
      {"dry_run", "DRY RUN", result.dry_run ? "true" : "false", true},
      {"message", "MESSAGE", result.message, false},
  };
  for (const auto &d : result.details) {
    all_fields.push_back({d.key, d.key, d.value, d.raw_json});
  }

  const auto selected = project_fields(all_fields, fields, true);

  if (fmt == OutputFormat::Json) {
    write_json_fields(out, selected, pretty, 0);
    out << '\n';
    return;
  }
  if (fmt == OutputFormat::JsonL) {
    write_json_fields(out, selected, false, 0);
    out << '\n';
    return;
  }
  if (fmt == OutputFormat::Csv) {
    write_csv_rows(out, {selected}, selected);
    return;
  }
  if (fmt == OutputFormat::Markdown) {
    write_markdown_projected(out, {selected}, selected);
    return;
  }

  if (!fields.empty()) {
    write_table_projected(out, {selected}, selected, use_color);
    return;
  }

  const std::string_view tag = result.dry_run ? "[DRY-RUN]" : "[OK]";
  if (use_color) {
    out << (result.dry_run ? COLOR_YELLOW : COLOR_GREEN) << tag << COLOR_RESET
        << ' ' << result.message << '\n';
  } else {
    out << tag << ' ' << result.message << '\n';
  }
  for (const auto &d : result.details) {
    out << "  " << d.key << ": " << d.value << '\n';
  }
}

void Formatter::print_mutation_result(const MutationResult &result,
                                      const RenderOptions &opts,
                                      std::ostream &out) {
  print_mutation_result(result, opts.format, opts.color_mode, out, opts.pretty,
                        opts.fields);
}

void Formatter::render(const RenderablePayload &payload,
                       std::string_view /*command_name*/, OutputFormat format,
                       ColorMode color_mode, std::ostream &out, bool verbose,
                       bool pretty, const std::vector<std::string> &fields) {
  std::visit(
      [&](const auto &data) {
        using T = std::decay_t<decltype(data)>;
        if constexpr (std::is_same_v<T, std::vector<ChatItem>>) {
          print_chats(data, format, color_mode, out, verbose, pretty, fields);
        } else if constexpr (std::is_same_v<T, std::vector<TopicItem>>) {
          print_topics(data, format, color_mode, out, verbose, pretty, fields);
        } else if constexpr (std::is_same_v<T, std::vector<MessageItem>>) {
          print_messages(data, format, color_mode, out, verbose, pretty,
                         fields);
        } else if constexpr (std::is_same_v<T,
                                            std::vector<ChatFolderSummary>>) {
          print_folders(data, format, color_mode, out, verbose, pretty, fields);
        } else if constexpr (std::is_same_v<T, std::vector<UserItem>>) {
          print_users(data, format, color_mode, out, verbose, pretty, fields);
        } else if constexpr (std::is_same_v<T, SearchSummary>) {
          print_search_summary(data, format, color_mode, out, verbose, pretty,
                               fields);
        } else if constexpr (std::is_same_v<T, ErrorPayload>) {
          print_error(data, format, color_mode, out, pretty);
        }
      },
      payload);
}

void Formatter::render(const RenderablePayload &payload,
                       std::string_view command_name, const RenderOptions &opts,
                       std::ostream &out) {
  render(payload, command_name, opts.format, opts.color_mode, out, opts.verbose,
         opts.pretty, opts.fields);
}

void Formatter::print_key_value(const std::vector<InfoField> &fields,
                                const RenderOptions &opts, std::ostream &out) {
  const bool is_tty =
      (out.rdbuf() == std::cout.rdbuf() && isatty(STDOUT_FILENO) != 0);
  const OutputFormat fmt = resolve_format(opts.format, is_tty);
  const auto selected = project_fields(fields, opts.fields, true);

  if (fmt == OutputFormat::Json) {
    write_json_fields(out, selected, opts.pretty, 0);
    out << '\n';
    return;
  }
  if (fmt == OutputFormat::JsonL) {
    write_json_fields(out, selected, false, 0);
    out << '\n';
    return;
  }
  if (fmt == OutputFormat::Csv) {
    write_csv_rows(out, {selected}, selected);
    return;
  }
  if (fmt == OutputFormat::Markdown) {
    out << "| Field | Value |\n| --- | --- |\n";
    for (const auto &f : selected) {
      out << "| " << escape_markdown_table_cell(f.label) << " | "
          << escape_markdown_table_cell(f.value) << " |\n";
    }
    return;
  }
  if (fmt == OutputFormat::Plain) {
    for (const auto &f : selected) {
      out << f.key << '=' << sanitize_table_cell(f.value) << '\n';
    }
    return;
  }
  for (const auto &f : selected) {
    out << f.label << ": " << f.value << '\n';
  }
}

void Formatter::print_table(const std::vector<std::vector<InfoField>> &rows,
                            const RenderOptions &opts, std::ostream &out,
                            std::string_view empty_message) {
  const bool is_tty =
      (out.rdbuf() == std::cout.rdbuf() && isatty(STDOUT_FILENO) != 0);
  const OutputFormat fmt = resolve_format(opts.format, is_tty);
  const bool use_color = should_use_color(opts.color_mode);

  if (rows.empty()) {
    if (fmt == OutputFormat::Json) {
      out << "[]\n";
    } else if (fmt != OutputFormat::JsonL && fmt != OutputFormat::Plain &&
               fmt != OutputFormat::Csv && !empty_message.empty()) {
      out << empty_message << '\n';
    }
    return;
  }

  const auto schema = project_fields(rows.front(), opts.fields, true);
  std::vector<std::vector<InfoField>> projected;
  projected.reserve(rows.size());
  for (const auto &row : rows) {
    projected.push_back(project_fields(row, opts.fields));
  }
  emit_projected_rows(out, fmt, use_color, opts.pretty, false, projected,
                      schema);
}

void Formatter::print_table(const std::vector<InfoField> &columns,
                            const std::vector<std::vector<std::string>> &rows,
                            const RenderOptions &opts, std::ostream &out,
                            std::string_view empty_message) {
  std::vector<std::vector<InfoField>> info_rows;
  info_rows.reserve(rows.size());
  for (const auto &row : rows) {
    std::vector<InfoField> fields;
    fields.reserve(columns.size());
    for (size_t c = 0; c < columns.size(); ++c) {
      fields.push_back({
          columns[c].key,
          columns[c].label.empty() ? columns[c].key : columns[c].label,
          c < row.size() ? row[c] : std::string{},
          columns[c].raw_json,
      });
    }
    info_rows.push_back(std::move(fields));
  }
  print_table(info_rows, opts, out, empty_message);
}

} // namespace grm::fmt
