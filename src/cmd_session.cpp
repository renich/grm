/// @file cmd_session.cpp
/// @brief Active Telegram session inspection and termination suite.
#include "grm/cmd_session.hpp"
#include "grm/json_utils.hpp"
#include "grm/payloads.hpp"
#include "grm/string_utils.hpp"
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace grm {

namespace {

[[nodiscard]] std::expected<int, AdminError>
handle_session_ls(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "session", "ls");
    return 0;
  }
  if (!args.empty()) {
    return std::unexpected(AdminError{
        .code = ExitCode::Usage,
        .message = "Unexpected argument for 'session ls': " + args[0],
    });
  }
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  auto res = admin_detail::send_tdlib_admin(
      rt, "getActiveSessions", payloads::build_get_active_sessions_payload(),
      10.0, "Failed to fetch active sessions");
  if (!res) {
    return std::unexpected(res.error());
  }
  format_active_sessions_output(*res, rt, std::cout);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_session_terminate(AdminRuntime &rt,
                         const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "session", "terminate");
    return 0;
  }
  SessionTerminateOptions opts;
  std::string err;
  if (!parse_session_terminate_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }
  return admin_detail::execute_tdlib_mutation(
      rt,
      {
          .action = "session.terminate",
          .method = "terminateSession",
          .payload = payloads::build_terminate_session_payload(opts.session_id),
          .details = {{"session_id", std::to_string(opts.session_id), false}},
          .dry_run_message =
              std::format("Would terminate session {}", opts.session_id),
          .success_message =
              std::format("Terminated session {}", opts.session_id),
          .error_context = "Failed to terminate session",
      });
}

[[nodiscard]] std::expected<int, AdminError>
handle_session_terminate_others(AdminRuntime &rt,
                                const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "session", "terminate-others");
    return 0;
  }
  if (!args.empty()) {
    return std::unexpected(AdminError{
        .code = ExitCode::Usage,
        .message =
            "Unexpected argument for 'session terminate-others': " + args[0],
    });
  }
  return admin_detail::execute_tdlib_mutation(
      rt, {
              .action = "session.terminate_others",
              .method = "terminateAllOtherSessions",
              .payload = std::string(
                  payloads::build_terminate_all_other_sessions_payload()),
              .details = {},
              .dry_run_message = "Would terminate all other active sessions",
              .success_message = "Terminated all other active sessions",
              .error_context = "Failed to terminate other sessions",
          });
}

} // namespace

CommandSpec get_session_spec() {
  return CommandSpec{
      "session",
      "Inspect and terminate active Telegram sessions",
      {
          SubcommandSpec{
              "ls",
              "[-h|--help]",
              "List active Telegram sessions",
              {OptionSpec{"-h", "--help", "", "Show session ls help", {}}},
          },
          SubcommandSpec{
              "terminate",
              "<session_id>",
              "Terminate a specific active session",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show session terminate help",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "terminate-others",
              "[-h|--help]",
              "Terminate all other active sessions except current",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show session terminate-others help",
                      {},
                  },
              },
          },
      },
      {},
  };
}

bool parse_session_terminate_args(const std::vector<std::string> &args,
                                  SessionTerminateOptions &opts,
                                  std::string &err) {
  std::vector<std::string> pos;
  for (const auto &arg : args) {
    if (admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    }
    pos.push_back(arg);
  }
  if (pos.size() != 1) {
    err = "Usage: grm session terminate <session_id>";
    return false;
  }
  auto sid = admin_detail::parse_nonzero_id(pos[0], "session ID");
  if (!sid) {
    err = sid.error();
    return false;
  }
  opts.session_id = *sid;
  return true;
}

void format_active_sessions_output(const JsonValue &sessions_json,
                                   const AdminRuntime &rt, std::ostream &out) {
  const std::vector<fmt::InfoField> columns = {
      {"id", "SESSION ID", "", false},
      {"is_current", "CURRENT", "", true},
      {"application", "APPLICATION", "", false},
      {"device_model", "DEVICE", "", false},
      {"platform", "PLATFORM", "", false},
      {"ip_address", "IP", "", false},
      {"location", "LOCATION", "", false},
      {"last_active", "LAST ACTIVE", "", false},
      {"log_in_date", "LOGGED IN", "", false},
  };
  std::vector<std::vector<std::string>> rows;
  for (const auto &s : sessions_json.get_array("sessions")) {
    const std::string app_name = s.get_string("application_name").value_or("");
    const std::string app_ver =
        s.get_string("application_version").value_or("");
    const std::string app =
        app_ver.empty() ? app_name : std::format("{} {}", app_name, app_ver);
    const std::string platform = s.get_string("platform").value_or("");
    const std::string sys_ver = s.get_string("system_version").value_or("");
    const std::string plat =
        sys_ver.empty() ? platform : std::format("{} {}", platform, sys_ver);
    const int64_t last_active = s.get_int("last_active_date").value_or(0);
    const int64_t login_date = s.get_int("log_in_date").value_or(0);

    rows.push_back({
        s.get_string("id").value_or("0"),
        s.get_bool("is_current").value_or(false) ? "true" : "false",
        app,
        s.get_string("device_model").value_or(""),
        plat,
        s.get_string("ip_address").value_or(""),
        s.get_string("location").value_or(""),
        last_active > 0 ? fmt::format_iso8601(last_active) : "-",
        login_date > 0 ? fmt::format_iso8601(login_date) : "-",
    });
  }
  fmt::Formatter::print_table(
      columns, rows,
      admin_detail::make_render_options(admin_detail::runtime_options(rt)), out,
      "No active sessions found.");
}

std::expected<int, AdminError>
cmd_session(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (args.empty() || args[0] == "-h" || args[0] == "--help") {
    admin_detail::invoke_help(rt, "session");
    return 0;
  }

  const std::string &sub = args[0];
  const std::vector<std::string> sub_args(args.begin() + 1, args.end());

  if (sub == "ls" || sub == "list") {
    return handle_session_ls(rt, sub_args);
  }
  if (sub == "terminate") {
    return handle_session_terminate(rt, sub_args);
  }
  if (sub == "terminate-others") {
    return handle_session_terminate_others(rt, sub_args);
  }

  admin_detail::invoke_help(rt, "session");
  return std::unexpected(AdminError{
      .code = ExitCode::Usage,
      .message = "Unknown session subcommand: " + sub,
  });
}

} // namespace grm
