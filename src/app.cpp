#include "grm/app.hpp"
#include "grm/command_registry.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/payloads.hpp"
#include "grm/version.hpp"
#include <algorithm>
#include <chrono>
#include <format>
#include <iostream>
#include <system_error>
#include <td/telegram/td_json_client.h>
#include <thread>
#include <unordered_set>

namespace grm {

namespace {

[[nodiscard]] std::string query_tdlib_option(std::string_view option_name) {
  const std::string req =
      std::format(R"({{"@type": "getOption", "name": "{}"}})",
                  escape_json_string(option_name));
  const char *raw = td_execute(req.c_str());
  if (raw == nullptr) {
    return {};
  }
  const std::string copy(raw);
  auto parsed = JsonValue::parse(copy);
  if (!parsed) {
    return {};
  }
  return parsed->get_string("value").value_or("");
}

} // namespace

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
    if (auto type = update.get_type()) {
      if (*type == "updateAuthorizationState") {
        if (auto state = update.get_object("authorization_state")) {
          if (auto sttype = state->get_type()) {
            grm::log::debug("[Auth State]: " + *sttype);
            if (*sttype == "authorizationStateWaitCode") {
              if (auto code_info = state->get_object("code_info")) {
                if (auto code_type_obj = code_info->get_object("type")) {
                  if (auto code_type = code_type_obj->get_type()) {
                    if (*code_type == "authenticationCodeTypeTelegramMessage") {
                      grm::log::auth("Code sent as an in-app message to your "
                                     "active Telegram client (Chat: Telegram "
                                     "Service Notifications).");
                    } else if (*code_type == "authenticationCodeTypeSms") {
                      grm::log::auth("Code sent via SMS to your phone number.");
                    } else if (*code_type == "authenticationCodeTypeCall") {
                      grm::log::auth("Code will be delivered via an automated "
                                     "phone call.");
                    } else {
                      grm::log::auth("Code delivery method: " + *code_type);
                    }
                  }
                }
              }
            } else if (*sttype ==
                       "authorizationStateWaitOtherDeviceConfirmation") {
              if (auto link = state->get_string("link")) {
                set_qr_link(*link);
              }
            }
            update_auth_state(*sttype, *sttype == "authorizationStateClosed");

            if (*sttype == "authorizationStateWaitTdlibParameters") {
              send_tdlib_parameters();
            }
          }
        }
      }
    }
  });

  if (auto res = client_->start(); !res) {
    return std::unexpected(res.error());
  }

  // Trigger initial TDLib authorization state update
  client_->send_async("getAuthorizationState", "{}");

  return {};
}

