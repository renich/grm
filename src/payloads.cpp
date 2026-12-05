/// @file payloads.cpp
/// @brief Centralized TDLib 1.8.70 JSON request payload builders.
#include "grm/payloads.hpp"
#include "grm/json_utils.hpp"
#include "grm/string_utils.hpp"
#include <algorithm>
#include <filesystem>
#include <format>
#include <ranges>
#include <sstream>
#include <system_error>

namespace grm::payloads {

namespace {

[[nodiscard]] std::string
format_int64_array(const std::vector<int64_t> &values) {
  std::ostringstream out;
  out << '[';
  for (size_t i = 0; i < values.size(); ++i) {
    if (i > 0) {
      out << ", ";
    }
    out << values[i];
  }
  out << ']';
  return out.str();
}

// TDLib forwardMessages requires message_ids strictly ascending and unique.
[[nodiscard]] std::string
format_sorted_unique_int64_array(std::vector<int64_t> values) {
  std::ranges::sort(values);
  const auto dup = std::ranges::unique(values);
  values.erase(dup.begin(), dup.end());
  return format_int64_array(values);
}

[[nodiscard]] std::string build_reaction_type_json(std::string_view emoji,
                                                   int64_t custom_emoji_id) {
  if (custom_emoji_id > 0) {
    // Quote int64 ID consistently to avoid 2^53 precision loss in JSON tools.
    return std::format(
        R"({{"@type": "reactionTypeCustomEmoji", "custom_emoji_id": "{}"}})",
        custom_emoji_id);
  }
  return std::format(R"({{"@type": "reactionTypeEmoji", "emoji": "{}"}})",
                     escape_json_string(emoji));
}

[[nodiscard]] std::string build_scheduling_state_json(int32_t schedule_date,
                                                      bool when_online) {
  if (when_online) {
    return R"({"@type": "messageSchedulingStateSendWhenOnline"})";
  }
  if (schedule_date > 0) {
    return std::format(
        R"({{"@type": "messageSchedulingStateSendAtDate", "send_date": {}, "repeat_period": 0}})",
        schedule_date);
  }
  return "null";
}

[[nodiscard]] std::string optional_topic_field(int64_t topic_id) {
  if (topic_id <= 0) {
    return {};
  }
  return std::format(
      R"(, "topic_id": {{"@type": "messageTopicForum", "forum_topic_id": {}}})",
      topic_id);
}

[[nodiscard]] std::string optional_reply_field(int64_t reply_to_message_id) {
  if (reply_to_message_id <= 0) {
    return {};
  }
  return std::format(
      R"(, "reply_to": {{"@type": "inputMessageReplyToMessage", "message_id": {}}})",
      reply_to_message_id);
}

} // namespace

std::string build_create_group_payload(std::string_view title,
                                       const std::vector<int64_t> &user_ids) {
  if (user_ids.empty()) {
    return std::format(
        R"({{"@type": "createNewBasicGroupChat", "title": "{}"}})",
        escape_json_string(title));
  }
  return std::format(
      R"({{"@type": "createNewBasicGroupChat", "title": "{}", "user_ids": {}}})",
      escape_json_string(title), format_int64_array(user_ids));
}

std::string build_create_channel_payload(std::string_view title,
                                         std::string_view description) {
  return build_create_supergroup_payload({
      .title = title,
      .is_forum = false,
      .is_channel = true,
      .description = description,
  });
}

std::string
build_create_supergroup_payload(const CreateSupergroupOptions &opts) {
  return std::format(
      R"({{"@type": "createNewSupergroupChat", "title": "{}", "is_forum": {}, "is_channel": {}, "description": "{}"}})",
      escape_json_string(opts.title), opts.is_forum ? "true" : "false",
      opts.is_channel ? "true" : "false", escape_json_string(opts.description));
}

std::string build_set_chat_title_payload(int64_t chat_id,
                                         std::string_view title) {
  return std::format(
      R"({{"@type": "setChatTitle", "chat_id": {}, "title": "{}"}})", chat_id,
      escape_json_string(title));
}

std::string build_set_supergroup_username_payload(int64_t supergroup_id,
                                                  std::string_view username) {
  return std::format(
      R"({{"@type": "setSupergroupUsername", "supergroup_id": {}, "username": "{}"}})",
      supergroup_id, escape_json_string(username));
}

std::string build_get_supergroup_payload(int64_t supergroup_id) {
  return std::format(R"({{"@type": "getSupergroup", "supergroup_id": {}}})",
                     supergroup_id);
}

std::string build_get_basic_group_full_info_payload(int64_t basic_group_id) {
  return std::format(
      R"({{"@type": "getBasicGroupFullInfo", "basic_group_id": {}}})",
      basic_group_id);
}

std::string build_get_supergroup_full_info_payload(int64_t supergroup_id) {
  return std::format(
      R"({{"@type": "getSupergroupFullInfo", "supergroup_id": {}}})",
      supergroup_id);
}

std::string build_leave_chat_payload(int64_t chat_id) {
  return std::format(R"({{"@type": "leaveChat", "chat_id": {}}})", chat_id);
}

std::string build_add_chat_to_archive_payload(int64_t chat_id, bool archive) {
  const std::string_view list_type =
      archive ? "chatListArchive" : "chatListMain";
  return std::format(
      R"({{"@type": "addChatToList", "chat_id": {}, "chat_list": {{"@type": "{}"}}}})",
      chat_id, list_type);
}

std::string build_add_chat_to_folder_payload(int64_t chat_id,
                                             int32_t folder_id) {
  return std::format(
      R"({{"@type": "addChatToList", "chat_id": {}, "chat_list": {{"@type": "chatListFolder", "chat_folder_id": {}}}}})",
      chat_id, folder_id);
}

std::string build_set_chat_mute_payload(int64_t chat_id,
                                        int32_t mute_for_seconds) {
  // TDLib chatNotificationSettings requires explicit use_default_* flags for
  // fields left unchanged alongside mute_for.
  return std::format(
      R"({{"@type": "setChatNotificationSettings", "chat_id": {}, "notification_settings": {{"@type": "chatNotificationSettings", "use_default_mute_for": false, "mute_for": {}, "use_default_sound": true, "use_default_show_preview": true, "use_default_mute_stories": true, "use_default_story_sound": true, "use_default_show_story_poster": true, "use_default_disable_pinned_message_notifications": true, "use_default_disable_mention_notifications": true}}}})",
      chat_id, mute_for_seconds);
}

std::string build_toggle_chat_unread_payload(int64_t chat_id,
                                             bool is_marked_as_unread) {
  return std::format(
      R"({{"@type": "toggleChatIsMarkedAsUnread", "chat_id": {}, "is_marked_as_unread": {}}})",
      chat_id, is_marked_as_unread ? "true" : "false");
}

std::string build_pin_chat_message_payload(int64_t chat_id, int64_t message_id,
                                           bool disable_notification,
                                           bool only_for_self) {
  return std::format(
      R"({{"@type": "pinChatMessage", "chat_id": {}, "message_id": {}, "disable_notification": {}, "only_for_self": {}}})",
      chat_id, message_id, disable_notification ? "true" : "false",
      only_for_self ? "true" : "false");
}

std::string build_unpin_chat_message_payload(int64_t chat_id,
                                             int64_t message_id) {
  return std::format(
      R"({{"@type": "unpinChatMessage", "chat_id": {}, "message_id": {}}})",
      chat_id, message_id);
}

std::string build_unpin_all_chat_messages_payload(int64_t chat_id) {
  return std::format(R"({{"@type": "unpinAllChatMessages", "chat_id": {}}})",
                     chat_id);
}

std::string build_create_topic_payload(int64_t chat_id, std::string_view name,
                                       int32_t icon_color,
                                       int64_t icon_emoji_id) {
  if (icon_color != 0 || icon_emoji_id != 0) {
    return std::format(
        R"({{"@type": "createForumTopic", "chat_id": {}, "name": "{}", "icon": {{"@type": "forumTopicIcon", "color": {}, "custom_emoji_id": {}}}}})",
        chat_id, escape_json_string(name), icon_color, icon_emoji_id);
  }
  return std::format(
      R"({{"@type": "createForumTopic", "chat_id": {}, "name": "{}"}})",
      chat_id, escape_json_string(name));
}

std::string build_edit_topic_payload(int64_t chat_id, int64_t topic_id,
                                     std::string_view name, bool edit_icon,
                                     int64_t icon_emoji_id) {
  return std::format(
      R"({{"@type": "editForumTopic", "chat_id": {}, "forum_topic_id": {}, "name": "{}", "edit_icon_custom_emoji": {}, "icon_custom_emoji_id": {}}})",
      chat_id, topic_id, escape_json_string(name), edit_icon ? "true" : "false",
      icon_emoji_id);
}

std::string build_toggle_topic_close_payload(int64_t chat_id, int64_t topic_id,
                                             bool is_closed) {
  return std::format(
      R"({{"@type": "toggleForumTopicIsClosed", "chat_id": {}, "forum_topic_id": {}, "is_closed": {}}})",
      chat_id, topic_id, is_closed ? "true" : "false");
}

std::string build_delete_topic_payload(int64_t chat_id, int64_t topic_id) {
  return std::format(
      R"({{"@type": "deleteForumTopic", "chat_id": {}, "forum_topic_id": {}}})",
      chat_id, topic_id);
}

std::string build_get_forum_topic_link_payload(int64_t chat_id,
                                               int32_t forum_topic_id) {
  return std::format(
      R"({{"@type": "getForumTopicLink", "chat_id": {}, "forum_topic_id": {}}})",
      chat_id, forum_topic_id);
}

std::string build_edit_message_payload(int64_t chat_id, int64_t message_id,
                                       std::string_view text_json) {
  return std::format(
      R"({{"@type": "editMessageText", "chat_id": {}, "message_id": {}, "input_message_content": {{"@type": "inputMessageText", "text": {}}}}})",
      chat_id, message_id, text_json);
}

std::string build_edit_message_caption_payload(int64_t chat_id,
                                               int64_t message_id,
                                               std::string_view caption_json,
                                               bool show_caption_above_media) {
  return std::format(
      R"({{"@type": "editMessageCaption", "chat_id": {}, "message_id": {}, "caption": {}, "show_caption_above_media": {}}})",
      chat_id, message_id, caption_json,
      show_caption_above_media ? "true" : "false");
}

std::string
build_edit_message_media_payload(int64_t chat_id, int64_t message_id,
                                 std::string_view input_message_content_json) {
  return std::format(
      R"({{"@type": "editMessageMedia", "chat_id": {}, "message_id": {}, "input_message_content": {}}})",
      chat_id, message_id, input_message_content_json);
}

std::string build_edit_message_scheduling_state_payload(int64_t chat_id,
                                                        int64_t message_id,
                                                        int32_t schedule_date,
                                                        bool when_online) {
  return std::format(
      R"({{"@type": "editMessageSchedulingState", "chat_id": {}, "message_id": {}, "scheduling_state": {}}})",
      chat_id, message_id,
      build_scheduling_state_json(schedule_date, when_online));
}

std::string build_get_chat_scheduled_messages_payload(int64_t chat_id) {
  return std::format(
      R"({{"@type": "getChatScheduledMessages", "chat_id": {}}})", chat_id);
}

std::string build_delete_messages_payload(
    int64_t chat_id, const std::vector<int64_t> &message_ids, bool revoke) {
  return std::format(
      R"({{"@type": "deleteMessages", "chat_id": {}, "message_ids": {}, "revoke": {}}})",
      chat_id, format_int64_array(message_ids), revoke ? "true" : "false");
}

std::string build_send_message_reply_payload(int64_t chat_id,
                                             int64_t reply_to_id,
                                             std::string_view text_json) {
  return build_send_message_payload(
      chat_id, text_json, SendOptions{.reply_to_message_id = reply_to_id});
}

std::string build_send_message_payload(int64_t chat_id,
                                       std::string_view text_json,
                                       const SendOptions &opts) {
  return std::format(
      R"({{"@type": "sendMessage", "chat_id": {}{}{}, "options": {}, "input_message_content": {{"@type": "inputMessageText", "text": {}}}}})",
      chat_id, optional_topic_field(opts.topic_id),
      optional_reply_field(opts.reply_to_message_id),
      Uploader::build_message_send_options(opts), text_json);
}

std::string
build_forward_messages_payload(int64_t to_chat_id, int64_t from_chat_id,
                               const std::vector<int64_t> &message_ids,
                               int64_t topic_id, bool send_copy,
                               bool remove_caption) {
  const std::string topic_part =
      (topic_id > 0)
          ? std::format(
                R"(, "topic_id": {{"@type": "messageTopicForum", "forum_topic_id": {}}})",
                topic_id)
          : R"(, "topic_id": null)";

  return std::format(
      R"({{"@type": "forwardMessages", "chat_id": {}, "from_chat_id": {}, "message_ids": {}, "options": null, "send_copy": {}, "remove_caption": {}{}}})",
      to_chat_id, from_chat_id, format_sorted_unique_int64_array(message_ids),
      send_copy ? "true" : "false", remove_caption ? "true" : "false",
      topic_part);
}

std::string build_forward_messages_payload(const ForwardOptions &opts) {
  const std::string topic_part =
      (opts.send_options.topic_id > 0)
          ? std::format(
                R"(, "topic_id": {{"@type": "messageTopicForum", "forum_topic_id": {}}})",
                opts.send_options.topic_id)
          : R"(, "topic_id": null)";

  return std::format(
      R"({{"@type": "forwardMessages", "chat_id": {}, "from_chat_id": {}, "message_ids": {}, "options": {}, "send_copy": {}, "remove_caption": {}{}}})",
      opts.to_chat_id, opts.from_chat_id,
      format_sorted_unique_int64_array(opts.message_ids),
      Uploader::build_message_send_options(opts.send_options),
      opts.send_copy ? "true" : "false", opts.remove_caption ? "true" : "false",
      topic_part);
}

std::string build_parse_markdown_payload(std::string_view text) {
  return std::format(
      R"({{"@type": "parseMarkdown", "text": {{"@type": "formattedText", "text": "{}", "entities": []}}}})",
      escape_json_string(text));
}

std::string build_add_message_reaction_payload(const ReactionOptions &opts) {
  return std::format(
      R"({{"@type": "addMessageReaction", "chat_id": {}, "message_id": {}, "reaction_type": {}, "is_big": {}, "update_recent_reactions": {}}})",
      opts.chat_id, opts.message_id,
      build_reaction_type_json(opts.emoji, opts.custom_emoji_id),
      opts.is_big ? "true" : "false",
      opts.update_recent_reactions ? "true" : "false");
}

std::string build_remove_message_reaction_payload(const ReactionOptions &opts) {
  return std::format(
      R"({{"@type": "removeMessageReaction", "chat_id": {}, "message_id": {}, "reaction_type": {}}})",
      opts.chat_id, opts.message_id,
      build_reaction_type_json(opts.emoji, opts.custom_emoji_id));
}

std::string build_get_message_added_reactions_payload(
    int64_t chat_id, int64_t message_id, std::string_view emoji,
    int64_t custom_emoji_id, std::string_view offset, int32_t limit) {
  std::string reaction_filter;
  if (!emoji.empty() || custom_emoji_id > 0) {
    reaction_filter =
        std::format(R"(, "reaction_type": {})",
                    build_reaction_type_json(emoji, custom_emoji_id));
  }
  return std::format(
      R"({{"@type": "getMessageAddedReactions", "chat_id": {}, "message_id": {}{}, "offset": "{}", "limit": {}}})",
      chat_id, message_id, reaction_filter, escape_json_string(offset), limit);
}

std::string build_view_messages_payload(int64_t chat_id,
                                        const std::vector<int64_t> &message_ids,
                                        bool force_read) {
  return std::format(
      R"({{"@type": "viewMessages", "chat_id": {}, "message_ids": {}, "source": {{"@type": "messageSourceChatHistory"}}, "force_read": {}}})",
      chat_id, format_int64_array(message_ids), force_read ? "true" : "false");
}

std::string build_close_chat_payload(int64_t chat_id) {
  return std::format(R"({{"@type": "closeChat", "chat_id": {}}})", chat_id);
}

std::string build_set_chat_draft_message_payload(int64_t chat_id,
                                                 std::string_view text_json,
                                                 const DraftOptions &opts) {
  const std::string reply_part = optional_reply_field(opts.reply_to_message_id);
  const std::string draft_json = std::format(
      R"({{"@type": "draftMessage", "date": 0{}, "content": {{"@type": "draftMessageContentText", "text": {}}}}})",
      reply_part, text_json);
  return std::format(
      R"({{"@type": "setChatDraftMessage", "chat_id": {}{}, "draft_message": {}}})",
      chat_id, optional_topic_field(opts.topic_id), draft_json);
}

std::string build_clear_chat_draft_message_payload(int64_t chat_id,
                                                   int64_t topic_id) {
  return std::format(
      R"({{"@type": "setChatDraftMessage", "chat_id": {}{}, "draft_message": null}})",
      chat_id, optional_topic_field(topic_id));
}

std::string build_get_message_link_payload(const MessageLinkOptions &opts) {
  return std::format(
      R"({{"@type": "getMessageLink", "chat_id": {}, "message_id": {}, "media_timestamp": 0, "checklist_task_id": 0, "poll_option_id": "", "for_album": {}, "in_message_thread": {}}})",
      opts.chat_id, opts.message_id, opts.for_album ? "true" : "false",
      opts.in_message_thread ? "true" : "false");
}

namespace {

[[nodiscard]] std::string safe_absolute_path(std::string_view raw_path) {
  std::error_code ec;
  const auto abs =
      std::filesystem::absolute(std::filesystem::path(raw_path), ec);
  return ec ? std::string(raw_path) : abs.string();
}

[[nodiscard]] std::string_view
story_privacy_to_tdlib_type(std::string_view privacy) {
  if (privacy == "contacts") {
    return "storyPrivacySettingsContacts";
  }
  if (privacy == "close_friends") {
    return "storyPrivacySettingsCloseFriends";
  }
  return "storyPrivacySettingsEveryone";
}

[[nodiscard]] std::string
build_story_content_json(std::string_view photo_path,
                         std::string_view video_path) {
  if (!photo_path.empty()) {
    return std::format(
        R"({{"@type": "inputStoryContentPhoto", "photo": {{"@type": "inputFileLocal", "path": "{}"}}, )"
        R"("added_sticker_file_ids": [], "is_animation": false}})",
        escape_json_string(safe_absolute_path(photo_path)));
  }
  if (!video_path.empty()) {
    return std::format(
        R"({{"@type": "inputStoryContentVideo", "video": {{"@type": "inputFileLocal", "path": "{}"}}, )"
        R"("added_sticker_file_ids": [], "is_animation": false}})",
        escape_json_string(safe_absolute_path(video_path)));
  }
  return "null";
}

[[nodiscard]] std::string
build_chat_folder_object_json(const ChatFolderPayloadOptions &opts) {
  std::string name_json;
  if (!opts.name_json_override.empty()) {
    name_json = std::string(opts.name_json_override);
  } else {
    name_json = std::format(
        R"({{"@type": "chatFolderName", "text": {{"@type": "formattedText", "text": "{}", "entities": []}}, )"
        R"("animate_custom_emoji": {}}})",
        escape_json_string(opts.title),
        opts.animate_custom_emoji ? "true" : "false");
  }

  std::string icon_json = "null";
  if (!opts.icon_json_override.empty()) {
    icon_json = std::string(opts.icon_json_override);
  } else if (!opts.icon.empty()) {
    icon_json = std::format(R"({{"@type": "chatFolderIcon", "name": "{}"}})",
                            escape_json_string(opts.icon));
  }

  return std::format(
      R"({{"@type": "chatFolder", "name": {}, "icon": {}, "color_id": {}, "is_shareable": {}, )"
      R"("pinned_chat_ids": {}, "included_chat_ids": {}, "excluded_chat_ids": {}, )"
      R"("exclude_muted": {}, "exclude_read": {}, "exclude_archived": {}, )"
      R"("include_contacts": {}, "include_non_contacts": {}, "include_bots": {}, )"
      R"("include_groups": {}, "include_channels": {}}})",
      name_json, icon_json, opts.color_id, opts.is_shareable ? "true" : "false",
      format_int64_array(opts.pinned_chat_ids),
      format_int64_array(opts.included_chat_ids),
      format_int64_array(opts.excluded_chat_ids),
      opts.exclude_muted ? "true" : "false",
      opts.exclude_read ? "true" : "false",
      opts.exclude_archived ? "true" : "false",
      opts.include_contacts ? "true" : "false",
      opts.include_non_contacts ? "true" : "false",
      opts.include_bots ? "true" : "false",
      opts.include_groups ? "true" : "false",
      opts.include_channels ? "true" : "false");
}

} // namespace

std::string
build_create_chat_folder_payload(const ChatFolderPayloadOptions &opts) {
  return std::format(R"({{"@type": "createChatFolder", "folder": {}}})",
                     build_chat_folder_object_json(opts));
}

std::string
build_edit_chat_folder_payload(int32_t chat_folder_id,
                               const ChatFolderPayloadOptions &opts) {
  return std::format(
      R"({{"@type": "editChatFolder", "chat_folder_id": {}, "folder": {}}})",
      chat_folder_id, build_chat_folder_object_json(opts));
}

std::string build_delete_chat_folder_payload(int32_t chat_folder_id) {
  return std::format(R"({{"@type": "deleteChatFolder", "chat_folder_id": {}}})",
                     chat_folder_id);
}

std::string build_create_chat_folder_invite_link_payload(
    int32_t chat_folder_id, std::string_view name,
    const std::vector<int64_t> &chat_ids) {
  return std::format(
      R"({{"@type": "createChatFolderInviteLink", "chat_folder_id": {}, "name": "{}", "chat_ids": {}}})",
      chat_folder_id, escape_json_string(name), format_int64_array(chat_ids));
}

std::string build_get_chat_folder_invite_links_payload(int32_t chat_folder_id) {
  return std::format(
      R"({{"@type": "getChatFolderInviteLinks", "chat_folder_id": {}}})",
      chat_folder_id);
}

std::string
build_delete_chat_folder_invite_link_payload(int32_t chat_folder_id,
                                             std::string_view invite_link) {
  return std::format(
      R"({{"@type": "deleteChatFolderInviteLink", "chat_folder_id": {}, "invite_link": "{}"}})",
      chat_folder_id, escape_json_string(invite_link));
}

std::string
build_set_emoji_status_payload(const EmojiStatusPayloadOptions &opts) {
  const int64_t expiration_ts =
      opts.duration_seconds > 0 ? opts.current_time + opts.duration_seconds : 0;
  const std::string status_json = std::format(
      R"({{"@type": "emojiStatus", "type": {{"@type": "emojiStatusTypeCustomEmoji", "custom_emoji_id": "{}"}}, "expiration_date": {}}})",
      escape_json_string(opts.custom_emoji_id), expiration_ts);
  if (opts.chat_id != 0) {
    return std::format(
        R"({{"@type": "setChatEmojiStatus", "chat_id": {}, "emoji_status": {}}})",
        opts.chat_id, status_json);
  }
  return std::format(R"({{"@type": "setUserEmojiStatus", "emoji_status": {}}})",
                     status_json);
}

std::string build_clear_emoji_status_payload(int64_t chat_id) {
  if (chat_id != 0) {
    return std::format(
        R"({{"@type": "setChatEmojiStatus", "chat_id": {}, "emoji_status": null}})",
        chat_id);
  }
  return R"({"@type": "setUserEmojiStatus", "emoji_status": null})";
}

std::string build_story_areas_json(std::string_view link_url,
                                   std::string_view reaction_emoji) {
  if (link_url.empty() && reaction_emoji.empty()) {
    return "null";
  }
  std::vector<std::string> areas;
  if (!link_url.empty()) {
    areas.push_back(std::format(
        R"({{"@type": "inputStoryArea", "position": {{"@type": "storyAreaPosition", )"
        R"("x_percentage": 50.0, "y_percentage": 75.0, "width_percentage": 70.0, )"
        R"("height_percentage": 8.0, "rotation_angle": 0.0, "corner_radius_percentage": 2.0}}, )"
        R"("type": {{"@type": "inputStoryAreaTypeLink", "url": "{}"}}}})",
        escape_json_string(link_url)));
  }
  if (!reaction_emoji.empty()) {
    const double y_pos = link_url.empty() ? 75.0 : 85.0;
    areas.push_back(std::format(
        R"({{"@type": "inputStoryArea", "position": {{"@type": "storyAreaPosition", )"
        R"("x_percentage": 50.0, "y_percentage": {}, "width_percentage": 25.0, )"
        R"("height_percentage": 8.0, "rotation_angle": 0.0, "corner_radius_percentage": 2.0}}, )"
        R"("type": {{"@type": "inputStoryAreaTypeSuggestedReaction", )"
        R"("reaction_type": {{"@type": "reactionTypeEmoji", "emoji": "{}"}}, )"
        R"("is_dark": false, "is_flipped": false}}}})",
        y_pos, escape_json_string(reaction_emoji)));
  }
  std::string joined;
  for (size_t i = 0; i < areas.size(); ++i) {
    if (i > 0) {
      joined += ',';
    }
    joined += areas[i];
  }
  return std::format(R"({{"@type": "inputStoryAreas", "areas": [{}]}})",
                     joined);
}

std::string build_post_story_payload(const StoryPostPayloadOptions &opts) {
  const std::string_view privacy_type =
      story_privacy_to_tdlib_type(opts.privacy);
  const std::string content_json =
      build_story_content_json(opts.photo_path, opts.video_path);
  const std::string caption_part =
      opts.formatted_caption_json.empty()
          ? R"({"@type": "formattedText", "text": "", "entities": []})"
          : std::string(opts.formatted_caption_json);
  const std::string areas_part =
      build_story_areas_json(opts.link_url, opts.reaction_emoji);

  return std::format(
      R"({{"@type": "postStory", "chat_id": {}, "content": {}, "areas": {}, "caption": {}, )"
      R"("privacy_settings": {{"@type": "{}"}}, "album_ids": [], "active_period": {}, )"
      R"("from_story_full_id": null, "is_posted_to_chat_page": {}, "protect_content": {}}})",
      opts.chat_id, content_json, areas_part, caption_part, privacy_type,
      opts.active_period, opts.is_pinned ? "true" : "false",
      opts.protect_content ? "true" : "false");
}

std::string build_edit_story_payload(int64_t chat_id, int32_t story_id,
                                     const StoryEditPayloadOptions &opts) {
  const std::string content_json =
      build_story_content_json(opts.photo_path, opts.video_path);
  std::string caption_json = "null";
  if (opts.has_caption) {
    caption_json =
        opts.formatted_caption_json.empty()
            ? R"({"@type": "formattedText", "text": "", "entities": []})"
            : std::string(opts.formatted_caption_json);
  }
  const std::string areas_json =
      opts.has_areas
          ? build_story_areas_json(opts.link_url, opts.reaction_emoji)
          : "null";

  return std::format(
      R"({{"@type": "editStory", "story_poster_chat_id": {}, "story_id": {}, "content": {}, "areas": {}, "caption": {}}})",
      chat_id, story_id, content_json, areas_json, caption_json);
}

std::string build_get_chat_active_stories_payload(int64_t chat_id) {
  return std::format(R"({{"@type": "getChatActiveStories", "chat_id": {}}})",
                     chat_id);
}

std::string build_delete_story_payload(int64_t chat_id, int32_t story_id) {
  return std::format(
      R"({{"@type": "deleteStory", "story_poster_chat_id": {}, "story_id": {}}})",
      chat_id, story_id);
}

std::string build_pin_story_payload(int64_t chat_id, int32_t story_id,
                                    bool is_pinned) {
  return std::format(
      R"({{"@type": "toggleStoryIsPostedToChatPage", "story_poster_chat_id": {}, "story_id": {}, "is_posted_to_chat_page": {}}})",
      chat_id, story_id, is_pinned ? "true" : "false");
}

std::string build_set_story_reaction_payload(int64_t chat_id, int32_t story_id,
                                             std::string_view emoji) {
  const std::string reaction_type_json =
      emoji.empty()
          ? "null"
          : std::format(R"({{"@type": "reactionTypeEmoji", "emoji": "{}"}})",
                        escape_json_string(emoji));
  return std::format(
      R"({{"@type": "setStoryReaction", "story_poster_chat_id": {}, "story_id": {}, "reaction_type": {}, "update_recent_reactions": true}})",
      chat_id, story_id, reaction_type_json);
}

std::string build_set_story_privacy_payload(int32_t story_id,
                                            std::string_view privacy) {
  return std::format(
      R"({{"@type": "setStoryPrivacySettings", "story_id": {}, "privacy_settings": {{"@type": "{}"}}}})",
      story_id, story_privacy_to_tdlib_type(privacy));
}

std::string build_get_file_payload(int32_t file_id) {
  return std::format(R"({{"@type": "getFile", "file_id": {}}})", file_id);
}

namespace {

[[nodiscard]] constexpr const char *bool_json(bool value) noexcept {
  return value ? "true" : "false";
}

[[nodiscard]] std::string
build_supergroup_members_filter_json(const SupergroupMembersOptions &opts) {
  const std::string q = escape_json_string(opts.query);
  switch (opts.filter) {
  case SupergroupMemberFilterKind::Recent:
    return R"({"@type": "supergroupMembersFilterRecent"})";
  case SupergroupMemberFilterKind::Contacts:
    return std::format(
        R"({{"@type": "supergroupMembersFilterContacts", "query": "{}"}})", q);
  case SupergroupMemberFilterKind::Administrators:
    return R"({"@type": "supergroupMembersFilterAdministrators"})";
  case SupergroupMemberFilterKind::Search:
    return std::format(
        R"({{"@type": "supergroupMembersFilterSearch", "query": "{}"}})", q);
  case SupergroupMemberFilterKind::Restricted:
    return std::format(
        R"({{"@type": "supergroupMembersFilterRestricted", "query": "{}"}})",
        q);
  case SupergroupMemberFilterKind::Banned:
    return std::format(
        R"({{"@type": "supergroupMembersFilterBanned", "query": "{}"}})", q);
  case SupergroupMemberFilterKind::Mention: {
    const std::string topic =
        (opts.topic_id > 0)
            ? std::format(
                  R"({{"@type": "messageTopicForum", "forum_topic_id": {}}})",
                  opts.topic_id)
            : "null";
    return std::format(
        R"({{"@type": "supergroupMembersFilterMention", "query": "{}", "topic_id": {}}})",
        q, topic);
  }
  case SupergroupMemberFilterKind::Bots:
    return R"({"@type": "supergroupMembersFilterBots"})";
  }
  return R"({"@type": "supergroupMembersFilterRecent"})";
}

[[nodiscard]] std::string
build_chat_members_filter_json(const SearchChatMembersOptions &opts) {
  switch (opts.filter) {
  case ChatMemberFilterKind::All:
    return "null";
  case ChatMemberFilterKind::Contacts:
    return R"({"@type": "chatMembersFilterContacts"})";
  case ChatMemberFilterKind::Administrators:
    return R"({"@type": "chatMembersFilterAdministrators"})";
  case ChatMemberFilterKind::Members:
    return R"({"@type": "chatMembersFilterMembers"})";
  case ChatMemberFilterKind::Restricted:
    return R"({"@type": "chatMembersFilterRestricted"})";
  case ChatMemberFilterKind::Banned:
    return R"({"@type": "chatMembersFilterBanned"})";
  case ChatMemberFilterKind::Bots:
    return R"({"@type": "chatMembersFilterBots"})";
  case ChatMemberFilterKind::Mention: {
    const std::string topic =
        (opts.topic_id > 0)
            ? std::format(
                  R"({{"@type": "messageTopicForum", "forum_topic_id": {}}})",
                  opts.topic_id)
            : "null";
    return std::format(
        R"({{"@type": "chatMembersFilterMention", "topic_id": {}}})", topic);
  }
  }
  return "null";
}

[[nodiscard]] std::string
build_chat_administrator_rights_json(const ChatAdminRights &rights) {
  return std::format(
      R"({{"@type": "chatAdministratorRights", "can_manage_chat": {}, "can_change_info": {}, )"
      R"("can_post_messages": {}, "can_edit_messages": {}, "can_delete_messages": {}, )"
      R"("can_invite_users": {}, "can_restrict_members": {}, "can_pin_messages": {}, )"
      R"("can_manage_topics": {}, "can_promote_members": {}, "can_manage_video_chats": {}, )"
      R"("can_post_stories": {}, "can_edit_stories": {}, "can_delete_stories": {}, )"
      R"("can_manage_direct_messages": {}, "can_manage_tags": {}, )"
      R"("can_send_welcome_messages": {}, "is_anonymous": {}}})",
      bool_json(rights.can_manage_chat), bool_json(rights.can_change_info),
      bool_json(rights.can_post_messages), bool_json(rights.can_edit_messages),
      bool_json(rights.can_delete_messages), bool_json(rights.can_invite_users),
      bool_json(rights.can_restrict_members),
      bool_json(rights.can_pin_messages), bool_json(rights.can_manage_topics),
      bool_json(rights.can_promote_members),
      bool_json(rights.can_manage_video_chats),
      bool_json(rights.can_post_stories), bool_json(rights.can_edit_stories),
      bool_json(rights.can_delete_stories),
      bool_json(rights.can_manage_direct_messages),
      bool_json(rights.can_manage_tags),
      bool_json(rights.can_send_welcome_messages),
      bool_json(rights.is_anonymous));
}

[[nodiscard]] std::string
build_chat_permissions_json(const ChatPermissionsOptions &perms) {
  return std::format(
      R"({{"@type": "chatPermissions", "can_send_basic_messages": {}, "can_send_audios": {}, )"
      R"("can_send_documents": {}, "can_send_photos": {}, "can_send_videos": {}, )"
      R"("can_send_video_notes": {}, "can_send_voice_notes": {}, "can_send_polls": {}, )"
      R"("can_send_other_messages": {}, "can_add_link_previews": {}, )"
      R"("can_react_to_messages": {}, "can_edit_tag": {}, "can_change_info": {}, )"
      R"("can_invite_users": {}, "can_pin_messages": {}, "can_create_topics": {}}})",
      bool_json(perms.can_send_basic_messages),
      bool_json(perms.can_send_audios), bool_json(perms.can_send_documents),
      bool_json(perms.can_send_photos), bool_json(perms.can_send_videos),
      bool_json(perms.can_send_video_notes),
      bool_json(perms.can_send_voice_notes), bool_json(perms.can_send_polls),
      bool_json(perms.can_send_other_messages),
      bool_json(perms.can_add_link_previews),
      bool_json(perms.can_react_to_messages), bool_json(perms.can_edit_tag),
      bool_json(perms.can_change_info), bool_json(perms.can_invite_users),
      bool_json(perms.can_pin_messages), bool_json(perms.can_create_topics));
}

[[nodiscard]] std::string
build_event_log_filters_json(const ChatEventLogFiltersOptions &f) {
  return std::format(
      R"({{"@type": "chatEventLogFilters", "message_edits": {}, "message_deletions": {}, )"
      R"("message_pins": {}, "member_joins": {}, "member_leaves": {}, )"
      R"("member_invites": {}, "member_promotions": {}, "member_restrictions": {}, )"
      R"("member_tag_changes": {}, "info_changes": {}, "setting_changes": {}, )"
      R"("invite_link_changes": {}, "video_chat_changes": {}, "forum_changes": {}, )"
      R"("subscription_extensions": {}}})",
      bool_json(f.message_edits), bool_json(f.message_deletions),
      bool_json(f.message_pins), bool_json(f.member_joins),
      bool_json(f.member_leaves), bool_json(f.member_invites),
      bool_json(f.member_promotions), bool_json(f.member_restrictions),
      bool_json(f.member_tag_changes), bool_json(f.info_changes),
      bool_json(f.setting_changes), bool_json(f.invite_link_changes),
      bool_json(f.video_chat_changes), bool_json(f.forum_changes),
      bool_json(f.subscription_extensions));
}

[[nodiscard]] std::string
build_imported_contact_json(const ImportedContactOptions &c) {
  const std::string note_json =
      c.note.empty()
          ? "null"
          : std::format(
                R"({{"@type": "formattedText", "text": "{}", "entities": []}})",
                escape_json_string(c.note));
  return std::format(
      R"({{"@type": "importedContact", "phone_number": "{}", "first_name": "{}", "last_name": "{}", "note": {}}})",
      escape_json_string(c.phone_number), escape_json_string(c.first_name),
      escape_json_string(c.last_name), note_json);
}

[[nodiscard]] constexpr const char *
block_list_json(bool stories_only) noexcept {
  return stories_only ? R"({"@type": "blockListStories"})"
                      : R"({"@type": "blockListMain"})";
}

} // namespace

std::string build_get_chat_payload(int64_t chat_id) {
  return std::format(R"({{"@type": "getChat", "chat_id": {}}})", chat_id);
}

std::string_view build_get_me_payload() { return R"({"@type": "getMe"})"; }

std::string build_search_public_chat_payload(std::string_view username) {
  return std::format(R"({{"@type": "searchPublicChat", "username": "{}"}})",
                     escape_json_string(username));
}

std::string build_sender_id_wrapper_json(std::string_view sender_obj_json) {
  return std::format(R"({{"sender_id": {}}})", sender_obj_json);
}

std::string build_message_sender_json(int64_t sender_id) {
  if (sender_id < 0) {
    return std::format(R"({{"@type": "messageSenderChat", "chat_id": {}}})",
                       sender_id);
  }
  return std::format(R"({{"@type": "messageSenderUser", "user_id": {}}})",
                     sender_id);
}

std::string
build_get_supergroup_members_payload(const SupergroupMembersOptions &opts) {
  return std::format(
      R"({{"@type": "getSupergroupMembers", "supergroup_id": {}, "filter": {}, "offset": {}, "limit": {}}})",
      opts.supergroup_id, build_supergroup_members_filter_json(opts),
      opts.offset, opts.limit);
}

std::string
build_search_chat_members_payload(const SearchChatMembersOptions &opts) {
  return std::format(
      R"({{"@type": "searchChatMembers", "chat_id": {}, "query": "{}", "limit": {}, "filter": {}}})",
      opts.chat_id, escape_json_string(opts.query), opts.limit,
      build_chat_members_filter_json(opts));
}

std::string build_get_chat_member_payload(int64_t chat_id, int64_t member_id) {
  return std::format(
      R"({{"@type": "getChatMember", "chat_id": {}, "member_id": {}}})",
      chat_id, build_message_sender_json(member_id));
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
std::string build_add_chat_member_payload(int64_t chat_id, int64_t user_id,
                                          int32_t forward_limit) {
  const int32_t clamped_limit = std::clamp(forward_limit, 0, 100);
  return std::format(
      R"({{"@type": "addChatMember", "chat_id": {}, "user_id": {}, "forward_limit": {}}})",
      chat_id, user_id, clamped_limit);
}

std::string
build_add_chat_members_payload(int64_t chat_id,
                               const std::vector<int64_t> &user_ids) {
  return std::format(
      R"({{"@type": "addChatMembers", "chat_id": {}, "user_ids": {}}})",
      chat_id, format_int64_array(user_ids));
}

std::string build_ban_chat_member_payload(int64_t chat_id, int64_t member_id,
                                          int32_t banned_until_date,
                                          bool revoke_messages) {
  return std::format(
      R"({{"@type": "banChatMember", "chat_id": {}, "member_id": {}, "banned_until_date": {}, "revoke_messages": {}}})",
      chat_id, build_message_sender_json(member_id), banned_until_date,
      bool_json(revoke_messages));
}

std::string build_promote_chat_member_payload(int64_t chat_id,
                                              int64_t member_id,
                                              const ChatAdminRights &rights,
                                              bool can_be_edited) {
  return std::format(
      R"({{"@type": "setChatMemberStatus", "chat_id": {}, "member_id": {}, )"
      R"("status": {{"@type": "chatMemberStatusAdministrator", "can_be_edited": {}, "rights": {}}}}})",
      chat_id, build_message_sender_json(member_id), bool_json(can_be_edited),
      build_chat_administrator_rights_json(rights));
}

std::string
build_restrict_chat_member_payload(int64_t chat_id, int64_t member_id,
                                   const ChatPermissionsOptions &permissions,
                                   int32_t restricted_until_date,
                                   bool is_member) {
  return std::format(
      R"({{"@type": "setChatMemberStatus", "chat_id": {}, "member_id": {}, )"
      R"("status": {{"@type": "chatMemberStatusRestricted", "is_member": {}, "restricted_until_date": {}, "permissions": {}}}}})",
      chat_id, build_message_sender_json(member_id), bool_json(is_member),
      restricted_until_date, build_chat_permissions_json(permissions));
}

std::string build_unban_chat_member_payload(int64_t chat_id,
                                            int64_t member_id) {
  return std::format(
      R"({{"@type": "setChatMemberStatus", "chat_id": {}, "member_id": {}, "status": {{"@type": "chatMemberStatusLeft"}}}})",
      chat_id, build_message_sender_json(member_id));
}

std::string build_set_chat_member_regular_payload(int64_t chat_id,
                                                  int64_t member_id,
                                                  int32_t member_until_date) {
  return std::format(
      R"({{"@type": "setChatMemberStatus", "chat_id": {}, "member_id": {}, "status": {{"@type": "chatMemberStatusMember", "member_until_date": {}}}}})",
      chat_id, build_message_sender_json(member_id), member_until_date);
}

std::string build_set_chat_member_tag_payload(int64_t chat_id, int64_t user_id,
                                              std::string_view tag) {
  return std::format(
      R"({{"@type": "setChatMemberTag", "chat_id": {}, "user_id": {}, "tag": "{}"}})",
      chat_id, user_id, escape_json_string(tag));
}

std::string build_transfer_chat_ownership_payload(int64_t chat_id,
                                                  int64_t user_id,
                                                  std::string_view password) {
  return std::format(
      R"({{"@type": "transferChatOwnership", "chat_id": {}, "user_id": {}, "password": "{}"}})",
      chat_id, user_id, escape_json_string(password));
}

std::string build_get_chat_event_log_payload(const ChatEventLogOptions &opts) {
  const std::string filters_json =
      opts.has_filters ? build_event_log_filters_json(opts.filters) : "null";
  return std::format(
      R"({{"@type": "getChatEventLog", "chat_id": {}, "query": "{}", "from_event_id": "{}", "limit": {}, "filters": {}, "user_ids": {}}})",
      opts.chat_id, escape_json_string(opts.query), opts.from_event_id,
      opts.limit, filters_json, format_int64_array(opts.user_ids));
}

std::string
build_get_chat_invite_links_payload(const ChatInviteLinksOptions &opts) {
  return std::format(
      R"({{"@type": "getChatInviteLinks", "chat_id": {}, "creator_user_id": {}, "is_revoked": {}, )"
      R"("offset_date": {}, "offset_invite_link": "{}", "limit": {}}})",
      opts.chat_id, opts.creator_user_id, bool_json(opts.is_revoked),
      opts.offset_date, escape_json_string(opts.offset_invite_link),
      opts.limit);
}

std::string build_get_chat_invite_link_payload(int64_t chat_id,
                                               std::string_view invite_link) {
  return std::format(
      R"({{"@type": "getChatInviteLink", "chat_id": {}, "invite_link": "{}"}})",
      chat_id, escape_json_string(invite_link));
}

std::string
build_create_chat_invite_link_payload(const ChatInviteLinkCreateOptions &opts) {
  return std::format(
      R"({{"@type": "createChatInviteLink", "chat_id": {}, "name": "{}", "expiration_date": {}, "member_limit": {}, "creates_join_request": {}}})",
      opts.chat_id, escape_json_string(opts.name), opts.expiration_date,
      opts.member_limit, bool_json(opts.creates_join_request));
}

std::string
build_edit_chat_invite_link_payload(const ChatInviteLinkEditOptions &opts) {
  return std::format(
      R"({{"@type": "editChatInviteLink", "chat_id": {}, "invite_link": "{}", "name": "{}", "expiration_date": {}, "member_limit": {}, "creates_join_request": {}}})",
      opts.chat_id, escape_json_string(opts.invite_link),
      escape_json_string(opts.name), opts.expiration_date, opts.member_limit,
      bool_json(opts.creates_join_request));
}

std::string
build_revoke_chat_invite_link_payload(int64_t chat_id,
                                      std::string_view invite_link) {
  return std::format(
      R"({{"@type": "revokeChatInviteLink", "chat_id": {}, "invite_link": "{}"}})",
      chat_id, escape_json_string(invite_link));
}

std::string build_check_chat_invite_link_payload(std::string_view invite_link) {
  return std::format(
      R"({{"@type": "checkChatInviteLink", "invite_link": "{}"}})",
      escape_json_string(invite_link));
}

std::string
build_join_chat_by_invite_link_payload(std::string_view invite_link) {
  return std::format(
      R"({{"@type": "joinChatByInviteLink", "invite_link": "{}"}})",
      escape_json_string(invite_link));
}

std::string
build_get_chat_join_requests_payload(const ChatJoinRequestsOptions &opts) {
  return std::format(
      R"({{"@type": "getChatJoinRequests", "chat_id": {}, "invite_link": "{}", "query": "{}", "offset_request": null, "limit": {}}})",
      opts.chat_id, escape_json_string(opts.invite_link),
      escape_json_string(opts.query), opts.limit);
}

std::string build_process_chat_join_request_payload(int64_t chat_id,
                                                    int64_t user_id,
                                                    bool approve) {
  return std::format(
      R"({{"@type": "processChatJoinRequest", "chat_id": {}, "user_id": {}, "approve": {}}})",
      chat_id, user_id, bool_json(approve));
}

std::string build_process_chat_join_requests_payload(
    int64_t chat_id, std::string_view invite_link, bool approve) {
  return std::format(
      R"({{"@type": "processChatJoinRequests", "chat_id": {}, "invite_link": "{}", "approve": {}}})",
      chat_id, escape_json_string(invite_link), bool_json(approve));
}

std::string_view build_get_contacts_payload() {
  return R"({"@type": "getContacts"})";
}

std::string build_add_contact_payload(int64_t user_id,
                                      const ImportedContactOptions &contact,
                                      bool share_phone_number) {
  return std::format(
      R"({{"@type": "addContact", "user_id": {}, "contact": {}, "share_phone_number": {}}})",
      user_id, build_imported_contact_json(contact),
      bool_json(share_phone_number));
}

std::string
build_remove_contacts_payload(const std::vector<int64_t> &user_ids) {
  return std::format(R"({{"@type": "removeContacts", "user_ids": {}}})",
                     format_int64_array(user_ids));
}

std::string build_import_contacts_payload(
    const std::vector<ImportedContactOptions> &contacts) {
  std::ostringstream out;
  out << R"({"@type": "importContacts", "contacts": [)";
  for (size_t i = 0; i < contacts.size(); ++i) {
    if (i > 0) {
      out << ", ";
    }
    out << build_imported_contact_json(contacts[i]);
  }
  out << "]}";
  return out.str();
}

std::string build_get_user_payload(int64_t user_id) {
  return std::format(R"({{"@type": "getUser", "user_id": {}}})", user_id);
}

std::string build_get_user_full_info_payload(int64_t user_id) {
  return std::format(R"({{"@type": "getUserFullInfo", "user_id": {}}})",
                     user_id);
}

std::string build_get_user_profile_photos_payload(int64_t user_id,
                                                  int32_t offset,
                                                  int32_t limit) {
  return std::format(
      R"({{"@type": "getUserProfilePhotos", "user_id": {}, "offset": {}, "limit": {}}})",
      user_id, offset, limit);
}

ChatPhotoKind resolve_chat_photo_kind(const InputChatPhotoOptions &opts) {
  if (opts.kind != ChatPhotoKind::Auto) {
    return opts.kind;
  }
  const std::string ext = str::to_lower_ascii(
      std::filesystem::path(opts.file_path).extension().string());
  if (ext == ".mp4" || ext == ".m4v" || ext == ".mov" || ext == ".webm" ||
      ext == ".mkv" || ext == ".avi") {
    return ChatPhotoKind::Animation;
  }
  return ChatPhotoKind::Static;
}

std::string build_input_chat_photo_json(const InputChatPhotoOptions &opts) {
  switch (resolve_chat_photo_kind(opts)) {
  case ChatPhotoKind::Clear:
    return "null";
  case ChatPhotoKind::Previous:
    return std::format(
        R"({{"@type": "inputChatPhotoPrevious", "chat_photo_id": "{}"}})",
        opts.previous_photo_id);
  case ChatPhotoKind::Animation:
    return std::format(
        R"({{"@type": "inputChatPhotoAnimation", )"
        R"("animation": {{"@type": "inputFileLocal", "path": "{}"}}, )"
        R"("main_frame_timestamp": {}}})",
        escape_json_string(safe_absolute_path(opts.file_path)),
        opts.main_frame_timestamp);
  case ChatPhotoKind::Sticker: {
    const std::string sticker_type_json =
        (opts.custom_emoji_id != 0)
            ? std::format(R"({{"@type": "chatPhotoStickerTypeCustomEmoji", )"
                          R"("custom_emoji_id": "{}"}})",
                          opts.custom_emoji_id)
            : std::format(R"({{"@type": "chatPhotoStickerTypeRegularOrMask", )"
                          R"("sticker_set_id": "{}", "sticker_id": "{}"}})",
                          opts.sticker_set_id, opts.sticker_id);
    return std::format(
        R"({{"@type": "inputChatPhotoSticker", "sticker": )"
        R"({{"@type": "chatPhotoSticker", "type": {}, )"
        R"("background_fill": {{"@type": "backgroundFillSolid", "color": {}}}}}}})",
        sticker_type_json, opts.bg_color);
  }
  case ChatPhotoKind::Auto:
  case ChatPhotoKind::Static:
    return std::format(
        R"({{"@type": "inputChatPhotoStatic", "photo": {{"@type": "inputFileLocal", "path": "{}"}}}})",
        escape_json_string(safe_absolute_path(opts.file_path)));
  }
  return "null";
}

std::string build_set_profile_photo_payload(const InputChatPhotoOptions &photo,
                                            bool is_public) {
  return std::format(
      R"({{"@type": "setProfilePhoto", "photo": {}, "is_public": {}}})",
      build_input_chat_photo_json(photo), is_public ? "true" : "false");
}

std::string build_delete_profile_photo_payload(int64_t profile_photo_id) {
  return std::format(
      R"({{"@type": "deleteProfilePhoto", "profile_photo_id": "{}"}})",
      profile_photo_id);
}

std::string build_set_chat_photo_payload(int64_t chat_id,
                                         const InputChatPhotoOptions &photo) {
  return std::format(
      R"({{"@type": "setChatPhoto", "chat_id": {}, "photo": {}}})", chat_id,
      build_input_chat_photo_json(photo));
}

std::string build_set_user_personal_profile_photo_payload(
    int64_t user_id, const InputChatPhotoOptions &photo) {
  return std::format(
      R"({{"@type": "setUserPersonalProfilePhoto", "user_id": {}, "photo": {}}})",
      user_id, build_input_chat_photo_json(photo));
}

std::string
build_suggest_user_profile_photo_payload(int64_t user_id,
                                         const InputChatPhotoOptions &photo) {
  return std::format(
      R"({{"@type": "suggestUserProfilePhoto", "user_id": {}, "photo": {}}})",
      user_id, build_input_chat_photo_json(photo));
}

std::string
build_set_bot_profile_photo_payload(int64_t bot_user_id,
                                    const InputChatPhotoOptions &photo) {
  return std::format(
      R"({{"@type": "setBotProfilePhoto", "bot_user_id": {}, "photo": {}}})",
      bot_user_id, build_input_chat_photo_json(photo));
}

std::string build_set_message_sender_block_list_payload(int64_t sender_id,
                                                        bool blocked,
                                                        bool stories_only) {
  const std::string list_part =
      blocked ? block_list_json(stories_only) : "null";
  return std::format(
      R"({{"@type": "setMessageSenderBlockList", "sender_id": {}, "block_list": {}}})",
      build_message_sender_json(sender_id), list_part);
}

std::string build_get_blocked_message_senders_payload(bool stories_only,
                                                      int32_t offset,
                                                      int32_t limit) {
  return std::format(
      R"({{"@type": "getBlockedMessageSenders", "block_list": {}, "offset": {}, "limit": {}}})",
      block_list_json(stories_only), offset, limit);
}

std::string
build_get_saved_messages_tags_payload(int64_t saved_messages_topic_id) {
  return std::format(
      R"({{"@type": "getSavedMessagesTags", "saved_messages_topic_id": {}}})",
      saved_messages_topic_id);
}

std::string build_set_saved_messages_tag_label_payload(std::string_view emoji,
                                                       int64_t custom_emoji_id,
                                                       std::string_view label) {
  return std::format(
      R"({{"@type": "setSavedMessagesTagLabel", "tag": {}, "label": "{}"}})",
      build_reaction_type_json(emoji, custom_emoji_id),
      escape_json_string(label));
}

std::string
build_search_saved_messages_payload(const SavedMessagesSearchOptions &opts) {
  const std::string tag_json =
      (!opts.tag_emoji.empty() || opts.tag_custom_emoji_id > 0)
          ? build_reaction_type_json(opts.tag_emoji, opts.tag_custom_emoji_id)
          : "null";
  return std::format(
      R"({{"@type": "searchSavedMessages", "saved_messages_topic_id": {}, "tag": {}, "query": "{}", "from_message_id": {}, "offset": {}, "limit": {}}})",
      opts.saved_messages_topic_id, tag_json, escape_json_string(opts.query),
      opts.from_message_id, opts.offset, opts.limit);
}

std::string_view build_get_active_sessions_payload() {
  return R"({"@type": "getActiveSessions"})";
}

std::string build_terminate_session_payload(int64_t session_id) {
  return std::format(R"({{"@type": "terminateSession", "session_id": "{}"}})",
                     session_id);
}

std::string_view build_terminate_all_other_sessions_payload() {
  return R"({"@type": "terminateAllOtherSessions"})";
}

std::string_view build_get_joined_communities_payload() {
  return R"({"@type": "getJoinedCommunities"})";
}

std::string build_get_community_full_info_payload(int64_t community_id) {
  return std::format(
      R"({{"@type": "getCommunityFullInfo", "community_id": {}}})",
      community_id);
}

std::string build_get_community_member_chats_payload(int64_t community_id,
                                                     int64_t member_id) {
  return std::format(
      R"({{"@type": "getCommunityMemberChats", "community_id": {}, "member_id": {}}})",
      community_id, build_message_sender_json(member_id));
}

std::string_view build_get_suitable_community_chats_payload() {
  return R"({"@type": "getSuitableCommunityChats"})";
}

std::string build_create_community_payload(std::string_view name,
                                           int64_t chat_id,
                                           bool is_chat_hidden) {
  return std::format(
      R"({{"@type": "createCommunity", "name": "{}", "chat_id": {}, "is_chat_hidden": {}}})",
      escape_json_string(name), chat_id, is_chat_hidden ? "true" : "false");
}

std::string build_set_community_name_payload(int64_t community_id,
                                             std::string_view name) {
  return std::format(
      R"({{"@type": "setCommunityName", "community_id": {}, "name": "{}"}})",
      community_id, escape_json_string(name));
}

std::string
build_set_community_photo_payload(int64_t community_id,
                                  const InputChatPhotoOptions &photo) {
  return std::format(
      R"({{"@type": "setCommunityPhoto", "community_id": {}, "photo": {}}})",
      community_id, build_input_chat_photo_json(photo));
}

std::string build_add_community_chat_payload(int64_t community_id,
                                             int64_t chat_id, bool is_hidden) {
  return std::format(
      R"({{"@type": "addCommunityChat", "community_id": {}, "chat_id": {}, "is_hidden": {}}})",
      community_id, chat_id, is_hidden ? "true" : "false");
}

std::string build_remove_community_chat_payload(int64_t community_id,
                                                int64_t chat_id) {
  return std::format(
      R"({{"@type": "removeCommunityChat", "community_id": {}, "chat_id": {}}})",
      community_id, chat_id);
}

std::string build_get_community_add_chat_requests_payload(
    int64_t community_id, std::string_view offset, int32_t limit) {
  return std::format(
      R"({{"@type": "getCommunityAddChatRequests", "community_id": {}, "offset": "{}", "limit": {}}})",
      community_id, escape_json_string(offset), limit);
}

std::string build_process_community_add_chat_request_payload(
    int64_t community_id, int64_t chat_id, bool approve) {
  return std::format(
      R"({{"@type": "processCommunityAddChatRequest", "community_id": {}, "chat_id": {}, "approve": {}}})",
      community_id, chat_id, approve ? "true" : "false");
}

std::string
build_process_community_add_chat_requests_payload(int64_t community_id,
                                                  bool approve) {
  return std::format(
      R"({{"@type": "processCommunityAddChatRequests", "community_id": {}, "approve": {}}})",
      community_id, approve ? "true" : "false");
}

std::string build_delete_community_payload(int64_t community_id) {
  return std::format(R"({{"@type": "deleteCommunity", "community_id": {}}})",
                     community_id);
}

} // namespace grm::payloads
