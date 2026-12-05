/// @file config.cpp
/// @brief XDG config loading, atomic `0600`/`O_NOFOLLOW` config persistence,
/// legacy key migration, and `grm config` subcommand handlers.
#include "grm/config.hpp"

#include "grm/app.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/string_utils.hpp"

#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <format>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <system_error>
#include <unistd.h>

namespace grm {

std::optional<fmt::OutputFormat>
parse_output_format(std::string_view str) noexcept {
  if (str == "human") {
    return fmt::OutputFormat::Human;
  }
  if (str == "markdown") {
    return fmt::OutputFormat::Markdown;
  }
  if (str == "json") {
    return fmt::OutputFormat::Json;
  }
  if (str == "jsonl" || str == "ndjson") {
    return fmt::OutputFormat::JsonL;
  }
  if (str == "plain") {
    return fmt::OutputFormat::Plain;
  }
  if (str == "csv") {
    return fmt::OutputFormat::Csv;
  }
  return std::nullopt;
}

std::string_view output_format_name(fmt::OutputFormat fmt) noexcept {
  switch (fmt) {
  case fmt::OutputFormat::Auto:
    return "auto";
  case fmt::OutputFormat::Human:
    return "human";
  case fmt::OutputFormat::Markdown:
    return "markdown";
  case fmt::OutputFormat::Json:
    return "json";
  case fmt::OutputFormat::JsonL:
    return "jsonl";
  case fmt::OutputFormat::Plain:
    return "plain";
  case fmt::OutputFormat::Csv:
    return "csv";
  }
  return "auto";
}

std::optional<fmt::ColorMode> parse_color_mode(std::string_view str) noexcept {
  if (str == "auto") {
    return fmt::ColorMode::Auto;
  }
  if (str == "always") {
    return fmt::ColorMode::Always;
  }
  if (str == "never") {
    return fmt::ColorMode::Never;
  }
  return std::nullopt;
}

std::string_view color_mode_name(fmt::ColorMode mode) noexcept {
  switch (mode) {
  case fmt::ColorMode::Auto:
    return "auto";
  case fmt::ColorMode::Always:
    return "always";
  case fmt::ColorMode::Never:
    return "never";
  }
  return "auto";
}

std::optional<NameFormat> parse_name_format(std::string_view str) noexcept {
  if (str == "fullname" || str == "full_name" || str == "full") {
    return NameFormat::Fullname;
  }
  if (str == "username") {
    return NameFormat::Username;
  }
  return std::nullopt;
}

std::string_view name_format_name(NameFormat nf) noexcept {
  switch (nf) {
  case NameFormat::Username:
    return "username";
  case NameFormat::Fullname:
    return "fullname";
  }
  return "username";
}

namespace {

[[nodiscard]] bool is_valid_format_name(std::string_view str) noexcept {
  return str == "auto" || parse_output_format(str).has_value();
}

[[nodiscard]] bool is_valid_color_name(std::string_view str) noexcept {
  return parse_color_mode(str).has_value();
}

[[nodiscard]] bool is_valid_name_format(std::string_view str) noexcept {
  return parse_name_format(str).has_value();
}

struct StoredConfigFields {
  int32_t api_id{0};
  std::string api_hash;
  std::string profile{"default"};
  std::string db_dir;
  std::string format{"auto"};
  std::string color{"auto"};
  std::string sender_name_format{"username"};
  bool daemon_auto_start{false};
};

[[nodiscard]] std::expected<StoredConfigFields, std::string>
read_stored_config(const std::filesystem::path &path) {
  StoredConfigFields fields;
  std::error_code ec;
  if (!std::filesystem::exists(path, ec) || ec) {
    return fields;
  }

  std::ifstream file(path);
  if (!file) {
    return std::unexpected("Failed to open config file: " + path.string());
  }
  std::ostringstream ss;
  ss << file.rdbuf();
  const std::string content = ss.str();
  if (trim(content).empty()) {
    return fields;
  }

  auto parsed = JsonValue::parse(content);
  if (!parsed) {
    return std::unexpected("Invalid JSON in config file " + path.string() +
                           ": " + parsed.error());
  }

  if (auto id = parsed->get_int("api_id")) {
    fields.api_id = static_cast<int32_t>(*id);
  } else if (auto legacy_id = parsed->get_int("app_id")) {
    fields.api_id = static_cast<int32_t>(*legacy_id);
  }
  if (auto hash = parsed->get_string("api_hash")) {
    fields.api_hash = *hash;
  } else if (auto legacy_hash = parsed->get_string("app_hash")) {
    fields.api_hash = *legacy_hash;
  }
  if (auto prof = parsed->get_string("profile"); prof && !prof->empty()) {
    fields.profile = *prof;
  }
  if (auto db_dir = parsed->get_string("db_dir"); db_dir && !db_dir->empty()) {
    fields.db_dir = *db_dir;
  }
  if (auto fmt_str = parsed->get_string("format");
      fmt_str && !fmt_str->empty()) {
    fields.format = *fmt_str;
  }
  if (auto color_str = parsed->get_string("color");
      color_str && !color_str->empty()) {
    fields.color = *color_str;
  }
  if (auto nf = parsed->get_string("sender_name_format"); nf && !nf->empty()) {
    fields.sender_name_format = *nf;
  } else if (auto nf_legacy = parsed->get_string("name_format");
             nf_legacy && !nf_legacy->empty()) {
    fields.sender_name_format = *nf_legacy;
  }
  if (auto das = parsed->get_bool("daemon_auto_start")) {
    fields.daemon_auto_start = *das;
  }
  return fields;
}

[[nodiscard]] std::string serialize_stored_config(const StoredConfigFields &f) {
  std::ostringstream out;
  out << "{\n";
  if (f.api_id > 0) {
    out << "  \"api_id\": " << f.api_id << ",\n";
  }
  if (!f.api_hash.empty()) {
    out << R"(  "api_hash": ")" << escape_json_string(f.api_hash) << "\",\n";
  }
  out << R"(  "profile": ")" << escape_json_string(f.profile) << "\",\n";
  if (!f.db_dir.empty()) {
    out << R"(  "db_dir": ")" << escape_json_string(f.db_dir) << "\",\n";
  }
  out << R"(  "format": ")" << escape_json_string(f.format) << "\",\n";
  out << R"(  "color": ")" << escape_json_string(f.color) << "\",\n";
  out << R"(  "sender_name_format": ")"
      << escape_json_string(f.sender_name_format) << "\",\n";
  out << "  \"daemon_auto_start\": " << (f.daemon_auto_start ? "true" : "false")
      << "\n";
  out << "}\n";
  return out.str();
}

