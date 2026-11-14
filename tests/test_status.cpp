#include "grm/app.hpp"
#include "grm/cmd_status.hpp"
#include "grm/json_utils.hpp"
#include <cstdlib>
#include <iostream>
#include <sstream>

static void test_assert(bool cond, const char *msg, int line) {
  if (!cond) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << "\n";
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

void test_duration_parsing() {
  auto d1 = grm::parse_duration_string("30m");
  TEST_ASSERT(d1.has_value() && *d1 == 1800);

  auto d2 = grm::parse_duration_string("1h");
  TEST_ASSERT(d2.has_value() && *d2 == 3600);

  auto d3 = grm::parse_duration_string("2d");
  TEST_ASSERT(d3.has_value() && *d3 == 172800);

  auto d4 = grm::parse_duration_string("1w");
  TEST_ASSERT(d4.has_value() && *d4 == 604800);

  auto d5 = grm::parse_duration_string("3600");
  TEST_ASSERT(d5.has_value() && *d5 == 3600);

  auto d6 = grm::parse_duration_string("1h30m");
  TEST_ASSERT(d6.has_value() && *d6 == 5400);

  auto d_empty = grm::parse_duration_string("");
  TEST_ASSERT(d_empty.has_value() && *d_empty == 0);

  auto d_invalid = grm::parse_duration_string("invalid");
  TEST_ASSERT(!d_invalid.has_value());

  auto d_overflow = grm::parse_duration_string("9999999999h");
  TEST_ASSERT(!d_overflow.has_value());

  auto d_overflow_s = grm::parse_duration_string("999999999999s");
  TEST_ASSERT(!d_overflow_s.has_value());

  auto d_overflow_multi = grm::parse_duration_string("1000000w1000000w");
  TEST_ASSERT(!d_overflow_multi.has_value());

  auto d_negative = grm::parse_duration_string("-5m");
  TEST_ASSERT(!d_negative.has_value());

  auto d_neg_num = grm::parse_duration_string("-10");
  TEST_ASSERT(!d_neg_num.has_value());

  std::cout << "[PASS] test_duration_parsing\n";
}

void test_status_args_parsing() {
  {
    grm::StatusSetOptions opts;
    std::string err;
    std::vector<std::string> args = {
        "--emoji", "5368324170671202288", "--duration", "2h",
        "--chat",  "-10012345",
    };
    bool ok = grm::parse_status_set_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.custom_emoji_id == "5368324170671202288");
    TEST_ASSERT(opts.duration_seconds == 7200);
    TEST_ASSERT(opts.chat_id == -10012345);
  }

  {
    // Missing emoji ID
    grm::StatusSetOptions opts;
    std::string err;
    std::vector<std::string> args = {"--duration", "1h"};
    bool ok = grm::parse_status_set_args(args, opts, err);
    TEST_ASSERT(!ok);
    TEST_ASSERT(!err.empty());
  }

  {
    grm::StatusClearOptions opts;
    std::string err;
    std::vector<std::string> args = {"--chat", "-10098765"};
    bool ok = grm::parse_status_clear_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.chat_id == -10098765);
  }

  {
    grm::StatusListOptions opts;
    std::string err;
    std::vector<std::string> args = {"--recent", "-f", "laptop"};
    bool ok = grm::parse_status_ls_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.recent);
    TEST_ASSERT(!opts.packs);
    TEST_ASSERT(opts.filter == "laptop");
  }

  {
    grm::StatusListOptions opts;
    std::string err;
    std::vector<std::string> args = {"--packs", "💻"};
    bool ok = grm::parse_status_ls_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.packs);
    TEST_ASSERT(!opts.recent);
    TEST_ASSERT(opts.filter == "💻");
  }

  {
    // Conflicting --recent and --packs rejected
    grm::StatusListOptions opts;
    std::string err;
    std::vector<std::string> args = {"--recent", "--packs"};
    bool ok = grm::parse_status_ls_args(args, opts, err);
    TEST_ASSERT(!ok);
    TEST_ASSERT(!err.empty());
  }

  {
    // Non-numeric and zero custom emoji IDs rejected
    grm::StatusSetOptions opts;
    std::string err;
    TEST_ASSERT(!grm::parse_status_set_args({"--emoji", "abc"}, opts, err));
    TEST_ASSERT(!err.empty());
    err.clear();
    TEST_ASSERT(!grm::parse_status_set_args({"--emoji", "0"}, opts, err));
    TEST_ASSERT(!err.empty());
  }

  {
    // Truncated flags rejected across status subcommands
    grm::StatusListOptions ls_opts;
    grm::StatusSetOptions set_opts;
    grm::StatusClearOptions clear_opts;
    std::string err;
    TEST_ASSERT(!grm::parse_status_ls_args({"--filter"}, ls_opts, err));
    TEST_ASSERT(!grm::parse_status_set_args({"--emoji"}, set_opts, err));
    TEST_ASSERT(!grm::parse_status_set_args({"--emoji", "12345", "--duration"},
                                            set_opts, err));
    TEST_ASSERT(!grm::parse_status_set_args({"--emoji", "12345", "--chat"},
                                            set_opts, err));
    TEST_ASSERT(!grm::parse_status_clear_args({"--chat"}, clear_opts, err));
  }

  std::cout << "[PASS] test_status_args_parsing\n";
}

