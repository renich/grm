#include "grm/cmd_admin_runtime.hpp"
#include "grm/cmd_invite.hpp"
#include "grm/cmd_member.hpp"
#include "grm/cmd_session.hpp"
#include "grm/cmd_user.hpp"
#include "grm/json_utils.hpp"
#include "grm/payloads.hpp"
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <unistd.h>
#include <utility>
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

struct CinRedirect {
  std::istringstream buf;
  std::streambuf *orig{nullptr};
  explicit CinRedirect(std::string input)
      : buf(std::move(input)), orig(std::cin.rdbuf(buf.rdbuf())) {}
  ~CinRedirect() { std::cin.rdbuf(orig); }
  CinRedirect(const CinRedirect &) = delete;
  CinRedirect &operator=(const CinRedirect &) = delete;
  CinRedirect(CinRedirect &&) = delete;
  CinRedirect &operator=(CinRedirect &&) = delete;
};

struct TempFileSpec {
  std::string_view suffix;
  std::string_view content;
};

struct TempFile {
  std::filesystem::path path;
  explicit TempFile(TempFileSpec spec) {
    path = std::filesystem::temp_directory_path() /
           std::format("grm_test_{}_{}", static_cast<long>(::getpid()),
                       spec.suffix);
    std::ofstream out(path);
    out << spec.content;
  }
  ~TempFile() {
    std::error_code ec;
    std::filesystem::remove(path, ec);
  }
  TempFile(const TempFile &) = delete;
  TempFile &operator=(const TempFile &) = delete;
  TempFile(TempFile &&) = delete;
  TempFile &operator=(TempFile &&) = delete;
};

grm::AdminRuntime make_test_runtime(const grm::Config &cfg,
                                    const grm::CliOptions &opts,
                                    std::string *help_cmd = nullptr,
                                    std::string *help_sub = nullptr) {
  return grm::AdminRuntime{
      .client = nullptr,
      .config = &cfg,
      .options = &opts,
      .ensure_authenticated =
          [] -> std::expected<grm::TdClient *, grm::AdminError> {
        return std::unexpected(grm::AdminError{
            .code = grm::ExitCode::Auth,
            .message = "Not authenticated",
        });
      },
      .ensure_chat_loaded = [](int64_t) {},
      .print_help =
          [help_cmd, help_sub](std::string_view cmd, std::string_view subcmd) {
            if (help_cmd != nullptr) {
              *help_cmd = std::string(cmd);
            }
            if (help_sub != nullptr) {
              *help_sub = std::string(subcmd);
            }
          },
      .read_password =
          [](std::string_view) -> std::expected<std::string, grm::AdminError> {
        return std::string("secret");
      },
      .resolve_sender_info = [](const grm::JsonValue &msg) -> grm::SenderInfo {
        if (auto s = msg.get_object("sender_id")) {
          if (s->get_type().value_or("") == "messageSenderUser") {
            const int64_t uid = s->get_int("user_id").value_or(0);
            return {
                .chosen_name = "@user" + std::to_string(uid),
                .full_name = "User " + std::to_string(uid),
                .username = "user" + std::to_string(uid),
                .id = uid,
            };
          }
          if (s->get_type().value_or("") == "messageSenderChat") {
            const int64_t cid = s->get_int("chat_id").value_or(0);
            return {
                .chosen_name = "Chat " + std::to_string(cid),
                .full_name = "Chat " + std::to_string(cid),
                .username = "",
                .id = cid,
            };
          }
        }
        return {};
      },
      .lookup_community = nullptr,
  };
}

grm::AdminRuntime make_mock_rpc_runtime(const grm::Config &cfg,
                                        const grm::CliOptions &opts) {
  auto rt = make_test_runtime(cfg, opts);
  rt.ensure_authenticated =
      [] -> std::expected<grm::TdClient *, grm::AdminError> { return nullptr; };
  return rt;
}

grm::JsonValue
run_dry_mutation(const grm::Config &cfg, const grm::CliOptions &dry_opts,
                 const std::function<std::expected<int, grm::AdminError>(
                     grm::AdminRuntime &)> &fn) {
  grm::AdminRuntime rt = make_test_runtime(cfg, dry_opts);
  CoutCapture cap;
  auto res = fn(rt);
  TEST_ASSERT(res.has_value() && *res == 0);
  auto j = grm::JsonValue::parse(cap.buf.str());
  TEST_ASSERT(j.has_value());
  TEST_ASSERT(j->get_string("status").value_or("") == "dry_run");
  return *j;
}

