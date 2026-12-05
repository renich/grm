/// @file app.cpp
/// @brief CLI application router, TDLib lifecycle, send-wait orchestration,
/// and daemon RPC execution runtime.
#include "grm/app.hpp"
#include "grm/cmd_admin_runtime.hpp"
#include "grm/cmd_community.hpp"
#include "grm/cmd_daemon.hpp"
#include "grm/cmd_invite.hpp"
#include "grm/cmd_member.hpp"
#include "grm/cmd_session.hpp"
#include "grm/cmd_user.hpp"
#include "grm/cmd_watch.hpp"
#include "grm/command_registry.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/payloads.hpp"
#include "grm/string_utils.hpp"
#include "grm/version.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <format>
#include <iostream>
#include <span>
#include <sstream>
#include <system_error>
#include <td/telegram/td_json_client.h>
#include <thread>
#include <unordered_set>

namespace grm {

int64_t extract_message_topic_id(const JsonValue &msg) {
  if (auto top = msg.get_object("topic_id")) {
    return top->get_int("forum_topic_id")
        .or_else([&] { return top->get_int("message_thread_id"); })
        .or_else([&] { return top->get_int("direct_messages_chat_topic_id"); })
        .or_else([&] { return top->get_int("saved_messages_topic_id"); })
        .value_or(0);
  }
  return 0;
}

std::string sanitize_single_line(std::string_view input) {
  std::string out;
  out.reserve(input.size());
  for (const char ch : input) {
    const auto uch = static_cast<unsigned char>(ch);
    if (uch < 0x20U || uch == 0x7FU) {
      out.push_back(' ');
    } else {
      out.push_back(ch);
    }
  }
  return out;
}

namespace {

[[nodiscard]] bool has_exec_flag(std::span<const std::string> tail) noexcept {
  for (const auto &arg : tail) {
    if (arg == "--") {
      break;
    }
    if (arg == "--exec" || arg.starts_with("--exec=")) {
      return true;
    }
  }
  return false;
}

[[nodiscard]] bool
is_stdin_import_contacts(std::span<const std::string> tail) noexcept {
  std::string_view file_path;
  bool has_positional = false;
  for (size_t i = 0; i < tail.size(); ++i) {
    const std::string_view arg(tail[i]);
    if (arg == "--") {
      if (i + 1 < tail.size()) {
        file_path = tail[i + 1];
      }
      break;
    }
    if (arg == "-f" || arg == "--file") {
      if (i + 1 < tail.size()) {
        file_path = tail[++i];
      }
    } else if (arg.starts_with("--file=")) {
      file_path = arg.substr(7);
    } else if (arg == "--format") {
      if (i + 1 < tail.size()) {
        ++i;
      }
    } else if (arg.starts_with("--format=")) {
      continue;
    } else if ((!arg.starts_with('-') || arg == "-") && !has_positional) {
      file_path = arg;
      has_positional = true;
    }
  }
  return file_path.empty() || file_path == "-";
}

[[nodiscard]] std::string
build_get_option_payload(std::string_view option_name) {
  return std::format(R"({{"@type": "getOption", "name": "{}"}})",
                     escape_json_string(option_name));
}

[[nodiscard]] std::string build_chat_id_payload(int64_t chat_id) {
  return std::format(R"({{"chat_id": {}}})", chat_id);
}

[[nodiscard]] std::string build_tdlib_params_payload(
    const Config &cfg, const std::filesystem::path &db_path, bool use_test_dc) {
  return std::format(
      R"({{
        "@type": "setTdlibParameters",
        "use_test_dc": {},
        "database_directory": "{}",
        "files_directory": "{}/files",
        "database_encryption_key": "",
        "use_file_database": true,
        "use_chat_info_database": true,
        "use_message_database": true,
        "use_secret_chats": true,
        "api_id": {},
        "api_hash": "{}",
        "system_language_code": "en",
        "device_model": "Desktop",
        "system_version": "Linux x86_64",
        "application_version": "{}"
      }})",
      use_test_dc ? "true" : "false", escape_json_string(db_path.string()),
      escape_json_string(db_path.string()), cfg.api_id,
      escape_json_string(cfg.api_hash), VERSION);
}

[[nodiscard]] std::string build_plain_formatted_text(std::string_view text) {
  return std::format(
      R"({{"@type": "formattedText", "text": "{}", "entities": []}})",
      escape_json_string(text));
}

[[nodiscard]] std::string
build_parse_entities_payload(std::string_view text,
                             std::string_view parse_mode_json) {
  return std::format(
      R"({{"@type": "parseTextEntities", "text": "{}", "parse_mode": {}}})",
      escape_json_string(text), parse_mode_json);
}

[[nodiscard]] std::string query_tdlib_option(std::string_view option_name) {
  const std::string req = build_get_option_payload(option_name);
  const char *raw = td_execute(req.c_str());
  if (raw == nullptr) {
    return {};
  }
  auto parsed = JsonValue::parse(raw);
  if (!parsed) {
    return {};
  }
  return parsed->get_string("value").value_or("");
}

struct SendUpdateIds {
  int64_t old_id{0};
  int64_t new_id{0};
};

[[nodiscard]] SendUpdateIds extract_send_ids(const JsonValue &val) {
  SendUpdateIds ids;
  ids.old_id = val.get_int("old_message_id").value_or(0);
  if (auto msg_obj = val.get_object("message")) {
    ids.new_id = msg_obj->get_int("id").value_or(0);
  }
  return ids;
}

[[nodiscard]] std::string format_send_failed_error(const JsonValue &val) {
  std::string err_msg = "Send failed";
  int64_t code = 0;
  if (auto err_obj = val.get_object("error")) {
    err_msg = err_obj->get_string("message").value_or("Send failed");
    code = err_obj->get_int("code").value_or(0);
  }
  return std::format("TDLib Error [{}]: {}", code, err_msg);
}

struct SingleSendState {
  std::mutex mutex;
  std::condition_variable cv;
  bool finished{false};
  bool success{false};
  int64_t final_id{0};
  int64_t pending_id{0};
  std::string error;
  std::unordered_map<int64_t, int64_t> succeeded_ids;
  std::unordered_map<int64_t, std::string> failed_ids;
};

