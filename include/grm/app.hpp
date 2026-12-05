/// @file app.hpp
/// @brief CLI application router, ExitCode contracts, TDLib lifecycle, and
/// send-wait orchestration.
#pragma once

#include "grm/command_specs.hpp"
#include "grm/config.hpp"
#include "grm/logger.hpp"
#include "grm/td_client.hpp"
#include <condition_variable>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <iostream>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace grm {

struct AdminRuntime;
struct DaemonCallbacks;
struct WatchCallbacks;

/// Extracts the forum, thread, direct-message, or saved-messages topic ID
/// from a TDLib `message` JSON object, or `0` if absent.
[[nodiscard]] int64_t extract_message_topic_id(const JsonValue &msg);

/// Replaces ASCII control characters (`< 0x20` or `0x7F`) with spaces for
/// single-line terminal/table/CSV rendering.
[[nodiscard]] std::string sanitize_single_line(std::string_view input);

/// Returns true if `argv` invokes a command requiring caller stdin, TTY, or
/// local subprocess execution (`watch --exec`, `msg tail --exec`,
/// `member transfer-owner`, `transferChatOwnership`, or stdin
/// `user import-contacts`).
[[nodiscard]] bool
is_interactive_or_stdin_command(const std::vector<std::string> &argv) noexcept;

/// Structured process exit codes surfaced via `App::last_exit_code()`.
enum class ExitCode : std::uint8_t {
  Ok = 0,
  Error = 1,
  Usage = 2,
  Auth = 3,
  TdError = 4,
  Timeout = 5,
  PartialBatch = 6,
};

struct SenderInfo {
  std::string chosen_name;
  std::string full_name;
  std::string username;
  int64_t id{0};
};

class App {
public:
  explicit App(Config config, CliOptions options = {});
  ~App();

  App(const App &) = delete;
  App &operator=(const App &) = delete;
  App(App &&) = delete;
  App &operator=(App &&) = delete;

  [[nodiscard]] std::expected<int, std::string>
  run(const std::vector<std::string> &args);

  [[nodiscard]] ExitCode last_exit_code() const noexcept {
    return last_exit_code_;
  }
  [[nodiscard]] static ExitCode classify_error(std::string_view msg) noexcept;
  [[nodiscard]] static std::string_view exit_code_name(ExitCode code) noexcept;
  static void emit_error(ExitCode code, const std::string &msg,
                         const CliOptions &options,
                         std::ostream &err = std::cerr);

  /// Records `code` into `last_exit_code_` and returns `std::unexpected(msg)`.
  /// Prefer this over bare `std::unexpected(...)` so CLI exit codes stay
  /// accurate.
  [[nodiscard]] std::unexpected<std::string> fail(ExitCode code,
                                                  std::string msg);

  static void print_usage(fmt::OutputFormat format = fmt::OutputFormat::Auto,
                          bool pretty = false);
  static void print_version();
  static void print_command_help(const std::string &cmd,
                                 fmt::OutputFormat format, bool pretty = false);
  static void print_subcommand_help(const std::string &cmd,
                                    const std::string &subcmd,
                                    fmt::OutputFormat format,
                                    bool pretty = false);

  void print_command_help(const std::string &cmd) const;
  void print_subcommand_help(const std::string &cmd,
                             const std::string &subcmd) const;
  static void
  print_login_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static void
  print_logout_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static void
  print_auth_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static void
  print_config_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static void
  print_doctor_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  [[nodiscard]] static CommandSpec get_search_spec() {
    return grm::get_search_spec();
  }
  static void
  print_search_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static void
  print_chat_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static void
  print_msg_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static void
  print_topic_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static void
  print_file_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static void
  print_folder_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static void
  print_community_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static void
  print_story_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static void
  print_status_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static void
  print_daemon_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static void
  print_watch_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static void
  print_member_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static void
  print_invite_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static void
  print_user_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static void
  print_session_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static bool is_help_requested(const std::vector<std::string> &args);
  [[nodiscard]] static std::expected<std::string, std::string>
  read_secure_password(std::string_view prompt);
  [[nodiscard]] static std::expected<int64_t, std::string>
  parse_since_timestamp(std::string_view raw_str);

  /// Dispatches a multi-message TDLib request
  /// (`sendMessageAlbum`/`forwardMessages`) and blocks via RAII `CallbackGuard`
  /// until all temporary message IDs resolve.
  [[nodiscard]] static std::expected<std::vector<int64_t>, std::string>
  wait_for_batch_send(TdClient &client, const std::string &method_name,
                      const std::string &payload,
                      double timeout_seconds = 30.0);

