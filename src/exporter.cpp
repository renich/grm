/// @file exporter.cpp
/// @brief Implementation of JSON, CSV, HTML5, and plaintext chat history
/// exporters with strict URI allowlisting and symlink-safe media staging.
#include "grm/exporter.hpp"
#include "grm/json_utils.hpp"
#include "grm/string_utils.hpp"
#include <cctype>
#include <ctime>
#include <format>
#include <fstream>
#include <functional>

namespace grm {

namespace {

[[nodiscard]] std::string format_utc_datetime(int64_t epoch, bool iso_t) {
  if (epoch <= 0) {
    return iso_t ? "1970-01-01T00:00:00Z" : "1970-01-01 00:00:00";
  }
  const auto raw = static_cast<std::time_t>(epoch);
  std::tm utc_tm{};
  gmtime_r(&raw, &utc_tm);
  if (iso_t) {
    return std::format("{:04d}-{:02d}-{:02d}T{:02d}:{:02d}:{:02d}Z",
                       utc_tm.tm_year + 1900, utc_tm.tm_mon + 1, utc_tm.tm_mday,
                       utc_tm.tm_hour, utc_tm.tm_min, utc_tm.tm_sec);
  }
  return std::format("{:04d}-{:02d}-{:02d} {:02d}:{:02d}:{:02d}",
                     utc_tm.tm_year + 1900, utc_tm.tm_mon + 1, utc_tm.tm_mday,
                     utc_tm.tm_hour, utc_tm.tm_min, utc_tm.tm_sec);
}

[[nodiscard]] bool is_image_media(const MessageRecord &m) {
  const std::string lower_type = str::to_lower_ascii(m.media_type);
  if (lower_type == "photo" || lower_type == "messagephoto" ||
      lower_type == "animation" || lower_type == "messageanimation" ||
      lower_type == "sticker" || lower_type == "messagesticker") {
    return true;
  }
  const std::string lower_path = str::to_lower_ascii(m.media_path);
  return lower_path.ends_with(".jpg") || lower_path.ends_with(".jpeg") ||
         lower_path.ends_with(".png") || lower_path.ends_with(".gif") ||
         lower_path.ends_with(".webp") || lower_path.ends_with(".bmp") ||
         lower_path.ends_with(".avif");
}

void write_html_preamble(std::ostream &out, size_t message_count) {
  out << "<!DOCTYPE html>\n"
         "<html lang=\"en\">\n"
         "<head>\n"
         "  <meta charset=\"utf-8\">\n"
         "  <meta name=\"viewport\" content=\"width=device-width, "
         "initial-scale=1\">\n"
         "  <meta http-equiv=\"Content-Security-Policy\" "
         "content=\"default-src 'none'; img-src 'self'; "
         "style-src 'unsafe-inline'; base-uri 'none'; form-action 'none';\">\n"
         "  <title>Telegram Chat Export</title>\n"
         "  <style>\n"
         "    :root { color-scheme: light dark; }\n"
         "    body { font-family: system-ui, -apple-system, sans-serif; "
         "margin: 0; padding: 2rem; line-height: 1.5; background: #f6f8fa; "
         "color: #1f2328; }\n"
         "    main.transcript { max-width: 860px; margin: 0 auto; }\n"
         "    h1 { font-size: 1.4rem; margin: 0 0 1.25rem; }\n"
         "    article.message { background: #ffffff; border: 1px solid "
         "#d0d7de; border-radius: 8px; padding: 0.85rem 1rem; margin-bottom: "
         "0.75rem; }\n"
         "    header.meta { display: flex; justify-content: space-between; "
         "gap: 1rem; font-size: 0.85rem; margin-bottom: 0.4rem; }\n"
         "    .sender { font-weight: 600; color: #0969da; }\n"
         "    .timestamp { color: #656d76; font-family: ui-monospace, "
         "monospace; }\n"
         "    .body { white-space: pre-wrap; word-break: break-word; }\n"
         "    .media { margin-top: 0.5rem; font-size: 0.9rem; }\n"
         "    .media img { max-width: 480px; max-height: 360px; "
         "border-radius: 6px; border: 1px solid #d0d7de; display: block; }\n"
         "    @media (prefers-color-scheme: dark) {\n"
         "      body { background: #0d1117; color: #e6edf3; }\n"
         "      article.message { background: #161b22; border-color: #30363d; "
         "}\n"
         "      .sender { color: #58a6ff; }\n"
         "      .timestamp { color: #8b949e; }\n"
         "      .media img { border-color: #30363d; }\n"
         "    }\n"
         "  </style>\n"
         "</head>\n"
         "<body>\n"
         "  <main class=\"transcript\">\n"
         "    <h1>Telegram Chat Export ("
      << message_count << " messages)</h1>\n";
}

void write_html_message(std::ostream &out, const MessageRecord &m) {
  const std::string sender_label =
      m.sender.empty() ? "Unknown" : Exporter::escape_html(m.sender);
  const std::string iso_ts = format_utc_datetime(m.date, true);
  const std::string display_ts = format_utc_datetime(m.date, false) + " UTC";

  out << std::format(
      "    <article class=\"message\" data-id=\"{}\" data-chat-id=\"{}\">\n"
      "      <header class=\"meta\">\n"
      "        <span class=\"sender\">{}</span>\n"
      "        <time class=\"timestamp\" datetime=\"{}\">{}</time>\n"
      "      </header>\n",
      m.id, m.chat_id, sender_label, iso_ts, display_ts);

  if (!m.text.empty()) {
    out << std::format("      <div class=\"body\">{}</div>\n",
                       Exporter::escape_html(m.text));
  }
  if (!m.media_path.empty()) {
    if (Exporter::is_safe_media_href(m.media_path)) {
      const std::string safe_href = Exporter::escape_html(m.media_path);
      const std::string alt_text = m.media_type.empty()
                                       ? "Attachment"
                                       : Exporter::escape_html(m.media_type);
      if (is_image_media(m)) {
        out << std::format(
            "      <div class=\"media\"><a href=\"{}\">"
            "<img src=\"{}\" alt=\"{}\" loading=\"lazy\"></a></div>\n",
            safe_href, safe_href, alt_text);
      } else {
        out << std::format("      <div class=\"media\"><a href=\"{}\">"
                           "Attachment: {}</a></div>\n",
                           safe_href, safe_href);
      }
    } else {
      out << "      <div class=\"media\">[unsafe media path omitted]</div>\n";
    }
  }
  out << "    </article>\n";
}

[[nodiscard]] std::expected<void, std::string>
write_export_file(const std::filesystem::path &out_path, std::string_view label,
                  const std::function<void(std::ostream &)> &writer) {
  std::ofstream outfile(out_path, std::ios::trunc);
  if (!outfile.is_open()) {
    return std::unexpected(std::format("Failed to open file for {} export: {}",
                                       label, out_path.string()));
  }
  writer(outfile);
  outfile.flush();
  if (!outfile) {
    return std::unexpected(
        std::format("Failed to write {} export: {}", label, out_path.string()));
  }
  return {};
}

} // namespace

bool Exporter::is_safe_media_href(std::string_view raw_path) {
  if (raw_path.empty()) {
    return false;
  }
  if (std::isspace(static_cast<unsigned char>(raw_path.front())) != 0 ||
      std::isspace(static_cast<unsigned char>(raw_path.back())) != 0) {
    return false;
  }
  if (raw_path.front() == '/' || raw_path.contains("//")) {
    return false;
  }
  for (const char ch : raw_path) {
    const auto uch = static_cast<unsigned char>(ch);
    if (uch < 0x20U || uch == 0x7FU || ch == ':' || ch == '\\') {
      return false;
    }
  }

  size_t pos = 0;
  while (pos <= raw_path.size()) {
    const size_t slash = raw_path.find('/', pos);
    const std::string_view seg = (slash == std::string_view::npos)
                                     ? raw_path.substr(pos)
                                     : raw_path.substr(pos, slash - pos);
    if (seg.empty() || seg == "." || seg == "..") {
      return false;
    }
    if (slash == std::string_view::npos) {
      break;
    }
    pos = slash + 1;
  }
  return true;
}

std::expected<std::filesystem::path, std::string>
Exporter::copy_media_safely(const std::filesystem::path &src_path,
                            const std::filesystem::path &media_dir,
                            std::string_view dest_filename) {
  if (dest_filename.empty() || dest_filename == "." || dest_filename == ".." ||
      dest_filename.contains('/') || dest_filename.contains('\\')) {
    return std::unexpected(
        std::format("Unsafe media filename '{}'", dest_filename));
  }
  if (media_dir.empty()) {
    return std::unexpected("Media output directory cannot be empty");
  }

  std::error_code ec;
  const auto dir_status = std::filesystem::symlink_status(media_dir, ec);
  if (ec && ec != std::errc::no_such_file_or_directory) {
    return std::unexpected(
        std::format("Failed to inspect media directory '{}': {}",
                    media_dir.string(), ec.message()));
  }
  if (!ec && std::filesystem::is_symlink(dir_status)) {
    return std::unexpected(
        std::format("Refusing to export media into symlink directory '{}'",
                    media_dir.string()));
  }
  if (ec == std::errc::no_such_file_or_directory) {
    ec.clear();
    if (!std::filesystem::create_directories(media_dir, ec) && ec) {
      return std::unexpected(
          std::format("Failed to create media directory '{}': {}",
                      media_dir.string(), ec.message()));
    }
  }

  std::filesystem::path dest = media_dir / std::string(dest_filename);
  ec.clear();
  const auto dst_status = std::filesystem::symlink_status(dest, ec);
  if (ec && ec != std::errc::no_such_file_or_directory) {
    return std::unexpected(std::format("Failed to inspect destination '{}': {}",
                                       dest.string(), ec.message()));
  }
  if (!ec && std::filesystem::is_symlink(dst_status)) {
    return std::unexpected(
        std::format("Refusing to overwrite symlink at '{}'", dest.string()));
  }

  ec.clear();
  const auto media_canon = std::filesystem::canonical(media_dir, ec);
  if (ec) {
    return std::unexpected(
        std::format("Failed to resolve media directory '{}': {}",
                    media_dir.string(), ec.message()));
  }
  ec.clear();
  const auto dst_parent_canon =
      std::filesystem::canonical(dest.parent_path(), ec);
  if (ec || dst_parent_canon != media_canon) {
    return std::unexpected(
        std::format("Media destination '{}' escapes target directory '{}'",
                    dest.string(), media_dir.string()));
  }

  ec.clear();
  const auto src_canon = std::filesystem::weakly_canonical(src_path, ec);
  if (ec) {
    return std::unexpected(
        std::format("Failed to resolve source media '{}': {}",
                    src_path.string(), ec.message()));
  }
  ec.clear();
  const auto dst_canon = std::filesystem::weakly_canonical(dest, ec);
  if (ec) {
    return std::unexpected(
        std::format("Failed to resolve destination media '{}': {}",
                    dest.string(), ec.message()));
  }

  if (src_canon != dst_canon) {
    ec.clear();
    if (!std::filesystem::copy_file(
            src_path, dest, std::filesystem::copy_options::overwrite_existing,
            ec)) {
      return std::unexpected(std::format("Failed to copy '{}' to '{}': {}",
                                         src_path.string(), dest.string(),
                                         ec.message()));
    }
  }
  return dest;
}

std::string Exporter::escape_html(std::string_view text) {
  std::string escaped;
  escaped.reserve(text.size() + 16);
  for (char ch : text) {
    switch (ch) {
    case '&':
      escaped += "&amp;";
      break;
    case '<':
      escaped += "&lt;";
      break;
    case '>':
      escaped += "&gt;";
      break;
    case '"':
      escaped += "&quot;";
      break;
    case '\'':
      escaped += "&#39;";
      break;
    default:
      escaped += ch;
      break;
    }
  }
  return escaped;
}

std::string Exporter::escape_csv_field(const std::string &field) {
  bool needs_quotes = false;
  std::string escaped;
  escaped.reserve(field.size() + 8);

  for (char c : field) {
    if (c == '"') {
      needs_quotes = true;
      escaped += "\"\"";
    } else {
      if (c == ',' || c == '\n' || c == '\r') {
        needs_quotes = true;
      }
      escaped += c;
    }
  }

  if (needs_quotes) {
    return "\"" + escaped + "\"";
  }
  return escaped;
}

void Exporter::write_json(const std::vector<MessageRecord> &messages,
                          std::ostream &out) {
  out << "[\n";
  for (size_t i = 0; i < messages.size(); ++i) {
    const auto &m = messages[i];
    out << std::format("  {{\n"
                       "    \"id\": {},\n"
                       "    \"chat_id\": {},\n"
                       "    \"date\": {},\n"
                       "    \"sender\": \"{}\",\n"
                       "    \"text\": \"{}\"",
                       m.id, m.chat_id, m.date, escape_json_string(m.sender),
                       escape_json_string(m.text));
    if (!m.media_path.empty() || !m.media_type.empty()) {
      out << std::format(",\n    \"media_path\": \"{}\",\n"
                         "    \"media_type\": \"{}\"",
                         escape_json_string(m.media_path),
                         escape_json_string(m.media_type));
    }
    out << std::format("\n  }}{}", (i + 1 < messages.size() ? ",\n" : "\n"));
  }
  out << "]\n";
}

void Exporter::write_csv(const std::vector<MessageRecord> &messages,
                         std::ostream &out) {
  out << "id,chat_id,date,sender,text,media_path,media_type\n";
  for (const auto &m : messages) {
    out << std::format("{},{},{},{},{},{},{}\n", m.id, m.chat_id, m.date,
                       escape_csv_field(m.sender), escape_csv_field(m.text),
                       escape_csv_field(m.media_path),
                       escape_csv_field(m.media_type));
  }
}

void Exporter::write_html(const std::vector<MessageRecord> &messages,
                          std::ostream &out) {
  write_html_preamble(out, messages.size());
  for (const auto &m : messages) {
    write_html_message(out, m);
  }
  out << "  </main>\n"
         "</body>\n"
         "</html>\n";
}

void Exporter::write_txt(const std::vector<MessageRecord> &messages,
                         std::ostream &out) {
  for (const auto &m : messages) {
    const std::string ts = format_utc_datetime(m.date, false);
    const std::string &sender = m.sender.empty() ? "Unknown" : m.sender;
    out << std::format("[{}] {} ({}):", ts, sender, m.id);
    if (!m.text.empty()) {
      out << ' ' << m.text;
    }
    if (!m.media_path.empty()) {
      if (!m.text.empty() && m.text.contains('\n')) {
        out << std::format("\n  [media: {}]", m.media_path);
      } else {
        out << std::format(" [media: {}]", m.media_path);
      }
    }
    out << '\n';
  }
}

std::expected<void, std::string>
Exporter::to_json(const std::vector<MessageRecord> &messages,
                  const std::filesystem::path &out_path) {
  return write_export_file(out_path, "JSON",
                           [&](std::ostream &os) { write_json(messages, os); });
}

std::expected<void, std::string>
Exporter::to_csv(const std::vector<MessageRecord> &messages,
                 const std::filesystem::path &out_path) {
  return write_export_file(out_path, "CSV",
                           [&](std::ostream &os) { write_csv(messages, os); });
}

std::expected<void, std::string>
Exporter::to_html(const std::vector<MessageRecord> &messages,
                  const std::filesystem::path &out_path) {
  return write_export_file(out_path, "HTML",
                           [&](std::ostream &os) { write_html(messages, os); });
}

std::expected<void, std::string>
Exporter::to_txt(const std::vector<MessageRecord> &messages,
                 const std::filesystem::path &out_path) {
  return write_export_file(out_path, "TXT",
                           [&](std::ostream &os) { write_txt(messages, os); });
}

} // namespace grm