[[nodiscard]] std::expected<void, std::string>
ensure_owner_only_dir(const std::filesystem::path &dir) {
  if (dir.empty()) {
    return {};
  }
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  if (ec) {
    return std::unexpected("Failed to create config directory: " +
                           ec.message());
  }
  std::filesystem::permissions(dir, std::filesystem::perms::owner_all,
                               std::filesystem::perm_options::replace, ec);
  if (ec) {
    return std::unexpected("Failed to secure config directory permissions: " +
                           ec.message());
  }
  return {};
}

[[nodiscard]] std::expected<void, std::string>
write_all_fd(int fd, std::string_view data, const std::filesystem::path &path) {
  size_t offset = 0;
  while (offset < data.size()) {
    const ssize_t n = ::write(fd, data.data() + offset, data.size() - offset);
    if (n < 0) {
      if (errno == EINTR) {
        continue;
      }
      return std::unexpected(
          std::format("Failed while writing config file '{}': {}",
                      path.string(), std::strerror(errno)));
    }
    offset += static_cast<size_t>(n);
  }
  return {};
}

[[nodiscard]] std::expected<void, std::string>
write_config_file(const std::filesystem::path &path,
                  const StoredConfigFields &fields) {
  if (auto dir_res = ensure_owner_only_dir(path.parent_path()); !dir_res) {
    return std::unexpected(dir_res.error());
  }

  // Open atomically with 0600 and O_NOFOLLOW to avoid TOCTOU exposure or
  // symlink-following overwrites of api_hash credentials.
  const int fd = ::open(path.c_str(),
                        O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC,
                        S_IRUSR | S_IWUSR);
  if (fd < 0) {
    return std::unexpected(std::format("Failed to write config file '{}': {}",
                                       path.string(), std::strerror(errno)));
  }

  struct FdGuard {
    int fd_val{-1};
    explicit FdGuard(int f) noexcept : fd_val(f) {}
    ~FdGuard() {
      if (fd_val >= 0) {
        ::close(fd_val);
      }
    }
    FdGuard(const FdGuard &) = delete;
    FdGuard &operator=(const FdGuard &) = delete;
    FdGuard(FdGuard &&) = delete;
    FdGuard &operator=(FdGuard &&) = delete;
  } guard{fd};

  if (::fchmod(fd, S_IRUSR | S_IWUSR) != 0) {
    return std::unexpected(
        std::format("Failed to secure config permissions '{}': {}",
                    path.string(), std::strerror(errno)));
  }

  const std::string serialized = serialize_stored_config(fields);
  return write_all_fd(fd, serialized, path);
}