void handle_single_send_update(const std::shared_ptr<SingleSendState> &state,
                               const JsonValue &val) {
  const auto type = val.get_type().value_or("");
  if (type == "updateMessageSendSucceeded") {
    const auto [old_id, new_id] = extract_send_ids(val);
    std::scoped_lock lock(state->mutex);
    if (old_id != 0) {
      state->succeeded_ids[old_id] = (new_id != 0) ? new_id : old_id;
    }
    if (new_id != 0) {
      state->succeeded_ids[new_id] = new_id;
    }
    if (state->pending_id != 0 &&
        (old_id == state->pending_id || new_id == state->pending_id)) {
      state->finished = true;
      state->success = true;
      state->final_id = (new_id != 0) ? new_id : old_id;
      state->cv.notify_one();
    }
  } else if (type == "updateMessageSendFailed") {
    const auto [old_id, new_id] = extract_send_ids(val);
    const std::string err_formatted = format_send_failed_error(val);
    std::scoped_lock lock(state->mutex);
    if (old_id != 0) {
      state->failed_ids[old_id] = err_formatted;
    }
    if (new_id != 0) {
      state->failed_ids[new_id] = err_formatted;
    }
    if (state->pending_id != 0 &&
        (old_id == state->pending_id || new_id == state->pending_id)) {
      state->finished = true;
      state->success = false;
      state->error = err_formatted;
      state->cv.notify_one();
    }
  }
}

[[nodiscard]] std::expected<int64_t, std::string>
await_single_send_completion(const std::shared_ptr<SingleSendState> &state,
                             int64_t returned_id,
                             std::chrono::duration<double> timeout) {
  std::unique_lock<std::mutex> lock(state->mutex);
  state->pending_id = returned_id;
  if (auto it = state->succeeded_ids.find(returned_id);
      it != state->succeeded_ids.end()) {
    return it->second;
  }
  if (auto fail_it = state->failed_ids.find(returned_id);
      fail_it != state->failed_ids.end()) {
    return std::unexpected(fail_it->second);
  }

  const bool signaled =
      state->cv.wait_for(lock, timeout, [&] { return state->finished; });
  if (!signaled) {
    grm::log::warn("Timeout waiting for updateMessageSendSucceeded, proceeding "
                   "with local ID: " +
                   std::to_string(returned_id));
    return returned_id;
  }
  if (!state->success) {
    return std::unexpected(state->error);
  }
  return state->final_id;
}

struct BatchSendState {
  std::mutex mutex;
  std::condition_variable cv;
  bool finished{false};
  bool success{false};
  std::string error;
  std::unordered_map<int64_t, int64_t> succeeded_ids;
  std::unordered_map<int64_t, std::string> failed_ids;
  std::unordered_set<int64_t> pending_ids;
};

void evaluate_batch_completion(BatchSendState &state) {
  if (state.pending_ids.empty()) {
    return;
  }
  bool any_failed = false;
  bool all_done = true;
  for (int64_t pid : state.pending_ids) {
    if (auto fail_it = state.failed_ids.find(pid);
        fail_it != state.failed_ids.end()) {
      any_failed = true;
      if (state.error.empty()) {
        state.error = fail_it->second;
      }
    } else if (!state.succeeded_ids.contains(pid)) {
      all_done = false;
    }
  }
  if (all_done) {
    state.success = !any_failed;
    state.finished = true;
    state.cv.notify_one();
  }
}

void handle_batch_send_update(const std::shared_ptr<BatchSendState> &state,
                              const JsonValue &val) {
  const auto type = val.get_type().value_or("");
  if (type == "updateMessageSendSucceeded") {
    const auto [old_id, new_id] = extract_send_ids(val);
    std::scoped_lock lock(state->mutex);
    if (old_id != 0) {
      state->succeeded_ids[old_id] = (new_id != 0) ? new_id : old_id;
    }
    if (new_id != 0) {
      state->succeeded_ids[new_id] = new_id;
    }
    evaluate_batch_completion(*state);
  } else if (type == "updateMessageSendFailed") {
    const auto [old_id, new_id] = extract_send_ids(val);
    const std::string err_formatted = format_send_failed_error(val);
    std::scoped_lock lock(state->mutex);
    if (old_id != 0) {
      state->failed_ids[old_id] = err_formatted;
    }
    if (new_id != 0) {
      state->failed_ids[new_id] = err_formatted;
    }
    evaluate_batch_completion(*state);
  }
}

[[nodiscard]] std::vector<int64_t> resolve_final_batch_ids(
    const std::vector<int64_t> &returned_ids,
    const std::unordered_map<int64_t, int64_t> &succeeded_ids) {
  std::vector<int64_t> final_ids;
  final_ids.reserve(returned_ids.size());
  for (int64_t mid : returned_ids) {
    if (auto it = succeeded_ids.find(mid); it != succeeded_ids.end()) {
      final_ids.push_back(it->second);
    } else {
      final_ids.push_back(mid);
    }
  }
  return final_ids;
}

[[nodiscard]] std::expected<std::vector<int64_t>, std::string>
await_batch_send_completion(const std::shared_ptr<BatchSendState> &state,
                            const std::vector<int64_t> &returned_ids,
                            std::string_view method_name,
                            const std::vector<int64_t> &pending_to_wait,
                            std::chrono::duration<double> timeout) {
  std::unique_lock<std::mutex> lock(state->mutex);
  for (int64_t pid : pending_to_wait) {
    state->pending_ids.insert(pid);
  }
  evaluate_batch_completion(*state);
  if (!state->finished) {
    const bool signaled =
        state->cv.wait_for(lock, timeout, [&] { return state->finished; });
    if (!signaled) {
      grm::log::warn("Timeout waiting for batch send completion (" +
                     std::string(method_name) +
                     "), proceeding with returned IDs");
      return returned_ids;
    }
  }
  if (!state->success) {
    return std::unexpected(state->error);
  }
  return resolve_final_batch_ids(returned_ids, state->succeeded_ids);
}

using SubcmdFn =
    std::expected<int, std::string> (App::*)(const std::vector<std::string> &);

struct SubcmdRoute {
  std::string_view name;
  SubcmdFn handler;
};

[[nodiscard]] std::expected<int, std::string>
dispatch_subcommand_table(App &app, const std::string &cmd_name,
                          const std::vector<std::string> &sub_args,
                          std::span<const SubcmdRoute> routes) {
  if (sub_args.empty() || sub_args[0] == "-h" || sub_args[0] == "--help") {
    App::print_command_help(cmd_name, fmt::OutputFormat::Auto);
    return 0;
  }
  const std::string &sub = sub_args[0];
  std::vector<std::string> sub_opts(sub_args.begin() + 1, sub_args.end());
  for (const auto &route : routes) {
    if (route.name == sub) {
      return (app.*route.handler)(sub_opts);
    }
  }
  App::print_command_help(cmd_name, fmt::OutputFormat::Auto);
  return app.fail(ExitCode::Usage,
                  "Unknown " + cmd_name + " subcommand: " + sub);
}

[[nodiscard]] bool wants_all_help(const std::vector<std::string> &args) {
  return std::ranges::any_of(args,
                             [](const std::string &arg) {
                               return arg == "--help=all" || arg == "-H";
                             }) ||
         (args.size() >= 2 && (args[0] == "--help" || args[0] == "help") &&
          args[1] == "all");
}