void test_status_json_builders() {
  {
    // User status with duration
    grm::StatusSetOptions opts;
    opts.custom_emoji_id = "5368324170671202288";
    opts.duration_seconds = 3600;
    opts.chat_id = 0;

    std::string json_str = grm::build_set_emoji_status_json(opts, 1700000000);
    auto parsed = grm::JsonValue::parse(json_str);
    if (!parsed.has_value()) {
      TEST_ASSERT(false);
      return;
    }

    auto emoji_status = parsed->get_object("emoji_status");
    if (!emoji_status.has_value()) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(emoji_status->get_string("@type").value_or("") ==
                "emojiStatus");
    TEST_ASSERT(emoji_status->get_int("expiration_date").value_or(0) ==
                1700003600);

    auto type_obj = emoji_status->get_object("type");
    if (!type_obj.has_value()) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(type_obj->get_string("@type").value_or("") ==
                "emojiStatusTypeCustomEmoji");
    TEST_ASSERT(type_obj->get_string("custom_emoji_id").value_or("") ==
                "5368324170671202288");
  }

  {
    // Chat status indefinite
    grm::StatusSetOptions opts;
    opts.custom_emoji_id = "9988776655";
    opts.duration_seconds = 0;
    opts.chat_id = -10055555;

    std::string json_str = grm::build_set_emoji_status_json(opts, 1700000000);
    auto parsed = grm::JsonValue::parse(json_str);
    if (!parsed.has_value()) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(parsed->get_int("chat_id").value_or(0) == -10055555);

    auto emoji_status = parsed->get_object("emoji_status");
    if (!emoji_status.has_value()) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(emoji_status->get_int("expiration_date").value_or(-1) == 0);
  }

  {
    // Clear user status
    std::string json_str = grm::build_clear_emoji_status_json(0);
    auto parsed = grm::JsonValue::parse(json_str);
    TEST_ASSERT(parsed.has_value());
  }

  {
    // Clear chat status
    std::string json_str = grm::build_clear_emoji_status_json(-10099999);
    auto parsed = grm::JsonValue::parse(json_str);
    if (!parsed.has_value()) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(parsed->get_int("chat_id").value_or(0) == -10099999);
  }

  std::cout << "[PASS] test_status_json_builders\n";
}

struct StatusCoutCapture {
  std::ostringstream buf;
  std::streambuf *orig{nullptr};
  StatusCoutCapture() : orig(std::cout.rdbuf(buf.rdbuf())) {}
  ~StatusCoutCapture() { std::cout.rdbuf(orig); }
  StatusCoutCapture(const StatusCoutCapture &) = delete;
  StatusCoutCapture &operator=(const StatusCoutCapture &) = delete;
  StatusCoutCapture(StatusCoutCapture &&) = delete;
  StatusCoutCapture &operator=(StatusCoutCapture &&) = delete;
};

