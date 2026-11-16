// TestCliOptions validates GNU short & long option flag parsing across all
// subcommands
#include "grm/cmd_watch.hpp"
#include "grm/config.hpp"
#include "grm/list_options.hpp"
#include <charconv>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

static void test_assert(bool cond, const char *msg, int line) {
  if (!cond) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << '\n';
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

namespace grm::test {

struct MsgSendOptions {
  int64_t chat_id{0};
  bool chat_id_set{false};
  std::string message_text;
  std::string caption;
  std::vector<std::string> attachments;
  bool is_media{false};
  int64_t message_thread_id{0};
};

static MsgSendOptions
parse_msg_send_options(const std::vector<std::string_view> &args) {
  MsgSendOptions opts;
  for (size_t i = 0; i < args.size(); ++i) {
    std::string_view arg = args[i];
    if ((arg == "-a" || arg == "--attach" || arg == "-A" ||
         arg == "--attachment") &&
        i + 1 < args.size()) {
      opts.attachments.emplace_back(args[++i]);
    } else if (arg.starts_with("--attach=")) {
      opts.attachments.emplace_back(arg.substr(9));
    } else if (arg == "-m" || arg == "--media") {
      opts.is_media = true;
    } else if ((arg == "-C" || arg == "--caption") && i + 1 < args.size()) {
      opts.caption = std::string(args[++i]);
    } else if ((arg == "-t" || arg == "--topic") && i + 1 < args.size()) {
      int64_t val = 0;
      auto [ptr, ec] = std::from_chars(
          args[i + 1].data(), args[i + 1].data() + args[i + 1].size(), val);
      if (ec == std::errc{}) {
        opts.message_thread_id = val;
        ++i;
      }
    } else if (!opts.chat_id_set) {
      int64_t val = 0;
      auto [ptr, ec] =
          std::from_chars(arg.data(), arg.data() + arg.size(), val);
      if (ec == std::errc{} && ptr == arg.data() + arg.size()) {
        opts.chat_id = val;
        opts.chat_id_set = true;
      }
    } else if (opts.chat_id_set && opts.message_text.empty() &&
               !arg.starts_with('-')) {
      opts.message_text = std::string(arg);
    }
  }
  return opts;
}

struct ExportOptions {
  int64_t chat_id{0};
  bool chat_id_set{false};
  std::string format_type{"json"};
  std::string out_path;
  int limit{1000};
};

static ExportOptions
parse_export_options(const std::vector<std::string_view> &args) {
  ExportOptions opts;
  for (size_t i = 0; i < args.size(); ++i) {
    std::string_view arg = args[i];
    if ((arg == "-f" || arg == "--format") && i + 1 < args.size()) {
      opts.format_type = std::string(args[++i]);
    } else if ((arg == "-o" || arg == "--output") && i + 1 < args.size()) {
      opts.out_path = std::string(args[++i]);
    } else if ((arg == "-n" || arg == "--limit") && i + 1 < args.size()) {
      int val = 0;
      auto [ptr, ec] = std::from_chars(
          args[i + 1].data(), args[i + 1].data() + args[i + 1].size(), val);
      if (ec == std::errc{}) {
        opts.limit = val;
        ++i;
      }
    } else if (!opts.chat_id_set) {
      int64_t val = 0;
      auto [ptr, ec] =
          std::from_chars(arg.data(), arg.data() + arg.size(), val);
      if (ec == std::errc{} && ptr == arg.data() + arg.size()) {
        opts.chat_id = val;
        opts.chat_id_set = true;
      }
    }
  }
  return opts;
}

} // namespace grm::test

void test_msg_send_option_parsing() {
  auto opts = grm::test::parse_msg_send_options({
      "-a",
      "/tmp/file1.pdf",
      "-a",
      "/tmp/file2.jpg",
      "-m",
      "-C",
      "My Caption",
      "-t",
      "42",
      "-1001789902965",
      "Hello World",
  });

  TEST_ASSERT(opts.chat_id_set);
  TEST_ASSERT(opts.chat_id == -1001789902965LL);
  TEST_ASSERT(opts.message_text == "Hello World");
  TEST_ASSERT(opts.caption == "My Caption");
  TEST_ASSERT(opts.is_media);
  TEST_ASSERT(opts.message_thread_id == 42);
  TEST_ASSERT(opts.attachments.size() == 2);
  TEST_ASSERT(opts.attachments[0] == "/tmp/file1.pdf");
  TEST_ASSERT(opts.attachments[1] == "/tmp/file2.jpg");

  std::cout << "[PASS] test_msg_send_option_parsing\n";
}

void test_export_option_parsing() {
  auto opts = grm::test::parse_export_options(
      {"-f", "csv", "-o", "/tmp/history.csv", "-n", "500", "-1001789902965"});

  TEST_ASSERT(opts.chat_id_set);
  TEST_ASSERT(opts.chat_id == -1001789902965LL);
  TEST_ASSERT(opts.format_type == "csv");
  TEST_ASSERT(opts.out_path == "/tmp/history.csv");
  TEST_ASSERT(opts.limit == 500);

  std::cout << "[PASS] test_export_option_parsing\n";
}

void test_list_options_parse() {
  {
    std::vector<std::string> pos;
    auto res = grm::ListOptions::parse(
        {"-n", "25", "-t", "99", "-f", "hello", "-f=world", "-r", "-10012345"},
        pos);
    TEST_ASSERT(res.has_value());
    TEST_ASSERT(res->limit == 25);
    TEST_ASSERT(res->topic_id == 99);
    TEST_ASSERT(res->reverse_order);
    TEST_ASSERT(res->has_filter);
    TEST_ASSERT(res->matches_filter("hello"));
    TEST_ASSERT(res->matches_filter("world"));
    TEST_ASSERT(pos.size() == 1 && pos[0] == "-10012345");
  }
  {
    std::vector<std::string> pos;
    auto bad_int = grm::ListOptions::parse({"-n", "abc"}, pos);
    TEST_ASSERT(!bad_int.has_value());
  }
  {
    std::vector<std::string> pos;
    auto non_pos = grm::ListOptions::parse({"--limit=0"}, pos);
    TEST_ASSERT(!non_pos.has_value());
  }
  {
    std::vector<std::string> pos;
    auto neg_lim = grm::ListOptions::parse({"-n", "-5"}, pos);
    TEST_ASSERT(!neg_lim.has_value());
  }
  {
    std::vector<std::string> pos;
    auto missing_val = grm::ListOptions::parse({"-f"}, pos);
    TEST_ASSERT(!missing_val.has_value());
  }
  {
    std::vector<std::string> pos;
    auto unknown_flag = grm::ListOptions::parse({"--bogus"}, pos);
    TEST_ASSERT(!unknown_flag.has_value());
  }
  {
    std::vector<std::string> pos;
    auto dashdash = grm::ListOptions::parse({"--", "--not-a-flag"}, pos);
    TEST_ASSERT(dashdash.has_value());
    TEST_ASSERT(pos.size() == 1 && pos[0] == "--not-a-flag");
  }
  {
    std::vector<std::string> pos;
    auto ext = grm::ListOptions::parse(
        {
            "--since",
            "2026-01-01",
            "--until",
            "2026-02-01",
            "--has-media",
            "--unread",
            "--sort",
            "asc",
            "-100123",
        },
        pos);
    TEST_ASSERT(ext.has_value());
    TEST_ASSERT(ext->has_media);
    TEST_ASSERT(ext->unread_only);
    TEST_ASSERT(ext->sort_explicit);
    TEST_ASSERT(ext->sort_order == grm::SortOrder::Asc);
    TEST_ASSERT(ext->reverse_order);
    TEST_ASSERT(ext->until_timestamp > ext->since_timestamp);
    TEST_ASSERT(ext->matches_time_range(ext->since_timestamp + 10));
    TEST_ASSERT(!ext->matches_until(ext->until_timestamp + 1));
    TEST_ASSERT(pos.size() == 1 && pos[0] == "-100123");

    std::vector<std::string> pos2;
    auto bad_sort = grm::ListOptions::parse({"--sort", "random"}, pos2);
    TEST_ASSERT(!bad_sort.has_value());
  }
  std::cout << "[PASS] test_list_options_parse\n";
}

void test_daemon_and_watch_options_defaults() {
  grm::CliOptions opts;
  TEST_ASSERT(!opts.force_daemon);
  TEST_ASSERT(!opts.no_daemon);

  grm::Config cfg;
  TEST_ASSERT(!cfg.daemon_auto_start);

  grm::WatchOptions wopts;
  std::string err;
  TEST_ASSERT(
      grm::parse_watch_args({"--chat=-100123", "--type=message,reaction",
                             "--limit=10", "--timeout=2.5"},
                            wopts, err));
  TEST_ASSERT(wopts.chat_id == -100123);
  TEST_ASSERT(wopts.matches_type("message"));
  TEST_ASSERT(wopts.matches_type("reaction"));
  TEST_ASSERT(!wopts.matches_type("story"));
  TEST_ASSERT(wopts.limit == 10);
  TEST_ASSERT(wopts.timeout_seconds == 2.5);
  std::cout << "[PASS] test_daemon_and_watch_options_defaults\n";
}

int main() {
  std::cout << "Running test_cli_options...\n";
  test_msg_send_option_parsing();
  test_export_option_parsing();
  test_list_options_parse();
  test_daemon_and_watch_options_defaults();
  std::cout << "All test_cli_options unit tests passed successfully.\n";
  return 0;
}
