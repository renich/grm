#include "grm/app.hpp"
#include "grm/config.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

static void test_assert(bool cond, const char *msg, int line) {
  if (!cond) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << "\n";
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

void test_config_missing_custom_file() {
  const auto temp_dir =
      std::filesystem::temp_directory_path() / "grm_test_missing";
  std::filesystem::create_directories(temp_dir);
  const auto non_existent = temp_dir / "non_existent_config.json";
  std::filesystem::remove(non_existent);

  auto cfg = grm::Config::load(non_existent);
  TEST_ASSERT(!cfg.has_value());
  TEST_ASSERT(cfg.error().contains("not found"));

  std::filesystem::remove_all(temp_dir);
  std::cout << "[PASS] test_config_missing_custom_file\n";
}

void test_config_invalid_json() {
  const auto temp_dir =
      std::filesystem::temp_directory_path() / "grm_test_bad_json";
  std::filesystem::create_directories(temp_dir);
  const auto bad_path = temp_dir / "bad.json";
  {
    std::ofstream out(bad_path);
    out << "{not valid json";
  }

  auto cfg = grm::Config::load(bad_path);
  TEST_ASSERT(!cfg.has_value());
  TEST_ASSERT(cfg.error().contains("Invalid JSON"));

  std::filesystem::remove_all(temp_dir);
  std::cout << "[PASS] test_config_invalid_json\n";
}

void test_config_empty_xdg() {
  const auto temp_dir =
      std::filesystem::temp_directory_path() / "grm_test_empty_xdg";
  std::filesystem::remove_all(temp_dir);
  std::filesystem::create_directories(temp_dir);

  const char *orig_home = std::getenv("HOME");
  const char *orig_xdg_cfg = std::getenv("XDG_CONFIG_HOME");
  const char *orig_xdg_data = std::getenv("XDG_DATA_HOME");
  const std::string saved_home = orig_home ? orig_home : "";
  const std::string saved_xdg_cfg = orig_xdg_cfg ? orig_xdg_cfg : "";
  const std::string saved_xdg_data = orig_xdg_data ? orig_xdg_data : "";

  setenv("HOME", temp_dir.c_str(), 1);
  setenv("XDG_CONFIG_HOME", "", 1);
  setenv("XDG_DATA_HOME", "", 1);

  auto cfg = grm::Config::load({});
  TEST_ASSERT(cfg.has_value());
  TEST_ASSERT(cfg->config_dir == temp_dir / ".config" / "grm");
  TEST_ASSERT(cfg->default_format == grm::fmt::OutputFormat::Auto);
  TEST_ASSERT(cfg->default_color_mode == grm::fmt::ColorMode::Auto);
  TEST_ASSERT(cfg->default_name_format == grm::NameFormat::Username);

  if (orig_home)
    setenv("HOME", saved_home.c_str(), 1);
  else
    unsetenv("HOME");
  if (orig_xdg_cfg)
    setenv("XDG_CONFIG_HOME", saved_xdg_cfg.c_str(), 1);
  else
    unsetenv("XDG_CONFIG_HOME");
  if (orig_xdg_data)
    setenv("XDG_DATA_HOME", saved_xdg_data.c_str(), 1);
  else
    unsetenv("XDG_DATA_HOME");

  std::filesystem::remove_all(temp_dir);
  std::cout << "[PASS] test_config_empty_xdg\n";
}

void test_config_custom_file() {
  const auto temp_dir =
      std::filesystem::temp_directory_path() / "grm_test_custom";
  std::filesystem::create_directories(temp_dir);
  const auto cfg_path = temp_dir / "test_config.json";

  {
    std::ofstream out(cfg_path);
    out << R"({
      "api_id": 1234567,
      "api_hash": "testhashabcdef",
      "format": "json",
      "color": "never",
      "sender_name_format": "fullname"
    })";
  }

  auto cfg = grm::Config::load(cfg_path);
  TEST_ASSERT(cfg.has_value());
  TEST_ASSERT(cfg->api_id == 1234567);
  TEST_ASSERT(cfg->api_hash == "testhashabcdef");
  TEST_ASSERT(cfg->default_format == grm::fmt::OutputFormat::Json);
  TEST_ASSERT(cfg->default_color_mode == grm::fmt::ColorMode::Never);
  TEST_ASSERT(cfg->default_name_format == grm::NameFormat::Fullname);

  std::filesystem::remove_all(temp_dir);
  std::cout << "[PASS] test_config_custom_file\n";
}

