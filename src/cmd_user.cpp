#include "grm/cmd_user.hpp"
#include "grm/json_utils.hpp"
#include "grm/payloads.hpp"
#include "grm/string_utils.hpp"
#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace grm {

namespace {

[[nodiscard]] bool is_flag_token(std::string_view token) noexcept {
  return token.starts_with('-') && !parse_int64(token).has_value();
}

[[nodiscard]] std::expected<int64_t, std::string>
parse_positive_id(std::string_view token, std::string_view label) {
  auto val = parse_int64(token);
  if (!val || *val <= 0) {
    return std::unexpected(std::format("Invalid {}: '{}'", label, token));
  }
  return *val;
}

[[nodiscard]] std::string extract_username(const JsonValue &u) {
  std::string username = u.get_string("username").value_or("");
  if (username.empty()) {
    if (auto usernames_obj = u.get_object("usernames")) {
      username = usernames_obj->get_string("editable_username").value_or("");
      if (username.empty()) {
        const auto active = usernames_obj->get_array("active_usernames");
        if (!active.empty()) {
          username = active[0].as_string().value_or("");
        }
      }
    }
  }
  return username;
}

[[nodiscard]] std::string humanize_user_status(const JsonValue &u) {
  auto st = u.get_object("status");
  if (!st) {
    return "unknown";
  }
  std::string type = st->get_type().value_or("unknown");
  if (type == "userStatusOnline") {
    return "online";
  }
  if (type == "userStatusOffline") {
    const int64_t was_online = st->get_int("was_online").value_or(0);
    return was_online > 0
               ? std::format("last seen {}", fmt::format_iso8601(was_online))
               : "offline";
  }
  if (type == "userStatusRecently") {
    return "recently";
  }
  if (type == "userStatusLastWeek") {
    return "last_week";
  }
  if (type == "userStatusLastMonth") {
    return "last_month";
  }
  if (type == "userStatusEmpty") {
    return "empty";
  }
  return type;
}

[[nodiscard]] fmt::UserItem json_to_user_item(const JsonValue &u) {
  return fmt::UserItem{
      .id = u.get_int("id").value_or(0),
      .first_name = u.get_string("first_name").value_or(""),
      .last_name = u.get_string("last_name").value_or(""),
      .username = extract_username(u),
      .phone_number = u.get_string("phone_number").value_or(""),
      .status = humanize_user_status(u),
  };
}

[[nodiscard]] std::vector<std::string> parse_csv_line(std::string_view line) {
  std::vector<std::string> cells;
  std::string current;
  bool in_quotes = false;
  for (size_t i = 0; i < line.size(); ++i) {
    const char ch = line[i];
    if (in_quotes) {
      if (ch == '"') {
        if (i + 1 < line.size() && line[i + 1] == '"') {
          current.push_back('"');
          ++i;
        } else {
          in_quotes = false;
        }
      } else {
        current.push_back(ch);
      }
    } else if (ch == '"') {
      in_quotes = true;
    } else if (ch == ',') {
      cells.emplace_back(trim(current));
      current.clear();
    } else {
      current.push_back(ch);
    }
  }
  cells.emplace_back(trim(current));
  return cells;
}

[[nodiscard]] std::expected<std::vector<payloads::ImportedContactOptions>,
                            std::string>
parse_contacts_json(std::string_view content) {
  auto parsed = JsonValue::parse(content);
  if (!parsed) {
    return std::unexpected("Invalid contacts JSON: " + parsed.error());
  }
  std::vector<JsonValue> items;
  if (parsed->is_array()) {
    items = parsed->as_array();
  } else if (parsed->is_object()) {
    items = parsed->get_array("contacts");
  } else {
    return std::unexpected(
        "Contacts JSON must be an array or an object with 'contacts'");
  }
  if (items.empty()) {
    return std::unexpected("Contacts JSON contains no entries");
  }

  std::vector<payloads::ImportedContactOptions> out;
  out.reserve(items.size());
  for (size_t idx = 0; idx < items.size(); ++idx) {
    const auto &obj = items[idx];
    if (!obj.is_object()) {
      return std::unexpected(
          std::format("Contact entry {} is not a JSON object", idx));
    }
    payloads::ImportedContactOptions c;
    c.phone_number = obj.get_string("phone_number")
                         .value_or(obj.get_string("phone").value_or(""));
    c.first_name = obj.get_string("first_name")
                       .value_or(obj.get_string("first").value_or(""));
    c.last_name = obj.get_string("last_name")
                      .value_or(obj.get_string("last").value_or(""));
    if (auto note_obj = obj.get_object("note")) {
      c.note = note_obj->get_string("text").value_or("");
    } else {
      c.note = obj.get_string("note").value_or("");
    }
    if (c.phone_number.empty() || c.first_name.empty()) {
      return std::unexpected(std::format(
          "Contact entry {} requires non-empty phone_number and first_name",
          idx));
    }
    out.push_back(std::move(c));
  }
  return out;
}

[[nodiscard]] std::expected<std::vector<payloads::ImportedContactOptions>,
                            std::string>
parse_contacts_csv(std::string_view content) {
  std::vector<payloads::ImportedContactOptions> out;
  size_t pos = 0;
  bool first_row = true;
  while (pos <= content.size()) {
    const size_t nl = content.find('\n', pos);
    std::string_view line = (nl == std::string_view::npos)
                                ? content.substr(pos)
                                : content.substr(pos, nl - pos);
    if (!line.empty() && line.back() == '\r') {
      line.remove_suffix(1);
    }
    const std::string_view trimmed = trim(line);
    if (!trimmed.empty()) {
      const auto cells = parse_csv_line(trimmed);
      if (first_row && cells.size() >= 2 &&
          (str::iequals_ascii(cells[0], "phone") ||
           str::iequals_ascii(cells[0], "phone_number"))) {
        first_row = false;
      } else {
        first_row = false;
        if (cells.size() < 2 || cells[0].empty() || cells[1].empty()) {
          return std::unexpected(
              "CSV contact row requires at least phone_number,first_name");
        }
        out.push_back(payloads::ImportedContactOptions{
            .phone_number = cells[0],
            .first_name = cells[1],
            .last_name = cells.size() >= 3 ? cells[2] : "",
            .note = cells.size() >= 4 ? cells[3] : "",
        });
      }
    }
    if (nl == std::string_view::npos) {
      break;
    }
    pos = nl + 1;
  }
  if (out.empty()) {
    return std::unexpected("Contacts CSV contains no contact rows");
  }
  return out;
}

[[nodiscard]] std::expected<std::string, AdminError>
read_contacts_source(std::string_view file_path) {
  if (file_path.empty() || file_path == "-") {
    std::ostringstream ss;
    ss << std::cin.rdbuf();
    return ss.str();
  }
  std::error_code ec;
  const std::filesystem::path p(file_path);
  if (!std::filesystem::exists(p, ec) || ec) {
    return std::unexpected(AdminError{
        .code = ExitCode::Usage,
        .message = std::format("Contacts file not found: {}", file_path),
    });
  }
  std::ifstream in(p);
  if (!in) {
    return std::unexpected(AdminError{
        .code = ExitCode::Usage,
        .message = std::format("Failed to open contacts file: {}", file_path),
    });
  }
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

[[nodiscard]] std::expected<int, AdminError>
handle_user_contacts(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "user", "contacts");
    return 0;
  }
  if (!args.empty()) {
    return std::unexpected(AdminError{
        .code = ExitCode::Usage,
        .message = "Unexpected argument for 'user contacts': " + args[0],
    });
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  auto res = admin_detail::send_tdlib_admin(
      **client_res, "getContacts", payloads::build_get_contacts_payload(), 10.0,
      "Failed to fetch contacts");
  if (!res) {
    return std::unexpected(res.error());
  }

  std::vector<fmt::UserItem> users;
  for (const auto &uid_val : res->get_array("user_ids")) {
    const auto uid = uid_val.as_int64();
    if (!uid || *uid <= 0) {
      continue;
    }
    auto u_res =
        (*client_res)
            ->send_request("getUser", payloads::build_get_user_payload(*uid),
                           5.0);
    if (u_res && u_res->get_type().value_or("") != "error") {
      users.push_back(json_to_user_item(*u_res));
    } else {
      users.push_back(fmt::UserItem{
          .id = *uid,
          .first_name = std::format("User {}", *uid),
          .last_name = "",
          .username = "",
          .phone_number = "",
          .status = "unknown",
      });
    }
  }

  fmt::Formatter::print_users(users, admin_detail::runtime_options(rt).format,
                              admin_detail::runtime_options(rt).color_mode,
                              std::cout,
                              admin_detail::runtime_options(rt).verbosity >=
                                  log::VerbosityLevel::Verbose,
                              admin_detail::runtime_options(rt).pretty,
                              admin_detail::runtime_options(rt).fields);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_user_add_contact(AdminRuntime &rt,
                        const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "user", "add-contact");
    return 0;
  }
  UserAddContactOptions opts;
  std::string err;
  if (!parse_user_add_contact_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  const bool by_user_id = (opts.user_id > 0);
  const std::string method = by_user_id ? "addContact" : "importContacts";
  const std::string payload =
      by_user_id ? payloads::build_add_contact_payload(
                       opts.user_id, opts.contact, opts.share_phone_number)
                 : payloads::build_import_contacts_payload({opts.contact});

  std::vector<fmt::MutationField> details = {
      {"phone_number", opts.contact.phone_number, false},
      {"first_name", opts.contact.first_name, false},
      {"last_name", opts.contact.last_name, false},
      {"note", opts.contact.note, false},
      {"share_phone_number", opts.share_phone_number ? "true" : "false", true},
  };
  if (by_user_id) {
    details.insert(details.begin(),
                   {"user_id", std::to_string(opts.user_id), true});
  }

  if (admin_detail::runtime_options(rt).dry_run) {
    details.push_back({"payload", payload, true});
    admin_detail::emit_mutation(
        admin_detail::runtime_options(rt), "user.add_contact",
        std::format("Would add contact {} {}", opts.contact.first_name,
                    opts.contact.phone_number),
        std::move(details), true);
    return 0;
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  auto res = admin_detail::send_tdlib_admin(**client_res, method, payload, 15.0,
                                            "Failed to add contact");
  if (!res) {
    return std::unexpected(res.error());
  }
  admin_detail::emit_mutation(
      admin_detail::runtime_options(rt), "user.add_contact",
      std::format("Added contact {} ({})", opts.contact.first_name,
                  opts.contact.phone_number),
      std::move(details), false);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_user_rm_contact(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "user", "rm-contact");
    return 0;
  }
  UserRemoveContactOptions opts;
  std::string err;
  if (!parse_user_rm_contact_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  const std::string payload =
      payloads::build_remove_contacts_payload(opts.user_ids);
  std::vector<fmt::MutationField> details = {
      {"count", std::to_string(opts.user_ids.size()), true},
  };
  if (admin_detail::runtime_options(rt).dry_run) {
    details.push_back({"payload", payload, true});
    admin_detail::emit_mutation(
        admin_detail::runtime_options(rt), "user.rm_contact",
        std::format("Would remove {} contact(s)", opts.user_ids.size()),
        std::move(details), true);
    return 0;
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  auto res =
      admin_detail::send_tdlib_admin(**client_res, "removeContacts", payload,
                                     15.0, "Failed to remove contacts");
  if (!res) {
    return std::unexpected(res.error());
  }
  admin_detail::emit_mutation(
      admin_detail::runtime_options(rt), "user.rm_contact",
      std::format("Removed {} contact(s)", opts.user_ids.size()),
      std::move(details), false);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_user_import_contacts(AdminRuntime &rt,
                            const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "user", "import-contacts");
    return 0;
  }
  UserImportContactsOptions opts;
  std::string err;
  if (!parse_user_import_contacts_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  auto content_res = read_contacts_source(opts.file_path);
  if (!content_res) {
    return std::unexpected(content_res.error());
  }
  ContactImportFormat fmt = ContactImportFormat::Auto;
  if (opts.format_hint == "json") {
    fmt = ContactImportFormat::Json;
  } else if (opts.format_hint == "csv") {
    fmt = ContactImportFormat::Csv;
  } else if (!opts.file_path.empty()) {
    const std::string lower_path = str::to_lower_ascii(opts.file_path);
    if (lower_path.ends_with(".json")) {
      fmt = ContactImportFormat::Json;
    } else if (lower_path.ends_with(".csv")) {
      fmt = ContactImportFormat::Csv;
    }
  }
  auto contacts_res = parse_imported_contacts_content(*content_res, fmt);
  if (!contacts_res) {
    return std::unexpected(AdminError{ExitCode::Usage, contacts_res.error()});
  }

  const std::string payload =
      payloads::build_import_contacts_payload(*contacts_res);
  std::vector<fmt::MutationField> details = {
      {"contact_count", std::to_string(contacts_res->size()), true},
      {"source", opts.file_path.empty() ? "stdin" : opts.file_path, false},
  };
  if (admin_detail::runtime_options(rt).dry_run) {
    details.push_back({"payload", payload, true});
    admin_detail::emit_mutation(
        admin_detail::runtime_options(rt), "user.import_contacts",
        std::format("Would import {} contact(s)", contacts_res->size()),
        std::move(details), true);
    return 0;
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  auto res =
      admin_detail::send_tdlib_admin(**client_res, "importContacts", payload,
                                     20.0, "Failed to import contacts");
  if (!res) {
    return std::unexpected(res.error());
  }

  size_t resolved_count = 0;
  for (const auto &uid : res->get_array("user_ids")) {
    if (uid.as_int64().value_or(0) > 0) {
      ++resolved_count;
    }
  }
  details.push_back({"resolved_count", std::to_string(resolved_count), true});
  admin_detail::emit_mutation(
      admin_detail::runtime_options(rt), "user.import_contacts",
      std::format("Imported {} contact(s) ({} resolved on Telegram)",
                  contacts_res->size(), resolved_count),
      std::move(details), false);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_user_info(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "user", "info");
    return 0;
  }
  UserInfoOptions opts;
  std::string err;
  if (!parse_user_info_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }

  int64_t user_id = opts.user_id;
  if (user_id == 0) {
    const std::string pub_req = std::format(R"({{"username": "{}"}})",
                                            escape_json_string(opts.username));
    auto chat_res = admin_detail::send_tdlib_admin(
        **client_res, "searchPublicChat", pub_req, 10.0,
        std::format("Failed to resolve username '{}'", opts.username));
    if (!chat_res) {
      return std::unexpected(chat_res.error());
    }
    const auto chat_type = chat_res->get_object("type");
    if (!chat_type || chat_type->get_type().value_or("") != "chatTypePrivate") {
      return std::unexpected(AdminError{
          .code = ExitCode::Usage,
          .message =
              std::format("'{}' is not a private user account", opts.username),
      });
    }
    user_id = chat_type->get_int("user_id").value_or(0);
    if (user_id <= 0) {
      return std::unexpected(AdminError{
          .code = ExitCode::TdError,
          .message = "Resolved user ID is invalid",
      });
    }
  }

  auto user_res = admin_detail::send_tdlib_admin(
      **client_res, "getUser", payloads::build_get_user_payload(user_id), 10.0,
      "Failed to fetch user");
  if (!user_res) {
    return std::unexpected(user_res.error());
  }
  auto full_res =
      (*client_res)
          ->send_request("getUserFullInfo",
                         payloads::build_get_user_full_info_payload(user_id),
                         10.0);
  const JsonValue *full_ptr =
      (full_res && full_res->get_type().value_or("") != "error") ? &(*full_res)
                                                                 : nullptr;
  format_user_info_output(*user_res, full_ptr, rt, std::cout);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_user_photos(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "user", "photos");
    return 0;
  }
  UserPhotosOptions opts;
  std::string err;
  if (!parse_user_photos_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  const std::string payload = payloads::build_get_user_profile_photos_payload(
      opts.user_id, opts.offset, opts.limit);
  auto res = admin_detail::send_tdlib_admin(
      **client_res, "getUserProfilePhotos", payload, 10.0,
      "Failed to fetch user profile photos");
  if (!res) {
    return std::unexpected(res.error());
  }
  format_user_photos_output(*res, rt, std::cout);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_user_block_toggle(AdminRuntime &rt, const std::vector<std::string> &args,
                         bool is_block) {
  const std::string_view sub = is_block ? "block" : "unblock";
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "user", sub);
    return 0;
  }
  UserBlockOptions opts;
  std::string err;
  if (!parse_user_block_args(args, opts, is_block, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  const std::string payload =
      payloads::build_set_message_sender_block_list_payload(
          opts.sender_id, is_block, opts.stories_only);
  const std::string action = is_block ? "user.block" : "user.unblock";
  std::string block_list_label = "none";
  if (is_block) {
    block_list_label = opts.stories_only ? "stories" : "main";
  }
  std::vector<fmt::MutationField> details = {
      {"sender_id", std::to_string(opts.sender_id), true},
      {"block_list", block_list_label, false},
  };
  if (admin_detail::runtime_options(rt).dry_run) {
    details.push_back({"payload", payload, true});
    admin_detail::emit_mutation(
        admin_detail::runtime_options(rt), action,
        std::format("Would {} sender {}", sub, opts.sender_id),
        std::move(details), true);
    return 0;
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  auto res = admin_detail::send_tdlib_admin(
      **client_res, "setMessageSenderBlockList", payload, 15.0,
      std::format("Failed to {} sender", sub));
  if (!res) {
    return std::unexpected(res.error());
  }
  admin_detail::emit_mutation(admin_detail::runtime_options(rt), action,
                              std::format("{} sender {}",
                                          is_block ? "Blocked" : "Unblocked",
                                          opts.sender_id),
                              std::move(details), false);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_user_blocked(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "user", "blocked");
    return 0;
  }
  UserBlockedListOptions opts;
  std::string err;
  if (!parse_user_blocked_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  const std::string payload =
      payloads::build_get_blocked_message_senders_payload(
          opts.stories_only, opts.offset, opts.limit);
  auto res = admin_detail::send_tdlib_admin(
      **client_res, "getBlockedMessageSenders", payload, 10.0,
      "Failed to fetch blocked senders");
  if (!res) {
    return std::unexpected(res.error());
  }
  format_blocked_senders_output(*res, rt, std::cout);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_user_saved_tags(AdminRuntime &rt, const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "user", "saved-tags");
    return 0;
  }
  UserSavedTagsOptions opts;
  std::string err;
  if (!parse_user_saved_tags_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  const std::string payload = payloads::build_get_saved_messages_tags_payload(
      opts.saved_messages_topic_id);
  auto res = admin_detail::send_tdlib_admin(
      **client_res, "getSavedMessagesTags", payload, 10.0,
      "Failed to fetch Saved Messages tags");
  if (!res) {
    return std::unexpected(res.error());
  }
  format_saved_tags_output(*res, rt, std::cout);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_user_saved_tag_label(AdminRuntime &rt,
                            const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "user", "saved-tag-label");
    return 0;
  }
  UserSavedTagLabelOptions opts;
  std::string err;
  if (!parse_user_saved_tag_label_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  const std::string payload =
      payloads::build_set_saved_messages_tag_label_payload(
          opts.emoji, opts.custom_emoji_id, opts.label);
  std::vector<fmt::MutationField> details = {
      {"emoji", opts.emoji, false},
      {"custom_emoji_id", std::to_string(opts.custom_emoji_id), true},
      {"label", opts.label, false},
  };
  if (admin_detail::runtime_options(rt).dry_run) {
    details.push_back({"payload", payload, true});
    admin_detail::emit_mutation(
        admin_detail::runtime_options(rt), "user.saved_tag_label",
        opts.label.empty()
            ? "Would clear Saved Messages tag label"
            : std::format("Would set tag label to '{}'", opts.label),
        std::move(details), true);
    return 0;
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  auto res = admin_detail::send_tdlib_admin(
      **client_res, "setSavedMessagesTagLabel", payload, 15.0,
      "Failed to set Saved Messages tag label");
  if (!res) {
    return std::unexpected(res.error());
  }
  admin_detail::emit_mutation(
      admin_detail::runtime_options(rt), "user.saved_tag_label",
      opts.label.empty()
          ? "Cleared Saved Messages tag label"
          : std::format("Set Saved Messages tag label to '{}'", opts.label),
      std::move(details), false);
  return 0;
}

[[nodiscard]] std::expected<int, AdminError>
handle_user_saved_search(AdminRuntime &rt,
                         const std::vector<std::string> &args) {
  if (admin_detail::is_help_arg(args)) {
    admin_detail::invoke_help(rt, "user", "saved-search");
    return 0;
  }
  UserSavedSearchOptions opts;
  std::string err;
  if (!parse_user_saved_search_args(args, opts, err)) {
    return std::unexpected(AdminError{ExitCode::Usage, std::move(err)});
  }

  auto client_res = admin_detail::require_authenticated(rt);
  if (!client_res) {
    return std::unexpected(client_res.error());
  }
  const std::string payload = payloads::build_search_saved_messages_payload({
      .saved_messages_topic_id = opts.saved_messages_topic_id,
      .tag_emoji = opts.tag_emoji,
      .tag_custom_emoji_id = opts.tag_custom_emoji_id,
      .query = opts.query,
      .from_message_id = opts.from_message_id,
      .offset = opts.offset,
      .limit = opts.limit,
  });
  auto res = admin_detail::send_tdlib_admin(**client_res, "searchSavedMessages",
                                            payload, 15.0,
                                            "Failed to search Saved Messages");
  if (!res) {
    return std::unexpected(res.error());
  }
  format_saved_messages_output(*res, rt, std::cout);
  return 0;
}

} // namespace

CommandSpec get_user_spec() {
  return CommandSpec{
      "user",
      "Manage contacts, user profiles, blocklist, and Saved Messages tags",
      {
          SubcommandSpec{
              "contacts",
              "[-h|--help]",
              "List address-book contacts",
              {OptionSpec{"-h", "--help", "", "Show user contacts help", {}}},
          },
          SubcommandSpec{
              "add-contact",
              "--phone <number> --first-name <name> [--last-name <name>] "
              "[--note <text>] [--share-phone] [<user_id>]",
              "Add or update a contact",
              {
                  OptionSpec{
                      "",
                      "--phone",
                      "<number>",
                      "Contact phone number",
                      {},
                  },
                  OptionSpec{"", "--first-name", "<name>", "First name", {}},
                  OptionSpec{"", "--last-name", "<name>", "Last name", {}},
                  OptionSpec{"", "--note", "<text>", "Contact note text", {}},
                  OptionSpec{"", "--share-phone", "", "Share phone number", {}},
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show user add-contact help",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "rm-contact",
              "<user_ids...>",
              "Remove contacts by user ID",
              {OptionSpec{"-h", "--help", "", "Show user rm-contact help", {}}},
          },
          SubcommandSpec{
              "import-contacts",
              "[-f|--file <json|csv>] [--format json|csv]",
              "Batch-import contacts from file or stdin",
              {
                  OptionSpec{
                      "-f",
                      "--file",
                      "<path>",
                      "Input JSON/CSV file path (or - for stdin)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--format",
                      "<fmt>",
                      "Input format (json|csv)",
                      {"json", "csv"},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show user import-contacts help",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "info",
              "<user_id|@username>",
              "Inspect user profile and full info",
              {OptionSpec{"-h", "--help", "", "Show user info help", {}}},
          },
          SubcommandSpec{
              "photos",
              "[-o|--offset <N>] [-n|--limit <N>] <user_id>",
              "List user profile photos",
              {
                  OptionSpec{"-o", "--offset", "<N>", "Pagination offset", {}},
                  OptionSpec{
                      "-n",
                      "--limit",
                      "<N>",
                      "Maximum photos (1-100)",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show user photos help", {}},
              },
          },
          SubcommandSpec{
              "block",
              "[--stories] <sender_id>",
              "Block a user or chat",
              {
                  OptionSpec{
                      "",
                      "--stories",
                      "",
                      "Block from viewing stories only",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show user block help", {}},
              },
          },
          SubcommandSpec{
              "unblock",
              "<sender_id>",
              "Unblock a user or chat",
              {OptionSpec{"-h", "--help", "", "Show user unblock help", {}}},
          },
          SubcommandSpec{
              "blocked",
              "[--stories] [-o|--offset <N>] [-n|--limit <N>]",
              "List blocked users and chats",
              {
                  OptionSpec{
                      "",
                      "--stories",
                      "",
                      "List story-blocked senders",
                      {},
                  },
                  OptionSpec{"-o", "--offset", "<N>", "Pagination offset", {}},
                  OptionSpec{
                      "-n",
                      "--limit",
                      "<N>",
                      "Maximum results (1-100)",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show user blocked help", {}},
              },
          },
          SubcommandSpec{
              "saved-tags",
              "[-t|--topic <saved_topic_id>]",
              "List Saved Messages reaction tags",
              {
                  OptionSpec{
                      "-t",
                      "--topic",
                      "<id>",
                      "Saved Messages topic ID",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show user saved-tags help",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "saved-tag-label",
              "[--custom-emoji-id <id>] [--clear] <emoji> [<label>]",
              "Set or clear a Saved Messages tag label",
              {
                  OptionSpec{
                      "",
                      "--custom-emoji-id",
                      "<id>",
                      "Custom emoji ID for tag",
                      {},
                  },
                  OptionSpec{"", "--clear", "", "Clear existing tag label", {}},
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show user saved-tag-label help",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "saved-search",
              "[-t|--topic <saved_topic_id>] [--tag <emoji>] "
              "[--custom-emoji-id <id>] [-q|--query <text>] "
              "[--from-message <id>] [-o|--offset <N>] [-n|--limit <N>]",
              "Search Saved Messages",
              {
                  OptionSpec{
                      "-t",
                      "--topic",
                      "<id>",
                      "Saved Messages topic ID",
                      {},
                  },
                  OptionSpec{"", "--tag", "<emoji>", "Reaction tag emoji", {}},
                  OptionSpec{
                      "",
                      "--custom-emoji-id",
                      "<id>",
                      "Custom emoji tag ID",
                      {},
                  },
                  OptionSpec{"-q", "--query", "<text>", "Search query", {}},
                  OptionSpec{
                      "",
                      "--from-message",
                      "<id>",
                      "Starting message ID",
                      {},
                  },
                  OptionSpec{"-o", "--offset", "<N>", "Offset (<= 0)", {}},
                  OptionSpec{
                      "-n",
                      "--limit",
                      "<N>",
                      "Maximum results (1-100)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show user saved-search help",
                      {},
                  },
              },
          },
      },
      {},
  };
}

bool parse_user_add_contact_args(const std::vector<std::string> &args,
                                 UserAddContactOptions &opts,
                                 std::string &err) {
  std::vector<std::string> pos;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    std::string val;
    if (arg == "--phone" || arg.starts_with("--phone=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--phone");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      opts.contact.phone_number = val;
    } else if (arg == "--first-name" || arg.starts_with("--first-name=")) {
      auto parsed_val =
          admin_detail::extract_flag_value(args, i, "--first-name");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      opts.contact.first_name = val;
    } else if (arg == "--last-name" || arg.starts_with("--last-name=")) {
      auto parsed_val =
          admin_detail::extract_flag_value(args, i, "--last-name");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      opts.contact.last_name = val;
    } else if (arg == "--note" || arg.starts_with("--note=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--note");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      opts.contact.note = val;
    } else if (arg == "--share-phone") {
      opts.share_phone_number = true;
    } else if (is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      pos.push_back(arg);
    }
  }
  if (opts.contact.phone_number.empty()) {
    err = "Missing required option: --phone <number>";
    return false;
  }
  if (opts.contact.first_name.empty()) {
    err = "Missing required option: --first-name <name>";
    return false;
  }
  if (pos.size() > 1) {
    err = "Unexpected extra argument: " + pos[1];
    return false;
  }
  if (pos.size() == 1) {
    auto uid = parse_positive_id(pos[0], "user ID");
    if (!uid) {
      err = uid.error();
      return false;
    }
    opts.user_id = *uid;
  }
  return true;
}

bool parse_user_rm_contact_args(const std::vector<std::string> &args,
                                UserRemoveContactOptions &opts,
                                std::string &err) {
  for (const auto &arg : args) {
    if (is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    }
    auto res =
        admin_detail::append_csv_int64_tokens(arg, opts.user_ids, "user ID");
    if (!res) {
      err = res.error();
      return false;
    }
  }
  for (int64_t uid : opts.user_ids) {
    if (uid <= 0) {
      err = std::format("User ID must be positive: {}", uid);
      return false;
    }
  }
  if (opts.user_ids.empty()) {
    err = "Usage: grm user rm-contact <user_ids...>";
    return false;
  }
  return true;
}

bool parse_user_import_contacts_args(const std::vector<std::string> &args,
                                     UserImportContactsOptions &opts,
                                     std::string &err) {
  std::vector<std::string> pos;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    std::string val;
    if (arg == "-f" || arg == "--file" || arg.starts_with("--file=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--file");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      opts.file_path = val;
    } else if (arg == "--format" || arg.starts_with("--format=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--format");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      const std::string lower = str::to_lower_ascii(val);
      if (lower != "json" && lower != "csv") {
        err = std::format("Unsupported import format '{}' (expected json/csv)",
                          val);
        return false;
      }
      opts.format_hint = lower;
    } else if (is_flag_token(arg) && arg != "-") {
      err = "Unknown option: " + arg;
      return false;
    } else {
      pos.push_back(arg);
    }
  }
  if (pos.size() > 1) {
    err = "Unexpected extra argument: " + pos[1];
    return false;
  }
  if (pos.size() == 1) {
    if (!opts.file_path.empty()) {
      err = "Cannot combine --file with positional file path";
      return false;
    }
    opts.file_path = pos[0];
  }
  return true;
}

std::expected<std::vector<payloads::ImportedContactOptions>, std::string>
parse_imported_contacts_content(std::string_view content,
                                ContactImportFormat format) {
  const std::string_view trimmed = trim(content);
  if (trimmed.empty()) {
    return std::unexpected("Contacts input is empty");
  }
  if (format == ContactImportFormat::Json) {
    return parse_contacts_json(trimmed);
  }
  if (format == ContactImportFormat::Csv) {
    return parse_contacts_csv(trimmed);
  }
  if (trimmed.front() == '[' || trimmed.front() == '{') {
    return parse_contacts_json(trimmed);
  }
  return parse_contacts_csv(trimmed);
}

bool parse_user_info_args(const std::vector<std::string> &args,
                          UserInfoOptions &opts, std::string &err) {
  std::vector<std::string> pos;
  for (const auto &arg : args) {
    if (is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    }
    pos.push_back(arg);
  }
  if (pos.size() != 1 || pos[0].empty()) {
    err = "Usage: grm user info <user_id|@username>";
    return false;
  }
  if (auto uid = parse_int64(pos[0]); uid) {
    if (*uid <= 0) {
      err = std::format("Invalid user ID: '{}'", pos[0]);
      return false;
    }
    opts.user_id = *uid;
    return true;
  }
  std::string uname = pos[0];
  if (uname.starts_with('@')) {
    uname.erase(0, 1);
  }
  if (uname.empty()) {
    err = "Username cannot be empty";
    return false;
  }
  opts.username = std::move(uname);
  return true;
}

bool parse_user_photos_args(const std::vector<std::string> &args,
                            UserPhotosOptions &opts, std::string &err) {
  std::vector<std::string> pos;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    std::string val;
    if (arg == "-o" || arg == "--offset" || arg.starts_with("--offset=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--offset");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      auto off = parse_int32(val);
      if (!off || *off < 0) {
        err = std::format("Invalid offset: '{}'", val);
        return false;
      }
      opts.offset = *off;
    } else if (arg == "-n" || arg == "--limit" || arg.starts_with("--limit=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--limit");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      auto lim = parse_int32(val);
      if (!lim || *lim <= 0 || *lim > 100) {
        err = "Limit must be between 1 and 100";
        return false;
      }
      opts.limit = *lim;
    } else if (is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      pos.push_back(arg);
    }
  }
  if (pos.size() != 1) {
    err = "Usage: grm user photos [-o|--offset <N>] [-n|--limit <N>] <user_id>";
    return false;
  }
  auto uid = parse_positive_id(pos[0], "user ID");
  if (!uid) {
    err = uid.error();
    return false;
  }
  opts.user_id = *uid;
  return true;
}

bool parse_user_block_args(const std::vector<std::string> &args,
                           UserBlockOptions &opts, bool is_block,
                           std::string &err) {
  std::vector<std::string> pos;
  for (const auto &arg : args) {
    if (is_block && arg == "--stories") {
      opts.stories_only = true;
    } else if (is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      pos.push_back(arg);
    }
  }
  if (pos.size() != 1) {
    err = std::format("Usage: grm user {} <sender_id>",
                      is_block ? "block [--stories]" : "unblock");
    return false;
  }
  auto sid = parse_int64(pos[0]);
  if (!sid || *sid == 0) {
    err = std::format("Invalid sender ID: '{}'", pos[0]);
    return false;
  }
  opts.sender_id = *sid;
  return true;
}

bool parse_user_blocked_args(const std::vector<std::string> &args,
                             UserBlockedListOptions &opts, std::string &err) {
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    std::string val;
    if (arg == "--stories") {
      opts.stories_only = true;
    } else if (arg == "-o" || arg == "--offset" ||
               arg.starts_with("--offset=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--offset");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      auto off = parse_int32(val);
      if (!off || *off < 0) {
        err = std::format("Invalid offset: '{}'", val);
        return false;
      }
      opts.offset = *off;
    } else if (arg == "-n" || arg == "--limit" || arg.starts_with("--limit=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--limit");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      auto lim = parse_int32(val);
      if (!lim || *lim <= 0 || *lim > 100) {
        err = "Limit must be between 1 and 100";
        return false;
      }
      opts.limit = *lim;
    } else if (is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      err = "Unexpected positional argument: " + arg;
      return false;
    }
  }
  return true;
}

bool parse_user_saved_tags_args(const std::vector<std::string> &args,
                                UserSavedTagsOptions &opts, std::string &err) {
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    std::string val;
    if (arg == "-t" || arg == "--topic" || arg.starts_with("--topic=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--topic");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      auto tid = parse_int64(val);
      if (!tid || *tid < 0) {
        err = std::format("Invalid saved topic ID: '{}'", val);
        return false;
      }
      opts.saved_messages_topic_id = *tid;
    } else if (is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      err = "Unexpected positional argument: " + arg;
      return false;
    }
  }
  return true;
}

bool parse_user_saved_tag_label_args(const std::vector<std::string> &args,
                                     UserSavedTagLabelOptions &opts,
                                     std::string &err) {
  std::vector<std::string> pos;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    std::string val;
    if (arg == "--clear") {
      opts.clear = true;
    } else if (arg == "--custom-emoji-id" ||
               arg.starts_with("--custom-emoji-id=")) {
      auto parsed_val =
          admin_detail::extract_flag_value(args, i, "--custom-emoji-id");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      auto cid = parse_positive_id(val, "custom emoji ID");
      if (!cid) {
        err = cid.error();
        return false;
      }
      opts.custom_emoji_id = *cid;
    } else if (is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      pos.push_back(arg);
    }
  }

  if (opts.custom_emoji_id > 0) {
    if (pos.size() > 1) {
      err = "Unexpected extra positional argument: " + pos[1];
      return false;
    }
    if (pos.size() == 1) {
      if (opts.clear && !pos[0].empty()) {
        err = "Cannot specify both --clear and a non-empty label";
        return false;
      }
      opts.label = pos[0];
    }
    return true;
  }

  if (pos.empty() || pos.size() > 2) {
    err = "Usage: grm user saved-tag-label <emoji> [<label>]";
    return false;
  }
  if (pos[0].empty()) {
    err = "Tag emoji cannot be empty";
    return false;
  }
  opts.emoji = pos[0];
  if (pos.size() == 2) {
    if (opts.clear && !pos[1].empty()) {
      err = "Cannot specify both --clear and a non-empty label";
      return false;
    }
    opts.label = pos[1];
  } else if (!opts.clear) {
    err = "Usage: grm user saved-tag-label <emoji> <label> (or pass --clear)";
    return false;
  }
  return true;
}

bool parse_user_saved_search_args(const std::vector<std::string> &args,
                                  UserSavedSearchOptions &opts,
                                  std::string &err) {
  std::vector<std::string> pos;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    std::string val;
    if (arg == "-t" || arg == "--topic" || arg.starts_with("--topic=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--topic");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      auto tid = parse_int64(val);
      if (!tid || *tid < 0) {
        err = std::format("Invalid saved topic ID: '{}'", val);
        return false;
      }
      opts.saved_messages_topic_id = *tid;
    } else if (arg == "--tag" || arg.starts_with("--tag=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--tag");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      opts.tag_emoji = val;
    } else if (arg == "--custom-emoji-id" ||
               arg.starts_with("--custom-emoji-id=")) {
      auto parsed_val =
          admin_detail::extract_flag_value(args, i, "--custom-emoji-id");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      auto cid = parse_positive_id(val, "custom emoji ID");
      if (!cid) {
        err = cid.error();
        return false;
      }
      opts.tag_custom_emoji_id = *cid;
    } else if (arg == "-q" || arg == "--query" || arg.starts_with("--query=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--query");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      opts.query = val;
    } else if (arg == "--from-message" || arg.starts_with("--from-message=")) {
      auto parsed_val =
          admin_detail::extract_flag_value(args, i, "--from-message");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      auto mid = parse_int64(val);
      if (!mid || *mid < 0) {
        err = std::format("Invalid message ID: '{}'", val);
        return false;
      }
      opts.from_message_id = *mid;
    } else if (arg == "-o" || arg == "--offset" ||
               arg.starts_with("--offset=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--offset");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      auto off = parse_int32(val);
      if (!off || *off > 0) {
        err = "Saved search offset must be <= 0";
        return false;
      }
      opts.offset = *off;
    } else if (arg == "-n" || arg == "--limit" || arg.starts_with("--limit=")) {
      auto parsed_val = admin_detail::extract_flag_value(args, i, "--limit");
      if (!parsed_val) {
        err = parsed_val.error();
        return false;
      }
      val = *parsed_val;
      auto lim = parse_int32(val);
      if (!lim || *lim <= 0 || *lim > 100) {
        err = "Limit must be between 1 and 100";
        return false;
      }
      opts.limit = *lim;
    } else if (is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      pos.push_back(arg);
    }
  }
  if (!pos.empty()) {
    if (!opts.query.empty()) {
      err = "Cannot combine --query with positional query text";
      return false;
    }
    for (size_t i = 0; i < pos.size(); ++i) {
      if (i > 0) {
        opts.query += ' ';
      }
      opts.query += pos[i];
    }
  }
  return true;
}

void format_user_info_output(const JsonValue &user_json,
                             const JsonValue *full_info_json,
                             const AdminRuntime &rt, std::ostream &out) {
  const std::string uname = extract_username(user_json);
  std::string bio;
  std::string note;
  int64_t personal_chat_id = 0;
  int64_t common_groups = 0;
  std::string block_list = "none";

  if (full_info_json != nullptr) {
    if (auto bio_obj = full_info_json->get_object("bio")) {
      bio = bio_obj->get_string("text").value_or("");
    }
    if (auto note_obj = full_info_json->get_object("note")) {
      note = note_obj->get_string("text").value_or("");
    }
    personal_chat_id = full_info_json->get_int("personal_chat_id").value_or(0);
    common_groups =
        full_info_json->get_int("group_in_common_count").value_or(0);
    if (auto bl = full_info_json->get_object("block_list")) {
      block_list = bl->get_type().value_or("blocked");
    }
  }

  const std::vector<fmt::InfoField> fields = {
      {
          "id",
          "User ID",
          std::to_string(user_json.get_int("id").value_or(0)),
          true,
      },
      {
          "first_name",
          "First Name",
          user_json.get_string("first_name").value_or(""),
          false,
      },
      {
          "last_name",
          "Last Name",
          user_json.get_string("last_name").value_or(""),
          false,
      },
      {"username", "Username", uname.empty() ? "" : "@" + uname, false},
      {
          "phone_number",
          "Phone",
          user_json.get_string("phone_number").value_or(""),
          false,
      },
      {"status", "Status", humanize_user_status(user_json), false},
      {
          "is_contact",
          "Contact",
          user_json.get_bool("is_contact").value_or(false) ? "true" : "false",
          true,
      },
      {
          "is_mutual_contact",
          "Mutual Contact",
          user_json.get_bool("is_mutual_contact").value_or(false) ? "true"
                                                                  : "false",
          true,
      },
      {
          "is_premium",
          "Premium",
          user_json.get_bool("is_premium").value_or(false) ? "true" : "false",
          true,
      },
      {"bio", "Bio", bio, false},
      {"note", "Note", note, false},
      {
          "personal_chat_id",
          "Personal Chat ID",
          std::to_string(personal_chat_id),
          true,
      },
      {
          "group_in_common_count",
          "Common Groups",
          std::to_string(common_groups),
          true,
      },
      {"block_list", "Block List", block_list, false},
  };
  fmt::Formatter::print_key_value(
      fields,
      admin_detail::make_render_options(admin_detail::runtime_options(rt)),
      out);
}

void format_user_photos_output(const JsonValue &photos_json,
                               const AdminRuntime &rt, std::ostream &out) {
  const std::vector<fmt::InfoField> columns = {
      {"id", "PHOTO ID", "", false},     {"added_date", "ADDED AT", "", false},
      {"dimensions", "SIZE", "", false}, {"file_id", "FILE ID", "", true},
      {"bytes", "FILE SIZE", "", false}, {"animated", "ANIMATED", "", true},
  };
  std::vector<std::vector<std::string>> rows;
  for (const auto &p : photos_json.get_array("photos")) {
    int64_t width = 0;
    int64_t height = 0;
    int64_t file_id = 0;
    int64_t bytes = 0;
    const auto sizes = p.get_array("sizes");
    if (!sizes.empty()) {
      const auto &largest = sizes.back();
      width = largest.get_int("width").value_or(0);
      height = largest.get_int("height").value_or(0);
      if (auto file_obj = largest.get_object("photo")) {
        file_id = file_obj->get_int("id").value_or(0);
        bytes = file_obj->get_int("size").value_or(0);
        if (bytes == 0) {
          bytes = file_obj->get_int("expected_size").value_or(0);
        }
      }
    }
    const int64_t added = p.get_int("added_date").value_or(0);
    const bool has_anim = p.get_object("animation").has_value();
    rows.push_back({
        p.get_string("id").value_or("0"),
        added > 0 ? fmt::format_iso8601(added) : "-",
        std::format("{}x{}", width, height),
        std::to_string(file_id),
        fmt::humanize_bytes(bytes),
        has_anim ? "true" : "false",
    });
  }
  fmt::Formatter::print_table(
      columns, rows,
      admin_detail::make_render_options(admin_detail::runtime_options(rt)), out,
      "No profile photos found.");
}

void format_blocked_senders_output(const JsonValue &senders_json,
                                   const AdminRuntime &rt, std::ostream &out) {
  const std::vector<fmt::InfoField> columns = {
      {"sender_id", "SENDER ID", "", true},
      {"type", "TYPE", "", false},
      {"name", "NAME", "", false},
      {"username", "USERNAME", "", false},
  };
  std::vector<std::vector<std::string>> rows;
  for (const auto &s : senders_json.get_array("senders")) {
    const std::string t = s.get_type().value_or("unknown");
    const SenderInfo info = admin_detail::resolve_sender_object(rt, s);
    rows.push_back({
        std::to_string(info.id),
        t == "messageSenderChat" ? "chat" : "user",
        info.full_name.empty() ? info.chosen_name : info.full_name,
        info.username.empty() ? "" : "@" + info.username,
    });
  }
  fmt::Formatter::print_table(
      columns, rows,
      admin_detail::make_render_options(admin_detail::runtime_options(rt)), out,
      "No blocked senders found.");
}

void format_saved_tags_output(const JsonValue &tags_json,
                              const AdminRuntime &rt, std::ostream &out) {
  const std::vector<fmt::InfoField> columns = {
      {"tag", "TAG", "", false},
      {"type", "TYPE", "", false},
      {"label", "LABEL", "", false},
      {"count", "COUNT", "", true},
  };
  std::vector<std::vector<std::string>> rows;
  for (const auto &entry : tags_json.get_array("tags")) {
    std::string tag_val;
    std::string tag_type = "emoji";
    if (auto tag_obj = entry.get_object("tag")) {
      const std::string rt_type = tag_obj->get_type().value_or("");
      if (rt_type == "reactionTypeCustomEmoji") {
        tag_type = "custom_emoji";
        tag_val = tag_obj->get_string("custom_emoji_id").value_or("0");
      } else {
        tag_val = tag_obj->get_string("emoji").value_or("");
      }
    }
    rows.push_back({
        tag_val,
        tag_type,
        entry.get_string("label").value_or(""),
        std::to_string(entry.get_int("count").value_or(0)),
    });
  }
  fmt::Formatter::print_table(
      columns, rows,
      admin_detail::make_render_options(admin_detail::runtime_options(rt)), out,
      "No Saved Messages tags found.");
}

void format_saved_messages_output(const JsonValue &found_json,
                                  const AdminRuntime &rt, std::ostream &out) {
  std::vector<fmt::MessageItem> items;
  for (const auto &m : found_json.get_array("messages")) {
    fmt::MessageItem item;
    item.id = m.get_int("id").value_or(0);
    item.chat_id = m.get_int("chat_id").value_or(0);
    item.date = m.get_int("date").value_or(0);
    if (auto topic = m.get_object("topic_id")) {
      item.topic_id =
          topic->get_int("saved_messages_topic_id")
              .value_or(topic->get_int("forum_topic_id").value_or(0));
    }
    if (rt.resolve_sender_info) {
      item.sender = rt.resolve_sender_info(m).chosen_name;
    } else if (auto sid = m.get_object("sender_id")) {
      item.sender = admin_detail::resolve_sender_object(rt, *sid).chosen_name;
    }
    if (auto content = m.get_object("content")) {
      const std::string ctype = content->get_type().value_or("");
      if (auto text_obj = content->get_object("text")) {
        item.text = text_obj->get_string("text").value_or("");
      } else if (auto cap_obj = content->get_object("caption")) {
        item.text = cap_obj->get_string("text").value_or("");
      }
      if (ctype != "messageText" && !ctype.empty()) {
        item.has_attachment = true;
        item.attachment_type = ctype;
      }
    }
    items.push_back(std::move(item));
  }
  fmt::Formatter::print_messages(
      items, admin_detail::runtime_options(rt).format,
      admin_detail::runtime_options(rt).color_mode, out,
      admin_detail::runtime_options(rt).verbosity >=
          log::VerbosityLevel::Verbose,
      admin_detail::runtime_options(rt).pretty,
      admin_detail::runtime_options(rt).fields);
}

std::expected<int, AdminError> cmd_user(AdminRuntime &rt,
                                        const std::vector<std::string> &args) {
  if (args.empty() || args[0] == "-h" || args[0] == "--help") {
    admin_detail::invoke_help(rt, "user");
    return 0;
  }

  const std::string &sub = args[0];
  const std::vector<std::string> sub_args(args.begin() + 1, args.end());

  if (sub == "contacts") {
    return handle_user_contacts(rt, sub_args);
  }
  if (sub == "add-contact") {
    return handle_user_add_contact(rt, sub_args);
  }
  if (sub == "rm-contact") {
    return handle_user_rm_contact(rt, sub_args);
  }
  if (sub == "import-contacts") {
    return handle_user_import_contacts(rt, sub_args);
  }
  if (sub == "info") {
    return handle_user_info(rt, sub_args);
  }
  if (sub == "photos") {
    return handle_user_photos(rt, sub_args);
  }
  if (sub == "block") {
    return handle_user_block_toggle(rt, sub_args, true);
  }
  if (sub == "unblock") {
    return handle_user_block_toggle(rt, sub_args, false);
  }
  if (sub == "blocked") {
    return handle_user_blocked(rt, sub_args);
  }
  if (sub == "saved-tags") {
    return handle_user_saved_tags(rt, sub_args);
  }
  if (sub == "saved-tag-label") {
    return handle_user_saved_tag_label(rt, sub_args);
  }
  if (sub == "saved-search") {
    return handle_user_saved_search(rt, sub_args);
  }

  admin_detail::invoke_help(rt, "user");
  return std::unexpected(AdminError{
      .code = ExitCode::Usage,
      .message = "Unknown user subcommand: " + sub,
  });
}

} // namespace grm