  /// Parses `text` according to `mode` (`"plain"`, `"markdown"`, `"html"`,
  /// `"markdownv2"`). `"plain"` bypasses TDLib without fallback; explicit
  /// `"html"`/`"markdownv2"` propagate TDLib parse errors directly.
  // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
  [[nodiscard]] std::expected<JsonValue, std::string>
  parse_formatted_text(const std::string &text,
                       const std::string &mode = "markdown");

private:
  [[nodiscard]] std::expected<int, std::string>
  dispatch_command(const std::string &cmd,
                   const std::vector<std::string> &sub_args);
  [[nodiscard]] std::expected<int, std::string>
  parse_login_args(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string> cmd_login();
  [[nodiscard]] std::expected<int, std::string> cmd_logout();
  [[nodiscard]] std::expected<int, std::string>
  cmd_auth(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_auth_whoami(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_config(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string> cmd_config_path() const;
  [[nodiscard]] std::expected<int, std::string>
  cmd_config_init(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_config_get(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_config_set(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_doctor(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_completion(const std::vector<std::string> &args) const;

  // Universal Search Suite
  [[nodiscard]] std::expected<int, std::string>
  cmd_search(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_search_chats(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_search_supergroups(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_search_channels(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_search_msgs(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_search_users(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_search_files(const std::vector<std::string> &args);

  // Chat Folder Management
  [[nodiscard]] std::expected<int, std::string>
  cmd_folder(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_folder_ls(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_folder_create(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_folder_edit(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_folder_delete(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_folder_info(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_folder_invite(const std::vector<std::string> &args);

  // Chat & Group CRUD
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_ls(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_create(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_info(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_set_title(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_set_desc(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_set_username(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_set_photo(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_get_photo(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_rm_photo(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_pin(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_unpin(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_delete(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_leave(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_archive(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_unarchive(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_mute(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_unmute(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_unread(const std::vector<std::string> &args);

  // Message CRUD
  [[nodiscard]] std::expected<int, std::string>
  cmd_msg_ls(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_msg_export(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_msg_search(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_msg_send(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_msg_forward(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_msg_info(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_msg_edit(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_msg_pin(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_msg_unpin(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_msg_delete(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_msg_react(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_msg_reactions(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_msg_scheduled(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_msg_read(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_msg_draft(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_msg_link(const std::vector<std::string> &args);

  // Supergroup Topic CRUD
  [[nodiscard]] std::expected<int, std::string>
  cmd_topic_ls(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_topic_create(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_topic_info(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_topic_edit(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_topic_toggle_close(const std::vector<std::string> &args, bool close);
  [[nodiscard]] std::expected<int, std::string>
  cmd_topic_toggle_pin(const std::vector<std::string> &args, bool pin);
  [[nodiscard]] std::expected<int, std::string>
  cmd_topic_delete(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_topic_link(const std::vector<std::string> &args);

  // File Engine
  [[nodiscard]] std::expected<int, std::string>
  cmd_file_get(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_file_info(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_file_upload(const std::vector<std::string> &args);

  // Story Management
  [[nodiscard]] std::expected<int, std::string>
  cmd_story(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_story_post(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_story_edit(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_story_info(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_story_viewers(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_story_pin(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_story_unpin(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_story_react(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_story_privacy(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_story_stealth(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_story_ls(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_story_delete(const std::vector<std::string> &args);

  // Status Management
  [[nodiscard]] std::expected<int, std::string>
  cmd_status(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_status_ls(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_status_set(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_status_clear(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_status_current(const std::vector<std::string> &args);

  // Daemon, Live Watch & Administration Suites
  [[nodiscard]] AdminRuntime make_admin_runtime();
  [[nodiscard]] DaemonCallbacks make_daemon_callbacks();
  [[nodiscard]] static WatchCallbacks make_watch_callbacks();
  [[nodiscard]] int execute_daemon_rpc(const struct DaemonRequest &req,
                                       std::ostream &err);
  [[nodiscard]] std::expected<int, std::string>
  cmd_daemon(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_watch(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_member(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_invite(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_user(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_community(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_session(const std::vector<std::string> &args);

  [[nodiscard]] std::filesystem::path effective_db_dir() const;
  [[nodiscard]] std::expected<void, std::string> ensure_authenticated();
  [[nodiscard]] std::expected<void, std::string> init_tdlib();
  void send_tdlib_parameters();
  void ensure_chat_loaded(int64_t chat_id);
  [[nodiscard]] std::expected<int64_t, std::string>
  send_message_and_wait(const std::string &payload,
                        double timeout_seconds = 15.0);
  // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
  [[nodiscard]] std::expected<std::vector<int64_t>, std::string>
  forward_messages_and_wait(int64_t from_chat_id, int64_t to_chat_id,
                            const std::vector<int64_t> &message_ids,
                            int64_t topic_id = 0, bool send_copy = false,
                            bool remove_caption = false,
                            double timeout_seconds = 30.0);

  [[nodiscard]] std::string get_auth_state() const;
  void update_auth_state(std::string state, bool closed = false);

  [[nodiscard]] std::string get_qr_link() const;
  void set_qr_link(std::string link);

  [[nodiscard]] SenderInfo resolve_sender_info(const JsonValue &message_obj);
  [[nodiscard]] std::string resolve_sender_name(const JsonValue &message_obj);
  [[nodiscard]] std::optional<JsonValue>
  lookup_cached_community(int64_t community_id) const;

  Config config_;
  CliOptions options_;
  ExitCode last_exit_code_{ExitCode::Ok};
  mutable std::mutex auth_mutex_;
  std::condition_variable auth_cv_;
  std::string auth_state_;
  std::string qr_link_;
  bool is_closed_{false};
  std::unordered_map<int64_t, SenderInfo> sender_cache_;
  mutable std::mutex sender_cache_mutex_;
  std::unordered_map<int64_t, std::string> community_cache_;
  mutable std::mutex community_cache_mutex_;
  std::unique_ptr<TdClient> client_;
};

} // namespace grm
