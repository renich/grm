/// @file exporter.hpp
/// @brief Chat history export utilities (JSON/CSV/HTML/Text), HTML escaping,
/// strict media URI allowlist, and symlink-safe media copy.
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

  /// Strict relative-path allowlist for HTML `href`/`src` attributes: rejects
  /// URI schemes (`:`), protocol-relative (`//`), leading `/`, backslashes,
  /// `..`/`.` traversal segments, whitespace edges, and control characters.
  [[nodiscard]] static bool is_safe_media_href(std::string_view raw_path);

  /// Copies `src_path` into `media_dir / dest_filename`, rejecting symlinks at
  /// `media_dir` or the destination path and verifying canonical containment.
  [[nodiscard]] static std::expected<std::filesystem::path, std::string>
  copy_media_safely(const std::filesystem::path &src_path,
                    const std::filesystem::path &media_dir,
                    std::string_view dest_filename);

private:
  [[nodiscard]] static std::string escape_csv_field(const std::string &field);
};

} // namespace grm
