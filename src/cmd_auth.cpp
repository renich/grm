#include "grm/app.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/logger.hpp"
#include "grm/string_utils.hpp"
#include <array>
#include <chrono>
#include <expected>
#include <fcntl.h>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <sstream>
#include <sys/wait.h>
#include <termios.h>
#include <thread>
#include <unistd.h>

namespace grm {

namespace {

struct TermiosGuard {
  termios oldt{};
  bool is_tty = false;

  TermiosGuard(const TermiosGuard &) = delete;
  TermiosGuard &operator=(const TermiosGuard &) = delete;
  TermiosGuard(TermiosGuard &&) = delete;
  TermiosGuard &operator=(TermiosGuard &&) = delete;

  TermiosGuard() {
    if (isatty(STDIN_FILENO) != 0 && tcgetattr(STDIN_FILENO, &oldt) == 0) {
      is_tty = true;
      termios newt = oldt;
      newt.c_lflag &= static_cast<tcflag_t>(~ECHO);
      tcsetattr(STDIN_FILENO, TCSANOW, &newt);
    }
  }
  ~TermiosGuard() {
    if (is_tty) {
      tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
    }
  }
};

std::string get_secure_qr_path(const Config &config) {
  const char *xdg_runtime = std::getenv("XDG_RUNTIME_DIR");
  if (xdg_runtime && *xdg_runtime) {
    std::filesystem::path runtime_dir(xdg_runtime);
    std::filesystem::path grm_dir = runtime_dir / "grm";
    std::error_code ec;
    std::filesystem::create_directories(grm_dir, ec);
    std::filesystem::permissions(grm_dir,
                                 std::filesystem::perms::owner_read |
                                     std::filesystem::perms::owner_write |
                                     std::filesystem::perms::owner_exec,
                                 std::filesystem::perm_options::replace, ec);
    return (grm_dir / "login-qr.html").string();
  }
  return (config.config_dir / "login-qr.html").string();
}

void launch_xdg_open(const std::string &path) {
  pid_t pid = ::fork();
  if (pid < 0) {
    return;
  }
  if (pid == 0) {
    pid_t grandchild = ::fork();
    if (grandchild < 0) {
      ::_exit(1);
    }
    if (grandchild == 0) {
      int devnull = ::open("/dev/null", O_RDWR);
      if (devnull >= 0) {
        ::dup2(devnull, STDIN_FILENO);
        ::dup2(devnull, STDOUT_FILENO);
        ::dup2(devnull, STDERR_FILENO);
        if (devnull > STDERR_FILENO) {
          ::close(devnull);
        }
      }
      std::string prog = "xdg-open";
      std::string arg_copy = path;
      std::array<char *, 3> argv = {prog.data(), arg_copy.data(), nullptr};
      ::execvp(prog.c_str(), argv.data());
      ::_exit(127);
    }
    ::_exit(0);
  }
  int status = 0;
  ::waitpid(pid, &status, 0);
}

std::expected<std::string, std::string>
read_password_from_file(const std::filesystem::path &path) {
  std::error_code ec;
  if (!std::filesystem::exists(path, ec) || ec) {
    return std::unexpected("Password file does not exist: " + path.string());
  }
  std::ifstream in(path);
  if (!in) {
    return std::unexpected("Failed to open password file: " + path.string());
  }
  std::string line;
  if (!std::getline(in, line)) {
    return std::unexpected("Password file is empty: " + path.string());
  }
  if (!line.empty() && line.back() == '\r') {
    line.pop_back();
  }
  if (line.empty()) {
    return std::unexpected("Password file contains an empty password");
  }
  return line;
}

std::expected<std::string, std::string> read_password_from_stdin() {
  std::string line;
  if (!std::getline(std::cin, line)) {
    return std::unexpected("Failed to read password from stdin (EOF).");
  }
  if (!line.empty() && line.back() == '\r') {
    line.pop_back();
  }
  if (line.empty()) {
    return std::unexpected("Empty password read from stdin.");
  }
  return line;
}

} // namespace

std::expected<std::string, std::string>
App::read_secure_password(std::string_view prompt) {
  std::cout << prompt;
  std::cout.flush();

  std::string password;
  bool got_password = false;
  {
    TermiosGuard guard;
    while (std::getline(std::cin, password)) {
      if (!password.empty() && password.back() == '\r') {
        password.pop_back();
      }
      if (!password.empty()) {
        got_password = true;
        break;
      }
    }
  }

  std::cout << '\n';
  if (!got_password) {
    return std::unexpected("Authentication aborted (end-of-file on input).");
  }
  return password;
}

std::expected<int, std::string> App::cmd_login() {
  if (config_.api_id == 0 || config_.api_hash.empty()) {
    return fail(
        ExitCode::Auth,
        "Missing Telegram API credentials. Please set 'api_id' and 'api_hash' "
        "in " +
            config_.config_path.string() + " (or pass via -c/--config).");
  }

  if (options_.dry_run) {
    const std::string method = options_.qr ? "qr" : "phone";
    fmt::MutationResult res;
    res.status = "dry_run";
    res.action = "auth.login";
    res.dry_run = true;
    res.message = "Would start Telegram " + method + " authentication flow";
    res.details = {
        {"profile", config_.profile, false},
        {"db_dir", effective_db_dir().string(), false},
        {"method", method, false},
        {"phone_configured", options_.phone.empty() ? "false" : "true", true},
    };
    fmt::Formatter::print_mutation_result(res, options_.format,
                                          options_.color_mode, std::cout,
                                          options_.pretty, options_.fields);
    return 0;
  }

  if (auto res = init_tdlib(); !res) {
    return std::unexpected(res.error());
  }

  grm::log::auth("Initializing authentication flow...");

  std::string last_state;
  std::string last_qr_link;
  bool qr_browser_opened = false;

  while (true) {
    const std::string state = get_auth_state();

    if (state == "authorizationStateReady") {
      grm::log::auth("Authenticated successfully as user.");
      return 0;
    }

    if (state == "authorizationStateClosed") {
      grm::log::info("Resetting closed session database...");
      if (client_) {
        client_->stop();
        client_.reset();
      }
      std::error_code ec;
      const auto target_db = effective_db_dir();
      std::filesystem::remove_all(target_db, ec);
      is_closed_ = false;
      qr_browser_opened = false;
      {
        std::unique_lock<std::mutex> lock(auth_mutex_);
        auth_state_.clear();
      }
      if (auto r = init_tdlib(); !r) {
        return std::unexpected(r.error());
      }
      last_state.clear();
      continue;
    }

    if (state == "authorizationStateWaitOtherDeviceConfirmation") {
      std::string link = get_qr_link();
      if (link.empty()) {
        if (auto res =
                client_->send_request("getAuthorizationState", "{}", 2.0)) {
          if (auto direct_link = res->get_string("link")) {
            link = *direct_link;
            set_qr_link(link);
          } else if (auto st = res->get_object("authorization_state")) {
            if (auto nested_link = st->get_string("link")) {
              link = *nested_link;
              set_qr_link(link);
            }
          }
        }
      }

      if (!link.empty() && link != last_qr_link) {
        last_qr_link = link;

        // Generate HTML page using official Telegram Web qr-code-styling
        // engine
        const std::string qr_path = get_secure_qr_path(config_);
        try {
          std::ofstream html_out(qr_path);
          if (html_out) {
            std::error_code ec;
            std::filesystem::permissions(
                qr_path,
                std::filesystem::perms::owner_read |
                    std::filesystem::perms::owner_write,
                std::filesystem::perm_options::replace, ec);
            html_out << R"(<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<meta http-equiv="refresh" content="28">
<title>grm Telegram Login</title>
<script type="text/javascript" src="https://unpkg.com/qr-code-styling@1.5.0/lib/qr-code-styling.js"></script>
<style>
body {
  margin: 0;
  padding: 0;
  display: flex;
  justify-content: center;
  align-items: center;
  min-height: 100vh;
  background-color: #0f141c;
  font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, Helvetica, Arial, sans-serif;
  color: #ffffff;
}
.card {
  background-color: #17212b;
  padding: 36px 48px;
  border-radius: 16px;
  text-align: center;
  box-shadow: 0 10px 30px rgba(0,0,0,0.5);
  max-width: 440px;
}
#qr-container {
  background: #ffffff;
  padding: 24px;
  border-radius: 16px;
  display: inline-block;
  margin: 20px 0;
}
h2 { margin: 0 0 8px; font-size: 22px; font-weight: 600; color: #ffffff; }
p { margin: 4px 0; color: #7f91a4; font-size: 14px; }
.steps { text-align: left; margin-top: 18px; font-size: 14px; line-height: 1.6; color: #c4c9cc; }
</style>
</head>
<body>
<div class="card">
  <h2>Log in to Telegram by QR Code</h2>
  <p>grm CLI Client</p>
  <div id="qr-container"></div>
  <div class="steps">
    1. Open <b>Telegram</b> on your phone<br>
    2. Go to <b>Settings &gt; Devices &gt; Link Desktop Device</b><br>
    3. Point your camera at this QR code
  </div>
</div>
<script>
if (typeof QRCodeStyling !== 'undefined') {
  const qrCode = new QRCodeStyling({
    width: 280,
    height: 280,
    type: "svg",
    data: ")" << escape_json_string(link)
                     << R"(",
    margin: 0,
    qrOptions: {
      typeNumber: 0,
      mode: "Byte",
      errorCorrectionLevel: "M"
    },
    dotsOptions: {
      color: "#000000",
      type: "rounded"
    },
    cornersSquareOptions: {
      color: "#000000",
      type: "extra-rounded"
    },
    cornersDotOptions: {
      color: "#000000",
      type: "dot"
    }
  });
  qrCode.append(document.getElementById("qr-container"));
}
</script>
</body>
</html>)";
            html_out.close();
          }
        } catch (const std::exception &e) {
          log::debug(std::format(
              "cmd_auth: failed to write temporary HTML preview: {}",
              e.what()));
        }

        std::cout << "\n"
                  << "======================================================="
                     "=====\n"
                  << " [AUTH] QR CODE AUTHENTICATION (Scan within 30s)\n"
                  << "======================================================="
                     "=====\n"
                  << " [AUTH] HTML QR code page generated: " << qr_path << "\n";

        if (!qr_browser_opened) {
          qr_browser_opened = true;
          if (std::getenv("DISPLAY") || std::getenv("WAYLAND_DISPLAY")) {
            std::cout << " [AUTH] Opening " << qr_path << " via xdg-open...\n\n"
                      << " 1. Open Telegram on your mobile phone:\n"
                      << "    Settings -> Devices -> Link Desktop Device\n"
                      << " 2. Point your camera at the QR code in your browser "
                         "window.\n";
            launch_xdg_open(qr_path);
          } else {
            std::cout << " [AUTH] Headless session detected (no graphical "
                         "desktop environment).\n\n"
                      << " 1. Download or open " << qr_path
                      << " in a web browser.\n"
                      << " 2. Open Telegram on your mobile phone:\n"
                      << "    Settings -> Devices -> Link Desktop Device\n"
                      << " 3. Point your camera at the QR code displayed in "
                         "your browser.\n";
          }

          std::cout
              << "============================================================"
                 "\n"
              << " Waiting for confirmation from your Telegram device...\n"
              << std::flush;
        }
      }
    }

    if (!state.empty() && state != last_state) {
      last_state = state;
      grm::log::verbose("Authorization state changed: " + state);

      if (state == "authorizationStateWaitTdlibParameters") {
        grm::log::info("Configuring TDLib engine parameters...");
      } else if (state == "authorizationStateWaitPhoneNumber") {
        if (options_.qr) {
          grm::log::auth("Requesting QR Code authentication from Telegram...");
          auto res =
              client_->send_request("requestQrCodeAuthentication", "{}", 15.0);
          if (!res) {
            grm::log::error("Failed to request QR Code: " + res.error());
            last_state.clear();
          }
          continue;
        }

        std::string phone = options_.phone;
        if (phone.empty()) {
          std::cout << "\n[AUTH] Enter your Telegram phone number (e.g. "
                       "+521234567890) or type 'qr' for QR Code login:\n> "
                    << std::flush;
          if (!(std::cin >> phone)) {
            return std::unexpected(
                "Authentication aborted (end-of-file on input).");
          }
        } else {
          grm::log::auth("Using pre-filled phone number: " + phone);
        }

        if (phone == "qr" || phone == "QR") {
          options_.qr = true;
          grm::log::auth("Requesting QR Code authentication from Telegram...");
          auto res =
              client_->send_request("requestQrCodeAuthentication", "{}", 15.0);
          if (!res) {
            grm::log::error("Failed to request QR Code: " + res.error());
            last_state.clear();
          }
          continue;
        }

        const std::string payload = std::format(
            R"({{
              "phone_number": "{}",
              "settings": {{
                "@type": "phoneNumberAuthenticationSettings",
                "allow_flash_call": false,
                "allow_missed_call": false,
                "is_current_phone_number": false,
                "has_unknown_phone_number": false,
                "allow_sms_retriever_api": false
              }}
            }})",
            escape_json_string(phone));

        grm::log::auth("Submitting phone number to Telegram...");
        auto res = client_->send_request("setAuthenticationPhoneNumber",
                                         payload, 15.0);
        if (!res) {
          if (res.error().contains("406") ||
              res.error().contains("UPDATE_APP_TO_LOGIN")) {
            grm::log::error(
                "Telegram API security restriction [406 UPDATE_APP_TO_LOGIN].");
            grm::log::info("Telegram rejected phone-based authentication for "
                           "this account. Switching to QR Code login...");
            options_.qr = true;
            auto qr_res = client_->send_request("requestQrCodeAuthentication",
                                                "{}", 15.0);
            if (!qr_res) {
              grm::log::error("Failed to request QR Code: " + qr_res.error());
            }
            last_state.clear();
            continue;
          }
          grm::log::error("Failed to set phone number: " + res.error());
          options_.phone.clear(); // Clear invalid option
          last_state.clear();
        } else {
          grm::log::auth(
              "Phone number submitted. Waiting for authentication code...");
        }

      } else if (state == "authorizationStateWaitCode") {
        std::string code = options_.code;
        if (code.empty()) {
          std::cout << "\n[AUTH] Enter authentication code (or type 'resend' "
                       "for SMS):\n> "
                    << std::flush;
          if (!(std::cin >> code)) {
            return std::unexpected(
                "Authentication aborted (end-of-file on input).");
          }
        } else {
          grm::log::auth("Using pre-filled code.");
        }

        if (code == "resend") {
          grm::log::auth("Requesting Telegram to resend code via SMS...");
          auto res =
              client_->send_request("resendAuthenticationCode", "{}", 15.0);
          if (!res) {
            grm::log::error("Failed to resend code: " + res.error());
          } else {
            grm::log::auth(
                "SMS resend requested. Please check your mobile phone.");
          }
          last_state.clear();
          continue;
        }

        const std::string payload =
            std::format(R"({{"code": "{}"}})", escape_json_string(code));
        auto res =
            client_->send_request("checkAuthenticationCode", payload, 15.0);
        if (!res) {
          grm::log::error("Invalid code: " + res.error());
          options_.code.clear();
          last_state.clear();
        }
      } else if (state == "authorizationStateWaitPassword") {
        std::expected<std::string, std::string> password_res;
        if (!options_.password_file.empty()) {
          password_res = read_password_from_file(options_.password_file);
        } else if (options_.password_stdin) {
          password_res = read_password_from_stdin();
        } else {
          password_res =
              read_secure_password("[AUTH] Enter your cloud password: ");
        }
        if (!password_res) {
          return fail(ExitCode::Auth, password_res.error());
        }

        const std::string payload = std::format(
            R"({{"password": "{}"}})", escape_json_string(*password_res));
        auto res =
            client_->send_request("checkAuthenticationPassword", payload, 15.0);
        if (!res) {
          grm::log::error("Invalid cloud password: " + res.error());
          if (!options_.password_file.empty() || options_.password_stdin) {
            return fail(ExitCode::Auth,
                        "Invalid cloud password: " + res.error());
          }
          last_state.clear();
        }
      }
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }
}

