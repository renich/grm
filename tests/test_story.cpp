#include "grm/app.hpp"
#include "grm/cmd_story.hpp"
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

void test_period_parsing() {
  auto p1 = grm::parse_period_string("6h");
  TEST_ASSERT(p1.has_value() && *p1 == 21600);

  auto p2 = grm::parse_period_string("12h");
  TEST_ASSERT(p2.has_value() && *p2 == 43200);

  auto p3 = grm::parse_period_string("24h");
  TEST_ASSERT(p3.has_value() && *p3 == 86400);

  auto p4 = grm::parse_period_string("1d");
  TEST_ASSERT(p4.has_value() && *p4 == 86400);

  auto p5 = grm::parse_period_string("48h");
  TEST_ASSERT(p5.has_value() && *p5 == 172800);

  auto p6 = grm::parse_period_string("2d");
  TEST_ASSERT(p6.has_value() && *p6 == 172800);

  auto p_empty = grm::parse_period_string("");
  TEST_ASSERT(p_empty.has_value() && *p_empty == 86400);

  auto p_invalid = grm::parse_period_string("5h");
  TEST_ASSERT(!p_invalid.has_value());

  std::cout << "[PASS] test_period_parsing\n";
}

void test_story_post_arg_parsing() {
  {
    grm::StoryPostOptions opts;
    std::string err;
    std::vector<std::string> args = {
        "--photo",   "test.jpg",  "--caption", "Hello",
        "--privacy", "contacts",  "--period",  "12h",
        "--pinned",  "--protect", "--chat",    "12345",
    };
    bool ok = grm::parse_story_post_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.photo_path == "test.jpg");
    TEST_ASSERT(opts.video_path.empty());
    TEST_ASSERT(opts.caption == "Hello");
    TEST_ASSERT(opts.privacy == "contacts");
    TEST_ASSERT(opts.active_period == 43200);
    TEST_ASSERT(opts.is_pinned);
    TEST_ASSERT(opts.protect_content);
    TEST_ASSERT(opts.chat_id == 12345);
  }

  {
    grm::StoryPostOptions opts;
    std::string err;
    std::vector<std::string> args = {
        "--video",
        "clip.mp4",
        "--privacy",
        "close_friends",
    };
    bool ok = grm::parse_story_post_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.video_path == "clip.mp4");
    TEST_ASSERT(opts.photo_path.empty());
    TEST_ASSERT(opts.privacy == "close_friends");
    TEST_ASSERT(opts.active_period == 86400);
  }

  {
    // Both photo and video error
    grm::StoryPostOptions opts;
    std::string err;
    std::vector<std::string> args = {
        "--photo",
        "test.jpg",
        "--video",
        "test.mp4",
    };
    bool ok = grm::parse_story_post_args(args, opts, err);
    TEST_ASSERT(!ok);
    TEST_ASSERT(!err.empty());
  }

  {
    // Neither photo nor video error
    grm::StoryPostOptions opts;
    std::string err;
    std::vector<std::string> args = {"--caption", "No media"};
    bool ok = grm::parse_story_post_args(args, opts, err);
    TEST_ASSERT(!ok);
    TEST_ASSERT(!err.empty());
  }

  {
    // Invalid privacy
    grm::StoryPostOptions opts;
    std::string err;
    std::vector<std::string> args = {
        "--photo",
        "test.jpg",
        "--privacy",
        "public_only",
    };
    bool ok = grm::parse_story_post_args(args, opts, err);
    TEST_ASSERT(!ok);
  }

  std::cout << "[PASS] test_story_post_arg_parsing\n";
}

void test_story_ls_and_delete_args() {
  {
    grm::StoryListOptions opts;
    std::string err;
    std::vector<std::string> args = {"--chat", "-100123456", "--limit", "50"};
    bool ok = grm::parse_story_ls_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.chat_id == -100123456);
    TEST_ASSERT(!opts.pinned);
    TEST_ASSERT(!opts.archived);
    TEST_ASSERT(!opts.all);
  }

  {
    grm::StoryListOptions opts;
    std::string err;
    std::vector<std::string> args = {"-p", "-n", "10"};
    bool ok = grm::parse_story_ls_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.pinned);
    TEST_ASSERT(!opts.archived);
    TEST_ASSERT(!opts.all);
    TEST_ASSERT(opts.limit == 10);
  }

  {
    grm::StoryListOptions opts;
    std::string err;
    std::vector<std::string> args = {"--all", "-a"};
    bool ok = grm::parse_story_ls_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.all);
    TEST_ASSERT(opts.archived);
  }

  {
    grm::StoryEditOptions opts;
    std::string err;
    std::vector<std::string> args = {
        "--story-id",    "42",     "--caption", "New Caption", "--photo",
        "/tmp/test.jpg", "--chat", "98765",
    };
    bool ok = grm::parse_story_edit_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.story_id == 42);
    TEST_ASSERT(opts.caption == "New Caption");
    TEST_ASSERT(opts.has_caption);
    TEST_ASSERT(opts.photo_path == "/tmp/test.jpg");
    TEST_ASSERT(opts.chat_id == 98765);
  }

  {
    // Missing story ID
    grm::StoryEditOptions opts;
    std::string err;
    std::vector<std::string> args = {"--caption", "New Caption"};
    bool ok = grm::parse_story_edit_args(args, opts, err);
    TEST_ASSERT(!ok);
  }

  {
    // Missing edit payload
    grm::StoryEditOptions opts;
    std::string err;
    std::vector<std::string> args = {"--story-id", "42"};
    bool ok = grm::parse_story_edit_args(args, opts, err);
    TEST_ASSERT(!ok);
  }

  {
    grm::StoryDeleteOptions opts;
    std::string err;
    std::vector<std::string> args = {"--story-id", "42", "--chat", "98765"};
    bool ok = grm::parse_story_delete_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.story_id == 42);
    TEST_ASSERT(opts.chat_id == 98765);
  }

  {
    // Missing story ID
    grm::StoryDeleteOptions opts;
    std::string err;
    std::vector<std::string> args = {"--chat", "98765"};
    bool ok = grm::parse_story_delete_args(args, opts, err);
    TEST_ASSERT(!ok);
  }

  std::cout << "[PASS] test_story_ls_and_delete_args\n";
}

