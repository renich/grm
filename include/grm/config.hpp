#pragma once

#include "grm/formatter.hpp"
#include "grm/logger.hpp"
#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace grm {

enum class NameFormat : std::uint8_t { Username, Fullname };

struct CliOptions {
  std::string phone;
  std::string code;
  std::string password_file;
  std::string profile;
  std::filesystem::path custom_config_path;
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

  [[nodiscard]] static std::expected<Config, std::string>
  load(const std::filesystem::path &custom_path = {},
       std::string_view profile_override = {});

  [[nodiscard]] static std::expected<void, std::string>
  validate_profile_name(std::string_view profile_name);
};

} // namespace grm
