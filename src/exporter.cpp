#include "grm/exporter.hpp"
#include "grm/json_utils.hpp"
#include <format>
#include <fstream>
#include <sstream>

namespace grm {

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
                       "    \"text\": \"{}\"\n"
                       "  }}{}",
                       m.id, m.chat_id, m.date, escape_json_string(m.sender),
                       escape_json_string(m.text),
                       (i + 1 < messages.size() ? ",\n" : "\n"));
  }
  out << "]\n";
}

void Exporter::write_csv(const std::vector<MessageRecord> &messages,
                         std::ostream &out) {
  out << "id,chat_id,date,sender,text\n";
  for (const auto &m : messages) {
    out << std::format("{},{},{},{},{}\n", m.id, m.chat_id, m.date,
                       escape_csv_field(m.sender), escape_csv_field(m.text));
  }
}

std::expected<void, std::string>
Exporter::to_json(const std::vector<MessageRecord> &messages,
                  const std::filesystem::path &out_path) {
  std::ofstream outfile(out_path, std::ios::trunc);
  if (!outfile.is_open()) {
    return std::unexpected("Failed to open file for JSON export: " +
                           out_path.string());
  }
  write_json(messages, outfile);
  outfile.flush();
  if (!outfile) {
    return std::unexpected("Failed to write JSON export: " + out_path.string());
  }
  return {};
}

std::expected<void, std::string>
Exporter::to_csv(const std::vector<MessageRecord> &messages,
                 const std::filesystem::path &out_path) {
  std::ofstream outfile(out_path, std::ios::trunc);
  if (!outfile.is_open()) {
    return std::unexpected("Failed to open file for CSV export: " +
                           out_path.string());
  }
  write_csv(messages, outfile);
  outfile.flush();
  if (!outfile) {
    return std::unexpected("Failed to write CSV export: " + out_path.string());
  }
  return {};
}

} // namespace grm
