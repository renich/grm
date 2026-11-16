#include "grm/cmd_invite.hpp"
#include "grm/json_utils.hpp"
#include "grm/payloads.hpp"
#include "grm/string_utils.hpp"
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace grm {

namespace {

[[nodiscard]] bool is_flag_token(std::string_view token) noexcept {
  return token.starts_with('-') && !parse_int64(token).has_value();
}

[[nodiscard]] std::expected<int64_t, std::string>
parse_nonzero_id(std::string_view token, std::string_view label) {
  auto val = parse_int64(token);
  if (!val || *val == 0) {
    return std::unexpected(std::format("Invalid {}: '{}'", label, token));
  }
  return *val;
}

[[nodiscard]] std::expected<int, AdminError>
handle_invite_ls(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "invite", "ls");
    return 0;
  }
  InviteListOptions opts;
  std::string err;
  if (!parse_invite_ls_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  if (rt.ensure_chat_loaded) {
    rt.ensure_chat_loaded(opts.chat_id);
  }

  int64_t creator_id = opts.creator_user_id;
  if (creator_id == 0) {
    auto me_res = admin_detail::send_tdlib_admin(
        **client_res, "getMe", "{}", 5.0, "Failed to resolve current user");
    if (!me_res) {
      return std::unexpected(me_res.error());
    }
    creator_id = me_res->get_int("id").value_or(0);
  }

  const std::string req = payloads::build_get_chat_invite_links_payload({
      .chat_id = opts.chat_id,
      .creator_user_id = creator_id,
      .is_revoked = opts.is_revoked,
      .offset_date = 0,
      .offset_invite_link = "",
      .limit = opts.limit,
  });
  auto res =
      admin_detail::send_tdlib_admin(**client_res, "getChatInviteLinks", req,
                                     10.0, "Failed to list invite links");
  if (!res) {
    return std::unexpected(res.error());
  }
  format_invite_links_output(*res, rt, std::cout);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_invite_create(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "invite", "create");
    return 0;
  }
  InviteCreateOptions opts;
  std::string err;
  if (!parse_invite_create_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  const std::string payload = payloads::build_create_chat_invite_link_payload({
      .chat_id = opts.chat_id,
      .name = opts.name,
      .expiration_date = opts.expiration_date,
      .member_limit = opts.member_limit,
      .creates_join_request = opts.creates_join_request,
  });
  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(opts.chat_id), true},
      {"name", opts.name, false},
      {"expiration_date", std::to_string(opts.expiration_date), true},
      {"member_limit", std::to_string(opts.member_limit), true},
      {
          "creates_join_request",
          opts.creates_join_request ? "true" : "false",
          true,
      },
  };

  if (admin_detail::runtime_options(rt).dry_run) {
    details.push_back({"payload", payload, true});
    admin_detail::emit_mutation(
        admin_detail::runtime_options(rt), "invite.create",
        std::format("Would create invite link for chat {}", opts.chat_id),
        std::move(details), true);
    return 0;
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  if (rt.ensure_chat_loaded) {
    rt.ensure_chat_loaded(opts.chat_id);
  }
  auto res = admin_detail::send_tdlib_admin(
      **client_res, "createChatInviteLink", payload, 15.0,
      "Failed to create invite link");
  if (!res) {
    return std::unexpected(res.error());
  }

  const std::string link = res->get_string("invite_link").value_or("");
  if (!link.empty()) {
    details.insert(details.begin(), {"invite_link", link, false});
  }
  admin_detail::emit_mutation(
      admin_detail::runtime_options(rt), "invite.create",
      link.empty()
          ? std::format("Created invite link for chat {}", opts.chat_id)
          : std::format("Created invite link: {}", link),
      std::move(details), false);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_invite_edit(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "invite", "edit");
    return 0;
  }
  InviteEditOptions opts;
  std::string err;
  if (!parse_invite_edit_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  auto build_edit_payload = [&](const std::string &name, int32_t exp,
                                int32_t lim, bool req) {
    return payloads::build_edit_chat_invite_link_payload({
        .chat_id = opts.chat_id,
        .invite_link = opts.invite_link,
        .name = name,
        .expiration_date = exp,
        .member_limit = lim,
        .creates_join_request = req,
    });
  };

  if (admin_detail::runtime_options(rt).dry_run) {
    const std::string name = opts.name.value_or("");
    const int32_t exp = opts.expiration_date.value_or(0);
    const int32_t lim = opts.member_limit.value_or(0);
    const bool req = opts.creates_join_request.value_or(false);
    std::vector<fmt::MutationField> details = {
        {"chat_id", std::to_string(opts.chat_id), true},
        {"invite_link", opts.invite_link, false},
        {"name", name, false},
        {"expiration_date", std::to_string(exp), true},
        {"member_limit", std::to_string(lim), true},
        {"creates_join_request", req ? "true" : "false", true},
        {"payload", build_edit_payload(name, exp, lim, req), true},
    };
    admin_detail::emit_mutation(
        admin_detail::runtime_options(rt), "invite.edit",
        std::format("Would edit invite link {} in chat {}", opts.invite_link,
                    opts.chat_id),
        std::move(details), true);
    return 0;
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  if (rt.ensure_chat_loaded) {
    rt.ensure_chat_loaded(opts.chat_id);
  }

  std::string name = opts.name.value_or("");
  int32_t exp = opts.expiration_date.value_or(0);
  int32_t lim = opts.member_limit.value_or(0);
  bool req = opts.creates_join_request.value_or(false);

  if (!opts.name.has_value() || !opts.expiration_date.has_value() ||
      !opts.member_limit.has_value() ||
      !opts.creates_join_request.has_value()) {
    const std::string fetch_req =
        std::format(R"({{"chat_id": {}, "invite_link": "{}"}})", opts.chat_id,
                    escape_json_string(opts.invite_link));
    if (auto existing =
            (*client_res)->send_request("getChatInviteLink", fetch_req, 5.0);
        existing && existing->get_type().value_or("") != "error") {
      if (!opts.name.has_value()) {
        name = existing->get_string("name").value_or("");
      }
      if (!opts.expiration_date.has_value()) {
        exp = static_cast<int32_t>(
            existing->get_int("expiration_date").value_or(0));
      }
      if (!opts.member_limit.has_value()) {
        lim =
            static_cast<int32_t>(existing->get_int("member_limit").value_or(0));
      }
      if (!opts.creates_join_request.has_value()) {
        req = existing->get_bool("creates_join_request").value_or(false);
      }
    }
  }
  if (lim > 0 && req) {
    return std::unexpected(AdminError{
        .code = ExitCode::Usage,
        .message = "Cannot combine member_limit > 0 with creates_join_request",
    });
  }

  const std::string payload = build_edit_payload(name, exp, lim, req);
  auto res = admin_detail::send_tdlib_admin(**client_res, "editChatInviteLink",
                                            payload, 15.0,
                                            "Failed to edit invite link");
  if (!res) {
    return std::unexpected(res.error());
  }

  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(opts.chat_id), true},
      {
          "invite_link",
          res->get_string("invite_link").value_or(opts.invite_link),
          false,
      },
      {"name", res->get_string("name").value_or(name), false},
      {"expiration_date", std::to_string(exp), true},
      {"member_limit", std::to_string(lim), true},
      {"creates_join_request", req ? "true" : "false", true},
  };
  admin_detail::emit_mutation(admin_detail::runtime_options(rt), "invite.edit",
                              std::format("Updated invite link {} in chat {}",
                                          opts.invite_link, opts.chat_id),
                              std::move(details), false);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_invite_revoke(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "invite", "revoke");
    return 0;
  }
  InviteRevokeOptions opts;
  std::string err;
  if (!parse_invite_revoke_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  const std::string payload = payloads::build_revoke_chat_invite_link_payload(
      opts.chat_id, opts.invite_link);
  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(opts.chat_id), true},
      {"invite_link", opts.invite_link, false},
  };
  if (admin_detail::runtime_options(rt).dry_run) {
    details.push_back({"payload", payload, true});
    admin_detail::emit_mutation(
        admin_detail::runtime_options(rt), "invite.revoke",
        std::format("Would revoke invite link {} in chat {}", opts.invite_link,
                    opts.chat_id),
        std::move(details), true);
    return 0;
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  if (rt.ensure_chat_loaded) {
    rt.ensure_chat_loaded(opts.chat_id);
  }
  auto res = admin_detail::send_tdlib_admin(
      **client_res, "revokeChatInviteLink", payload, 15.0,
      "Failed to revoke invite link");
  if (!res) {
    return std::unexpected(res.error());
  }
  admin_detail::emit_mutation(admin_detail::runtime_options(rt),
                              "invite.revoke",
                              std::format("Revoked invite link {} in chat {}",
                                          opts.invite_link, opts.chat_id),
                              std::move(details), false);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_invite_check(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "invite", "check");
    return 0;
  }
  InviteLinkTargetOptions opts;
  std::string err;
  if (!parse_invite_link_target_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }
  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  const std::string payload =
      payloads::build_check_chat_invite_link_payload(opts.invite_link);
  auto res = admin_detail::send_tdlib_admin(**client_res, "checkChatInviteLink",
                                            payload, 10.0,
                                            "Failed to check invite link");
  if (!res) {
    return std::unexpected(res.error());
  }
  format_invite_check_output(*res, rt, std::cout);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_invite_join(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "invite", "join");
    return 0;
  }
  InviteLinkTargetOptions opts;
  std::string err;
  if (!parse_invite_link_target_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  const std::string payload =
      payloads::build_join_chat_by_invite_link_payload(opts.invite_link);
  std::vector<fmt::MutationField> details = {
      {"invite_link", opts.invite_link, false},
  };
  if (admin_detail::runtime_options(rt).dry_run) {
    details.push_back({"payload", payload, true});
    admin_detail::emit_mutation(
        admin_detail::runtime_options(rt), "invite.join",
        std::format("Would join chat via invite link {}", opts.invite_link),
        std::move(details), true);
    return 0;
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  auto res = admin_detail::send_tdlib_admin(
      **client_res, "joinChatByInviteLink", payload, 15.0,
      "Failed to join chat via invite link");
  if (!res) {
    return std::unexpected(res.error());
  }
  if (auto cid = res->get_int("id")) {
    details.push_back({"chat_id", std::to_string(*cid), true});
  }
  if (auto title = res->get_string("title"); title && !title->empty()) {
    details.push_back({"title", *title, false});
  }
  admin_detail::emit_mutation(
      admin_detail::runtime_options(rt), "invite.join",
      std::format("Processed invite link {}", opts.invite_link),
      std::move(details), false);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_invite_requests(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "invite", "requests");
    return 0;
  }
  InviteRequestsOptions opts;
  std::string err;
  if (!parse_invite_requests_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  if (rt.ensure_chat_loaded) {
    rt.ensure_chat_loaded(opts.chat_id);
  }
  const std::string payload = payloads::build_get_chat_join_requests_payload({
      .chat_id = opts.chat_id,
      .invite_link = opts.invite_link,
      .query = opts.query,
      .limit = opts.limit,
  });
  auto res = admin_detail::send_tdlib_admin(
      **client_res, "getChatJoinRequests", payload, 10.0,
      "Failed to fetch chat join requests");
  if (!res) {
    return std::unexpected(res.error());
  }
  format_join_requests_output(*res, rt, std::cout);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_invite_process(AdminRuntime &rt, const std::vector<std::string> &args,
                      bool approve) {
  const std::string_view sub = approve ? "approve" : "deny";
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "invite", sub);
    return 0;
  }
  InviteProcessRequestOptions opts;
  std::string err;
  if (!parse_invite_process_args(args, opts, approve, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  const std::string method =
      opts.all ? "processChatJoinRequests" : "processChatJoinRequest";
  const std::string payload =
      opts.all ? payloads::build_process_chat_join_requests_payload(
                     opts.chat_id, opts.invite_link, approve)
               : payloads::build_process_chat_join_request_payload(
                     opts.chat_id, opts.user_id, approve);

  const std::string action = approve ? "invite.approve" : "invite.deny";
  std::vector<fmt::MutationField> details = {
      {"chat_id", std::to_string(opts.chat_id), true},
      {"all", opts.all ? "true" : "false", true},
      {"approve", approve ? "true" : "false", true},
  };
  if (opts.all) {
    details.push_back({"invite_link", opts.invite_link, false});
  } else {
    details.push_back({"user_id", std::to_string(opts.user_id), true});
  }

  if (admin_detail::runtime_options(rt).dry_run) {
    details.push_back({"payload", payload, true});
    admin_detail::emit_mutation(
        admin_detail::runtime_options(rt), action,
        opts.all ? std::format("Would {} all join requests for chat {}", sub,
                               opts.chat_id)
                 : std::format("Would {} join request from user {} in chat {}",
                               sub, opts.user_id, opts.chat_id),
        std::move(details), true);
    return 0;
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  if (rt.ensure_chat_loaded) {
    rt.ensure_chat_loaded(opts.chat_id);
  }
  auto res = admin_detail::send_tdlib_admin(
      **client_res, method, payload, 15.0,
      std::format("Failed to {} join request(s)", sub));
  if (!res) {
    return std::unexpected(res.error());
  }
  admin_detail::emit_mutation(
      admin_detail::runtime_options(rt), action,
      opts.all ? std::format("{} all join requests for chat {}",
                             approve ? "Approved" : "Denied", opts.chat_id)
               : std::format("{} join request from user {} in chat {}",
                             approve ? "Approved" : "Denied", opts.user_id,
                             opts.chat_id),
      std::move(details), false);
  return 0;
}

} // namespace

CommandSpec get_invite_spec() {
  return CommandSpec{
      "invite",
      "Manage chat invite links and pending join requests",
      {
          SubcommandSpec{
              "ls",
              "[--revoked] [--creator <user_id>] [-n|--limit <N>] <chat_id>",
              "List active or revoked invite links",
              {
                  OptionSpec{
                      "",
                      "--revoked",
                      "",
                      "List revoked invite links",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--creator",
                      "<user_id>",
                      "Filter by creator user ID",
                      {},
                  },
                  OptionSpec{
                      "-n",
                      "--limit",
                      "<N>",
                      "Maximum links to return (1-100)",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show invite ls help", {}},
              },
          },
          SubcommandSpec{
              "create",
              "[--name <label>] [--expire <ts|duration>] [--limit <N>] "
              "[--request] <chat_id>",
              "Create a new chat invite link",
              {
                  OptionSpec{"", "--name", "<label>", "Invite link label", {}},
                  OptionSpec{
                      "",
                      "--expire",
                      "<ts|duration>",
                      "Link expiration timestamp or duration",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--limit",
                      "<N>",
                      "Maximum member join limit (0-99999)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--request",
                      "",
                      "Require admin approval for join requests",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show invite create help", {}},
              },
          },
          SubcommandSpec{
              "edit",
              "[--name <label>] [--expire <ts|duration>] [--limit <N>] "
              "[--request|--no-request] <chat_id> <invite_link>",
              "Modify an existing invite link",
              {
                  OptionSpec{"", "--name", "<label>", "Invite link label", {}},
                  OptionSpec{
                      "",
                      "--expire",
                      "<ts|duration>",
                      "Link expiration timestamp or duration",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--limit",
                      "<N>",
                      "Maximum member join limit (0-99999)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--request",
                      "",
                      "Require admin approval for join requests",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--no-request",
                      "",
                      "Disable join-request approval requirement",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show invite edit help", {}},
              },
          },
          SubcommandSpec{
              "revoke",
              "<chat_id> <invite_link>",
              "Revoke an invite link",
              {OptionSpec{"-h", "--help", "", "Show invite revoke help", {}}},
          },
          SubcommandSpec{
              "check",
              "<invite_link>",
              "Inspect invite link metadata without joining",
              {OptionSpec{"-h", "--help", "", "Show invite check help", {}}},
          },
          SubcommandSpec{
              "join",
              "<invite_link>",
              "Join a chat or submit a join request via invite link",
              {OptionSpec{"-h", "--help", "", "Show invite join help", {}}},
          },
          SubcommandSpec{
              "requests",
              "[-l|--link <invite_link>] [-q|--query <text>] [-n|--limit <N>] "
              "<chat_id>",
              "List pending join requests",
              {
                  OptionSpec{
                      "-l",
                      "--link",
                      "<invite_link>",
                      "Filter by invite link URL",
                      {},
                  },
                  OptionSpec{
                      "-q",
                      "--query",
                      "<text>",
                      "Filter by requester name/username",
                      {},
                  },
                  OptionSpec{
                      "-n",
                      "--limit",
                      "<N>",
                      "Maximum requests (1-100)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show invite requests help",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "approve",
              "[--all] [-l|--link <invite_link>] <chat_id> [<user_id>]",
              "Approve a single or all pending join requests",
              {
                  OptionSpec{
                      "",
                      "--all",
                      "",
                      "Approve all pending join requests",
                      {},
                  },
                  OptionSpec{
                      "-l",
                      "--link",
                      "<invite_link>",
                      "Scope --all approval to invite link",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show invite approve help",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "deny",
              "[--all] [-l|--link <invite_link>] <chat_id> [<user_id>]",
              "Deny a single or all pending join requests",
              {
                  OptionSpec{
                      "",
                      "--all",
                      "",
                      "Deny all pending join requests",
                      {},
                  },
                  OptionSpec{
                      "-l",
                      "--link",
                      "<invite_link>",
                      "Scope --all denial to invite link",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show invite deny help", {}},
              },
          },
      },
      {},
  };
}

bool parse_invite_ls_args(const std::vector<std::string> &args,
                          InviteListOptions &opts, std::string &err) {
  std::vector<std::string> pos;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    std::string val;
    if (arg == "--revoked") {
      opts.is_revoked = true;
    } else if (arg == "--creator" || arg.starts_with("--creator=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--creator");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      auto uid = parse_nonzero_id(val, "creator user ID");
      if (!uid) {
        err = uid.error();
        return false;
      }
      opts.creator_user_id = *uid;
    } else if (arg == "-n" || arg == "--limit" || arg.starts_with("--limit=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--limit");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      auto lim = parse_int32(val);
      if (!lim || *lim <= 0 || *lim > 100) {
        err = "Limit must be between 1 and 100";
        return false;
      }
      opts.limit = *lim;
    } else if (is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      pos.push_back(arg);
    }
  }
  if (pos.size() != 1) {
    err = "Usage: grm invite ls [options] <chat_id>";
    return false;
  }
  auto cid = parse_nonzero_id(pos[0], "chat ID");
  if (!cid) {
    err = cid.error();
    return false;
  }
  opts.chat_id = *cid;
  return true;
}

bool parse_invite_create_args(const std::vector<std::string> &args,
                              InviteCreateOptions &opts, std::string &err,
                              int64_t now_sec) {
  std::vector<std::string> pos;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    std::string val;
    if (arg == "--name" || arg.starts_with("--name=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--name");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      opts.name = val;
    } else if (arg == "--expire" || arg.starts_with("--expire=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--expire");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      auto ts = admin_detail::parse_future_timestamp(val, now_sec);
      if (!ts) {
        err = ts.error();
        return false;
      }
      opts.expiration_date = *ts;
    } else if (arg == "--limit" || arg.starts_with("--limit=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--limit");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      auto lim = parse_int32(val);
      if (!lim || *lim < 0 || *lim > 99999) {
        err = "Member limit must be between 0 and 99999";
        return false;
      }
      opts.member_limit = *lim;
    } else if (arg == "--request") {
      opts.creates_join_request = true;
    } else if (is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      pos.push_back(arg);
    }
  }
  if (opts.member_limit > 0 && opts.creates_join_request) {
    err = "Cannot combine --limit and --request on an invite link";
    return false;
  }
  if (pos.size() != 1) {
    err = "Usage: grm invite create [options] <chat_id>";
    return false;
  }
  auto cid = parse_nonzero_id(pos[0], "chat ID");
  if (!cid) {
    err = cid.error();
    return false;
  }
  opts.chat_id = *cid;
  return true;
}

bool parse_invite_edit_args(const std::vector<std::string> &args,
                            InviteEditOptions &opts, std::string &err,
                            int64_t now_sec) {
  std::vector<std::string> pos;
  bool seen_request = false;
  bool seen_no_request = false;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    std::string val;
    if (arg == "--name" || arg.starts_with("--name=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--name");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      opts.name = val;
    } else if (arg == "--expire" || arg.starts_with("--expire=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--expire");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      auto ts = admin_detail::parse_future_timestamp(val, now_sec);
      if (!ts) {
        err = ts.error();
        return false;
      }
      opts.expiration_date = *ts;
    } else if (arg == "--limit" || arg.starts_with("--limit=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--limit");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      auto lim = parse_int32(val);
      if (!lim || *lim < 0 || *lim > 99999) {
        err = "Member limit must be between 0 and 99999";
        return false;
      }
      opts.member_limit = *lim;
    } else if (arg == "--request") {
      seen_request = true;
      opts.creates_join_request = true;
    } else if (arg == "--no-request") {
      seen_no_request = true;
      opts.creates_join_request = false;
    } else if (is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      pos.push_back(arg);
    }
  }
  if (seen_request && seen_no_request) {
    err = "Cannot specify both --request and --no-request";
    return false;
  }
  if (opts.member_limit.value_or(0) > 0 &&
      opts.creates_join_request.value_or(false)) {
    err = "Cannot combine --limit and --request on an invite link";
    return false;
  }
  if (pos.size() != 2) {
    err = "Usage: grm invite edit [options] <chat_id> <invite_link>";
    return false;
  }
  auto cid = parse_nonzero_id(pos[0], "chat ID");
  if (!cid) {
    err = cid.error();
    return false;
  }
  if (pos[1].empty()) {
    err = "Invite link cannot be empty";
    return false;
  }
  opts.chat_id = *cid;
  opts.invite_link = pos[1];
  return true;
}

bool parse_invite_revoke_args(const std::vector<std::string> &args,
                              InviteRevokeOptions &opts, std::string &err) {
  std::vector<std::string> pos;
  for (const auto &arg : args) {
    if (is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    }
    pos.push_back(arg);
  }
  if (pos.size() != 2) {
    err = "Usage: grm invite revoke <chat_id> <invite_link>";
    return false;
  }
  auto cid = parse_nonzero_id(pos[0], "chat ID");
  if (!cid) {
    err = cid.error();
    return false;
  }
  if (pos[1].empty()) {
    err = "Invite link cannot be empty";
    return false;
  }
  opts.chat_id = *cid;
  opts.invite_link = pos[1];
  return true;
}

bool parse_invite_link_target_args(const std::vector<std::string> &args,
                                   InviteLinkTargetOptions &opts,
                                   std::string &err) {
  std::vector<std::string> pos;
  for (const auto &arg : args) {
    if (is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    }
    pos.push_back(arg);
  }
  if (pos.size() != 1 || pos[0].empty()) {
    err = "Expected a single <invite_link> argument";
    return false;
  }
  opts.invite_link = pos[0];
  return true;
}

bool parse_invite_requests_args(const std::vector<std::string> &args,
                                InviteRequestsOptions &opts, std::string &err) {
  std::vector<std::string> pos;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    std::string val;
    if (arg == "-l" || arg == "--link" || arg.starts_with("--link=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--link");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      opts.invite_link = val;
    } else if (arg == "-q" || arg == "--query" || arg.starts_with("--query=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--query");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      opts.query = val;
    } else if (arg == "-n" || arg == "--limit" || arg.starts_with("--limit=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--limit");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      auto lim = parse_int32(val);
      if (!lim || *lim <= 0 || *lim > 100) {
        err = "Limit must be between 1 and 100";
        return false;
      }
      opts.limit = *lim;
    } else if (is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      pos.push_back(arg);
    }
  }
  if (pos.size() != 1) {
    err = "Usage: grm invite requests [options] <chat_id>";
    return false;
  }
  auto cid = parse_nonzero_id(pos[0], "chat ID");
  if (!cid) {
    err = cid.error();
    return false;
  }
  opts.chat_id = *cid;
  return true;
}

bool parse_invite_process_args(const std::vector<std::string> &args,
                               InviteProcessRequestOptions &opts, bool approve,
                               std::string &err) {
  opts.approve = approve;
  std::vector<std::string> pos;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    std::string val;
    if (arg == "--all") {
      opts.all = true;
    } else if (arg == "-l" || arg == "--link" || arg.starts_with("--link=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--link");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      opts.invite_link = val;
    } else if (is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      pos.push_back(arg);
    }
  }

  if (opts.all) {
    if (pos.size() != 1) {
      err = std::format("Usage: grm invite {} --all [-l|--link <invite_link>] "
                        "<chat_id>",
                        approve ? "approve" : "deny");
      return false;
    }
    auto cid = parse_nonzero_id(pos[0], "chat ID");
    if (!cid) {
      err = cid.error();
      return false;
    }
    opts.chat_id = *cid;
    return true;
  }

  if (!opts.invite_link.empty()) {
    err = "--link requires --all";
    return false;
  }
  if (pos.size() != 2) {
    err = std::format("Usage: grm invite {} <chat_id> <user_id>",
                      approve ? "approve" : "deny");
    return false;
  }
  auto cid = parse_nonzero_id(pos[0], "chat ID");
  if (!cid) {
    err = cid.error();
    return false;
  }
  auto uid = parse_nonzero_id(pos[1], "user ID");
  if (!uid) {
    err = uid.error();
    return false;
  }
  opts.chat_id = *cid;
  opts.user_id = *uid;
  return true;
}

void format_invite_links_output(const JsonValue &links_json,
                                const AdminRuntime &rt, std::ostream &out) {
  const std::vector<fmt::InfoField> columns = {
      {"invite_link", "INVITE LINK", "", false},
      {"name", "NAME", "", false},
      {"creator_user_id", "CREATOR", "", true},
      {"member_count", "MEMBERS", "", true},
      {"member_limit", "LIMIT", "", true},
      {"pending_join_request_count", "PENDING", "", true},
      {"expiration_date", "EXPIRES", "", false},
      {"creates_join_request", "REQUEST", "", true},
      {"is_primary", "PRIMARY", "", true},
      {"is_revoked", "REVOKED", "", true},
  };
  std::vector<std::vector<std::string>> rows;
  for (const auto &l : links_json.get_array("invite_links")) {
    const int64_t exp = l.get_int("expiration_date").value_or(0);
    rows.push_back({
        l.get_string("invite_link").value_or(""),
        l.get_string("name").value_or(""),
        std::to_string(l.get_int("creator_user_id").value_or(0)),
        std::to_string(l.get_int("member_count").value_or(0)),
        std::to_string(l.get_int("member_limit").value_or(0)),
        std::to_string(l.get_int("pending_join_request_count").value_or(0)),
        exp > 0 ? fmt::format_iso8601(exp) : "never",
        l.get_bool("creates_join_request").value_or(false) ? "true" : "false",
        l.get_bool("is_primary").value_or(false) ? "true" : "false",
        l.get_bool("is_revoked").value_or(false) ? "true" : "false",
    });
  }
  fmt::Formatter::print_table(
      columns, rows,
      admin_detail::make_render_options(admin_detail::runtime_options(rt)), out,
      "No invite links found.");
}

void format_invite_check_output(const JsonValue &info_json,
                                const AdminRuntime &rt, std::ostream &out) {
  const auto type_obj = info_json.get_object("type");
  const std::string type_name =
      type_obj ? type_obj->get_type().value_or("unknown") : "unknown";
  const std::vector<fmt::InfoField> fields = {
      {
          "chat_id",
          "Chat ID",
          std::to_string(info_json.get_int("chat_id").value_or(0)),
          true,
      },
      {"title", "Title", info_json.get_string("title").value_or(""), false},
      {"type", "Type", type_name, false},
      {
          "member_count",
          "Members",
          std::to_string(info_json.get_int("member_count").value_or(0)),
          true,
      },
      {
          "accessible_for",
          "Accessible For (s)",
          std::to_string(info_json.get_int("accessible_for").value_or(0)),
          true,
      },
      {
          "creates_join_request",
          "Requires Approval",
          info_json.get_bool("creates_join_request").value_or(false) ? "true"
                                                                     : "false",
          true,
      },
      {
          "is_public",
          "Public",
          info_json.get_bool("is_public").value_or(false) ? "true" : "false",
          true,
      },
      {
          "description",
          "Description",
          info_json.get_string("description").value_or(""),
          false,
      },
  };
  fmt::Formatter::print_key_value(
      fields,
      admin_detail::make_render_options(admin_detail::runtime_options(rt)),
      out);
}

void format_join_requests_output(const JsonValue &requests_json,
                                 const AdminRuntime &rt, std::ostream &out) {
  const std::vector<fmt::InfoField> columns = {
      {"user_id", "USER ID", "", true},    {"name", "NAME", "", false},
      {"username", "USERNAME", "", false}, {"date", "DATE", "", false},
      {"bio", "BIO", "", false},
  };
  std::vector<std::vector<std::string>> rows;
  for (const auto &r : requests_json.get_array("requests")) {
    const int64_t uid = r.get_int("user_id").value_or(0);
    SenderInfo sender;
    if (uid > 0) {
      if (auto s_obj = JsonValue::parse(std::format(
              R"({{"@type": "messageSenderUser", "user_id": {}}})", uid))) {
        sender = admin_detail::resolve_sender_object(rt, *s_obj);
      }
    }
    const int64_t date_ts = r.get_int("date").value_or(0);
    rows.push_back({
        std::to_string(uid),
        sender.full_name.empty() ? sender.chosen_name : sender.full_name,
        sender.username.empty() ? "" : "@" + sender.username,
        date_ts > 0 ? fmt::format_iso8601(date_ts) : "-",
        r.get_string("bio").value_or(""),
    });
  }
  fmt::Formatter::print_table(
      columns, rows,
      admin_detail::make_render_options(admin_detail::runtime_options(rt)), out,
      "No pending join requests.");
}

std::expected<int, AdminError>
cmd_invite(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (args.empty() || args[0] == "-h" || args[0] == "--help") {
    admin_detail::invoke_help(rt, "invite");
    return 0;
  }

  const std::string &sub = args[0];
  const std::vector<std::string> sub_args(args.begin() + 1, args.end());

  if (sub == "ls" || sub == "list") {
    return handle_invite_ls(rt, sub_args);
  }
  if (sub == "create") {
    return handle_invite_create(rt, sub_args);
  }
  if (sub == "edit") {
    return handle_invite_edit(rt, sub_args);
  }
  if (sub == "revoke") {
    return handle_invite_revoke(rt, sub_args);
  }
  if (sub == "check") {
    return handle_invite_check(rt, sub_args);
  }
  if (sub == "join") {
    return handle_invite_join(rt, sub_args);
  }
  if (sub == "requests") {
    return handle_invite_requests(rt, sub_args);
  }
  if (sub == "approve") {
    return handle_invite_process(rt, sub_args, true);
  }
  if (sub == "deny") {
    return handle_invite_process(rt, sub_args, false);
  }

  admin_detail::invoke_help(rt, "invite");
  return std::unexpected(AdminError{
      .code = ExitCode::Usage,
      .message = "Unknown invite subcommand: " + sub,
  });
}

} // namespace grm