void App::send_tdlib_parameters() {
  if (!client_) {
    return;
  }

  const auto db_path = effective_db_dir();
  if (options_.use_test_dc) {
    grm::log::info("Connecting to Telegram Test Data Center (Test DC)...");
  }

  const std::string params = std::format(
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
      options_.use_test_dc ? "true" : "false",
      escape_json_string(db_path.string()),
      escape_json_string(db_path.string()), config_.api_id,
      escape_json_string(config_.api_hash), VERSION);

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

  // Block and wait up to 10 seconds for TDLib session database to load and
  // reach a settled state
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

  const std::string current_state = get_auth_state();

  if (current_state == "authorizationStateReady") {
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
  const std::string chat_req = std::format(R"({{"chat_id": {}}})", chat_id);
  auto chat_res = client_->send_request("getChat", chat_req, 3.0);
  if (!chat_res) {
    if (chat_id < -1000000000000LL) {
      int64_t supergroup_id = -chat_id - 1000000000000LL;
      const std::string sg_req = std::format(
          R"({{"supergroup_id": {}, "force": false}})", supergroup_id);
      chat_res = client_->send_request("createSupergroupChat", sg_req, 3.0);
    } else if (chat_id < 0) {
      int64_t group_id = -chat_id;
      const std::string bg_req =
          std::format(R"({{"basic_group_id": {}, "force": false}})", group_id);
      chat_res = client_->send_request("createBasicGroupChat", bg_req, 3.0);
    } else if (chat_id > 0) {
      const std::string pvt_req =
          std::format(R"({{"user_id": {}, "force": false}})", chat_id);
      chat_res = client_->send_request("createPrivateChat", pvt_req, 3.0);
    }

    if (!chat_res) {
      auto load_res =
          client_->send_request("loadChats", R"({"limit": 100})", 5.0);
      if (!load_res) {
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

  struct SendResult {
    std::mutex mutex;
    std::condition_variable cv;
    bool finished = false;
    bool success = false;
    int64_t final_id = 0;
    int64_t pending_id = 0;
    std::string error;
    std::unordered_map<int64_t, int64_t> succeeded_ids;
    std::unordered_map<int64_t, std::string> failed_ids;
  };

  auto state = std::make_shared<SendResult>();

  auto update_guard = client_->subscribe_update([state](const JsonValue &val) {
    auto type = val.get_type().value_or("");
    if (type == "updateMessageSendSucceeded") {
      int64_t old_id = val.get_int("old_message_id").value_or(0);
      int64_t new_id = 0;
      if (auto msg_obj = val.get_object("message")) {
        new_id = msg_obj->get_int("id").value_or(0);
      }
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
      int64_t old_id = val.get_int("old_message_id").value_or(0);
      int64_t new_id = 0;
      std::string err_msg = "Send failed";
      int64_t code = 0;
      if (auto err_obj = val.get_object("error")) {
        err_msg = err_obj->get_string("message").value_or("Send failed");
        code = err_obj->get_int("code").value_or(0);
      }
      if (auto msg_obj = val.get_object("message")) {
        new_id = msg_obj->get_int("id").value_or(0);
      }
      std::string err_formatted =
          std::format("TDLib Error [{}]: {}", code, err_msg);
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
  });

  auto res = client_->send_request("sendMessage", payload, timeout_seconds);
  if (!res) {
    return std::unexpected(res.error());
  }

  int64_t returned_id = res->get_int("id").value_or(0);
  auto sending_state = res->get_object("sending_state");

  if (!sending_state || returned_id == 0) {
    return returned_id;
  }

  {
    std::scoped_lock lock(state->mutex);
    state->pending_id = returned_id;
    if (auto it = state->succeeded_ids.find(returned_id);
        it != state->succeeded_ids.end()) {
      state->finished = true;
      state->success = true;
      state->final_id = it->second;
    } else if (auto fail_it = state->failed_ids.find(returned_id);
               fail_it != state->failed_ids.end()) {
      state->finished = true;
      state->success = false;
      state->error = fail_it->second;
    }
    if (state->finished) {
      if (state->success) {
        return state->final_id;
      }
      return std::unexpected(state->error);
    }
  }

  std::unique_lock<std::mutex> lock(state->mutex);
  bool signaled =
      state->cv.wait_for(lock, std::chrono::duration<double>(timeout_seconds),
                         [&] { return state->finished; });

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

  struct ForwardResult {
    std::mutex mutex;
    std::condition_variable cv;
    bool finished = false;
    bool success = true;
    std::string error;
    std::unordered_map<int64_t, int64_t> succeeded_ids;
    std::unordered_map<int64_t, std::string> failed_ids;
    std::unordered_set<int64_t> pending_ids;
  };

  auto state = std::make_shared<ForwardResult>();

  auto update_guard = client_->subscribe_update([state](const JsonValue &val) {
    auto type = val.get_type().value_or("");
    if (type == "updateMessageSendSucceeded") {
      int64_t old_id = val.get_int("old_message_id").value_or(0);
      int64_t new_id = 0;
      if (auto msg_obj = val.get_object("message")) {
        new_id = msg_obj->get_int("id").value_or(0);
      }
      std::scoped_lock lock(state->mutex);
      if (old_id != 0) {
        state->succeeded_ids[old_id] = (new_id != 0) ? new_id : old_id;
      }
      if (new_id != 0) {
        state->succeeded_ids[new_id] = new_id;
      }
      if (!state->pending_ids.empty()) {
        bool all_done = true;
        for (int64_t pid : state->pending_ids) {
          if (!state->succeeded_ids.contains(pid) &&
              !state->failed_ids.contains(pid)) {
            all_done = false;
            break;
          }
        }
        if (all_done) {
          state->finished = true;
          state->cv.notify_one();
        }
      }
    } else if (type == "updateMessageSendFailed") {
      int64_t old_id = val.get_int("old_message_id").value_or(0);
      int64_t new_id = 0;
      std::string err_msg = "Send failed";
      int64_t code = 0;
      if (auto err_obj = val.get_object("error")) {
        err_msg = err_obj->get_string("message").value_or("Send failed");
        code = err_obj->get_int("code").value_or(0);
      }
      if (auto msg_obj = val.get_object("message")) {
        new_id = msg_obj->get_int("id").value_or(0);
      }
      std::string err_formatted =
          std::format("TDLib Error [{}]: {}", code, err_msg);
      std::scoped_lock lock(state->mutex);
      if (old_id != 0) {
        state->failed_ids[old_id] = err_formatted;
      }
      if (new_id != 0) {
        state->failed_ids[new_id] = err_formatted;
      }
      if (!state->pending_ids.empty()) {
        if ((old_id != 0 && state->pending_ids.contains(old_id)) ||
            (new_id != 0 && state->pending_ids.contains(new_id))) {
          state->success = false;
          state->error = err_formatted;
        }
        bool all_done = true;
        for (int64_t pid : state->pending_ids) {
          if (!state->succeeded_ids.contains(pid) &&
              !state->failed_ids.contains(pid)) {
            all_done = false;
            break;
          }
        }
        if (all_done) {
          state->finished = true;
          state->cv.notify_one();
        }
      }
    }
  });

  const std::string payload = payloads::build_forward_messages_payload(
      to_chat_id, from_chat_id, message_ids, topic_id, send_copy,
      remove_caption);

  auto res = client_->send_request("forwardMessages", payload, timeout_seconds);
  if (!res) {
    return std::unexpected(res.error());
  }

  auto msg_array = res->get_array("messages");
  if (msg_array.empty()) {
    return std::unexpected(
        "No messages could be forwarded (chat or messages may be restricted)");
  }

  std::vector<int64_t> returned_ids;
  std::vector<int64_t> pending_to_wait;
  for (const auto &msg_elem : msg_array) {
    int64_t mid = msg_elem.get_int("id").value_or(0);
    if (mid != 0) {
      returned_ids.push_back(mid);
      if (msg_elem.get_object("sending_state")) {
        pending_to_wait.push_back(mid);
      }
    }
  }

  if (returned_ids.empty()) {
    return std::unexpected(
        "No messages could be forwarded (chat or messages may be restricted)");
  }

  if (pending_to_wait.empty()) {
    return returned_ids;
  }

  {
    std::scoped_lock lock(state->mutex);
    for (int64_t pid : pending_to_wait) {
      state->pending_ids.insert(pid);
    }
    bool all_done = true;
    for (int64_t pid : state->pending_ids) {
      if (auto fail_it = state->failed_ids.find(pid);
          fail_it != state->failed_ids.end()) {
        state->success = false;
        state->error = fail_it->second;
      } else if (!state->succeeded_ids.contains(pid)) {
        all_done = false;
      }
    }
    if (all_done) {
      state->finished = true;
    }
    if (state->finished) {
      if (!state->success) {
        return std::unexpected(state->error);
      }
      std::vector<int64_t> final_ids;
      final_ids.reserve(returned_ids.size());
      for (int64_t mid : returned_ids) {
        if (auto it = state->succeeded_ids.find(mid);
            it != state->succeeded_ids.end()) {
          final_ids.push_back(it->second);
        } else {
          final_ids.push_back(mid);
        }
      }
      return final_ids;
    }
  }

  std::unique_lock<std::mutex> lock(state->mutex);
  bool signaled =
      state->cv.wait_for(lock, std::chrono::duration<double>(timeout_seconds),
                         [&] { return state->finished; });

  if (!signaled) {
    grm::log::warn("Timeout waiting for forward completion, proceeding with "
                   "returned IDs");
    return returned_ids;
  }

  if (!state->success) {
    return std::unexpected(state->error);
  }

  std::vector<int64_t> final_ids;
  final_ids.reserve(returned_ids.size());
  for (int64_t mid : returned_ids) {
    if (auto it = state->succeeded_ids.find(mid);
        it != state->succeeded_ids.end()) {
      final_ids.push_back(it->second);
    } else {
      final_ids.push_back(mid);
    }
  }
  return final_ids;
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

  if (std::ranges::any_of(args,
                          [](const std::string &arg) {
                            return arg == "--help=all" || arg == "-H";
                          }) ||
      (args.size() >= 2 && (args[0] == "--help" || args[0] == "help") &&
       args[1] == "all")) {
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

  if (cmd == "login") {
    if (is_help_requested(sub_args)) {
      print_command_help("login");
      return 0;
    }
    for (size_t i = 0; i < sub_args.size(); ++i) {
      const std::string_view arg(sub_args[i]);
      if (arg == "-p" || arg == "--phone") {
        if (i + 1 >= sub_args.size()) {
          print_command_help("login");
          return std::unexpected("Missing value for " + std::string(arg));
        }
        options_.phone = sub_args[++i];
      } else if (arg.starts_with("--phone=")) {
        const std::string_view val = arg.substr(8);
        if (val.empty()) {
          print_command_help("login");
          return std::unexpected("Missing value for --phone=");
        }
        options_.phone = std::string(val);
      } else if (arg == "-k" || arg == "--code") {
        if (i + 1 >= sub_args.size()) {
          print_command_help("login");
          return std::unexpected("Missing value for " + std::string(arg));
        }
        options_.code = sub_args[++i];
      } else if (arg.starts_with("--code=")) {
        const std::string_view val = arg.substr(7);
        if (val.empty()) {
          print_command_help("login");
          return std::unexpected("Missing value for --code=");
        }
        options_.code = std::string(val);
      } else if (arg == "-q" || arg == "--qr") {
        options_.qr = true;
      } else if (arg == "--password-file") {
        if (i + 1 >= sub_args.size()) {
          print_command_help("login");
          return fail(ExitCode::Usage, "Missing value for --password-file");
        }
        options_.password_file = sub_args[++i];
      } else if (arg.starts_with("--password-file=")) {
        const std::string_view val = arg.substr(16);
        if (val.empty()) {
          print_command_help("login");
          return fail(ExitCode::Usage, "Missing value for --password-file=");
        }
        options_.password_file = std::string(val);
      } else if (arg == "--password-stdin") {
        options_.password_stdin = true;
      } else {
        print_command_help("login");
        return fail(ExitCode::Usage,
                    "Unknown login option: " + std::string(arg));
      }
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

  if (cmd == "auth") {
    return cmd_auth(sub_args);
  }

  if (cmd == "config") {
    return cmd_config(sub_args);
  }

  if (cmd == "doctor") {
    return cmd_doctor(sub_args);
  }

  if (cmd == "chat") {
    if (sub_args.empty() || sub_args[0] == "-h" || sub_args[0] == "--help") {
      print_command_help("chat");
      return 0;
    }
    const std::string &sub = sub_args[0];
    std::vector<std::string> sub_opts(sub_args.begin() + 1, sub_args.end());
    if (sub == "ls") {
      return cmd_chat_ls(sub_opts);
    }
    if (sub == "create") {
      return cmd_chat_create(sub_opts);
    }
    if (sub == "info") {
      return cmd_chat_info(sub_opts);
    }
    if (sub == "set-title") {
      return cmd_chat_set_title(sub_opts);
    }
    if (sub == "set-desc") {
      return cmd_chat_set_desc(sub_opts);
    }
    if (sub == "pin") {
      return cmd_chat_pin(sub_opts);
    }
    if (sub == "unpin") {
      return cmd_chat_unpin(sub_opts);
    }
    if (sub == "delete") {
      return cmd_chat_delete(sub_opts);
    }
    if (sub == "leave") {
      return cmd_chat_leave(sub_opts);
    }
    if (sub == "archive") {
      return cmd_chat_archive(sub_opts);
    }
    if (sub == "unarchive") {
      return cmd_chat_unarchive(sub_opts);
    }
    if (sub == "mute") {
      return cmd_chat_mute(sub_opts);
    }
    if (sub == "unmute") {
      return cmd_chat_unmute(sub_opts);
    }
    if (sub == "unread") {
      return cmd_chat_unread(sub_opts);
    }

    print_command_help("chat");
    return fail(ExitCode::Usage, "Unknown chat subcommand: " + sub);
  }

  if (cmd == "msg") {
    if (sub_args.empty() || sub_args[0] == "-h" || sub_args[0] == "--help") {
      print_command_help("msg");
      return 0;
    }
    const std::string &sub = sub_args[0];
    std::vector<std::string> sub_opts(sub_args.begin() + 1, sub_args.end());
    if (sub == "ls") {
      return cmd_msg_ls(sub_opts);
    }
    if (sub == "export") {
      return cmd_msg_export(sub_opts);
    }
    if (sub == "search") {
      return cmd_msg_search(sub_opts);
    }
    if (sub == "send") {
      return cmd_msg_send(sub_opts);
    }
    if (sub == "forward") {
      return cmd_msg_forward(sub_opts);
    }
    if (sub == "info") {
      return cmd_msg_info(sub_opts);
    }
    if (sub == "edit") {
      return cmd_msg_edit(sub_opts);
    }
    if (sub == "delete") {
      return cmd_msg_delete(sub_opts);
    }
    if (sub == "pin") {
      return cmd_msg_pin(sub_opts);
    }
    if (sub == "unpin") {
      return cmd_msg_unpin(sub_opts);
    }
    if (sub == "react") {
      return cmd_msg_react(sub_opts);
    }
    if (sub == "reactions") {
      return cmd_msg_reactions(sub_opts);
    }
    if (sub == "scheduled") {
      return cmd_msg_scheduled(sub_opts);
    }
    if (sub == "read") {
      return cmd_msg_read(sub_opts);
    }
    if (sub == "draft") {
      return cmd_msg_draft(sub_opts);
    }
    if (sub == "link") {
      return cmd_msg_link(sub_opts);
    }

    print_command_help("msg");
    return fail(ExitCode::Usage, "Unknown msg subcommand: " + sub);
  }

  if (cmd == "topic") {
    if (sub_args.empty() || sub_args[0] == "-h" || sub_args[0] == "--help") {
      print_command_help("topic");
      return 0;
    }
    const std::string &sub = sub_args[0];
    std::vector<std::string> sub_opts(sub_args.begin() + 1, sub_args.end());
    if (sub == "ls") {
      return cmd_topic_ls(sub_opts);
    }
    if (sub == "create") {
      return cmd_topic_create(sub_opts);
    }
    if (sub == "info") {
      return cmd_topic_info(sub_opts);
    }
    if (sub == "edit") {
      return cmd_topic_edit(sub_opts);
    }
    if (sub == "close") {
      return cmd_topic_toggle_close(sub_opts, true);
    }
    if (sub == "reopen") {
      return cmd_topic_toggle_close(sub_opts, false);
    }
    if (sub == "pin") {
      return cmd_topic_toggle_pin(sub_opts, true);
    }
    if (sub == "unpin") {
      return cmd_topic_toggle_pin(sub_opts, false);
    }
    if (sub == "delete") {
      return cmd_topic_delete(sub_opts);
    }
    if (sub == "link") {
      return cmd_topic_link(sub_opts);
    }

    print_command_help("topic");
    return fail(ExitCode::Usage, "Unknown topic subcommand: " + sub);
  }

  if (cmd == "file") {
    if (sub_args.empty() || sub_args[0] == "-h" || sub_args[0] == "--help") {
      print_command_help("file");
      return 0;
    }
    const std::string &sub = sub_args[0];
    std::vector<std::string> sub_opts(sub_args.begin() + 1, sub_args.end());
    if (sub == "get" || sub == "download-all") {
      return cmd_file_get(sub_opts);
    }
    if (sub == "info") {
      return cmd_file_info(sub_opts);
    }
    if (sub == "upload") {
      return cmd_file_upload(sub_opts);
    }

    print_command_help("file");
    return fail(ExitCode::Usage, "Unknown file subcommand: " + sub);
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

  if (cmd == "search") {
    return cmd_search(sub_args);
  }

  if (cmd == "story") {
    return cmd_story(sub_args);
  }

  if (cmd == "status") {
    if (!sub_args.empty() && sub_args[0] == "current") {
      std::vector<std::string> sub_opts(sub_args.begin() + 1, sub_args.end());
      return cmd_status_current(sub_opts);
    }
    return cmd_status(sub_args);
  }

  if (cmd == "completion") {
    return cmd_completion(sub_args);
  }

  print_usage(options_.format, options_.pretty);
  return fail(ExitCode::Usage, "Unknown command: " + cmd);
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

  const bool db_dir_exists = std::filesystem::exists(db_dir, ec) && !ec;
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
  const std::string plain_payload = std::format(
      R"({{
        "@type": "formattedText",
        "text": "{}",
        "entities": []
      }})",
      escape_json_string(text));

  if (text.empty() || !client_) {
    return JsonValue::parse(plain_payload);
  }

  if (mode == "html" || mode == "HTML") {
    const std::string payload = std::format(
        R"({{
          "@type": "parseTextEntities",
          "text": "{}",
          "parse_mode": {{
            "@type": "textParseModeHTML"
          }}
        }})",
        escape_json_string(text));

    auto res = client_->send_request("parseTextEntities", payload, 5.0);
    if (!res) {
      grm::log::debug("parseTextEntities HTML failed: " + res.error() +
                      ", falling back to plain formattedText");
      return JsonValue::parse(plain_payload);
    }
    return *res;
  }

  if (mode == "markdownv2" || mode == "markdown_v2" || mode == "MarkdownV2") {
    const std::string payload = std::format(
        R"({{
          "@type": "parseTextEntities",
          "text": "{}",
          "parse_mode": {{
            "@type": "textParseModeMarkdown",
            "version": 2
          }}
        }})",
        escape_json_string(text));

    auto res = client_->send_request("parseTextEntities", payload, 5.0);
    if (!res) {
      grm::log::debug("parseTextEntities markdownv2 failed: " + res.error() +
                      ", falling back to plain formattedText");
      return JsonValue::parse(plain_payload);
    }
    return *res;
  }

  // Default: Human-friendly Markdown (v3) matching Telegram Desktop/Mobile
  // clients. Tolerates unescaped punctuation and parses **bold**, __italic__,
  // ~~strike~~, ||spoiler||, `code`, and URLs.
  const std::string payload = std::format(
      R"({{
        "@type": "parseMarkdown",
        "text": {{
          "@type": "formattedText",
          "text": "{}",
          "entities": []
        }}
      }})",
      escape_json_string(text));

  auto res = client_->send_request("parseMarkdown", payload, 5.0);
  if (!res) {
    grm::log::debug("parseMarkdown failed: " + res.error() +
                    ", falling back to plain formattedText");
    return JsonValue::parse(plain_payload);
  }

  return *res;
}

} // namespace grm