void test_story_json_builders() {
  grm::StoryPostOptions opts;
  opts.photo_path = "/tmp/image.png";
  opts.caption = "Test Caption";
  opts.privacy = "everyone";
  opts.active_period = 86400;
  opts.is_pinned = false;
  opts.protect_content = true;

  std::string caption_json =
      R"({"@type":"formattedText","text":"Test Caption","entities":[]})";
  std::string post_json =
      grm::build_post_story_json(opts, 112233, caption_json);

  auto parsed = grm::JsonValue::parse(post_json);
  if (!parsed.has_value()) {
    TEST_ASSERT(false);
    return;
  }
  TEST_ASSERT(parsed->get_int("chat_id").value_or(0) == 112233);
  TEST_ASSERT(parsed->get_int("active_period").value_or(0) == 86400);
  TEST_ASSERT(parsed->get_bool("protect_content").value_or(false));
  TEST_ASSERT(!parsed->get_bool("is_posted_to_chat_page").value_or(true));

  auto privacy_obj = parsed->get_object("privacy_settings");
  if (!privacy_obj.has_value()) {
    TEST_ASSERT(false);
    return;
  }
  TEST_ASSERT(privacy_obj->get_string("@type").value_or("") ==
              "storyPrivacySettingsEveryone");

  auto content_obj = parsed->get_object("content");
  if (!content_obj.has_value()) {
    TEST_ASSERT(false);
    return;
  }
  TEST_ASSERT(content_obj->get_string("@type").value_or("") ==
              "inputStoryContentPhoto");

  // Test build_edit_story_json
  grm::StoryEditOptions edit_opts;
  edit_opts.story_id = 42;
  edit_opts.caption = "Updated Caption";
  edit_opts.has_caption = true;
  std::string edit_caption_json =
      R"({"@type":"formattedText","text":"Updated Caption","entities":[]})";
  std::string edit_json =
      grm::build_edit_story_json(112233, 42, edit_opts, edit_caption_json);
  auto parsed_edit = grm::JsonValue::parse(edit_json);
  TEST_ASSERT(parsed_edit.has_value());
  TEST_ASSERT(parsed_edit->get_int("story_poster_chat_id").value_or(0) ==
              112233);
  TEST_ASSERT(parsed_edit->get_int("story_id").value_or(0) == 42);

  std::string del_json = grm::build_delete_story_json(112233, 42);
  auto parsed_del = grm::JsonValue::parse(del_json);
  if (!parsed_del.has_value()) {
    TEST_ASSERT(false);
    return;
  }
  TEST_ASSERT(parsed_del->get_int("story_poster_chat_id").value_or(0) ==
              112233);
  TEST_ASSERT(parsed_del->get_int("story_id").value_or(0) == 42);

  std::cout << "[PASS] test_story_json_builders\n";
}

void test_story_info_and_viewers_args() {
  {
    grm::StoryInfoOptions opts;
    std::string err;
    std::vector<std::string> args = {"--story-id", "101", "-C", "12345"};
    bool ok = grm::parse_story_info_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.story_id == 101);
    TEST_ASSERT(opts.chat_id == 12345);
  }

  {
    grm::StoryInfoOptions opts;
    std::string err;
    std::vector<std::string> args = {"102"};
    bool ok = grm::parse_story_info_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.story_id == 102);
  }

  {
    grm::StoryViewersOptions opts;
    std::string err;
    std::vector<std::string> args = {
        "--story-id", "101", "--limit", "25", "--query", "alice",
    };
    bool ok = grm::parse_story_viewers_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.story_id == 101);
    TEST_ASSERT(opts.limit == 25);
    TEST_ASSERT(opts.query == "alice");
  }

  {
    // --chat is rejected on story viewers (TDLib getStoryInteractions only
    // supports personal stories)
    grm::StoryViewersOptions opts;
    std::string err;
    std::vector<std::string> args = {"--story-id", "101", "-C", "12345"};
    bool ok = grm::parse_story_viewers_args(args, opts, err);
    TEST_ASSERT(!ok);
    TEST_ASSERT(!err.empty());
  }

  std::cout << "[PASS] test_story_info_and_viewers_args\n";
}

void test_story_pin_react_privacy_args() {
  {
    grm::StoryPinOptions opts;
    std::string err;
    std::vector<std::string> args = {"--story-id", "55", "-C", "777"};
    bool ok = grm::parse_story_pin_args(args, opts, err, true);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.story_id == 55);
    TEST_ASSERT(opts.chat_id == 777);
    TEST_ASSERT(opts.is_pinned);
  }

  {
    grm::StoryPinOptions opts;
    std::string err;
    std::vector<std::string> args = {"55"};
    bool ok = grm::parse_story_pin_args(args, opts, err, false);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.story_id == 55);
    TEST_ASSERT(!opts.is_pinned);
  }

  {
    grm::StoryReactOptions opts;
    std::string err;
    std::vector<std::string> args = {
        "--story-id", "55", "--emoji", "🔥", "-C", "777",
    };
    bool ok = grm::parse_story_react_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.story_id == 55);
    TEST_ASSERT(opts.emoji == "🔥");
    TEST_ASSERT(opts.chat_id == 777);
  }

  {
    grm::StoryPrivacyOptions opts;
    std::string err;
    std::vector<std::string> args = {
        "--story-id",
        "55",
        "--privacy",
        "close_friends",
    };
    bool ok = grm::parse_story_privacy_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.story_id == 55);
    TEST_ASSERT(opts.privacy == "close_friends");
  }

  std::cout << "[PASS] test_story_pin_react_privacy_args\n";
}

