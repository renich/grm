#include "grm/json_utils.hpp"
#include "grm/payloads.hpp"
#include "grm/uploader.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

void test_assert(bool cond, const char *msg, int line) {
  if (!cond) {
    std::cerr << "FAIL at " << line << ": " << msg << '\n';
    std::exit(1);
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

struct TempDirGuard {
  std::filesystem::path dir;
  explicit TempDirGuard(std::filesystem::path p) : dir(std::move(p)) {
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
  }
  ~TempDirGuard() {
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
  }
  TempDirGuard(const TempDirGuard &) = delete;
  TempDirGuard &operator=(const TempDirGuard &) = delete;
  TempDirGuard(TempDirGuard &&) = delete;
  TempDirGuard &operator=(TempDirGuard &&) = delete;
};

std::filesystem::path touch_file(const std::filesystem::path &dir,
                                 const std::string &name) {
  auto path = dir / name;
  std::ofstream out(path, std::ios::binary);
  out << "grm-test-bytes";
  return path;
}

grm::JsonValue parse_ok(const std::string &json_str) {
  auto parsed = grm::JsonValue::parse(json_str);
  if (!parsed) {
    std::cerr << "FAIL parse_ok: " << parsed.error() << '\n';
    std::exit(1);
  }
  return *parsed;
}

grm::JsonValue require_obj(const grm::JsonValue &parent,
                           const std::string &key) {
  auto sub = parent.get_object(key);
  if (!sub) {
    std::cerr << "FAIL require_obj missing key: " << key << '\n';
    std::exit(1);
  }
  return *sub;
}

void test_media_detection_and_all_types() {
  using grm::MediaType;
  using grm::MediaUploadOptions;
  using grm::Uploader;

  const auto tmp =
      std::filesystem::temp_directory_path() / "grm_test_uploader_media";
  TempDirGuard guard(tmp);

  const auto photo = touch_file(tmp, "pic.jpg");
  const auto video = touch_file(tmp, "clip.mp4");
  const auto audio = touch_file(tmp, "song.mp3");
  const auto voice = touch_file(tmp, "voice.ogg");
  const auto vnote = touch_file(tmp, "round.mp4");
  const auto anim = touch_file(tmp, "loop.gif");
  const auto sticker = touch_file(tmp, "stick.tgs");
  const auto doc = touch_file(tmp, "archive.tar.gz");

  TEST_ASSERT(Uploader::detect_media_type(photo) == MediaType::Photo);
  TEST_ASSERT(Uploader::detect_media_type(video) == MediaType::Video);
  TEST_ASSERT(Uploader::detect_media_type(audio) == MediaType::Audio);
  TEST_ASSERT(Uploader::detect_media_type(voice) == MediaType::Voice);
  TEST_ASSERT(Uploader::detect_media_type(anim) == MediaType::Animation);
  TEST_ASSERT(Uploader::detect_media_type(sticker) == MediaType::Sticker);
  TEST_ASSERT(Uploader::detect_media_type(doc) == MediaType::Document);
  TEST_ASSERT(Uploader::detect_media_type(doc, MediaType::VideoNote) ==
              MediaType::VideoNote);

  {
    MediaUploadOptions opts;
    opts.media_type = MediaType::Photo;
    opts.caption = "Photo caption";
    opts.has_spoiler = true;
    opts.show_caption_above_media = true;
    opts.self_destruct_once = true;
    auto res = Uploader::build_input_message_content(photo, opts);
    TEST_ASSERT(res.has_value());
    auto obj = parse_ok(res.value_or(""));
    TEST_ASSERT(obj.get_type() == "inputMessagePhoto");
    TEST_ASSERT(obj.get_bool("has_spoiler") == true);
    TEST_ASSERT(obj.get_bool("show_caption_above_media") == true);
    auto sd = require_obj(obj, "self_destruct_type");
    TEST_ASSERT(sd.get_type() == "messageSelfDestructTypeImmediately");
    auto cap = require_obj(obj, "caption");
    TEST_ASSERT(cap.get_string("text") == "Photo caption");
  }

  {
    MediaUploadOptions opts;
    opts.media_type = MediaType::Video;
    opts.self_destruct_seconds = 15;
    auto res = Uploader::build_input_message_content(video, opts);
    TEST_ASSERT(res.has_value());
    auto obj = parse_ok(res.value_or(""));
    TEST_ASSERT(obj.get_type() == "inputMessageVideo");
    auto inner_video = require_obj(obj, "video");
    TEST_ASSERT(inner_video.get_type() == "inputVideo");
    TEST_ASSERT(inner_video.get_bool("supports_streaming") == true);
    auto sd = require_obj(obj, "self_destruct_type");
    TEST_ASSERT(sd.get_type() == "messageSelfDestructTypeTimer");
    TEST_ASSERT(sd.get_int("self_destruct_time") == 15);
  }

  {
    MediaUploadOptions opts;
    opts.media_type = MediaType::Audio;
    auto res = Uploader::build_input_message_content(audio, opts);
    TEST_ASSERT(res.has_value());
    TEST_ASSERT(parse_ok(res.value_or("")).get_type() == "inputMessageAudio");
  }

  {
    MediaUploadOptions opts;
    opts.media_type = MediaType::Voice;
    auto res = Uploader::build_input_message_content(voice, opts);
    TEST_ASSERT(res.has_value());
    TEST_ASSERT(parse_ok(res.value_or("")).get_type() ==
                "inputMessageVoiceNote");
  }

  {
    MediaUploadOptions opts;
    opts.media_type = MediaType::VideoNote;
    auto res = Uploader::build_input_message_content(vnote, opts);
    TEST_ASSERT(res.has_value());
    TEST_ASSERT(parse_ok(res.value_or("")).get_type() ==
                "inputMessageVideoNote");
  }

  {
    MediaUploadOptions opts;
    opts.media_type = MediaType::Animation;
    opts.has_spoiler = true;
    auto res = Uploader::build_input_message_content(anim, opts);
    TEST_ASSERT(res.has_value());
    auto obj = parse_ok(res.value_or(""));
    TEST_ASSERT(obj.get_type() == "inputMessageAnimation");
    TEST_ASSERT(obj.get_bool("has_spoiler") == true);
  }

  {
    MediaUploadOptions opts;
    opts.media_type = MediaType::Sticker;
    opts.sticker_emoji = "🔥";
    auto res = Uploader::build_input_message_content(sticker, opts);
    TEST_ASSERT(res.has_value());
    auto obj = parse_ok(res.value_or(""));
    TEST_ASSERT(obj.get_type() == "inputMessageSticker");
    TEST_ASSERT(obj.get_string("emoji") == "🔥");
  }

  {
    MediaUploadOptions opts;
    opts.media_type = MediaType::Document;
    opts.disable_content_type_detection = true;
    auto res = Uploader::build_input_message_content(doc, opts);
    TEST_ASSERT(res.has_value());
    auto obj = parse_ok(res.value_or(""));
    TEST_ASSERT(obj.get_type() == "inputMessageDocument");
    TEST_ASSERT(!obj.get_bool("disable_content_type_detection").has_value());
    auto inner_doc = require_obj(obj, "document");
    TEST_ASSERT(inner_doc.get_type() == "inputDocument");
    TEST_ASSERT(inner_doc.get_bool("disable_content_type_detection") == true);
    auto file_obj = require_obj(inner_doc, "document");
    TEST_ASSERT(file_obj.get_type() == "inputFileLocal");

    auto send_doc =
        Uploader::build_send_document_payload(12345, doc, "doc cap", 77);
    TEST_ASSERT(send_doc.has_value());
    auto send_obj = parse_ok(send_doc.value_or(""));
    TEST_ASSERT(send_obj.get_type() == "sendMessage");
    auto topic_obj = require_obj(send_obj, "topic_id");
    TEST_ASSERT(topic_obj.get_type() == "messageTopicForum");
    TEST_ASSERT(topic_obj.get_int("forum_topic_id") == 77);
    auto imc = require_obj(send_obj, "input_message_content");
    TEST_ASSERT(imc.get_type() == "inputMessageDocument");
    auto imc_doc = require_obj(imc, "document");
    TEST_ASSERT(imc_doc.get_type() == "inputDocument");
    TEST_ASSERT(imc_doc.get_bool("disable_content_type_detection") == false);
  }

  {
    auto missing = Uploader::build_input_message_content(
        tmp / "nonexistent.png", MediaUploadOptions{});
    TEST_ASSERT(!missing.has_value());
  }
}

void test_send_options_and_album() {
  using grm::MediaUploadOptions;
  using grm::SendOptions;
  using grm::Uploader;

  const auto tmp =
      std::filesystem::temp_directory_path() / "grm_test_uploader_album";
  TempDirGuard guard(tmp);
  const auto p1 = touch_file(tmp, "a.jpg");
  const auto p2 = touch_file(tmp, "b.jpg");

  SendOptions s_opts;
  s_opts.disable_notification = true;
  s_opts.protect_content = true;
  s_opts.schedule_date = 1760000000;
  auto opts_json = parse_ok(Uploader::build_message_send_options(s_opts));
  TEST_ASSERT(opts_json.get_type() == "messageSendOptions");
  TEST_ASSERT(opts_json.get_bool("disable_notification") == true);
  TEST_ASSERT(opts_json.get_bool("protect_content") == true);
  auto sched = require_obj(opts_json, "scheduling_state");
  TEST_ASSERT(sched.get_type() == "messageSchedulingStateSendAtDate");
  TEST_ASSERT(sched.get_int("send_date") == 1760000000);

  s_opts.schedule_when_online = true;
  auto online_json = parse_ok(Uploader::build_message_send_options(s_opts));
  auto online_sched = require_obj(online_json, "scheduling_state");
  TEST_ASSERT(online_sched.get_type() ==
              "messageSchedulingStateSendWhenOnline");

  MediaUploadOptions album_opts;
  album_opts.caption = "Album cap";
  album_opts.topic_id = 42;
  album_opts.reply_to_message_id = 99;
  album_opts.disable_notification = true;
  auto album_res =
      Uploader::build_send_album_payload(-100123456, {p1, p2}, album_opts);
  TEST_ASSERT(album_res.has_value());
  auto album = parse_ok(album_res.value_or(""));
  TEST_ASSERT(album.get_type() == "sendMessageAlbum");
  TEST_ASSERT(album.get_int("chat_id") == -100123456);
  auto topic_obj = require_obj(album, "topic_id");
  TEST_ASSERT(topic_obj.get_type() == "messageTopicForum");
  TEST_ASSERT(topic_obj.get_int("forum_topic_id") == 42);
  auto reply = require_obj(album, "reply_to");
  TEST_ASSERT(reply.get_type() == "inputMessageReplyToMessage");
  TEST_ASSERT(reply.get_int("message_id") == 99);
  auto contents = album.get_array("input_message_contents");
  TEST_ASSERT(contents.size() == 2);
  TEST_ASSERT(contents[0].get_object("caption").has_value());

  TEST_ASSERT(
      !Uploader::build_send_album_payload(-100123, {}, album_opts).has_value());
  std::vector<std::filesystem::path> eleven(11, p1);
  TEST_ASSERT(!Uploader::build_send_album_payload(-100123, eleven, album_opts)
                   .has_value());
}

void test_stage2_payload_builders() {
  namespace p = grm::payloads;

  {
    p::CreateSupergroupOptions sg;
    sg.title = "Engineering";
    sg.is_forum = true;
    sg.description = "Core group";
    auto obj = parse_ok(p::build_create_supergroup_payload(sg));
    TEST_ASSERT(obj.get_type() == "createNewSupergroupChat");
    TEST_ASSERT(obj.get_string("title") == "Engineering");
    TEST_ASSERT(obj.get_bool("is_forum") == true);
    TEST_ASSERT(obj.get_string("description") == "Core group");
  }

  TEST_ASSERT(parse_ok(p::build_set_supergroup_username_payload(42, "mygrp"))
                  .get_type() == "setSupergroupUsername");
  TEST_ASSERT(
      parse_ok(p::build_get_basic_group_full_info_payload(11)).get_type() ==
      "getBasicGroupFullInfo");
  TEST_ASSERT(
      parse_ok(p::build_get_supergroup_full_info_payload(22)).get_type() ==
      "getSupergroupFullInfo");
  TEST_ASSERT(parse_ok(p::build_leave_chat_payload(100)).get_type() ==
              "leaveChat");

  {
    auto arch = parse_ok(p::build_add_chat_to_archive_payload(100, true));
    TEST_ASSERT(arch.get_type() == "addChatToList");
    TEST_ASSERT(require_obj(arch, "chat_list").get_type() == "chatListArchive");

    auto main_list = parse_ok(p::build_add_chat_to_archive_payload(100, false));
    TEST_ASSERT(require_obj(main_list, "chat_list").get_type() ==
                "chatListMain");

    auto fld = parse_ok(p::build_add_chat_to_folder_payload(100, 7));
    auto cl3 = require_obj(fld, "chat_list");
    TEST_ASSERT(cl3.get_type() == "chatListFolder");
    TEST_ASSERT(cl3.get_int("chat_folder_id") == 7);
  }

  {
    auto mute = parse_ok(p::build_set_chat_mute_payload(100, 3600));
    TEST_ASSERT(mute.get_type() == "setChatNotificationSettings");
    auto ns = require_obj(mute, "notification_settings");
    TEST_ASSERT(ns.get_int("mute_for") == 3600);
    TEST_ASSERT(ns.get_bool("use_default_mute_for") == false);
  }

  TEST_ASSERT(
      parse_ok(p::build_toggle_chat_unread_payload(100, true)).get_type() ==
      "toggleChatIsMarkedAsUnread");
  TEST_ASSERT(
      parse_ok(p::build_get_forum_topic_link_payload(100, 55)).get_type() ==
      "getForumTopicLink");

  {
    auto ec = parse_ok(p::build_edit_message_caption_payload(
        100, 200, R"({"@type":"formattedText","text":"hi"})", true));
    TEST_ASSERT(ec.get_type() == "editMessageCaption");
    TEST_ASSERT(ec.get_bool("show_caption_above_media") == true);

    auto em = parse_ok(p::build_edit_message_media_payload(
        100, 200, R"({"@type":"inputMessagePhoto"})"));
    TEST_ASSERT(em.get_type() == "editMessageMedia");

    auto es = parse_ok(p::build_edit_message_scheduling_state_payload(
        100, 200, 1760001234, false));
    TEST_ASSERT(es.get_type() == "editMessageSchedulingState");
    TEST_ASSERT(require_obj(es, "scheduling_state").get_type() ==
                "messageSchedulingStateSendAtDate");

    TEST_ASSERT(parse_ok(p::build_get_chat_scheduled_messages_payload(100))
                    .get_type() == "getChatScheduledMessages");
  }

  {
    p::ForwardOptions fopts;
    fopts.to_chat_id = 1;
    fopts.from_chat_id = 2;
    fopts.message_ids = {30, 10, 20, 10};
    fopts.send_copy = true;
    fopts.remove_caption = true;
    fopts.send_options.disable_notification = true;
    auto fw = parse_ok(p::build_forward_messages_payload(fopts));
    TEST_ASSERT(fw.get_type() == "forwardMessages");
    TEST_ASSERT(fw.get_bool("send_copy") == true);
    TEST_ASSERT(fw.get_bool("remove_caption") == true);
    auto ids = fw.get_array("message_ids");
    TEST_ASSERT(ids.size() == 3);
    TEST_ASSERT(ids[0].as_int64() == 10);
    TEST_ASSERT(ids[1].as_int64() == 20);
    TEST_ASSERT(ids[2].as_int64() == 30);
  }

  {
    p::ReactionOptions ropts;
    ropts.chat_id = 100;
    ropts.message_id = 200;
    ropts.emoji = "👍";
    ropts.is_big = true;
    auto add_r = parse_ok(p::build_add_message_reaction_payload(ropts));
    TEST_ASSERT(add_r.get_type() == "addMessageReaction");
    TEST_ASSERT(add_r.get_bool("is_big") == true);
    auto rt = require_obj(add_r, "reaction_type");
    TEST_ASSERT(rt.get_type() == "reactionTypeEmoji");
    TEST_ASSERT(rt.get_string("emoji") == "👍");

    TEST_ASSERT(
        parse_ok(p::build_remove_message_reaction_payload(ropts)).get_type() ==
        "removeMessageReaction");
    TEST_ASSERT(parse_ok(p::build_get_message_added_reactions_payload(
                             100, 200, "👍", 0, "", 25))
                    .get_type() == "getMessageAddedReactions");
  }

  {
    auto vw = parse_ok(p::build_view_messages_payload(100, {1, 2}, true));
    TEST_ASSERT(vw.get_type() == "viewMessages");
    TEST_ASSERT(vw.get_bool("force_read") == true);
    TEST_ASSERT(parse_ok(p::build_close_chat_payload(100)).get_type() ==
                "closeChat");

    auto dr = parse_ok(p::build_set_chat_draft_message_payload(
        100, R"({"@type":"formattedText","text":"wip"})",
        {
            .topic_id = 5,
            .reply_to_message_id = 9,
        }));
    TEST_ASSERT(dr.get_type() == "setChatDraftMessage");
    auto dr_topic = require_obj(dr, "topic_id");
    TEST_ASSERT(dr_topic.get_type() == "messageTopicForum");
    TEST_ASSERT(dr_topic.get_int("forum_topic_id") == 5);
    auto dm = require_obj(dr, "draft_message");
    TEST_ASSERT(dm.get_type() == "draftMessage");
    TEST_ASSERT(require_obj(dm, "content").get_type() ==
                "draftMessageContentText");

    auto clr = parse_ok(p::build_clear_chat_draft_message_payload(100, 5));
    TEST_ASSERT(clr.get_type() == "setChatDraftMessage");
  }

  {
    p::MessageLinkOptions lopts;
    lopts.chat_id = 100;
    lopts.message_id = 200;
    lopts.for_album = true;
    lopts.in_message_thread = true;
    auto ml = parse_ok(p::build_get_message_link_payload(lopts));
    TEST_ASSERT(ml.get_type() == "getMessageLink");
    TEST_ASSERT(ml.get_bool("for_album") == true);
    TEST_ASSERT(ml.get_bool("in_message_thread") == true);

    auto fi = parse_ok(
        p::build_create_chat_folder_invite_link_payload(3, "Team", {100, 200}));
    TEST_ASSERT(fi.get_type() == "createChatFolderInviteLink");
    TEST_ASSERT(fi.get_array("chat_ids").size() == 2);
    TEST_ASSERT(
        parse_ok(p::build_get_chat_folder_invite_links_payload(3)).get_type() ==
        "getChatFolderInviteLinks");
    TEST_ASSERT(parse_ok(p::build_get_file_payload(999)).get_type() ==
                "getFile");
  }
}

} // namespace

int main() {
  std::cout << "Running Uploader & Payloads unit tests...\n";
  test_media_detection_and_all_types();
  test_send_options_and_album();
  test_stage2_payload_builders();
  std::cout << "All Uploader & Payloads unit tests passed successfully.\n";
  return 0;
}
