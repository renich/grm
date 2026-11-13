#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/logger.hpp"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <format>
#include <iomanip>
#include <iostream>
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

} // namespace

std::string_view humanize_chat_type(std::string_view tdlib_type) {
  if (tdlib_type == "chatTypeSupergroup")
    return "Supergroup";
  if (tdlib_type == "chatTypeBasicGroup")
    return "Basic Group";
  if (tdlib_type == "chatTypePrivate")
    return "Private Chat";
  if (tdlib_type == "chatTypeSecret")
    return "Secret Chat";

  if (tdlib_type.starts_with("chatType")) {
    return tdlib_type.substr(8);
  }
  return tdlib_type;
}

std::string_view humanize_auth_code_type(std::string_view tdlib_type) {
  if (tdlib_type == "authenticationCodeTypeTelegramMessage")
    return "In-App Message";
  if (tdlib_type == "authenticationCodeTypeSms")
    return "SMS";
  if (tdlib_type == "authenticationCodeTypeCall")
    return "Phone Call";

  if (tdlib_type.starts_with("authenticationCodeType")) {
    return tdlib_type.substr(22);
  }
  return tdlib_type;
}

std::string humanize_bytes(int64_t bytes) {
  if (bytes < 0)
    return "0 B";
  if (bytes < 1024)
    return std::format("{} B", bytes);
  constexpr double kKiB = 1024.0;
  constexpr double kMiB = 1024.0 * 1024.0;
  constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;

  auto val = static_cast<double>(bytes);
  if (val < kMiB) {
    return std::format("{:.1f} KiB", val / kKiB);
  }
  if (val < kGiB) {
    return std::format("{:.1f} MiB", val / kMiB);
  }
  return std::format("{:.2f} GiB", val / kGiB);
}

std::string humanize_relative_time(int64_t timestamp_sec, int64_t now_sec) {
  if (timestamp_sec <= 0)
    return "Never";
  if (now_sec <= 0) {
    now_sec = std::chrono::duration_cast<std::chrono::seconds>(
                  std::chrono::system_clock::now().time_since_epoch())
                  .count();
  }

  int64_t diff = now_sec - timestamp_sec;
  if (diff < -5)
    return "In the future";
  if (diff < 30)
    return "Just now";
  if (diff < 60)
    return std::format("{}s ago", diff);
  if (diff < 3600)
    return std::format("{}m ago", diff / 60);
  if (diff < 86400)
    return std::format("{}h ago", diff / 3600);
  if (diff < 604800)
    return std::format("{}d ago", diff / 86400);

  return format_iso8601(timestamp_sec);
}

