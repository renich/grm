/// @file cmd_photo.hpp
/// @brief Shared user, contact, bot, and chat avatar management commands
/// (TDLib 1.8.70).
#pragma once

#include "grm/cmd_admin_runtime.hpp"
#include "grm/payloads.hpp"
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace grm {

/// Target user specification (`me`/`self`, numeric ID, or `@username`).
struct UserTargetOptions {
  int64_t user_id{0};
  std::string username;
  bool self{false};
};

/// Shared parsed options for `InputChatPhoto`-based photo commands.
struct PhotoSourceOptions {
  payloads::ChatPhotoKind kind{payloads::ChatPhotoKind::Auto};
  std::string file_path;
  double main_frame_timestamp{0.0};
  bool has_timestamp{false};
  int64_t previous_photo_id{0};
  int64_t custom_emoji_id{0};
  int64_t sticker_set_id{0};
  int64_t sticker_id{0};
  int32_t bg_color{0x1E88E5};
  bool has_bg_color{false};
  bool force_static{false};
  bool force_animation{false};
  bool clear{false};

  [[nodiscard]] payloads::InputChatPhotoOptions
  to_payload_options(std::string_view resolved_file = {}) const noexcept {
    return {
        .kind = kind,
        .file_path = resolved_file.empty() ? file_path : resolved_file,
        .main_frame_timestamp = main_frame_timestamp,
        .previous_photo_id = previous_photo_id,
        .custom_emoji_id = custom_emoji_id,
        .sticker_set_id = sticker_set_id,
        .sticker_id = sticker_id,
        .bg_color = bg_color,
    };
  }
};

/// Parsed CLI options for `grm user set-photo`.
struct UserSetPhotoOptions {
  UserTargetOptions target{.user_id = 0, .username = {}, .self = true};
  bool has_explicit_target{false};
  bool is_public{false};
  bool suggest{false};
  bool is_bot{false};
  PhotoSourceOptions photo;
};

/// Parsed CLI options for `grm user rm-photo`.
struct UserRemovePhotoOptions {
  bool current{false};
  bool is_public{false};
  bool is_bot{false};
  bool has_target{false};
  UserTargetOptions target;
  std::vector<int64_t> photo_ids;
};

/// Parsed CLI options for `grm chat set-photo` and `grm chat rm-photo`.
struct ChatSetPhotoOptions {
  int64_t chat_id{0};
  std::string username;
  bool suggest{false};
  PhotoSourceOptions photo;
};

/// Requested size variant for `grm chat get-photo`.
enum class ChatPhotoVariant : std::uint8_t {
  Default, ///< Full-resolution largest size (fallback: `chat.photo.big`)
  Small,   ///< Small thumbnail (`chat.photo.small`)
  Big,     ///< Large/full resolution (`full_info.photo` or `chat.photo.big`)
};

/// Parsed CLI options for `grm chat get-photo`.
struct ChatGetPhotoOptions {
  int64_t chat_id{0};
  std::string username;
  std::string output_path;
  ChatPhotoVariant variant{ChatPhotoVariant::Default};
};

/// Shared photo-source CLI parsing and validation helpers reused across suites.
[[nodiscard]] bool parse_photo_source_flag(const std::vector<std::string> &args,
                                           size_t &index,
                                           PhotoSourceOptions &opts,
                                           bool &handled, std::string &err);
[[nodiscard]] bool has_non_file_photo_source(const PhotoSourceOptions &p);
[[nodiscard]] bool finalize_photo_source_options(PhotoSourceOptions &opts,
                                                 std::string &err);
[[nodiscard]] std::expected<std::string, AdminError>
resolve_photo_file_for_runtime(const AdminRuntime &rt,
                               std::string_view raw_path);
[[nodiscard]] std::expected<void, AdminError>
validate_local_photo_file(std::string_view file_path);
void append_photo_source_details(const PhotoSourceOptions &photo,
                                 std::vector<fmt::MutationField> &details);

/// Parses `<user_id|@username|me|self>` into `UserTargetOptions`.
[[nodiscard]] bool parse_user_target_token(std::string_view token,
                                           UserTargetOptions &out,
                                           std::string &err);
/// Resolves the authenticated user's ID (and optional active
/// `profile_photo.id`).
[[nodiscard]] std::expected<int64_t, AdminError>
resolve_self_user_id(const AdminRuntime &rt,
                     int64_t *out_profile_photo_id = nullptr);
/// Resolves `@username` to a private user ID via `searchPublicChat`.
[[nodiscard]] std::expected<int64_t, AdminError>
resolve_user_id_by_username(const AdminRuntime &rt, std::string_view username);
/// Resolves `UserTargetOptions` (`me`, numeric ID, or `@username`) to a user
/// ID.
[[nodiscard]] std::expected<int64_t, AdminError>
resolve_user_target_id(const AdminRuntime &rt, const UserTargetOptions &target);

/// Parses arguments for `grm user set-photo`.
[[nodiscard]] bool
parse_user_set_photo_args(const std::vector<std::string> &args,
                          UserSetPhotoOptions &opts, std::string &err);
/// Parses arguments for `grm user rm-photo`.
[[nodiscard]] bool
parse_user_rm_photo_args(const std::vector<std::string> &args,
                         UserRemovePhotoOptions &opts, std::string &err);
/// Parses arguments for `grm chat set-photo`.
[[nodiscard]] bool
parse_chat_set_photo_args(const std::vector<std::string> &args,
                          ChatSetPhotoOptions &opts, std::string &err);
/// Parses arguments for `grm chat rm-photo`.
[[nodiscard]] bool
parse_chat_rm_photo_args(const std::vector<std::string> &args,
                         ChatSetPhotoOptions &opts, std::string &err);
/// Parses arguments for `grm chat get-photo`.
[[nodiscard]] bool
parse_chat_get_photo_args(const std::vector<std::string> &args,
                          ChatGetPhotoOptions &opts, std::string &err);

/// Executes `grm user set-photo`.
[[nodiscard]] std::expected<int, AdminError>
execute_user_set_photo(AdminRuntime &rt, const std::vector<std::string> &args);
/// Executes `grm user rm-photo`.
[[nodiscard]] std::expected<int, AdminError>
execute_user_rm_photo(AdminRuntime &rt, const std::vector<std::string> &args);
/// Executes `grm chat set-photo` and `grm chat rm-photo` via `AdminRuntime`.
[[nodiscard]] std::expected<int, AdminError>
execute_chat_set_photo(AdminRuntime &rt, const ChatSetPhotoOptions &opts,
                       bool is_rm_cmd = false);
/// Executes `grm chat get-photo` via `AdminRuntime`.
[[nodiscard]] std::expected<int, AdminError>
execute_chat_get_photo(AdminRuntime &rt, const ChatGetPhotoOptions &opts);

} // namespace grm