[[nodiscard]] std::string mask_secret(std::string_view secret) {
  if (secret.empty()) {
    return "";
  }
  if (secret.size() <= 4) {
    return "****";
  }
  return std::string(secret.substr(0, 2)) + "..." +
         std::string(secret.substr(secret.size() - 2));
}

[[nodiscard]] fmt::RenderOptions
make_config_render_options(const CliOptions &opts) {
  return {
      .format = opts.format,
      .color_mode = opts.color_mode,
      .verbose = false,
      .pretty = opts.pretty,
      .fields = opts.fields,
  };
}

struct XdgPaths {
  std::filesystem::path config_dir;
  std::filesystem::path share_dir;
};

[[nodiscard]] std::expected<XdgPaths, std::string> resolve_xdg_paths() {
  const char *home = std::getenv("HOME");
  if (home == nullptr || home[0] == '\0') {
    return std::unexpected("HOME environment variable not set");
  }
  const std::filesystem::path home_path(home);
  const char *xdg_config = std::getenv("XDG_CONFIG_HOME");
  const char *xdg_data = std::getenv("XDG_DATA_HOME");
  return XdgPaths{
      .config_dir = (xdg_config != nullptr && xdg_config[0] != '\0')
                        ? std::filesystem::path(xdg_config) / "grm"
                        : home_path / ".config" / "grm",
      .share_dir = (xdg_data != nullptr && xdg_data[0] != '\0')
                       ? std::filesystem::path(xdg_data) / "grm"
                       : home_path / ".local" / "share" / "grm",
  };
}