void test_config_env_overrides() {
  setenv("GRM_API_ID", "987654", 1);
  setenv("GRM_API_HASH", "envhash999", 1);
  setenv("GRM_FORMAT", "markdown", 1);
  setenv("GRM_COLOR", "always", 1);
  setenv("GRM_SENDER_NAME_FORMAT", "fullname", 1);

  const auto temp_dir = std::filesystem::temp_directory_path() / "grm_test_env";
  std::filesystem::create_directories(temp_dir);
  const auto empty_path = temp_dir / "empty.json";
  {
    std::ofstream out(empty_path);
    out << "{}";
  }

  auto cfg = grm::Config::load(empty_path);
  TEST_ASSERT(cfg.has_value());
  TEST_ASSERT(cfg->api_id == 987654);
  TEST_ASSERT(cfg->api_hash == "envhash999");
  TEST_ASSERT(cfg->default_format == grm::fmt::OutputFormat::Markdown);
  TEST_ASSERT(cfg->default_color_mode == grm::fmt::ColorMode::Always);
  TEST_ASSERT(cfg->default_name_format == grm::NameFormat::Fullname);

  unsetenv("GRM_API_ID");
  unsetenv("GRM_API_HASH");
  unsetenv("GRM_FORMAT");
  unsetenv("GRM_COLOR");
  unsetenv("GRM_SENDER_NAME_FORMAT");

  std::filesystem::remove_all(temp_dir);
  std::cout << "[PASS] test_config_env_overrides\n";
}

void test_config_profiles_and_validation() {
  TEST_ASSERT(grm::Config::validate_profile_name("default").has_value());
  TEST_ASSERT(grm::Config::validate_profile_name("work-1_prod").has_value());
  TEST_ASSERT(!grm::Config::validate_profile_name("").has_value());
  TEST_ASSERT(!grm::Config::validate_profile_name(".").has_value());
  TEST_ASSERT(!grm::Config::validate_profile_name("..").has_value());
  TEST_ASSERT(!grm::Config::validate_profile_name(".hidden").has_value());
  TEST_ASSERT(!grm::Config::validate_profile_name("foo/bar").has_value());
  TEST_ASSERT(!grm::Config::validate_profile_name("bad name").has_value());

  const auto temp_dir =
      std::filesystem::temp_directory_path() / "grm_test_profiles";
  std::filesystem::remove_all(temp_dir);
  std::filesystem::create_directories(temp_dir);

  const char *orig_xdg_cfg = std::getenv("XDG_CONFIG_HOME");
  const char *orig_xdg_data = std::getenv("XDG_DATA_HOME");
  std::string saved_cfg = orig_xdg_cfg != nullptr ? orig_xdg_cfg : "";
  std::string saved_data = orig_xdg_data != nullptr ? orig_xdg_data : "";

  setenv("XDG_CONFIG_HOME", (temp_dir / "cfg").c_str(), 1);
  setenv("XDG_DATA_HOME", (temp_dir / "data").c_str(), 1);
  setenv("GRM_PROFILE", "work", 1);

  auto cfg_env = grm::Config::load();
  TEST_ASSERT(cfg_env.has_value());
  TEST_ASSERT(cfg_env->profile == "work");
  TEST_ASSERT(cfg_env->db_dir ==
              temp_dir / "data" / "grm" / "profiles" / "work");
  TEST_ASSERT(!cfg_env->db_dir.string().contains("tdlib_db"));

  // CLI override wins over GRM_PROFILE
  auto cfg_cli = grm::Config::load({}, "staging");
  TEST_ASSERT(cfg_cli.has_value());
  TEST_ASSERT(cfg_cli->profile == "staging");
  TEST_ASSERT(cfg_cli->db_dir ==
              temp_dir / "data" / "grm" / "profiles" / "staging");

  // Invalid profile override fails cleanly
  auto cfg_bad = grm::Config::load({}, "../escape");
  TEST_ASSERT(!cfg_bad.has_value());

  unsetenv("GRM_PROFILE");
  if (orig_xdg_cfg != nullptr) {
    setenv("XDG_CONFIG_HOME", saved_cfg.c_str(), 1);
  } else {
    unsetenv("XDG_CONFIG_HOME");
  }
  if (orig_xdg_data != nullptr) {
    setenv("XDG_DATA_HOME", saved_data.c_str(), 1);
  } else {
    unsetenv("XDG_DATA_HOME");
  }

  std::filesystem::remove_all(temp_dir);
  std::cout << "[PASS] test_config_profiles_and_validation\n";
}

