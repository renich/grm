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

int main() {
  std::cout << "Running Config unit tests...\n";
  test_config_missing_custom_file();
  test_config_invalid_json();
  test_config_empty_xdg();
  test_config_custom_file();
  test_config_env_overrides();
  std::cout << "All Config tests passed successfully.\n";
  return 0;
}