[[nodiscard]] std::expected<void, std::string>
parse_config_file(Config &cfg, std::filesystem::path &configured_db_dir,
                  bool read_only) {
  std::error_code ec;
  if (!std::filesystem::exists(cfg.config_path, ec) || ec) {
    return {};
  }
  if (!read_only) {
    std::filesystem::permissions(cfg.config_path,
                                 std::filesystem::perms::owner_read |
                                     std::filesystem::perms::owner_write,
                                 std::filesystem::perm_options::replace, ec);
  }
  std::ifstream file(cfg.config_path);
  if (!file) {
    return std::unexpected("Failed to open config file: " +
                           cfg.config_path.string());
  }
  std::ostringstream ss;
  ss << file.rdbuf();
  auto parsed = JsonValue::parse(ss.str());
  if (!parsed) {
    return std::unexpected("Invalid JSON in config file " +
                           cfg.config_path.string() + ": " + parsed.error());
  }
  if (auto id = parsed->get_int("api_id")) {
    cfg.api_id = static_cast<int32_t>(*id);
  } else if (auto legacy_id = parsed->get_int("app_id")) {
    cfg.api_id = static_cast<int32_t>(*legacy_id);
  }
  if (auto hash = parsed->get_string("api_hash")) {
    cfg.api_hash = *hash;
  } else if (auto legacy_hash = parsed->get_string("app_hash")) {
    cfg.api_hash = *legacy_hash;
  }
  if (auto fmt_str = parsed->get_string("format")) {
    cfg.default_format =
        parse_output_format(*fmt_str).value_or(fmt::OutputFormat::Auto);
  }
  if (auto color_str = parsed->get_string("color")) {
    cfg.default_color_mode =
        parse_color_mode(*color_str).value_or(fmt::ColorMode::Auto);
  }
  if (auto name_fmt_str = parsed->get_string("sender_name_format")) {
    cfg.default_name_format =
        parse_name_format(*name_fmt_str).value_or(NameFormat::Username);
  } else if (auto legacy_name_fmt = parsed->get_string("name_format")) {
    cfg.default_name_format =
        parse_name_format(*legacy_name_fmt).value_or(NameFormat::Username);
  }
  if (auto prof_str = parsed->get_string("profile");
      prof_str && !prof_str->empty()) {
    if (auto valid = Config::validate_profile_name(*prof_str); !valid) {
      return std::unexpected(valid.error());
    }
    cfg.profile = *prof_str;
  }
  if (auto db_str = parsed->get_string("db_dir"); db_str && !db_str->empty()) {
    configured_db_dir = *db_str;
  }
  if (auto das = parsed->get_bool("daemon_auto_start")) {
    cfg.daemon_auto_start = *das;
  }
  return {};
}

[[nodiscard]] std::expected<void, std::string>
apply_env_overrides(Config &cfg, bool &profile_overridden) {
  if (const char *env_fmt = std::getenv("GRM_FORMAT");
      env_fmt != nullptr && env_fmt[0] != '\0') {
    cfg.default_format =
        parse_output_format(env_fmt).value_or(fmt::OutputFormat::Auto);
  }
  if (const char *env_color = std::getenv("GRM_COLOR");
      env_color != nullptr && env_color[0] != '\0') {
    cfg.default_color_mode =
        parse_color_mode(env_color).value_or(fmt::ColorMode::Auto);
  }
  if (const char *env_name = std::getenv("GRM_SENDER_NAME_FORMAT");
      env_name != nullptr && env_name[0] != '\0') {
    cfg.default_name_format =
        parse_name_format(env_name).value_or(NameFormat::Username);
  } else if (const char *env_name2 = std::getenv("GRM_NAME_FORMAT");
             env_name2 != nullptr && env_name2[0] != '\0') {
    cfg.default_name_format =
        parse_name_format(env_name2).value_or(NameFormat::Username);
  }
  if (const char *env_id = std::getenv("GRM_API_ID");
      env_id != nullptr && env_id[0] != '\0') {
    if (auto parsed_id = parse_int32(env_id)) {
      cfg.api_id = *parsed_id;
    }
  } else if (const char *env_id2 = std::getenv("TELEGRAM_API_ID");
             env_id2 != nullptr && env_id2[0] != '\0') {
    if (auto parsed_id = parse_int32(env_id2)) {
      cfg.api_id = *parsed_id;
    }
  }
  if (const char *env_hash = std::getenv("GRM_API_HASH");
      env_hash != nullptr && env_hash[0] != '\0') {
    cfg.api_hash = env_hash;
  } else if (const char *env_hash2 = std::getenv("TELEGRAM_API_HASH");
             env_hash2 != nullptr && env_hash2[0] != '\0') {
    cfg.api_hash = env_hash2;
  }
  if (const char *env_prof = std::getenv("GRM_PROFILE");
      env_prof != nullptr && env_prof[0] != '\0') {
    if (auto valid = Config::validate_profile_name(env_prof); !valid) {
      return std::unexpected(valid.error());
    }
    cfg.profile = env_prof;
    profile_overridden = true;
  }
  return {};
}

void ensure_runtime_dirs(const Config &cfg) {
  std::error_code ec;
  std::filesystem::create_directories(cfg.config_dir, ec);
  std::filesystem::permissions(cfg.config_dir,
                               std::filesystem::perms::owner_all,
                               std::filesystem::perm_options::replace, ec);
  std::filesystem::create_directories(cfg.db_dir, ec);
  std::filesystem::permissions(cfg.db_dir, std::filesystem::perms::owner_all,
                               std::filesystem::perm_options::replace, ec);
}