std::string format_iso8601(int64_t timestamp_sec) {
  if (timestamp_sec <= 0)
    return "";
  auto t = static_cast<std::time_t>(timestamp_sec);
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

bool should_use_color(ColorMode mode) {
  if (mode == ColorMode::Never) {
    return false;
  }
  if (mode == ColorMode::Always) {
    return true;
  }

  const char *no_color = std::getenv("NO_COLOR");
  if (no_color && no_color[0] != '\0') {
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
                            std::ostream &out, bool verbose) {
  const bool is_tty =
      (out.rdbuf() == std::cout.rdbuf() && isatty(STDOUT_FILENO) != 0);
  const OutputFormat fmt = resolve_format(format, is_tty);
  const bool use_color = should_use_color(color_mode);

  if (fmt == OutputFormat::Json) {
    out << "{\n  \"status\": \"success\",\n  \"count\": " << chats.size()
        << ",\n  \"data\": [\n";
    for (size_t i = 0; i < chats.size(); ++i) {
      const auto &c = chats[i];
      out << std::format("    {{\n"
                         "      \"id\": {},\n"
                         "      \"type\": \"{}\",\n"
                         "      \"title\": \"{}\",\n"
                         "      \"unread_count\": {},\n"
                         "      \"last_message_date\": {},\n"
                         "      \"last_message_iso\": \"{}\"\n"
                         "    }}{}",
                         c.id, escape_json_string(humanize_chat_type(c.type)),
                         escape_json_string(c.title), c.unread_count,
                         c.last_message_date,
                         format_iso8601(c.last_message_date),
                         (i + 1 < chats.size() ? ",\n" : "\n"));
    }
    out << "  ]\n}\n";
    return;
  }

  if (fmt == OutputFormat::JsonL) {
    for (const auto &c : chats) {
      out << std::format(
          R"({{"id":{},"type":"{}","title":"{}","unread_count":{},"last_message_date":{},"last_message_iso":"{}"}})"
          "\n",
          c.id, escape_json_string(humanize_chat_type(c.type)),
          escape_json_string(c.title), c.unread_count, c.last_message_date,
          format_iso8601(c.last_message_date));
    }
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
                             std::ostream &out, bool verbose) {
  const bool is_tty =
      (out.rdbuf() == std::cout.rdbuf() && isatty(STDOUT_FILENO) != 0);
  const OutputFormat fmt = resolve_format(format, is_tty);
  const bool use_color = should_use_color(color_mode);

  if (fmt == OutputFormat::Json) {
    out << "{\n  \"status\": \"success\",\n  \"count\": " << topics.size()
        << ",\n  \"data\": [\n";
    for (size_t i = 0; i < topics.size(); ++i) {
      const auto &t = topics[i];
      out << std::format("    {{\n"
                         "      \"id\": {},\n"
                         "      \"name\": \"{}\",\n"
                         "      \"messages_count\": {},\n"
                         "      \"custom_emoji_id\": {},\n"
                         "      \"last_message_date\": {},\n"
                         "      \"last_message_iso\": \"{}\"\n"
                         "    }}{}",
                         t.id, escape_json_string(t.name), t.message_count,
                         t.custom_emoji_id, t.last_message_date,
                         format_iso8601(t.last_message_date),
                         (i + 1 < topics.size() ? ",\n" : "\n"));
    }
    out << "  ]\n}\n";
    return;
  }

  if (fmt == OutputFormat::JsonL) {
    for (const auto &t : topics) {
      out << std::format(
          R"({{"id":{},"name":"{}","messages_count":{},"custom_emoji_id":{},"last_message_date":{},"last_message_iso":"{}"}})"
          "\n",
          t.id, escape_json_string(t.name), t.message_count, t.custom_emoji_id,
          t.last_message_date, format_iso8601(t.last_message_date));
    }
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

static std::vector<std::string_view> split_lines(std::string_view text) {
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

std::string escape_markdown_table_cell(std::string_view text) {
  std::string escaped;
  escaped.reserve(text.size() * 2);
  for (char c : text) {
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

void Formatter::print_messages(const std::vector<MessageItem> &messages,
                               OutputFormat format, ColorMode color_mode,
                               std::ostream &out, bool verbose) {
  const bool is_tty =
      (out.rdbuf() == std::cout.rdbuf() && isatty(STDOUT_FILENO) != 0);
  const OutputFormat fmt = resolve_format(format, is_tty);
  const bool use_color = should_use_color(color_mode);

  if (fmt == OutputFormat::Json) {
    out << "{\n  \"status\": \"success\",\n  \"count\": " << messages.size()
        << ",\n  \"data\": [\n";
    for (size_t i = 0; i < messages.size(); ++i) {
      const auto &m = messages[i];
      out << std::format("    {{\n"
                         "      \"id\": {},\n"
                         "      \"chat_id\": {},\n"
                         "      \"date\": {},\n"
                         "      \"date_iso\": \"{}\",\n"
                         "      \"sender\": \"{}\",\n"
                         "      \"text\": \"{}\",\n"
                         "      \"has_attachment\": {},\n"
                         "      \"attachment_type\": \"{}\"\n"
                         "    }}{}",
                         m.id, m.chat_id, m.date, format_iso8601(m.date),
                         escape_json_string(m.sender),
                         escape_json_string(m.text),
                         (m.has_attachment ? "true" : "false"),
                         escape_json_string(m.attachment_type),
                         (i + 1 < messages.size() ? ",\n" : "\n"));
    }
    out << "  ]\n}\n";
    return;
  }

  if (fmt == OutputFormat::JsonL) {
    for (const auto &m : messages) {
      out << std::format(
          R"({{"id":{},"chat_id":{},"date":{},"date_iso":"{}","sender":"{}",)"
          R"("text":"{}","has_attachment":{},"attachment_type":"{}"}})"
          "\n",
          m.id, m.chat_id, m.date, format_iso8601(m.date),
          escape_json_string(m.sender), escape_json_string(m.text),
          (m.has_attachment ? "true" : "false"),
          escape_json_string(m.attachment_type));
    }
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
    auto lines = split_lines(m.text);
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
                              std::ostream &out, bool verbose) {
  const bool is_tty =
      (out.rdbuf() == std::cout.rdbuf() && isatty(STDOUT_FILENO) != 0);
  const OutputFormat fmt = resolve_format(format, is_tty);
  const bool use_color = should_use_color(color_mode);

  if (fmt == OutputFormat::Json) {
    out << "[\n";
    for (size_t i = 0; i < folders.size(); ++i) {
      const auto &f = folders[i];
      out << std::format(
          "  {{\n"
          "    \"id\": {},\n"
          "    \"title\": \"{}\",\n"
          "    \"icon\": \"{}\",\n"
          "    \"color_id\": {},\n"
          "    \"include_groups\": {},\n"
          "    \"include_channels\": {},\n"
          "    \"include_bots\": {},\n"
          "    \"include_contacts\": {},\n"
          "    \"include_non_contacts\": {},\n"
          "    \"exclude_muted\": {},\n"
          "    \"exclude_read\": {},\n"
          "    \"exclude_archived\": {}\n"
          "  }}{}",
          f.id, escape_json_string(f.title), escape_json_string(f.icon),
          f.color_id, f.include_groups ? "true" : "false",
          f.include_channels ? "true" : "false",
          f.include_bots ? "true" : "false",
          f.include_contacts ? "true" : "false",
          f.include_non_contacts ? "true" : "false",
          f.exclude_muted ? "true" : "false", f.exclude_read ? "true" : "false",
          f.exclude_archived ? "true" : "false",
          (i + 1 < folders.size()) ? ",\n" : "\n");
    }
    out << "]\n";
    return;
  }

  if (fmt == OutputFormat::JsonL) {
    for (const auto &f : folders) {
      out << std::format(
          R"({{"id":{},"title":"{}","icon":"{}","color_id":{},"include_groups":{},"include_channels":{},"include_bots":{},"include_contacts":{},"include_non_contacts":{},"exclude_muted":{},"exclude_read":{},"exclude_archived":{}}})"
          "\n",
          f.id, escape_json_string(f.title), escape_json_string(f.icon),
          f.color_id, f.include_groups ? "true" : "false",
          f.include_channels ? "true" : "false",
          f.include_bots ? "true" : "false",
          f.include_contacts ? "true" : "false",
          f.include_non_contacts ? "true" : "false",
          f.exclude_muted ? "true" : "false", f.exclude_read ? "true" : "false",
          f.exclude_archived ? "true" : "false");
    }
    return;
  }

  if (fmt == OutputFormat::Markdown) {
    out << "| Folder ID | Title | Categories | Pinned Chats | Included Chats "
           "|\n";
    out << "|---|---|---|---|---|\n";
    for (const auto &f : folders) {
      std::string cats;
      if (f.include_groups)
        cats += "Groups ";
      if (f.include_channels)
        cats += "Channels ";
      if (f.include_bots)
        cats += "Bots ";
      if (f.include_contacts)
        cats += "Contacts ";
      if (f.include_non_contacts)
        cats += "Non-Contacts ";
      if (cats.empty())
        cats = "Explicit IDs";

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
    if (f.include_groups)
      cats += "[Groups] ";
    if (f.include_channels)
      cats += "[Channels] ";
    if (f.include_bots)
      cats += "[Bots] ";
    if (f.include_contacts)
      cats += "[Contacts] ";
    if (f.include_non_contacts)
      cats += "[NonContacts] ";
    if (cats.empty())
      cats = "[Custom]";

    std::string counts =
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
                            std::ostream &out, bool verbose) {
  (void)verbose;
  const bool is_tty =
      (out.rdbuf() == std::cout.rdbuf() && isatty(STDOUT_FILENO) != 0);
  const OutputFormat fmt = resolve_format(format, is_tty);
  const bool use_color = should_use_color(color_mode);

  if (fmt == OutputFormat::Json) {
    out << "[\n";
    for (size_t i = 0; i < users.size(); ++i) {
      const auto &u = users[i];
      out << std::format(
          "  {{\n"
          "    \"id\": {},\n"
          "    \"first_name\": \"{}\",\n"
          "    \"last_name\": \"{}\",\n"
          "    \"username\": \"{}\",\n"
          "    \"phone_number\": \"{}\",\n"
          "    \"status\": \"{}\"\n"
          "  }}{}",
          u.id, escape_json_string(u.first_name),
          escape_json_string(u.last_name), escape_json_string(u.username),
          escape_json_string(u.phone_number), escape_json_string(u.status),
          (i + 1 < users.size()) ? ",\n" : "\n");
    }
    out << "]\n";
    return;
  }

  if (fmt == OutputFormat::JsonL) {
    for (const auto &u : users) {
      out << std::format(
          R"({{"id":{},"first_name":"{}","last_name":"{}","username":"{}","phone_number":"{}","status":"{}"}})"
          "\n",
          u.id, escape_json_string(u.first_name),
          escape_json_string(u.last_name), escape_json_string(u.username),
          escape_json_string(u.phone_number), escape_json_string(u.status));
    }
    return;
  }

  if (fmt == OutputFormat::Markdown) {
    out << "| User ID | Name | Username | Phone | Status |\n";
    out << "|---|---|---|---|---|\n";
    for (const auto &u : users) {
      std::string fullname =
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
    std::string fullname =
        u.first_name + (u.last_name.empty() ? "" : " " + u.last_name);
    std::string uname = u.username.empty() ? "-" : "@" + u.username;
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

void Formatter::print_search_summary(const SearchSummary &summary,
                                     OutputFormat format, ColorMode color_mode,
                                     std::ostream &out, bool verbose) {
  const bool is_tty =
      (out.rdbuf() == std::cout.rdbuf() && isatty(STDOUT_FILENO) != 0);
  const OutputFormat fmt = resolve_format(format, is_tty);

  if (fmt == OutputFormat::Json || fmt == OutputFormat::JsonL) {
    const bool compact = (fmt == OutputFormat::JsonL);
    const std::string_view item_sep = compact ? "," : ",\n";
    const std::string_view item_end = compact ? "" : "\n  ";
    const auto write_chats_arr = [&](const std::vector<ChatItem> &items) {
      out << "[";
      for (size_t i = 0; i < items.size(); ++i) {
        const auto &c = items[i];
        if (!compact && i == 0) {
          out << "\n";
        }
        out << std::format(
            R"({}{{"id":{},"type":"{}","title":"{}","unread_count":{},"last_message_date":{},"last_message_iso":"{}"}}{})",
            compact ? "" : "    ", c.id,
            escape_json_string(humanize_chat_type(c.type)),
            escape_json_string(c.title), c.unread_count, c.last_message_date,
            format_iso8601(c.last_message_date),
            (i + 1 < items.size()) ? item_sep : item_end);
      }
      out << "]";
    };
    const auto write_users_arr = [&](const std::vector<UserItem> &items) {
      out << "[";
      for (size_t i = 0; i < items.size(); ++i) {
        const auto &u = items[i];
        if (!compact && i == 0) {
          out << "\n";
        }
        out << std::format(
            R"({}{{"id":{},"first_name":"{}","last_name":"{}","username":"{}","phone_number":"{}","status":"{}"}}{})",
            compact ? "" : "    ", u.id, escape_json_string(u.first_name),
            escape_json_string(u.last_name), escape_json_string(u.username),
            escape_json_string(u.phone_number), escape_json_string(u.status),
            (i + 1 < items.size()) ? item_sep : item_end);
      }
      out << "]";
    };
    const auto write_msgs_arr = [&](const std::vector<MessageItem> &items) {
      out << "[";
      for (size_t i = 0; i < items.size(); ++i) {
        const auto &m = items[i];
        if (!compact && i == 0) {
          out << "\n";
        }
        out << std::format(
            R"({}{{"id":{},"chat_id":{},"date":{},"date_iso":"{}","sender":"{}","text":"{}","has_attachment":{},"attachment_type":"{}"}}{})",
            compact ? "" : "    ", m.id, m.chat_id, m.date,
            format_iso8601(m.date), escape_json_string(m.sender),
            escape_json_string(m.text), m.has_attachment ? "true" : "false",
            escape_json_string(m.attachment_type),
            (i + 1 < items.size()) ? item_sep : item_end);
      }
      out << "]";
    };

    if (compact) {
      out << std::format(
          R"({{"query":"{}","chats_count":{},"supergroups_count":{},"users_count":{},"messages_count":{},"files_count":{},"chats":)",
          escape_json_string(summary.query), summary.chats.size(),
          summary.supergroups.size(), summary.users.size(),
          summary.messages.size(), summary.files.size());
      write_chats_arr(summary.chats);
      out << ",\"supergroups\":";
      write_chats_arr(summary.supergroups);
      out << ",\"users\":";
      write_users_arr(summary.users);
      out << ",\"messages\":";
      write_msgs_arr(summary.messages);
      out << ",\"files\":";
      write_msgs_arr(summary.files);
      out << "}\n";
    } else {
      out << std::format(
          "{{\n  \"query\": \"{}\",\n  \"chats_count\": {},\n"
          "  \"supergroups_count\": {},\n  \"users_count\": {},\n"
          "  \"messages_count\": {},\n  \"files_count\": {},\n"
          "  \"chats\": ",
          escape_json_string(summary.query), summary.chats.size(),
          summary.supergroups.size(), summary.users.size(),
          summary.messages.size(), summary.files.size());
      write_chats_arr(summary.chats);
      out << ",\n  \"supergroups\": ";
      write_chats_arr(summary.supergroups);
      out << ",\n  \"users\": ";
      write_users_arr(summary.users);
      out << ",\n  \"messages\": ";
      write_msgs_arr(summary.messages);
      out << ",\n  \"files\": ";
      write_msgs_arr(summary.files);
      out << "\n}\n";
    }
    return;
  }

  out << "=== SEARCH RESULTS FOR: \"" << summary.query << "\" ===\n\n";
  if (!summary.chats.empty()) {
    out << "--- CHATS (" << summary.chats.size() << ") ---\n";
    print_chats(summary.chats, format, color_mode, out, verbose);
    out << "\n";
  }
  if (!summary.supergroups.empty()) {
    out << "--- SUPERGROUPS (" << summary.supergroups.size() << ") ---\n";
    print_chats(summary.supergroups, format, color_mode, out, verbose);
    out << "\n";
  }
  if (!summary.users.empty()) {
    out << "--- USERS (" << summary.users.size() << ") ---\n";
    print_users(summary.users, format, color_mode, out, verbose);
    out << "\n";
  }
  if (!summary.messages.empty()) {
    out << "--- MESSAGES (" << summary.messages.size() << ") ---\n";
    print_messages(summary.messages, format, color_mode, out, verbose);
    out << "\n";
  }
  if (!summary.files.empty()) {
    out << "--- FILES & ATTACHMENTS (" << summary.files.size() << ") ---\n";
    print_messages(summary.files, format, color_mode, out, verbose);
    out << "\n";
  }

  if (summary.chats.empty() && summary.supergroups.empty() &&
      summary.users.empty() && summary.messages.empty() &&
      summary.files.empty()) {
    out << "[INFO] No search results matching query.\n";
  }
}

void Formatter::print_error(const ErrorPayload &err, OutputFormat format,
                            ColorMode color_mode, std::ostream &out) {
  const bool is_tty =
      (out.rdbuf() == std::cerr.rdbuf() && isatty(STDERR_FILENO) != 0);
  const OutputFormat fmt = resolve_format(format, is_tty);
  const bool use_color = should_use_color(color_mode);

  if (fmt == OutputFormat::Json) {
    out << std::format("{{\n"
                       "  \"status\": \"error\",\n"
                       "  \"code\": {},\n"
                       "  \"error_type\": \"{}\",\n"
                       "  \"message\": \"{}\",\n"
                       "  \"remediation\": \"{}\"\n"
                       "}}\n",
                       err.code, escape_json_string(err.error_type),
                       escape_json_string(err.message),
                       escape_json_string(err.remediation));
    return;
  }

  if (fmt == OutputFormat::JsonL) {
    out << std::format(
        R"({{"status":"error","code":{},"error_type":"{}","message":"{}","remediation":"{}"}})"
        "\n",
        err.code, escape_json_string(err.error_type),
        escape_json_string(err.message), escape_json_string(err.remediation));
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

void Formatter::render(const RenderablePayload &payload,
                       std::string_view /*command_name*/, OutputFormat format,
                       ColorMode color_mode, std::ostream &out, bool verbose) {
  std::visit(
      [&](const auto &data) {
        using T = std::decay_t<decltype(data)>;
        if constexpr (std::is_same_v<T, std::vector<ChatItem>>) {
          print_chats(data, format, color_mode, out, verbose);
        } else if constexpr (std::is_same_v<T, std::vector<TopicItem>>) {
          print_topics(data, format, color_mode, out, verbose);
        } else if constexpr (std::is_same_v<T, std::vector<MessageItem>>) {
          print_messages(data, format, color_mode, out, verbose);
        } else if constexpr (std::is_same_v<T,
                                            std::vector<ChatFolderSummary>>) {
          print_folders(data, format, color_mode, out, verbose);
        } else if constexpr (std::is_same_v<T, std::vector<UserItem>>) {
          print_users(data, format, color_mode, out, verbose);
        } else if constexpr (std::is_same_v<T, SearchSummary>) {
          print_search_summary(data, format, color_mode, out, verbose);
        } else if constexpr (std::is_same_v<T, ErrorPayload>) {
          print_error(data, format, color_mode, out);
        }
      },
      payload);
}

} // namespace grm::fmt
