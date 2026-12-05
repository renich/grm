/// @file test_community.cpp
/// @brief Unit tests for [FUNC-019] and [TECH-014] (`grm community` suite).
#include "grm/app.hpp"
#include "grm/cmd_admin_runtime.hpp"
#include "grm/cmd_community.hpp"
#include "grm/json_utils.hpp"
#include "grm/payloads.hpp"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_map>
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

void write_dummy_file(const std::filesystem::path &path,
                      std::string_view body) {
  std::ofstream out(path);
  out << body;
}

grm::AdminRuntime make_mock_community_runtime(
    const grm::Config &cfg, const grm::CliOptions &opts,
    const std::unordered_map<int64_t, std::string> *cache = nullptr) {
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
        return std::string{};
      },
      .resolve_sender_info =
          [](const grm::JsonValue &) { return grm::SenderInfo{}; },
      .lookup_community =
          [cache](int64_t cid) -> std::optional<grm::JsonValue> {
        if (cache == nullptr) {
          return std::nullopt;
        }
        auto it = cache->find(cid);
        if (it == cache->end()) {
          return std::nullopt;
        }
        auto parsed = grm::JsonValue::parse(it->second);
        if (!parsed) {
          return std::nullopt;
        }
        return std::move(*parsed);
      },
  };
}

// Verifies [TECH-014] TDLib 1.8.71 community payload schemas.
void test_community_payloads() {
  auto p_joined = grm::JsonValue::parse(
      grm::payloads::build_get_joined_communities_payload());
  TEST_ASSERT(p_joined &&
              p_joined->get_type().value_or("") == "getJoinedCommunities");

  auto p_info = grm::JsonValue::parse(
      grm::payloads::build_get_community_full_info_payload(9001));
  TEST_ASSERT(p_info &&
              p_info->get_type().value_or("") == "getCommunityFullInfo" &&
              p_info->get_int("community_id").value_or(0) == 9001);

  auto p_mchats = grm::JsonValue::parse(
      grm::payloads::build_get_community_member_chats_payload(9001, 42));
  TEST_ASSERT(p_mchats &&
              p_mchats->get_type().value_or("") == "getCommunityMemberChats" &&
              p_mchats->get_int("community_id").value_or(0) == 9001);
  auto ms = p_mchats->get_object("member_id");
  TEST_ASSERT(ms && ms->get_type().value_or("") == "messageSenderUser" &&
              ms->get_int("user_id").value_or(0) == 42);

  auto p_suit = grm::JsonValue::parse(
      grm::payloads::build_get_suitable_community_chats_payload());
  TEST_ASSERT(p_suit &&
              p_suit->get_type().value_or("") == "getSuitableCommunityChats");

  auto p_create =
      grm::JsonValue::parse(grm::payloads::build_create_community_payload(
          "Fedora LatAm", -100123, true));
  TEST_ASSERT(p_create &&
              p_create->get_type().value_or("") == "createCommunity" &&
              p_create->get_string("name").value_or("") == "Fedora LatAm" &&
              p_create->get_int("chat_id").value_or(0) == -100123 &&
              p_create->get_bool("is_chat_hidden").value_or(false));

  auto p_name = grm::JsonValue::parse(
      grm::payloads::build_set_community_name_payload(9001, "EVALinux"));
  TEST_ASSERT(p_name && p_name->get_type().value_or("") == "setCommunityName" &&
              p_name->get_int("community_id").value_or(0) == 9001 &&
              p_name->get_string("name").value_or("") == "EVALinux");

  grm::payloads::InputChatPhotoOptions photo_opts;
  photo_opts.kind = grm::payloads::ChatPhotoKind::Static;
  photo_opts.file_path = "/tmp/logo.jpg";
  auto p_photo = grm::JsonValue::parse(
      grm::payloads::build_set_community_photo_payload(9001, photo_opts));
  TEST_ASSERT(p_photo &&
              p_photo->get_type().value_or("") == "setCommunityPhoto" &&
              p_photo->get_int("community_id").value_or(0) == 9001);
  auto ph = p_photo->get_object("photo");
  TEST_ASSERT(ph && ph->get_type().value_or("") == "inputChatPhotoStatic");

  auto p_add = grm::JsonValue::parse(
      grm::payloads::build_add_community_chat_payload(9001, -100555, true));
  TEST_ASSERT(p_add && p_add->get_type().value_or("") == "addCommunityChat" &&
              p_add->get_int("community_id").value_or(0) == 9001 &&
              p_add->get_int("chat_id").value_or(0) == -100555 &&
              p_add->get_bool("is_hidden").value_or(false));

  auto p_rm = grm::JsonValue::parse(
      grm::payloads::build_remove_community_chat_payload(9001, -100555));
  TEST_ASSERT(p_rm && p_rm->get_type().value_or("") == "removeCommunityChat" &&
              p_rm->get_int("community_id").value_or(0) == 9001 &&
              p_rm->get_int("chat_id").value_or(0) == -100555);

  auto p_reqs = grm::JsonValue::parse(
      grm::payloads::build_get_community_add_chat_requests_payload(9001, "next",
                                                                   25));
  TEST_ASSERT(p_reqs &&
              p_reqs->get_type().value_or("") ==
                  "getCommunityAddChatRequests" &&
              p_reqs->get_int("community_id").value_or(0) == 9001 &&
              p_reqs->get_string("offset").value_or("") == "next" &&
              p_reqs->get_int("limit").value_or(0) == 25);

  auto p_one = grm::JsonValue::parse(
      grm::payloads::build_process_community_add_chat_request_payload(
          9001, -100555, true));
  TEST_ASSERT(p_one &&
              p_one->get_type().value_or("") ==
                  "processCommunityAddChatRequest" &&
              p_one->get_int("chat_id").value_or(0) == -100555 &&
              p_one->get_bool("approve").value_or(false));

  auto p_all = grm::JsonValue::parse(
      grm::payloads::build_process_community_add_chat_requests_payload(9001,
                                                                       false));
  TEST_ASSERT(p_all &&
              p_all->get_type().value_or("") ==
                  "processCommunityAddChatRequests" &&
              !p_all->get_bool("approve").value_or(true));

  auto p_del = grm::JsonValue::parse(
      grm::payloads::build_delete_community_payload(9001));
  TEST_ASSERT(p_del && p_del->get_type().value_or("") == "deleteCommunity" &&
              p_del->get_int("community_id").value_or(0) == 9001);

  std::cout << "[PASS] test_community_payloads\n";
}

