#include "grm/cmd_admin_runtime.hpp"
#include "grm/cmd_invite.hpp"
#include "grm/cmd_member.hpp"
#include "grm/cmd_session.hpp"
#include "grm/cmd_user.hpp"
#include "grm/json_utils.hpp"
#include "grm/payloads.hpp"
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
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
  };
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

} // namespace

int main() {
  test_member_payload_builders();
  test_invite_user_session_payload_builders();
  test_argument_parsing_and_validation();
  test_dry_run_and_error_codes();
  test_formatted_outputs();
  std::cout << "All test_admin_suites assertions passed successfully!\n";
  return 0;
}
