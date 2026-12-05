/// @file cmd_photo.cpp
/// @brief Shared user, contact, bot, and chat avatar management commands
/// (TDLib 1.8.70).
#include "grm/cmd_photo.hpp"
#include "grm/downloader.hpp"
#include "grm/json_utils.hpp"
#include "grm/string_utils.hpp"
#include <charconv>
#include <cmath>
#include <filesystem>
#include <format>
#include <system_error>

namespace grm {

namespace {

constexpr double kMaxProfileAnimationSeconds = 10.0;

[[nodiscard]] bool parse_chat_target_token(std::string_view token,
                                           ChatSetPhotoOptions &opts,
                                           std::string &err) {
  opts.chat_id = 0;
  opts.username.clear();
  if (token.empty()) {
    err = "Target chat cannot be empty";
    return false;
  }
  if (auto cid = parse_int64(token); cid) {
    if (*cid == 0) {
      err = std::format("Invalid chat ID: '{}'", token);
      return false;
    }
    opts.chat_id = *cid;
    return true;
  }
  std::string uname(token);
  if (uname.starts_with('@')) {
    uname.erase(0, 1);
  }
  if (uname.empty()) {
    err = "Chat username cannot be empty";
    return false;
  }
  opts.username = std::move(uname);
  return true;
}

[[nodiscard]] bool parse_sticker_pair(std::string_view raw,
                                      PhotoSourceOptions &opts,
                                      std::string &err) {
  const size_t sep = raw.find(':');
  if (sep == std::string_view::npos || sep == 0 || sep + 1 >= raw.size()) {
    err = "Invalid --sticker format (expected <sticker_set_id>:<sticker_id>)";
    return false;
  }
  auto sid =
      admin_detail::parse_nonzero_id(raw.substr(0, sep), "sticker set ID");
  if (!sid) {
    err = sid.error();
    return false;
  }
  auto tid = admin_detail::parse_nonzero_id(raw.substr(sep + 1), "sticker ID");
  if (!tid) {
    err = tid.error();
    return false;
  }
  opts.sticker_set_id = *sid;
  opts.sticker_id = *tid;
  return true;
}

[[nodiscard]] bool parse_rgb_hex_color(std::string_view raw, int32_t &color,
                                       std::string &err) {
  std::string_view hex = trim(raw);
  if (hex.starts_with('#')) {
    hex.remove_prefix(1);
  } else if (hex.starts_with("0x") || hex.starts_with("0X")) {
    hex.remove_prefix(2);
  }
  if (hex.size() != 6) {
    err =
        std::format("Invalid --bg-color '{}' (expected 6-digit RGB hex)", raw);
    return false;
  }
  uint32_t parsed = 0;
  auto [ptr, ec] =
      std::from_chars(hex.data(), hex.data() + hex.size(), parsed, 16);
  if (ec != std::errc{} || ptr != hex.data() + hex.size() ||
      parsed > 0xFFFFFFU) {
    err =
        std::format("Invalid --bg-color '{}' (expected 6-digit RGB hex)", raw);
    return false;
  }
  color = static_cast<int32_t>(parsed);
  return true;
}

[[nodiscard]] bool parse_nonzero_flag_into(const std::vector<std::string> &args,
                                           size_t &index,
                                           admin_detail::FlagIdTarget target,
                                           int64_t &out, std::string &err) {
  auto raw = admin_detail::extract_flag_value(args, index, target.long_flag);
  if (!raw) {
    err = raw.error();
    return false;
  }
  auto val = admin_detail::parse_nonzero_id(*raw, target.label);
  if (!val) {
    err = val.error();
    return false;
  }
  out = *val;
  return true;
}

[[nodiscard]] bool parse_timestamp_flag(const std::vector<std::string> &args,
                                        size_t &index, PhotoSourceOptions &opts,
                                        std::string &err) {
  auto raw = admin_detail::extract_flag_value(args, index, "--timestamp");
  if (!raw) {
    err = raw.error();
    return false;
  }
  double ts = 0.0;
  auto [ptr, ec] = std::from_chars(raw->data(), raw->data() + raw->size(), ts);
  if (ec != std::errc{} || ptr != raw->data() + raw->size() ||
      !std::isfinite(ts) || ts < 0.0 || ts > kMaxProfileAnimationSeconds) {
    err = std::format(
        "Invalid timestamp '{}': must be between 0 and 10 seconds", *raw);
    return false;
  }
  opts.main_frame_timestamp = ts;
  opts.has_timestamp = true;
  return true;
}

[[nodiscard]] bool parse_photo_value_flag(const std::vector<std::string> &args,
                                          size_t &index,
                                          PhotoSourceOptions &opts,
                                          bool &handled, std::string &err) {
  const std::string &arg = args[index];
  if (arg == "--timestamp" || arg.starts_with("--timestamp=")) {
    handled = true;
    return parse_timestamp_flag(args, index, opts, err);
  }
  if (arg == "--previous" || arg.starts_with("--previous=")) {
    handled = true;
    return parse_nonzero_flag_into(
        args, index, {.long_flag = "--previous", .label = "photo ID"},
        opts.previous_photo_id, err);
  }
  if (arg == "--custom-emoji-id" || arg.starts_with("--custom-emoji-id=")) {
    handled = true;
    return parse_nonzero_flag_into(
        args, index,
        {.long_flag = "--custom-emoji-id", .label = "custom emoji ID"},
        opts.custom_emoji_id, err);
  }
  if (arg == "--sticker" || arg.starts_with("--sticker=")) {
    handled = true;
    auto raw = admin_detail::extract_flag_value(args, index, "--sticker");
    if (!raw) {
      err = raw.error();
      return false;
    }
    return parse_sticker_pair(*raw, opts, err);
  }
  if (arg == "--bg-color" || arg.starts_with("--bg-color=")) {
    handled = true;
    auto raw = admin_detail::extract_flag_value(args, index, "--bg-color");
    if (!raw || !parse_rgb_hex_color(*raw, opts.bg_color, err)) {
      if (!raw) {
        err = raw.error();
      }
      return false;
    }
    opts.has_bg_color = true;
    return true;
  }
  return true;
}

[[nodiscard]] bool validate_file_photo_source(PhotoSourceOptions &opts,
                                              std::string &err) {
  if (opts.has_bg_color) {
    err = "--bg-color is only supported with --custom-emoji-id or --sticker";
    return false;
  }
  if (opts.force_animation) {
    opts.kind = payloads::ChatPhotoKind::Animation;
  } else if (opts.force_static) {
    opts.kind = payloads::ChatPhotoKind::Static;
  } else {
    opts.kind = payloads::ChatPhotoKind::Auto;
  }
  const auto resolved =
      payloads::resolve_chat_photo_kind(opts.to_payload_options());
  if (opts.has_timestamp && resolved != payloads::ChatPhotoKind::Animation) {
    err = "--timestamp requires --animation or a video file";
    return false;
  }
  return true;
}

[[nodiscard]] std::string_view
photo_kind_label(payloads::ChatPhotoKind kind) noexcept {
  switch (kind) {
  case payloads::ChatPhotoKind::Clear:
    return "clear";
  case payloads::ChatPhotoKind::Previous:
    return "previous";
  case payloads::ChatPhotoKind::Animation:
    return "animation";
  case payloads::ChatPhotoKind::Sticker:
    return "sticker";
  case payloads::ChatPhotoKind::Auto:
  case payloads::ChatPhotoKind::Static:
    return "static";
  }
  return "static";
}

void set_detail_field(std::vector<fmt::MutationField> &details,
                      std::string_view key, std::string value, bool raw_json) {
  for (auto &field : details) {
    if (field.key == key) {
      field.value = std::move(value);
      field.raw_json = raw_json;
      return;
    }
  }
  details.push_back({std::string(key), std::move(value), raw_json});
}

[[nodiscard]] std::string format_user_target_label(const UserTargetOptions &t) {
  if (t.self) {
    return "me";
  }
  if (t.user_id > 0) {
    return std::to_string(t.user_id);
  }
  return "@" + t.username;
}

[[nodiscard]] std::string_view
user_set_photo_mode(const UserSetPhotoOptions &opts) noexcept {
  if (opts.target.self) {
    if (opts.photo.clear) {
      return opts.is_public ? "delete_public" : "delete_current";
    }
    return "profile";
  }
  if (opts.is_bot) {
    return "bot";
  }
  return opts.suggest ? "suggest" : "personal";
}

[[nodiscard]] std::expected<int, AdminError>
delete_profile_photo_by_id(AdminRuntime &rt, std::string_view action,
                           int64_t photo_id, std::string_view kind_label,
                           std::vector<fmt::MutationField> details) {
  auto del_res = admin_detail::send_tdlib_admin(
      rt, "deleteProfilePhoto",
      payloads::build_delete_profile_photo_payload(photo_id), 20.0,
      std::format("Failed to delete {} profile photo", kind_label));
  if (!del_res) {
    return std::unexpected(del_res.error());
  }
  set_detail_field(details, "photo_id", std::to_string(photo_id), false);
  admin_detail::emit_mutation(
      admin_detail::runtime_options(rt), action,
      std::format("Removed {} profile photo {}", kind_label, photo_id),
      std::move(details), false);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
delete_current_profile_photo(AdminRuntime &rt, std::string_view action,
                             std::vector<fmt::MutationField> details) {
  int64_t current_photo_id = 0;
  auto me_res = resolve_self_user_id(rt, &current_photo_id);
  if (!me_res) {
    return std::unexpected(me_res.error());
  }
  if (current_photo_id == 0) {
    return std::unexpected(AdminError{
        .code = ExitCode::TdError,
        .message = "No active profile photo to remove",
    });
  }
  return delete_profile_photo_by_id(rt, action, current_photo_id, "current",
                                    std::move(details));
}

[[nodiscard]] std::expected<int, AdminError>
delete_public_profile_photo(AdminRuntime &rt, std::string_view action,
                            std::vector<fmt::MutationField> details) {
  auto me_res = resolve_self_user_id(rt);
  if (!me_res) {
    return std::unexpected(me_res.error());
  }
  auto full_res = admin_detail::send_tdlib_admin(
      rt, "getUserFullInfo",
      payloads::build_get_user_full_info_payload(*me_res), 10.0,
      "Failed to inspect public profile photo");
  if (!full_res) {
    return std::unexpected(full_res.error());
  }
  int64_t pub_id = 0;
  if (auto pub_obj = full_res->get_object("public_photo")) {
    pub_id = pub_obj->get_int("id").value_or(0);
  }
  if (pub_id == 0) {
    return std::unexpected(AdminError{
        .code = ExitCode::TdError,
        .message = "No public fallback profile photo to remove",
    });
  }
  return delete_profile_photo_by_id(rt, action, pub_id, "public",
                                    std::move(details));
}

[[nodiscard]] std::expected<int, AdminError>
dispatch_self_photo(AdminRuntime &rt, std::string_view action,
                    const payloads::InputChatPhotoOptions &photo_opts,
                    bool is_public, bool is_clear,
                    std::vector<fmt::MutationField> details) {
  std::string_view mode = "profile";
  if (is_clear) {
    mode = is_public ? "delete_public" : "delete_current";
  }
  set_detail_field(details, "mode", std::string(mode), false);
  if (!is_clear || is_public) {
    set_detail_field(details, "is_public", is_public ? "true" : "false", true);
  }
  if (is_clear) {
    return is_public
               ? delete_public_profile_photo(rt, action, std::move(details))
               : delete_current_profile_photo(rt, action, std::move(details));
  }
  auto res = admin_detail::send_tdlib_admin(
      rt, "setProfilePhoto",
      payloads::build_set_profile_photo_payload(photo_opts, is_public), 30.0,
      "Failed to set profile photo");
  if (!res) {
    return std::unexpected(res.error());
  }
  admin_detail::emit_mutation(admin_detail::runtime_options(rt), action,
                              is_public ? "Updated public profile photo"
                                        : "Updated profile photo",
                              std::move(details), false);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
dispatch_bot_photo(AdminRuntime &rt, std::string_view action, int64_t user_id,
                   const payloads::InputChatPhotoOptions &photo_opts,
                   bool is_clear, std::vector<fmt::MutationField> details) {
  set_detail_field(details, "mode", "bot", false);
  auto res = admin_detail::send_tdlib_admin(
      rt, "setBotProfilePhoto",
      payloads::build_set_bot_profile_photo_payload(user_id, photo_opts), 30.0,
      "Failed to set bot profile photo");
  if (!res) {
    return std::unexpected(res.error());
  }
  admin_detail::emit_mutation(admin_detail::runtime_options(rt), action,
                              std::format("{} bot profile photo for user {}",
                                          is_clear ? "Cleared" : "Set",
                                          user_id),
                              std::move(details), false);
  return 0;
}

struct TargetUserPhotoDispatch {
  std::string_view action;
  int64_t user_id{0};
  bool explicit_bot{false};
  bool suggest{false};
  bool is_public{false};
  bool is_clear{false};
  payloads::InputChatPhotoOptions photo_opts;
  std::vector<fmt::MutationField> details;
};

[[nodiscard]] std::expected<int, AdminError>
dispatch_contact_or_suggest(AdminRuntime &rt, TargetUserPhotoDispatch &req) {
  set_detail_field(req.details, "mode", req.suggest ? "suggest" : "personal",
                   false);
  const std::string method =
      req.suggest ? "suggestUserProfilePhoto" : "setUserPersonalProfilePhoto";
  const std::string payload =
      req.suggest ? payloads::build_suggest_user_profile_photo_payload(
                        req.user_id, req.photo_opts)
                  : payloads::build_set_user_personal_profile_photo_payload(
                        req.user_id, req.photo_opts);
  const std::string ok_msg =
      req.suggest
          ? std::format("Suggested profile photo to user {}", req.user_id)
          : std::format("{} personal profile photo for user {}",
                        req.is_clear ? "Cleared" : "Set", req.user_id);
  auto res = admin_detail::send_tdlib_admin(
      rt, method, payload, 30.0,
      req.suggest ? "Failed to suggest profile photo"
                  : "Failed to set personal profile photo");
  if (!res) {
    return std::unexpected(res.error());
  }
  admin_detail::emit_mutation(admin_detail::runtime_options(rt), req.action,
                              ok_msg, std::move(req.details), false);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
dispatch_target_user_photo(AdminRuntime &rt, TargetUserPhotoDispatch req) {
  if (req.explicit_bot) {
    return dispatch_bot_photo(rt, req.action, req.user_id, req.photo_opts,
                              req.is_clear, std::move(req.details));
  }
  auto me_res = resolve_self_user_id(rt);
  if (!me_res) {
    return std::unexpected(me_res.error());
  }
  if (*me_res == req.user_id) {
    if (req.suggest) {
      return std::unexpected(AdminError{
          .code = ExitCode::Usage,
          .message = "Cannot suggest a profile photo to yourself",
      });
    }
    return dispatch_self_photo(rt, req.action, req.photo_opts, req.is_public,
                               req.is_clear, std::move(req.details));
  }
  if (req.is_public) {
    return std::unexpected(AdminError{
        .code = ExitCode::Usage,
        .message =
            "--public is only supported when setting your own profile photo",
    });
  }
  if (req.photo_opts.kind == payloads::ChatPhotoKind::Previous) {
    return std::unexpected(AdminError{
        .code = ExitCode::Usage,
        .message =
            "--previous is only supported when setting your own profile photo",
    });
  }
  auto user_res = admin_detail::send_tdlib_admin(
      rt, "getUser", payloads::build_get_user_payload(req.user_id), 10.0,
      "Failed to inspect target user");
  if (!user_res) {
    return std::unexpected(user_res.error());
  }
  const auto utype = user_res->get_object("type");
  if (utype && utype->get_type().value_or("") == "userTypeBot") {
    if (req.suggest) {
      return std::unexpected(AdminError{
          .code = ExitCode::Usage,
          .message = "Cannot suggest a profile photo to a bot",
      });
    }
    return dispatch_bot_photo(rt, req.action, req.user_id, req.photo_opts,
                              req.is_clear, std::move(req.details));
  }
  return dispatch_contact_or_suggest(rt, req);
}

[[nodiscard]] std::string build_user_set_photo_preview(
    const UserSetPhotoOptions &opts,
    const payloads::InputChatPhotoOptions &photo_opts) {
  if (opts.target.self && !opts.photo.clear) {
    return payloads::build_set_profile_photo_payload(photo_opts,
                                                     opts.is_public);
  }
  if (!opts.target.self && opts.target.user_id > 0) {
    if (opts.is_bot) {
      return payloads::build_set_bot_profile_photo_payload(opts.target.user_id,
                                                           photo_opts);
    }
    if (opts.suggest) {
      return payloads::build_suggest_user_profile_photo_payload(
          opts.target.user_id, photo_opts);
    }
    return payloads::build_set_user_personal_profile_photo_payload(
        opts.target.user_id, photo_opts);
  }
  return {};
}

[[nodiscard]] bool parse_user_target_flag(const std::vector<std::string> &args,
                                          size_t &index,
                                          UserSetPhotoOptions &opts,
                                          std::string &err) {
  if (opts.has_explicit_target) {
    err = "Cannot combine multiple target flags (--user/--bot)";
    return false;
  }
  const std::string &arg = args[index];
  const bool is_bot = (arg == "--bot" || arg.starts_with("--bot="));
  auto raw = admin_detail::extract_flag_value(args, index,
                                              is_bot ? "--bot" : "--user");
  if (!raw || !parse_user_target_token(*raw, opts.target, err)) {
    if (!raw) {
      err = raw.error();
    }
    return false;
  }
  opts.has_explicit_target = true;
  opts.is_bot = is_bot;
  return true;
}

[[nodiscard]] bool
assign_user_set_photo_positionals(const std::vector<std::string> &pos,
                                  size_t literal_pos_start,
                                  UserSetPhotoOptions &opts, std::string &err) {
  const bool non_file = has_non_file_photo_source(opts.photo);
  if (opts.has_explicit_target) {
    if ((non_file && !pos.empty()) || pos.size() > 1) {
      err = "Unexpected extra argument: " + pos[non_file ? 0 : 1];
      return false;
    }
    if (pos.size() == 1) {
      opts.photo.file_path = pos[0];
    }
    return true;
  }
  if (pos.size() > 2) {
    err = "Unexpected extra argument: " + pos[2];
    return false;
  }
  if (pos.size() == 2) {
    if (non_file) {
      err = "Unexpected extra argument: " + pos[1];
      return false;
    }
    opts.has_explicit_target =
        parse_user_target_token(pos[0], opts.target, err);
    opts.photo.file_path = pos[1];
    return opts.has_explicit_target;
  }
  if (pos.size() == 1) {
    if (non_file) {
      opts.has_explicit_target =
          parse_user_target_token(pos[0], opts.target, err);
      return opts.has_explicit_target;
    }
    const bool after_dash = (literal_pos_start == 0);
    if (!after_dash &&
        (pos[0].starts_with('@') || str::iequals_ascii(pos[0], "me") ||
         str::iequals_ascii(pos[0], "self"))) {
      err = std::format("Missing photo file path for target '{}' (use -- {} or "
                        "./{} if passing a local file)",
                        pos[0], pos[0], pos[0]);
      return false;
    }
    opts.photo.file_path = pos[0];
  }
  return true;
}

[[nodiscard]] bool
validate_user_set_photo_semantics(const UserSetPhotoOptions &opts,
                                  std::string &err) {
  if (opts.suggest && opts.is_bot) {
    err = "Cannot combine --suggest and --bot";
    return false;
  }
  if ((opts.suggest || opts.is_bot) && opts.target.self) {
    err = "--suggest and --bot require a non-self target user";
    return false;
  }
  if (opts.is_public && (opts.is_bot || opts.suggest)) {
    err = "--public is only supported when setting your own profile photo";
    return false;
  }
  if (opts.suggest && opts.photo.clear) {
    err = "Cannot combine --suggest and --clear";
    return false;
  }
  if ((opts.is_bot || opts.suggest) &&
      opts.photo.kind == payloads::ChatPhotoKind::Previous) {
    err = "--previous is only supported when setting your own profile photo";
    return false;
  }
  return true;
}

struct RmPhotoParseState {
  bool saw_user_flag{false};
  bool saw_current_flag{false};
  bool end_of_options{false};
};

[[nodiscard]] bool
parse_rm_photo_target_flag(const std::vector<std::string> &args, size_t &index,
                           UserRemovePhotoOptions &opts,
                           RmPhotoParseState &state, std::string &err) {
  if (state.saw_user_flag) {
    err = "Cannot combine multiple target flags (--user/--bot)";
    return false;
  }
  state.saw_user_flag = true;
  const std::string &arg = args[index];
  const bool is_bot = (arg == "--bot" || arg.starts_with("--bot="));
  auto raw = admin_detail::extract_flag_value(args, index,
                                              is_bot ? "--bot" : "--user");
  if (!raw || !parse_user_target_token(*raw, opts.target, err)) {
    if (!raw) {
      err = raw.error();
    }
    return false;
  }
  if (is_bot && opts.target.self) {
    err = "--bot requires a bot user_id or @username, not 'me'";
    return false;
  }
  if (opts.target.self) {
    opts.current = true;
  } else {
    opts.has_target = true;
    opts.is_bot = is_bot;
  }
  return true;
}

[[nodiscard]] bool
finalize_user_rm_photo_args(const std::vector<std::string> &pos,
                            const RmPhotoParseState &state,
                            UserRemovePhotoOptions &opts, std::string &err) {
  const int modes = (opts.current ? 1 : 0) + (opts.is_public ? 1 : 0) +
                    (opts.has_target ? 1 : 0);
  if (modes > 1 || (state.saw_current_flag && state.saw_user_flag)) {
    err = "Cannot combine --current, --public, --user, or --bot";
    return false;
  }
  if (modes == 0 && pos.size() == 1 &&
      (str::iequals_ascii(pos[0], "me") ||
       str::iequals_ascii(pos[0], "self"))) {
    opts.current = true;
    return true;
  }
  if (modes > 0 && !pos.empty()) {
    err = "Unexpected positional photo ID when using --current, --public, "
          "--user, or --bot";
    return false;
  }
  for (const auto &token : pos) {
    if (auto r = admin_detail::append_csv_int64_tokens(token, opts.photo_ids,
                                                       "photo ID", false);
        !r) {
      err = r.error();
      return false;
    }
  }
  if (modes == 0 && opts.photo_ids.empty()) {
    err = "Usage: grm user rm-photo [--current|--public] [--user <target>] "
          "[--bot <target>] [me|self|<photo_id...>]";
    return false;
  }
  return true;
}

[[nodiscard]] bool
finalize_chat_set_photo_args(const std::vector<std::string> &pos,
                             ChatSetPhotoOptions &opts, std::string &err) {
  if (pos.empty()) {
    err =
        "Usage: grm chat set-photo [--animation|--static] [--timestamp <sec>] "
        "[--previous <id>] [--custom-emoji-id <id>] [--sticker <set:id>] "
        "[--bg-color <hex>] [--suggest] [--clear|--delete] "
        "<chat_id|@username> [<file>]";
    return false;
  }
  if (!parse_chat_target_token(pos[0], opts, err)) {
    return false;
  }
  if (has_non_file_photo_source(opts.photo)) {
    if (pos.size() > 1) {
      err = "Unexpected extra argument: " + pos[1];
      return false;
    }
  } else {
    if (pos.size() < 2) {
      err = "Missing photo file path (or specify --previous, "
            "--custom-emoji-id, --sticker, or --clear)";
      return false;
    }
    if (pos.size() > 2) {
      err = "Unexpected extra argument: " + pos[2];
      return false;
    }
    opts.photo.file_path = pos[1];
  }
  if (!finalize_photo_source_options(opts.photo, err)) {
    return false;
  }
  if (opts.suggest && (opts.photo.clear ||
                       opts.photo.kind == payloads::ChatPhotoKind::Previous)) {
    err = opts.photo.clear
              ? "Cannot combine --suggest and --clear"
              : "Cannot reuse a previous profile photo with --suggest";
    return false;
  }
  if (opts.chat_id < 0 && opts.suggest) {
    err = "--suggest is only supported for private user chats";
    return false;
  }
  if (opts.chat_id > 0 &&
      opts.photo.kind == payloads::ChatPhotoKind::Previous) {
    err = "Cannot reuse a previous profile photo for a private chat";
    return false;
  }
  return true;
}

[[nodiscard]] std::string format_id_list_csv(const std::vector<int64_t> &ids) {
  std::string out;
  for (size_t i = 0; i < ids.size(); ++i) {
    if (i > 0) {
      out += ',';
    }
    out += std::to_string(ids[i]);
  }
  return out;
}

struct RmPhotoDryPreview {
  std::vector<fmt::MutationField> details;
  std::string dry_msg;
  std::string payload;
};

[[nodiscard]] RmPhotoDryPreview
build_user_rm_photo_preview(const UserRemovePhotoOptions &opts) {
  RmPhotoDryPreview p;
  if (opts.current) {
    p.details.push_back({"mode", "delete_current", false});
    p.dry_msg = "Would remove current profile photo";
    return p;
  }
  if (opts.is_public) {
    p.details.push_back({"mode", "delete_public", false});
    p.dry_msg = "Would remove public fallback profile photo";
    return p;
  }
  if (opts.has_target) {
    const std::string tlabel = format_user_target_label(opts.target);
    p.details.push_back({"target", tlabel, false});
    p.details.push_back({"mode", opts.is_bot ? "bot" : "personal", false});
    p.dry_msg = std::format("Would remove {} profile photo for {}",
                            opts.is_bot ? "bot" : "personal", tlabel);
    if (opts.target.user_id > 0) {
      payloads::InputChatPhotoOptions clear_opts;
      clear_opts.kind = payloads::ChatPhotoKind::Clear;
      p.payload = opts.is_bot
                      ? payloads::build_set_bot_profile_photo_payload(
                            opts.target.user_id, clear_opts)
                      : payloads::build_set_user_personal_profile_photo_payload(
                            opts.target.user_id, clear_opts);
    }
    return p;
  }
  p.details.push_back({"count", std::to_string(opts.photo_ids.size()), true});
  if (opts.photo_ids.size() == 1) {
    p.details.push_back({"photo_id", std::to_string(opts.photo_ids[0]), false});
    p.payload = payloads::build_delete_profile_photo_payload(opts.photo_ids[0]);
  } else {
    p.details.push_back(
        {"photo_ids", format_id_list_csv(opts.photo_ids), false});
  }
  p.dry_msg =
      std::format("Would delete {} profile photo(s)", opts.photo_ids.size());
  return p;
}

[[nodiscard]] std::expected<int, AdminError>
delete_photo_ids_batch(AdminRuntime &rt, const std::vector<int64_t> &photo_ids,
                       std::vector<fmt::MutationField> details) {
  std::vector<std::string> failures;
  for (const int64_t pid : photo_ids) {
    auto res = admin_detail::send_tdlib_admin(
        rt, "deleteProfilePhoto",
        payloads::build_delete_profile_photo_payload(pid), 20.0,
        std::format("Failed to delete profile photo {}", pid));
    if (!res) {
      if (photo_ids.size() == 1) {
        return std::unexpected(res.error());
      }
      failures.push_back(std::format("{}: {}", pid, res.error().message));
    }
  }
  if (!failures.empty()) {
    const ExitCode code = (failures.size() < photo_ids.size())
                              ? ExitCode::PartialBatch
                              : ExitCode::TdError;
    std::string msg =
        std::format("Deleted {}/{} profile photo(s); failures: ",
                    photo_ids.size() - failures.size(), photo_ids.size());
    for (size_t i = 0; i < failures.size(); ++i) {
      if (i > 0) {
        msg += "; ";
      }
      msg += failures[i];
    }
    return std::unexpected(AdminError{.code = code, .message = std::move(msg)});
  }
  admin_detail::emit_mutation(
      admin_detail::runtime_options(rt), "user.rm_photo",
      std::format("Deleted {} profile photo(s)", photo_ids.size()),
      std::move(details), false);
  return 0;
}

[[nodiscard]] std::expected<JsonValue, AdminError>
fetch_target_chat_json(AdminRuntime &rt, const ChatSetPhotoOptions &opts) {
  if (opts.chat_id != 0) {
    if (rt.ensure_chat_loaded) {
      rt.ensure_chat_loaded(opts.chat_id);
    }
    return admin_detail::send_tdlib_admin(
        rt, "getChat", payloads::build_get_chat_payload(opts.chat_id), 10.0,
        "Failed to inspect target chat");
  }
  return admin_detail::send_tdlib_admin(
      rt, "searchPublicChat",
      payloads::build_search_public_chat_payload(opts.username), 10.0,
      std::format("Failed to resolve chat '{}'", opts.username));
}

[[nodiscard]] std::expected<int, AdminError>
dispatch_group_chat_photo(AdminRuntime &rt, std::string_view action,
                          int64_t chat_id, std::string_view chat_type,
                          const ChatSetPhotoOptions &opts,
                          const payloads::InputChatPhotoOptions &photo_opts,
                          std::vector<fmt::MutationField> details) {
  if (opts.suggest) {
    return std::unexpected(AdminError{
        .code = ExitCode::Usage,
        .message = "--suggest is only supported for private user chats",
    });
  }
  details.push_back({"chat_type", std::string(chat_type), false});
  auto res = admin_detail::send_tdlib_admin(
      rt, "setChatPhoto",
      payloads::build_set_chat_photo_payload(chat_id, photo_opts), 30.0,
      opts.photo.clear ? "Failed to remove chat photo"
                       : "Failed to set chat photo");
  if (!res) {
    return std::unexpected(res.error());
  }
  admin_detail::emit_mutation(
      admin_detail::runtime_options(rt), action,
      opts.photo.clear ? std::format("Removed photo for chat {}", chat_id)
                       : std::format("Updated photo for chat {}", chat_id),
      std::move(details), false);
  return 0;
}

[[nodiscard]] std::string build_chat_set_photo_preview(
    const ChatSetPhotoOptions &opts,
    const payloads::InputChatPhotoOptions &photo_opts) {
  if (opts.chat_id < 0) {
    return payloads::build_set_chat_photo_payload(opts.chat_id, photo_opts);
  }
  if (opts.chat_id > 0) {
    return opts.suggest
               ? payloads::build_suggest_user_profile_photo_payload(
                     opts.chat_id, photo_opts)
               : payloads::build_set_user_personal_profile_photo_payload(
                     opts.chat_id, photo_opts);
  }
  return {};
}

[[nodiscard]] std::expected<int, AdminError> dispatch_resolved_chat_photo(
    AdminRuntime &rt, std::string_view action, const ChatSetPhotoOptions &opts,
    const JsonValue &chat_json,
    const payloads::InputChatPhotoOptions &photo_payload_opts,
    std::vector<fmt::MutationField> details) {
  const int64_t resolved_chat_id =
      chat_json.get_int("id").value_or(opts.chat_id);
  if (opts.chat_id == 0 && resolved_chat_id != 0) {
    details.insert(details.begin(),
                   {"chat_id", std::to_string(resolved_chat_id), true});
  }
  const auto type_obj = chat_json.get_object("type");
  const std::string chat_type =
      type_obj ? type_obj->get_type().value_or("") : "";
  if (chat_type == "chatTypeBasicGroup" || chat_type == "chatTypeSupergroup") {
    return dispatch_group_chat_photo(rt, action, resolved_chat_id, chat_type,
                                     opts, photo_payload_opts,
                                     std::move(details));
  }
  if (chat_type == "chatTypePrivate" && type_obj) {
    const int64_t user_id = type_obj->get_int("user_id").value_or(0);
    if (user_id <= 0) {
      return std::unexpected(AdminError{
          .code = ExitCode::TdError,
          .message = "Private chat is missing user_id",
      });
    }
    details.push_back({"chat_type", chat_type, false});
    details.push_back({"user_id", std::to_string(user_id), true});
    return dispatch_target_user_photo(rt, {
                                              .action = action,
                                              .user_id = user_id,
                                              .explicit_bot = false,
                                              .suggest = opts.suggest,
                                              .is_public = false,
                                              .is_clear = opts.photo.clear,
                                              .photo_opts = photo_payload_opts,
                                              .details = std::move(details),
                                          });
  }
  if (chat_type == "chatTypeSecret") {
    return std::unexpected(AdminError{
        .code = ExitCode::Usage,
        .message = "Secret chats do not support changing chat photos",
    });
  }
  return std::unexpected(AdminError{
      .code = ExitCode::TdError,
      .message =
          std::format("Unsupported or missing chat type '{}'", chat_type),
  });
}

std::vector<fmt::MutationField>
build_user_set_photo_details(const UserSetPhotoOptions &opts,
                             const std::string &target_label) {
  std::vector<fmt::MutationField> details = {
      {"target", target_label, false},
      {"mode", std::string(user_set_photo_mode(opts)), false},
  };
  if ((opts.target.self && !opts.photo.clear) || opts.is_public) {
    details.push_back({"is_public", opts.is_public ? "true" : "false", true});
  }
  append_photo_source_details(opts.photo, details);
  return details;
}

std::expected<int, AdminError>
dispatch_user_set_photo(AdminRuntime &rt, const UserSetPhotoOptions &opts,
                        const payloads::InputChatPhotoOptions &photo_opts,
                        std::vector<fmt::MutationField> details) {
  if (opts.target.self) {
    return dispatch_self_photo(rt, "user.set_photo", photo_opts, opts.is_public,
                               opts.photo.clear, std::move(details));
  }
  auto uid_res = resolve_user_target_id(rt, opts.target);
  if (!uid_res) {
    return std::unexpected(uid_res.error());
  }
  details.push_back({"user_id", std::to_string(*uid_res), true});
  return dispatch_target_user_photo(rt, {
                                            .action = "user.set_photo",
                                            .user_id = *uid_res,
                                            .explicit_bot = opts.is_bot,
                                            .suggest = opts.suggest,
                                            .is_public = opts.is_public,
                                            .is_clear = opts.photo.clear,
                                            .photo_opts = photo_opts,
                                            .details = std::move(details),
                                        });
}

std::expected<int, AdminError>
dispatch_user_rm_photo_target(AdminRuntime &rt,
                              const UserRemovePhotoOptions &opts,
                              std::vector<fmt::MutationField> details) {
  auto uid_res = resolve_user_target_id(rt, opts.target);
  if (!uid_res) {
    return std::unexpected(uid_res.error());
  }
  details.push_back({"user_id", std::to_string(*uid_res), true});
  payloads::InputChatPhotoOptions clear_opts;
  clear_opts.kind = payloads::ChatPhotoKind::Clear;
  return dispatch_target_user_photo(rt, {
                                            .action = "user.rm_photo",
                                            .user_id = *uid_res,
                                            .explicit_bot = opts.is_bot,
                                            .suggest = false,
                                            .is_public = false,
                                            .is_clear = true,
                                            .photo_opts = clear_opts,
                                            .details = std::move(details),
                                        });
}

struct SelectedChatPhoto {
  int32_t file_id{0};
  int32_t width{0};
  int32_t height{0};
  std::string photo_id;
  std::string variant{"big"};
};

[[nodiscard]] std::optional<JsonValue>
fetch_full_chat_photo_object(const AdminRuntime &rt,
                             const JsonValue &chat_json) {
  const auto type_obj = chat_json.get_object("type");
  if (!type_obj) {
    return std::nullopt;
  }
  const std::string ctype = type_obj->get_type().value_or("");
  std::expected<JsonValue, std::string> full_res =
      std::unexpected(std::string("unsupported"));
  if (ctype == "chatTypeSupergroup") {
    const int64_t sid = type_obj->get_int("supergroup_id").value_or(0);
    if (sid > 0) {
      full_res = admin_detail::send_tdlib_raw(
          rt, "getSupergroupFullInfo",
          payloads::build_get_supergroup_full_info_payload(sid), 10.0);
    }
  } else if (ctype == "chatTypeBasicGroup") {
    const int64_t bid = type_obj->get_int("basic_group_id").value_or(0);
    if (bid > 0) {
      full_res = admin_detail::send_tdlib_raw(
          rt, "getBasicGroupFullInfo",
          payloads::build_get_basic_group_full_info_payload(bid), 10.0);
    }
  } else if (ctype == "chatTypePrivate") {
    const int64_t uid = type_obj->get_int("user_id").value_or(0);
    if (uid > 0) {
      full_res = admin_detail::send_tdlib_raw(
          rt, "getUserFullInfo",
          payloads::build_get_user_full_info_payload(uid), 10.0);
    }
  }
  if (!full_res || full_res->get_type().value_or("") == "error") {
    return std::nullopt;
  }
  return full_res->get_object("photo");
}

[[nodiscard]] SelectedChatPhoto
select_chat_photo_file(const JsonValue &chat_json,
                       const std::optional<JsonValue> &full_photo,
                       ChatPhotoVariant variant) {
  SelectedChatPhoto out;
  if (full_photo) {
    if (auto sid = full_photo->get_string("id"); sid && !sid->empty()) {
      out.photo_id = *sid;
    } else if (auto nid = full_photo->get_int("id"); nid && *nid != 0) {
      out.photo_id = std::to_string(*nid);
    }
  }

  const auto chat_photo = chat_json.get_object("photo");
  if (variant == ChatPhotoVariant::Small) {
    out.variant = "small";
    if (chat_photo) {
      if (const auto sm = chat_photo->get_object("small")) {
        out.file_id = static_cast<int32_t>(sm->get_int("id").value_or(0));
      }
    }
    if (full_photo) {
      int64_t smallest_area = std::numeric_limits<int64_t>::max();
      for (const auto &sz : full_photo->get_array("sizes")) {
        const auto pf = sz.get_object("photo");
        const int32_t fid =
            pf ? static_cast<int32_t>(pf->get_int("id").value_or(0)) : 0;
        const int32_t w = static_cast<int32_t>(sz.get_int("width").value_or(0));
        const int32_t h =
            static_cast<int32_t>(sz.get_int("height").value_or(0));
        if (out.file_id > 0 && fid == out.file_id) {
          out.width = w;
          out.height = h;
          break;
        }
        if (out.file_id <= 0 && fid > 0) {
          const int64_t area = static_cast<int64_t>(w) * h;
          if (area < smallest_area) {
            smallest_area = area;
            out.file_id = fid;
            out.width = w;
            out.height = h;
          }
        }
      }
    }
    return out;
  }

  out.variant = "big";
  if (full_photo) {
    int64_t best_area = -1;
    for (const auto &sz : full_photo->get_array("sizes")) {
      const auto pf = sz.get_object("photo");
      const int32_t fid =
          pf ? static_cast<int32_t>(pf->get_int("id").value_or(0)) : 0;
      if (fid <= 0) {
        continue;
      }
      const int32_t w = static_cast<int32_t>(sz.get_int("width").value_or(0));
      const int32_t h = static_cast<int32_t>(sz.get_int("height").value_or(0));
      const int64_t area = static_cast<int64_t>(w) * h;
      if (area >= best_area) {
        best_area = area;
        out.file_id = fid;
        out.width = w;
        out.height = h;
      }
    }
  }
  if (out.file_id <= 0 && chat_photo) {
    if (const auto bg = chat_photo->get_object("big")) {
      out.file_id = static_cast<int32_t>(bg->get_int("id").value_or(0));
    }
    if (out.file_id <= 0) {
      if (const auto sm = chat_photo->get_object("small")) {
        out.file_id = static_cast<int32_t>(sm->get_int("id").value_or(0));
      }
    }
  }
  return out;
}

[[nodiscard]] std::expected<std::filesystem::path, AdminError>
resolve_chat_photo_destination(const AdminRuntime &rt, int64_t chat_id,
                               std::string_view requested_output,
                               const std::filesystem::path &td_local_path) {
  std::string ext = td_local_path.extension().string();
  if (ext.empty()) {
    ext = ".jpg";
  }
  const std::string default_name = std::format("chat_{}_photo{}", chat_id, ext);

  std::filesystem::path dest;
  bool treat_as_dir = false;
  if (requested_output.empty()) {
    const std::filesystem::path &cwd =
        admin_detail::runtime_options(rt).client_cwd;
    if (!cwd.empty()) {
      if (!cwd.is_absolute()) {
        return std::unexpected(AdminError{
            .code = ExitCode::Usage,
            .message = std::format("Daemon client CWD must be absolute: '{}'",
                                   cwd.string()),
        });
      }
      dest = cwd;
    } else {
      dest = ".";
    }
    treat_as_dir = true;
  } else {
    auto resolved = resolve_photo_file_for_runtime(rt, requested_output);
    if (!resolved) {
      return std::unexpected(resolved.error());
    }
    dest = std::filesystem::path(*resolved);
    std::error_code ec;
    treat_as_dir = requested_output.ends_with('/') ||
                   requested_output.ends_with('\\') ||
                   std::filesystem::is_directory(dest, ec);
  }

  if (treat_as_dir) {
    dest /= default_name;
  }
  std::error_code ec;
  const auto parent = dest.parent_path();
  if (!parent.empty() && !std::filesystem::exists(parent, ec)) {
    if (!std::filesystem::create_directories(parent, ec) && ec) {
      return std::unexpected(AdminError{
          .code = ExitCode::Error,
          .message = std::format("Failed to create output directory '{}': {}",
                                 parent.string(), ec.message()),
      });
    }
  }
  return dest;
}

} // namespace

bool parse_photo_source_flag(const std::vector<std::string> &args,
                             size_t &index, PhotoSourceOptions &opts,
                             bool &handled, std::string &err) {
  handled = false;
  const std::string &arg = args[index];
  if (arg == "--animation") {
    handled = true;
    opts.force_animation = true;
    return true;
  }
  if (arg == "--static") {
    handled = true;
    opts.force_static = true;
    return true;
  }
  if (arg == "--clear" || arg == "--delete") {
    handled = true;
    opts.clear = true;
    return true;
  }
  return parse_photo_value_flag(args, index, opts, handled, err);
}

bool has_non_file_photo_source(const PhotoSourceOptions &p) {
  return p.clear || p.previous_photo_id != 0 || p.custom_emoji_id != 0 ||
         p.sticker_id != 0;
}

bool finalize_photo_source_options(PhotoSourceOptions &opts, std::string &err) {
  if (opts.force_static && opts.force_animation) {
    err = "Cannot specify both --static and --animation";
    return false;
  }
  const int count =
      (opts.clear ? 1 : 0) + (opts.previous_photo_id != 0 ? 1 : 0) +
      (opts.custom_emoji_id != 0 ? 1 : 0) + (opts.sticker_id != 0 ? 1 : 0) +
      (!opts.file_path.empty() ? 1 : 0);
  if (count == 0) {
    err = "Missing photo source: provide <file>, --previous, "
          "--custom-emoji-id, --sticker, or --clear";
    return false;
  }
  if (count > 1) {
    err = "Cannot combine multiple photo sources (<file>, --previous, "
          "--custom-emoji-id, --sticker, --clear)";
    return false;
  }
  if (opts.clear || opts.previous_photo_id != 0) {
    if (opts.force_static || opts.force_animation || opts.has_timestamp ||
        opts.has_bg_color) {
      err = std::format("{} cannot be combined with --static, --animation, "
                        "--timestamp, or --bg-color",
                        opts.clear ? "--clear" : "--previous");
      return false;
    }
    opts.kind = opts.clear ? payloads::ChatPhotoKind::Clear
                           : payloads::ChatPhotoKind::Previous;
    return true;
  }
  if (opts.custom_emoji_id != 0 || opts.sticker_id != 0) {
    if (opts.force_static || opts.force_animation || opts.has_timestamp) {
      err = "Sticker/custom-emoji photo cannot be combined with --static, "
            "--animation, or --timestamp";
      return false;
    }
    opts.kind = payloads::ChatPhotoKind::Sticker;
    return true;
  }
  return validate_file_photo_source(opts, err);
}

std::expected<std::string, AdminError>
resolve_photo_file_for_runtime(const AdminRuntime &rt,
                               std::string_view raw_path) {
  if (raw_path.empty()) {
    return std::string{};
  }
  const std::filesystem::path p(raw_path);
  const std::filesystem::path &cwd =
      admin_detail::runtime_options(rt).client_cwd;
  if (p.is_relative() && !cwd.empty()) {
    if (!cwd.is_absolute()) {
      return std::unexpected(AdminError{
          .code = ExitCode::Usage,
          .message = std::format("Daemon client CWD must be absolute: '{}'",
                                 cwd.string()),
      });
    }
    return (cwd / p).lexically_normal().string();
  }
  return std::string(raw_path);
}

std::expected<void, AdminError>
validate_local_photo_file(std::string_view file_path) {
  std::error_code ec;
  const std::filesystem::path p(file_path);
  if (!std::filesystem::exists(p, ec) || ec) {
    return std::unexpected(AdminError{
        .code = ExitCode::Usage,
        .message = std::format("Photo file not found: {}", file_path),
    });
  }
  if (!std::filesystem::is_regular_file(p, ec) || ec) {
    return std::unexpected(AdminError{
        .code = ExitCode::Usage,
        .message =
            std::format("Photo path is not a regular file: {}", file_path),
    });
  }
  return {};
}

void append_photo_source_details(const PhotoSourceOptions &photo,
                                 std::vector<fmt::MutationField> &details) {
  const auto resolved =
      payloads::resolve_chat_photo_kind(photo.to_payload_options());
  details.push_back(
      {"photo_kind", std::string(photo_kind_label(resolved)), false});
  if (!photo.file_path.empty()) {
    details.push_back({"file", photo.file_path, false});
  }
  if (resolved == payloads::ChatPhotoKind::Animation) {
    details.push_back(
        {"timestamp", std::format("{}", photo.main_frame_timestamp), true});
  }
  if (photo.previous_photo_id != 0) {
    details.push_back(
        {"previous_photo_id", std::to_string(photo.previous_photo_id), true});
  }
  if (photo.custom_emoji_id != 0) {
    details.push_back(
        {"custom_emoji_id", std::to_string(photo.custom_emoji_id), true});
  }
  if (photo.sticker_set_id != 0 && photo.sticker_id != 0) {
    details.push_back(
        {"sticker_set_id", std::to_string(photo.sticker_set_id), true});
    details.push_back({"sticker_id", std::to_string(photo.sticker_id), true});
  }
  if (resolved == payloads::ChatPhotoKind::Sticker) {
    details.push_back(
        {"bg_color", std::format("#{:06X}", photo.bg_color), false});
  }
}

bool parse_user_target_token(std::string_view token, UserTargetOptions &out,
                             std::string &err) {
  out = {};
  if (token.empty()) {
    err = "Target user cannot be empty";
    return false;
  }
  if (str::iequals_ascii(token, "me") || str::iequals_ascii(token, "self")) {
    out.self = true;
    return true;
  }
  if (auto uid = parse_int64(token); uid) {
    if (*uid <= 0) {
      err = std::format("Invalid user ID: '{}'", token);
      return false;
    }
    out.user_id = *uid;
    return true;
  }
  std::string uname(token);
  if (uname.starts_with('@')) {
    uname.erase(0, 1);
  }
  if (uname.empty()) {
    err = "Username cannot be empty";
    return false;
  }
  out.username = std::move(uname);
  return true;
}

std::expected<int64_t, AdminError>
resolve_self_user_id(const AdminRuntime &rt, int64_t *out_profile_photo_id) {
  auto me_res = admin_detail::send_tdlib_admin(
      rt, "getMe", payloads::build_get_me_payload(), 10.0,
      "Failed to resolve authenticated user");
  if (!me_res) {
    return std::unexpected(me_res.error());
  }
  const int64_t user_id = me_res->get_int("id").value_or(0);
  if (user_id <= 0) {
    return std::unexpected(AdminError{
        .code = ExitCode::TdError,
        .message = "Resolved authenticated user ID is invalid",
    });
  }
  if (out_profile_photo_id != nullptr) {
    int64_t pid = 0;
    if (auto p_obj = me_res->get_object("profile_photo")) {
      pid = p_obj->get_int("id").value_or(0);
    }
    *out_profile_photo_id = pid;
  }
  return user_id;
}

std::expected<int64_t, AdminError>
resolve_user_id_by_username(const AdminRuntime &rt, std::string_view username) {
  auto chat_res = admin_detail::send_tdlib_admin(
      rt, "searchPublicChat",
      payloads::build_search_public_chat_payload(username), 10.0,
      std::format("Failed to resolve username '{}'", username));
  if (!chat_res) {
    return std::unexpected(chat_res.error());
  }
  const auto chat_type = chat_res->get_object("type");
  if (!chat_type || chat_type->get_type().value_or("") != "chatTypePrivate") {
    return std::unexpected(AdminError{
        .code = ExitCode::Usage,
        .message = std::format("'{}' is not a private user account", username),
    });
  }
  const int64_t user_id = chat_type->get_int("user_id").value_or(0);
  if (user_id <= 0) {
    return std::unexpected(AdminError{
        .code = ExitCode::TdError,
        .message = "Resolved user ID is invalid",
    });
  }
  return user_id;
}

std::expected<int64_t, AdminError>
resolve_user_target_id(const AdminRuntime &rt,
                       const UserTargetOptions &target) {
  if (target.self) {
    return resolve_self_user_id(rt);
  }
  if (target.user_id > 0) {
    return target.user_id;
  }
  return resolve_user_id_by_username(rt, target.username);
}

bool parse_user_set_photo_args(const std::vector<std::string> &args,
                               UserSetPhotoOptions &opts, std::string &err) {
  opts = UserSetPhotoOptions{};
  std::vector<std::string> pos;
  size_t literal_pos_start = std::string::npos;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (literal_pos_start == std::string::npos && arg == "--") {
      literal_pos_start = pos.size();
      continue;
    }
    if (literal_pos_start == std::string::npos) {
      bool handled = false;
      if (!parse_photo_source_flag(args, i, opts.photo, handled, err)) {
        return false;
      }
      if (handled) {
        continue;
      }
      if (arg == "--user" || arg.starts_with("--user=") || arg == "--bot" ||
          arg.starts_with("--bot=")) {
        if (!parse_user_target_flag(args, i, opts, err)) {
          return false;
        }
        continue;
      }
      if (arg == "--public" || arg == "--suggest") {
        (arg == "--public" ? opts.is_public : opts.suggest) = true;
        continue;
      }
      if (admin_detail::is_flag_token(arg)) {
        err = "Unknown option: " + arg;
        return false;
      }
    }
    pos.push_back(arg);
  }
  return assign_user_set_photo_positionals(pos, literal_pos_start, opts, err) &&
         finalize_photo_source_options(opts.photo, err) &&
         validate_user_set_photo_semantics(opts, err);
}

bool parse_user_rm_photo_args(const std::vector<std::string> &args,
                              UserRemovePhotoOptions &opts, std::string &err) {
  opts = UserRemovePhotoOptions{};
  std::vector<std::string> pos;
  RmPhotoParseState state;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (!state.end_of_options && arg == "--") {
      state.end_of_options = true;
      continue;
    }
    if (!state.end_of_options) {
      if (arg == "--current") {
        state.saw_current_flag = true;
        opts.current = true;
        continue;
      }
      if (arg == "--public") {
        opts.is_public = true;
        continue;
      }
      if (arg == "--user" || arg.starts_with("--user=") || arg == "--bot" ||
          arg.starts_with("--bot=")) {
        if (!parse_rm_photo_target_flag(args, i, opts, state, err)) {
          return false;
        }
        continue;
      }
      if (admin_detail::is_flag_token(arg)) {
        err = "Unknown option: " + arg;
        return false;
      }
    }
    pos.push_back(arg);
  }
  return finalize_user_rm_photo_args(pos, state, opts, err);
}

bool parse_chat_set_photo_args(const std::vector<std::string> &args,
                               ChatSetPhotoOptions &opts, std::string &err) {
  opts = ChatSetPhotoOptions{};
  std::vector<std::string> pos;
  bool end_of_options = false;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options) {
      bool handled = false;
      if (!parse_photo_source_flag(args, i, opts.photo, handled, err)) {
        return false;
      }
      if (handled) {
        continue;
      }
      if (arg == "--suggest") {
        opts.suggest = true;
        continue;
      }
      if (admin_detail::is_flag_token(arg)) {
        err = "Unknown option: " + arg;
        return false;
      }
    }
    pos.push_back(arg);
  }
  return finalize_chat_set_photo_args(pos, opts, err);
}