void test_story_stickers_and_actions_json() {
  // Test story areas in post
  grm::StoryPostOptions opts;
  opts.photo_path = "/tmp/img.png";
  opts.link_url = "https://gitlab.com/renich/grm";
  opts.reaction_emoji = "🚀";
  std::string post_json = grm::build_post_story_json(opts, 999, "");
  auto parsed_post = grm::JsonValue::parse(post_json);
  TEST_ASSERT(parsed_post.has_value());
  if (parsed_post) {
    auto areas_obj = parsed_post->get_object("areas");
    TEST_ASSERT(areas_obj.has_value());
    if (areas_obj) {
      auto areas_arr = areas_obj->get_array("areas");
      TEST_ASSERT(areas_arr.size() == 2);
    }
  }

  // Test toggle pin JSON
  std::string pin_json =
      grm::build_toggle_story_is_posted_to_chat_page_json(999, 42, true);
  auto parsed_pin = grm::JsonValue::parse(pin_json);
  TEST_ASSERT(parsed_pin.has_value());
  if (parsed_pin) {
    TEST_ASSERT(parsed_pin->get_bool("is_posted_to_chat_page").value_or(false));
  }

  // Test set reaction JSON
  std::string react_json = grm::build_set_story_reaction_json(999, 42, "🔥");
  auto parsed_react = grm::JsonValue::parse(react_json);
  TEST_ASSERT(parsed_react.has_value());
  if (parsed_react) {
    auto rx_obj = parsed_react->get_object("reaction_type");
    TEST_ASSERT(rx_obj.has_value());
    if (rx_obj) {
      TEST_ASSERT(rx_obj->get_string("emoji").value_or("") == "🔥");
    }
  }

  // Test video post JSON
  grm::StoryPostOptions vid_opts;
  vid_opts.video_path = "/tmp/clip.mp4";
  vid_opts.privacy = "close_friends";
  vid_opts.active_period = 43200;
  std::string vid_json = grm::build_post_story_json(vid_opts, 123, "");
  auto parsed_vid = grm::JsonValue::parse(vid_json);
  TEST_ASSERT(parsed_vid.has_value());
  if (parsed_vid) {
    auto vid_content = parsed_vid->get_object("content");
    TEST_ASSERT(vid_content.has_value());
    if (vid_content) {
      TEST_ASSERT(vid_content->get_string("@type").value_or("") ==
                  "inputStoryContentVideo");
    }
    auto vid_priv = parsed_vid->get_object("privacy_settings");
    TEST_ASSERT(vid_priv.has_value());
    if (vid_priv) {
      TEST_ASSERT(vid_priv->get_string("@type").value_or("") ==
                  "storyPrivacySettingsCloseFriends");
    }
  }

  // Test video edit JSON
  grm::StoryEditOptions edit_vid_opts;
  edit_vid_opts.video_path = "/tmp/clip2.mp4";
  std::string edit_vid_json =
      grm::build_edit_story_json(123, 77, edit_vid_opts, "");
  auto parsed_edit_vid = grm::JsonValue::parse(edit_vid_json);
  TEST_ASSERT(parsed_edit_vid.has_value());
  if (parsed_edit_vid) {
    auto edit_vid_content = parsed_edit_vid->get_object("content");
    TEST_ASSERT(edit_vid_content.has_value());
    if (edit_vid_content) {
      TEST_ASSERT(edit_vid_content->get_string("@type").value_or("") ==
                  "inputStoryContentVideo");
    }
  }

  // Test clear reaction JSON
  std::string clear_rx_json = grm::build_set_story_reaction_json(999, 42, "");
  auto parsed_clear_rx = grm::JsonValue::parse(clear_rx_json);
  TEST_ASSERT(parsed_clear_rx.has_value());
  if (parsed_clear_rx) {
    TEST_ASSERT(parsed_clear_rx->get_object("reaction_type") == std::nullopt);
  }

  std::cout << "[PASS] test_story_stickers_and_actions_json\n";
}

