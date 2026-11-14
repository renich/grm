#include "grm/payloads.hpp"
#include "grm/json_utils.hpp"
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
    return std::format(
        R"({{"@type": "reactionTypeCustomEmoji", "custom_emoji_id": {}}})",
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

} // namespace grm::payloads