void test_config_cmd_and_doctor() {
  const auto temp_dir =
      std::filesystem::temp_directory_path() / "grm_test_cmd_config";
  std::filesystem::remove_all(temp_dir);
  std::filesystem::create_directories(temp_dir);

  grm::Config cfg;
  cfg.profile = "ci";
  cfg.config_dir = temp_dir / "cfg";
  cfg.config_path = cfg.config_dir / "config.json";
  cfg.db_dir = temp_dir / "data" / "profiles" / "ci";
  std::filesystem::create_directories(cfg.db_dir);

  // Dry-run config init must NOT write config.json
  {
    grm::CliOptions dry_opts;
    dry_opts.dry_run = true;
    dry_opts.format = grm::fmt::OutputFormat::Json;
    grm::App app(cfg, dry_opts);
    auto r = app.run(
        {"config", "init", "--api-id", "12345", "--api-hash", "secret123"});
    TEST_ASSERT(r.has_value() && *r == 0);
    TEST_ASSERT(!std::filesystem::exists(cfg.config_path));
  }

  // Real config init writes 0600 JSON, config set updates key, config path/get
  {
    grm::CliOptions opts;
    opts.format = grm::fmt::OutputFormat::Json;
    grm::App app(cfg, opts);
    auto r_init = app.run(
        {"config", "init", "--api-id", "12345", "--api-hash", "secret123"});
    TEST_ASSERT(r_init.has_value() && *r_init == 0);
    TEST_ASSERT(std::filesystem::exists(cfg.config_path));

    const auto perms = std::filesystem::status(cfg.config_path).permissions();
    TEST_ASSERT((perms & (std::filesystem::perms::group_all |
                          std::filesystem::perms::others_all)) ==
                std::filesystem::perms::none);

    auto r_set = app.run({"config", "set", "format", "csv"});
    TEST_ASSERT(r_set.has_value() && *r_set == 0);

    auto reloaded = grm::Config::load(cfg.config_path, "ci");
    TEST_ASSERT(reloaded.has_value());
    TEST_ASSERT(reloaded->api_id == 12345);
    TEST_ASSERT(reloaded->api_hash == "secret123");
    TEST_ASSERT(reloaded->default_format == grm::fmt::OutputFormat::Csv);

    auto r_path = app.run({"config", "path"});
    TEST_ASSERT(r_path.has_value() && *r_path == 0);

    auto r_get = app.run({"config", "get", "profile"});
    TEST_ASSERT(r_get.has_value() && *r_get == 0);
  }

  // Doctor with valid config + non-empty semantic TDLib version
  {
    cfg.api_id = 12345;
    cfg.api_hash = "secret123";
    grm::CliOptions opts;
    opts.format = grm::fmt::OutputFormat::Json;
    grm::App app(cfg, opts);
    std::ostringstream oss;
    auto *old_buf = std::cout.rdbuf(oss.rdbuf());
    auto r_doc = app.run({"doctor"});
    std::cout.rdbuf(old_buf);
    TEST_ASSERT(r_doc.has_value() && *r_doc == 0);
    const std::string doc_json = oss.str();
    TEST_ASSERT(doc_json.contains("\"status\":\"healthy\""));
    TEST_ASSERT(!doc_json.contains("\"tdlib_version\":\"unknown\""));
    const std::string ver_key = R"("tdlib_version":")";
    const size_t pos = doc_json.find(ver_key);
    TEST_ASSERT(pos != std::string::npos);
    const size_t val_start = pos + ver_key.size();
    const size_t val_end = doc_json.find('"', val_start);
    TEST_ASSERT(val_end != std::string::npos && val_end > val_start);
    const std::string tdlib_ver =
        doc_json.substr(val_start, val_end - val_start);
    TEST_ASSERT(tdlib_ver.contains('.'));
  }

  std::filesystem::remove_all(temp_dir);
  std::cout << "[PASS] test_config_cmd_and_doctor\n";
}