// Verifies [FUNC-019] argument parsing and negative boundary validation.
void test_community_arg_validation() {
  std::string err;

  grm::CommunityCreateOptions co;
  TEST_ASSERT(grm::parse_community_create_args({"My Community"}, co, err));
  TEST_ASSERT(co.name == "My Community" && co.chat_id == 0 &&
              !co.is_chat_hidden);
  TEST_ASSERT(grm::parse_community_create_args(
      {"--chat", "-100123", "--hidden", "My Community"}, co, err));
  TEST_ASSERT(co.chat_id == -100123 && co.is_chat_hidden);
  TEST_ASSERT(
      grm::parse_community_create_args({"My Community", "-100123"}, co, err));
  TEST_ASSERT(co.chat_id == -100123);
  TEST_ASSERT(!grm::parse_community_create_args({}, co, err));
  TEST_ASSERT(!grm::parse_community_create_args({""}, co, err));
  TEST_ASSERT(
      !grm::parse_community_create_args({"--hidden", "No Chat"}, co, err));
  TEST_ASSERT(!grm::parse_community_create_args(
      {"--chat", "-1001", "Dup", "-1002"}, co, err));

  grm::CommunitySetNameOptions sno;
  TEST_ASSERT(
      grm::parse_community_set_name_args({"9001", "New Name"}, sno, err));
  TEST_ASSERT(sno.community_id == 9001 && sno.name == "New Name");
  TEST_ASSERT(!grm::parse_community_set_name_args({"9001", ""}, sno, err));
  TEST_ASSERT(!grm::parse_community_set_name_args({"0", "Bad"}, sno, err));
  TEST_ASSERT(!grm::parse_community_set_name_args({"9001"}, sno, err));

  grm::CommunitySetPhotoOptions spo;
  TEST_ASSERT(
      grm::parse_community_set_photo_args({"9001", "logo.jpg"}, spo, err));
  TEST_ASSERT(spo.community_id == 9001 && spo.photo.file_path == "logo.jpg");
  TEST_ASSERT(
      grm::parse_community_set_photo_args({"--clear", "9001"}, spo, err));
  TEST_ASSERT(spo.community_id == 9001 && spo.photo.clear);
  TEST_ASSERT(!grm::parse_community_set_photo_args({"--previous", "55", "9001"},
                                                   spo, err));
  TEST_ASSERT(!grm::parse_community_set_photo_args({"9001"}, spo, err));

  grm::CommunityChatsOptions cco;
  TEST_ASSERT(grm::parse_community_chats_args({"9001"}, cco, err));
  TEST_ASSERT(cco.community_id == 9001 && !cco.suitable && cco.member_id == 0);
  TEST_ASSERT(grm::parse_community_chats_args({"--suitable"}, cco, err));
  TEST_ASSERT(cco.suitable && cco.community_id == 0);
  TEST_ASSERT(
      grm::parse_community_chats_args({"--member", "42", "9001"}, cco, err));
  TEST_ASSERT(cco.community_id == 9001 && cco.member_id == 42);
  TEST_ASSERT(
      !grm::parse_community_chats_args({"--suitable", "9001"}, cco, err));
  TEST_ASSERT(!grm::parse_community_chats_args({"--suitable", "--member", "42"},
                                               cco, err));
  TEST_ASSERT(!grm::parse_community_chats_args({}, cco, err));

  grm::CommunityChatLinkOptions clo;
  TEST_ASSERT(grm::parse_community_add_chat_args(
      {"--hidden", "9001", "-100123"}, clo, err));
  TEST_ASSERT(clo.community_id == 9001 && clo.chat_id == -100123 &&
              clo.is_hidden);
  TEST_ASSERT(grm::parse_community_rm_chat_args({"9001", "-100123"}, clo, err));
  TEST_ASSERT(clo.community_id == 9001 && clo.chat_id == -100123);
  TEST_ASSERT(!grm::parse_community_rm_chat_args(
      {"--hidden", "9001", "-100123"}, clo, err));

  grm::CommunityRequestsOptions ro;
  TEST_ASSERT(grm::parse_community_requests_args(
      {"--offset", "tok", "-n", "10", "9001"}, ro, err));
  TEST_ASSERT(ro.community_id == 9001 && ro.offset == "tok" && ro.limit == 10);
  TEST_ASSERT(
      !grm::parse_community_requests_args({"-n", "0", "9001"}, ro, err));

  grm::CommunityProcessRequestOptions pro;
  TEST_ASSERT(
      grm::parse_community_process_args({"9001", "-100123"}, pro, true, err));
  TEST_ASSERT(pro.community_id == 9001 && pro.chat_id == -100123 && !pro.all);
  TEST_ASSERT(
      grm::parse_community_process_args({"--all", "9001"}, pro, false, err));
  TEST_ASSERT(pro.community_id == 9001 && pro.all && pro.chat_id == 0);
  TEST_ASSERT(!grm::parse_community_process_args({"--all", "9001", "-100123"},
                                                 pro, true, err));
  TEST_ASSERT(!grm::parse_community_process_args({"9001"}, pro, true, err));

  std::cout << "[PASS] test_community_arg_validation\n";
}

