#include "grm/config.hpp"

#include "grm/app.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/string_utils.hpp"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>

namespace grm {

namespace {

[[nodiscard]] fmt::OutputFormat parse_format_str(std::string_view str) {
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
  return fmt::OutputFormat::Auto;
}

[[nodiscard]] std::string_view format_to_str(fmt::OutputFormat fmt) {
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

[[nodiscard]] fmt::ColorMode parse_color_str(std::string_view str) {
  if (str == "always") {
    return fmt::ColorMode::Always;
  }
  if (str == "never") {
    return fmt::ColorMode::Never;
  }
  return fmt::ColorMode::Auto;
}

[[nodiscard]] std::string_view color_to_str(fmt::ColorMode mode) {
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

[[nodiscard]] NameFormat parse_name_format_str(std::string_view str) {
  if (str == "fullname" || str == "full_name" || str == "full") {
    return NameFormat::Fullname;
  }
  return NameFormat::Username;
}

[[nodiscard]] std::string_view name_format_to_str(NameFormat nf) {
  switch (nf) {
  case NameFormat::Username:
    return "username";
  case NameFormat::Fullname:
    return "fullname";
  }
  return "username";
}

[[nodiscard]] bool is_valid_format_name(std::string_view str) {
  return str == "auto" || str == "human" || str == "markdown" ||
         str == "json" || str == "jsonl" || str == "ndjson" || str == "plain" ||
         str == "csv";
}

[[nodiscard]] bool is_valid_color_name(std::string_view str) {
  return str == "auto" || str == "always" || str == "never";
}

[[nodiscard]] bool is_valid_name_format(std::string_view str) {
  return str == "username" || str == "fullname" || str == "full_name" ||
         str == "full";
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
  }
  if (auto hash = parsed->get_string("api_hash")) {
    fields.api_hash = *hash;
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
write_config_file(const std::filesystem::path &path,
                  const StoredConfigFields &fields) {
  std::error_code ec;
  if (!path.parent_path().empty()) {
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) {
      return std::unexpected("Failed to create config directory: " +
                             ec.message());
    }
    std::filesystem::permissions(path.parent_path(),
                                 std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace, ec);
  }

  std::ofstream out(path, std::ios::trunc);
  if (!out) {
    return std::unexpected("Failed to write config file: " + path.string());
  }
  out << serialize_stored_config(fields);
  out.close();
  if (!out) {
    return std::unexpected("Failed while writing config file: " +
                           path.string());
  }

  std::filesystem::permissions(path,
                               std::filesystem::perms::owner_read |
                                   std::filesystem::perms::owner_write,
                               std::filesystem::perm_options::replace, ec);
  if (ec) {
    return std::unexpected("Failed to secure config permissions: " +
                           ec.message());
  }
  return {};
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
    cfg.default_format = parse_format_str(*fmt_str);
  }
  if (auto color_str = parsed->get_string("color")) {
    cfg.default_color_mode = parse_color_str(*color_str);
  }
  if (auto name_fmt_str = parsed->get_string("sender_name_format")) {
    cfg.default_name_format = parse_name_format_str(*name_fmt_str);
  } else if (auto legacy_name_fmt = parsed->get_string("name_format")) {
    cfg.default_name_format = parse_name_format_str(*legacy_name_fmt);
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
    cfg.default_format = parse_format_str(env_fmt);
  }
  if (const char *env_color = std::getenv("GRM_COLOR");
      env_color != nullptr && env_color[0] != '\0') {
    cfg.default_color_mode = parse_color_str(env_color);
  }
  if (const char *env_name = std::getenv("GRM_SENDER_NAME_FORMAT");
      env_name != nullptr && env_name[0] != '\0') {
    cfg.default_name_format = parse_name_format_str(env_name);
  } else if (const char *env_name2 = std::getenv("GRM_NAME_FORMAT");
             env_name2 != nullptr && env_name2[0] != '\0') {
    cfg.default_name_format = parse_name_format_str(env_name2);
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
  for (const unsigned char ch : profile_name) {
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
  fields.format = std::string(format_to_str(config_.default_format));
  fields.color = std::string(color_to_str(config_.default_color_mode));
  fields.sender_name_format =
      std::string(name_format_to_str(config_.default_name_format));
  fields.daemon_auto_start = config_.daemon_auto_start;
  bool force = false;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "--force") {
      force = true;
    } else if (arg == "--api-id") {
      if (i + 1 >= args.size()) {
        return fail(ExitCode::Usage, "--api-id requires a value");
      }
      auto parsed_id = parse_int32(args[++i]);
      if (!parsed_id || *parsed_id <= 0) {
        return fail(ExitCode::Usage,
                    "Invalid --api-id: must be a positive integer");
      }
      fields.api_id = *parsed_id;
    } else if (arg == "--api-hash") {
      if (i + 1 >= args.size()) {
        return fail(ExitCode::Usage, "--api-hash requires a value");
      }
      fields.api_hash = args[++i];
    } else if (arg == "--profile") {
      if (i + 1 >= args.size()) {
        return fail(ExitCode::Usage, "--profile requires a value");
      }
      const std::string &prof = args[++i];
      if (auto v = Config::validate_profile_name(prof); !v) {
        return fail(ExitCode::Usage, v.error());
      }
      fields.profile = prof;
    } else if (arg == "--format") {
      if (i + 1 >= args.size()) {
        return fail(ExitCode::Usage, "--format requires a value");
      }
      const std::string &fval = args[++i];
      if (!is_valid_format_name(fval)) {
        return fail(ExitCode::Usage, "Invalid format: " + fval);
      }
      fields.format = fval;
    } else if (arg == "--color") {
      if (i + 1 >= args.size()) {
        return fail(ExitCode::Usage, "--color requires a value");
      }
      const std::string &cval = args[++i];
      if (!is_valid_color_name(cval)) {
        return fail(ExitCode::Usage, "Invalid color mode: " + cval);
      }
      fields.color = cval;
    } else if (arg == "--sender-name-format") {
      if (i + 1 >= args.size()) {
        return fail(ExitCode::Usage, "--sender-name-format requires a value");
      }
      const std::string &nval = args[++i];
      if (!is_valid_name_format(nval)) {
        return fail(ExitCode::Usage, "Invalid sender name format: " + nval);
      }
      fields.sender_name_format = nval;
    } else {
      return fail(ExitCode::Usage, "Unknown option for config init: " + arg);
    }
  }

  std::error_code ec;
  const bool exists = std::filesystem::exists(config_.config_path, ec) && !ec;
  if (exists && !force) {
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

  const int32_t eff_api_id =
      config_.api_id > 0 ? config_.api_id : stored_res->api_id;
  const std::string eff_api_hash =
      !config_.api_hash.empty() ? config_.api_hash : stored_res->api_hash;
  const std::string eff_format =
      std::string(format_to_str(config_.default_format));
  const std::string eff_color =
      std::string(color_to_str(config_.default_color_mode));
  const std::string eff_nf =
      std::string(name_format_to_str(config_.default_name_format));
  const auto ropts = make_config_render_options(options_);

  if (args.empty()) {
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
        {"format", eff_format, false},
        {"color", eff_color, false},
        {"sender_name_format", eff_nf, false},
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
  std::string val;
  bool is_raw_json = false;
  if (key == "api_id") {
    val = std::to_string(eff_api_id);
    is_raw_json = true;
  } else if (key == "api_hash") {
    val = eff_api_hash;
  } else if (key == "profile") {
    val = config_.profile;
  } else if (key == "db_dir") {
    val = effective_db_dir().string();
  } else if (key == "config_path") {
    val = config_.config_path.string();
  } else if (key == "format") {
    val = eff_format;
  } else if (key == "color") {
    val = eff_color;
  } else if (key == "sender_name_format" || key == "name_format") {
    val = eff_nf;
  } else if (key == "daemon_auto_start") {
    val = config_.daemon_auto_start ? "true" : "false";
    is_raw_json = true;
  } else {
    return fail(ExitCode::Usage, "Unknown config key: " + key);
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
        {"value", val, is_raw_json},
    };
    fmt::Formatter::print_mutation_result(res, ropts);
  } else {
    std::cout << val << '\n';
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

  if (key == "api_id") {
    auto parsed_id = parse_int32(value);
    if (!parsed_id || *parsed_id <= 0) {
      return fail(ExitCode::Usage,
                  "Invalid api_id: must be a positive integer");
    }
    fields.api_id = *parsed_id;
  } else if (key == "api_hash") {
    if (value.empty()) {
      return fail(ExitCode::Usage, "api_hash cannot be empty");
    }
    fields.api_hash = value;
  } else if (key == "profile") {
    if (auto v = Config::validate_profile_name(value); !v) {
      return fail(ExitCode::Usage, v.error());
    }
    fields.profile = value;
  } else if (key == "db_dir") {
    if (value.empty()) {
      return fail(ExitCode::Usage, "db_dir cannot be empty");
    }
    fields.db_dir = value;
  } else if (key == "format") {
    if (!is_valid_format_name(value)) {
      return fail(ExitCode::Usage, "Invalid format: " + value);
    }
    fields.format = value;
  } else if (key == "color") {
    if (!is_valid_color_name(value)) {
      return fail(ExitCode::Usage, "Invalid color mode: " + value);
    }
    fields.color = value;
  } else if (key == "sender_name_format" || key == "name_format") {
    if (!is_valid_name_format(value)) {
      return fail(ExitCode::Usage, "Invalid sender_name_format: " + value);
    }
    fields.sender_name_format = value;
  } else if (key == "daemon_auto_start") {
    const std::string lower = str::to_lower_ascii(value);
    if (lower == "true" || lower == "1") {
      fields.daemon_auto_start = true;
    } else if (lower == "false" || lower == "0") {
      fields.daemon_auto_start = false;
    } else {
      return fail(ExitCode::Usage,
                  "Invalid daemon_auto_start: expected true or false");
    }
  } else {
    return fail(ExitCode::Usage, "Unknown config key: " + key);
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
  std::string display_val = value;
  if (key == "api_hash") {
    display_val = mask_secret(value);
  } else if (key == "daemon_auto_start") {
    display_val = fields.daemon_auto_start ? "true" : "false";
  }
  res.details = {
      {"config_path", config_.config_path.string(), false},
      {"key", key, false},
      {"value", display_val, key == "daemon_auto_start"},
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