void test_config_read_only_and_init_dry_run() {
  const std::filesystem::path temp_dir =
      std::filesystem::temp_directory_path() / "grm_test_cfg_ro";
  std::filesystem::remove_all(temp_dir);
  std::filesystem::create_directories(temp_dir);

  const std::filesystem::path xdg_cfg = temp_dir / "xdg_cfg";
  const std::filesystem::path xdg_data = temp_dir / "xdg_data";
  setenv("HOME", temp_dir.c_str(), 1);
  setenv("XDG_CONFIG_HOME", xdg_cfg.c_str(), 1);
  setenv("XDG_DATA_HOME", xdg_data.c_str(), 1);
  unsetenv("GRM_API_ID");
  unsetenv("GRM_API_HASH");

  // 1. read_only=true does NOT create missing config_dir / db_dir
  {
    auto ro = grm::Config::load({}, "ro_prof", true);
    TEST_ASSERT(ro.has_value());
    TEST_ASSERT(!std::filesystem::exists(ro->config_dir));
    TEST_ASSERT(!std::filesystem::exists(ro->db_dir));
  }

  // 2. read_only=true does NOT auto-chmod permissive 0644 config.json, so
  // doctor reports real insecure permissions
  {
    std::filesystem::create_directories(xdg_cfg / "grm");
    const auto cfg_file = xdg_cfg / "grm" / "config.json";
    {
      std::ofstream out(cfg_file);
      out << R"({"api_id": 12345, "api_hash": "hashval", "profile": "ro_prof"})";
    }
    std::filesystem::permissions(cfg_file,
                                 std::filesystem::perms::owner_read |
                                     std::filesystem::perms::owner_write |
                                     std::filesystem::perms::group_read |
                                     std::filesystem::perms::others_read,
                                 std::filesystem::perm_options::replace);

    auto ro = grm::Config::load(cfg_file, "", true);
    TEST_ASSERT(ro.has_value());
    const auto st = std::filesystem::status(cfg_file);
    TEST_ASSERT((st.permissions() & std::filesystem::perms::others_read) !=
                std::filesystem::perms::none);

    grm::CliOptions doc_opts;
    doc_opts.format = grm::fmt::OutputFormat::Json;
    grm::App app(*ro, doc_opts);
    std::ostringstream oss;
    auto *old_buf = std::cout.rdbuf(oss.rdbuf());
    auto r_doc = app.run({"doctor"});
    std::cout.rdbuf(old_buf);
    TEST_ASSERT(r_doc.has_value() && *r_doc == 1);
    TEST_ASSERT(oss.str().contains("\"config_perms_ok\":false"));
    TEST_ASSERT(oss.str().contains("\"db_dir_exists\":false"));
  }

  // 3. config init --dry-run still fails when config exists without --force
  {
    const auto existing_cfg = xdg_cfg / "grm" / "config.json";
    auto ro = grm::Config::load(existing_cfg, "", true);
    TEST_ASSERT(ro.has_value());

    grm::CliOptions dry_opts;
    dry_opts.dry_run = true;
    dry_opts.format = grm::fmt::OutputFormat::Json;
    grm::App app(*ro, dry_opts);

    auto r_fail = app.run({"config", "init", "--api-id", "999"});
    TEST_ASSERT(!r_fail.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Error);
    TEST_ASSERT(r_fail.error().contains("already exists"));

    std::ostringstream oss;
    auto *old_buf = std::cout.rdbuf(oss.rdbuf());
    auto r_force = app.run({"config", "init", "--force", "--api-id", "999"});
    std::cout.rdbuf(old_buf);
    TEST_ASSERT(r_force.has_value() && *r_force == 0);
    TEST_ASSERT(oss.str().contains("\"dry_run\":true"));

    // File must remain untouched by --dry-run --force
    std::ifstream in(existing_cfg);
    std::string content((std::istreambuf_iterator<char>(in)),
                        std::istreambuf_iterator<char>());
    TEST_ASSERT(content.contains("12345"));
    TEST_ASSERT(!content.contains("999"));
  }

  std::filesystem::remove_all(temp_dir);
  std::cout << "[PASS] test_config_read_only_and_init_dry_run\n";
}

int main() {
  std::cout << "Running Config unit tests...\n";
  test_config_missing_custom_file();
  test_config_invalid_json();
  test_config_empty_xdg();
  test_config_custom_file();
  test_config_env_overrides();
  test_config_profiles_and_validation();
  test_config_cmd_and_doctor();
  test_config_read_only_and_init_dry_run();
  std::cout << "All Config tests passed successfully.\n";
  return 0;
}