void test_member_payload_builders() {
  using namespace grm::payloads;

  // All 8 SupergroupMembersFilter variants (TDLib 1.8.70)
  {
    auto p1 = grm::JsonValue::parse(build_get_supergroup_members_payload({
        .supergroup_id = 12345,
        .filter = SupergroupMemberFilterKind::Recent,
        .query = "",
        .topic_id = 0,
        .offset = 10,
        .limit = 25,
    }));
    if (!p1) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(p1->get_type().value_or("") == "getSupergroupMembers");
    TEST_ASSERT(p1->get_int("supergroup_id").value_or(0) == 12345);
    TEST_ASSERT(p1->get_int("offset").value_or(-1) == 10);
    TEST_ASSERT(p1->get_int("limit").value_or(0) == 25);
    auto f1 = p1->get_object("filter");
    TEST_ASSERT(f1.has_value() &&
                f1->get_type().value_or("") == "supergroupMembersFilterRecent");

    auto p_mention =
        grm::JsonValue::parse(build_get_supergroup_members_payload({
            .supergroup_id = 99,
            .filter = SupergroupMemberFilterKind::Mention,
            .query = "al\"ice",
            .topic_id = 42,
            .offset = 0,
            .limit = 50,
        }));
    if (!p_mention) {
      TEST_ASSERT(false);
      return;
    }
    auto fm = p_mention->get_object("filter");
    if (!fm) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(fm->get_type().value_or("") ==
                "supergroupMembersFilterMention");
    TEST_ASSERT(fm->get_string("query").value_or("") == "al\"ice");
    auto topic = fm->get_object("topic_id");
    if (!topic) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(topic->get_type().value_or("") == "messageTopicForum");
    TEST_ASSERT(topic->get_int("forum_topic_id").value_or(0) == 42);

    const std::vector<std::pair<SupergroupMemberFilterKind, std::string>>
        cases = {
            {
                SupergroupMemberFilterKind::Contacts,
                "supergroupMembersFilterContacts",
            },
            {
                SupergroupMemberFilterKind::Administrators,
                "supergroupMembersFilterAdministrators",
            },
            {
                SupergroupMemberFilterKind::Search,
                "supergroupMembersFilterSearch",
            },
            {
                SupergroupMemberFilterKind::Restricted,
                "supergroupMembersFilterRestricted",
            },
            {
                SupergroupMemberFilterKind::Banned,
                "supergroupMembersFilterBanned",
            },
            {
                SupergroupMemberFilterKind::Bots,
                "supergroupMembersFilterBots",
            },
    };
    for (const auto &[kind, expected_type] : cases) {
      auto parsed = grm::JsonValue::parse(build_get_supergroup_members_payload({
          .supergroup_id = 1,
          .filter = kind,
          .query = "q",
          .topic_id = 0,
          .offset = 0,
          .limit = 50,
      }));
      if (!parsed) {
        TEST_ASSERT(false);
        return;
      }
      auto f = parsed->get_object("filter");
      TEST_ASSERT(f.has_value() && f->get_type().value_or("") == expected_type);
    }
  }

  // searchChatMembers & ChatMembersFilter
  {
    auto s_all = grm::JsonValue::parse(build_search_chat_members_payload({
        .chat_id = -100,
        .query = "bob",
        .limit = 20,
        .filter = ChatMemberFilterKind::All,
        .topic_id = 0,
    }));
    if (!s_all) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(s_all->get_type().value_or("") == "searchChatMembers");
    TEST_ASSERT(!s_all->get_object("filter").has_value());

    auto s_adm = grm::JsonValue::parse(build_search_chat_members_payload({
        .chat_id = -100,
        .query = "bob",
        .limit = 20,
        .filter = ChatMemberFilterKind::Administrators,
        .topic_id = 0,
    }));
    if (!s_adm) {
      TEST_ASSERT(false);
      return;
    }
    auto fa = s_adm->get_object("filter");
    TEST_ASSERT(fa.has_value() && fa->get_type().value_or("") ==
                                      "chatMembersFilterAdministrators");
  }

  // Promote: all 18 chatAdministratorRights fields (TDLib 1.8.70)
  {
    ChatAdminRights rights;
    rights.can_manage_chat = true;
    rights.can_manage_tags = true;
    rights.can_send_welcome_messages = true;
    rights.can_manage_direct_messages = true;
    rights.is_anonymous = true;
    auto p = grm::JsonValue::parse(
        build_promote_chat_member_payload(-100555, 777, rights, false));
    if (!p) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(p->get_type().value_or("") == "setChatMemberStatus");
    auto st = p->get_object("status");
    if (!st) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(st->get_type().value_or("") == "chatMemberStatusAdministrator");
    TEST_ASSERT(!st->get_bool("can_be_edited").value_or(true));
    auto r = st->get_object("rights");
    if (!r) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(r->get_type().value_or("") == "chatAdministratorRights");
    TEST_ASSERT(r->get_bool("can_manage_chat").value_or(false));
    TEST_ASSERT(r->get_bool("can_manage_tags").value_or(false));
    TEST_ASSERT(r->get_bool("can_send_welcome_messages").value_or(false));
    TEST_ASSERT(r->get_bool("can_manage_direct_messages").value_or(false));
    TEST_ASSERT(r->get_bool("is_anonymous").value_or(false));
    TEST_ASSERT(!r->get_bool("can_change_info").value_or(true));
    TEST_ASSERT(r->get_bool("can_post_stories").has_value());
    TEST_ASSERT(r->get_bool("can_edit_stories").has_value());
    TEST_ASSERT(r->get_bool("can_delete_stories").has_value());
  }

  // Restrict: all 16 chatPermissions fields (TDLib 1.8.70)
  {
    ChatPermissionsOptions perms;
    perms.can_send_basic_messages = true;
    perms.can_edit_tag = true;
    perms.can_create_topics = true;
    auto p = grm::JsonValue::parse(
        build_restrict_chat_member_payload(-100555, 777, perms, 1750000000));
    if (!p) {
      TEST_ASSERT(false);
      return;
    }
    auto st = p->get_object("status");
    if (!st) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(st->get_type().value_or("") == "chatMemberStatusRestricted");
    TEST_ASSERT(st->get_bool("is_member").value_or(false));
    TEST_ASSERT(st->get_int("restricted_until_date").value_or(0) == 1750000000);
    auto pm = st->get_object("permissions");
    if (!pm) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(pm->get_type().value_or("") == "chatPermissions");
    TEST_ASSERT(pm->get_bool("can_send_basic_messages").value_or(false));
    TEST_ASSERT(pm->get_bool("can_edit_tag").value_or(false));
    TEST_ASSERT(pm->get_bool("can_create_topics").value_or(false));
    TEST_ASSERT(!pm->get_bool("can_send_audios").value_or(true));
    TEST_ASSERT(pm->get_bool("can_react_to_messages").has_value());
  }

  // Tag, transferChatOwnership, audit-log
  {
    auto tag_p = grm::JsonValue::parse(
        build_set_chat_member_tag_payload(-1001, 42, "dev \"lead\""));
    if (!tag_p) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(tag_p->get_type().value_or("") == "setChatMemberTag");
    TEST_ASSERT(tag_p->get_string("tag").value_or("") == "dev \"lead\"");

    auto own_p = grm::JsonValue::parse(
        build_transfer_chat_ownership_payload(-1001, 42, "p@ss\\word\"1"));
    if (!own_p) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(own_p->get_type().value_or("") == "transferChatOwnership");
    TEST_ASSERT(own_p->get_string("password").value_or("") == "p@ss\\word\"1");

    ChatEventLogFiltersOptions f;
    f.member_tag_changes = true;
    f.subscription_extensions = true;
    auto ev_p = grm::JsonValue::parse(build_get_chat_event_log_payload({
        .chat_id = -1001,
        .query = "tag",
        .from_event_id = 9001234567890123LL,
        .limit = 25,
        .has_filters = true,
        .filters = f,
        .user_ids = {11, 22},
    }));
    if (!ev_p) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(ev_p->get_type().value_or("") == "getChatEventLog");
    TEST_ASSERT(ev_p->get_string("from_event_id").value_or("") ==
                "9001234567890123");
    auto fo = ev_p->get_object("filters");
    if (!fo) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(fo->get_type().value_or("") == "chatEventLogFilters");
    TEST_ASSERT(fo->get_bool("member_tag_changes").value_or(false));
    TEST_ASSERT(fo->get_bool("subscription_extensions").value_or(false));
    TEST_ASSERT(!fo->get_bool("message_edits").value_or(true));
    TEST_ASSERT(ev_p->get_array("user_ids").size() == 2);
  }
  std::cout << "[PASS] test_member_payload_builders\n";
}

void test_invite_user_session_payload_builders() {
  using namespace grm::payloads;

  // Invite builders
  {
    auto ls_p = grm::JsonValue::parse(build_get_chat_invite_links_payload({
        .chat_id = -10099,
        .creator_user_id = 55,
        .is_revoked = true,
        .offset_date = 0,
        .offset_invite_link = "",
        .limit = 10,
    }));
    if (!ls_p) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(ls_p->get_type().value_or("") == "getChatInviteLinks");
    TEST_ASSERT(ls_p->get_bool("is_revoked").value_or(false));

    auto cr_p = grm::JsonValue::parse(build_create_chat_invite_link_payload({
        .chat_id = -10099,
        .name = "Team \"Alpha\"",
        .expiration_date = 1800000000,
        .member_limit = 0,
        .creates_join_request = true,
    }));
    if (!cr_p) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(cr_p->get_type().value_or("") == "createChatInviteLink");
    TEST_ASSERT(cr_p->get_string("name").value_or("") == "Team \"Alpha\"");
    TEST_ASSERT(cr_p->get_bool("creates_join_request").value_or(false));

    auto apr_all =
        grm::JsonValue::parse(build_process_chat_join_requests_payload(
            -10099, "https://t.me/+x", false));
    if (!apr_all) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(apr_all->get_type().value_or("") == "processChatJoinRequests");
    TEST_ASSERT(!apr_all->get_bool("approve").value_or(true));
  }

  // User/Contact/Block/Saved-tag builders
  {
    auto add_p = grm::JsonValue::parse(
        build_add_contact_payload(77,
                                  {
                                      .phone_number = "+523331234567",
                                      .first_name = "Alice",
                                      .last_name = "Dev",
                                      .note = "Met at \"FOSS\" conf",
                                  },
                                  true));
    if (!add_p) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(add_p->get_type().value_or("") == "addContact");
    TEST_ASSERT(add_p->get_bool("share_phone_number").value_or(false));
    auto c = add_p->get_object("contact");
    if (!c) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(c->get_type().value_or("") == "importedContact");
    auto note = c->get_object("note");
    if (!note) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(note->get_type().value_or("") == "formattedText");
    TEST_ASSERT(note->get_string("text").value_or("") ==
                "Met at \"FOSS\" conf");

    auto blk_p = grm::JsonValue::parse(
        build_set_message_sender_block_list_payload(-10088, true, true));
    if (!blk_p) {
      TEST_ASSERT(false);
      return;
    }
    auto sender = blk_p->get_object("sender_id");
    TEST_ASSERT(sender.has_value() &&
                sender->get_type().value_or("") == "messageSenderChat");
    auto bl = blk_p->get_object("block_list");
    TEST_ASSERT(bl.has_value() &&
                bl->get_type().value_or("") == "blockListStories");

    auto unblk_p = grm::JsonValue::parse(
        build_set_message_sender_block_list_payload(42, false));
    if (!unblk_p) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(!unblk_p->get_object("block_list").has_value());

    auto tag_lbl = grm::JsonValue::parse(
        build_set_saved_messages_tag_label_payload("🔥", 0, "Urgent"));
    if (!tag_lbl) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(tag_lbl->get_type().value_or("") == "setSavedMessagesTagLabel");
    auto rt = tag_lbl->get_object("tag");
    TEST_ASSERT(rt.has_value() &&
                rt->get_type().value_or("") == "reactionTypeEmoji");
    TEST_ASSERT(tag_lbl->get_string("label").value_or("") == "Urgent");

    auto saved_s = grm::JsonValue::parse(build_search_saved_messages_payload({
        .saved_messages_topic_id = 123,
        .tag_emoji = "",
        .tag_custom_emoji_id = 0,
        .query = "invoice",
        .from_message_id = 0,
        .offset = -5,
        .limit = 20,
    }));
    if (!saved_s) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(saved_s->get_type().value_or("") == "searchSavedMessages");
    TEST_ASSERT(!saved_s->get_object("tag").has_value());
    TEST_ASSERT(saved_s->get_int("offset").value_or(0) == -5);
  }

  // Session builders
  {
    auto term = grm::JsonValue::parse(
        build_terminate_session_payload(9123456789012345678LL));
    if (!term) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(term->get_type().value_or("") == "terminateSession");
    TEST_ASSERT(term->get_string("session_id").value_or("") ==
                "9123456789012345678");
    TEST_ASSERT(
        grm::JsonValue::parse(build_get_active_sessions_payload()).has_value());
    TEST_ASSERT(
        grm::JsonValue::parse(build_terminate_all_other_sessions_payload())
            .has_value());
  }
  std::cout << "[PASS] test_invite_user_session_payload_builders\n";
}