std::expected<int, std::string> App::cmd_logout() {
  const auto target_db = effective_db_dir();

  if (options_.dry_run) {
    std::error_code ec;
    const bool session_present =
        std::filesystem::exists(target_db, ec) && !ec &&
        !std::filesystem::is_empty(target_db, ec) && !ec;
    fmt::MutationResult res;
    res.status = "dry_run";
    res.action = "auth.logout";
    res.dry_run = true;
    res.message =
        "Would log out from Telegram and purge local session data at " +
        target_db.string();
    res.details = {
        {"profile", config_.profile, false},
        {"db_dir", target_db.string(), false},
        {"session_present", session_present ? "true" : "false", true},
    };
    fmt::Formatter::print_mutation_result(res, options_.format,
                                          options_.color_mode, std::cout,
                                          options_.pretty, options_.fields);
    return 0;
  }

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

  // Wait up to 10 seconds for TDLib parameters to settle
  {
    std::unique_lock<std::mutex> lock(auth_mutex_);
    auth_cv_.wait_for(lock, std::chrono::seconds(10), [this] {
      return !auth_state_.empty() &&
             auth_state_ != "authorizationStateWaitTdlibParameters";
    });
  }

  const std::string state = get_auth_state();

  if (state == "authorizationStateWaitPhoneNumber" ||
      state == "authorizationStateWaitOtherDeviceConfirmation" ||
      state == "authorizationStateClosed") {
    grm::log::auth("Already logged out (no active session).");
    return 0;
  }

  if (state != "authorizationStateReady") {
    return fail(
        ExitCode::Auth,
        "Unable to determine authorization state from TDLib (current: " +
            (state.empty() ? "uninitialized" : state) + ").");
  }

  grm::log::auth("Logging out from Telegram...");
  auto res = client_->send_request("logOut", "{}", 15.0);
  if (!res) {
    if (res.error().contains("401") || res.error().contains("Unauthorized")) {
      grm::log::auth("Session is already unauthorized on Telegram server. "
                     "Purging local session data...");
      auto destroy_res = client_->send_request("destroy", "{}", 5.0);
      (void)destroy_res;
      if (client_) {
        client_->stop();
        client_.reset();
      }
      std::error_code ec;
      std::filesystem::remove_all(target_db, ec);
      grm::log::auth("Logged out successfully. Local session cleared.");
      return 0;
    }
    return fail(ExitCode::TdError, "Failed to log out: " + res.error());
  }

  // Wait up to 5 seconds for TDLib to close session
  {
    std::unique_lock<std::mutex> lock(auth_mutex_);
    auth_cv_.wait_for(lock, std::chrono::seconds(5), [this] {
      return auth_state_ == "authorizationStateClosed" || is_closed_;
    });
  }

  if (client_) {
    client_->stop();
    client_.reset();
  }
  std::error_code ec;
  std::filesystem::remove_all(target_db, ec);

  grm::log::auth("Logged out successfully. Session closed.");
  return 0;
}

