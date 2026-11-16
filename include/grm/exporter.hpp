/// @file exporter.hpp
/// @brief Chat history export utilities (JSON/CSV/HTML/Text) and HTML escaping.
#pragma once

#include <expected>
#include <filesystem>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

namespace grm {

struct MessageRecord {
  int64_t id{0};
  int64_t chat_id{0};
  int64_t date{0};
  std::string sender;
  std::string text;
  std::string media_path;
  std::string media_type;
};

class Exporter {
public:
  static void write_json(const std::vector<MessageRecord> &messages,
                         std::ostream &out);
  static void write_csv(const std::vector<MessageRecord> &messages,
                        std::ostream &out);
  static void write_html(const std::vector<MessageRecord> &messages,
                         std::ostream &out);
  static void write_txt(const std::vector<MessageRecord> &messages,
                        std::ostream &out);

  [[nodiscard]] static std::expected<void, std::string>
  to_json(const std::vector<MessageRecord> &messages,
          const std::filesystem::path &out_path);

  [[nodiscard]] static std::expected<void, std::string>
  to_csv(const std::vector<MessageRecord> &messages,
         const std::filesystem::path &out_path);

  [[nodiscard]] static std::expected<void, std::string>
  to_html(const std::vector<MessageRecord> &messages,
          const std::filesystem::path &out_path);

  [[nodiscard]] static std::expected<void, std::string>
  to_txt(const std::vector<MessageRecord> &messages,
         const std::filesystem::path &out_path);

  [[nodiscard]] static std::string escape_html(std::string_view text);

private:
  [[nodiscard]] static std::string escape_csv_field(const std::string &field);
};

} // namespace grm