void test_story_equals_flag_parsing() {
  {
    grm::StoryPostOptions opts;
    std::string err;
    std::vector<std::string> args = {
        "--photo=/tmp/pic.jpg",
        "--caption=hello",
        "--link=https://example.com",
        "--reaction=🔥",
        "--privacy=contacts",
        "--period=2d",
        "--chat=12345",
    };
    bool ok = grm::parse_story_post_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.photo_path == "/tmp/pic.jpg");
    TEST_ASSERT(opts.caption == "hello");
    TEST_ASSERT(opts.link_url == "https://example.com");
    TEST_ASSERT(opts.reaction_emoji == "🔥");
    TEST_ASSERT(opts.privacy == "contacts");
    TEST_ASSERT(opts.active_period == 172800);
    TEST_ASSERT(opts.chat_id == 12345);
  }

  {
    grm::StoryEditOptions opts;
    std::string err;
    std::vector<std::string> args = {
        "--story-id=88",  "--video=/tmp/vid.mp4",
        "--caption=edit", "--link=https://example.com",
        "--reaction=🚀",  "--chat=99",
    };
    bool ok = grm::parse_story_edit_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.story_id == 88);
    TEST_ASSERT(opts.video_path == "/tmp/vid.mp4");
    TEST_ASSERT(opts.caption == "edit");
    TEST_ASSERT(opts.has_caption);
    TEST_ASSERT(opts.link_url == "https://example.com");
    TEST_ASSERT(opts.reaction_emoji == "🚀");
    TEST_ASSERT(opts.has_areas);
    TEST_ASSERT(opts.chat_id == 99);
  }

  {
    grm::StoryListOptions opts;
    std::string err;
    std::vector<std::string> args = {"--chat=777", "--limit=30"};
    bool ok = grm::parse_story_ls_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.chat_id == 777);
    TEST_ASSERT(opts.limit == 30);
  }

  {
    grm::StoryViewersOptions opts;
    std::string err;
    std::vector<std::string> args = {
        "--story-id=10",
        "--query=bob",
        "--limit=15",
    };
    bool ok = grm::parse_story_viewers_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.story_id == 10);
    TEST_ASSERT(opts.query == "bob");
    TEST_ASSERT(opts.limit == 15);
  }

  {
    grm::StoryViewersOptions opts;
    std::string err;
    std::vector<std::string> args = {"--story-id=10", "--chat=55"};
    bool ok = grm::parse_story_viewers_args(args, opts, err);
    TEST_ASSERT(!ok);
    TEST_ASSERT(!err.empty());
  }

  {
    grm::StoryPinOptions opts;
    std::string err;
    std::vector<std::string> args = {"--story-id=20", "--chat=33"};
    bool ok = grm::parse_story_pin_args(args, opts, err, true);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.story_id == 20);
    TEST_ASSERT(opts.chat_id == 33);
  }

  {
    grm::StoryReactOptions opts;
    std::string err;
    std::vector<std::string> args = {"--story-id=25", "--emoji=❤️", "--chat=44"};
    bool ok = grm::parse_story_react_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.story_id == 25);
    TEST_ASSERT(opts.emoji == "❤️");
    TEST_ASSERT(opts.chat_id == 44);
  }

  {
    grm::StoryPrivacyOptions opts;
    std::string err;
    std::vector<std::string> args = {"--story-id=30", "--privacy=contacts"};
    bool ok = grm::parse_story_privacy_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.story_id == 30);
    TEST_ASSERT(opts.privacy == "contacts");
  }

  {
    grm::StoryPrivacyOptions opts;
    std::string err;
    std::vector<std::string> args = {
        "--story-id=30",
        "--privacy=contacts",
        "--chat=66",
    };
    bool ok = grm::parse_story_privacy_args(args, opts, err);
    TEST_ASSERT(!ok);
    TEST_ASSERT(!err.empty());
  }

  std::cout << "[PASS] test_story_equals_flag_parsing\n";
}

void test_caption_sanitization_and_truncation() {
  // Test sanitization of newlines and extra whitespace
  {
    std::string raw = "¡¡Desayuno de campeones!!\n\n¿P...";
    std::string sanitized = grm::sanitize_single_line_caption(raw);
    TEST_ASSERT(sanitized == "¡¡Desayuno de campeones!! ¿P...");
    TEST_ASSERT(!sanitized.contains('\n'));
  }

  {
    std::string raw = "1 mes de StarLink gratis: \nhttps://example.com";
    std::string sanitized = grm::sanitize_single_line_caption(raw);
    TEST_ASSERT(sanitized == "1 mes de StarLink gratis: https://example.com");
    TEST_ASSERT(!sanitized.contains('\n'));
  }

  {
    std::string raw = "\t\n  Leading and trailing   spaces  \r\n";
    std::string sanitized = grm::sanitize_single_line_caption(raw);
    TEST_ASSERT(sanitized == "Leading and trailing spaces");
  }

  // Test UTF-8 safe truncation
  {
    std::string short_txt = "Short caption";
    TEST_ASSERT(grm::truncate_utf8(short_txt, 32) == "Short caption");
  }

  {
    std::string utf8_text =
        "🥑 Cítricos y Frutas: Precios y Ofertas de la Semana";
    std::string truncated = grm::truncate_utf8(utf8_text, 32);
    TEST_ASSERT(truncated.ends_with("..."));
    TEST_ASSERT(!truncated.empty());
  }

  {
    std::string accents = "Aquí con el grupo de Astronomía en el observatorio";
    std::string truncated = grm::truncate_utf8(accents, 32);
    TEST_ASSERT(truncated.ends_with("..."));
    TEST_ASSERT(truncated.starts_with("Aquí con el grupo de Astronom"));
  }

  std::cout << "[PASS] test_caption_sanitization_and_truncation\n";
}

void test_story_post_file_arg_parsing() {
  {
    grm::StoryPostOptions opts;
    std::string err;
    std::vector<std::string> args = {
        "--file", "/tmp/image.png", "--caption", "Hello", "--period", "24h",
    };
    bool ok = grm::parse_story_post_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.photo_path == "/tmp/image.png");
    TEST_ASSERT(opts.video_path.empty());
    TEST_ASSERT(opts.caption == "Hello");
    TEST_ASSERT(opts.active_period == 86400);
  }

  {
    grm::StoryPostOptions opts;
    std::string err;
    std::vector<std::string> args = {
        "-f",
        "/tmp/video.mp4",
        "--caption",
        "Clip",
    };
    bool ok = grm::parse_story_post_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.video_path == "/tmp/video.mp4");
    TEST_ASSERT(opts.photo_path.empty());
    TEST_ASSERT(opts.caption == "Clip");
  }

  {
    grm::StoryPostOptions opts;
    std::string err;
    std::vector<std::string> args = {"--file=/tmp/animation.webm"};
    bool ok = grm::parse_story_post_args(args, opts, err);
    TEST_ASSERT(ok);
    TEST_ASSERT(opts.video_path == "/tmp/animation.webm");
    TEST_ASSERT(opts.photo_path.empty());
  }

  std::cout << "[PASS] test_story_post_file_arg_parsing\n";
}