void log_auth_code_delivery(const JsonValue &state) {
  auto code_info = state.get_object("code_info");
  auto code_type_obj = code_info ? code_info->get_object("type") : std::nullopt;
  auto code_type = code_type_obj ? code_type_obj->get_type() : std::nullopt;
  if (!code_type) {
    return;
  }
  if (*code_type == "authenticationCodeTypeTelegramMessage") {
    grm::log::auth("Code sent as an in-app message to your active Telegram "
                   "client (Chat: Telegram Service Notifications).");
  } else if (*code_type == "authenticationCodeTypeSms") {
    grm::log::auth("Code sent via SMS to your phone number.");
  } else if (*code_type == "authenticationCodeTypeCall") {
    grm::log::auth("Code will be delivered via an automated phone call.");
  } else {
    grm::log::auth("Code delivery method: " + *code_type);
  }
}

[[nodiscard]] bool
is_daemon_disallowed_rpc(const std::vector<std::string> &argv) noexcept {
  if (argv.empty()) {
    return false;
  }
  const std::string_view cmd = argv[0];
  if (cmd == "daemon" || cmd == "login" || cmd == "logout" ||
      cmd == "transferChatOwnership") {
    return true;
  }
  if (cmd == "auth" && argv.size() >= 2 &&
      (argv[1] == "login" || argv[1] == "logout")) {
    return true;
  }
  return is_interactive_or_stdin_command(argv);
}

[[nodiscard]] CliOptions
cli_options_from_daemon_request(const DaemonRequest &req,
                                bool resolve_auto_for_rpc) {
  CliOptions opts;
  opts.format = req.format;
  opts.color_mode = req.color_mode;
  if (resolve_auto_for_rpc) {
    if (opts.format == fmt::OutputFormat::Auto) {
      opts.format =
          req.is_tty ? fmt::OutputFormat::Human : fmt::OutputFormat::Plain;
    }
    if (opts.color_mode == fmt::ColorMode::Auto) {
      opts.color_mode = (req.is_tty && !req.no_color) ? fmt::ColorMode::Always
                                                      : fmt::ColorMode::Never;
    }
  }
  opts.name_format = req.name_format;
  opts.verbosity = req.verbosity;
  opts.fields = req.fields;
  opts.pretty = req.pretty;
  opts.dry_run = req.dry_run;
  if (!req.cwd.empty()) {
    opts.client_cwd = req.cwd;
  }
  return opts;
}

[[nodiscard]] int
run_daemon_watch_session(TdClient *client, const DaemonRequest &req,
                         const std::function<bool(std::string_view)> &emit_out,
                         const std::function<bool(std::string_view)> &emit_err,
                         const std::function<bool()> &is_cancelled) {
  const CliOptions watch_opts = cli_options_from_daemon_request(req, false);
  if (client == nullptr) {
    (void)emit_err("TDLib client is not initialized\n");
    return static_cast<int>(ExitCode::Auth);
  }

  std::vector<std::string> watch_args;
  if (req.argv.size() >= 2 && req.argv[0] == "msg" && req.argv[1] == "tail") {
    watch_args.assign(req.argv.begin() + 2, req.argv.end());
  } else if (!req.argv.empty() && req.argv[0] == "watch") {
    watch_args.assign(req.argv.begin() + 1, req.argv.end());
  } else {
    watch_args = req.argv;
  }

  ExitCode watch_exit = ExitCode::Ok;
  WatchCallbacks wcb{
      .on_output = emit_out,
      .on_error = emit_err,
      .poll_cancelled = is_cancelled,
  };
  auto res = run_watch_command(*client, watch_opts, watch_args, std::move(wcb),
                               watch_exit);
  if (!res) {
    const auto resolved = fmt::resolve_format(watch_opts.format);
    if (resolved == fmt::OutputFormat::Json ||
        resolved == fmt::OutputFormat::JsonL ||
        resolved == fmt::OutputFormat::Csv) {
      std::ostringstream err_oss;
      App::emit_error(watch_exit, res.error(), watch_opts, err_oss);
      (void)emit_err(err_oss.str());
    } else {
      (void)emit_err(std::format("[ERROR] {}\n", res.error()));
    }
    return static_cast<int>(watch_exit);
  }
  return *res;
}

} // namespace

bool is_interactive_or_stdin_command(
    const std::vector<std::string> &argv) noexcept {
  if (argv.empty()) {
    return false;
  }
  const std::string_view cmd = argv[0];
  const std::span<const std::string> all_args(argv);
  if (cmd == "watch") {
    return has_exec_flag(all_args.subspan(1));
  }
  if (cmd == "msg" && argv.size() >= 2 && argv[1] == "tail") {
    return has_exec_flag(all_args.subspan(2));
  }
  if (cmd == "member" && argv.size() >= 2 && argv[1] == "transfer-owner") {
    return true;
  }
  if (cmd == "transferChatOwnership") {
    return true;
  }
  if (cmd == "user" && argv.size() >= 2 && argv[1] == "import-contacts") {
    return is_stdin_import_contacts(all_args.subspan(2));
  }
  return false;
}

App::App(Config config, CliOptions options)
    : config_(std::move(config)), options_(std::move(options)) {}

App::~App() {
  if (client_) {
    client_->stop();
    client_.reset();
  }
}

ExitCode App::classify_error(std::string_view msg) noexcept {
  if (msg.contains("Unknown command") || msg.contains("Unknown ") ||
      msg.contains("Usage:") || msg.contains("Missing argument") ||
      msg.contains("Missing value") || msg.contains("Invalid ") ||
      msg.contains("Limit must be")) {
    return ExitCode::Usage;
  }
  if (msg.contains("Not authenticated") ||
      msg.contains("Missing Telegram API credentials") ||
      msg.contains("Authentication aborted") || msg.contains("Invalid code") ||
      msg.contains("cloud password") || msg.contains("Unauthorized") ||
      msg.contains("401")) {
    return ExitCode::Auth;
  }
  if (msg.contains("timeout") || msg.contains("Timeout") ||
      msg.contains("timed out")) {
    return ExitCode::Timeout;
  }
  if (msg.contains("TDLib") || msg.contains("error_code")) {
    return ExitCode::TdError;
  }
  if (msg.contains("Partial") || msg.contains("partial")) {
    return ExitCode::PartialBatch;
  }
  return ExitCode::Error;
}

std::string_view App::exit_code_name(ExitCode code) noexcept {
  switch (code) {
  case ExitCode::Ok:
    return "ok";
  case ExitCode::Error:
    return "error";
  case ExitCode::Usage:
    return "usage_error";
  case ExitCode::Auth:
    return "auth_error";
  case ExitCode::TdError:
    return "tdlib_error";
  case ExitCode::Timeout:
    return "timeout";
  case ExitCode::PartialBatch:
    return "partial_batch";
  }
  return "error";
}