void test_argument_parsing_and_validation() {
  std::string err;

  // Negative chat IDs must not be rejected as flags
  {
    grm::MemberListOptions opts;
    TEST_ASSERT(grm::parse_member_ls_args(
        {"-f", "admins", "-n", "100", "-1001234567890"}, opts, err));
    TEST_ASSERT(opts.chat_id == -1001234567890LL);
    TEST_ASSERT(opts.limit == 100);
    TEST_ASSERT(opts.filter ==
                grm::payloads::SupergroupMemberFilterKind::Administrators);
  }
  {
    grm::MemberListOptions opts;
    TEST_ASSERT(
        !grm::parse_member_ls_args({"-f", "bogus", "-1001"}, opts, err));
    TEST_ASSERT(!grm::parse_member_ls_args({"-n", "201", "-1001"}, opts, err));
  }

  // Promote / restrict flag combinations
  {
    grm::MemberPromoteOptions opts;
    TEST_ASSERT(!grm::parse_member_promote_args({"--ban-users", "-1001", "2"},
                                                opts, err));
    err.clear();
    TEST_ASSERT(grm::parse_member_promote_args(
        {"--manage-topics", "--send-welcome", "--anonymous", "--no-change-info",
         "-1001", "42"},
        opts, err));
    TEST_ASSERT(opts.rights.can_manage_topics);
    TEST_ASSERT(opts.rights.can_send_welcome_messages);
    TEST_ASSERT(opts.rights.is_anonymous);
    TEST_ASSERT(!opts.rights.can_change_info);
  }
  {
    grm::MemberRestrictOptions opts;
    TEST_ASSERT(grm::parse_member_restrict_args(
        {"--send-messages", "--create-topics", "--until", "2h", "-1001", "42"},
        opts, err, 1700000000));
    TEST_ASSERT(opts.permissions.can_send_basic_messages);
    TEST_ASSERT(opts.permissions.can_create_topics);
    TEST_ASSERT(opts.restricted_until_date == 1700007200);
  }

  // Future timestamp parsing
  {
    auto t0 = grm::admin_detail::parse_future_timestamp("forever", 1700000000);
    TEST_ASSERT(t0.has_value() && *t0 == 0);
    auto t1 = grm::admin_detail::parse_future_timestamp("1h30m", 1700000000);
    TEST_ASSERT(t1.has_value() && *t1 == 1700005400);
    auto t2 =
        grm::admin_detail::parse_future_timestamp("1750000000", 1700000000);
    TEST_ASSERT(t2.has_value() && *t2 == 1750000000);
    auto t3 = grm::admin_detail::parse_future_timestamp("-5m", 1700000000);
    TEST_ASSERT(!t3.has_value());
  }

  // Invite validation conflicts
  {
    grm::InviteCreateOptions co;
    TEST_ASSERT(!grm::parse_invite_create_args(
        {"--limit", "5", "--request", "-1001"}, co, err));
    grm::InviteEditOptions eo;
    TEST_ASSERT(!grm::parse_invite_edit_args(
        {"--request", "--no-request", "-1001", "https://t.me/+a"}, eo, err));
    grm::InviteProcessRequestOptions po;
    TEST_ASSERT(!grm::parse_invite_process_args({"--all", "-1001", "55"}, po,
                                                true, err));
    TEST_ASSERT(!grm::parse_invite_process_args(
        {"-l", "https://t.me/+a", "-1001", "55"}, po, true, err));
    TEST_ASSERT(grm::parse_invite_process_args(
        {"--all", "-l", "https://t.me/+a", "-1001"}, po, false, err));
    TEST_ASSERT(po.all && !po.approve && po.invite_link == "https://t.me/+a");
  }

  // Contacts JSON/CSV parsing
  {
    auto json_res = grm::parse_imported_contacts_content(
        R"([{"phone_number":"+52123","first_name":"Ana","last_name":"B","note":"VIP"}])");
    if (!json_res) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(json_res->size() == 1);
    TEST_ASSERT((*json_res)[0].note == "VIP");

    auto csv_res = grm::parse_imported_contacts_content(
        "phone_number,first_name,last_name,note\n+52123,Ana,B,\"Team, Lead\"\n",
        grm::ContactImportFormat::Csv);
    if (!csv_res) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(csv_res->size() == 1);
    TEST_ASSERT((*csv_res)[0].note == "Team, Lead");

    TEST_ASSERT(
        !grm::parse_imported_contacts_content("", grm::ContactImportFormat::Csv)
             .has_value());
    TEST_ASSERT(!grm::parse_imported_contacts_content(
                     "{bad", grm::ContactImportFormat::Json)
                     .has_value());
  }

  // transfer-owner password conflict
  {
    grm::MemberTransferOwnerOptions to;
    TEST_ASSERT(!grm::parse_member_transfer_owner_args(
        {"--password-file", "/tmp/pw", "--password-stdin", "-1001", "5"}, to,
        err));
  }

  // saved-search offset validation
  {
    grm::UserSavedSearchOptions so;
    TEST_ASSERT(!grm::parse_user_saved_search_args({"--offset", "5"}, so, err));
    TEST_ASSERT(grm::parse_user_saved_search_args(
        {"-t", "10", "--tag", "🔥", "-o", "-2", "-n", "15", "budget"}, so,
        err));
    TEST_ASSERT(so.saved_messages_topic_id == 10 && so.tag_emoji == "🔥" &&
                so.offset == -2 && so.limit == 15 && so.query == "budget");
  }
  std::cout << "[PASS] test_argument_parsing_and_validation\n";
}