void test_process_story_send_update() {
  // 1. Standard updateStoryPostSucceeded matching provisional ID
  {
    grm::StorySendState state;
    state.temp_story_id = 2000000000;
    state.chat_id = 1323540396;

    std::string update_json = R"({
      "@type": "updateStoryPostSucceeded",
      "old_story_id": 2000000000,
      "story": {
        "@type": "story",
        "id": 36,
        "poster_chat_id": 1323540396,
        "is_being_posted": false
      }
    })";

    auto parsed = grm::JsonValue::parse(update_json);
    TEST_ASSERT(parsed.has_value());
    bool handled = grm::process_story_send_update(state, *parsed);
    TEST_ASSERT(handled);
    TEST_ASSERT(state.completed);
    TEST_ASSERT(!state.failed);
    TEST_ASSERT(state.final_story_id == 36);
  }

  // 2. Legacy updateStorySendSucceeded with sender_chat_id
  {
    grm::StorySendState state;
    state.temp_story_id = 2000000000;
    state.chat_id = 1323540396;

    std::string update_json = R"({
      "@type": "updateStorySendSucceeded",
      "old_story_id": 2000000000,
      "story": {
        "@type": "story",
        "id": 42,
        "sender_chat_id": 1323540396,
        "is_being_posted": false
      }
    })";

    auto parsed = grm::JsonValue::parse(update_json);
    TEST_ASSERT(parsed.has_value());
    bool handled = grm::process_story_send_update(state, *parsed);
    TEST_ASSERT(handled);
    TEST_ASSERT(state.completed);
    TEST_ASSERT(!state.failed);
    TEST_ASSERT(state.final_story_id == 42);
  }

  // 3. Early arrival of updateStoryPostSucceeded before temp_story_id is set
  {
    grm::StorySendState state;
    state.temp_story_id = 0;
    state.chat_id = 1323540396;

    std::string update_json = R"({
      "@type": "updateStoryPostSucceeded",
      "old_story_id": 2000000000,
      "story": {
        "@type": "story",
        "id": 55,
        "poster_chat_id": 1323540396,
        "is_being_posted": false
      }
    })";

    auto parsed = grm::JsonValue::parse(update_json);
    TEST_ASSERT(parsed.has_value());
    grm::process_story_send_update(state, *parsed);
    // Should be cached in early_succeeded
    TEST_ASSERT(!state.completed);
    TEST_ASSERT(state.early_succeeded.contains(2000000000));
    TEST_ASSERT(state.early_succeeded[2000000000].first == 55);

    // Simulate postStory return and assignment
    state.temp_story_id = 2000000000;
    if (auto it = state.early_succeeded.find(state.temp_story_id);
        it != state.early_succeeded.end()) {
      state.final_story_id = it->second.first;
      state.final_story_json = it->second.second;
      state.completed = true;
    }
    TEST_ASSERT(state.completed);
    TEST_ASSERT(state.final_story_id == 55);
  }

  // 4. updateStoryPostFailed handling
  {
    grm::StorySendState state;
    state.temp_story_id = 2000000000;
    state.chat_id = 1323540396;

    std::string update_json = R"({
      "@type": "updateStoryPostFailed",
      "story": {
        "@type": "story",
        "id": 2000000000,
        "poster_chat_id": 1323540396
      },
      "error": {
        "@type": "error",
        "code": 400,
        "message": "PHOTO_INVALID"
      }
    })";

    auto parsed = grm::JsonValue::parse(update_json);
    TEST_ASSERT(parsed.has_value());
    bool handled = grm::process_story_send_update(state, *parsed);
    TEST_ASSERT(handled);
    TEST_ASSERT(state.failed);
    TEST_ASSERT(!state.completed);
    TEST_ASSERT(state.error_message.contains("PHOTO_INVALID"));
  }

  // 5. updateStory transition from is_being_posted = true to false
  {
    grm::StorySendState state;
    state.temp_story_id = 2000000000;
    state.chat_id = 1323540396;

    std::string update_json = R"({
      "@type": "updateStory",
      "story": {
        "@type": "story",
        "id": 2000000000,
        "poster_chat_id": 1323540396,
        "is_being_posted": false,
        "is_being_edited": false
      }
    })";

    auto parsed = grm::JsonValue::parse(update_json);
    TEST_ASSERT(parsed.has_value());
    bool handled = grm::process_story_send_update(state, *parsed);
    TEST_ASSERT(handled);
    TEST_ASSERT(state.completed);
    TEST_ASSERT(state.final_story_id == 2000000000);
  }

  // 6. updateStoryDeleted
  {
    grm::StorySendState state;
    state.temp_story_id = 2000000000;
    state.chat_id = 1323540396;

    std::string update_json = R"({
      "@type": "updateStoryDeleted",
      "story_poster_chat_id": 1323540396,
      "story_id": 2000000000
    })";

    auto parsed = grm::JsonValue::parse(update_json);
    TEST_ASSERT(parsed.has_value());
    bool handled = grm::process_story_send_update(state, *parsed);
    TEST_ASSERT(handled);
    TEST_ASSERT(state.failed);
    TEST_ASSERT(state.error_message.contains("canceled or deleted"));
  }

  std::cout << "[PASS] test_process_story_send_update\n";
}

