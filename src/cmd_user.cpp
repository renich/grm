/// @file cmd_user.cpp
/// @brief User profiles, address-book contacts, batch import, profile photos,
/// blocklist, and Saved Messages tag management commands.
#include "grm/cmd_user.hpp"
#include "grm/cmd_photo.hpp"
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
#include <unistd.h>
#include <vector>

namespace grm {

namespace {

struct UserFullDetails {
  std::string bio;
  std::string note;
  std::string public_photo_id;
  int64_t personal_chat_id{0};
  int64_t common_groups{0};
  std::string block_list{"none"};
};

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
      if (ch == '"' && i + 1 < line.size() && line[i + 1] == '"') {
        current.push_back('"');
        ++i;
      } else if (ch == '"') {
        in_quotes = false;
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

[[nodiscard]] std::expected<payloads::ImportedContactOptions, std::string>
parse_contact_json_object(const JsonValue &obj, size_t idx) {
  if (!obj.is_object()) {
    return std::unexpected(
        std::format("Contact entry {} is not a JSON object", idx));
  }
  payloads::ImportedContactOptions c;
  c.phone_number = obj.get_string("phone_number")
                       .value_or(obj.get_string("phone").value_or(""));
  c.first_name = obj.get_string("first_name")
                     .value_or(obj.get_string("first").value_or(""));
  c.last_name =
      obj.get_string("last_name").value_or(obj.get_string("last").value_or(""));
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
  return c;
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
    auto c = parse_contact_json_object(items[idx], idx);
    if (!c) {
      return std::unexpected(c.error());
    }
    out.push_back(std::move(*c));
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
      const bool is_header = first_row && cells.size() >= 2 &&
                             (str::iequals_ascii(cells[0], "phone") ||
                              str::iequals_ascii(cells[0], "phone_number"));
      first_row = false;
      if (!is_header) {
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

[[nodiscard]] std::vector<fmt::UserItem>
fetch_contact_users(const AdminRuntime &rt, const JsonValue &contacts_res) {
  std::vector<fmt::UserItem> users;
  for (const auto &uid_val : contacts_res.get_array("user_ids")) {
    const auto uid = uid_val.as_int64();
    if (!uid || *uid <= 0) {
      continue;
    }
    auto u_res = admin_detail::send_tdlib_raw(
        rt, "getUser", payloads::build_get_user_payload(*uid), 5.0);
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
  return users;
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
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  auto res = admin_detail::send_tdlib_admin(
      rt, "getContacts", payloads::build_get_contacts_payload(), 10.0,
      "Failed to fetch contacts");
  if (!res) {
    return std::unexpected(res.error());
  }

  const auto users = fetch_contact_users(rt, *res);
  const CliOptions &cli_opts = admin_detail::runtime_options(rt);
  fmt::Formatter::print_users(
      users, cli_opts.format, cli_opts.color_mode, std::cout,
      cli_opts.verbosity >= log::VerbosityLevel::Verbose, cli_opts.pretty,
      cli_opts.fields);
  return 0;
}

[[nodiscard]] std::string
format_contact_target_label(const UserAddContactOptions &opts) {
  if (!opts.contact.phone_number.empty()) {
    return std::format("{} ({})", opts.contact.first_name,
                       opts.contact.phone_number);
  }
  return std::format("{} (user {})", opts.contact.first_name, opts.user_id);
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
  const std::string target = format_contact_target_label(opts);
  return admin_detail::execute_tdlib_mutation(
      rt, {
              .action = "user.add_contact",
              .method = by_user_id ? "addContact" : "importContacts",
              .payload =
                  by_user_id
                      ? payloads::build_add_contact_payload(
                            opts.user_id, opts.contact, opts.share_phone_number)
                      : payloads::build_import_contacts_payload({opts.contact}),
              .details = std::move(details),
              .dry_run_message = std::format("Would add contact {}", target),
              .success_message = std::format("Added contact {}", target),
              .error_context = "Failed to add contact",
          });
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
  return admin_detail::execute_tdlib_mutation(
      rt,
      {
          .action = "user.rm_contact",
          .method = "removeContacts",
          .payload = payloads::build_remove_contacts_payload(opts.user_ids),
          .details = {{"count", std::to_string(opts.user_ids.size()), true}},
          .dry_run_message =
              std::format("Would remove {} contact(s)", opts.user_ids.size()),
          .success_message =
              std::format("Removed {} contact(s)", opts.user_ids.size()),
          .error_context = "Failed to remove contacts",
      });
}

[[nodiscard]] ContactImportFormat
detect_import_format(const UserImportContactsOptions &opts) {
  if (opts.format_hint == "json") {
    return ContactImportFormat::Json;
  }
  if (opts.format_hint == "csv") {
    return ContactImportFormat::Csv;
  }
  if (!opts.file_path.empty()) {
    const std::string lower_path = str::to_lower_ascii(opts.file_path);
    if (lower_path.ends_with(".json")) {
      return ContactImportFormat::Json;
    }
    if (lower_path.ends_with(".csv")) {
      return ContactImportFormat::Csv;
    }
  }
  return ContactImportFormat::Auto;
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
  auto contacts_res =
      parse_imported_contacts_content(*content_res, detect_import_format(opts));
  if (!contacts_res) {
    return std::unexpected(AdminError{ExitCode::Usage, contacts_res.error()});
  }

  const std::string payload =
      payloads::build_import_contacts_payload(*contacts_res);
  std::vector<fmt::MutationField> details = {
      {"contact_count", std::to_string(contacts_res->size()), true},
      {"source", opts.file_path.empty() ? "stdin" : opts.file_path, false},
  };
  if (admin_detail::maybe_emit_dry_run(
          rt, "user.import_contacts",
          std::format("Would import {} contact(s)", contacts_res->size()),
          details, payload)) {
    return 0;
  }

  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  auto res = admin_detail::send_tdlib_admin(rt, "importContacts", payload, 20.0,
                                            "Failed to import contacts");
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
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }

  auto uid_res = resolve_user_target_id(
      rt,
      {.user_id = opts.user_id, .username = opts.username, .self = opts.self});
  if (!uid_res) {
    return std::unexpected(uid_res.error());
  }
  const int64_t user_id = *uid_res;

  auto user_res = admin_detail::send_tdlib_admin(
      rt, "getUser", payloads::build_get_user_payload(user_id), 10.0,
      "Failed to fetch user");
  if (!user_res) {
    return std::unexpected(user_res.error());
  }
  auto full_res = admin_detail::send_tdlib_raw(
      rt, "getUserFullInfo",
      payloads::build_get_user_full_info_payload(user_id), 10.0);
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
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  auto uid_res = resolve_user_target_id(
      rt,
      {.user_id = opts.user_id, .username = opts.username, .self = opts.self});
  if (!uid_res) {
    return std::unexpected(uid_res.error());
  }
  const std::string payload = payloads::build_get_user_profile_photos_payload(
      *uid_res, opts.offset, opts.limit);
  auto res =
      admin_detail::send_tdlib_admin(rt, "getUserProfilePhotos", payload, 10.0,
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

  std::string block_list_label = "none";
  if (is_block) {
    block_list_label = opts.stories_only ? "stories" : "main";
  }
  return admin_detail::execute_tdlib_mutation(
      rt, {
              .action = is_block ? "user.block" : "user.unblock",
              .method = "setMessageSenderBlockList",
              .payload = payloads::build_set_message_sender_block_list_payload(
                  opts.sender_id, is_block, opts.stories_only),
              .details =
                  {
                      {"sender_id", std::to_string(opts.sender_id), true},
                      {"block_list", block_list_label, false},
                  },
              .dry_run_message =
                  std::format("Would {} sender {}", sub, opts.sender_id),
              .success_message = std::format("{} sender {}",
                                             is_block ? "Blocked" : "Unblocked",
                                             opts.sender_id),
              .error_context = std::format("Failed to {} sender", sub),
          });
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
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  const std::string payload =
      payloads::build_get_blocked_message_senders_payload(
          opts.stories_only, opts.offset, opts.limit);
  auto res =
      admin_detail::send_tdlib_admin(rt, "getBlockedMessageSenders", payload,
                                     10.0, "Failed to fetch blocked senders");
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
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
  }
  const std::string payload = payloads::build_get_saved_messages_tags_payload(
      opts.saved_messages_topic_id);
  auto res =
      admin_detail::send_tdlib_admin(rt, "getSavedMessagesTags", payload, 10.0,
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
  const std::string ce_id_str = std::to_string(opts.custom_emoji_id);
  return admin_detail::execute_tdlib_mutation(
      rt, {
              .action = "user.saved_tag_label",
              .method = "setSavedMessagesTagLabel",
              .payload = payloads::build_set_saved_messages_tag_label_payload(
                  opts.emoji, opts.custom_emoji_id, opts.label),
              .details =
                  {
                      {"emoji", opts.emoji, false},
                      {"custom_emoji_id", ce_id_str, true},
                      {"label", opts.label, false},
                  },
              .dry_run_message =
                  opts.label.empty()
                      ? "Would clear Saved Messages tag label"
                      : std::format("Would set tag label to '{}'", opts.label),
              .success_message =
                  opts.label.empty()
                      ? "Cleared Saved Messages tag label"
                      : std::format("Set Saved Messages tag label to '{}'",
                                    opts.label),
              .error_context = "Failed to set Saved Messages tag label",
          });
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
  if (auto auth = admin_detail::ensure_runtime_ready(rt); !auth) {
    return std::unexpected(auth.error());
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
  auto res =
      admin_detail::send_tdlib_admin(rt, "searchSavedMessages", payload, 15.0,
                                     "Failed to search Saved Messages");
  if (!res) {
    return std::unexpected(res.error());
  }
  format_saved_messages_output(*res, rt, std::cout);
  return 0;
}

[[nodiscard]] std::string extract_nonzero_photo_id(const JsonValue &parent,
                                                   const std::string &key) {
  if (auto p_obj = parent.get_object(key)) {
    std::string pid = p_obj->get_string("id").value_or("");
    if (pid != "0") {
      return pid;
    }
  }
  return {};
}

UserFullDetails extract_user_full_details(const JsonValue *full_info_json) {
  UserFullDetails details;
  if (full_info_json == nullptr) {
    return details;
  }
  if (auto bio_obj = full_info_json->get_object("bio")) {
    details.bio = bio_obj->get_string("text").value_or("");
  }
  if (auto note_obj = full_info_json->get_object("note")) {
    details.note = note_obj->get_string("text").value_or("");
  }
  details.public_photo_id =
      extract_nonzero_photo_id(*full_info_json, "public_photo");
  details.personal_chat_id =
      full_info_json->get_int("personal_chat_id").value_or(0);
  details.common_groups =
      full_info_json->get_int("group_in_common_count").value_or(0);
  if (auto bl = full_info_json->get_object("block_list")) {
    details.block_list = bl->get_type().value_or("blocked");
  }
  return details;
}

fmt::MessageItem json_to_saved_message_item(const JsonValue &m,
                                            const AdminRuntime &rt) {
  fmt::MessageItem item;
  item.id = m.get_int("id").value_or(0);
  item.chat_id = m.get_int("chat_id").value_or(0);
  item.date = m.get_int("date").value_or(0);
  if (auto topic = m.get_object("topic_id")) {
    item.topic_id = topic->get_int("saved_messages_topic_id")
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
  return item;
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
              "[--phone <number>] --first-name <name> [--last-name <name>] "
              "[--note <text>] [--share-phone] [<user_id>]",
              "Add or update a contact",
              {
                  OptionSpec{
                      "",
                      "--phone",
                      "<number>",
                      "Contact phone number (optional if <user_id> is set)",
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
              "<user_id|@username|me>",
              "Inspect user profile and full info",
              {OptionSpec{"-h", "--help", "", "Show user info help", {}}},
          },
          SubcommandSpec{
              "photos",
              "[-o|--offset <N>] [-n|--limit <N>] <user_id|@username|me>",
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
              "set-photo",
              "[--user <user_id|@username|me>|--bot <bot_id|@bot>] "
              "[--public] [--suggest] [--animation|--static] "
              "[--timestamp <sec>] [--previous <id>] [--custom-emoji-id <id>] "
              "[--sticker <set_id:sticker_id>] [--bg-color <hex>] "
              "[--clear|--delete] [<target>] [<file>]",
              "Set or clear profile photo for self, contact, or owned bot",
              {
                  OptionSpec{
                      "",
                      "--user",
                      "<target>",
                      "Target user_id, @username, or me (default: me)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--bot",
                      "<target>",
                      "Target owned bot user_id or @username",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--public",
                      "",
                      "Set or clear public fallback profile photo (self only)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--suggest",
                      "",
                      "Suggest profile photo to another regular user",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--animation",
                      "",
                      "Treat file as square MP4 profile animation",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--static",
                      "",
                      "Treat file as static JPEG profile photo",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--timestamp",
                      "<sec>",
                      "Main frame timestamp in seconds (0-10) for animation",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--previous",
                      "<id>",
                      "Reuse a previous profile photo ID (self only)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--custom-emoji-id",
                      "<id>",
                      "Create avatar from custom emoji ID",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--sticker",
                      "<set:id>",
                      "Create avatar from sticker_set_id:sticker_id",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--bg-color",
                      "<hex>",
                      "RGB hex background color for sticker avatar (e.g. "
                      "#1E88E5)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--clear",
                      "",
                      "Clear/remove current, public, personal, or bot photo",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--delete",
                      "",
                      "Alias for --clear",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show set-photo help", {}},
              },
          },
          SubcommandSpec{
              "rm-photo",
              "[--current|--public] [--user <user_id|@username>] "
              "[--bot <bot_id|@bot>] [me|self|<photo_id...>]",
              "Delete own profile photo(s) or clear public/contact/bot photo",
              {
                  OptionSpec{
                      "",
                      "--current",
                      "",
                      "Delete current active profile photo",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--public",
                      "",
                      "Delete public fallback profile photo",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--user",
                      "<target>",
                      "Clear personal profile photo for contact user",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--bot",
                      "<target>",
                      "Clear profile photo for an owned bot",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show user rm-photo help", {}},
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
              "[--custom-emoji-id <id>] [--clear] [<emoji>] [<label>]",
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

namespace {

[[nodiscard]] bool parse_add_contact_flag(const std::vector<std::string> &args,
                                          size_t &i,
                                          UserAddContactOptions &opts,
                                          std::string &err) {
  const std::string &arg = args[i];
  if (arg == "--phone" || arg.starts_with("--phone=")) {
    auto val = admin_detail::extract_flag_value(args, i, "--phone");
    if (!val) {
      err = val.error();
      return false;
    }
    opts.contact.phone_number = *val;
    return true;
  }
  if (arg == "--first-name" || arg.starts_with("--first-name=")) {
    auto val = admin_detail::extract_flag_value(args, i, "--first-name");
    if (!val) {
      err = val.error();
      return false;
    }
    opts.contact.first_name = *val;
    return true;
  }
  if (arg == "--last-name" || arg.starts_with("--last-name=")) {
    auto val = admin_detail::extract_flag_value(args, i, "--last-name");
    if (!val) {
      err = val.error();
      return false;
    }
    opts.contact.last_name = *val;
    return true;
  }
  if (arg == "--note" || arg.starts_with("--note=")) {
    auto val = admin_detail::extract_flag_value(args, i, "--note");
    if (!val) {
      err = val.error();
      return false;
    }
    opts.contact.note = *val;
    return true;
  }
  if (arg == "--share-phone") {
    opts.share_phone_number = true;
    return true;
  }
  err = "Unknown option: " + arg;
  return false;
}

} // namespace

bool parse_user_add_contact_args(const std::vector<std::string> &args,
                                 UserAddContactOptions &opts,
                                 std::string &err) {
  std::vector<std::string> pos;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "--phone" || arg.starts_with("--phone=") ||
        arg == "--first-name" || arg.starts_with("--first-name=") ||
        arg == "--last-name" || arg.starts_with("--last-name=") ||
        arg == "--note" || arg.starts_with("--note=") ||
        arg == "--share-phone") {
      if (!parse_add_contact_flag(args, i, opts, err)) {
        return false;
      }
    } else if (admin_detail::is_flag_token(arg)) {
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
    auto uid = admin_detail::parse_positive_id(pos[0], "user ID");
    if (!uid) {
      err = uid.error();
      return false;
    }
    opts.user_id = *uid;
  }
  if (opts.contact.first_name.empty()) {
    err = "Missing required option: --first-name <name>";
    return false;
  }
  // TDLib addContact allows empty phone_number when user_id is known;
  // importContacts (no user_id) requires phone_number.
  if (opts.user_id == 0 && opts.contact.phone_number.empty()) {
    err = "Missing required option: --phone <number> (or provide <user_id>)";
    return false;
  }
  return true;
}

bool parse_user_rm_contact_args(const std::vector<std::string> &args,
                                UserRemoveContactOptions &opts,
                                std::string &err) {
  for (const auto &arg : args) {
    if (admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    }
    auto res = admin_detail::append_csv_int64_tokens(arg, opts.user_ids,
                                                     "user ID", true);
    if (!res) {
      err = res.error();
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
    if (arg == "-f" || arg == "--file" || arg.starts_with("--file=")) {
      auto val = admin_detail::extract_flag_value(args, i, "--file");
      if (!val) {
        err = val.error();
        return false;
      }
      opts.file_path = *val;
    } else if (arg == "--format" || arg.starts_with("--format=")) {
      auto val = admin_detail::extract_flag_value(args, i, "--format");
      if (!val) {
        err = val.error();
        return false;
      }
      const std::string lower = str::to_lower_ascii(*val);
      if (lower != "json" && lower != "csv") {
        err = std::format("Unsupported import format '{}' (expected json/csv)",
                          *val);
        return false;
      }
      opts.format_hint = lower;
    } else if (admin_detail::is_flag_token(arg) && arg != "-") {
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
  if (pos.size() != 1 || pos[0].empty()) {
    err = "Usage: grm user info <user_id|@username|me>";
    return false;
  }
  UserTargetOptions target;
  if (!parse_user_target_token(pos[0], target, err)) {
    return false;
  }
  opts.user_id = target.user_id;
  opts.username = std::move(target.username);
  opts.self = target.self;
  return true;
}

bool parse_user_photos_args(const std::vector<std::string> &args,
                            UserPhotosOptions &opts, std::string &err) {
  std::vector<std::string> pos;
  bool end_of_options = false;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options &&
        (arg == "-o" || arg == "--offset" || arg.starts_with("--offset="))) {
      auto off = admin_detail::parse_flag_int32(args, i, "--offset", {.min = 0},
                                                "Invalid offset");
      if (!off) {
        err = off.error();
        return false;
      }
      opts.offset = *off;
    } else if (!end_of_options && (arg == "-n" || arg == "--limit" ||
                                   arg.starts_with("--limit="))) {
      auto lim = admin_detail::parse_flag_int32(
          args, i, "--limit", {.min = 1, .max = 100},
          "Limit must be between 1 and 100");
      if (!lim) {
        err = lim.error();
        return false;
      }
      opts.limit = *lim;
    } else if (!end_of_options && admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      pos.push_back(arg);
    }
  }
  if (pos.size() != 1) {
    err = "Usage: grm user photos [-o|--offset <N>] [-n|--limit <N>] "
          "<user_id|@username|me>";
    return false;
  }
  UserTargetOptions target;
  if (!parse_user_target_token(pos[0], target, err)) {
    return false;
  }
  opts.user_id = target.user_id;
  opts.username = std::move(target.username);
  opts.self = target.self;
  return true;
}

bool parse_user_block_args(const std::vector<std::string> &args,
                           UserBlockOptions &opts, bool is_block,
                           std::string &err) {
  std::vector<std::string> pos;
  for (const auto &arg : args) {
    if (is_block && arg == "--stories") {
      opts.stories_only = true;
    } else if (admin_detail::is_flag_token(arg)) {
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
  auto sid = admin_detail::parse_nonzero_id(pos[0], "sender ID");
  if (!sid) {
    err = sid.error();
    return false;
  }
  opts.sender_id = *sid;
  return true;
}

bool parse_user_blocked_args(const std::vector<std::string> &args,
                             UserBlockedListOptions &opts, std::string &err) {
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "--stories") {
      opts.stories_only = true;
    } else if (arg == "-o" || arg == "--offset" ||
               arg.starts_with("--offset=")) {
      auto off = admin_detail::parse_flag_int32(args, i, "--offset", {.min = 0},
                                                "Invalid offset");
      if (!off) {
        err = off.error();
        return false;
      }
      opts.offset = *off;
    } else if (arg == "-n" || arg == "--limit" || arg.starts_with("--limit=")) {
      auto lim = admin_detail::parse_flag_int32(
          args, i, "--limit", {.min = 1, .max = 100},
          "Limit must be between 1 and 100");
      if (!lim) {
        err = lim.error();
        return false;
      }
      opts.limit = *lim;
    } else if (admin_detail::is_flag_token(arg)) {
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
    if (arg == "-t" || arg == "--topic" || arg.starts_with("--topic=")) {
      auto tid = admin_detail::parse_flag_int64(args, i, "--topic", 0,
                                                "saved topic ID");
      if (!tid) {
        err = tid.error();
        return false;
      }
      opts.saved_messages_topic_id = *tid;
    } else if (admin_detail::is_flag_token(arg)) {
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
    if (arg == "--clear") {
      opts.clear = true;
    } else if (arg == "--custom-emoji-id" ||
               arg.starts_with("--custom-emoji-id=")) {
      auto cid = admin_detail::parse_flag_positive_id(
          args, i,
          {.long_flag = "--custom-emoji-id", .label = "custom emoji ID"});
      if (!cid) {
        err = cid.error();
        return false;
      }
      opts.custom_emoji_id = *cid;
    } else if (admin_detail::is_flag_token(arg)) {
      err = "Unknown option: " + arg;
      return false;
    } else {
      pos.push_back(arg);
    }
  }

  size_t label_idx = 0;
  if (opts.custom_emoji_id > 0) {
    if (pos.size() > 1) {
      err = "Unexpected extra positional argument: " + pos[1];
      return false;
    }
    label_idx = 0;
  } else {
    if (pos.empty() || pos.size() > 2) {
      err = "Usage: grm user saved-tag-label [--custom-emoji-id <id>] "
            "[--clear] [<emoji>] [<label>]";
      return false;
    }
    if (pos[0].empty()) {
      err = "Tag emoji cannot be empty";
      return false;
    }
    opts.emoji = pos[0];
    label_idx = 1;
  }

  if (pos.size() > label_idx) {
    if (opts.clear && !pos[label_idx].empty()) {
      err = "Cannot specify both --clear and a non-empty label";
      return false;
    }
    opts.label = pos[label_idx];
  } else if (!opts.clear) {
    err = "Tag label is required unless --clear is specified";
    return false;
  }
  return true;
}

namespace {

[[nodiscard]] bool parse_saved_search_flag(const std::vector<std::string> &args,
                                           size_t &i,
                                           UserSavedSearchOptions &opts,
                                           std::string &err) {
  const std::string &arg = args[i];
  if (arg == "-t" || arg == "--topic" || arg.starts_with("--topic=")) {
    auto tid =
        admin_detail::parse_flag_int64(args, i, "--topic", 0, "saved topic ID");
    if (!tid) {
      err = tid.error();
      return false;
    }
    opts.saved_messages_topic_id = *tid;
    return true;
  }
  if (arg == "--tag" || arg.starts_with("--tag=")) {
    auto val = admin_detail::extract_flag_value(args, i, "--tag");
    if (!val) {
      err = val.error();
      return false;
    }
    opts.tag_emoji = *val;
    return true;
  }
  if (arg == "--custom-emoji-id" || arg.starts_with("--custom-emoji-id=")) {
    auto cid = admin_detail::parse_flag_positive_id(
        args, i,
        {.long_flag = "--custom-emoji-id", .label = "custom emoji ID"});
    if (!cid) {
      err = cid.error();
      return false;
    }
    opts.tag_custom_emoji_id = *cid;
    return true;
  }
  if (arg == "-q" || arg == "--query" || arg.starts_with("--query=")) {
    auto val = admin_detail::extract_flag_value(args, i, "--query");
    if (!val) {
      err = val.error();
      return false;
    }
    opts.query = *val;
    return true;
  }
  if (arg == "--from-message" || arg.starts_with("--from-message=")) {
    auto mid = admin_detail::parse_flag_int64(args, i, "--from-message", 0,
                                              "message ID");
    if (!mid) {
      err = mid.error();
      return false;
    }
    opts.from_message_id = *mid;
    return true;
  }
  if (arg == "-o" || arg == "--offset" || arg.starts_with("--offset=")) {
    auto off = admin_detail::parse_flag_int32(
        args, i, "--offset",
        {.min = std::numeric_limits<int32_t>::min(), .max = 0},
        "Saved search offset must be <= 0");
    if (!off) {
      err = off.error();
      return false;
    }
    opts.offset = *off;
    return true;
  }
  if (arg == "-n" || arg == "--limit" || arg.starts_with("--limit=")) {
    auto lim = admin_detail::parse_flag_int32(
        args, i, "--limit", {.min = 1, .max = 100},
        "Limit must be between 1 and 100");
    if (!lim) {
      err = lim.error();
      return false;
    }
    opts.limit = *lim;
    return true;
  }
  err = "Unknown option: " + arg;
  return false;
}

} // namespace

bool parse_user_saved_search_args(const std::vector<std::string> &args,
                                  UserSavedSearchOptions &opts,
                                  std::string &err) {
  std::vector<std::string> pos;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "-t" || arg == "--topic" || arg.starts_with("--topic=") ||
        arg == "--tag" || arg.starts_with("--tag=") ||
        arg == "--custom-emoji-id" || arg.starts_with("--custom-emoji-id=") ||
        arg == "-q" || arg == "--query" || arg.starts_with("--query=") ||
        arg == "--from-message" || arg.starts_with("--from-message=") ||
        arg == "-o" || arg == "--offset" || arg.starts_with("--offset=") ||
        arg == "-n" || arg == "--limit" || arg.starts_with("--limit=")) {
      if (!parse_saved_search_flag(args, i, opts, err)) {
        return false;
      }
    } else if (admin_detail::is_flag_token(arg)) {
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
  // TDLib searchSavedMessages requires limit > -offset when offset < 0.
  if (opts.offset < 0 &&
      static_cast<int64_t>(opts.limit) <= -static_cast<int64_t>(opts.offset)) {
    err = std::format(
        "Limit ({}) must be greater than -offset ({}) when offset is negative",
        opts.limit, -static_cast<int64_t>(opts.offset));
    return false;
  }
  return true;
}

void format_user_info_output(const JsonValue &user_json,
                             const JsonValue *full_info_json,
                             const AdminRuntime &rt, std::ostream &out) {
  const std::string uname = extract_username(user_json);
  const UserFullDetails full = extract_user_full_details(full_info_json);
  const std::string uid_str =
      std::to_string(user_json.get_int("id").value_or(0));
  const std::string fn = user_json.get_string("first_name").value_or("");
  const std::string ln = user_json.get_string("last_name").value_or("");
  const std::string phone = user_json.get_string("phone_number").value_or("");
  const std::string is_c =
      user_json.get_bool("is_contact").value_or(false) ? "true" : "false";
  const std::string is_mc =
      user_json.get_bool("is_mutual_contact").value_or(false) ? "true"
                                                              : "false";
  const std::string is_prem =
      user_json.get_bool("is_premium").value_or(false) ? "true" : "false";
  const std::string pc_str = std::to_string(full.personal_chat_id);
  const std::string cg_str = std::to_string(full.common_groups);
  const std::string photo_id_str =
      extract_nonzero_photo_id(user_json, "profile_photo");
  const std::vector<fmt::InfoField> fields = {
      {"id", "User ID", uid_str, true},
      {"first_name", "First Name", fn, false},
      {"last_name", "Last Name", ln, false},
      {"username", "Username", uname.empty() ? "" : "@" + uname, false},
      {"phone_number", "Phone", phone, false},
      {"status", "Status", humanize_user_status(user_json), false},
      {"is_contact", "Contact", is_c, true},
      {"is_mutual_contact", "Mutual Contact", is_mc, true},
      {"is_premium", "Premium", is_prem, true},
      {"bio", "Bio", full.bio, false},
      {"note", "Note", full.note, false},
      {"photo_id", "Photo ID", photo_id_str, false},
      {"public_photo_id", "Public Photo ID", full.public_photo_id, false},
      {"personal_chat_id", "Personal Chat ID", pc_str, true},
      {"group_in_common_count", "Common Groups", cg_str, true},
      {"block_list", "Block List", full.block_list, false},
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
    rows.push_back({
        p.get_string("id").value_or("0"),
        added > 0 ? fmt::format_iso8601(added) : "-",
        std::format("{}x{}", width, height),
        std::to_string(file_id),
        fmt::humanize_bytes(bytes),
        p.get_object("animation").has_value() ? "true" : "false",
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
      if (tag_obj->get_type().value_or("") == "reactionTypeCustomEmoji") {
        tag_type = "custom_emoji";
        tag_val = tag_obj->get_string("custom_emoji_id").value_or("0");
        if (tag_val == "0") {
          if (auto cid = tag_obj->get_int("custom_emoji_id")) {
            tag_val = std::to_string(*cid);
          }
        }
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
    items.push_back(json_to_saved_message_item(m, rt));
  }
  const CliOptions &cli_opts = admin_detail::runtime_options(rt);
  if (items.empty() && cli_opts.fields.empty()) {
    const bool is_tty =
        (out.rdbuf() == std::cout.rdbuf() && isatty(STDOUT_FILENO) != 0);
    if (fmt::resolve_format(cli_opts.format, is_tty) ==
        fmt::OutputFormat::Human) {
      out << "No saved messages found.\n";
      return;
    }
  }
  fmt::Formatter::print_messages(
      items, cli_opts.format, cli_opts.color_mode, out,
      cli_opts.verbosity >= log::VerbosityLevel::Verbose, cli_opts.pretty,
      cli_opts.fields);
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
  if (sub == "set-photo") {
    return execute_user_set_photo(rt, sub_args);
  }
  if (sub == "rm-photo") {
    return execute_user_rm_photo(rt, sub_args);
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