// Verifies [FUNC-019] --dry-run previews across all mutating community
// commands.
void test_community_dry_run_mutations() {
  grm::Config cfg;
  grm::CliOptions dry_opts;
  dry_opts.format = grm::fmt::OutputFormat::Json;
  dry_opts.dry_run = true;
  grm::AdminRuntime rt = make_mock_community_runtime(cfg, dry_opts);

  auto run_dry = [&](const std::vector<std::string> &args,
                     std::string_view expected_action) {
    CoutCapture cap;
    auto res = grm::cmd_community(rt, args);
    TEST_ASSERT(res.has_value() && *res == 0);
    auto j = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("status").value_or("") == "dry_run");
    TEST_ASSERT(j->get_string("action").value_or("") == expected_action);
    TEST_ASSERT(j->get_bool("dry_run").value_or(false));
    return cap.buf.str();
  };

  auto c1 = run_dry({"create", "--chat", "-1001", "MxOS"}, "community.create");
  TEST_ASSERT(c1.contains("createCommunity"));
  auto c2 = run_dry({"set-name", "9001", "MxOS Hub"}, "community.set_name");
  TEST_ASSERT(c2.contains("setCommunityName"));
  auto c3 =
      run_dry({"set-photo", "9001", "/tmp/logo.jpg"}, "community.set_photo");
  TEST_ASSERT(c3.contains("setCommunityPhoto"));
  auto c4 =
      run_dry({"add-chat", "--hidden", "9001", "-1002"}, "community.add_chat");
  TEST_ASSERT(c4.contains("addCommunityChat"));
  auto c5 = run_dry({"rm-chat", "9001", "-1002"}, "community.rm_chat");
  TEST_ASSERT(c5.contains("removeCommunityChat"));
  auto c6 = run_dry({"approve", "9001", "-1002"}, "community.approve");
  TEST_ASSERT(c6.contains("processCommunityAddChatRequest"));
  auto c7 = run_dry({"deny", "--all", "9001"}, "community.deny");
  TEST_ASSERT(c7.contains("processCommunityAddChatRequests"));
  auto c8 = run_dry({"delete", "9001"}, "community.delete");
  TEST_ASSERT(c8.contains("deleteCommunity"));

  std::cout << "[PASS] test_community_dry_run_mutations\n";
}