void test_story_validation_edge_cases() {
  // 1. story edit rejects --link/--reaction when no --photo/--video is given
  {
    grm::StoryEditOptions opts;
    std::string err;
    std::vector<std::string> args = {
        "--story-id",
        "42",
        "--link",
        "https://example.com",
    };
    bool ok = grm::parse_story_edit_args(args, opts, err);
    TEST_ASSERT(!ok);
    TEST_ASSERT(!err.empty());
  }
  {
    grm::StoryEditOptions opts;
    std::string err;
    std::vector<std::string> args = {"--story-id", "42", "--reaction", "🔥"};
    bool ok = grm::parse_story_edit_args(args, opts, err);
    TEST_ASSERT(!ok);
    TEST_ASSERT(!err.empty());
  }

  // 2. story post rejects --photo combined with video --file
  {
    grm::StoryPostOptions opts;
    std::string err;
    std::vector<std::string> args = {
        "--photo",
        "/tmp/a.jpg",
        "--file",
        "/tmp/b.mp4",
    };
    bool ok = grm::parse_story_post_args(args, opts, err);
    TEST_ASSERT(!ok);
    TEST_ASSERT(!err.empty());
  }

  // 3. Invalid --limit <= 0 and --story-id <= 0 across subcommands
  {
    grm::StoryListOptions opts;
    std::string err;
    TEST_ASSERT(!grm::parse_story_ls_args({"--limit", "0"}, opts, err));
    TEST_ASSERT(!grm::parse_story_ls_args({"--limit", "-3"}, opts, err));
    TEST_ASSERT(!grm::parse_story_ls_args({"--limit=0"}, opts, err));
  }
  {
    grm::StoryViewersOptions opts;
    std::string err;
    TEST_ASSERT(!grm::parse_story_viewers_args({"--story-id", "0"}, opts, err));
    TEST_ASSERT(
        !grm::parse_story_viewers_args({"--story-id", "-1"}, opts, err));
    TEST_ASSERT(!grm::parse_story_viewers_args(
        {"--story-id", "10", "--limit", "0"}, opts, err));
    TEST_ASSERT(!grm::parse_story_viewers_args(
        {"--story-id", "10", "--limit", "-5"}, opts, err));
  }
  {
    grm::StoryDeleteOptions opts;
    std::string err;
    TEST_ASSERT(!grm::parse_story_delete_args({"--story-id", "0"}, opts, err));
    TEST_ASSERT(!grm::parse_story_delete_args({"-5"}, opts, err));
  }
  {
    grm::StoryInfoOptions opts;
    std::string err;
    TEST_ASSERT(!grm::parse_story_info_args({"--story-id=0"}, opts, err));
  }

  // 4. Truncated flags missing argument values
  {
    grm::StoryPostOptions opts;
    std::string err;
    TEST_ASSERT(!grm::parse_story_post_args({"--photo"}, opts, err));
    TEST_ASSERT(!grm::parse_story_post_args({"--file"}, opts, err));
    TEST_ASSERT(!grm::parse_story_post_args({"--caption"}, opts, err));
  }
  {
    grm::StoryEditOptions opts;
    std::string err;
    TEST_ASSERT(!grm::parse_story_edit_args({"--story-id"}, opts, err));
    TEST_ASSERT(
        !grm::parse_story_edit_args({"--story-id", "5", "--photo"}, opts, err));
  }
  {
    grm::StoryListOptions opts;
    std::string err;
    TEST_ASSERT(!grm::parse_story_ls_args({"--limit"}, opts, err));
    TEST_ASSERT(!grm::parse_story_ls_args({"--chat"}, opts, err));
  }
  {
    grm::StoryViewersOptions opts;
    std::string err;
    TEST_ASSERT(!grm::parse_story_viewers_args({"--story-id"}, opts, err));
    TEST_ASSERT(!grm::parse_story_viewers_args({"10", "--query"}, opts, err));
  }
  {
    grm::StoryReactOptions opts;
    std::string err;
    TEST_ASSERT(!grm::parse_story_react_args({"10", "--emoji"}, opts, err));
  }

  std::cout << "[PASS] test_story_validation_edge_cases\n";
}

struct StoryCoutCapture {
  std::ostringstream buf;
  std::streambuf *orig{nullptr};
  StoryCoutCapture() : orig(std::cout.rdbuf(buf.rdbuf())) {}
  ~StoryCoutCapture() { std::cout.rdbuf(orig); }
  StoryCoutCapture(const StoryCoutCapture &) = delete;
  StoryCoutCapture &operator=(const StoryCoutCapture &) = delete;
  StoryCoutCapture(StoryCoutCapture &&) = delete;
  StoryCoutCapture &operator=(StoryCoutCapture &&) = delete;
};

static std::string run_story_dry_json(const std::vector<std::string> &args) {
  grm::Config cfg;
  grm::CliOptions opts;
  opts.format = grm::fmt::OutputFormat::Json;
  opts.dry_run = true;
  grm::App app(cfg, opts);

  StoryCoutCapture cap;
  auto res = app.run(args);
  TEST_ASSERT(res.has_value() && *res == 0);
  TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Ok);
  return cap.buf.str();
}