void App::emit_error(ExitCode code, const std::string &msg,
                     const CliOptions &options, std::ostream &err) {
  const auto resolved = fmt::resolve_format(options.format);
  if (resolved == fmt::OutputFormat::Json ||
      resolved == fmt::OutputFormat::JsonL ||
      resolved == fmt::OutputFormat::Csv) {
    fmt::Formatter::print_error(
        {
            .code = static_cast<int>(code),
            .error_type = std::string(exit_code_name(code)),
            .message = msg,
            .remediation = "",
        },
        options.format, options.color_mode, err, options.pretty);
  } else {
    grm::log::error(msg);
  }
}

std::unexpected<std::string> App::fail(ExitCode code, std::string msg) {
  last_exit_code_ = code;
  return std::unexpected(std::move(msg));
}

std::filesystem::path App::effective_db_dir() const {
  return options_.use_test_dc ? (config_.db_dir / "test_dc") : config_.db_dir;
}

void App::print_version() { std::cout << "grm " << VERSION << "\n"; }

void App::print_usage(fmt::OutputFormat format, bool pretty) {
  if (format == fmt::OutputFormat::Json || format == fmt::OutputFormat::JsonL) {
    std::cout << CommandRegistry::get_instance().render_global_help_json(
        pretty);
  } else {
    std::cout << CommandRegistry::get_instance().render_global_help();
  }
}

bool App::is_help_requested(const std::vector<std::string> &args) {
  return std::ranges::any_of(args, [](const std::string &arg) {
    return arg == "-h" || arg == "--help" || arg == "--help=all";
  });
}

void App::print_command_help(const std::string &cmd, fmt::OutputFormat format,
                             bool pretty) {
  if (format == fmt::OutputFormat::Json || format == fmt::OutputFormat::JsonL) {
    std::cout << CommandRegistry::get_instance().render_command_help_json(
        cmd, pretty);
  } else {
    std::cout << CommandRegistry::get_instance().render_command_help(cmd);
  }
}

void App::print_subcommand_help(const std::string &cmd,
                                const std::string &subcmd,
                                fmt::OutputFormat format, bool pretty) {
  if (format == fmt::OutputFormat::Json || format == fmt::OutputFormat::JsonL) {
    std::cout << CommandRegistry::get_instance().render_subcommand_help_json(
        cmd, subcmd, pretty);
  } else {
    std::cout << CommandRegistry::get_instance().render_subcommand_help(cmd,
                                                                        subcmd);
  }
}

void App::print_command_help(const std::string &cmd) const {
  print_command_help(cmd, options_.format, options_.pretty);
}

void App::print_subcommand_help(const std::string &cmd,
                                const std::string &subcmd) const {
  print_subcommand_help(cmd, subcmd, options_.format, options_.pretty);
}

void App::print_login_help(fmt::OutputFormat format) {
  print_command_help("login", format);
}

void App::print_logout_help(fmt::OutputFormat format) {
  print_command_help("logout", format);
}

void App::print_auth_help(fmt::OutputFormat format) {
  print_command_help("auth", format);
}

void App::print_config_help(fmt::OutputFormat format) {
  print_command_help("config", format);
}

void App::print_doctor_help(fmt::OutputFormat format) {
  print_command_help("doctor", format);
}

void App::print_chat_help(fmt::OutputFormat format) {
  print_command_help("chat", format);
}

void App::print_msg_help(fmt::OutputFormat format) {
  print_command_help("msg", format);
}

void App::print_topic_help(fmt::OutputFormat format) {
  print_command_help("topic", format);
}

void App::print_file_help(fmt::OutputFormat format) {
  print_command_help("file", format);
}

void App::print_daemon_help(fmt::OutputFormat format) {
  print_command_help("daemon", format);
}

void App::print_watch_help(fmt::OutputFormat format) {
  print_command_help("watch", format);
}

void App::print_member_help(fmt::OutputFormat format) {
  print_command_help("member", format);
}

void App::print_invite_help(fmt::OutputFormat format) {
  print_command_help("invite", format);
}

void App::print_user_help(fmt::OutputFormat format) {
  print_command_help("user", format);
}

void App::print_session_help(fmt::OutputFormat format) {
  print_command_help("session", format);
}

void App::print_community_help(fmt::OutputFormat format) {
  print_command_help("community", format);
}

std::string App::get_auth_state() const {
  std::scoped_lock lock(auth_mutex_);
  return auth_state_;
}

void App::update_auth_state(std::string state, bool closed) {
  {
    std::scoped_lock lock(auth_mutex_);
    auth_state_ = std::move(state);
    if (closed) {
      is_closed_ = true;
    }
  }
  auth_cv_.notify_all();
}

std::string App::get_qr_link() const {
  std::scoped_lock lock(auth_mutex_);
  return qr_link_;
}

void App::set_qr_link(std::string link) {
  std::scoped_lock lock(auth_mutex_);
  qr_link_ = std::move(link);
}

std::expected<void, std::string> App::init_tdlib() {
  if (client_) {
    return {};
  }

  client_ = std::make_unique<TdClient>(config_);
  client_->on_update([this](const JsonValue &update) {
    const auto update_type = update.get_type();
    if (update_type == "updateCommunity") {
      if (auto comm = update.get_object("community")) {
        const int64_t cid = comm->get_int("id").value_or(0);
        if (cid != 0) {
          std::scoped_lock lock(community_cache_mutex_);
          community_cache_[cid] = comm->to_string();
        }
      }
      return;
    }
    if (update_type != "updateAuthorizationState") {
      return;
    }
    auto state = update.get_object("authorization_state");
    auto sttype = state ? state->get_type() : std::nullopt;
    if (!sttype) {
      return;
    }
    grm::log::debug("[Auth State]: " + *sttype);
    if (*sttype == "authorizationStateWaitCode") {
      log_auth_code_delivery(*state);
    } else if (*sttype == "authorizationStateWaitOtherDeviceConfirmation") {
      if (auto link = state->get_string("link")) {
        set_qr_link(*link);
      }
    }
    update_auth_state(*sttype, *sttype == "authorizationStateClosed");
    if (*sttype == "authorizationStateWaitTdlibParameters") {
      send_tdlib_parameters();
    }
  });

  if (auto res = client_->start(); !res) {
    return std::unexpected(res.error());
  }

  client_->send_async("getAuthorizationState", "{}");
  return {};
}

void App::send_tdlib_parameters() {
  if (!client_) {
    return;
  }

  if (options_.use_test_dc) {
    grm::log::info("Connecting to Telegram Test Data Center (Test DC)...");
  }
  const std::string params = build_tdlib_params_payload(
      config_, effective_db_dir(), options_.use_test_dc);
  client_->send_async("setTdlibParameters", params);
}