[[nodiscard]] std::expected<std::string, std::string>
require_flag_value(const std::vector<std::string> &args, size_t &i,
                   std::string_view flag) {
  if (i + 1 >= args.size()) {
    return std::unexpected(std::format("{} requires a value", flag));
  }
  return args[++i];
}

[[nodiscard]] std::expected<bool, std::string>
parse_config_init_args(const std::vector<std::string> &args,
                       StoredConfigFields &fields) {
  bool force = false;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "--force") {
      force = true;
    } else if (arg == "--api-id") {
      auto val = require_flag_value(args, i, arg);
      if (!val) {
        return std::unexpected(val.error());
      }
      auto parsed_id = parse_int32(*val);
      if (!parsed_id || *parsed_id <= 0) {
        return std::unexpected("Invalid --api-id: must be a positive integer");
      }
      fields.api_id = *parsed_id;
    } else if (arg == "--api-hash") {
      auto val = require_flag_value(args, i, arg);
      if (!val) {
        return std::unexpected(val.error());
      }
      fields.api_hash = *val;
    } else if (arg == "--profile") {
      auto val = require_flag_value(args, i, arg);
      if (!val) {
        return std::unexpected(val.error());
      }
      if (auto v = Config::validate_profile_name(*val); !v) {
        return std::unexpected(v.error());
      }
      fields.profile = *val;
    } else if (arg == "--format") {
      auto val = require_flag_value(args, i, arg);
      if (!val) {
        return std::unexpected(val.error());
      }
      if (!is_valid_format_name(*val)) {
        return std::unexpected("Invalid format: " + *val);
      }
      fields.format = *val;
    } else if (arg == "--color") {
      auto val = require_flag_value(args, i, arg);
      if (!val) {
        return std::unexpected(val.error());
      }
      if (!is_valid_color_name(*val)) {
        return std::unexpected("Invalid color mode: " + *val);
      }
      fields.color = *val;
    } else if (arg == "--sender-name-format") {
      auto val = require_flag_value(args, i, arg);
      if (!val) {
        return std::unexpected(val.error());
      }
      if (!is_valid_name_format(*val)) {
        return std::unexpected("Invalid sender name format: " + *val);
      }
      fields.sender_name_format = *val;
    } else {
      return std::unexpected("Unknown option for config init: " + arg);
    }
  }
  return force;
}

struct ResolvedConfigValue {
  std::string value;
  bool is_raw_json{false};
};

[[nodiscard]] std::expected<ResolvedConfigValue, std::string>
resolve_config_key_value(const Config &cfg, const StoredConfigFields &stored,
                         const std::filesystem::path &db_dir,
                         std::string_view key) {
  const int32_t eff_api_id = cfg.api_id > 0 ? cfg.api_id : stored.api_id;
  const std::string &eff_api_hash =
      !cfg.api_hash.empty() ? cfg.api_hash : stored.api_hash;

  if (key == "api_id") {
    return ResolvedConfigValue{std::to_string(eff_api_id), true};
  }
  if (key == "api_hash") {
    return ResolvedConfigValue{eff_api_hash, false};
  }
  if (key == "profile") {
    return ResolvedConfigValue{cfg.profile, false};
  }
  if (key == "db_dir") {
    return ResolvedConfigValue{db_dir.string(), false};
  }
  if (key == "config_path") {
    return ResolvedConfigValue{cfg.config_path.string(), false};
  }
  if (key == "format") {
    return ResolvedConfigValue{
        std::string(output_format_name(cfg.default_format)),
        false,
    };
  }
  if (key == "color") {
    return ResolvedConfigValue{
        std::string(color_mode_name(cfg.default_color_mode)),
        false,
    };
  }
  if (key == "sender_name_format" || key == "name_format") {
    return ResolvedConfigValue{
        std::string(name_format_name(cfg.default_name_format)),
        false,
    };
  }
  if (key == "daemon_auto_start") {
    return ResolvedConfigValue{cfg.daemon_auto_start ? "true" : "false", true};
  }
  return std::unexpected("Unknown config key: " + std::string(key));
}

