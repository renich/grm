#include "grm/app.hpp"
#include "grm/command_registry.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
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
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  // Stage 2 validation: color bounds, boolean filter invalid value, invite &
  // info
  auto r7 = app.run({"folder", "create", "Work", "--color", "99"});
  TEST_ASSERT(!r7.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r8 = app.run({"folder", "edit", "1", "--exclude-read=maybe"});
  TEST_ASSERT(!r8.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r9 = app.run({"folder", "info", "bad_id"});
  TEST_ASSERT(!r9.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r10 = app.run({"folder", "invite", "delete", "1"});
  TEST_ASSERT(!r10.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  auto r11 = app.run({
      "folder",
      "invite",
      "1",
      "--create",
      "--delete",
      "https://t.me/addlist/x",
  });
  TEST_ASSERT(!r11.has_value());
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

  std::cout << "[TEST PASS] test_folder_cli_validation\n";
}

struct FolderCoutCapture {
  std::ostringstream buf;
  std::streambuf *orig{nullptr};
  FolderCoutCapture() : orig(std::cout.rdbuf(buf.rdbuf())) {}
  ~FolderCoutCapture() { std::cout.rdbuf(orig); }
  FolderCoutCapture(const FolderCoutCapture &) = delete;
  FolderCoutCapture &operator=(const FolderCoutCapture &) = delete;
  FolderCoutCapture(FolderCoutCapture &&) = delete;
  FolderCoutCapture &operator=(FolderCoutCapture &&) = delete;
};

static std::string run_folder_dry_json(const std::vector<std::string> &args) {
  grm::Config cfg;
  grm::CliOptions opts;
  opts.format = grm::fmt::OutputFormat::Json;
  opts.dry_run = true;
  grm::App app(cfg, opts);

  FolderCoutCapture cap;
  auto res = app.run(args);
  TEST_ASSERT(res.has_value() && *res == 0);
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Ok);
  return cap.buf.str();
}

void test_folder_stage2_dry_run_mutations() {
  {
    auto out = run_folder_dry_json({
        "folder",
        "create",
        "Clients",
        "--include-chats",
        "10,20",
        "--exclude-chats",
        "30",
        "--icon",
        "Work",
        "--color",
        "3",
        "--is-shareable",
        "--include-bots",
    });
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("status").value_or("") == "dry_run");
    TEST_ASSERT(j->get_string("action").value_or("") == "folder.create");
    TEST_ASSERT(j->get_bool("dry_run").value_or(false));
    TEST_ASSERT(j->get_int("color_id").value_or(-2) == 3);
    TEST_ASSERT(j->get_bool("is_shareable").value_or(false));
  }
  {
    auto out = run_folder_dry_json({
        "folder",
        "edit",
        "5",
        "--title",
        "Clients2",
        "--add-excluded-chat",
        "40",
        "--remove-excluded-chat",
        "30",
        "--icon",
        "Book",
        "--color-id",
        "-1",
        "--is-shareable=false",
        "--exclude-muted=true",
        "--include-contacts=false",
    });
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "folder.edit");
    TEST_ASSERT(j->get_int("id").value_or(0) == 5);
    TEST_ASSERT(j->get_string("title").value_or("") == "Clients2");
    TEST_ASSERT(j->get_int("color_id").value_or(0) == -1);
  }
  {
    auto out = run_folder_dry_json({
        "folder",
        "invite",
        "create",
        "5",
        "--name",
        "Team",
        "--chats",
        "10,20",
    });
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "folder.invite.create");
  }
  {
    auto out = run_folder_dry_json(
        {"folder", "invite", "5", "--delete", "https://t.me/addlist/abc"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "folder.invite.delete");
  }
  {
    auto out = run_folder_dry_json({"folder", "delete", "5"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "folder.delete");
  }
  std::cout << "[TEST PASS] test_folder_stage2_dry_run_mutations\n";
}

static void test_folder_info_and_edit_helpers() {
  grm::Config cfg;
  grm::CliOptions opts;
  opts.dry_run = false;
  grm::App app(cfg, opts);

  // folder info CLI validation
  {
    auto r = app.run({"folder", "info"});
    TEST_ASSERT(!r.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  }
  {
    auto r = app.run({"folder", "info", "0"});
    TEST_ASSERT(!r.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  }
  {
    auto r = app.run({"folder", "info", "1", "extra"});
    TEST_ASSERT(!r.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  }
  {
    auto r = app.run({"folder", "info", "1", "--unknown"});
    TEST_ASSERT(!r.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  }
  {
    auto r = app.run({"folder", "info", "1"});
    TEST_ASSERT(!r.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Auth);
  }

  // folder edit combined CSV and add/remove/pin/unpin dry-run flag parsing
  {
    auto out = run_folder_dry_json({
        "folder",
        "edit",
        "5",
        "--title",
        "Updated",
        "--color=2",
        "--no-shareable",
        "-i",
        "100,200",
        "-a",
        "300",
        "-r",
        "100",
        "-p",
        "100",
        "-P",
        "200",
        "-U",
        "100",
        "-e",
        "400",
    });
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "folder.edit");
    TEST_ASSERT(j->get_int("id").value_or(0) == 5);
    TEST_ASSERT(j->get_string("title").value_or("") == "Updated");
    TEST_ASSERT(j->get_int("color_id").value_or(-1) == 2);
  }
  std::cout << "[TEST PASS] test_folder_info_and_edit_helpers\n";
}

int main() {
  test_folder_spec_registration();
  test_folder_formatter();
  test_folder_cli_validation();
  test_folder_stage2_dry_run_mutations();
  test_folder_info_and_edit_helpers();
  std::cout << "All test_folder assertions passed successfully!\n";
  return 0;
}