std::expected<void, std::string> App::ensure_authenticated() {
  if (config_.api_id == 0 || config_.api_hash.empty()) {
    return fail(
        ExitCode::Auth,
        "Missing Telegram API credentials. Please set 'api_id' and 'api_hash' "
        "in " +
            config_.config_path.string() + " (or pass via -c/--config).");
  }

  if (auto res = init_tdlib(); !res) {
    return fail(ExitCode::TdError, res.error());
  }

  {
    std::unique_lock<std::mutex> lock(auth_mutex_);
    auth_cv_.wait_for(lock, std::chrono::seconds(10), [this] {
      return auth_state_ == "authorizationStateReady" ||
             auth_state_ == "authorizationStateWaitPhoneNumber" ||
             auth_state_ == "authorizationStateWaitOtherDeviceConfirmation" ||
             auth_state_ == "authorizationStateWaitCode" ||
             auth_state_ == "authorizationStateWaitPassword" || is_closed_;
    });
  }

  if (get_auth_state() == "authorizationStateReady") {
    return {};
  }

  return fail(
      ExitCode::Auth,
      "Not authenticated. Please run 'grm login' to authenticate first.");
}

void App::ensure_chat_loaded(int64_t chat_id) {
  if (!client_) {
    return;
  }
  const std::string chat_req = build_chat_id_payload(chat_id);
  auto chat_res = client_->send_request("getChat", chat_req, 3.0);
  if (!chat_res) {
    if (chat_id < -1000000000000LL) {
      const int64_t sg_id = -chat_id - 1000000000000LL;
      chat_res = client_->send_request(
          "createSupergroupChat",
          std::format(R"({{"supergroup_id": {}, "force": false}})", sg_id),
          3.0);
    } else if (chat_id < 0) {
      chat_res = client_->send_request(
          "createBasicGroupChat",
          std::format(R"({{"basic_group_id": {}, "force": false}})", -chat_id),
          3.0);
    } else if (chat_id > 0) {
      chat_res = client_->send_request(
          "createPrivateChat",
          std::format(R"({{"user_id": {}, "force": false}})", chat_id), 3.0);
    }

    if (!chat_res) {
      if (auto load_res =
              client_->send_request("loadChats", R"({"limit": 100})", 5.0);
          !load_res) {
        grm::log::debug("loadChats: " + load_res.error());
      }
      for (int i = 0; i < 10; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (client_->send_request("getChat", chat_req, 2.0)) {
          break;
        }
      }
    }
  }
  if (auto open_res = client_->send_request("openChat", chat_req, 2.0);
      !open_res) {
    grm::log::debug("openChat failed for chat " + std::to_string(chat_id) +
                    ": " + open_res.error());
  }
}

std::expected<int64_t, std::string>
App::send_message_and_wait(const std::string &payload, double timeout_seconds) {
  if (!client_) {
    return std::unexpected("TDLib client is not initialized");
  }

  auto state = std::make_shared<SingleSendState>();
  auto update_guard = client_->subscribe_update(
      [state](const JsonValue &val) { handle_single_send_update(state, val); });

  auto res = client_->send_request("sendMessage", payload, timeout_seconds);
  if (!res) {
    return std::unexpected(res.error());
  }

  const int64_t returned_id = res->get_int("id").value_or(0);
  if (!res->get_object("sending_state") || returned_id == 0) {
    return returned_id;
  }

  return await_single_send_completion(
      state, returned_id, std::chrono::duration<double>(timeout_seconds));
}

std::expected<std::vector<int64_t>, std::string>
App::wait_for_batch_send(TdClient &client, const std::string &method_name,
                         const std::string &payload, double timeout_seconds) {
  auto state = std::make_shared<BatchSendState>();
  auto update_guard = client.subscribe_update(
      [state](const JsonValue &val) { handle_batch_send_update(state, val); });

  auto res = client.send_request(method_name, payload, timeout_seconds);
  if (!res) {
    return std::unexpected(res.error());
  }

  auto msg_array = res->get_array("messages");
  if (msg_array.empty()) {
    return std::unexpected("TDLib returned no messages for " + method_name);
  }

  std::vector<int64_t> returned_ids;
  std::vector<int64_t> pending_to_wait;
  for (const auto &msg_elem : msg_array) {
    const int64_t mid = msg_elem.get_int("id").value_or(0);
    if (mid != 0) {
      returned_ids.push_back(mid);
      if (msg_elem.get_object("sending_state")) {
        pending_to_wait.push_back(mid);
      }
    }
  }

  if (returned_ids.empty()) {
    return std::unexpected("TDLib returned no valid message IDs for " +
                           method_name);
  }
  if (pending_to_wait.empty()) {
    return returned_ids;
  }
  return await_batch_send_completion(
      state, returned_ids, method_name, pending_to_wait,
      std::chrono::duration<double>(timeout_seconds));
}

std::expected<std::vector<int64_t>, std::string>
App::forward_messages_and_wait(int64_t from_chat_id, int64_t to_chat_id,
                               const std::vector<int64_t> &message_ids,
                               int64_t topic_id, bool send_copy,
                               bool remove_caption, double timeout_seconds) {
  if (!client_) {
    return std::unexpected("TDLib client is not initialized");
  }
  if (message_ids.empty()) {
    return std::unexpected("No message IDs specified to forward");
  }
  const std::string payload = payloads::build_forward_messages_payload(
      to_chat_id, from_chat_id, message_ids, topic_id, send_copy,
      remove_caption);
  auto res = wait_for_batch_send(*client_, "forwardMessages", payload,
                                 timeout_seconds);
  if (!res && res.error().starts_with("TDLib returned no ")) {
    return std::unexpected(
        "No messages could be forwarded (chat or messages may be restricted)");
  }
  return res;
}

std::expected<int, std::string>
App::parse_login_args(const std::vector<std::string> &args) {
  auto consume_value =
      [&](size_t &idx, std::string_view arg,
          std::string_view prefix) -> std::expected<std::string, std::string> {
    if (!prefix.empty() && arg.starts_with(prefix)) {
      const std::string_view val = arg.substr(prefix.size());
      if (val.empty()) {
        print_command_help("login");
        return fail(ExitCode::Usage,
                    "Missing value for " + std::string(prefix));
      }
      return std::string(val);
    }
    if (idx + 1 >= args.size()) {
      print_command_help("login");
      return fail(ExitCode::Usage, "Missing value for " + std::string(arg));
    }
    return args[++idx];
  };

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (arg == "-p" || arg == "--phone" || arg.starts_with("--phone=")) {
      auto val = consume_value(i, arg, "--phone=");
      if (!val) {
        return std::unexpected(val.error());
      }
      options_.phone = std::move(*val);
    } else if (arg == "-k" || arg == "--code" || arg.starts_with("--code=")) {
      auto val = consume_value(i, arg, "--code=");
      if (!val) {
        return std::unexpected(val.error());
      }
      options_.code = std::move(*val);
    } else if (arg == "-q" || arg == "--qr") {
      options_.qr = true;
    } else if (arg == "--password-file" ||
               arg.starts_with("--password-file=")) {
      auto val = consume_value(i, arg, "--password-file=");
      if (!val) {
        return std::unexpected(val.error());
      }
      options_.password_file = std::move(*val);
    } else if (arg == "--password-stdin") {
      options_.password_stdin = true;
    } else {
      print_command_help("login");
      return fail(ExitCode::Usage, "Unknown login option: " + std::string(arg));
    }
  }
  return 0;
}

