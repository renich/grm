/// @file cmd_user.hpp
/// @brief User profiles, contacts, batch import, profile photos, blocklist, and
/// Saved Messages tag management commands (TDLib 1.8.70).
#pragma once

#include "grm/cmd_admin_runtime.hpp"
#include "grm/command_registry.hpp"
#include "grm/command_specs.hpp"
#include "grm/payloads.hpp"
#include <cstdint>
#include <expected>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace grm {

/// Parsed CLI options for `grm user add-contact`.
struct UserAddContactOptions {
  int64_t user_id{0};
  payloads::ImportedContactOptions contact{};
  bool share_phone_number{false};
};

/// Parsed CLI options for `grm user rm-contact`.
struct UserRemoveContactOptions {
  std::vector<int64_t> user_ids;
};

/// Parsed CLI options for `grm user import-contacts`.
struct UserImportContactsOptions {
  std::string file_path;
  std::string format_hint; // "json", "csv", or empty for auto
};

/// Parsed CLI options for `grm user info`.
struct UserInfoOptions {
  int64_t user_id{0};
  std::string username;
  bool self{false};
};

/// Parsed CLI options for `grm user photos`.
struct UserPhotosOptions {
  int64_t user_id{0};
  std::string username;
  bool self{false};
  int32_t offset{0};
  int32_t limit{20};
};

/// Parsed CLI options for `grm user block` and `grm user unblock`.
struct UserBlockOptions {
  int64_t sender_id{0};
  bool stories_only{false};
};

/// Parsed CLI options for `grm user blocked`.
struct UserBlockedListOptions {
  bool stories_only{false};
  int32_t offset{0};
  int32_t limit{50};
};

/// Parsed CLI options for `grm user saved-tags`.
struct UserSavedTagsOptions {
  int64_t saved_messages_topic_id{0};
};

/// Parsed CLI options for `grm user saved-tag-label`.
struct UserSavedTagLabelOptions {
  std::string emoji;
  int64_t custom_emoji_id{0};
  std::string label;
  bool clear{false};
};

/// Parsed CLI options for `grm user saved-search`.
struct UserSavedSearchOptions {
  int64_t saved_messages_topic_id{0};
  std::string tag_emoji;
  int64_t tag_custom_emoji_id{0};
  std::string query;
  int64_t from_message_id{0};
  int32_t offset{0};
  int32_t limit{50};
};

/// Parses arguments for `grm user add-contact` (`--phone` is optional when
/// `<user_id>` is supplied).
[[nodiscard]] bool
parse_user_add_contact_args(const std::vector<std::string> &args,
                            UserAddContactOptions &opts, std::string &err);
/// Parses positive `<user_ids...>` for `grm user rm-contact`.
[[nodiscard]] bool
parse_user_rm_contact_args(const std::vector<std::string> &args,
                           UserRemoveContactOptions &opts, std::string &err);
/// Parses arguments for `grm user import-contacts`.
[[nodiscard]] bool
parse_user_import_contacts_args(const std::vector<std::string> &args,
                                UserImportContactsOptions &opts,
                                std::string &err);
/// Parses `<user_id|@username|me>` for `grm user info`.
[[nodiscard]] bool parse_user_info_args(const std::vector<std::string> &args,
                                        UserInfoOptions &opts,
                                        std::string &err);
/// Parses arguments for `grm user photos`.
[[nodiscard]] bool parse_user_photos_args(const std::vector<std::string> &args,
                                          UserPhotosOptions &opts,
                                          std::string &err);
/// Parses arguments for `grm user block` and `grm user unblock`.
[[nodiscard]] bool parse_user_block_args(const std::vector<std::string> &args,
                                         UserBlockOptions &opts, bool is_block,
                                         std::string &err);
/// Parses arguments for `grm user blocked`.
[[nodiscard]] bool parse_user_blocked_args(const std::vector<std::string> &args,
                                           UserBlockedListOptions &opts,
                                           std::string &err);
/// Parses arguments for `grm user saved-tags`.
[[nodiscard]] bool
parse_user_saved_tags_args(const std::vector<std::string> &args,
                           UserSavedTagsOptions &opts, std::string &err);
/// Parses arguments for `grm user saved-tag-label` (requires `<label>` or
/// `--clear`, even with `--custom-emoji-id`).
[[nodiscard]] bool
parse_user_saved_tag_label_args(const std::vector<std::string> &args,
                                UserSavedTagLabelOptions &opts,
                                std::string &err);
/// Parses arguments for `grm user saved-search` (enforces `limit > -offset`
/// when `offset < 0`).
[[nodiscard]] bool
parse_user_saved_search_args(const std::vector<std::string> &args,
                             UserSavedSearchOptions &opts, std::string &err);

/// Input serialization format for `grm user import-contacts`.
enum class ContactImportFormat : std::uint8_t { Auto, Json, Csv };

/// Parses JSON or CSV contact records into `ImportedContactOptions`.
[[nodiscard]] std::expected<std::vector<payloads::ImportedContactOptions>,
                            std::string>
parse_imported_contacts_content(
    std::string_view content,
    ContactImportFormat format = ContactImportFormat::Auto);

/// Formats user profile and optional full-info fields as key-value output.
void format_user_info_output(const JsonValue &user_json,
                             const JsonValue *full_info_json,
                             const AdminRuntime &rt,
                             std::ostream &out = std::cout);
/// Formats `chatPhotos` profile photo table or structured output.
void format_user_photos_output(const JsonValue &photos_json,
                               const AdminRuntime &rt,
                               std::ostream &out = std::cout);
/// Formats `messageSenders` blocklist table or structured output.
void format_blocked_senders_output(const JsonValue &senders_json,
                                   const AdminRuntime &rt,
                                   std::ostream &out = std::cout);
/// Formats `savedMessagesTags` table or structured output.
void format_saved_tags_output(const JsonValue &tags_json,
                              const AdminRuntime &rt,
                              std::ostream &out = std::cout);
/// Formats `foundChatMessages` Saved Messages search results with consistent
/// empty-result handling.
void format_saved_messages_output(const JsonValue &found_json,
                                  const AdminRuntime &rt,
                                  std::ostream &out = std::cout);

/// Dispatches `grm user` subcommands.
[[nodiscard]] std::expected<int, AdminError>
cmd_user(AdminRuntime &rt, const std::vector<std::string> &args);

} // namespace grm