// Verifies [FUNC-019] and [TECH-014] live mocked TDLib RPC flows.
void test_community_mock_rpc_execution() {
  TempDirGuard tmp(std::filesystem::temp_directory_path() / "grm_comm_test");
  const auto logo = tmp.dir / "logo.jpg";
  write_dummy_file(logo, "jpeg");

  std::unordered_map<int64_t, std::string> cache;
  cache[9001] =
      R"({"@type":"community","id":9001,"have_access":true,"name":"EVALinux Ecosystem","date":1764900000,"status":{"@type":"communityMemberStatusCreator"},"permissions":{"@type":"communityPermissions","can_edit_chat_list":true},"are_chats_collapsed":false})";

  grm::Config cfg;
  grm::CliOptions json_opts;
  json_opts.format = grm::fmt::OutputFormat::Json;
  json_opts.client_cwd = tmp.dir.string();
  grm::AdminRuntime rt = make_mock_community_runtime(cfg, json_opts, &cache);

  std::vector<std::pair<std::string, std::string>> calls;
  grm::
      admin_detail::
          ScopedRpcOverride rpc([&calls](
                                    const std::string &method,
                                    std::string_view payload, double) -> std::
                                                                          expected<
                                                                              grm::
                                                                                  JsonValue,
                                                                              std::
                                                                                  string> {
                                                                            calls
                                                                                .emplace_back(
                                                                                    method,
                                                                                    std::string(
                                                                                        payload));
                                                                            if (method ==
                                                                                "getJoinedCommunities") {
                                                                              return *grm::JsonValue::
                                                                                  parse(
                                                                                      R"({"@type":"communities","community_ids":[9001]})");
                                                                            }
                                                                            if (method ==
                                                                                "getCommunityFullInfo") {
                                                                              return *grm::JsonValue::
                                                                                  parse(
                                                                                      R"({"@type":"communityFullInfo","photo":{"@type":"chatPhoto","id":"-88001","sizes":[]},"chats":[{"@type":"communityChat","chat_id":-100111,"can_view_history":true,"is_hidden":false},{"@type":"communityChat","chat_id":-100222,"can_view_history":false,"is_hidden":true}],"administrator_count":3,"banned_count":1,"add_chat_request_count":2})");
                                                                            }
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
                                                                              return *grm::JsonValue::
                                                                                  parse(std::format(
                                                                                      R"({{"@type":"chat","id":{},"title":"Chat {}","type":{{"@type":"chatTypeSupergroup","supergroup_id":1,"is_channel":true}}}})",
                                                                                      cid,
                                                                                      cid));
                                                                            }
                                                                            if (method ==
                                                                                "getSuitableCommunityChats") {
                                                                              return *grm::JsonValue::
                                                                                  parse(
                                                                                      R"({"@type":"chats","total_count":1,"chat_ids":[-100333]})");
                                                                            }
                                                                            if (method ==
                                                                                "getCommunityMemberChats") {
                                                                              return *grm::JsonValue::
                                                                                  parse(
                                                                                      R"({"@type":"communityMemberChats","owned_chat_ids":[-100111],"joined_chat_ids":[-100222]})");
                                                                            }
                                                                            if (method ==
                                                                                "createCommunity") {
                                                                              return *grm::JsonValue::
                                                                                  parse(
                                                                                      R"({"@type":"communityId","id":9002})");
                                                                            }
                                                                            if (method ==
                                                                                "getCommunityAddChatRequests") {
                                                                              return *grm::JsonValue::
                                                                                  parse(
                                                                                      R"({"@type":"communityAddChatRequests","total_count":1,"requests":[{"@type":"communityAddChatRequest","chat_id":-100444,"is_hidden":false,"sender_user_id":77,"date":1764900100}],"next_offset":"off2"})");
                                                                            }
                                                                            return *grm::JsonValue::
                                                                                parse(
                                                                                    R"({"@type":"ok"})");
                                                                          });

  // 1. community ls -F json
  {
    CoutCapture cap;
    TEST_ASSERT(grm::cmd_community(rt, {"ls"}).value_or(-1) == 0);
    auto arr = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(arr && arr->is_array());
    const auto rows = arr->as_array();
    TEST_ASSERT(rows.size() == 1);
    TEST_ASSERT(rows[0].get_int("id").value_or(0) == 9001);
    TEST_ASSERT(rows[0].get_string("title").value_or("") ==
                "EVALinux Ecosystem");
    TEST_ASSERT(rows[0].get_string("status").value_or("") == "creator");
    TEST_ASSERT(rows[0].get_int("chat_count").value_or(0) == 2);
    const auto cids = rows[0].get_array("chat_ids");
    TEST_ASSERT(cids.size() == 2 && cids[0].as_int64().value_or(0) == -100111);
  }

  // 2. community info 9001 -F json
  {
    CoutCapture cap;
    TEST_ASSERT(grm::cmd_community(rt, {"info", "9001"}).value_or(-1) == 0);
    auto j = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(j && j->get_int("id").value_or(0) == 9001);
    TEST_ASSERT(j->get_string("title").value_or("") == "EVALinux Ecosystem");
    TEST_ASSERT(j->get_string("status").value_or("") == "creator");
    TEST_ASSERT(j->get_bool("has_photo").value_or(false));
    TEST_ASSERT(j->get_string("photo_id").value_or("") == "-88001");
    TEST_ASSERT(j->get_int("administrator_count").value_or(0) == 3);
    TEST_ASSERT(j->get_int("add_chat_request_count").value_or(0) == 2);
  }

  // 3. community create returns created community_id
  {
    CoutCapture cap;
    TEST_ASSERT(grm::cmd_community(rt, {"create", "New Comm"}).value_or(-1) ==
                0);
    auto j = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(j && j->get_string("status").value_or("") == "success" &&
                j->get_int("community_id").value_or(0) == 9002);
  }

  // 4. community set-name & set-photo (relative path resolved via client_cwd)
  {
    CoutCapture cap;
    TEST_ASSERT(
        grm::cmd_community(rt, {"set-name", "9001", "Renamed"}).value_or(-1) ==
        0);
    TEST_ASSERT(calls.back().first == "setCommunityName");
  }
  {
    CoutCapture cap;
    TEST_ASSERT(grm::cmd_community(rt, {"set-photo", "9001", "logo.jpg"})
                    .value_or(-1) == 0);
    TEST_ASSERT(calls.back().first == "setCommunityPhoto");
    TEST_ASSERT(calls.back().second.contains(logo.string()));
  }

  // 5. community chats (default, --suitable, --member)
  {
    CoutCapture cap;
    TEST_ASSERT(grm::cmd_community(rt, {"chats", "9001"}).value_or(-1) == 0);
    auto arr = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(arr && arr->as_array().size() == 2);
  }
  {
    CoutCapture cap;
    TEST_ASSERT(grm::cmd_community(rt, {"chats", "--suitable"}).value_or(-1) ==
                0);
    auto arr = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(arr && arr->as_array().size() == 1 &&
                arr->as_array()[0].get_int("chat_id").value_or(0) == -100333);
  }
  {
    CoutCapture cap;
    TEST_ASSERT(grm::cmd_community(rt, {"chats", "--member", "77", "9001"})
                    .value_or(-1) == 0);
    auto arr = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(arr && arr->as_array().size() == 2);
  }

  // 6. add-chat, rm-chat, requests, approve, deny, delete
  {
    CoutCapture cap;
    TEST_ASSERT(
        grm::cmd_community(rt, {"add-chat", "9001", "-100333"}).value_or(-1) ==
        0);
    TEST_ASSERT(calls.back().first == "addCommunityChat");
  }
  {
    CoutCapture cap;
    TEST_ASSERT(
        grm::cmd_community(rt, {"rm-chat", "9001", "-100333"}).value_or(-1) ==
        0);
    TEST_ASSERT(calls.back().first == "removeCommunityChat");
  }
  {
    CoutCapture cap;
    TEST_ASSERT(grm::cmd_community(rt, {"requests", "9001"}).value_or(-1) == 0);
    auto arr = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(arr && arr->as_array().size() == 1 &&
                arr->as_array()[0].get_int("chat_id").value_or(0) == -100444);
  }
  {
    CoutCapture cap;
    TEST_ASSERT(
        grm::cmd_community(rt, {"approve", "9001", "-100444"}).value_or(-1) ==
        0);
    TEST_ASSERT(calls.back().first == "processCommunityAddChatRequest");
  }
  {
    CoutCapture cap;
    TEST_ASSERT(
        grm::cmd_community(rt, {"deny", "--all", "9001"}).value_or(-1) == 0);
    TEST_ASSERT(calls.back().first == "processCommunityAddChatRequests");
  }
  {
    CoutCapture cap;
    TEST_ASSERT(grm::cmd_community(rt, {"delete", "9001"}).value_or(-1) == 0);
    TEST_ASSERT(calls.back().first == "deleteCommunity");
  }

  // 7. Unknown subcommand returns Usage error
  {
    auto bad = grm::cmd_community(rt, {"bogus"});
    TEST_ASSERT(!bad.has_value() && bad.error().code == grm::ExitCode::Usage);
  }

  std::cout << "[PASS] test_community_mock_rpc_execution\n";
}

