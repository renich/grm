#include "grm/config.hpp"
#include <cstdlib>
#include <iostream>

static void test_assert(bool cond, const char *msg, int line) {
  if (!cond) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << "\n";
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

void test_config_defaults() {
  auto cfg = grm::Config::load();
  TEST_ASSERT(cfg.has_value());
  TEST_ASSERT(cfg->api_id == 27379307);
  TEST_ASSERT(!cfg->api_hash.empty());
  TEST_ASSERT(!cfg->config_dir.empty());
  TEST_ASSERT(!cfg->db_dir.empty());
  std::cout << "[PASS] test_config_defaults\n";
}

void test_config_env_overrides() {
  setenv("GRM_FORMAT", "json", 1);
  setenv("GRM_COLOR", "never", 1);

  auto cfg = grm::Config::load();
  TEST_ASSERT(cfg.has_value());
  TEST_ASSERT(cfg->default_format == grm::fmt::OutputFormat::Json);
  TEST_ASSERT(cfg->default_color_mode == grm::fmt::ColorMode::Never);

  unsetenv("GRM_FORMAT");
  unsetenv("GRM_COLOR");

  std::cout << "[PASS] test_config_env_overrides\n";
}

int main() {
  std::cout << "Running Config unit tests...\n";
  test_config_defaults();
  test_config_env_overrides();
  std::cout << "All Config tests passed successfully.\n";
  return 0;
}
