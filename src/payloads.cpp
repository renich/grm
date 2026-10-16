#include "grm/payloads.hpp"
#include "grm/json_utils.hpp"
#include <format>

namespace grm::payloads {

std::string build_create_group_payload(std::string_view title,
                                       const std::vector<int64_t> &user_ids) {
  std::string user_ids_str = "[";
  for (size_t i = 0; i < user_ids.size(); ++i) {
    if (i > 0)
      user_ids_str += ", ";
    user_ids_str += std::to_string(user_ids[i]);
  }
  user_ids_str += "]";

  if (user_ids.empty()) {
    return std::format(
        R"({{
          "@type": "createNewBasicGroupChat",
          "title": "{}"
        }})",
        escape_json_string(title));
  }

  return std::format(
      R"({{
        "@type": "createNewBasicGroupChat",
        "title": "{}",
        "user_ids": {}
      }})",
      escape_json_string(title), user_ids_str);
}

std::string build_create_channel_payload(std::string_view title,
                                         std::string_view description) {
  return std::format(
      R"({{
        "@type": "createNewSupergroupChat",
        "title": "{}",
        "is_forum": false,
        "is_channel": true,
        "description": "{}"
      }})",
      escape_json_string(title), escape_json_string(description));
}

std::string build_set_chat_title_payload(int64_t chat_id,
                                         std::string_view title) {
  return std::format(
      R"({{
        "@type": "setChatTitle",
        "chat_id": {},
        "title": "{}"
      }})",
      chat_id, escape_json_string(title));
}

std::string build_pin_chat_message_payload(int64_t chat_id, int64_t message_id,
                                           bool disable_notification,
                                           bool only_for_self) {
  return std::format(
      R"({{
        "@type": "pinChatMessage",
        "chat_id": {},
        "message_id": {},
        "disable_notification": {},
        "only_for_self": {}
      }})",
      chat_id, message_id, disable_notification ? "true" : "false",
      only_for_self ? "true" : "false");
}

std::string build_unpin_chat_message_payload(int64_t chat_id,
                                             int64_t message_id) {
  return std::format(
      R"({{
        "@type": "unpinChatMessage",
        "chat_id": {},
        "message_id": {}
      }})",
      chat_id, message_id);
}

std::string build_unpin_all_chat_messages_payload(int64_t chat_id) {
  return std::format(
      R"({{
        "@type": "unpinAllChatMessages",
        "chat_id": {}
      }})",
      chat_id);
}

std::string build_create_topic_payload(int64_t chat_id, std::string_view name,
                                       int32_t icon_color,
                                       int64_t icon_emoji_id) {
  if (icon_color != 0 || icon_emoji_id != 0) {
    return std::format(
        R"({{
          "@type": "createForumTopic",
          "chat_id": {},
          "name": "{}",
          "icon": {{
            "@type": "forumTopicIcon",
            "color": {},
            "custom_emoji_id": {}
          }}
        }})",
        chat_id, escape_json_string(name), icon_color, icon_emoji_id);
  }

  return std::format(
      R"({{
        "@type": "createForumTopic",
        "chat_id": {},
        "name": "{}"
      }})",
      chat_id, escape_json_string(name));
}

std::string build_edit_topic_payload(int64_t chat_id, int64_t topic_id,
                                     std::string_view name, bool edit_icon,
                                     int64_t icon_emoji_id) {
  return std::format(
      R"({{
        "@type": "editForumTopic",
        "chat_id": {},
        "message_thread_id": {},
        "forum_topic_id": {},
        "name": "{}",
        "edit_icon_custom_emoji": {},
        "icon_custom_emoji_id": {}
      }})",
      chat_id, topic_id, topic_id, escape_json_string(name),
      edit_icon ? "true" : "false", icon_emoji_id);
}

std::string build_toggle_topic_close_payload(int64_t chat_id, int64_t topic_id,
                                             bool is_closed) {
  return std::format(
      R"({{
        "@type": "toggleForumTopicIsClosed",
        "chat_id": {},
        "message_thread_id": {},
        "forum_topic_id": {},
        "is_closed": {}
      }})",
      chat_id, topic_id, topic_id, is_closed ? "true" : "false");
}

std::string build_delete_topic_payload(int64_t chat_id, int64_t topic_id) {
  return std::format(
      R"({{
        "@type": "deleteForumTopic",
        "chat_id": {},
        "message_thread_id": {},
        "forum_topic_id": {}
      }})",
      chat_id, topic_id, topic_id);
}

std::string build_edit_message_payload(int64_t chat_id, int64_t message_id,
                                       std::string_view text_json) {
  return std::format(
      R"({{
        "@type": "editMessageText",
        "chat_id": {},
        "message_id": {},
        "input_message_content": {{
          "@type": "inputMessageText",
          "text": {}
        }}
      }})",
      chat_id, message_id, text_json);
}

std::string build_delete_messages_payload(
    int64_t chat_id, const std::vector<int64_t> &message_ids, bool revoke) {
  std::string ids_str = "[";
  for (size_t i = 0; i < message_ids.size(); ++i) {
    if (i > 0)
      ids_str += ", ";
    ids_str += std::to_string(message_ids[i]);
  }
  ids_str += "]";

  return std::format(
      R"({{
        "@type": "deleteMessages",
        "chat_id": {},
        "message_ids": {},
        "revoke": {}
      }})",
      chat_id, ids_str, revoke ? "true" : "false");
}

std::string build_send_message_reply_payload(int64_t chat_id,
                                             int64_t reply_to_id,
                                             std::string_view text_json) {
  return std::format(
      R"({{
        "@type": "sendMessage",
        "chat_id": {},
        "reply_to": {{
          "@type": "inputMessageReplyToMessage",
          "message_id": {}
        }},
        "input_message_content": {{
          "@type": "inputMessageText",
          "text": {}
        }}
      }})",
      chat_id, reply_to_id, text_json);
}

std::string
build_forward_messages_payload(int64_t to_chat_id, int64_t from_chat_id,
                               const std::vector<int64_t> &message_ids,
                               int64_t topic_id, bool send_copy,
                               bool remove_caption) {
  std::string topic_part =
      (topic_id > 0)
          ? std::format(
                R"(, "topic_id": {{"@type": "messageTopicForum", "forum_topic_id": {}}})",
                topic_id)
          : R"(, "topic_id": null)";

  std::string msg_ids_str;
  for (size_t i = 0; i < message_ids.size(); ++i) {
    if (i > 0) {
      msg_ids_str += ", ";
    }
    msg_ids_str += std::to_string(message_ids[i]);
  }

  return std::format(
      R"({{
        "@type": "forwardMessages",
        "chat_id": {},
        "from_chat_id": {},
        "message_ids": [{}],
        "options": null,
        "send_copy": {},
        "remove_caption": {}{}
      }})",
      to_chat_id, from_chat_id, msg_ids_str, send_copy ? "true" : "false",
      remove_caption ? "true" : "false", topic_part);
}

std::string build_parse_markdown_payload(std::string_view text) {
  return std::format(
      R"({{
        "@type": "parseMarkdown",
        "text": {{
          "@type": "formattedText",
          "text": "{}",
          "entities": []
        }}
      }})",
      escape_json_string(text));
}

} // namespace grm::payloads