struct ConfigKvPair {
  std::string_view key;
  std::string_view value;
};

[[nodiscard]] std::expected<std::string, std::string>
apply_config_set_kv(StoredConfigFields &fields, const ConfigKvPair &kv) {
  const std::string_view key = kv.key;
  const std::string_view value = kv.value;
  if (key == "api_id") {
    auto parsed_id = parse_int32(value);
    if (!parsed_id || *parsed_id <= 0) {
      return std::unexpected("Invalid api_id: must be a positive integer");
    }
    fields.api_id = *parsed_id;
    return std::string(value);
  }
  if (key == "api_hash") {
    if (value.empty()) {
      return std::unexpected("api_hash cannot be empty");
    }
    fields.api_hash = value;
    return mask_secret(value);
  }
  if (key == "profile") {
    if (auto v = Config::validate_profile_name(value); !v) {
      return std::unexpected(v.error());
    }
    fields.profile = value;
    return std::string(value);
  }
  if (key == "db_dir") {
    if (value.empty()) {
      return std::unexpected("db_dir cannot be empty");
    }
    fields.db_dir = value;
    return std::string(value);
  }
  if (key == "format") {
    if (!is_valid_format_name(value)) {
      return std::unexpected("Invalid format: " + std::string(value));
    }
    fields.format = value;
    return std::string(value);
  }
  if (key == "color") {
    if (!is_valid_color_name(value)) {
      return std::unexpected("Invalid color mode: " + std::string(value));
    }
    fields.color = value;
    return std::string(value);
  }
  if (key == "sender_name_format" || key == "name_format") {
    if (!is_valid_name_format(value)) {
      return std::unexpected("Invalid sender_name_format: " +
                             std::string(value));
    }
    fields.sender_name_format = value;
    return std::string(value);
  }
  if (key == "daemon_auto_start") {
    const std::string lower = str::to_lower_ascii(value);
    if (lower == "true" || lower == "1") {
      fields.daemon_auto_start = true;
      return "true";
    }
    if (lower == "false" || lower == "0") {
      fields.daemon_auto_start = false;
      return "false";
    }
    return std::unexpected("Invalid daemon_auto_start: expected true or false");
  }
  return std::unexpected("Unknown config key: " + std::string(key));
}

} // namespace

std::expected<void, std::string>
Config::validate_profile_name(std::string_view profile_name) {
  if (profile_name.empty()) {
    return std::unexpected("Profile name cannot be empty");
  }
  if (profile_name.size() > 64) {
    return std::unexpected("Profile name exceeds maximum length (64)");
  }
  if (profile_name == "." || profile_name == ".." ||
      profile_name.front() == '.') {
    return std::unexpected("Invalid profile name '" +
                           std::string(profile_name) +
                           "': cannot start with '.'");
  }
  for (const char raw_ch : profile_name) {
    const auto ch = static_cast<unsigned char>(raw_ch);
    const bool ok =
        (std::isalnum(ch) != 0) || ch == '-' || ch == '_' || ch == '.';
    if (!ok) {
      return std::unexpected("Invalid profile name '" +
                             std::string(profile_name) +
                             "': allowed characters are [A-Za-z0-9._-]");
    }
  }
  return {};
}