void test_status_cli_and_dry_run() {
  grm::Config cfg;
  {
    grm::App app(cfg);
    auto r1 = app.run({"status", "current", "--chat", "bad"});
    TEST_ASSERT(!r1.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

    auto r2 = app.run({"status", "current"});
    TEST_ASSERT(!r2.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Auth);

    auto r3 = app.run({"status", "unknown_sub"});
    TEST_ASSERT(!r3.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  }

  grm::CliOptions opts;
  opts.format = grm::fmt::OutputFormat::Json;
  opts.dry_run = true;
  {
    grm::App app(cfg, opts);
    StatusCoutCapture cap;
    auto r =
        app.run({"status", "set", "-e", "538289", "-d", "1h", "-C", "-100123"});
    TEST_ASSERT(r.has_value() && *r == 0);
    auto j = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("status").value_or("") == "dry_run");
    TEST_ASSERT(j->get_string("action").value_or("") == "status.set");
    TEST_ASSERT(j->get_bool("dry_run").value_or(false));
    TEST_ASSERT(j->get_int("duration_seconds").value_or(0) == 3600);
  }
  {
    grm::App app(cfg, opts);
    StatusCoutCapture cap;
    auto r = app.run({"status", "clear"});
    TEST_ASSERT(r.has_value() && *r == 0);
    auto j = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "status.clear");
    TEST_ASSERT(j->get_string("scope").value_or("") == "user");
  }
  std::cout << "[PASS] test_status_cli_and_dry_run\n";
}

static void test_status_payload_delegation() {
  // User scope with explicit current_time + duration_seconds
  grm::StatusSetOptions user_opts;
  user_opts.custom_emoji_id = "5382890123456";
  user_opts.duration_seconds = 3600;
  auto j1 = grm::JsonValue::parse(
      grm::build_set_emoji_status_json(user_opts, 1700000000));
  TEST_ASSERT(j1.has_value());
  TEST_ASSERT(!j1->get_int("chat_id").has_value());
  auto es1 = j1->get_object("emoji_status");
  if (!es1.has_value()) {
    TEST_ASSERT(false);
    return;
  }
  TEST_ASSERT(es1->get_int("expiration_date").value_or(0) == 1700003600);

  // User scope with duration_seconds > 0 and current_time == 0 uses wall-clock
  // fallback (> 0)
  auto j2 =
      grm::JsonValue::parse(grm::build_set_emoji_status_json(user_opts, 0));
  TEST_ASSERT(j2.has_value());
  auto es2 = j2->get_object("emoji_status");
  if (!es2.has_value()) {
    TEST_ASSERT(false);
    return;
  }
  TEST_ASSERT(es2->get_int("expiration_date").value_or(0) > 3600);

  // Chat scope vs user scope clear JSON
  grm::StatusSetOptions chat_opts;
  chat_opts.custom_emoji_id = "99887766";
  chat_opts.chat_id = -1001234567;
  auto j3 =
      grm::JsonValue::parse(grm::build_set_emoji_status_json(chat_opts, 0));
  TEST_ASSERT(j3.has_value());
  TEST_ASSERT(j3->get_int("chat_id").value_or(0) == -1001234567);

  auto j4 = grm::JsonValue::parse(grm::build_clear_emoji_status_json(0));
  TEST_ASSERT(j4.has_value());
  TEST_ASSERT(!j4->get_int("chat_id").has_value());

  auto j5 =
      grm::JsonValue::parse(grm::build_clear_emoji_status_json(-1001234567));
  TEST_ASSERT(j5.has_value());
  TEST_ASSERT(j5->get_int("chat_id").value_or(0) == -1001234567);

  std::cout << "[PASS] test_status_payload_delegation\n";
}

int main() {
  test_duration_parsing();
  test_status_args_parsing();
  test_status_json_builders();
  test_status_cli_and_dry_run();
  test_status_payload_delegation();
  std::cout << "All Emoji Status unit tests passed successfully!\n";
  return 0;
}
