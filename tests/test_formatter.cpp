#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include <algorithm>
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

int main() {
  std::cout << "Running test_formatter...\n";

  // Test 1: Chat type humanization
  TEST_ASSERT(grm::fmt::humanize_chat_type("chatTypeSupergroup") ==
              "Supergroup");
  TEST_ASSERT(grm::fmt::humanize_chat_type("chatTypeBasicGroup") ==
              "Basic Group");
  TEST_ASSERT(grm::fmt::humanize_chat_type("chatTypePrivate") ==
              "Private Chat");
  TEST_ASSERT(grm::fmt::humanize_chat_type("chatTypeSecret") == "Secret Chat");
  TEST_ASSERT(grm::fmt::humanize_chat_type("chatTypeUnknown") == "Unknown");

  // Test 2: Auth code type humanization
  TEST_ASSERT(grm::fmt::humanize_auth_code_type(
                  "authenticationCodeTypeTelegramMessage") == "In-App Message");
  TEST_ASSERT(grm::fmt::humanize_auth_code_type("authenticationCodeTypeSms") ==
              "SMS");
  TEST_ASSERT(grm::fmt::humanize_auth_code_type("authenticationCodeTypeCall") ==
              "Phone Call");

  // Test 3: Color mode determination
  TEST_ASSERT(!grm::fmt::should_use_color(grm::fmt::ColorMode::Never));
  TEST_ASSERT(grm::fmt::should_use_color(grm::fmt::ColorMode::Always));

  // Test 4: JsonL true single-line output for folders, users, search, error
  {
    std::vector<grm::fmt::ChatFolderSummary> folders = {
        {
            1,
            "Work",
            "briefcase",
            2,
            true,
            false,
            false,
            true,
            false,
            false,
            false,
            false,
            {},
            {},
            {},
        },
        {
            2,
            "Fun|Games",
            "star",
            3,
            false,
            true,
            false,
            false,
            false,
            true,
            false,
            false,
            {},
            {},
            {},
        },
    };
    std::ostringstream ss;
    grm::fmt::Formatter::print_folders(folders, grm::fmt::OutputFormat::JsonL,
                                       grm::fmt::ColorMode::Never, ss);
    const std::string out = ss.str();
    TEST_ASSERT(std::count(out.begin(), out.end(), '\n') == 2);
    TEST_ASSERT(!out.starts_with("[\n"));

    std::ostringstream md;
    grm::fmt::Formatter::print_folders(folders,
                                       grm::fmt::OutputFormat::Markdown,
                                       grm::fmt::ColorMode::Never, md);
    TEST_ASSERT(md.str().contains("Fun\\|Games"));
  }

  {
    std::vector<grm::fmt::UserItem> users = {
        {10, "Alice|A", "Smith", "alice_u", "+123", "online"},
        {20, "Bob", "", "bob_u", "+456", "offline"},
    };
    std::ostringstream ss;
    grm::fmt::Formatter::print_users(users, grm::fmt::OutputFormat::JsonL,
                                     grm::fmt::ColorMode::Never, ss);
    const std::string out = ss.str();
    TEST_ASSERT(std::count(out.begin(), out.end(), '\n') == 2);
    TEST_ASSERT(!out.starts_with("[\n"));

    std::ostringstream md;
    grm::fmt::Formatter::print_users(users, grm::fmt::OutputFormat::Markdown,
                                     grm::fmt::ColorMode::Never, md);
    TEST_ASSERT(md.str().contains("Alice\\|A Smith"));
  }

  {
    grm::fmt::SearchSummary summary;
    summary.query = "alpha";
    summary.chats.push_back(
        {101, "chatTypeSupergroup", "Team|Alpha", 2, 1700000000});
    summary.users.push_back({10, "Alice", "Smith", "alice", "", "online"});

    std::ostringstream jss;
    grm::fmt::Formatter::print_search_summary(
        summary, grm::fmt::OutputFormat::Json, grm::fmt::ColorMode::Never, jss);
    auto parsed = grm::JsonValue::parse(jss.str());
    TEST_ASSERT(parsed.has_value());
    TEST_ASSERT(parsed->get_int("chats_count") == 1);
    TEST_ASSERT(parsed->get_array("chats").size() == 1);
    TEST_ASSERT(parsed->get_array("users").size() == 1);

    std::ostringstream jlss;
    grm::fmt::Formatter::print_search_summary(summary,
                                              grm::fmt::OutputFormat::JsonL,
                                              grm::fmt::ColorMode::Never, jlss);
    const std::string jl = jlss.str();
    TEST_ASSERT(std::count(jl.begin(), jl.end(), '\n') == 1);
    auto jlp = grm::JsonValue::parse(jl);
    TEST_ASSERT(jlp.has_value());
    TEST_ASSERT(jlp->get_array("chats").size() == 1);
  }

  {
    grm::fmt::ErrorPayload err{400, "BAD_REQUEST", "Oops", "Fix it"};
    std::ostringstream jlss;
    grm::fmt::Formatter::print_error(err, grm::fmt::OutputFormat::JsonL,
                                     grm::fmt::ColorMode::Never, jlss);
    const std::string jl = jlss.str();
    TEST_ASSERT(std::count(jl.begin(), jl.end(), '\n') == 1);
    auto jlp = grm::JsonValue::parse(jl);
    TEST_ASSERT(jlp.has_value());
    TEST_ASSERT(jlp->get_int("code") == 400);
  }

  // Test 5: Markdown escaping on chats/topics/messages sender
  {
    std::vector<grm::fmt::ChatItem> chats = {
        {1, "chatTypePrivate", "A|B\nC", 0, 1700000000},
    };
    std::ostringstream md;
    grm::fmt::Formatter::print_chats(chats, grm::fmt::OutputFormat::Markdown,
                                     grm::fmt::ColorMode::Never, md);
    TEST_ASSERT(md.str().contains("A\\|B<br>C"));

    std::vector<grm::fmt::TopicItem> topics = {{2, "T|1", 5, 0, 0, 1700000000}};
    std::ostringstream md_t;
    grm::fmt::Formatter::print_topics(topics, grm::fmt::OutputFormat::Markdown,
                                      grm::fmt::ColorMode::Never, md_t);
    TEST_ASSERT(md_t.str().contains("T\\|1"));

    std::vector<grm::fmt::MessageItem> msgs = {
        {3, 1, 0, 1700000000, "Sen|der", "Line1\nLine2", false, ""},
    };
    std::ostringstream md_m;
    grm::fmt::Formatter::print_messages(msgs, grm::fmt::OutputFormat::Markdown,
                                        grm::fmt::ColorMode::Never, md_m);
    TEST_ASSERT(md_m.str().contains("Sen\\|der"));
    TEST_ASSERT(md_m.str().contains("Line1<br>Line2"));
  }

  // Test 6: print_messages empty sender without orphaned colon & indent parity
  {
    std::vector<grm::fmt::MessageItem> msgs = {
        {42, 1, 0, 0, "", "Line1\nLine2", false, ""},
    };
    std::ostringstream plain_out;
    grm::fmt::Formatter::print_messages(msgs, grm::fmt::OutputFormat::Human,
                                        grm::fmt::ColorMode::Never, plain_out);
    TEST_ASSERT(plain_out.str().contains("(Never) Line1\n"));
    TEST_ASSERT(!plain_out.str().contains("(Never) :"));

    std::ostringstream color_out;
    grm::fmt::Formatter::print_messages(msgs, grm::fmt::OutputFormat::Human,
                                        grm::fmt::ColorMode::Always, color_out);
    TEST_ASSERT(!color_out.str().contains(": Line1"));
  }

  // Test 7: CSV escaping, --fields projection, --pretty toggle, and
  // print_mutation_result
  {
    TEST_ASSERT(grm::fmt::escape_csv_cell("plain") == "plain");
    TEST_ASSERT(grm::fmt::escape_csv_cell("a,b\"c") == "\"a,b\"\"c\"");

    std::vector<grm::fmt::ChatItem> chats = {
        {-1001, "chatTypeSupergroup", "Team, \"Alpha\"", 3, 1700000000},
    };
    std::ostringstream csv_out;
    grm::fmt::Formatter::print_chats(chats, grm::fmt::OutputFormat::Csv,
                                     grm::fmt::ColorMode::Never, csv_out, false,
                                     false, {"id", "title", "unread_count"});
    TEST_ASSERT(csv_out.str() ==
                "id,title,unread_count\n-1001,\"Team, \"\"Alpha\"\"\",3\n");

    std::ostringstream compact_json;
    grm::fmt::Formatter::print_chats(chats, grm::fmt::OutputFormat::Json,
                                     grm::fmt::ColorMode::Never, compact_json,
                                     false, false, {"id", "title"});
    TEST_ASSERT(!compact_json.str().contains("\n  \"status\""));
    TEST_ASSERT(compact_json.str().contains(
        R"({"id":-1001,"title":"Team, \"Alpha\""})"));

    std::ostringstream pretty_json;
    grm::fmt::Formatter::print_chats(chats, grm::fmt::OutputFormat::Json,
                                     grm::fmt::ColorMode::Never, pretty_json,
                                     false, true, {"id", "title"});
    TEST_ASSERT(pretty_json.str().contains("{\n  \"status\": \"success\""));

    grm::fmt::MutationResult mut;
    mut.status = "dry_run";
    mut.action = "msg.send";
    mut.dry_run = true;
    mut.message = "Would send message";
    mut.details = {{"chat_id", "-1001", true}};
    std::ostringstream mut_out;
    grm::fmt::Formatter::print_mutation_result(
        mut, grm::fmt::OutputFormat::JsonL, grm::fmt::ColorMode::Never,
        mut_out);
    TEST_ASSERT(mut_out.str().contains(R"("dry_run":true)"));
    TEST_ASSERT(mut_out.str().contains(R"("chat_id":-1001)"));
  }

  std::cout << "test_formatter passed successfully!\n";
  return 0;
}