// Regression test for GitHub #4: single-shot CLI commands targeting a
// community_id must pre-warm TDLib's community cache via getJoinedCommunities
// and getCommunityFullInfo when lookup_community misses, while warmed sessions
// skip redundant pre-warming RPCs and --dry-run issues zero RPCs.
void test_community_cold_cache_prewarming() {
  TempDirGuard tmp(std::filesystem::temp_directory_path() /
                   "grm_comm_cold_test");
  const auto logo = tmp.dir / "logo.jpg";
  write_dummy_file(logo, "jpeg");

  grm::Config cfg;
  grm::CliOptions json_opts;
  json_opts.format = grm::fmt::OutputFormat::Json;
  json_opts.client_cwd = tmp.dir.string();

  const std::vector<std::vector<std::string>> cold_commands = {
      {"set-name", "9001", "Renamed"},
      {"set-photo", "--static", "9001", "logo.jpg"},
      {"chats", "--member", "77", "9001"},
      {"add-chat", "9001", "-100333"},
      {"rm-chat", "9001", "-100333"},
      {"requests", "9001"},
      {"approve", "9001", "-100444"},
      {"deny", "--all", "9001"},
      {"delete", "9001"},
  };

  for (const auto &cmd_args : cold_commands) {
    bool joined_loaded = false;
    bool full_info_loaded = false;
    std::vector<std::string> methods;

    // Empty cache simulates a cold single-shot CLI process.
    grm::AdminRuntime cold_rt =
        make_mock_community_runtime(cfg, json_opts, nullptr);
    grm::admin_detail::ScopedRpcOverride
        rpc([&](const std::string &method, std::string_view payload, double) -> std::
                                                                                 expected<
                                                                                     grm::
                                                                                         JsonValue,
                                                                                     std::
                                                                                         string> {
                                                                                   methods
                                                                                       .push_back(
                                                                                           method);
                                                                                   if (method ==
                                                                                       "getJoinedCommunities") {
                                                                                     joined_loaded =
                                                                                         true;
                                                                                     return *grm::JsonValue::
                                                                                         parse(
                                                                                             R"({"@type":"communities","community_ids":[9001]})");
                                                                                   }
                                                                                   if (method ==
                                                                                       "getCommunityFullInfo") {
                                                                                     auto req =
                                                                                         grm::JsonValue::
                                                                                             parse(
                                                                                                 payload);
                                                                                     if (req &&
                                                                                         req->get_int(
                                                                                                "community_id")
                                                                                                 .value_or(
                                                                                                     0) ==
                                                                                             9001) {
                                                                                       full_info_loaded =
                                                                                           true;
                                                                                     }
                                                                                     return *grm::JsonValue::
                                                                                         parse(
                                                                                             R"({"@type":"communityFullInfo","chats":[],"administrator_count":1,"banned_count":0,"add_chat_request_count":0})");
                                                                                   }
                                                                                   if (method ==
                                                                                       "getChat") {
                                                                                     return *grm::JsonValue::
                                                                                         parse(
                                                                                             R"({"@type":"chat","id":-100333,"title":"Chat","type":{"@type":"chatTypeSupergroup","supergroup_id":1,"is_channel":true}})");
                                                                                   }
                                                                                   // Simulate TDLib 1.8.71 rejecting cold community-ID RPCs with 400.
                                                                                   if (!joined_loaded ||
                                                                                       !full_info_loaded) {
                                                                                     return *grm::JsonValue::
                                                                                         parse(
                                                                                             R"({"@type":"error","code":400,"message":"Community not found"})");
                                                                                   }
                                                                                   if (method ==
                                                                                       "getCommunityMemberChats") {
                                                                                     return *grm::JsonValue::
                                                                                         parse(
                                                                                             R"({"@type":"communityMemberChats","owned_chat_ids":[-100333],"joined_chat_ids":[]})");
                                                                                   }
                                                                                   if (method ==
                                                                                       "getCommunityAddChatRequests") {
                                                                                     return *grm::JsonValue::
                                                                                         parse(
                                                                                             R"({"@type":"communityAddChatRequests","total_count":0,"requests":[],"next_offset":""})");
                                                                                   }
                                                                                   return *grm::JsonValue::
                                                                                       parse(
                                                                                           R"({"@type":"ok"})");
                                                                                 });

    CoutCapture cap;
    auto res = grm::cmd_community(cold_rt, cmd_args);
    TEST_ASSERT(res.has_value() && *res == 0);
    TEST_ASSERT(joined_loaded && full_info_loaded);
    TEST_ASSERT(methods.size() >= 3 && methods[0] == "getJoinedCommunities" &&
                methods[1] == "getCommunityFullInfo");
  }

  // Cold info and default chats warm getJoinedCommunities once before
  // getCommunityFullInfo without calling getCommunityFullInfo twice.
  for (const auto &cmd_args : std::vector<std::vector<std::string>>{
           {"info", "9001"},
           {"chats", "9001"},
       }) {
    std::vector<std::string> methods;
    grm::AdminRuntime cold_rt =
        make_mock_community_runtime(cfg, json_opts, nullptr);
    grm::admin_detail::ScopedRpcOverride rpc([&](const std::string &method,
                                                 std::string_view, double)
                                                 -> std::expected<
                                                     grm::JsonValue,
                                                     std::string> {
      methods.push_back(method);
      if (method == "getJoinedCommunities") {
        return *grm::JsonValue::parse(
            R"({"@type":"communities","community_ids":[9001]})");
      }
      if (method == "getCommunityFullInfo") {
        return *grm::JsonValue::parse(
            R"({"@type":"communityFullInfo","chats":[],"administrator_count":1,"banned_count":0,"add_chat_request_count":0})");
      }
      return *grm::JsonValue::parse(R"({"@type":"ok"})");
    });
    CoutCapture cap;
    auto res = grm::cmd_community(cold_rt, cmd_args);
    TEST_ASSERT(res.has_value() && *res == 0);
    TEST_ASSERT(methods.size() == 2 && methods[0] == "getJoinedCommunities" &&
                methods[1] == "getCommunityFullInfo");
  }

  // Warmed cache (e.g. persistent daemon) skips redundant pre-warming RPCs.
  {
    std::unordered_map<int64_t, std::string> warm_cache;
    warm_cache[9001] =
        R"({"@type":"community","id":9001,"have_access":true,"name":"Warm"})";
    grm::AdminRuntime warm_rt =
        make_mock_community_runtime(cfg, json_opts, &warm_cache);
    std::vector<std::string> methods;
    grm::admin_detail::ScopedRpcOverride rpc(
        [&](const std::string &method, std::string_view,
            double) -> std::expected<grm::JsonValue, std::string> {
          methods.push_back(method);
          return *grm::JsonValue::parse(R"({"@type":"ok"})");
        });
    CoutCapture cap;
    auto res = grm::cmd_community(
        warm_rt, {"set-photo", "--static", "9001", "logo.jpg"});
    TEST_ASSERT(res.has_value() && *res == 0);
    TEST_ASSERT(methods.size() == 1 && methods[0] == "setCommunityPhoto");
  }

  // --dry-run must never issue pre-warming RPCs even when cold.
  {
    grm::CliOptions dry_opts = json_opts;
    dry_opts.dry_run = true;
    grm::AdminRuntime dry_rt =
        make_mock_community_runtime(cfg, dry_opts, nullptr);
    size_t rpc_count = 0;
    grm::admin_detail::ScopedRpcOverride rpc(
        [&](const std::string &, std::string_view,
            double) -> std::expected<grm::JsonValue, std::string> {
          ++rpc_count;
          return *grm::JsonValue::parse(R"({"@type":"ok"})");
        });
    CoutCapture cap;
    auto res = grm::cmd_community(dry_rt, {"set-name", "9001", "Dry"});
    TEST_ASSERT(res.has_value() && *res == 0);
    TEST_ASSERT(rpc_count == 0);
  }

  std::cout << "[PASS] test_community_cold_cache_prewarming\n";
}

} // namespace

int main() {
  test_community_payloads();
  test_community_arg_validation();
  test_community_dry_run_mutations();
  test_community_mock_rpc_execution();
  test_community_cold_cache_prewarming();
  std::cout << "All test_community assertions passed successfully!\n";
  return 0;
}