bool parse_chat_rm_photo_args(const std::vector<std::string> &args,
                              ChatSetPhotoOptions &opts, std::string &err) {
  opts = ChatSetPhotoOptions{};
  std::vector<std::string> pos;
  bool end_of_options = false;
  for (const auto &arg : args) {
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    }
    pos.push_back(arg);
  }
  if (pos.size() != 1) {
    err = "Usage: grm chat rm-photo <chat_id|@username>";
    return false;
  }
  if (!parse_chat_target_token(pos[0], opts, err)) {
    return false;
  }
  opts.photo.clear = true;
  opts.photo.kind = payloads::ChatPhotoKind::Clear;
  return true;
}

std::expected<int, AdminError>
execute_user_set_photo(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "user", "set-photo");
    return 0;
  }
  UserSetPhotoOptions opts;
  std::string err;
  if (!parse_user_set_photo_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  const std::string target_label = format_user_target_label(opts.target);
  std::vector<fmt::MutationField> details =
      build_user_set_photo_details(opts, target_label);
  auto resolved_file = resolve_photo_file_for_runtime(rt, opts.photo.file_path);
  if (!resolved_file) {
    return std::unexpected(resolved_file.error());
  }
  const payloads::InputChatPhotoOptions photo_payload_opts =
      opts.photo.to_payload_options(*resolved_file);
  const std::string dry_msg =
      opts.photo.clear
          ? std::format("Would clear profile photo for {}", target_label)
          : std::format("Would {} profile photo for {}",
                        opts.suggest ? "suggest" : "set", target_label);
  if (admin_detail::maybe_emit_dry_run(
          rt, "user.set_photo", dry_msg, details,
          build_user_set_photo_preview(opts, photo_payload_opts))) {
    return 0;
  }
  if (!resolved_file->empty()) {
    if (auto valid = validate_local_photo_file(*resolved_file); !valid) {
      return std::unexpected(valid.error());
    }
  }
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  return dispatch_user_set_photo(rt, opts, photo_payload_opts,
                                 std::move(details));
}