std::expected<int, std::string>
App::dispatch_command(const std::string &cmd,
                      const std::vector<std::string> &sub_args) {
  static constexpr std::array<SubcmdRoute, 14> kTopRoutes = {
      {
          {"auth", &App::cmd_auth},
          {"config", &App::cmd_config},
          {"doctor", &App::cmd_doctor},
          {"daemon", &App::cmd_daemon},
          {"watch", &App::cmd_watch},
          {"member", &App::cmd_member},
          {"invite", &App::cmd_invite},
          {"user", &App::cmd_user},
          {"community", &App::cmd_community},
          {"session", &App::cmd_session},
          {"search", &App::cmd_search},
          {"story", &App::cmd_story},
      },
  };
  for (const auto &route : kTopRoutes) {
    if (route.name == cmd) {
      return (this->*route.handler)(sub_args);
    }
  }

  if (cmd == "login") {
    if (is_help_requested(sub_args)) {
      print_command_help("login");
      return 0;
    }
    if (auto p = parse_login_args(sub_args); !p) {
      return p;
    }
    return cmd_login();
  }
  if (cmd == "logout") {
    if (is_help_requested(sub_args)) {
      print_command_help("logout");
      return 0;
    }
    return cmd_logout();
  }
  if (cmd == "completion") {
    return cmd_completion(sub_args);
  }
  if (cmd == "folder") {
    if (!sub_args.empty()) {
      const std::string &sub = sub_args[0];
      std::vector<std::string> sub_opts(sub_args.begin() + 1, sub_args.end());
      if (sub == "info") {
        return cmd_folder_info(sub_opts);
      }
      if (sub == "invite") {
        return cmd_folder_invite(sub_opts);
      }
    }
    return cmd_folder(sub_args);
  }
  if (cmd == "status") {
    if (!sub_args.empty() && sub_args[0] == "current") {
      return cmd_status_current({sub_args.begin() + 1, sub_args.end()});
    }
    return cmd_status(sub_args);
  }
  if (cmd == "chat") {
    static constexpr std::array<SubcmdRoute, 18> kChatRoutes = {
        {
            {"ls", &App::cmd_chat_ls},
            {"create", &App::cmd_chat_create},
            {"info", &App::cmd_chat_info},
            {"set-title", &App::cmd_chat_set_title},
            {"set-desc", &App::cmd_chat_set_desc},
            {"set-username", &App::cmd_chat_set_username},
            {"set-photo", &App::cmd_chat_set_photo},
            {"get-photo", &App::cmd_chat_get_photo},
            {"rm-photo", &App::cmd_chat_rm_photo},
            {"pin", &App::cmd_chat_pin},
            {"unpin", &App::cmd_chat_unpin},
            {"delete", &App::cmd_chat_delete},
            {"leave", &App::cmd_chat_leave},
            {"archive", &App::cmd_chat_archive},
            {"unarchive", &App::cmd_chat_unarchive},
            {"mute", &App::cmd_chat_mute},
            {"unmute", &App::cmd_chat_unmute},
            {"unread", &App::cmd_chat_unread},
        },
    };
    return dispatch_subcommand_table(*this, "chat", sub_args, kChatRoutes);
  }
  if (cmd == "msg") {
    if (!sub_args.empty() && sub_args[0] == "tail") {
      std::vector<std::string> tail_args(sub_args.begin() + 1, sub_args.end());
      if (is_help_requested(tail_args)) {
        print_subcommand_help("msg", "tail");
        return 0;
      }
      return cmd_watch(tail_args);
    }
    static constexpr std::array<SubcmdRoute, 16> kMsgRoutes = {
        {
            {"ls", &App::cmd_msg_ls},
            {"export", &App::cmd_msg_export},
            {"search", &App::cmd_msg_search},
            {"send", &App::cmd_msg_send},
            {"forward", &App::cmd_msg_forward},
            {"info", &App::cmd_msg_info},
            {"edit", &App::cmd_msg_edit},
            {"delete", &App::cmd_msg_delete},
            {"pin", &App::cmd_msg_pin},
            {"unpin", &App::cmd_msg_unpin},
            {"react", &App::cmd_msg_react},
            {"reactions", &App::cmd_msg_reactions},
            {"scheduled", &App::cmd_msg_scheduled},
            {"read", &App::cmd_msg_read},
            {"draft", &App::cmd_msg_draft},
            {"link", &App::cmd_msg_link},
        },
    };
    return dispatch_subcommand_table(*this, "msg", sub_args, kMsgRoutes);
  }
  if (cmd == "topic") {
    if (!sub_args.empty()) {
      const std::string &sub = sub_args[0];
      std::vector<std::string> sub_opts(sub_args.begin() + 1, sub_args.end());
      if (sub == "close" || sub == "reopen") {
        return cmd_topic_toggle_close(sub_opts, sub == "close");
      }
      if (sub == "pin" || sub == "unpin") {
        return cmd_topic_toggle_pin(sub_opts, sub == "pin");
      }
    }
    static constexpr std::array<SubcmdRoute, 6> kTopicRoutes = {
        {
            {"ls", &App::cmd_topic_ls},
            {"create", &App::cmd_topic_create},
            {"info", &App::cmd_topic_info},
            {"edit", &App::cmd_topic_edit},
            {"delete", &App::cmd_topic_delete},
            {"link", &App::cmd_topic_link},
        },
    };
    return dispatch_subcommand_table(*this, "topic", sub_args, kTopicRoutes);
  }
  if (cmd == "file") {
    static constexpr std::array<SubcmdRoute, 4> kFileRoutes = {
        {
            {"get", &App::cmd_file_get},
            {"download-all", &App::cmd_file_get},
            {"info", &App::cmd_file_info},
            {"upload", &App::cmd_file_upload},
        },
    };
    return dispatch_subcommand_table(*this, "file", sub_args, kFileRoutes);
  }

  print_usage(options_.format, options_.pretty);
  return fail(ExitCode::Usage, "Unknown command: " + cmd);
}

