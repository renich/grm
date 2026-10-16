#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace grm::payloads {

// Chat CRUD payloads
std::string
build_create_group_payload(std::string_view title,
                           const std::vector<int64_t> &user_ids = {});
std::string build_create_channel_payload(std::string_view title,
                                         std::string_view description = "");
std::string build_set_chat_title_payload(int64_t chat_id,
                                         std::string_view title);
std::string build_pin_chat_message_payload(int64_t chat_id, int64_t message_id,
                                           bool disable_notification = false,
                                           bool only_for_self = false);
std::string build_unpin_chat_message_payload(int64_t chat_id,
                                             int64_t message_id);
std::string build_unpin_all_chat_messages_payload(int64_t chat_id);

// Topic CRUD payloads
std::string build_create_topic_payload(int64_t chat_id, std::string_view name,
                                       int32_t icon_color = 0,
                                       int64_t icon_emoji_id = 0);
std::string build_edit_topic_payload(int64_t chat_id, int64_t topic_id,
                                     std::string_view name,
                                     bool edit_icon = false,
                                     int64_t icon_emoji_id = 0);
std::string build_toggle_topic_close_payload(int64_t chat_id, int64_t topic_id,
                                             bool is_closed);
std::string build_delete_topic_payload(int64_t chat_id, int64_t topic_id);

// Message CRUD & Formatting payloads
std::string build_edit_message_payload(int64_t chat_id, int64_t message_id,
                                       std::string_view text_json);
std::string
build_delete_messages_payload(int64_t chat_id,
                              const std::vector<int64_t> &message_ids,
                              bool revoke = true);
std::string build_send_message_reply_payload(int64_t chat_id,
                                             int64_t reply_to_id,
                                             std::string_view text_json);
std::string
build_forward_messages_payload(int64_t to_chat_id, int64_t from_chat_id,
                               const std::vector<int64_t> &message_ids,
                               int64_t topic_id = 0, bool send_copy = false,
                               bool remove_caption = false);
std::string build_parse_markdown_payload(std::string_view text);

} // namespace grm::payloads