std::expected<int, AdminError>
execute_user_rm_photo(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "user", "rm-photo");
    return 0;
  }
  UserRemovePhotoOptions opts;
  std::string err;
  if (!parse_user_rm_photo_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  RmPhotoDryPreview preview = build_user_rm_photo_preview(opts);
  if (admin_detail::maybe_emit_dry_run(rt, "user.rm_photo",
                                       std::move(preview.dry_msg),
                                       preview.details, preview.payload)) {
    return 0;
  }
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  if (opts.current) {
    return delete_current_profile_photo(rt, "user.rm_photo",
                                        std::move(preview.details));
  }
  if (opts.is_public) {
    return delete_public_profile_photo(rt, "user.rm_photo",
                                       std::move(preview.details));
  }
  if (opts.has_target) {
    return dispatch_user_rm_photo_target(rt, opts, std::move(preview.details));
  }
  return delete_photo_ids_batch(rt, opts.photo_ids, std::move(preview.details));
}

std::expected<int, AdminError>
execute_chat_set_photo(AdminRuntime &rt, const ChatSetPhotoOptions &opts,
                       bool is_rm_cmd) {
  const std::string_view action =
      is_rm_cmd ? "chat.rm_photo" : "chat.set_photo";
  const std::string target_label =
      opts.chat_id != 0 ? std::to_string(opts.chat_id) : "@" + opts.username;
  std::vector<fmt::MutationField> details;
  details.push_back(
      opts.chat_id != 0
          ? fmt::MutationField{"chat_id", std::to_string(opts.chat_id), true}
          : fmt::MutationField{"username", "@" + opts.username, false});
  if (opts.suggest) {
    details.push_back({"suggest", "true", true});
  }
  append_photo_source_details(opts.photo, details);

  auto resolved_file = resolve_photo_file_for_runtime(rt, opts.photo.file_path);
  if (!resolved_file) {
    return std::unexpected(resolved_file.error());
  }
  const payloads::InputChatPhotoOptions photo_payload_opts =
      opts.photo.to_payload_options(*resolved_file);
  const std::string dry_msg =
      opts.photo.clear
          ? std::format("Would remove photo for chat {}", target_label)
          : std::format("Would {} photo for chat {}",
                        opts.suggest ? "suggest" : "set", target_label);
  if (admin_detail::maybe_emit_dry_run(
          rt, action, dry_msg, details,
          build_chat_set_photo_preview(opts, photo_payload_opts))) {
    return 0;
  }
  if (!resolved_file->empty()) {
    if (auto valid = validate_local_photo_file(*resolved_file); !valid) {
      return std::unexpected(valid.error());
    }
  }
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  auto chat_res = fetch_target_chat_json(rt, opts);
  if (!chat_res) {
    return std::unexpected(chat_res.error());
  }
  return dispatch_resolved_chat_photo(rt, action, opts, *chat_res,
                                      photo_payload_opts, std::move(details));
}