std::expected<int, std::string> App::run(const std::vector<std::string> &args) {
  if (options_.version) {
    print_version();
    return 0;
  }
  if (args.empty()) {
    print_usage(options_.format, options_.pretty);
    return 0;
  }
  if (wants_all_help(args)) {
    if (options_.format == fmt::OutputFormat::Json ||
        options_.format == fmt::OutputFormat::JsonL) {
      std::cout << CommandRegistry::get_instance().render_all_help_json(
          options_.pretty);
    } else {
      std::cout << CommandRegistry::get_instance().render_all_help();
    }
    return 0;
  }

  const std::string &cmd = args[0];
  if (cmd == "-h" || cmd == "--help" || cmd == "help") {
    print_usage(options_.format, options_.pretty);
    return 0;
  }
  if (cmd == "-V" || cmd == "--version" || cmd == "version") {
    print_version();
    return 0;
  }

  std::vector<std::string> sub_args(args.begin() + 1, args.end());
  return dispatch_command(cmd, sub_args);
}

std::expected<int, std::string>
App::cmd_doctor(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_doctor_help(options_.format);
    return 0;
  }
  if (!args.empty()) {
    return fail(ExitCode::Usage, "Unknown option for doctor: " + args[0]);
  }

  std::error_code ec;
  const std::filesystem::path db_dir = effective_db_dir();
  const bool config_exists =
      std::filesystem::exists(config_.config_path, ec) && !ec;
  bool config_perms_ok = !config_exists;
  if (config_exists) {
    const auto status = std::filesystem::status(config_.config_path, ec);
    if (!ec) {
      const auto p = status.permissions();
      config_perms_ok = (p & (std::filesystem::perms::group_all |
                              std::filesystem::perms::others_all)) ==
                        std::filesystem::perms::none;
    }
  }

  ec.clear();
  const bool db_dir_exists = std::filesystem::exists(db_dir, ec) && !ec;
  ec.clear();
  const bool session_exists =
      std::filesystem::exists(db_dir / "td.binlog", ec) && !ec;
  const bool credentials_ok = config_.api_id > 0 && !config_.api_hash.empty();
  const std::string tdlib_version = query_tdlib_option("version");
  const std::string tdlib_commit = query_tdlib_option("commit_hash");

  const bool healthy = credentials_ok && db_dir_exists &&
                       !tdlib_version.empty() && config_perms_ok;

  fmt::MutationResult res;
  res.status = healthy ? "healthy" : "issues_detected";
  res.action = "doctor";
  res.message = healthy ? "All diagnostic checks passed"
                        : "One or more diagnostic checks need attention";
  res.details = {
      {"profile", config_.profile, false},
      {"config_path", config_.config_path.string(), false},
      {"config_exists", config_exists ? "true" : "false", true},
      {"config_perms_ok", config_perms_ok ? "true" : "false", true},
      {"db_dir", db_dir.string(), false},
      {"db_dir_exists", db_dir_exists ? "true" : "false", true},
      {"session_present", session_exists ? "true" : "false", true},
      {"credentials_configured", credentials_ok ? "true" : "false", true},
      {
          "tdlib_version",
          tdlib_version.empty() ? "unknown" : tdlib_version,
          false,
      },
      {"tdlib_commit", tdlib_commit.empty() ? "unknown" : tdlib_commit, false},
      {"grm_version", std::string(VERSION), false},
  };

  fmt::Formatter::print_mutation_result(res,
                                        {
                                            .format = options_.format,
                                            .color_mode = options_.color_mode,
                                            .verbose = false,
                                            .pretty = options_.pretty,
                                            .fields = options_.fields,
                                        });
  return healthy ? 0 : 1;
}

// NOLINTBEGIN(bugprone-easily-swappable-parameters)
std::expected<JsonValue, std::string>
App::parse_formatted_text(const std::string &text, const std::string &mode) {
  // NOLINTEND(bugprone-easily-swappable-parameters)
  const std::string plain_payload = build_plain_formatted_text(text);
  const std::string lower_mode = grm::str::to_lower_ascii(grm::trim(mode));
  if (text.empty() || lower_mode == "plain") {
    return JsonValue::parse(plain_payload);
  }

  if (lower_mode == "html" || lower_mode == "markdownv2" ||
      lower_mode == "markdown_v2") {
    const bool is_html = (lower_mode == "html");
    const std::string_view label = is_html ? "HTML" : "MarkdownV2";
    if (!client_) {
      return std::unexpected(std::format(
          "TDLib client is not initialized; cannot parse {} entities", label));
    }
    const std::string_view parse_mode_json =
        is_html ? R"({"@type": "textParseModeHTML"})"
                : R"({"@type": "textParseModeMarkdown", "version": 2})";
    auto res = client_->send_request(
        "parseTextEntities",
        build_parse_entities_payload(text, parse_mode_json), 5.0);
    if (!res) {
      return std::unexpected(
          std::format("Failed to parse {} entities: {}", label, res.error()));
    }
    return *res;
  }

  if (!client_) {
    return JsonValue::parse(plain_payload);
  }

  // Default: Human-friendly Markdown (v3) matching Telegram Desktop/Mobile
  // clients. Tolerates unescaped punctuation and parses **bold**, __italic__,
  // ~~strike~~, ||spoiler||, `code`, and URLs.
  const std::string payload = payloads::build_parse_markdown_payload(text);
  auto res = client_->send_request("parseMarkdown", payload, 5.0);
  if (!res) {
    grm::log::debug("parseMarkdown failed: " + res.error() +
                    ", falling back to plain formattedText");
    return JsonValue::parse(plain_payload);
  }

  return *res;
}

AdminRuntime App::make_admin_runtime() {
  return AdminRuntime{
      .client = client_.get(),
      .config = &config_,
      .options = &options_,
      .ensure_authenticated = [this] -> std::expected<TdClient *, AdminError> {
        if (auto auth = this->ensure_authenticated(); !auth) {
          const ExitCode code = (last_exit_code_ != ExitCode::Ok)
                                    ? last_exit_code_
                                    : classify_error(auth.error());
          return std::unexpected(
              AdminError{.code = code, .message = auth.error()});
        }
        return client_.get();
      },
      .ensure_chat_loaded =
          [this](int64_t chat_id) { this->ensure_chat_loaded(chat_id); },
      .print_help =
          [this](std::string_view cmd, std::string_view subcmd) {
            if (subcmd.empty()) {
              print_command_help(std::string(cmd));
            } else {
              print_subcommand_help(std::string(cmd), std::string(subcmd));
            }
          },
      .read_password = [](std::string_view prompt)
          -> std::expected<std::string, AdminError> {
        auto pw = App::read_secure_password(prompt);
        if (!pw) {
          return std::unexpected(
              AdminError{.code = ExitCode::Auth, .message = pw.error()});
        }
        return *pw;
      },
      .resolve_sender_info = [this](const JsonValue &msg) -> SenderInfo {
        return this->resolve_sender_info(msg);
      },
      .lookup_community = [this](int64_t cid) -> std::optional<JsonValue> {
        return this->lookup_cached_community(cid);
      },
  };
}