std::expected<Config, std::string>
Config::load(const std::filesystem::path &custom_path,
             std::string_view profile_override, bool read_only) {
  auto xdg_res = resolve_xdg_paths();
  if (!xdg_res) {
    return std::unexpected(xdg_res.error());
  }

  Config cfg;
  cfg.config_dir = xdg_res->config_dir;
  cfg.config_path =
      custom_path.empty() ? (xdg_res->config_dir / "config.json") : custom_path;

  std::error_code ec;
  if (!custom_path.empty() &&
      (!std::filesystem::exists(custom_path, ec) || ec)) {
    return std::unexpected("Config file not found: " + custom_path.string());
  }

  std::filesystem::path configured_db_dir;
  if (auto file_res = parse_config_file(cfg, configured_db_dir, read_only);
      !file_res) {
    return std::unexpected(file_res.error());
  }

  bool profile_overridden = false;
  if (auto env_res = apply_env_overrides(cfg, profile_overridden); !env_res) {
    return std::unexpected(env_res.error());
  }

  if (!profile_override.empty()) {
    if (auto valid = validate_profile_name(profile_override); !valid) {
      return std::unexpected(valid.error());
    }
    cfg.profile = std::string(profile_override);
    profile_overridden = true;
  }

  if (!profile_overridden && !configured_db_dir.empty()) {
    cfg.db_dir = std::move(configured_db_dir);
  } else {
    cfg.db_dir = xdg_res->share_dir / "profiles" / cfg.profile;
  }

  if (!read_only) {
    ensure_runtime_dirs(cfg);
  }

  return cfg;
}

std::expected<int, std::string> App::cmd_config_path() const {
  const auto out_fmt = fmt::resolve_format(options_.format);
  std::error_code ec;
  const bool exists = std::filesystem::exists(config_.config_path, ec) && !ec;
  if (out_fmt == fmt::OutputFormat::Json ||
      out_fmt == fmt::OutputFormat::JsonL) {
    fmt::MutationResult res;
    res.status = "success";
    res.action = "config.path";
    res.message = config_.config_path.string();
    res.details = {
        {"profile", config_.profile, false},
        {"config_path", config_.config_path.string(), false},
        {"config_dir", config_.config_dir.string(), false},
        {"db_dir", effective_db_dir().string(), false},
        {"exists", exists ? "true" : "false", true},
    };
    fmt::Formatter::print_mutation_result(res,
                                          make_config_render_options(options_));
  } else {
    std::cout << config_.config_path.string() << '\n';
  }
  return 0;
}

std::expected<int, std::string>
App::cmd_config_init(const std::vector<std::string> &args) {
  StoredConfigFields fields;
  fields.api_id = config_.api_id;
  fields.api_hash = config_.api_hash;
  fields.profile = config_.profile;
  fields.format = std::string(output_format_name(config_.default_format));
  fields.color = std::string(color_mode_name(config_.default_color_mode));
  fields.sender_name_format =
      std::string(name_format_name(config_.default_name_format));
  fields.daemon_auto_start = config_.daemon_auto_start;

  auto force_res = parse_config_init_args(args, fields);
  if (!force_res) {
    return fail(ExitCode::Usage, force_res.error());
  }

  std::error_code ec;
  const bool exists = std::filesystem::exists(config_.config_path, ec) && !ec;
  if (exists && !*force_res) {
    return fail(ExitCode::Error,
                "Config file already exists: " + config_.config_path.string() +
                    " (use --force to overwrite)");
  }

  if (!options_.dry_run) {
    if (auto wr = write_config_file(config_.config_path, fields); !wr) {
      return fail(ExitCode::Error, wr.error());
    }
  }

  fmt::MutationResult res;
  res.status = options_.dry_run ? "dry_run" : "success";
  res.action = "config.init";
  res.dry_run = options_.dry_run;
  res.message =
      options_.dry_run
          ? ("Would initialize config at " + config_.config_path.string())
          : ("Initialized config at " + config_.config_path.string());
  res.details = {
      {"config_path", config_.config_path.string(), false},
      {"profile", fields.profile, false},
      {"format", fields.format, false},
      {"color", fields.color, false},
      {"sender_name_format", fields.sender_name_format, false},
  };
  fmt::Formatter::print_mutation_result(res,
                                        make_config_render_options(options_));
  return 0;
}