bool parse_chat_get_photo_args(const std::vector<std::string> &args,
                               ChatGetPhotoOptions &opts, std::string &err) {
  opts = ChatGetPhotoOptions{};
  bool saw_small = false;
  bool saw_big = false;
  bool end_of_options = false;
  std::vector<std::string> pos;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && (arg == "-o" || arg == "--output")) {
      if (i + 1 >= args.size()) {
        err = "Missing value for " + arg;
        return false;
      }
      opts.output_path = args[++i];
      if (opts.output_path.empty()) {
        err = "Output path cannot be empty";
        return false;
      }
      continue;
    }
    if (!end_of_options && arg.starts_with("--output=")) {
      opts.output_path = arg.substr(9);
      if (opts.output_path.empty()) {
        err = "Output path cannot be empty";
        return false;
      }
      continue;
    }
    if (!end_of_options && arg == "--small") {
      saw_small = true;
      continue;
    }
    if (!end_of_options && arg == "--big") {
      saw_big = true;
      continue;
    }
    if (!end_of_options && admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    }
    pos.push_back(arg);
  }

  if (saw_small && saw_big) {
    err = "Cannot specify both --small and --big";
    return false;
  }
  if (saw_small) {
    opts.variant = ChatPhotoVariant::Small;
  } else if (saw_big) {
    opts.variant = ChatPhotoVariant::Big;
  } else {
    opts.variant = ChatPhotoVariant::Default;
  }
  if (pos.size() != 1) {
    err = "Usage: grm chat get-photo [-o|--output <path>] [--small|--big] "
          "<chat_id|@username>";
    return false;
  }
  if (auto cid = parse_int64(pos[0]); cid) {
    if (*cid == 0) {
      err = std::format("Invalid chat ID: '{}'", pos[0]);
      return false;
    }
    opts.chat_id = *cid;
    return true;
  }
  if (pos[0].starts_with('@') && pos[0].size() > 1) {
    opts.username = pos[0].substr(1);
    return true;
  }
  err = std::format("Invalid chat ID: '{}'", pos[0]);
  return false;
}

