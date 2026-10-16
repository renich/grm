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

void test_config_empty() {
  const auto temp_dir =
      std::filesystem::temp_directory_path() / "grm_test_empty";
  std::filesystem::create_directories(temp_dir);
  const auto non_existent = temp_dir / "non_existent_config.json";

  auto cfg = grm::Config::load(non_existent);
  TEST_ASSERT(cfg.has_value());
  TEST_ASSERT(cfg->api_id == 0);
  TEST_ASSERT(cfg->api_hash.empty());
  TEST_ASSERT(cfg->default_format == grm::fmt::OutputFormat::Auto);
  TEST_ASSERT(cfg->default_color_mode == grm::fmt::ColorMode::Auto);
  TEST_ASSERT(cfg->default_name_format == grm::NameFormat::Username);

  std::filesystem::remove_all(temp_dir);
  std::cout << "[PASS] test_config_empty\n";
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
  test_config_empty();
  test_config_custom_file();
  test_config_env_overrides();
  std::cout << "All Config tests passed successfully.\n";
  return 0;
}