std::optional<JsonValue>
App::lookup_cached_community(int64_t community_id) const {
  std::string raw;
  {
    std::scoped_lock lock(community_cache_mutex_);
    auto it = community_cache_.find(community_id);
    if (it == community_cache_.end()) {
      return std::nullopt;
    }
    raw = it->second;
  }
  auto parsed = JsonValue::parse(raw);
  if (!parsed) {
    return std::nullopt;
  }
  return std::move(*parsed);
}

WatchCallbacks App::make_watch_callbacks() {
  return WatchCallbacks{
      .on_output = [](std::string_view chunk) -> bool {
        std::cout << chunk << std::flush;
        return static_cast<bool>(std::cout);
      },
      .on_error = [](std::string_view msg) -> bool {
        std::cerr << msg << std::flush;
        return static_cast<bool>(std::cerr);
      },
      .poll_cancelled = {},
  };
}

int App::execute_daemon_rpc(const DaemonRequest &req, std::ostream &err) {
  const CliOptions saved_opts = options_;
  const ExitCode saved_exit = last_exit_code_;

  options_ = cli_options_from_daemon_request(req, true);
  options_.profile = saved_opts.profile;
  options_.custom_config_path = saved_opts.custom_config_path;
  options_.use_test_dc = saved_opts.use_test_dc;
  last_exit_code_ = ExitCode::Ok;

  // Route thread-local logs & RPC verbosity to `err` without mutating global
  // LoggerState::verbosity or std::cerr.rdbuf() used by background TdClient.
  log::ScopedThreadLogSink rpc_log_guard(
      [&err](std::string_view line) { err << line << std::flush; },
      options_.verbosity);

  int exit_code = 0;
  if (is_daemon_disallowed_rpc(req.argv)) {
    const std::string msg =
        "Command '" + req.argv[0] + "' must execute locally outside the daemon";
    emit_error(ExitCode::Usage, msg, options_, err);
    exit_code = static_cast<int>(ExitCode::Usage);
  } else {
    auto res = run(req.argv);
    if (!res) {
      const ExitCode code = (last_exit_code_ != ExitCode::Ok)
                                ? last_exit_code_
                                : classify_error(res.error());
      emit_error(code, res.error(), options_, err);
      exit_code = static_cast<int>(code);
    } else {
      exit_code = *res;
    }
  }

  options_ = saved_opts;
  last_exit_code_ = saved_exit;
  return exit_code;
}

DaemonCallbacks App::make_daemon_callbacks() {
  return DaemonCallbacks{
      .start_tdlib = [this] { return ensure_authenticated(); },
      .stop_tdlib =
          [this] {
            if (client_) {
              client_->stop();
              client_.reset();
            }
          },
      .handle_rpc = [this](const DaemonRequest &req, std::ostream & /*out*/,
                           std::ostream &err) -> int {
        return execute_daemon_rpc(req, err);
      },
      .handle_watch =
          [this](const DaemonRequest &req,
                 const std::function<bool(std::string_view)> &emit_out,
                 const std::function<bool(std::string_view)> &emit_err,
                 const std::function<bool()> &is_cancelled) -> int {
        return run_daemon_watch_session(client_.get(), req, emit_out, emit_err,
                                        is_cancelled);
      },
      .executable_path = {},
  };
}

std::expected<int, std::string>
App::cmd_daemon(const std::vector<std::string> &args) {
  if (args.empty()) {
    print_command_help("daemon");
    return 0;
  }
  if (args[0] == "-h" || args[0] == "--help" || args[0] == "--help=all") {
    print_command_help("daemon");
    return 0;
  }
  if (args.size() >= 2) {
    const std::vector<std::string> tail(args.begin() + 1, args.end());
    if (is_help_requested(tail)) {
      if (args[0] == "run" || args[0] == "start" || args[0] == "stop" ||
          args[0] == "status" || args[0] == "systemd") {
        print_subcommand_help("daemon", args[0]);
      } else {
        print_command_help("daemon");
      }
      return 0;
    }
  }

  ExitCode exit_code = ExitCode::Ok;
  auto res = run_daemon_command(config_, options_, args,
                                make_daemon_callbacks(), exit_code);
  if (!res) {
    return fail(exit_code, res.error());
  }
  return *res;
}

std::expected<int, std::string>
App::cmd_watch(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_command_help("watch");
    return 0;
  }

  WatchOptions parsed_opts;
  std::string parse_err;
  if (!parse_watch_args(args, parsed_opts, parse_err)) {
    return fail(ExitCode::Usage, parse_err);
  }

  if (auto auth = ensure_authenticated(); !auth) {
    return std::unexpected(auth.error());
  }

  ExitCode exit_code = ExitCode::Ok;
  auto res = run_watch_command(*client_, options_, args, make_watch_callbacks(),
                               exit_code);
  if (!res) {
    return fail(exit_code, res.error());
  }
  return *res;
}

std::expected<int, std::string>
App::cmd_member(const std::vector<std::string> &args) {
  AdminRuntime rt = make_admin_runtime();
  auto res = grm::cmd_member(rt, args);
  if (!res) {
    return fail(res.error().code, res.error().message);
  }
  return *res;
}

std::expected<int, std::string>
App::cmd_invite(const std::vector<std::string> &args) {
  AdminRuntime rt = make_admin_runtime();
  auto res = grm::cmd_invite(rt, args);
  if (!res) {
    return fail(res.error().code, res.error().message);
  }
  return *res;
}

std::expected<int, std::string>
App::cmd_user(const std::vector<std::string> &args) {
  AdminRuntime rt = make_admin_runtime();
  auto res = grm::cmd_user(rt, args);
  if (!res) {
    return fail(res.error().code, res.error().message);
  }
  return *res;
}

std::expected<int, std::string>
App::cmd_community(const std::vector<std::string> &args) {
  AdminRuntime rt = make_admin_runtime();
  auto res = grm::cmd_community(rt, args);
  if (!res) {
    return fail(res.error().code, res.error().message);
  }
  return *res;
}

std::expected<int, std::string>
App::cmd_session(const std::vector<std::string> &args) {
  AdminRuntime rt = make_admin_runtime();
  auto res = grm::cmd_session(rt, args);
  if (!res) {
    return fail(res.error().code, res.error().message);
  }
  return *res;
}

} // namespace grm
