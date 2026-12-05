/// @file test_photo.cpp
/// @brief Unit tests for profile, contact, bot, and chat photo management.
#include "grm/app.hpp"
#include "grm/cmd_admin_runtime.hpp"
#include "grm/cmd_photo.hpp"
#include "grm/cmd_user.hpp"
#include "grm/daemon.hpp"
#include "grm/json_utils.hpp"
#include "grm/payloads.hpp"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

void test_assert(bool cond, const char *msg, int line) {
  if (!cond) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << '\n';
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

struct CoutCapture {
  std::ostringstream buf;
  std::streambuf *orig{nullptr};
  CoutCapture() : orig(std::cout.rdbuf(buf.rdbuf())) {}
  ~CoutCapture() { std::cout.rdbuf(orig); }
  CoutCapture(const CoutCapture &) = delete;
  CoutCapture &operator=(const CoutCapture &) = delete;
  CoutCapture(CoutCapture &&) = delete;
  CoutCapture &operator=(CoutCapture &&) = delete;
};

struct TempDirGuard {
  std::filesystem::path dir;
  explicit TempDirGuard(std::filesystem::path p) : dir(std::move(p)) {
    std::error_code ec;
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

grm::AdminRuntime make_mock_runtime(const grm::Config &cfg,
                                    const grm::CliOptions &opts) {
  return grm::AdminRuntime{
      .client = nullptr,
      .config = &cfg,
      .options = &opts,
      .ensure_authenticated = []
      -> std::expected<grm::TdClient *, grm::AdminError> { return nullptr; },
      .ensure_chat_loaded = [](int64_t) {},
      .print_help = [](std::string_view, std::string_view) {},
      .read_password =
          [](std::string_view) -> std::expected<std::string, grm::AdminError> {
        return std::string("pw");
      },
      .resolve_sender_info =
          [](const grm::JsonValue &) { return grm::SenderInfo{}; },
      .lookup_community = nullptr,
  };
}

void write_dummy_file(const std::filesystem::path &path,
                      std::string_view body) {
  std::ofstream out(path);
  out << body;
}

void test_photo_payloads() {
  grm::payloads::InputChatPhotoOptions static_opts;
  static_opts.kind = grm::payloads::ChatPhotoKind::Static;
  static_opts.file_path = "/tmp/avatar.jpg";
  auto p1 = grm::JsonValue::parse(
      grm::payloads::build_set_profile_photo_payload(static_opts, true));
  if (!p1) {
    TEST_ASSERT(false);
    return;
  }
  TEST_ASSERT(p1->get_type().value_or("") == "setProfilePhoto");
  TEST_ASSERT(p1->get_bool("is_public").value_or(false));

  grm::payloads::InputChatPhotoOptions anim_opts;
  anim_opts.file_path = "/tmp/loop.mp4";
  anim_opts.main_frame_timestamp = 1.5;
  auto p2 = grm::JsonValue::parse(
      grm::payloads::build_set_chat_photo_payload(-100123, anim_opts));
  if (!p2) {
    TEST_ASSERT(false);
    return;
  }
  auto ph2 = p2->get_object("photo");
  if (!ph2) {
    TEST_ASSERT(false);
    return;
  }
  TEST_ASSERT(ph2->get_type().value_or("") == "inputChatPhotoAnimation");
  TEST_ASSERT(ph2->get_double("main_frame_timestamp").value_or(0.0) == 1.5);

  grm::payloads::InputChatPhotoOptions prev_opts;
  prev_opts.kind = grm::payloads::ChatPhotoKind::Previous;
  prev_opts.previous_photo_id = -9876543210123LL;
  auto p3 = grm::JsonValue::parse(
      grm::payloads::build_set_profile_photo_payload(prev_opts, false));
  if (!p3) {
    TEST_ASSERT(false);
    return;
  }
  auto ph3 = p3->get_object("photo");
  TEST_ASSERT(ph3 && ph3->get_string("chat_photo_id").value_or("") ==
                         "-9876543210123");

  grm::payloads::InputChatPhotoOptions sticker_opts;
  sticker_opts.kind = grm::payloads::ChatPhotoKind::Sticker;
  sticker_opts.custom_emoji_id = -5368324170671202288LL;
  sticker_opts.bg_color = 0xFF5722;
  auto p4 = grm::JsonValue::parse(
      grm::payloads::build_set_chat_photo_payload(-1001, sticker_opts));
  if (!p4) {
    TEST_ASSERT(false);
    return;
  }
  auto ph4 = p4->get_object("photo");
  if (!ph4) {
    TEST_ASSERT(false);
    return;
  }
  auto st = ph4->get_object("sticker");
  if (!st) {
    TEST_ASSERT(false);
    return;
  }
  auto st_type = st->get_object("type");
  if (!st_type) {
    TEST_ASSERT(false);
    return;
  }
  TEST_ASSERT(st_type->get_type().value_or("") ==
              "chatPhotoStickerTypeCustomEmoji");
  TEST_ASSERT(st_type->get_string("custom_emoji_id").value_or("") ==
              "-5368324170671202288");

  auto p5 = grm::JsonValue::parse(
      grm::payloads::build_delete_profile_photo_payload(-99887766));
  TEST_ASSERT(p5 &&
              p5->get_string("profile_photo_id").value_or("") == "-99887766");
  std::cout << "[PASS] test_photo_payloads\n";
}

void test_photo_arg_validation() {
  std::string err;
  grm::UserInfoOptions ui;
  TEST_ASSERT(grm::parse_user_info_args({"--", "me"}, ui, err));
  TEST_ASSERT(ui.self);

  grm::UserPhotosOptions up;
  TEST_ASSERT(grm::parse_user_photos_args({"--", "me"}, up, err));
  TEST_ASSERT(up.self);
  TEST_ASSERT(grm::parse_user_photos_args({"@alice"}, up, err));
  TEST_ASSERT(!up.self && up.username == "alice");

  grm::UserSetPhotoOptions usp;
  TEST_ASSERT(grm::parse_user_set_photo_args({"avatar.jpg"}, usp, err));
  TEST_ASSERT(usp.target.self && usp.photo.file_path == "avatar.jpg");
  TEST_ASSERT(
      grm::parse_user_set_photo_args({"--public", "--clear"}, usp, err));
  TEST_ASSERT(usp.target.self && usp.is_public && usp.photo.clear);
  TEST_ASSERT(grm::parse_user_set_photo_args(
      {"--bot=@mybot", "--sticker", "-10:-20"}, usp, err));
  TEST_ASSERT(usp.is_bot && usp.target.username == "mybot" &&
              usp.photo.sticker_set_id == -10 && usp.photo.sticker_id == -20);
  TEST_ASSERT(grm::parse_user_set_photo_args({"--previous", "-9876543210123"},
                                             usp, err));
  TEST_ASSERT(usp.photo.previous_photo_id == -9876543210123LL);

  // Conflicts and invalid bounds
  TEST_ASSERT(grm::parse_user_set_photo_args({"--", "@avatar.jpg"}, usp, err));
  TEST_ASSERT(usp.photo.file_path == "@avatar.jpg");
  TEST_ASSERT(grm::parse_user_set_photo_args({"--", "me"}, usp, err));
  TEST_ASSERT(usp.photo.file_path == "me");
  TEST_ASSERT(!grm::parse_user_set_photo_args({"me"}, usp, err));
  TEST_ASSERT(!grm::parse_user_set_photo_args(
      {"--bot", "@mybot", "--previous", "123"}, usp, err));
  TEST_ASSERT(!grm::parse_user_set_photo_args(
      {"--user", "@alice", "--bot", "@mybot", "a.jpg"}, usp, err));
  TEST_ASSERT(!grm::parse_user_set_photo_args(
      {"--user", "@alice", "--clear", "extra"}, usp, err));
  TEST_ASSERT(!grm::parse_user_set_photo_args({"@alice"}, usp, err));
  TEST_ASSERT(!grm::parse_user_set_photo_args(
      {"--timestamp", "10.5", "loop.mp4"}, usp, err));
  TEST_ASSERT(!grm::parse_user_set_photo_args({"--timestamp", "1.0", "a.jpg"},
                                              usp, err));

  grm::UserRemovePhotoOptions urp;
  TEST_ASSERT(grm::parse_user_rm_photo_args({"-11", "22,-33"}, urp, err));
  TEST_ASSERT(urp.photo_ids.size() == 3 && urp.photo_ids[0] == -11 &&
              urp.photo_ids[2] == -33);
  TEST_ASSERT(grm::parse_user_rm_photo_args({"--public"}, urp, err));
  TEST_ASSERT(urp.is_public);
  TEST_ASSERT(
      !grm::parse_user_rm_photo_args({"--current", "--user", "me"}, urp, err));
  TEST_ASSERT(
      !grm::parse_user_rm_photo_args({"--public", "--current"}, urp, err));

  grm::ChatSetPhotoOptions csp;
  TEST_ASSERT(!grm::parse_chat_set_photo_args({"--suggest", "-100123", "g.jpg"},
                                              csp, err));
  TEST_ASSERT(
      !grm::parse_chat_set_photo_args({"--previous", "99", "12345"}, csp, err));
  TEST_ASSERT(grm::parse_chat_set_photo_args({"--suggest", "@alice", "s.jpg"},
                                             csp, err));
  TEST_ASSERT(csp.suggest && csp.username == "alice");
  std::cout << "[PASS] test_photo_arg_validation\n";
}

struct MockPhotoState {
  std::vector<std::string> calls;
  std::vector<std::string> payloads;
};

std::expected<grm::JsonValue, std::string>
handle_mock_photo_rpc(MockPhotoState &st, const std::string &method,
                      std::string_view payload) {
  st.calls.push_back(method);
  st.payloads.emplace_back(payload);
  if (method == "deleteProfilePhoto" && payload.contains("-999")) {
    return std::unexpected("TDLib error 400: PHOTO_INVALID");
  }
  if (method == "getMe") {
    return *grm::JsonValue::parse(
        R"({"@type":"user","id":101,"profile_photo":{"@type":"profilePhoto","id":"-5550001"}})");
  }
  if (method == "getUserFullInfo") {
    return *grm::JsonValue::parse(
        R"({"@type":"userFullInfo","public_photo":{"@type":"chatPhoto","id":"-7770002"}})");
  }
  if (method == "getUser") {
    auto req = grm::JsonValue::parse(payload);
    const int64_t uid = req ? req->get_int("user_id").value_or(0) : 0;
    if (uid == 777) {
      return *grm::JsonValue::parse(
          R"({"@type":"user","id":777,"type":{"@type":"userTypeBot","can_be_edited":true}})");
    }
    return *grm::JsonValue::parse(
        R"({"@type":"user","id":42,"type":{"@type":"userTypeRegular"}})");
  }
  if (method == "searchPublicChat") {
    if (payload.contains("mychannel")) {
      return *grm::JsonValue::parse(
          R"({"@type":"chat","id":-100888,"type":{"@type":"chatTypeSupergroup","supergroup_id":888,"is_channel":true}})");
    }
    if (payload.contains("mybot")) {
      return *grm::JsonValue::parse(
          R"({"@type":"chat","id":777,"type":{"@type":"chatTypePrivate","user_id":777}})");
    }
    if (payload.contains("myself")) {
      return *grm::JsonValue::parse(
          R"({"@type":"chat","id":101,"type":{"@type":"chatTypePrivate","user_id":101}})");
    }
    return *grm::JsonValue::parse(
        R"({"@type":"chat","id":42,"type":{"@type":"chatTypePrivate","user_id":42}})");
  }
  if (method == "getChat") {
    auto req = grm::JsonValue::parse(payload);
    const int64_t cid = req ? req->get_int("chat_id").value_or(0) : 0;
    if (cid == -1001) {
      return *grm::JsonValue::parse(
          R"({"@type":"chat","id":-1001,"type":{"@type":"chatTypeSupergroup","supergroup_id":1,"is_channel":false}})");
    }
    if (cid == 101 || cid == 777 || cid == 42) {
      return *grm::JsonValue::parse(std::format(
          R"({{"@type":"chat","id":{},"type":{{"@type":"chatTypePrivate","user_id":{}}}}})",
          cid, cid));
    }
    return *grm::JsonValue::parse(
        R"({"@type":"chat","id":2000000000001,"type":{"@type":"chatTypeSecret","secret_chat_id":1,"user_id":42}})");
  }
  return *grm::JsonValue::parse(R"({"@type":"ok"})");
}

void test_photo_mock_rpc_execution() {
  TempDirGuard tmp(std::filesystem::temp_directory_path() / "grm_photo_test");
  const auto jpg = tmp.dir / "avatar.jpg";
  const auto mp4 = tmp.dir / "loop.mp4";
  write_dummy_file(jpg, "jpeg");
  write_dummy_file(mp4, "mp4");

  grm::Config cfg;
  grm::CliOptions opts;
  opts.format = grm::fmt::OutputFormat::Json;
  grm::AdminRuntime rt = make_mock_runtime(cfg, opts);
  MockPhotoState st;
  grm::admin_detail::ScopedRpcOverride rpc(
      [&st](const std::string &method, std::string_view payload,
            double) -> std::expected<grm::JsonValue, std::string> {
        return handle_mock_photo_rpc(st, method, payload);
      });

  CoutCapture cap;
  TEST_ASSERT(grm::cmd_user(rt, {"set-photo", jpg.string()}).value_or(-1) == 0);
  TEST_ASSERT(grm::cmd_user(rt, {"set-photo", "--public", "--timestamp", "1.5",
                                 mp4.string()})
                  .value_or(-1) == 0);
  // Clear current & public fallback with negative int64 IDs
  TEST_ASSERT(grm::cmd_user(rt, {"set-photo", "--clear"}).value_or(-1) == 0);
  TEST_ASSERT(
      grm::cmd_user(rt, {"set-photo", "--public", "--clear"}).value_or(-1) ==
      0);
  TEST_ASSERT(grm::cmd_user(rt, {"rm-photo", "--public"}).value_or(-1) == 0);

  // Self numeric ID/@username routes to self (and rejects --suggest)
  {
    CoutCapture self_cap;
    TEST_ASSERT(grm::cmd_user(rt, {"set-photo", "--user", "101", jpg.string()})
                    .value_or(-1) == 0);
    auto self_json = grm::JsonValue::parse(self_cap.buf.str());
    TEST_ASSERT(self_json &&
                self_json->get_string("mode").value_or("") == "profile");
  }
  TEST_ASSERT(
      grm::cmd_user(rt, {"set-photo", "--user", "101", "--public", "--clear"})
          .value_or(-1) == 0);
  auto non_self_prev = grm::cmd_user(
      rt, {"set-photo", "--user", "@alice", "--previous", "-123"});
  TEST_ASSERT(!non_self_prev.has_value() &&
              non_self_prev.error().code == grm::ExitCode::Usage);
  auto self_sug =
      grm::cmd_user(rt, {"set-photo", "--suggest", "@myself", jpg.string()});
  TEST_ASSERT(!self_sug.has_value() &&
              self_sug.error().code == grm::ExitCode::Usage);

  // Bot via chatTypePrivate routes to setBotProfilePhoto and rejects --suggest
  grm::ChatSetPhotoOptions csp;
  std::string err;
  TEST_ASSERT(
      grm::parse_chat_set_photo_args({"@mybot", jpg.string()}, csp, err));
  {
    CoutCapture bot_cap;
    TEST_ASSERT(grm::execute_chat_set_photo(rt, csp, false).value_or(-1) == 0);
    auto bot_json = grm::JsonValue::parse(bot_cap.buf.str());
    TEST_ASSERT(bot_json && bot_json->get_string("mode").value_or("") == "bot");
  }
  TEST_ASSERT(grm::parse_chat_set_photo_args(
      {"--suggest", "@mybot", jpg.string()}, csp, err));
  auto bot_sug = grm::execute_chat_set_photo(rt, csp, false);
  TEST_ASSERT(!bot_sug.has_value() &&
              bot_sug.error().code == grm::ExitCode::Usage);

  // Supergroup, private contact, and secret chat rejection
  TEST_ASSERT(
      grm::parse_chat_set_photo_args({"-1001", jpg.string()}, csp, err));
  TEST_ASSERT(grm::execute_chat_set_photo(rt, csp, false).value_or(-1) == 0);
  TEST_ASSERT(grm::parse_chat_set_photo_args({"42", jpg.string()}, csp, err));
  TEST_ASSERT(grm::execute_chat_set_photo(rt, csp, false).value_or(-1) == 0);
  TEST_ASSERT(grm::parse_chat_set_photo_args({"2000000000001", jpg.string()},
                                             csp, err));
  auto sec_res = grm::execute_chat_set_photo(rt, csp, false);
  TEST_ASSERT(!sec_res.has_value() &&
              sec_res.error().code == grm::ExitCode::Usage);

  auto has_call = [&](std::string_view m) {
    return std::ranges::find(st.calls, m) != st.calls.end();
  };
  TEST_ASSERT(has_call("setProfilePhoto"));
  TEST_ASSERT(has_call("deleteProfilePhoto"));
  TEST_ASSERT(has_call("setChatPhoto"));
  TEST_ASSERT(has_call("setUserPersonalProfilePhoto"));
  TEST_ASSERT(has_call("setBotProfilePhoto"));
  TEST_ASSERT(std::ranges::any_of(st.payloads, [](const std::string &p) {
    return p.contains("-7770002");
  }));

  // PartialBatch on mixed success/failure and TdError when all fail
  auto partial = grm::cmd_user(rt, {"rm-photo", "-111", "-999"});
  TEST_ASSERT(!partial.has_value() &&
              partial.error().code == grm::ExitCode::PartialBatch);
  auto all_fail = grm::cmd_user(rt, {"rm-photo", "-999"});
  TEST_ASSERT(!all_fail.has_value() &&
              all_fail.error().code == grm::ExitCode::TdError);
  std::cout << "[PASS] test_photo_mock_rpc_execution\n";
}

void test_photo_daemon_cwd_resolution() {
  TempDirGuard tmp(std::filesystem::temp_directory_path() / "grm_photo_cwd");
  const auto rel_jpg = tmp.dir / "relative_avatar.jpg";
  write_dummy_file(rel_jpg, "jpeg");

  grm::DaemonRequest req;
  req.argv = {"user", "set-photo", "relative_avatar.jpg"};
  req.cwd = tmp.dir.string();
  auto frame = grm::DaemonProtocol::decode_line(
      grm::DaemonProtocol::encode_request(req));
  if (!frame) {
    TEST_ASSERT(false);
    return;
  }
  TEST_ASSERT(frame->request.cwd == tmp.dir.string());

  grm::Config cfg;
  grm::CliOptions opts;
  opts.format = grm::fmt::OutputFormat::Json;
  opts.client_cwd = frame->request.cwd;
  grm::AdminRuntime rt = make_mock_runtime(cfg, opts);
  std::string captured_payload;
  grm::admin_detail::ScopedRpcOverride rpc(
      [&captured_payload](
          const std::string &method, std::string_view payload,
          double) -> std::expected<grm::JsonValue, std::string> {
        if (method == "setProfilePhoto") {
          captured_payload = std::string(payload);
        }
        return *grm::JsonValue::parse(R"({"@type":"ok"})");
      });

  CoutCapture cap;
  TEST_ASSERT(
      grm::cmd_user(rt, {"set-photo", "relative_avatar.jpg"}).value_or(-1) ==
      0);
  TEST_ASSERT(captured_payload.contains(rel_jpg.string()));

  // Multi-ID dry-run includes photo_ids
  grm::CliOptions dry_opts;
  dry_opts.format = grm::fmt::OutputFormat::Json;
  dry_opts.dry_run = true;
  grm::AdminRuntime dry_rt = make_mock_runtime(cfg, dry_opts);
  CoutCapture dry_cap;
  TEST_ASSERT(grm::cmd_user(dry_rt, {"rm-photo", "-111", "222"}).value_or(-1) ==
              0);
  TEST_ASSERT(dry_cap.buf.str().contains("-111,222"));

  // Non-absolute client_cwd must fail cleanly with Usage error
  grm::CliOptions bad_cwd_opts;
  bad_cwd_opts.client_cwd = "relative_dir";
  grm::AdminRuntime bad_cwd_rt = make_mock_runtime(cfg, bad_cwd_opts);
  auto bad_cwd_res =
      grm::cmd_user(bad_cwd_rt, {"set-photo", "relative_avatar.jpg"});
  TEST_ASSERT(!bad_cwd_res.has_value() &&
              bad_cwd_res.error().code == grm::ExitCode::Usage);
  std::cout << "[PASS] test_photo_daemon_cwd_resolution\n";
}

// Verifies GitHub #3 (`grm chat get-photo`).
void test_chat_get_photo() {
  std::string err;
  grm::ChatGetPhotoOptions gpo;
  TEST_ASSERT(grm::parse_chat_get_photo_args({"-100123456"}, gpo, err));
  TEST_ASSERT(gpo.chat_id == -100123456LL &&
              gpo.variant == grm::ChatPhotoVariant::Default &&
              gpo.output_path.empty());

  TEST_ASSERT(grm::parse_chat_get_photo_args(
      {"-o", "/tmp/avatar.jpg", "--big", "-100123456"}, gpo, err));
  TEST_ASSERT(gpo.output_path == "/tmp/avatar.jpg" &&
              gpo.variant == grm::ChatPhotoVariant::Big &&
              gpo.chat_id == -100123456LL);

  TEST_ASSERT(grm::parse_chat_get_photo_args(
      {"--output=/tmp/small.jpg", "--small", "@mychannel"}, gpo, err));
  TEST_ASSERT(gpo.output_path == "/tmp/small.jpg" &&
              gpo.variant == grm::ChatPhotoVariant::Small &&
              gpo.username == "mychannel");

  // Negative parsing cases
  TEST_ASSERT(!grm::parse_chat_get_photo_args({}, gpo, err));
  TEST_ASSERT(
      !grm::parse_chat_get_photo_args({"--small", "--big", "-1001"}, gpo, err));
  TEST_ASSERT(!grm::parse_chat_get_photo_args({"-o"}, gpo, err));
  TEST_ASSERT(!grm::parse_chat_get_photo_args({"-o", "", "-1001"}, gpo, err));
  TEST_ASSERT(!grm::parse_chat_get_photo_args({"not_an_id"}, gpo, err));
  TEST_ASSERT(!grm::parse_chat_get_photo_args({"-1001", "extra"}, gpo, err));
  TEST_ASSERT(!grm::parse_chat_get_photo_args({"--bogus", "-1001"}, gpo, err));

  // Mocked download execution across supergroup (big/small), basic group,
  // daemon CWD, and missing photo error
  TempDirGuard tmp(std::filesystem::temp_directory_path() / "grm_get_photo");
  const auto cached_big = tmp.dir / "td_big_22.jpg";
  const auto cached_small = tmp.dir / "td_small_11.jpg";
  write_dummy_file(cached_big, "BIG_JPEG_PAYLOAD_BYTES");
  write_dummy_file(cached_small, "SMALL_JPG");

  grm::Config cfg;
  grm::CliOptions opts;
  opts.format = grm::fmt::OutputFormat::Json;
  opts.client_cwd = tmp.dir.string();
  grm::AdminRuntime rt = make_mock_runtime(cfg, opts);

  int32_t last_downloaded_file_id = 0;
  grm::admin_detail::
      ScopedRpcOverride rpc([&](const std::string &method, std::string_view payload, double) -> std::
                                                                                                 expected<
                                                                                                     grm::
                                                                                                         JsonValue,
                                                                                                     std::
                                                                                                         string> {
                                                                                                   if (method ==
                                                                                                       "getChat") {
                                                                                                     auto req =
                                                                                                         grm::JsonValue::
                                                                                                             parse(
                                                                                                                 payload);
                                                                                                     const int64_t cid =
                                                                                                         req ? req->get_int(
                                                                                                                      "chat_id")
                                                                                                                   .value_or(
                                                                                                                       0)
                                                                                                             : 0;
                                                                                                     if (cid ==
                                                                                                         -100888) {
                                                                                                       return *grm::JsonValue::
                                                                                                           parse(
                                                                                                               R"({"@type":"chat","id":-100888,"type":{"@type":"chatTypeSupergroup","supergroup_id":888,"is_channel":true},"photo":{"@type":"chatPhotoInfo","small":{"@type":"file","id":11},"big":{"@type":"file","id":22}}})");
                                                                                                     }
                                                                                                     if (cid ==
                                                                                                         -555) {
                                                                                                       return *grm::JsonValue::
                                                                                                           parse(
                                                                                                               R"({"@type":"chat","id":-555,"type":{"@type":"chatTypeBasicGroup","basic_group_id":555},"photo":{"@type":"chatPhotoInfo","small":{"@type":"file","id":11},"big":{"@type":"file","id":22}}})");
                                                                                                     }
                                                                                                     return *grm::JsonValue::
                                                                                                         parse(
                                                                                                             R"({"@type":"chat","id":-100999,"type":{"@type":"chatTypeSupergroup","supergroup_id":999,"is_channel":false}})");
                                                                                                   }
                                                                                                   if (method ==
                                                                                                       "getSupergroupFullInfo") {
                                                                                                     auto req =
                                                                                                         grm::JsonValue::
                                                                                                             parse(
                                                                                                                 payload);
                                                                                                     const int64_t sid =
                                                                                                         req ? req->get_int(
                                                                                                                      "supergroup_id")
                                                                                                                   .value_or(
                                                                                                                       0)
                                                                                                             : 0;
                                                                                                     if (sid ==
                                                                                                         888) {
                                                                                                       return *grm::JsonValue::
                                                                                                           parse(
                                                                                                               R"({"@type":"supergroupFullInfo","photo":{"@type":"chatPhoto","id":"-9001","sizes":[{"@type":"photoSize","type":"a","width":160,"height":160,"photo":{"@type":"file","id":11}},{"@type":"photoSize","type":"c","width":640,"height":640,"photo":{"@type":"file","id":22}}]}})");
                                                                                                     }
                                                                                                     return *grm::JsonValue::
                                                                                                         parse(
                                                                                                             R"({"@type":"supergroupFullInfo"})");
                                                                                                   }
                                                                                                   if (method ==
                                                                                                       "getBasicGroupFullInfo") {
                                                                                                     return *grm::JsonValue::
                                                                                                         parse(
                                                                                                             R"({"@type":"basicGroupFullInfo","photo":{"@type":"chatPhoto","id":"-7001","sizes":[{"@type":"photoSize","type":"c","width":512,"height":512,"photo":{"@type":"file","id":22}}]}})");
                                                                                                   }
                                                                                                   if (method ==
                                                                                                       "downloadFile") {
                                                                                                     auto req =
                                                                                                         grm::JsonValue::
                                                                                                             parse(
                                                                                                                 payload);
                                                                                                     const int32_t fid = static_cast<
                                                                                                         int32_t>(
                                                                                                         req ? req->get_int(
                                                                                                                      "file_id")
                                                                                                                   .value_or(
                                                                                                                       0)
                                                                                                             : 0);
                                                                                                     last_downloaded_file_id =
                                                                                                         fid;
                                                                                                     const std::string p =
                                                                                                         (fid ==
                                                                                                          11)
                                                                                                             ? cached_small
                                                                                                                   .string()
                                                                                                             : cached_big
                                                                                                                   .string();
                                                                                                     return *grm::JsonValue::
                                                                                                         parse(std::format(
                                                                                                             R"({{"@type":"file","id":{},"size":22,"local":{{"@type":"localFile","path":"{}","is_downloading_completed":true}}}})",
                                                                                                             fid,
                                                                                                             grm::escape_json_string(
                                                                                                                 p)));
                                                                                                   }
                                                                                                   return *grm::JsonValue::
                                                                                                       parse(
                                                                                                           R"({"@type":"ok"})");
                                                                                                 });

  // 1. Default full-res download with relative output resolved via client_cwd
  {
    grm::ChatGetPhotoOptions run_opts{
        .chat_id = -100888,
        .username = "",
        .output_path = "out/avatar.jpg",
        .variant = grm::ChatPhotoVariant::Default,
    };
    CoutCapture cap;
    auto res = grm::execute_chat_get_photo(rt, run_opts);
    TEST_ASSERT(res.has_value() && *res == 0);
    TEST_ASSERT(last_downloaded_file_id == 22);
    const auto expected_path = tmp.dir / "out" / "avatar.jpg";
    TEST_ASSERT(std::filesystem::exists(expected_path));
    auto j = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_int("chat_id").value_or(0) == -100888);
    TEST_ASSERT(j->get_int("file_id").value_or(0) == 22);
    TEST_ASSERT(j->get_string("photo_id").value_or("") == "-9001");
    TEST_ASSERT(j->get_string("variant").value_or("") == "big");
    TEST_ASSERT(j->get_int("width").value_or(0) == 640);
    TEST_ASSERT(j->get_int("height").value_or(0) == 640);
    TEST_ASSERT(j->get_string("path").value_or("") == expected_path.string());
  }

  // 2. Small variant download into directory
  {
    const auto out_dir = tmp.dir / "dir_out";
    std::filesystem::create_directories(out_dir);
    grm::ChatGetPhotoOptions small_opts{
        .chat_id = -100888,
        .username = "",
        .output_path = out_dir.string(),
        .variant = grm::ChatPhotoVariant::Small,
    };
    CoutCapture cap;
    auto res = grm::execute_chat_get_photo(rt, small_opts);
    TEST_ASSERT(res.has_value() && *res == 0);
    TEST_ASSERT(last_downloaded_file_id == 11);
    auto j = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(j && j->get_int("file_id").value_or(0) == 11 &&
                j->get_string("variant").value_or("") == "small" &&
                j->get_int("width").value_or(0) == 160 &&
                j->get_int("height").value_or(0) == 160);
    TEST_ASSERT(std::filesystem::exists(j->get_string("path").value_or("")));
  }

  // 3. Basic group avatar download
  {
    grm::ChatGetPhotoOptions basic_opts{
        .chat_id = -555,
        .username = "",
        .output_path = (tmp.dir / "basic.jpg").string(),
        .variant = grm::ChatPhotoVariant::Big,
    };
    CoutCapture cap;
    auto res = grm::execute_chat_get_photo(rt, basic_opts);
    TEST_ASSERT(res.has_value() && *res == 0);
    auto j = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(j && j->get_string("photo_id").value_or("") == "-7001" &&
                j->get_int("width").value_or(0) == 512);
  }

  // 4. Missing photo returns TdError
  {
    grm::ChatGetPhotoOptions none_opts{
        .chat_id = -100999,
        .username = "",
        .output_path = (tmp.dir / "none.jpg").string(),
        .variant = grm::ChatPhotoVariant::Default,
    };
    auto res = grm::execute_chat_get_photo(rt, none_opts);
    TEST_ASSERT(!res.has_value() && res.error().code == grm::ExitCode::TdError);
  }

  std::cout << "[PASS] test_chat_get_photo\n";
}

} // namespace

int main() {
  test_photo_payloads();
  test_photo_arg_validation();
  test_photo_mock_rpc_execution();
  test_photo_daemon_cwd_resolution();
  test_chat_get_photo();
  std::cout << "All test_photo assertions passed successfully!\n";
  return 0;
}
