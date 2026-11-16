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

[[nodiscard]] bool is_flag_token(std::string_view token) noexcept {
  return token.starts_with('-') && !parse_int64(token).has_value();
}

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

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  auto res = admin_detail::send_tdlib_admin(
      **client_res, "getActiveSessions",
      payloads::build_get_active_sessions_payload(), 10.0,
      "Failed to fetch active sessions");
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

  const std::string payload =
      payloads::build_terminate_session_payload(opts.session_id);
  std::vector<fmt::MutationField> details = {
      {"session_id", std::to_string(opts.session_id), false},
  };
  const CliOptions &cli_opts = admin_detail::runtime_options(rt);
  if (cli_opts.dry_run) {
    details.push_back({"payload", payload, true});
    admin_detail::emit_mutation(
        cli_opts, "session.terminate",
        std::format("Would terminate session {}", opts.session_id),
        std::move(details), true);
    return 0;
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  auto res =
      admin_detail::send_tdlib_admin(**client_res, "terminateSession", payload,
                                     15.0, "Failed to terminate session");
  if (!res) {
    return std::unexpected(res.error());
  }
  admin_detail::emit_mutation(
      cli_opts, "session.terminate",
      std::format("Terminated session {}", opts.session_id), std::move(details),
      false);
  return 0;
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

  const std::string_view payload =
      payloads::build_terminate_all_other_sessions_payload();
  std::vector<fmt::MutationField> details;
  const CliOptions &cli_opts = admin_detail::runtime_options(rt);
  if (cli_opts.dry_run) {
    details.push_back({"payload", std::string(payload), true});
    admin_detail::emit_mutation(cli_opts, "session.terminate_others",
                                "Would terminate all other active sessions",
                                std::move(details), true);
    return 0;
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  auto res = admin_detail::send_tdlib_admin(
      **client_res, "terminateAllOtherSessions", payload, 15.0,
      "Failed to terminate other sessions");
  if (!res) {
    return std::unexpected(res.error());
  }
  admin_detail::emit_mutation(cli_opts, "session.terminate_others",
                              "Terminated all other active sessions",
                              std::move(details), false);
  return 0;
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
    if (is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    }
    pos.push_back(arg);
  }
  if (pos.size() != 1) {
    err = "Usage: grm session terminate <session_id>";
    return false;
  }
  auto sid = parse_int64(pos[0]);
  if (!sid || *sid == 0) {
    err = std::format("Invalid session ID: '{}'", pos[0]);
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
