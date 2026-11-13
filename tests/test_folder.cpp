#include "grm/app.hpp"
#include "grm/command_registry.hpp"
#include "grm/formatter.hpp"
#include <cstdlib>
#include <iostream>
#include <sstream>

static void test_assert(bool cond, const char *msg, int line) {
  if (!cond) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << '\n';
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

void test_folder_spec_registration() {
  auto spec = grm::get_folder_spec();
  TEST_ASSERT(spec.name == "folder");
  TEST_ASSERT(!spec.subcommands.empty());

  bool has_ls = false;
  bool has_create = false;
  bool has_edit = false;
  bool has_delete = false;

  for (const auto &sub : spec.subcommands) {
    if (sub.name == "ls")
      has_ls = true;
    if (sub.name == "create")
      has_create = true;
    if (sub.name == "edit")
      has_edit = true;
    if (sub.name == "delete")
      has_delete = true;
  }

  TEST_ASSERT(has_ls);
  TEST_ASSERT(has_create);
  TEST_ASSERT(has_edit);
  TEST_ASSERT(has_delete);

  std::cout << "[TEST PASS] test_folder_spec_registration\n";
}

void test_folder_formatter() {
  std::vector<grm::fmt::ChatFolderSummary> folders;
  grm::fmt::ChatFolderSummary f1;
  f1.id = 1;
  f1.title = "Work";
  f1.icon = "Briefcase";
  f1.include_groups = true;
  f1.include_channels = true;
  f1.pinned_chat_ids = {-1001234567890LL};
  f1.included_chat_ids = {-1001234567890LL, -1009876543210LL};
  folders.push_back(f1);

  std::stringstream ss;
  grm::fmt::Formatter::print_folders(folders, grm::fmt::OutputFormat::Human,
                                     grm::fmt::ColorMode::Never, ss, true);
  std::string output = ss.str();

  TEST_ASSERT(output.contains("Work"));
  TEST_ASSERT(output.contains("Groups"));
  TEST_ASSERT(output.contains("Channels"));

  std::cout << "[TEST PASS] test_folder_formatter\n";
}

void test_folder_cli_validation() {
  grm::Config cfg;
  grm::App app(cfg);

  auto r1 = app.run({"folder", "ls", "--unknown"});
  TEST_ASSERT(!r1.has_value());
  TEST_ASSERT(r1.error().contains("Unknown option"));

  auto r2 = app.run({"folder", "create", "Work", "--include-chats=bad"});
  TEST_ASSERT(!r2.has_value());
  TEST_ASSERT(r2.error().contains("Invalid chat ID"));

  auto r3 = app.run({"folder", "create", "Work", "--unknown"});
  TEST_ASSERT(!r3.has_value());
  TEST_ASSERT(r3.error().contains("Unknown option"));

  auto r4 = app.run({"folder", "edit", "1", "--remove-chat"});
  TEST_ASSERT(!r4.has_value());
  TEST_ASSERT(r4.error().contains("Missing value"));

  auto r5 = app.run({"folder", "edit", "1", "--pin-chat", "bad"});
  TEST_ASSERT(!r5.has_value());
  TEST_ASSERT(r5.error().contains("Invalid chat ID"));

  auto r6 = app.run({"folder", "delete", "1", "extra"});
  TEST_ASSERT(!r6.has_value());
  TEST_ASSERT(r6.error().contains("Unexpected extra argument"));

  std::cout << "[TEST PASS] test_folder_cli_validation\n";
}

int main() {
  test_folder_spec_registration();
  test_folder_formatter();
  test_folder_cli_validation();
  std::cout << "All test_folder assertions passed successfully!\n";
  return 0;
}
