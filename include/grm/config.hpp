/// @file config.hpp
/// @brief XDG-compliant configuration loader, profile validation, enum
/// converters, and runtime paths.
#pragma once

#include "grm/formatter.hpp"
#include "grm/logger.hpp"
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace grm {

enum class NameFormat : std::uint8_t { Username, Fullname };

/// Parses explicit output format names (`human`, `markdown`, `json`, `jsonl`,
/// `ndjson`, `plain`, `csv`). Returns `std::nullopt` for `auto` or unknown.
[[nodiscard]] std::optional<fmt::OutputFormat>
parse_output_format(std::string_view str) noexcept;

/// Serializes `OutputFormat` to its canonical CLI/config/wire token.
[[nodiscard]] std::string_view
output_format_name(fmt::OutputFormat fmt) noexcept;

/// Parses color mode names (`auto`, `always`, `never`).
[[nodiscard]] std::optional<fmt::ColorMode>
parse_color_mode(std::string_view str) noexcept;

/// Serializes `ColorMode` to its canonical CLI/config/wire token.
[[nodiscard]] std::string_view color_mode_name(fmt::ColorMode mode) noexcept;

/// Parses sender name format (`username`, `fullname`, `full_name`, `full`).
[[nodiscard]] std::optional<NameFormat>
parse_name_format(std::string_view str) noexcept;

/// Serializes `NameFormat` to its canonical CLI/config/wire token.
[[nodiscard]] std::string_view name_format_name(NameFormat nf) noexcept;

struct CliOptions {
  std::string phone;
  std::string code;
  std::string password_file;
  std::string profile;
  std::filesystem::path custom_config_path;
  std::filesystem::path client_cwd;
  std::vector<std::string> fields;
  log::VerbosityLevel verbosity{log::VerbosityLevel::Normal};
  fmt::OutputFormat format{fmt::OutputFormat::Auto};
  fmt::ColorMode color_mode{fmt::ColorMode::Auto};
  NameFormat name_format{NameFormat::Username};
  bool use_test_dc{false};
  bool help{false};
  bool help_all{false};
  bool pretty{false};
  bool version{false};
  bool qr{false};
  bool password_stdin{false};
  bool dry_run{false};
  bool force_daemon{false};
  bool no_daemon{false};
};

struct Config {
  int32_t api_id{0};
  std::string api_hash;
  std::string profile{"default"};
  std::filesystem::path config_dir;
  std::filesystem::path config_path;
  std::filesystem::path db_dir;
  fmt::OutputFormat default_format{fmt::OutputFormat::Auto};
  fmt::ColorMode default_color_mode{fmt::ColorMode::Auto};
  NameFormat default_name_format{NameFormat::Username};
  bool daemon_auto_start{false};

  /// Loads config from CLI override, environment variables, and XDG paths.
  /// When `read_only` is true, inspects paths without creating directories
  /// or altering file/directory permissions (for `doctor`, `--dry-run`,
  /// `--help`).
  [[nodiscard]] static std::expected<Config, std::string>
  load(const std::filesystem::path &custom_path = {},
       std::string_view profile_override = {}, bool read_only = false);

  /// Validates that `profile_name` is safe for filesystem path composition.
  [[nodiscard]] static std::expected<void, std::string>
  validate_profile_name(std::string_view profile_name);
};

} // namespace grm
