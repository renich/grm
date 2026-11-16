/// @file cmd_user.hpp
/// @brief User profiles, contacts, batch import, profile photos, blocklist, and
/// Saved Messages tag management commands (TDLib 1.8.70).
#pragma once

#include "grm/cmd_admin_runtime.hpp"
#include "grm/command_registry.hpp"
#include "grm/payloads.hpp"
#include <cstdint>
#include <expected>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace grm {

struct UserAddContactOptions {
  int64_t user_id{0};
  payloads::ImportedContactOptions contact{};
  bool share_phone_number{false};
};

struct UserRemoveContactOptions {
  std::vector<int64_t> user_ids;
};

struct UserImportContactsOptions {
  std::string file_path;
  std::string format_hint; // "json", "csv", or empty for auto
};

struct UserInfoOptions {
  int64_t user_id{0};
  std::string username;
};

struct UserPhotosOptions {
  int64_t user_id{0};
  int32_t offset{0};
  int32_t limit{20};
};

struct UserBlockOptions {
  int64_t sender_id{0};
  bool stories_only{false};
};

struct UserBlockedListOptions {
  bool stories_only{false};
  int32_t offset{0};
  int32_t limit{50};
};

struct UserSavedTagsOptions {
  int64_t saved_messages_topic_id{0};
};

struct UserSavedTagLabelOptions {
  std::string emoji;
  int64_t custom_emoji_id{0};
  std::string label;
  bool clear{false};
};

struct UserSavedSearchOptions {
  int64_t saved_messages_topic_id{0};
  std::string tag_emoji;
  int64_t tag_custom_emoji_id{0};
  std::string query;
  int64_t from_message_id{0};
  int32_t offset{0};
  int32_t limit{50};
};

[[nodiscard]] CommandSpec get_user_spec();

[[nodiscard]] bool
parse_user_add_contact_args(const std::vector<std::string> &args,
                            UserAddContactOptions &opts, std::string &err);
[[nodiscard]] bool
parse_user_rm_contact_args(const std::vector<std::string> &args,
                           UserRemoveContactOptions &opts, std::string &err);
[[nodiscard]] bool
parse_user_import_contacts_args(const std::vector<std::string> &args,
                                UserImportContactsOptions &opts,
                                std::string &err);
[[nodiscard]] bool parse_user_info_args(const std::vector<std::string> &args,
                                        UserInfoOptions &opts,
                                        std::string &err);
[[nodiscard]] bool parse_user_photos_args(const std::vector<std::string> &args,
                                          UserPhotosOptions &opts,
                                          std::string &err);
[[nodiscard]] bool parse_user_block_args(const std::vector<std::string> &args,
                                         UserBlockOptions &opts, bool is_block,
                                         std::string &err);
[[nodiscard]] bool parse_user_blocked_args(const std::vector<std::string> &args,
                                           UserBlockedListOptions &opts,
                                           std::string &err);
[[nodiscard]] bool
parse_user_saved_tags_args(const std::vector<std::string> &args,
                           UserSavedTagsOptions &opts, std::string &err);
[[nodiscard]] bool
parse_user_saved_tag_label_args(const std::vector<std::string> &args,
                                UserSavedTagLabelOptions &opts,
                                std::string &err);
[[nodiscard]] bool
parse_user_saved_search_args(const std::vector<std::string> &args,
                             UserSavedSearchOptions &opts, std::string &err);

enum class ContactImportFormat : std::uint8_t { Auto, Json, Csv };

[[nodiscard]] std::expected<std::vector<payloads::ImportedContactOptions>,
                            std::string>
parse_imported_contacts_content(
    std::string_view content,
    ContactImportFormat format = ContactImportFormat::Auto);

void format_user_info_output(const JsonValue &user_json,
                             const JsonValue *full_info_json,
                             const AdminRuntime &rt,
                             std::ostream &out = std::cout);
void format_user_photos_output(const JsonValue &photos_json,
                               const AdminRuntime &rt,
                               std::ostream &out = std::cout);
void format_blocked_senders_output(const JsonValue &senders_json,
                                   const AdminRuntime &rt,
                                   std::ostream &out = std::cout);
void format_saved_tags_output(const JsonValue &tags_json,
                              const AdminRuntime &rt,
                              std::ostream &out = std::cout);
void format_saved_messages_output(const JsonValue &found_json,
                                  const AdminRuntime &rt,
                                  std::ostream &out = std::cout);

[[nodiscard]] std::expected<int, AdminError>
cmd_user(AdminRuntime &rt, const std::vector<std::string> &args);

} // namespace grm
