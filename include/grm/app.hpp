#pragma once

#include "grm/command_registry.hpp"
#include "grm/config.hpp"
#include "grm/logger.hpp"
#include "grm/td_client.hpp"
#include <condition_variable>
#include <expected>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace grm {

// Feature module self-registration spec accessors
CommandSpec get_login_spec();
CommandSpec get_logout_spec();
CommandSpec get_chat_spec();
CommandSpec get_msg_spec();
CommandSpec get_topic_spec();
CommandSpec get_file_spec();
CommandSpec get_folder_spec();
CommandSpec get_completion_spec();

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

  static void print_usage(fmt::OutputFormat format = fmt::OutputFormat::Auto);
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
  [[nodiscard]] static CommandSpec get_search_spec();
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
  print_story_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static void
  print_status_help(fmt::OutputFormat format = fmt::OutputFormat::Auto);
  static bool is_help_requested(const std::vector<std::string> &args);
  [[nodiscard]] static std::expected<int64_t, std::string>
  parse_since_timestamp(std::string_view raw_str);

private:
  [[nodiscard]] std::expected<int, std::string> cmd_login();
  [[nodiscard]] std::expected<int, std::string> cmd_logout();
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
  cmd_chat_pin(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_unpin(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_chat_delete(const std::vector<std::string> &args);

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
  cmd_msg_unpin_all(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_msg_delete(const std::vector<std::string> &args);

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

  // File Download Engine
  [[nodiscard]] std::expected<int, std::string>
  cmd_file_get(const std::vector<std::string> &args);
  [[nodiscard]] std::expected<int, std::string>
  cmd_file_download_all(const std::vector<std::string> &args);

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
  // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
  [[nodiscard]] std::expected<JsonValue, std::string>
  parse_formatted_text(const std::string &text,
                       const std::string &mode = "markdown");

  [[nodiscard]] std::string get_auth_state() const;
  void update_auth_state(std::string state, bool closed = false);

  [[nodiscard]] std::string get_qr_link() const;
  void set_qr_link(std::string link);

  [[nodiscard]] SenderInfo resolve_sender_info(const JsonValue &message_obj);
  [[nodiscard]] std::string resolve_sender_name(const JsonValue &message_obj);

  Config config_;
  CliOptions options_;
  mutable std::mutex auth_mutex_;
  std::condition_variable auth_cv_;
  std::string auth_state_;
  std::string qr_link_;
  bool is_closed_{false};
  std::unordered_map<int64_t, SenderInfo> sender_cache_;
  mutable std::mutex sender_cache_mutex_;
  std::unique_ptr<TdClient> client_;
};

} // namespace grm