void test_dry_run_and_error_codes() {
  grm::Config cfg;
  grm::CliOptions dry_opts;
  dry_opts.dry_run = true;
  dry_opts.format = grm::fmt::OutputFormat::Json;

  // transfer-owner dry-run must redact password
  {
    grm::AdminRuntime rt = make_test_runtime(cfg, dry_opts);
    CoutCapture cap;
    auto res = grm::cmd_member(
        rt, {"transfer-owner", "--password-stdin", "-100123", "456"});
    TEST_ASSERT(res.has_value() && *res == 0);
    auto j = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(j.has_value());
    TEST_ASSERT(j->get_string("status").value_or("") == "dry_run");
    TEST_ASSERT(j->get_string("action").value_or("") ==
                "member.transfer_owner");
    TEST_ASSERT(!cap.buf.str().contains("secret"));
    TEST_ASSERT(cap.buf.str().contains("[REDACTED]"));
  }

  // member kick dry-run
  {
    grm::AdminRuntime rt = make_test_runtime(cfg, dry_opts);
    CoutCapture cap;
    auto res = grm::cmd_member(rt, {"kick", "-100123", "456"});
    TEST_ASSERT(res.has_value() && *res == 0);
    auto j = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(j.has_value() &&
                j->get_string("action").value_or("") == "member.kick");
  }

  // invite approve --all dry-run
  {
    grm::AdminRuntime rt = make_test_runtime(cfg, dry_opts);
    CoutCapture cap;
    auto res = grm::cmd_invite(rt, {"approve", "--all", "-100123"});
    TEST_ASSERT(res.has_value() && *res == 0);
    auto j = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(j.has_value() &&
                j->get_string("action").value_or("") == "invite.approve");
    TEST_ASSERT(j->get_bool("all").value_or(false));
  }

  // user add-contact without user_id (uses importContacts)
  {
    grm::AdminRuntime rt = make_test_runtime(cfg, dry_opts);
    CoutCapture cap;
    auto res = grm::cmd_user(rt, {
                                     "add-contact",
                                     "--phone",
                                     "+521234",
                                     "--first-name",
                                     "Ada",
                                     "--note",
                                     "Coder",
                                 });
    TEST_ASSERT(res.has_value() && *res == 0);
    auto j = grm::JsonValue::parse(cap.buf.str());
    if (!j) {
      TEST_ASSERT(false);
      return;
    }
    TEST_ASSERT(j->get_string("action").value_or("") == "user.add_contact");
    auto p = j->get_object("payload");
    TEST_ASSERT(p.has_value() &&
                p->get_type().value_or("") == "importContacts");
  }

  // session terminate dry-run
  {
    grm::AdminRuntime rt = make_test_runtime(cfg, dry_opts);
    CoutCapture cap;
    auto res = grm::cmd_session(rt, {"terminate", "9123456789012345678"});
    TEST_ASSERT(res.has_value() && *res == 0);
    auto j = grm::JsonValue::parse(cap.buf.str());
    TEST_ASSERT(j.has_value() &&
                j->get_string("action").value_or("") == "session.terminate");
  }

  // Usage error, Auth error, and Help callback propagation
  {
    std::string h_cmd;
    std::string h_sub;
    grm::CliOptions live_opts;
    grm::AdminRuntime rt = make_test_runtime(cfg, live_opts, &h_cmd, &h_sub);

    auto r_help = grm::cmd_member(rt, {"ban", "--help"});
    TEST_ASSERT(r_help.has_value() && *r_help == 0);
    TEST_ASSERT(h_cmd == "member" && h_sub == "ban");

    auto r_usage = grm::cmd_invite(rt, {"unknown-sub"});
    TEST_ASSERT(!r_usage.has_value() &&
                r_usage.error().code == grm::ExitCode::Usage);

    auto r_auth = grm::cmd_session(rt, {"ls"});
    TEST_ASSERT(!r_auth.has_value() &&
                r_auth.error().code == grm::ExitCode::Auth);
  }
  std::cout << "[PASS] test_dry_run_and_error_codes\n";
}

void test_formatted_outputs() {
  grm::Config cfg;
  grm::CliOptions json_opts;
  json_opts.format = grm::fmt::OutputFormat::Json;
  json_opts.fields = {"user_id", "status", "tag"};
  grm::AdminRuntime rt = make_test_runtime(cfg, json_opts);

  // Member table JSON + --fields projection
  {
    auto members_json = grm::JsonValue::parse(R"({
      "total_count": 1,
      "members": [{
        "@type": "chatMember",
        "member_id": {"@type": "messageSenderUser", "user_id": 42},
        "tag": "Maintainer",
        "inviter_user_id": 1,
        "joined_chat_date": 1700000000,
        "status": {"@type": "chatMemberStatusAdministrator", "can_be_edited": true, "rights": {"can_manage_chat": true}}
      }]
    })");
    if (!members_json) {
      TEST_ASSERT(false);
      return;
    }
    std::ostringstream out;
    grm::format_chat_members_output(*members_json, rt, out);
    auto arr = grm::JsonValue::parse(out.str());
    if (!arr || !arr->is_array()) {
      TEST_ASSERT(false);
      return;
    }
    const auto elems = arr->as_array();
    TEST_ASSERT(elems.size() == 1);
    TEST_ASSERT(elems[0].get_int("user_id").value_or(0) == 42);
    TEST_ASSERT(elems[0].get_string("status").value_or("") == "administrator");
    TEST_ASSERT(elems[0].get_string("tag").value_or("") == "Maintainer");
    TEST_ASSERT(!elems[0].get_string("name").has_value());
  }

  // Session CSV output
  {
    grm::CliOptions csv_opts;
    csv_opts.format = grm::fmt::OutputFormat::Csv;
    grm::AdminRuntime csv_rt = make_test_runtime(cfg, csv_opts);
    auto sess_json = grm::JsonValue::parse(R"({
      "sessions": [{
        "id": "999",
        "is_current": true,
        "application_name": "grm",
        "application_version": "0.12.0",
        "device_model": "Fedora",
        "platform": "Linux",
        "system_version": "x86_64",
        "ip_address": "127.0.0.1",
        "location": "MX",
        "last_active_date": 1700000000,
        "log_in_date": 1699900000
      }]
    })");
    if (!sess_json) {
      TEST_ASSERT(false);
      return;
    }
    std::ostringstream out;
    grm::format_active_sessions_output(*sess_json, csv_rt, out);
    const std::string csv = out.str();
    TEST_ASSERT(csv.contains("id,is_current,application"));
    TEST_ASSERT(csv.contains("999,true,grm 0.12.0,Fedora,Linux x86_64"));
  }

  // Human table output for Saved Messages tags
  {
    grm::CliOptions human_opts;
    human_opts.format = grm::fmt::OutputFormat::Human;
    human_opts.color_mode = grm::fmt::ColorMode::Never;
    grm::AdminRuntime human_rt = make_test_runtime(cfg, human_opts);
    auto tags_json = grm::JsonValue::parse(R"({
      "tags": [{
        "tag": {"@type": "reactionTypeEmoji", "emoji": "📌"},
        "label": "Pinned",
        "count": 3
      }]
    })");
    if (!tags_json) {
      TEST_ASSERT(false);
      return;
    }
    std::ostringstream out;
    grm::format_saved_tags_output(*tags_json, human_rt, out);
    TEST_ASSERT(out.str().contains("Pinned"));
    TEST_ASSERT(out.str().contains("📌"));
  }
  std::cout << "[PASS] test_formatted_outputs\n";
}

void test_stage4_hardening_validation_and_payloads() {
  using namespace grm::payloads;
  std::string err;

  // Centralized helper payloads & quoted custom_emoji_id & clamped
  // forward_limit
  {
    auto gc = grm::JsonValue::parse(build_get_chat_payload(-100123));
    TEST_ASSERT(gc.has_value() && gc->get_type().value_or("") == "getChat" &&
                gc->get_int("chat_id").value_or(0) == -100123);
    auto gm = grm::JsonValue::parse(build_get_me_payload());
    TEST_ASSERT(gm.has_value() && gm->get_type().value_or("") == "getMe");
    auto gil = grm::JsonValue::parse(
        build_get_chat_invite_link_payload(-1001, "https://t.me/+x"));
    TEST_ASSERT(gil.has_value() &&
                gil->get_type().value_or("") == "getChatInviteLink");
    auto spc = grm::JsonValue::parse(build_search_public_chat_payload("alice"));
    TEST_ASSERT(spc.has_value() &&
                spc->get_type().value_or("") == "searchPublicChat");
    auto sw = grm::JsonValue::parse(
        build_sender_id_wrapper_json(build_message_sender_json(42)));
    TEST_ASSERT(sw.has_value() && sw->get_object("sender_id").has_value());

    auto acm =
        grm::JsonValue::parse(build_add_chat_member_payload(-1001, 42, 250));
    TEST_ASSERT(acm.has_value() &&
                acm->get_int("forward_limit").value_or(0) == 100);

    auto ce = grm::JsonValue::parse(build_set_saved_messages_tag_label_payload(
        "", 5368324170671202288LL, "Work"));
    TEST_ASSERT(ce.has_value());
    auto ce_tag = ce->get_object("tag");
    TEST_ASSERT(ce_tag.has_value() &&
                ce_tag->get_string("custom_emoji_id").value_or("") ==
                    "5368324170671202288");
  }

  // Positive user_id rejection across member, invite, user
  {
    grm::MemberAddOptions ma;
    TEST_ASSERT(
        !grm::parse_member_add_args({"-f", "200", "-1001", "-42"}, ma, err));
    TEST_ASSERT(
        grm::parse_member_add_args({"-f", "200", "-1001", "42"}, ma, err));
    TEST_ASSERT(ma.forward_limit == 100);

    grm::MemberTagOptions mt;
    TEST_ASSERT(!grm::parse_member_tag_args({"-1001", "-42", "SRE"}, mt, err));

    grm::MemberTransferOwnerOptions mto;
    TEST_ASSERT(
        !grm::parse_member_transfer_owner_args({"-1001", "-42"}, mto, err));

    grm::MemberAuditLogOptions mal;
    TEST_ASSERT(
        !grm::parse_member_audit_log_args({"-u", "10,-20", "-1001"}, mal, err));

    grm::InviteListOptions il;
    TEST_ASSERT(
        !grm::parse_invite_ls_args({"--creator", "-99", "-1001"}, il, err));

    grm::InviteProcessRequestOptions ip;
    TEST_ASSERT(
        !grm::parse_invite_process_args({"-1001", "-99"}, ip, true, err));
    TEST_ASSERT(
        !grm::parse_invite_process_args({"-1001", "-99"}, ip, false, err));
  }

  // user add-contact without --phone when <user_id> is given
  {
    grm::UserAddContactOptions uac;
    TEST_ASSERT(
        !grm::parse_user_add_contact_args({"--first-name", "Ada"}, uac, err));
    TEST_ASSERT(grm::parse_user_add_contact_args(
        {"--first-name", "Ada", "--note", "SRE", "42"}, uac, err));
    TEST_ASSERT(uac.user_id == 42 && uac.contact.phone_number.empty());
  }

  // saved-tag-label requires <label> or --clear even with --custom-emoji-id
  {
    grm::UserSavedTagLabelOptions stl;
    TEST_ASSERT(!grm::parse_user_saved_tag_label_args(
        {"--custom-emoji-id", "12345"}, stl, err));
    TEST_ASSERT(grm::parse_user_saved_tag_label_args(
        {"--custom-emoji-id", "12345", "--clear"}, stl, err));
    TEST_ASSERT(stl.clear && stl.custom_emoji_id == 12345);
    grm::UserSavedTagLabelOptions stl2;
    TEST_ASSERT(grm::parse_user_saved_tag_label_args(
        {"--custom-emoji-id", "12345", "Focus"}, stl2, err));
    TEST_ASSERT(stl2.label == "Focus");
  }

  // saved-search enforces limit > -offset when offset < 0
  {
    grm::UserSavedSearchOptions sso;
    TEST_ASSERT(!grm::parse_user_saved_search_args(
        {"--offset", "-10", "--limit", "10"}, sso, err));
    TEST_ASSERT(!grm::parse_user_saved_search_args(
        {"--offset", "-2147483648", "--limit", "10"}, sso, err));
    TEST_ASSERT(grm::parse_user_saved_search_args(
        {"--offset", "-10", "--limit", "11"}, sso, err));
  }
  std::cout << "[PASS] test_stage4_hardening_validation_and_payloads\n";
}