std::expected<int, std::string>
App::cmd_auth(const std::vector<std::string> &args) {
  if (args.empty() || args[0] == "-h" || args[0] == "--help") {
    print_auth_help(options_.format);
    return 0;
  }

  const std::string &sub = args[0];
  std::vector<std::string> sub_args(args.begin() + 1, args.end());

  if (sub == "whoami") {
    return cmd_auth_whoami(sub_args);
  }
  if (sub == "login") {
    if (is_help_requested(sub_args)) {
      print_command_help("login");
      return 0;
    }
    if (auto p = parse_login_args(sub_args); !p) {
      return std::unexpected(p.error());
    }
    return cmd_login();
  }
  if (sub == "logout") {
    if (is_help_requested(sub_args)) {
      print_command_help("logout");
      return 0;
    }
    return cmd_logout();
  }

  print_auth_help(options_.format);
  return fail(ExitCode::Usage, "Unknown auth subcommand: " + sub);
}

std::expected<int, std::string>
App::cmd_auth_whoami(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("auth", "whoami");
    return 0;
  }
  if (!args.empty()) {
    return fail(ExitCode::Usage, "Unknown option for auth whoami: " + args[0]);
  }

  if (auto auth = ensure_authenticated(); !auth) {
    return fail(ExitCode::Auth, auth.error());
  }

  auto me_res = client_->send_request("getMe", "{}", 10.0);
  if (!me_res) {
    return fail(ExitCode::TdError,
                "Failed to retrieve current account: " + me_res.error());
  }

  fmt::UserItem me;
  me.id = me_res->get_int("id").value_or(0);
  me.first_name = me_res->get_string("first_name").value_or("");
  me.last_name = me_res->get_string("last_name").value_or("");
  me.phone_number = me_res->get_string("phone_number").value_or("");
  if (auto st = me_res->get_object("status")) {
    if (auto t = st->get_type()) {
      me.status = *t;
    }
  }
  if (auto unames = me_res->get_object("usernames")) {
    auto active = unames->get_array("active_usernames");
    if (!active.empty()) {
      me.username = active[0].as_string().value_or("");
    }
    if (me.username.empty()) {
      me.username = unames->get_string("editable_username").value_or("");
    }
  }
  if (me.username.empty()) {
    me.username = me_res->get_string("username").value_or("");
  }

  const bool verbose = options_.verbosity >= grm::log::VerbosityLevel::Verbose;
  fmt::Formatter::print_users({me}, options_.format, options_.color_mode,
                              std::cout, verbose, options_.pretty,
                              options_.fields);
  return 0;
}

} // namespace grm