std::expected<int, std::string>
App::cmd_config_get(const std::vector<std::string> &args) {
  if (args.size() > 1) {
    return fail(ExitCode::Usage, "Usage: grm config get [key]");
  }
  auto stored_res = read_stored_config(config_.config_path);
  if (!stored_res) {
    return fail(ExitCode::Error, stored_res.error());
  }

  const auto ropts = make_config_render_options(options_);
  if (args.empty()) {
    const int32_t eff_api_id =
        config_.api_id > 0 ? config_.api_id : stored_res->api_id;
    const std::string eff_api_hash =
        !config_.api_hash.empty() ? config_.api_hash : stored_res->api_hash;
    fmt::MutationResult res;
    res.status = "success";
    res.action = "config.get";
    res.message = "Active configuration";
    res.details = {
        {"profile", config_.profile, false},
        {"config_path", config_.config_path.string(), false},
        {"db_dir", effective_db_dir().string(), false},
        {"api_id", std::to_string(eff_api_id), eff_api_id >= 0},
        {"api_hash", mask_secret(eff_api_hash), false},
        {
            "format",
            std::string(output_format_name(config_.default_format)),
            false,
        },
        {
            "color",
            std::string(color_mode_name(config_.default_color_mode)),
            false,
        },
        {
            "sender_name_format",
            std::string(name_format_name(config_.default_name_format)),
            false,
        },
        {
            "daemon_auto_start",
            config_.daemon_auto_start ? "true" : "false",
            true,
        },
    };
    fmt::Formatter::print_mutation_result(res, ropts);
    return 0;
  }

  const std::string &key = args[0];
  auto resolved =
      resolve_config_key_value(config_, *stored_res, effective_db_dir(), key);
  if (!resolved) {
    return fail(ExitCode::Usage, resolved.error());
  }

  const auto out_fmt = fmt::resolve_format(options_.format);
  if (out_fmt == fmt::OutputFormat::Json ||
      out_fmt == fmt::OutputFormat::JsonL) {
    fmt::MutationResult res;
    res.status = "success";
    res.action = "config.get";
    res.message = key;
    res.details = {
        {"key", key, false},
        {"value", resolved->value, resolved->is_raw_json},
    };
    fmt::Formatter::print_mutation_result(res, ropts);
  } else {
    std::cout << resolved->value << '\n';
  }
  return 0;
}

std::expected<int, std::string>
App::cmd_config_set(const std::vector<std::string> &args) {
  if (args.size() != 2) {
    return fail(ExitCode::Usage, "Usage: grm config set <key> <value>");
  }
  const std::string &key = args[0];
  const std::string &value = args[1];

  auto stored_res = read_stored_config(config_.config_path);
  if (!stored_res) {
    return fail(ExitCode::Error, stored_res.error());
  }
  StoredConfigFields fields = *stored_res;
  auto display_val = apply_config_set_kv(fields, {key, value});
  if (!display_val) {
    return fail(ExitCode::Usage, display_val.error());
  }

  if (!options_.dry_run) {
    if (auto wr = write_config_file(config_.config_path, fields); !wr) {
      return fail(ExitCode::Error, wr.error());
    }
  }

  fmt::MutationResult res;
  res.status = options_.dry_run ? "dry_run" : "success";
  res.action = "config.set";
  res.dry_run = options_.dry_run;
  res.message = (options_.dry_run ? "Would set " : "Set ") + key;
  res.details = {
      {"config_path", config_.config_path.string(), false},
      {"key", key, false},
      {"value", *display_val, key == "daemon_auto_start"},
  };
  fmt::Formatter::print_mutation_result(res,
                                        make_config_render_options(options_));
  return 0;
}

std::expected<int, std::string>
App::cmd_config(const std::vector<std::string> &args) {
  if (args.empty() || is_help_requested(args)) {
    print_config_help(options_.format);
    return 0;
  }

  const std::string &sub = args[0];
  std::vector<std::string> sub_args(args.begin() + 1, args.end());

  if (sub == "path") {
    return cmd_config_path();
  }
  if (sub == "init") {
    return cmd_config_init(sub_args);
  }
  if (sub == "get") {
    return cmd_config_get(sub_args);
  }
  if (sub == "set") {
    return cmd_config_set(sub_args);
  }

  return fail(ExitCode::Usage, "Unknown config subcommand '" + sub +
                                   "'. Expected: init, path, get, or set");
}

} // namespace grm
