#include "grm/formatter.hpp"
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>

static void test_assert(bool cond, const char *msg, int line) {
  if (!cond) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << '\n';
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

int main() {
  std::cout << "Running test_render_engine...\n";

  using namespace grm::fmt;

  // Test 1: Chat type & Auth code type humanization
  TEST_ASSERT(humanize_chat_type("chatTypeSupergroup") == "Supergroup");
  TEST_ASSERT(humanize_chat_type("chatTypeBasicGroup") == "Basic Group");
  TEST_ASSERT(humanize_chat_type("chatTypePrivate") == "Private Chat");
  TEST_ASSERT(humanize_chat_type("chatTypeSecret") == "Secret Chat");
  TEST_ASSERT(humanize_chat_type("chatTypeCustom") == "Custom");

  TEST_ASSERT(humanize_auth_code_type(
                  "authenticationCodeTypeTelegramMessage") == "In-App Message");
  TEST_ASSERT(humanize_auth_code_type("authenticationCodeTypeSms") == "SMS");

  // Test 2: Humanize bytes
  TEST_ASSERT(humanize_bytes(512) == "512 B");
  TEST_ASSERT(humanize_bytes(1024) == "1.0 KiB");
  TEST_ASSERT(humanize_bytes(1572864) == "1.5 MiB");
  TEST_ASSERT(humanize_bytes(1073741824) == "1.00 GiB");

  // Test 3: ISO-8601 formatting
  int64_t fixed_time = 1785968100; // 2026-08-05T22:15:00Z
  std::string iso_str = format_iso8601(fixed_time);
  TEST_ASSERT(!iso_str.empty());
  TEST_ASSERT(iso_str.contains("2026"));

  // Test 4: Relative time humanization
  TEST_ASSERT(humanize_relative_time(fixed_time, fixed_time + 10) ==
              "Just now");
  TEST_ASSERT(humanize_relative_time(fixed_time, fixed_time + 120) == "2m ago");
  TEST_ASSERT(humanize_relative_time(fixed_time, fixed_time + 7200) ==
              "2h ago");
  TEST_ASSERT(humanize_relative_time(fixed_time, fixed_time + 172800) ==
              "2d ago");

  // Test 5: Format resolution logic
  TEST_ASSERT(resolve_format(OutputFormat::Auto, true) == OutputFormat::Human);
  TEST_ASSERT(resolve_format(OutputFormat::Auto, false) == OutputFormat::Plain);
  TEST_ASSERT(resolve_format(OutputFormat::Json, false) == OutputFormat::Json);

  // Test 6: Chat list rendering in JSON Envelope mode
  std::vector<ChatItem> chats = {
      {101, "chatTypeSupergroup", "DevOps Supergroup", 2, fixed_time},
      {102, "chatTypePrivate", "Alice", 0, fixed_time - 3600},
  };

  std::ostringstream ss_json;
  Formatter::print_chats(chats, OutputFormat::Json, ColorMode::Never, ss_json);
  std::string json_out = ss_json.str();
  TEST_ASSERT(json_out.contains("\"status\": \"success\""));
  TEST_ASSERT(json_out.contains("\"count\": 2"));
  TEST_ASSERT(json_out.contains("DevOps Supergroup"));

  // Test 7: Chat list rendering in NDJSON (JsonL) mode
  std::ostringstream ss_jsonl;
  Formatter::print_chats(chats, OutputFormat::JsonL, ColorMode::Never,
                         ss_jsonl);
  std::string jsonl_out = ss_jsonl.str();
  TEST_ASSERT(jsonl_out.contains("{\"id\":101"));
  TEST_ASSERT(jsonl_out.contains("{\"id\":102"));

  // Test 8: Topic rendering in Markdown mode
  std::vector<TopicItem> topics = {
      {1, "General", 42, 0, 0},
      {2, "Support", 15, 0, 0},
  };
  std::ostringstream ss_md;
  Formatter::print_topics(topics, OutputFormat::Markdown, ColorMode::Never,
                          ss_md);
  std::string md_out = ss_md.str();
  TEST_ASSERT(md_out.contains("| Topic ID | Name | Message Count |"));
  TEST_ASSERT(md_out.contains("| 1 | General | 42 |"));

  // Test 9: Error payload rendering in JSON & Human mode
  ErrorPayload err{
      404,
      "CHAT_NOT_FOUND",
      "Chat ID -100999 is invalid",
      "Check chat ID via grm chat ls",
  };

  std::ostringstream ss_err_json;
  Formatter::print_error(err, OutputFormat::Json, ColorMode::Never,
                         ss_err_json);
  std::string err_json_out = ss_err_json.str();
  TEST_ASSERT(err_json_out.contains("\"status\": \"error\""));
  TEST_ASSERT(err_json_out.contains("\"code\": 404"));
  TEST_ASSERT(err_json_out.contains("Check chat ID via grm chat ls"));

  // Test 10: Polymorphic render visitor via std::visit
  RenderablePayload payload = chats;
  std::ostringstream ss_visitor;
  Formatter::render(payload, "chat.ls", OutputFormat::Plain, ColorMode::Never,
                    ss_visitor);
  std::string visitor_out = ss_visitor.str();
  TEST_ASSERT(visitor_out.contains("DevOps Supergroup"));

  // Test 11: RenderOptions overload wires pretty + fields projection
  std::ostringstream ss_opts;
  Formatter::render(payload, "chat.ls",
                    {
                        .format = OutputFormat::Json,
                        .color_mode = ColorMode::Never,
                        .verbose = false,
                        .pretty = true,
                        .fields = {"id", "title"},
                    },
                    ss_opts);
  TEST_ASSERT(ss_opts.str().contains("\"status\": \"success\""));
  TEST_ASSERT(ss_opts.str().contains("\"title\": \"DevOps Supergroup\""));
  TEST_ASSERT(!ss_opts.str().contains("\"unread_count\""));

  std::cout << "test_render_engine passed successfully!\n";
  return 0;
}