void test_all_22_dry_run_mutations() {
  grm::Config cfg;
  grm::CliOptions dry_opts;
  dry_opts.dry_run = true;
  dry_opts.format = grm::fmt::OutputFormat::Json;

  // 1-8: member add (single, batch, multi-forward), ban, unban, kick, promote,
  // restrict (allowlist + negative-only merge), tag, transfer-owner
  {
    auto j_add_single = run_dry_mutation(cfg, dry_opts, [](auto &rt) {
      return grm::cmd_member(rt, {"add", "-f", "10", "-1001", "42"});
    });
    TEST_ASSERT(j_add_single.get_string("action").value_or("") == "member.add");
    TEST_ASSERT(j_add_single.get_object("payload").has_value());

    auto j_add_multi_fwd = run_dry_mutation(cfg, dry_opts, [](auto &rt) {
      return grm::cmd_member(rt, {"add", "-f", "5", "-1001", "42", "43"});
    });
    TEST_ASSERT(j_add_multi_fwd.get_array("payloads").size() == 2);

    auto j_ban = run_dry_mutation(cfg, dry_opts, [](auto &rt) {
      return grm::cmd_member(
          rt, {"ban", "--until", "1h", "--revoke", "-1001", "42"});
    });
    TEST_ASSERT(j_ban.get_string("action").value_or("") == "member.ban");

    auto j_unban = run_dry_mutation(cfg, dry_opts, [](auto &rt) {
      return grm::cmd_member(rt, {"unban", "-1001", "42"});
    });
    TEST_ASSERT(j_unban.get_string("action").value_or("") == "member.unban");

    auto j_kick = run_dry_mutation(cfg, dry_opts, [](auto &rt) {
      return grm::cmd_member(rt, {"kick", "-1001", "42"});
    });
    TEST_ASSERT(j_kick.get_string("action").value_or("") == "member.kick");
    auto j_kick_p = j_kick.get_object("payload");
    auto j_kick_fp = j_kick.get_object("follow_up_payload");
    TEST_ASSERT(j_kick_p &&
                j_kick_p->get_type().value_or("") == "banChatMember");
    TEST_ASSERT(j_kick_fp &&
                j_kick_fp->get_type().value_or("") == "setChatMemberStatus");

    auto j_promote = run_dry_mutation(cfg, dry_opts, [](auto &rt) {
      return grm::cmd_member(
          rt, {"promote", "--manage-chat", "--pin-messages", "-1001", "42"});
    });
    TEST_ASSERT(j_promote.get_string("action").value_or("") ==
                "member.promote");

    auto j_restrict = run_dry_mutation(cfg, dry_opts, [](auto &rt) {
      return grm::cmd_member(rt,
                             {"restrict", "--no-send-messages", "-1001", "42"});
    });
    TEST_ASSERT(j_restrict.get_string("action").value_or("") ==
                "member.restrict");
    TEST_ASSERT(j_restrict.get_string("permissions_mode").value_or("") ==
                "merge_existing");

    auto j_tag = run_dry_mutation(cfg, dry_opts, [](auto &rt) {
      return grm::cmd_member(rt, {"tag", "--clear", "-1001", "42"});
    });
    TEST_ASSERT(j_tag.get_string("action").value_or("") == "member.tag");

    auto j_transfer = run_dry_mutation(cfg, dry_opts, [](auto &rt) {
      return grm::cmd_member(
          rt, {"transfer-owner", "--password-stdin", "-1001", "42"});
    });
    TEST_ASSERT(j_transfer.get_string("action").value_or("") ==
                "member.transfer_owner");
    auto j_tr_p = j_transfer.get_object("payload");
    TEST_ASSERT(j_tr_p &&
                j_tr_p->get_string("password").value_or("") == "[REDACTED]");
  }

  // 9-14: invite create, edit, revoke, join, approve, deny
  {
    TEST_ASSERT(run_dry_mutation(cfg, dry_opts,
                                 [](auto &rt) {
                                   return grm::cmd_invite(
                                       rt,
                                       {"create", "--name", "Team", "-1001"});
                                 })
                    .get_string("action")
                    .value_or("") == "invite.create");
    TEST_ASSERT(run_dry_mutation(cfg, dry_opts,
                                 [](auto &rt) {
                                   return grm::cmd_invite(
                                       rt, {"edit", "--limit", "25", "-1001",
                                            "https://t.me/+a"});
                                 })
                    .get_string("action")
                    .value_or("") == "invite.edit");
    TEST_ASSERT(run_dry_mutation(cfg, dry_opts,
                                 [](auto &rt) {
                                   return grm::cmd_invite(
                                       rt,
                                       {"revoke", "-1001", "https://t.me/+a"});
                                 })
                    .get_string("action")
                    .value_or("") == "invite.revoke");
    TEST_ASSERT(run_dry_mutation(cfg, dry_opts,
                                 [](auto &rt) {
                                   return grm::cmd_invite(
                                       rt, {"join", "https://t.me/+a"});
                                 })
                    .get_string("action")
                    .value_or("") == "invite.join");
    TEST_ASSERT(run_dry_mutation(cfg, dry_opts,
                                 [](auto &rt) {
                                   return grm::cmd_invite(
                                       rt, {"approve", "-1001", "42"});
                                 })
                    .get_string("action")
                    .value_or("") == "invite.approve");
    TEST_ASSERT(run_dry_mutation(cfg, dry_opts,
                                 [](auto &rt) {
                                   return grm::cmd_invite(
                                       rt, {"deny", "--all", "-1001"});
                                 })
                    .get_string("action")
                    .value_or("") == "invite.deny");
  }

  // 15-20: user add-contact, rm-contact, import-contacts, block, unblock,
  // saved-tag-label
  {
    auto j_ac_uid = run_dry_mutation(cfg, dry_opts, [](auto &rt) {
      return grm::cmd_user(
          rt, {"add-contact", "--first-name", "Ada", "--note", "Dev", "42"});
    });
    auto j_ac_p = j_ac_uid.get_object("payload");
    TEST_ASSERT(j_ac_p && j_ac_p->get_type().value_or("") == "addContact");

    TEST_ASSERT(run_dry_mutation(cfg, dry_opts,
                                 [](auto &rt) {
                                   return grm::cmd_user(
                                       rt, {"rm-contact", "42", "43"});
                                 })
                    .get_string("action")
                    .value_or("") == "user.rm_contact");

    const std::string csv_content = "phone_number,first_name\n+521234,Bob\n";
    TempFile contacts_file({.suffix = "contacts.csv", .content = csv_content});
    TEST_ASSERT(run_dry_mutation(cfg, dry_opts,
                                 [&](auto &rt) {
                                   return grm::cmd_user(
                                       rt, {"import-contacts", "-f",
                                            contacts_file.path.string()});
                                 })
                    .get_string("action")
                    .value_or("") == "user.import_contacts");

    TEST_ASSERT(run_dry_mutation(cfg, dry_opts,
                                 [](auto &rt) {
                                   return grm::cmd_user(
                                       rt, {"block", "--stories", "42"});
                                 })
                    .get_string("block_list")
                    .value_or("") == "stories");

    TEST_ASSERT(run_dry_mutation(cfg, dry_opts,
                                 [](auto &rt) {
                                   return grm::cmd_user(rt, {"unblock", "42"});
                                 })
                    .get_string("action")
                    .value_or("") == "user.unblock");

    TEST_ASSERT(run_dry_mutation(cfg, dry_opts,
                                 [](auto &rt) {
                                   return grm::cmd_user(
                                       rt, {"saved-tag-label",
                                            "--custom-emoji-id", "99", "Ops"});
                                 })
                    .get_string("action")
                    .value_or("") == "user.saved_tag_label");
  }

  // 21-22: session terminate, terminate-others
  {
    TEST_ASSERT(run_dry_mutation(cfg, dry_opts,
                                 [](auto &rt) {
                                   return grm::cmd_session(
                                       rt, {"terminate", "12345"});
                                 })
                    .get_string("action")
                    .value_or("") == "session.terminate");
    TEST_ASSERT(
        run_dry_mutation(
            cfg, dry_opts,
            [](auto &rt) { return grm::cmd_session(rt, {"terminate-others"}); })
            .get_string("action")
            .value_or("") == "session.terminate_others");
  }
  std::cout << "[PASS] test_all_22_dry_run_mutations\n";
}