std::expected<int, AdminError>
execute_chat_get_photo(AdminRuntime &rt, const ChatGetPhotoOptions &opts) {
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }

  ChatSetPhotoOptions lookup;
  lookup.chat_id = opts.chat_id;
  lookup.username = opts.username;
  auto chat_res = fetch_target_chat_json(rt, lookup);
  if (!chat_res) {
    return std::unexpected(chat_res.error());
  }
  const int64_t resolved_chat_id =
      chat_res->get_int("id").value_or(opts.chat_id);
  const auto full_photo = fetch_full_chat_photo_object(rt, *chat_res);
  const SelectedChatPhoto sel =
      select_chat_photo_file(*chat_res, full_photo, opts.variant);
  if (sel.file_id <= 0) {
    return std::unexpected(AdminError{
        .code = ExitCode::TdError,
        .message = std::format("Chat {} has no active photo", resolved_chat_id),
    });
  }

  auto dl_payload = Downloader::build_download_file_payload(sel.file_id, 32);
  if (!dl_payload) {
    return std::unexpected(
        AdminError{.code = ExitCode::TdError, .message = dl_payload.error()});
  }
  auto dl_res = admin_detail::send_tdlib_admin(
      rt, "downloadFile", *dl_payload, 120.0, "Failed to download chat photo");
  if (!dl_res) {
    return std::unexpected(dl_res.error());
  }

  std::string local_path;
  if (const auto local_obj = dl_res->get_object("local")) {
    local_path = local_obj->get_string("path").value_or("");
  }
  std::error_code ec;
  if (local_path.empty() || !std::filesystem::exists(local_path, ec)) {
    return std::unexpected(AdminError{
        .code = ExitCode::TdError,
        .message = std::format("Downloaded chat photo file {} missing local "
                               "path",
                               sel.file_id),
    });
  }

  auto dest_res = resolve_chat_photo_destination(rt, resolved_chat_id,
                                                 opts.output_path, local_path);
  if (!dest_res) {
    return std::unexpected(dest_res.error());
  }

  const auto src_canon = std::filesystem::weakly_canonical(local_path, ec);
  const auto dst_canon = std::filesystem::weakly_canonical(*dest_res, ec);
  if (src_canon != dst_canon) {
    ec.clear();
    if (!std::filesystem::copy_file(
            local_path, *dest_res,
            std::filesystem::copy_options::overwrite_existing, ec)) {
      return std::unexpected(AdminError{
          .code = ExitCode::Error,
          .message = std::format("Failed to copy '{}' to '{}': {}", local_path,
                                 dest_res->string(), ec.message()),
      });
    }
  }

  ec.clear();
  const auto disk_size = std::filesystem::file_size(*dest_res, ec);
  const int64_t byte_size = !ec ? static_cast<int64_t>(disk_size)
                                : dl_res->get_int("size").value_or(0);

  std::vector<fmt::InfoField> fields = {
      {"chat_id", "Chat ID", std::to_string(resolved_chat_id), true},
      {"path", "Path", dest_res->string(), false},
      {"file_id", "File ID", std::to_string(sel.file_id), true},
  };
  if (!sel.photo_id.empty()) {
    fields.push_back({"photo_id", "Photo ID", sel.photo_id, false});
  }
  fields.push_back({"variant", "Variant", sel.variant, false});
  fields.push_back({"width", "Width", std::to_string(sel.width), true});
  fields.push_back({"height", "Height", std::to_string(sel.height), true});
  fields.push_back({"size", "Size", std::to_string(byte_size), true});

  fmt::Formatter::print_key_value(
      fields,
      admin_detail::make_render_options(admin_detail::runtime_options(rt)),
      std::cout);
  return 0;
}

} // namespace grm