void test_story_parse_mode_and_dry_run() {
  {
    grm::Config cfg;
    grm::App app(cfg);
    auto r1 =
        app.run({"story", "post", "--photo", "a.jpg", "--parse-mode", "rst"});
    TEST_ASSERT(!r1.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);

    auto r2 =
        app.run({"story", "edit", "10", "--caption", "hi", "--parse-mode"});
    TEST_ASSERT(!r2.has_value());
    TEST_ASSERT(app.last_exit_code() == grm::ExitCode::Usage);
  }
  {
    auto out = run_story_dry_json({
        "story",
        "post",
        "--photo",
        "clip.jpg",
        "--caption",
        "**hi**",
        "--parse-mode",
        "markdown",
    });
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("status").value_or("") == "dry_run");
    TEST_ASSERT(j->get_string("action").value_or("") == "story.post");
    TEST_ASSERT(j->get_string("parse_mode").value_or("") == "markdown");
  }
  {
    auto out = run_story_dry_json(
        {"story", "edit", "-s", "42", "-c", "<b>new</b>", "--parse-mode=html"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "story.edit");
    TEST_ASSERT(j->get_string("parse_mode").value_or("") == "html");
    TEST_ASSERT(j->get_int("story_id").value_or(0) == 42);
  }
  {
    auto out = run_story_dry_json({"story", "delete", "42"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "story.delete");
  }
  {
    auto out = run_story_dry_json({"story", "pin", "42"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "story.pin");
  }
  {
    auto out = run_story_dry_json({"story", "unpin", "42"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "story.unpin");
  }
  {
    auto out = run_story_dry_json({"story", "react", "42", "-e", "🔥"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "story.react");
  }
  {
    auto out =
        run_story_dry_json({"story", "privacy", "42", "--privacy", "contacts"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "story.privacy");
  }
  {
    auto out = run_story_dry_json({"story", "stealth"});
    auto j = grm::JsonValue::parse(out);
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("action").value_or("") == "story.stealth");
  }
  std::cout << "[PASS] test_story_parse_mode_and_dry_run\n";
}

static void test_story_shared_helpers_and_payloads() {
  // Active stories JSON builder
  auto active_j =
      grm::JsonValue::parse(grm::build_get_chat_active_stories_json(-10012345));
  TEST_ASSERT(active_j.has_value());
  TEST_ASSERT(active_j->get_string("@type").value_or("") ==
              "getChatActiveStories");
  TEST_ASSERT(active_j->get_int("chat_id").value_or(0) == -10012345);

  // Privacy settings payload delegation
  for (const auto &pair : std::vector<std::pair<std::string, std::string>>{
           {"contacts", "storyPrivacySettingsContacts"},
           {"close_friends", "storyPrivacySettingsCloseFriends"},
           {"everyone", "storyPrivacySettingsEveryone"},
       }) {
    auto pj = grm::JsonValue::parse(
        grm::build_set_story_privacy_settings_json(77, pair.first));
    TEST_ASSERT(pj.has_value());
    TEST_ASSERT(pj->get_string("@type").value_or("") ==
                "setStoryPrivacySettings");
    TEST_ASSERT(pj->get_int("story_id").value_or(0) == 77);
    auto priv = pj->get_object("privacy_settings");
    if (!priv.has_value()) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(priv->get_string("@type").value_or("") == pair.second);
  }

  // Case-insensitive extension detection via assign_story_media_from_file
  {
    grm::StoryPostOptions opts;
    std::string err;
    TEST_ASSERT(
        grm::parse_story_post_args({"--file", "/tmp/clip.MP4"}, opts, err));
    TEST_ASSERT(opts.video_path == "/tmp/clip.MP4");
    TEST_ASSERT(opts.photo_path.empty());
  }
  {
    grm::StoryPostOptions opts;
    std::string err;
    TEST_ASSERT(
        grm::parse_story_post_args({"--file=/tmp/clip.MOV"}, opts, err));
    TEST_ASSERT(opts.video_path == "/tmp/clip.MOV");
    TEST_ASSERT(opts.photo_path.empty());
  }
  {
    grm::StoryPostOptions opts;
    std::string err;
    TEST_ASSERT(grm::parse_story_post_args({"--file=/tmp/pic.PNG"}, opts, err));
    TEST_ASSERT(opts.photo_path == "/tmp/pic.PNG");
    TEST_ASSERT(opts.video_path.empty());
  }

  // Shared StoryTargetIdArgs parity between parse_story_delete_args and
  // parse_story_info_args
  {
    grm::StoryDeleteOptions del_opts;
    grm::StoryInfoOptions info_opts;
    std::string err1;
    std::string err2;
    TEST_ASSERT(
        grm::parse_story_delete_args({"-C", "-10099", "42"}, del_opts, err1));
    TEST_ASSERT(
        grm::parse_story_info_args({"--chat=-10099", "42"}, info_opts, err2));
    TEST_ASSERT(del_opts.chat_id == -10099 && del_opts.story_id == 42);
    TEST_ASSERT(info_opts.chat_id == -10099 && info_opts.story_id == 42);
  }
  std::cout << "[PASS] test_story_shared_helpers_and_payloads\n";
}

static grm::AdminRuntime
make_mock_story_runtime(const grm::Config &cfg, const grm::CliOptions &opts,
                        std::vector<int64_t> *loaded_chats = nullptr) {
  return grm::AdminRuntime{
      .client = nullptr,
      .config = &cfg,
      .options = &opts,
      .ensure_authenticated = []
      -> std::expected<grm::TdClient *, grm::AdminError> { return nullptr; },
      .ensure_chat_loaded =
          [loaded_chats](int64_t chat_id) {
            if (loaded_chats != nullptr) {
              loaded_chats->push_back(chat_id);
            }
          },
      .print_help = [](std::string_view, std::string_view) {},
      .read_password =
          [](std::string_view) -> std::expected<std::string, grm::AdminError> {
        return std::string{};
      },
      .resolve_sender_info =
          [](const grm::JsonValue &) { return grm::SenderInfo{}; },
      .lookup_community = nullptr,
  };
}

// Regression test for GitHub #5: single-shot story delete, viewers, pin,
// unpin, react, and privacy must warm the target story in TDLib before
// issuing the story RPC, falling back to chat story listings if initial
// getStory misses, while --dry-run issues zero RPCs.
static void test_story_cold_cache_prewarming() {
  grm::Config cfg;
  grm::CliOptions json_opts;
  json_opts.format = grm::fmt::OutputFormat::Json;

  auto run_cold_case = [&](auto fn, bool require_list_fallback,
                           std::string_view expected_final_method) {
    std::vector<int64_t> loaded_chats;
    grm::AdminRuntime rt =
        make_mock_story_runtime(cfg, json_opts, &loaded_chats);
    bool story_warmed = false;
    bool list_warmed = false;
    std::vector<std::string> methods;

    grm::admin_detail::ScopedRpcOverride rpc([&](const std::string &method,
                                                 std::string_view payload,
                                                 double)
                                                 -> std::expected<
                                                     grm::JsonValue,
                                                     std::string> {
      methods.push_back(method);
      if (method == "getMe") {
        return *grm::JsonValue::parse(R"({"@type":"user","id":1323540396})");
      }
      if (method == "getChatActiveStories" ||
          method == "getChatPostedToChatPageStories" ||
          method == "getChatArchivedStories") {
        list_warmed = true;
        return *grm::JsonValue::parse(R"({"@type":"stories","stories":[]})");
      }
      if (method == "getStory") {
        auto req = grm::JsonValue::parse(payload);
        const bool valid =
            req && req->get_int("story_id").value_or(0) == 128 &&
            req->get_int("story_poster_chat_id").value_or(0) != 0;
        if (valid && (!require_list_fallback || list_warmed)) {
          story_warmed = true;
          return *grm::JsonValue::parse(
              R"({"@type":"story","id":128,"poster_chat_id":1323540396})");
        }
        return *grm::JsonValue::parse(
            R"({"@type":"error","code":400,"message":"Story not found"})");
      }
      if (!story_warmed) {
        return *grm::JsonValue::parse(
            R"({"@type":"error","code":400,"message":"Story not found"})");
      }
      if (method == "getStoryInteractions") {
        return *grm::JsonValue::parse(
            R"({"@type":"storyInteractions","total_count":0,"interactions":[]})");
      }
      return *grm::JsonValue::parse(R"({"@type":"ok"})");
    });

    StoryCoutCapture cap;
    auto res = fn(rt);
    TEST_ASSERT(res.has_value() && *res == 0);
    TEST_ASSERT(story_warmed);
    TEST_ASSERT(!loaded_chats.empty());
    TEST_ASSERT(!methods.empty() && methods.back() == expected_final_method);
    if (require_list_fallback) {
      TEST_ASSERT(list_warmed);
    }
  };

  // Direct getStory warming across all single-story operations.
  run_cold_case(
      [](grm::AdminRuntime &rt) {
        return grm::execute_story_delete(
            rt, grm::StoryDeleteOptions{.story_id = 128, .chat_id = 0});
      },
      false, "deleteStory");
  run_cold_case(
      [](grm::AdminRuntime &rt) {
        return grm::execute_story_delete(
            rt, grm::StoryDeleteOptions{.story_id = 128, .chat_id = -100555});
      },
      false, "deleteStory");
  run_cold_case(
      [](grm::AdminRuntime &rt) {
        return grm::execute_story_viewers(rt, grm::StoryViewersOptions{
                                                  .story_id = 128,
                                                  .chat_id = 0,
                                                  .limit = 50,
                                                  .query = "",
                                              });
      },
      false, "getStoryInteractions");
  run_cold_case(
      [](grm::AdminRuntime &rt) {
        return grm::execute_story_pin(rt, grm::StoryPinOptions{
                                              .story_id = 128,
                                              .chat_id = 0,
                                              .is_pinned = true,
                                          });
      },
      false, "toggleStoryIsPostedToChatPage");
  run_cold_case(
      [](grm::AdminRuntime &rt) {
        return grm::execute_story_pin(rt, grm::StoryPinOptions{
                                              .story_id = 128,
                                              .chat_id = 0,
                                              .is_pinned = false,
                                          });
      },
      false, "toggleStoryIsPostedToChatPage");
  run_cold_case(
      [](grm::AdminRuntime &rt) {
        return grm::execute_story_react(rt, grm::StoryReactOptions{
                                                .story_id = 128,
                                                .emoji = "🔥",
                                                .chat_id = 0,
                                            });
      },
      false, "setStoryReaction");
  run_cold_case(
      [](grm::AdminRuntime &rt) {
        return grm::execute_story_privacy(rt, grm::StoryPrivacyOptions{
                                                  .story_id = 128,
                                                  .privacy = "contacts",
                                                  .chat_id = 0,
                                              });
      },
      false, "setStoryPrivacySettings");

  // Fallback to chat story listings when initial getStory returns error.
  run_cold_case(
      [](grm::AdminRuntime &rt) {
        return grm::execute_story_delete(
            rt, grm::StoryDeleteOptions{.story_id = 128, .chat_id = 0});
      },
      true, "deleteStory");

  // --dry-run must never issue warming RPCs.
  {
    grm::CliOptions dry_opts = json_opts;
    dry_opts.dry_run = true;
    grm::AdminRuntime dry_rt = make_mock_story_runtime(cfg, dry_opts);
    size_t rpc_count = 0;
    grm::admin_detail::ScopedRpcOverride rpc(
        [&](const std::string &, std::string_view,
            double) -> std::expected<grm::JsonValue, std::string> {
          ++rpc_count;
          return *grm::JsonValue::parse(R"({"@type":"ok"})");
        });
    StoryCoutCapture cap;
    auto res = grm::execute_story_delete(
        dry_rt, grm::StoryDeleteOptions{.story_id = 128, .chat_id = 0});
    TEST_ASSERT(res.has_value() && *res == 0);
    TEST_ASSERT(rpc_count == 0);
  }

  std::cout << "[PASS] test_story_cold_cache_prewarming\n";
}

int main() {
  test_period_parsing();
  test_story_post_arg_parsing();
  test_story_post_file_arg_parsing();
  test_process_story_send_update();
  test_story_ls_and_delete_args();
  test_story_json_builders();
  test_story_info_and_viewers_args();
  test_story_pin_react_privacy_args();
  test_story_stickers_and_actions_json();
  test_story_equals_flag_parsing();
  test_caption_sanitization_and_truncation();
  test_story_validation_edge_cases();
  test_story_parse_mode_and_dry_run();
  test_story_shared_helpers_and_payloads();
  test_story_cold_cache_prewarming();
  std::cout << "All Story unit tests passed successfully!\n";
  return 0;
}