void test_all_remaining_formatters() {
  grm::Config cfg;
  grm::CliOptions json_opts;
  json_opts.format = grm::fmt::OutputFormat::Json;
  grm::AdminRuntime rt = make_test_runtime(cfg, json_opts);

  // format_chat_member_info_output
  {
    auto member_json = grm::JsonValue::parse(R"({
      "member_id": {"@type": "messageSenderUser", "user_id": 7},
      "tag": "Lead",
      "inviter_user_id": 1,
      "joined_chat_date": 1700000000,
      "status": {"@type": "chatMemberStatusRestricted", "restricted_until_date": 1750000000, "permissions": {"can_send_basic_messages": true}}
    })");
    TEST_ASSERT(member_json.has_value());
    std::ostringstream out;
    grm::format_chat_member_info_output(-1001, *member_json, rt, out);
    auto j = grm::JsonValue::parse(out.str());
    TEST_ASSERT(j.has_value() &&
                j->get_string("status").value_or("") == "restricted");
  }

  // format_chat_event_log_output
  {
    auto ev_json = grm::JsonValue::parse(R"({
      "events": [{
        "id": "9990001",
        "date": 1700000000,
        "member_id": {"@type": "messageSenderUser", "user_id": 7},
        "action": {"@type": "chatEventMemberTagChanged", "old_tag": "Old", "new_tag": "New"}
      }]
    })");
    TEST_ASSERT(ev_json.has_value());
    std::ostringstream out;
    grm::format_chat_event_log_output(*ev_json, rt, out);
    auto arr = grm::JsonValue::parse(out.str());
    TEST_ASSERT(arr.has_value() && arr->is_array() &&
                arr->as_array().size() == 1);
  }

  // format_invite_links_output & format_invite_check_output &
  // format_join_requests_output
  {
    auto links = grm::JsonValue::parse(R"({
      "invite_links": [{
        "invite_link": "https://t.me/+abc",
        "name": "Ops",
        "creator_user_id": 10,
        "member_count": 5,
        "member_limit": 20,
        "pending_join_request_count": 1,
        "expiration_date": 0,
        "creates_join_request": true,
        "is_primary": false,
        "is_revoked": false
      }]
    })");
    TEST_ASSERT(links.has_value());
    std::ostringstream out1;
    grm::format_invite_links_output(*links, rt, out1);
    TEST_ASSERT(out1.str().contains("https://t.me/+abc"));

    auto check = grm::JsonValue::parse(R"({
      "chat_id": -1001,
      "title": "Team",
      "type": {"@type": "inviteLinkChatTypeSupergroup"},
      "member_count": 42,
      "accessible_for": 0,
      "creates_join_request": false,
      "is_public": true,
      "description": "Main chat"
    })");
    TEST_ASSERT(check.has_value());
    std::ostringstream out2;
    grm::format_invite_check_output(*check, rt, out2);
    TEST_ASSERT(out2.str().contains("Team"));

    auto reqs = grm::JsonValue::parse(R"({
      "requests": [{"user_id": 55, "date": 1700000000, "bio": "Hi"}]
    })");
    TEST_ASSERT(reqs.has_value());
    std::ostringstream out3;
    grm::format_join_requests_output(*reqs, rt, out3);
    TEST_ASSERT(out3.str().contains("@user55"));
  }

  // format_user_info_output, format_user_photos_output,
  // format_blocked_senders_output
  {
    auto u = grm::JsonValue::parse(R"({
      "id": 42,
      "first_name": "Ada",
      "last_name": "Lovelace",
      "usernames": {"editable_username": "ada"},
      "phone_number": "+521234",
      "status": {"@type": "userStatusOnline"},
      "profile_photo": {"@type": "profilePhoto", "id": "-9876543210123"},
      "is_contact": true,
      "is_mutual_contact": true,
      "is_premium": true
    })");
    auto uf = grm::JsonValue::parse(R"({
      "bio": {"text": "Mathematician"},
      "note": {"text": "VIP"},
      "public_photo": {"@type": "chatPhoto", "id": "444555666"},
      "personal_chat_id": 99,
      "group_in_common_count": 3,
      "block_list": {"@type": "blockListStories"}
    })");
    TEST_ASSERT(u.has_value() && uf.has_value());
    std::ostringstream out1;
    grm::format_user_info_output(*u, &(*uf), rt, out1);
    auto j1 = grm::JsonValue::parse(out1.str());
    TEST_ASSERT(j1.has_value());
    TEST_ASSERT(j1->get_string("block_list").value_or("") ==
                "blockListStories");
    TEST_ASSERT(j1->get_string("photo_id").value_or("") == "-9876543210123");
    TEST_ASSERT(j1->get_string("public_photo_id").value_or("") == "444555666");

    auto u_empty = grm::JsonValue::parse(R"({
      "id": 43,
      "first_name": "Grace",
      "status": {"@type": "userStatusRecently"}
    })");
    TEST_ASSERT(u_empty.has_value());
    std::ostringstream out_empty;
    grm::format_user_info_output(*u_empty, nullptr, rt, out_empty);
    auto j_empty = grm::JsonValue::parse(out_empty.str());
    TEST_ASSERT(j_empty.has_value());
    TEST_ASSERT(j_empty->get_string("photo_id").value_or("x").empty());
    TEST_ASSERT(j_empty->get_string("public_photo_id").value_or("x").empty());

    auto photos = grm::JsonValue::parse(R"({
      "photos": [{
        "id": "111",
        "added_date": 1700000000,
        "sizes": [{"width": 640, "height": 640, "photo": {"id": 8, "size": 2048}}]
      }]
    })");
    TEST_ASSERT(photos.has_value());
    std::ostringstream out2;
    grm::format_user_photos_output(*photos, rt, out2);
    TEST_ASSERT(out2.str().contains("640x640"));

    auto blocked = grm::JsonValue::parse(R"({
      "senders": [{"@type": "messageSenderChat", "chat_id": -1005}]
    })");
    TEST_ASSERT(blocked.has_value());
    std::ostringstream out3;
    grm::format_blocked_senders_output(*blocked, rt, out3);
    TEST_ASSERT(out3.str().contains("-1005"));
  }

  // format_saved_messages_output (non-empty + empty Human notice + empty JSON)
  {
    auto found = grm::JsonValue::parse(R"({
      "messages": [{
        "id": 100,
        "chat_id": 1,
        "date": 1700000000,
        "sender_id": {"@type": "messageSenderUser", "user_id": 1},
        "content": {"@type": "messageText", "text": {"text": "saved note"}}
      }]
    })");
    auto empty_found = grm::JsonValue::parse(R"({"messages": []})");
    TEST_ASSERT(found.has_value() && empty_found.has_value());

    std::ostringstream out_json;
    grm::format_saved_messages_output(*found, rt, out_json);
    TEST_ASSERT(out_json.str().contains("saved note"));

    std::ostringstream out_empty_json;
    grm::format_saved_messages_output(*empty_found, rt, out_empty_json);
    auto ej = grm::JsonValue::parse(out_empty_json.str());
    TEST_ASSERT(ej.has_value() && ej->get_int("count").value_or(-1) == 0 &&
                ej->get_array("data").empty());

    grm::CliOptions human_opts;
    human_opts.format = grm::fmt::OutputFormat::Human;
    human_opts.color_mode = grm::fmt::ColorMode::Never;
    grm::AdminRuntime human_rt = make_test_runtime(cfg, human_opts);
    std::ostringstream out_empty_human;
    grm::format_saved_messages_output(*empty_found, human_rt, out_empty_human);
    TEST_ASSERT(out_empty_human.str() == "No saved messages found.\n");
  }
  std::cout << "[PASS] test_all_remaining_formatters\n";
}

