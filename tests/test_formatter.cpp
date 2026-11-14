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

  // Test 8: --fields deduplication, all-unknown fallback, control char
  // sanitization, and all print_* formats
  {
    std::vector<grm::fmt::ChatItem> chats = {
        {-1002, "chatTypeSupergroup", "Line1\nLine2\tTab\rCR", 5, 1700000000},
    };
    std::ostringstream dedup_json;
    grm::fmt::Formatter::print_chats(chats, grm::fmt::OutputFormat::Json,
                                     grm::fmt::ColorMode::Never, dedup_json,
                                     false, false, {"id", "id", "title", "ID"});
    TEST_ASSERT(dedup_json.str().contains(
        R"({"id":-1002,"title":"Line1\nLine2\tTab\rCR"})"));
    const auto first_id = dedup_json.str().find("\"id\":");
    TEST_ASSERT(first_id != std::string::npos);
    TEST_ASSERT(dedup_json.str().find("\"id\":", first_id + 5) ==
                std::string::npos);

    std::ostringstream unknown_fields_json;
    grm::fmt::Formatter::print_chats(
        chats, grm::fmt::OutputFormat::Json, grm::fmt::ColorMode::Never,
        unknown_fields_json, false, false, {"does_not_exist", "bogus"});
    TEST_ASSERT(unknown_fields_json.str().contains("\"title\":"));
    TEST_ASSERT(unknown_fields_json.str().contains("\"unread_count\":5"));

    std::ostringstream sanitized_table;
    grm::fmt::Formatter::print_chats(
        chats, grm::fmt::OutputFormat::Plain, grm::fmt::ColorMode::Never,
        sanitized_table, false, false, {"id", "title"});
    TEST_ASSERT(sanitized_table.str().contains("Line1 Line2 Tab CR"));
    TEST_ASSERT(!sanitized_table.str().contains("Line1\nLine2"));

    // Projected Markdown across print_topics/messages/folders/users
    std::vector<grm::fmt::TopicItem> topics = {
        {77, "Support", 12, 0, 0, 1700000000},
    };
    std::ostringstream topic_md;
    grm::fmt::Formatter::print_topics(topics, grm::fmt::OutputFormat::Markdown,
                                      grm::fmt::ColorMode::Never, topic_md,
                                      false, false, {"id", "name"});
    TEST_ASSERT(topic_md.str().contains("| TOPIC ID | NAME |"));
    TEST_ASSERT(topic_md.str().contains("| 77 | Support |"));

    std::vector<grm::fmt::MessageItem> msgs = {
        {99, -1002, 0, 1700000000, "alice", "hi", false, ""},
    };
    std::ostringstream msg_csv;
    grm::fmt::Formatter::print_messages(msgs, grm::fmt::OutputFormat::Csv,
                                        grm::fmt::ColorMode::Never, msg_csv,
                                        false, false, {"id", "sender"});
    TEST_ASSERT(msg_csv.str() == "id,sender\n99,alice\n");

    std::vector<grm::fmt::ChatFolderSummary> folders = {
        {
            3,
            "Work",
            "Folder",
            1,
            true,
            false,
            false,
            false,
            false,
            false,
            false,
            false,
            {},
            {100},
            {},
        },
    };
    std::ostringstream folder_jsonl;
    grm::fmt::Formatter::print_folders(folders, grm::fmt::OutputFormat::JsonL,
                                       grm::fmt::ColorMode::Never, folder_jsonl,
                                       false, false, {"id", "title"});
    TEST_ASSERT(folder_jsonl.str() == R"({"id":3,"title":"Work"})"
                                      "\n");

    std::vector<grm::fmt::UserItem> users = {
        {42, "Ada", "Lovelace", "ada", "", "userStatusOnline"},
    };
    std::ostringstream user_json;
    grm::fmt::Formatter::print_users(users, grm::fmt::OutputFormat::Json,
                                     grm::fmt::ColorMode::Never, user_json,
                                     false, false, {"id", "username"});
    TEST_ASSERT(user_json.str() == R"([{"id":42,"username":"ada"}])"
                                   "\n");
  }

  // Test 9: Generic Formatter::print_key_value and Formatter::print_table
  {
    const std::vector<grm::fmt::InfoField> kv = {
        {"id", "ID", "55", true},
        {"name", "Name", "Alpha", false},
        {"note", "Note", "A\nB", false},
    };
    std::ostringstream kv_json;
    grm::fmt::Formatter::print_key_value(
        kv,
        {
            .format = grm::fmt::OutputFormat::Json,
            .color_mode = grm::fmt::ColorMode::Never,
            .fields = {"id", "id", "name"},
        },
        kv_json);
    TEST_ASSERT(kv_json.str() == R"({"id":55,"name":"Alpha"})"
                                 "\n");

    std::ostringstream kv_plain;
    grm::fmt::Formatter::print_key_value(
        kv,
        {
            .format = grm::fmt::OutputFormat::Plain,
            .color_mode = grm::fmt::ColorMode::Never,
            .verbose = false,
            .pretty = false,
            .fields = {},
        },
        kv_plain);
    TEST_ASSERT(kv_plain.str().contains("id=55\n"));
    TEST_ASSERT(kv_plain.str().contains("note=A B\n"));

    std::vector<grm::fmt::InfoField> cols = {
        {"id", "ID", "", true},
        {"emoji", "EMOJI", "", false},
    };
    std::vector<std::vector<std::string>> matrix = {
        {"1", "fire\nline"},
        {"2", "star"},
    };
    std::ostringstream tbl_plain;
    grm::fmt::Formatter::print_table(
        cols, matrix,
        {
            .format = grm::fmt::OutputFormat::Plain,
            .color_mode = grm::fmt::ColorMode::Never,
            .verbose = false,
            .pretty = false,
            .fields = {},
        },
        tbl_plain);
    TEST_ASSERT(tbl_plain.str().contains("fire line"));
    TEST_ASSERT(!tbl_plain.str().contains("fire\nline"));

    std::ostringstream tbl_empty;
    grm::fmt::Formatter::print_table(
        cols, {},
        {
            .format = grm::fmt::OutputFormat::Human,
            .color_mode = grm::fmt::ColorMode::Never,
            .verbose = false,
            .pretty = false,
            .fields = {},
        },
        tbl_empty, "Nothing here");
    TEST_ASSERT(tbl_empty.str() == "Nothing here\n");
  }

  std::cout << "test_formatter passed successfully!\n";
  return 0;
}