void test_mock_rpc_execution_paths() {
  grm::Config cfg;
  grm::CliOptions json_opts;
  json_opts.format = grm::fmt::OutputFormat::Json;

  // member add: failedToAddMembers (single TdError, partial PartialBatch, all
  // TdError, ok)
  {
    grm::AdminRuntime rt = make_mock_rpc_runtime(cfg, json_opts);
    grm::admin_detail::ScopedRpcOverride rpc(
        [](const std::string &method, std::string_view payload,
           double) -> std::expected<grm::JsonValue, std::string> {
          if (method == "addChatMembers") {
            return *grm::JsonValue::parse(R"({
              "@type": "failedToAddMembers",
              "failed_to_add_members": [
                {"@type": "failedToAddMember", "user_id": 22, "premium_would_allow_invite": true, "premium_required_to_send_messages": false}
              ]
            })");
          }
          if (payload.contains("\"user_id\": 11")) {
            return *grm::JsonValue::parse(R"({
              "@type": "failedToAddMembers",
              "failed_to_add_members": [
                {"@type": "failedToAddMember", "user_id": 11, "premium_would_allow_invite": false, "premium_required_to_send_messages": true}
              ]
            })");
          }
          return *grm::JsonValue::parse(
              R"({"@type":"failedToAddMembers","failed_to_add_members":[]})");
        });
    auto r_partial = grm::cmd_member(rt, {"add", "-1001", "11", "22"});
    TEST_ASSERT(!r_partial.has_value() &&
                r_partial.error().code == grm::ExitCode::PartialBatch &&
                r_partial.error().message.contains("22"));

    auto r_single = grm::cmd_member(rt, {"add", "-1001", "11"});
    TEST_ASSERT(!r_single.has_value() &&
                r_single.error().code == grm::ExitCode::TdError &&
                r_single.error().message.contains("11"));

    // Multi-user with forward_limit > 0 loops addChatMember and reports
    // PartialBatch
    auto r_multi_fwd =
        grm::cmd_member(rt, {"add", "-f", "5", "-1001", "11", "22"});
    TEST_ASSERT(!r_multi_fwd.has_value() &&
                r_multi_fwd.error().code == grm::ExitCode::PartialBatch &&
                r_multi_fwd.error().message.contains("11"));

    // When all multi-user adds succeed, returns 0
    {
      CoutCapture cap;
      TEST_ASSERT(grm::cmd_member(rt, {"add", "-f", "5", "-1001", "22", "33"})
                      .value_or(-1) == 0);
    }
  }

  // member kick dual-RPC sequence + member restrict getChat fallback
  {
    grm::AdminRuntime rt = make_mock_rpc_runtime(cfg, json_opts);
    std::vector<std::string> calls;
    std::string restrict_payload;
    grm::admin_detail::ScopedRpcOverride rpc([&](const std::string &method,
                                                 std::string_view payload,
                                                 double)
                                                 -> std::expected<
                                                     grm::JsonValue,
                                                     std::string> {
      calls.push_back(method);
      if (method == "banChatMember") {
        return *grm::JsonValue::parse(R"({"@type":"ok"})");
      }
      if (method == "setChatMemberStatus") {
        restrict_payload = std::string(payload);
        return *grm::JsonValue::parse(R"({"@type":"ok"})");
      }
      if (method == "getChatMember") {
        return *grm::JsonValue::parse(
            R"({"@type":"chatMember","status":{"@type":"chatMemberStatusMember"}})");
      }
      if (method == "getChat") {
        return *grm::JsonValue::parse(
            R"({"@type":"chat","permissions":{"can_send_basic_messages":true,"can_send_polls":true}})");
      }
      return std::unexpected("unexpected");
    });
    {
      CoutCapture cap;
      TEST_ASSERT(grm::cmd_member(rt, {"kick", "-1001", "7"}).value_or(-1) ==
                  0);
      TEST_ASSERT(calls.size() == 2 && calls[0] == "banChatMember" &&
                  calls[1] == "setChatMemberStatus");
      TEST_ASSERT(
          grm::cmd_member(rt, {"restrict", "--no-send-polls", "-1001", "7"})
              .value_or(-1) == 0);
    }
    auto rp = grm::JsonValue::parse(restrict_payload);
    TEST_ASSERT(rp.has_value());
    auto st = rp ? rp->get_object("status") : std::nullopt;
    auto perms = st ? st->get_object("permissions") : std::nullopt;
    TEST_ASSERT(perms &&
                perms->get_bool("can_send_basic_messages").value_or(false));
    TEST_ASSERT(perms && !perms->get_bool("can_send_polls").value_or(true));
  }

  // invite ls getMe fallback + user contacts / info @username / saved-search
  {
    grm::AdminRuntime rt = make_mock_rpc_runtime(cfg, json_opts);
    grm::admin_detail::ScopedRpcOverride rpc([](const std::string &method,
                                                std::string_view payload,
                                                double)
                                                 -> std::expected<
                                                     grm::JsonValue,
                                                     std::string> {
      if (method == "getMe") {
        return *grm::JsonValue::parse(R"({"@type":"user","id":101})");
      }
      if (method == "getChatInviteLinks") {
        auto req = grm::JsonValue::parse(payload);
        TEST_ASSERT(req && req->get_int("creator_user_id").value_or(0) == 101);
        return *grm::JsonValue::parse(R"({"invite_links":[]})");
      }
      if (method == "getContacts") {
        return *grm::JsonValue::parse(R"({"user_ids":[42]})");
      }
      if (method == "searchPublicChat") {
        return *grm::JsonValue::parse(
            R"({"@type":"chat","type":{"@type":"chatTypePrivate","user_id":42}})");
      }
      if (method == "getUser") {
        return *grm::JsonValue::parse(
            R"({"@type":"user","id":42,"first_name":"Ada","status":{"@type":"userStatusRecently"}})");
      }
      if (method == "getUserFullInfo") {
        return *grm::JsonValue::parse(R"({"bio":{"text":"Engineer"}})");
      }
      if (method == "searchSavedMessages") {
        return *grm::JsonValue::parse(R"({"messages":[]})");
      }
      return std::unexpected("unexpected");
    });
    {
      CoutCapture cap;
      TEST_ASSERT(grm::cmd_invite(rt, {"ls", "-1001"}).value_or(-1) == 0);
      TEST_ASSERT(grm::cmd_user(rt, {"contacts"}).value_or(-1) == 0);
      TEST_ASSERT(grm::cmd_user(rt, {"info", "@ada"}).value_or(-1) == 0);
      TEST_ASSERT(
          grm::cmd_user(rt, {"saved-search", "-n", "10"}).value_or(-1) == 0);
      TEST_ASSERT(cap.buf.str().contains("Engineer"));
    }
  }

  // member ls supergroup vs basic group dispatch & member restrict permission
  // merge
  {
    grm::AdminRuntime rt = make_mock_rpc_runtime(cfg, json_opts);
    std::string last_restrict_payload;
    grm::admin_detail::ScopedRpcOverride rpc([&](const std::string &method,
                                                 std::string_view payload,
                                                 double)
                                                 -> std::expected<
                                                     grm::JsonValue,
                                                     std::string> {
      if (method == "getChat") {
        if (payload.contains("-1001")) {
          return *grm::JsonValue::parse(
              R"({"@type":"chat","type":{"@type":"chatTypeSupergroup","supergroup_id":55},"permissions":{"can_send_basic_messages":true,"can_send_photos":true}})");
        }
        return *grm::JsonValue::parse(
            R"({"@type":"chat","type":{"@type":"chatTypeBasicGroup","basic_group_id":66},"permissions":{"can_send_basic_messages":true,"can_send_polls":true}})");
      }
      if (method == "getSupergroupMembers" ||
          method == "getBasicGroupFullInfo") {
        return *grm::JsonValue::parse(R"({"members":[]})");
      }
      if (method == "getChatMember") {
        return *grm::JsonValue::parse(R"({
              "@type": "chatMember",
              "status": {
                "@type": "chatMemberStatusRestricted",
                "permissions": {"can_send_basic_messages": true, "can_send_photos": true}
              }
            })");
      }
      if (method == "setChatMemberStatus") {
        last_restrict_payload = std::string(payload);
        return *grm::JsonValue::parse(R"({"@type":"ok"})");
      }
      return std::unexpected("unexpected method: " + method);
    });
    {
      CoutCapture cap;
      TEST_ASSERT(grm::cmd_member(rt, {"ls", "-1001"}).value_or(-1) == 0);
      TEST_ASSERT(grm::cmd_member(rt, {"ls", "-500"}).value_or(-1) == 0);
      TEST_ASSERT(
          grm::cmd_member(rt, {"restrict", "--no-send-messages", "-1001", "7"})
              .value_or(-1) == 0);
    }
    auto rp = grm::JsonValue::parse(last_restrict_payload);
    TEST_ASSERT(rp.has_value());
    auto st = rp ? rp->get_object("status") : std::nullopt;
    auto perms = st ? st->get_object("permissions") : std::nullopt;
    TEST_ASSERT(perms &&
                !perms->get_bool("can_send_basic_messages").value_or(true));
    TEST_ASSERT(perms && perms->get_bool("can_send_photos").value_or(false));
  }

  // member transfer-owner with --password-file and --password-stdin
  {
    grm::AdminRuntime rt = make_mock_rpc_runtime(cfg, json_opts);
    std::string sent_pw;
    grm::admin_detail::ScopedRpcOverride rpc(
        [&](const std::string &method, std::string_view payload,
            double) -> std::expected<grm::JsonValue, std::string> {
          if (method == "transferChatOwnership") {
            auto j = grm::JsonValue::parse(payload);
            sent_pw = j ? j->get_string("password").value_or("") : "";
            return *grm::JsonValue::parse(R"({"@type":"ok"})");
          }
          return std::unexpected("unexpected method");
        });
    TempFile pw_file({.suffix = "pw.txt", .content = "file-secret-2fa\n"});
    {
      CoutCapture cap;
      TEST_ASSERT(grm::cmd_member(rt, {"transfer-owner", "--password-file",
                                       pw_file.path.string(), "-1001", "9"})
                      .value_or(-1) == 0);
    }
    TEST_ASSERT(sent_pw == "file-secret-2fa");

    {
      CinRedirect cin_guard("stdin-secret-2fa\n");
      CoutCapture cap;
      TEST_ASSERT(grm::cmd_member(
                      rt, {"transfer-owner", "--password-stdin", "-1001", "9"})
                      .value_or(-1) == 0);
    }
    TEST_ASSERT(sent_pw == "stdin-secret-2fa");
  }

  // invite join: all 4 ChatJoinResult variants + invite edit pre-fetch &
  // failure
  {
    grm::AdminRuntime rt = make_mock_rpc_runtime(cfg, json_opts);
    std::string next_join_json;
    bool edit_called = false;
    bool fail_prefetch = false;
    grm::admin_detail::ScopedRpcOverride rpc(
        [&](const std::string &method, std::string_view payload,
            double) -> std::expected<grm::JsonValue, std::string> {
          if (method == "joinChatByInviteLink") {
            return *grm::JsonValue::parse(next_join_json);
          }
          if (method == "getChatInviteLink") {
            if (fail_prefetch) {
              return std::unexpected("Request timeout");
            }
            return *grm::JsonValue::parse(R"({
              "invite_link": "https://t.me/+x",
              "name": "Existing",
              "expiration_date": 1800000000,
              "member_limit": 0,
              "creates_join_request": true
            })");
          }
          if (method == "editChatInviteLink") {
            edit_called = true;
            auto j = grm::JsonValue::parse(payload);
            TEST_ASSERT(j->get_string("name").value_or("") == "Existing");
            TEST_ASSERT(j->get_bool("creates_join_request").value_or(false));
            return *grm::JsonValue::parse(
                R"({"invite_link":"https://t.me/+x","name":"Existing"})");
          }
          return std::unexpected("unexpected");
        });

    next_join_json = R"({"@type":"chatJoinResultSuccess","chat_id":-100777})";
    {
      CoutCapture cap;
      TEST_ASSERT(
          grm::cmd_invite(rt, {"join", "https://t.me/+x"}).value_or(-1) == 0);
      auto j = grm::JsonValue::parse(cap.buf.str());
      TEST_ASSERT(j->get_string("result").value_or("") == "joined");
      TEST_ASSERT(j->get_int("chat_id").value_or(0) == -100777);
    }

    next_join_json = R"({"@type":"chatJoinResultRequestSent"})";
    {
      CoutCapture cap;
      TEST_ASSERT(
          grm::cmd_invite(rt, {"join", "https://t.me/+x"}).value_or(-1) == 0);
      auto j = grm::JsonValue::parse(cap.buf.str());
      TEST_ASSERT(j->get_string("result").value_or("") == "request_sent");
    }

    next_join_json =
        R"({"@type":"chatJoinResultGuardBotApprovalRequired","bot_user_id":88,"query_id":"9001"})";
    {
      CoutCapture cap;
      TEST_ASSERT(
          grm::cmd_invite(rt, {"join", "https://t.me/+x"}).value_or(-1) == 0);
      auto j = grm::JsonValue::parse(cap.buf.str());
      TEST_ASSERT(j->get_string("result").value_or("") ==
                  "guard_bot_approval_required");
      TEST_ASSERT(j->get_int("bot_user_id").value_or(0) == 88);
      TEST_ASSERT(j->get_string("query_id").value_or("") == "9001");
    }

    next_join_json = R"({"@type":"chatJoinResultDeclined"})";
    auto r_dec = grm::cmd_invite(rt, {"join", "https://t.me/+x"});
    TEST_ASSERT(!r_dec.has_value() &&
                r_dec.error().code == grm::ExitCode::TdError);

    {
      CoutCapture cap;
      TEST_ASSERT(grm::cmd_invite(rt, {"edit", "--expire", "1850000000",
                                       "-1001", "https://t.me/+x"})
                      .value_or(-1) == 0);
      TEST_ASSERT(edit_called);
    }

    fail_prefetch = true;
    edit_called = false;
    auto r_pf = grm::cmd_invite(
        rt, {"edit", "--name", "NewName", "-1001", "https://t.me/+x"});
    TEST_ASSERT(!r_pf.has_value() &&
                r_pf.error().code == grm::ExitCode::Timeout);
    TEST_ASSERT(!edit_called);
  }
  std::cout << "[PASS] test_mock_rpc_execution_paths\n";
}

} // namespace

int main() {
  test_member_payload_builders();
  test_invite_user_session_payload_builders();
  test_argument_parsing_and_validation();
  test_dry_run_and_error_codes();
  test_formatted_outputs();
  test_stage4_hardening_validation_and_payloads();
  test_all_22_dry_run_mutations();
  test_all_remaining_formatters();
  test_mock_rpc_execution_paths();
  std::cout << "All test_admin_suites assertions passed successfully!\n";
  return 0;
}
