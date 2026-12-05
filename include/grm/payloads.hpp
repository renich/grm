/// @file payloads.hpp
/// @brief Centralized TDLib 1.8.70 JSON request payload builders.
///
/// Encapsulates schema details (flattened `setTdlibParameters`, `topic_id`
/// forum wrapping, sorted `forwardMessages`, folder CRUD, emoji status, and
/// stories) so command handlers remain free of raw JSON assembly.
#pragma once

#include "grm/uploader.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace grm::payloads {

struct CreateSupergroupOptions {
  std::string_view title;
  bool is_forum{false};
  bool is_channel{false};
  std::string_view description;
};

struct ReactionOptions {
  int64_t chat_id{0};
  int64_t message_id{0};
  std::string_view emoji;
  int64_t custom_emoji_id{0};
  bool is_big{false};
  bool update_recent_reactions{true};
};

struct ForwardOptions {
  int64_t to_chat_id{0};
  int64_t from_chat_id{0};
  std::vector<int64_t> message_ids;
  SendOptions send_options{};
  bool send_copy{false};
  bool remove_caption{false};
};

struct MessageLinkOptions {
  int64_t chat_id{0};
  int64_t message_id{0};
  bool for_album{false};
  bool in_message_thread{false};
};

// Chat CRUD & lifecycle payloads
std::string
build_create_group_payload(std::string_view title,
                           const std::vector<int64_t> &user_ids = {});
std::string build_create_channel_payload(std::string_view title,
                                         std::string_view description = "");
std::string
build_create_supergroup_payload(const CreateSupergroupOptions &opts);
std::string build_set_chat_title_payload(int64_t chat_id,
                                         std::string_view title);
std::string build_set_supergroup_username_payload(int64_t supergroup_id,
                                                  std::string_view username);
std::string build_get_supergroup_payload(int64_t supergroup_id);
std::string build_get_basic_group_full_info_payload(int64_t basic_group_id);
std::string build_get_supergroup_full_info_payload(int64_t supergroup_id);
std::string build_leave_chat_payload(int64_t chat_id);
std::string build_add_chat_to_archive_payload(int64_t chat_id, bool archive);
std::string build_add_chat_to_folder_payload(int64_t chat_id,
                                             int32_t folder_id);
std::string build_set_chat_mute_payload(int64_t chat_id,
                                        int32_t mute_for_seconds);
std::string build_toggle_chat_unread_payload(int64_t chat_id,
                                             bool is_marked_as_unread);
std::string build_pin_chat_message_payload(int64_t chat_id, int64_t message_id,
                                           bool disable_notification = false,
                                           bool only_for_self = false);
std::string build_unpin_chat_message_payload(int64_t chat_id,
                                             int64_t message_id);
std::string build_unpin_all_chat_messages_payload(int64_t chat_id);

// Topic CRUD & link payloads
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
std::string build_get_forum_topic_link_payload(int64_t chat_id,
                                               int32_t forum_topic_id);

// Message CRUD, reactions, read receipts, drafts, scheduling & links
std::string build_edit_message_payload(int64_t chat_id, int64_t message_id,
                                       std::string_view text_json);
std::string
build_edit_message_caption_payload(int64_t chat_id, int64_t message_id,
                                   std::string_view caption_json,
                                   bool show_caption_above_media = false);
std::string
build_edit_message_media_payload(int64_t chat_id, int64_t message_id,
                                 std::string_view input_message_content_json);
std::string
build_edit_message_scheduling_state_payload(int64_t chat_id, int64_t message_id,
                                            int32_t schedule_date,
                                            bool when_online = false);
std::string build_get_chat_scheduled_messages_payload(int64_t chat_id);
std::string
build_delete_messages_payload(int64_t chat_id,
                              const std::vector<int64_t> &message_ids,
                              bool revoke = true);
std::string build_send_message_reply_payload(int64_t chat_id,
                                             int64_t reply_to_id,
                                             std::string_view text_json);
std::string build_send_message_payload(int64_t chat_id,
                                       std::string_view text_json,
                                       const SendOptions &opts = {});
std::string
build_forward_messages_payload(int64_t to_chat_id, int64_t from_chat_id,
                               const std::vector<int64_t> &message_ids,
                               int64_t topic_id = 0, bool send_copy = false,
                               bool remove_caption = false);
std::string build_forward_messages_payload(const ForwardOptions &opts);
std::string build_parse_markdown_payload(std::string_view text);
std::string build_add_message_reaction_payload(const ReactionOptions &opts);
std::string build_remove_message_reaction_payload(const ReactionOptions &opts);
std::string build_get_message_added_reactions_payload(
    int64_t chat_id, int64_t message_id, std::string_view emoji = "",
    int64_t custom_emoji_id = 0, std::string_view offset = "",
    int32_t limit = 50);
std::string build_view_messages_payload(int64_t chat_id,
                                        const std::vector<int64_t> &message_ids,
                                        bool force_read = true);
std::string build_close_chat_payload(int64_t chat_id);
struct DraftOptions {
  int64_t topic_id{0};
  int64_t reply_to_message_id{0};
};

std::string build_set_chat_draft_message_payload(int64_t chat_id,
                                                 std::string_view text_json,
                                                 const DraftOptions &opts = {});
std::string build_clear_chat_draft_message_payload(int64_t chat_id,
                                                   int64_t topic_id = 0);
std::string build_get_message_link_payload(const MessageLinkOptions &opts);

// Folder, emoji status, story & file payloads
struct ChatFolderPayloadOptions {
  std::string_view title;
  std::string_view icon;
  int32_t color_id{-1};
  bool is_shareable{false};
  bool animate_custom_emoji{true};
  std::string_view name_json_override;
  std::string_view icon_json_override;
  std::vector<int64_t> pinned_chat_ids;
  std::vector<int64_t> included_chat_ids;
  std::vector<int64_t> excluded_chat_ids;
  bool exclude_muted{false};
  bool exclude_read{false};
  bool exclude_archived{false};
  bool include_contacts{false};
  bool include_non_contacts{false};
  bool include_bots{false};
  bool include_groups{false};
  bool include_channels{false};
};

std::string
build_create_chat_folder_payload(const ChatFolderPayloadOptions &opts);
std::string
build_edit_chat_folder_payload(int32_t chat_folder_id,
                               const ChatFolderPayloadOptions &opts);
std::string build_delete_chat_folder_payload(int32_t chat_folder_id);
std::string build_create_chat_folder_invite_link_payload(
    int32_t chat_folder_id, std::string_view name,
    const std::vector<int64_t> &chat_ids);
std::string build_get_chat_folder_invite_links_payload(int32_t chat_folder_id);
std::string
build_delete_chat_folder_invite_link_payload(int32_t chat_folder_id,
                                             std::string_view invite_link);

struct EmojiStatusPayloadOptions {
  std::string_view custom_emoji_id;
  int64_t chat_id{0};
  int32_t duration_seconds{0};
  int64_t current_time{0};
};

std::string
build_set_emoji_status_payload(const EmojiStatusPayloadOptions &opts);
std::string build_clear_emoji_status_payload(int64_t chat_id = 0);

struct StoryPostPayloadOptions {
  int64_t chat_id{0};
  std::string_view photo_path;
  std::string_view video_path;
  std::string_view formatted_caption_json;
  std::string_view link_url;
  std::string_view reaction_emoji;
  std::string_view privacy{"everyone"};
  int32_t active_period{86400};
  bool is_pinned{false};
  bool protect_content{false};
};

struct StoryEditPayloadOptions {
  std::string_view photo_path;
  std::string_view video_path;
  bool has_caption{false};
  std::string_view formatted_caption_json;
  bool has_areas{false};
  std::string_view link_url;
  std::string_view reaction_emoji;
};

std::string build_story_areas_json(std::string_view link_url,
                                   std::string_view reaction_emoji);
std::string build_post_story_payload(const StoryPostPayloadOptions &opts);
std::string build_edit_story_payload(int64_t chat_id, int32_t story_id,
                                     const StoryEditPayloadOptions &opts);
std::string build_get_chat_active_stories_payload(int64_t chat_id);
std::string build_delete_story_payload(int64_t chat_id, int32_t story_id);
std::string build_pin_story_payload(int64_t chat_id, int32_t story_id,
                                    bool is_pinned);
std::string build_set_story_reaction_payload(int64_t chat_id, int32_t story_id,
                                             std::string_view emoji);
std::string build_set_story_privacy_payload(int32_t story_id,
                                            std::string_view privacy);

std::string build_get_file_payload(int32_t file_id);

// Member & moderation payloads (TDLib 1.8.70)
/// Supergroup member list filter kind mapped to `SupergroupMembersFilter`.
enum class SupergroupMemberFilterKind : std::uint8_t {
  Recent,
  Contacts,
  Administrators,
  Search,
  Restricted,
  Banned,
  Mention,
  Bots,
};

/// Options for `getSupergroupMembers` payload generation.
struct SupergroupMembersOptions {
  int64_t supergroup_id{0};
  SupergroupMemberFilterKind filter{SupergroupMemberFilterKind::Recent};
  std::string_view query;
  int64_t topic_id{0};
  int32_t offset{0};
  int32_t limit{50};
};

/// Chat member search filter kind mapped to `ChatMembersFilter`.
enum class ChatMemberFilterKind : std::uint8_t {
  All,
  Contacts,
  Administrators,
  Members,
  Restricted,
  Banned,
  Bots,
  Mention,
};

/// Options for `searchChatMembers` payload generation.
struct SearchChatMembersOptions {
  int64_t chat_id{0};
  std::string_view query;
  int32_t limit{50};
  ChatMemberFilterKind filter{ChatMemberFilterKind::All};
  int64_t topic_id{0};
};

/// Granular TDLib 1.8.70 `chatAdministratorRights` flags (18 fields).
struct ChatAdminRights {
  bool can_manage_chat{false};
  bool can_change_info{false};
  bool can_post_messages{false};
  bool can_edit_messages{false};
  bool can_delete_messages{false};
  bool can_invite_users{false};
  bool can_restrict_members{false};
  bool can_pin_messages{false};
  bool can_manage_topics{false};
  bool can_promote_members{false};
  bool can_manage_video_chats{false};
  bool can_post_stories{false};
  bool can_edit_stories{false};
  bool can_delete_stories{false};
  bool can_manage_direct_messages{false};
  bool can_manage_tags{false};
  bool can_send_welcome_messages{false};
  bool is_anonymous{false};
};

/// Granular TDLib 1.8.70 `chatPermissions` flags (16 fields).
struct ChatPermissionsOptions {
  bool can_send_basic_messages{false};
  bool can_send_audios{false};
  bool can_send_documents{false};
  bool can_send_photos{false};
  bool can_send_videos{false};
  bool can_send_video_notes{false};
  bool can_send_voice_notes{false};
  bool can_send_polls{false};
  bool can_send_other_messages{false};
  bool can_add_link_previews{false};
  bool can_react_to_messages{false};
  bool can_edit_tag{false};
  bool can_change_info{false};
  bool can_invite_users{false};
  bool can_pin_messages{false};
  bool can_create_topics{false};
};

/// TDLib 1.8.70 `chatEventLogFilters` flags (15 fields).
struct ChatEventLogFiltersOptions {
  bool message_edits{false};
  bool message_deletions{false};
  bool message_pins{false};
  bool member_joins{false};
  bool member_leaves{false};
  bool member_invites{false};
  bool member_promotions{false};
  bool member_restrictions{false};
  bool member_tag_changes{false};
  bool info_changes{false};
  bool setting_changes{false};
  bool invite_link_changes{false};
  bool video_chat_changes{false};
  bool forum_changes{false};
  bool subscription_extensions{false};
};

/// Options for `getChatEventLog` payload generation.
struct ChatEventLogOptions {
  int64_t chat_id{0};
  std::string_view query;
  int64_t from_event_id{0};
  int32_t limit{50};
  bool has_filters{false};
  ChatEventLogFiltersOptions filters{};
  std::vector<int64_t> user_ids;
};

/// Builds `getChat` payload for inspecting chat metadata and permissions.
[[nodiscard]] std::string build_get_chat_payload(int64_t chat_id);
/// Returns static `getMe` payload for resolving the authenticated user.
[[nodiscard]] std::string_view build_get_me_payload();
/// Builds `searchPublicChat` payload for username resolution.
[[nodiscard]] std::string
build_search_public_chat_payload(std::string_view username);
/// Wraps a serialized `MessageSender` object under `{"sender_id": ...}` for
/// `AdminRuntime::resolve_sender_info`.
[[nodiscard]] std::string
build_sender_id_wrapper_json(std::string_view sender_obj_json);
/// Builds `messageSenderChat` (negative ID) or `messageSenderUser` JSON.
[[nodiscard]] std::string build_message_sender_json(int64_t sender_id);
/// Builds `getSupergroupMembers` payload.
[[nodiscard]] std::string
build_get_supergroup_members_payload(const SupergroupMembersOptions &opts);
/// Builds `searchChatMembers` payload.
[[nodiscard]] std::string
build_search_chat_members_payload(const SearchChatMembersOptions &opts);
/// Builds `getChatMember` payload.
[[nodiscard]] std::string build_get_chat_member_payload(int64_t chat_id,
                                                        int64_t member_id);
/// Builds `addChatMember` payload (`forward_limit` clamped to `[0, 100]`).
[[nodiscard]] std::string
build_add_chat_member_payload(int64_t chat_id, int64_t user_id,
                              int32_t forward_limit = 0);
/// Builds `addChatMembers` batch payload.
[[nodiscard]] std::string
build_add_chat_members_payload(int64_t chat_id,
                               const std::vector<int64_t> &user_ids);
/// Builds `banChatMember` payload.
[[nodiscard]] std::string
build_ban_chat_member_payload(int64_t chat_id, int64_t member_id,
                              int32_t banned_until_date = 0,
                              bool revoke_messages = false);
/// Builds `setChatMemberStatus` payload with `chatMemberStatusAdministrator`.
[[nodiscard]] std::string
build_promote_chat_member_payload(int64_t chat_id, int64_t member_id,
                                  const ChatAdminRights &rights,
                                  bool can_be_edited = true);
/// Builds `setChatMemberStatus` payload with `chatMemberStatusRestricted`.
[[nodiscard]] std::string
build_restrict_chat_member_payload(int64_t chat_id, int64_t member_id,
                                   const ChatPermissionsOptions &permissions,
                                   int32_t restricted_until_date = 0,
                                   bool is_member = true);
/// Builds `setChatMemberStatus` payload with `chatMemberStatusLeft`.
[[nodiscard]] std::string build_unban_chat_member_payload(int64_t chat_id,
                                                          int64_t member_id);
/// Builds `setChatMemberStatus` payload with `chatMemberStatusMember`.
[[nodiscard]] std::string
build_set_chat_member_regular_payload(int64_t chat_id, int64_t member_id,
                                      int32_t member_until_date = 0);
/// Builds `setChatMemberTag` payload (empty `tag` clears the member tag).
[[nodiscard]] std::string
build_set_chat_member_tag_payload(int64_t chat_id, int64_t user_id,
                                  std::string_view tag);
/// Builds `transferChatOwnership` payload.
[[nodiscard]] std::string
build_transfer_chat_ownership_payload(int64_t chat_id, int64_t user_id,
                                      std::string_view password);
/// Builds `getChatEventLog` payload with string-quoted `from_event_id`.
[[nodiscard]] std::string
build_get_chat_event_log_payload(const ChatEventLogOptions &opts);

// Invite link & join request payloads (TDLib 1.8.70)
/// Options for `getChatInviteLinks` payload generation.
struct ChatInviteLinksOptions {
  int64_t chat_id{0};
  int64_t creator_user_id{0};
  bool is_revoked{false};
  int32_t offset_date{0};
  std::string_view offset_invite_link;
  int32_t limit{50};
};

/// Options for `createChatInviteLink` payload generation.
struct ChatInviteLinkCreateOptions {
  int64_t chat_id{0};
  std::string_view name;
  int32_t expiration_date{0};
  int32_t member_limit{0};
  bool creates_join_request{false};
};

/// Options for `editChatInviteLink` payload generation.
struct ChatInviteLinkEditOptions {
  int64_t chat_id{0};
  std::string_view invite_link;
  std::string_view name;
  int32_t expiration_date{0};
  int32_t member_limit{0};
  bool creates_join_request{false};
};

/// Options for `getChatJoinRequests` payload generation.
struct ChatJoinRequestsOptions {
  int64_t chat_id{0};
  std::string_view invite_link;
  std::string_view query;
  int32_t limit{50};
};

/// Builds `getChatInviteLinks` payload.
[[nodiscard]] std::string
build_get_chat_invite_links_payload(const ChatInviteLinksOptions &opts);
/// Builds `getChatInviteLink` payload for fetching a single invite link.
[[nodiscard]] std::string
build_get_chat_invite_link_payload(int64_t chat_id,
                                   std::string_view invite_link);
/// Builds `createChatInviteLink` payload.
[[nodiscard]] std::string
build_create_chat_invite_link_payload(const ChatInviteLinkCreateOptions &opts);
/// Builds `editChatInviteLink` payload.
[[nodiscard]] std::string
build_edit_chat_invite_link_payload(const ChatInviteLinkEditOptions &opts);
/// Builds `revokeChatInviteLink` payload.
[[nodiscard]] std::string
build_revoke_chat_invite_link_payload(int64_t chat_id,
                                      std::string_view invite_link);
/// Builds `checkChatInviteLink` payload.
[[nodiscard]] std::string
build_check_chat_invite_link_payload(std::string_view invite_link);
/// Builds `joinChatByInviteLink` payload.
[[nodiscard]] std::string
build_join_chat_by_invite_link_payload(std::string_view invite_link);
/// Builds `getChatJoinRequests` payload.
[[nodiscard]] std::string
build_get_chat_join_requests_payload(const ChatJoinRequestsOptions &opts);
/// Builds `processChatJoinRequest` payload for a single user.
[[nodiscard]] std::string
build_process_chat_join_request_payload(int64_t chat_id, int64_t user_id,
                                        bool approve);
/// Builds `processChatJoinRequests` payload for bulk approval/denial.
[[nodiscard]] std::string build_process_chat_join_requests_payload(
    int64_t chat_id, std::string_view invite_link, bool approve);

// User, contact, blocklist & Saved Messages payloads (TDLib 1.8.70)
/// Contact entry for `addContact` and `importContacts` (`importedContact`).
struct ImportedContactOptions {
  std::string phone_number;
  std::string first_name;
  std::string last_name;
  std::string note;
};

/// Options for `searchSavedMessages` payload generation.
struct SavedMessagesSearchOptions {
  int64_t saved_messages_topic_id{0};
  std::string_view tag_emoji;
  int64_t tag_custom_emoji_id{0};
  std::string_view query;
  int64_t from_message_id{0};
  int32_t offset{0};
  int32_t limit{50};
};

/// Returns static `getContacts` payload.
[[nodiscard]] std::string_view build_get_contacts_payload();
/// Builds `addContact` payload (allows empty `phone_number` when `user_id >
/// 0`).
[[nodiscard]] std::string
build_add_contact_payload(int64_t user_id,
                          const ImportedContactOptions &contact,
                          bool share_phone_number = false);
/// Builds `removeContacts` payload.
[[nodiscard]] std::string
build_remove_contacts_payload(const std::vector<int64_t> &user_ids);
/// Builds `importContacts` batch payload.
[[nodiscard]] std::string build_import_contacts_payload(
    const std::vector<ImportedContactOptions> &contacts);
/// Builds `getUser` payload.
[[nodiscard]] std::string build_get_user_payload(int64_t user_id);
/// Builds `getUserFullInfo` payload.
[[nodiscard]] std::string build_get_user_full_info_payload(int64_t user_id);
/// Builds `getUserProfilePhotos` payload.
[[nodiscard]] std::string
build_get_user_profile_photos_payload(int64_t user_id, int32_t offset = 0,
                                      int32_t limit = 20);

/// Input kind for `InputChatPhoto` TDLib payloads.
enum class ChatPhotoKind : std::uint8_t {
  Auto,      ///< Detect static vs animation from file extension
  Static,    ///< `inputChatPhotoStatic` (JPEG/image file)
  Animation, ///< `inputChatPhotoAnimation` (square MP4, <= 10s, <= 2MB)
  Previous,  ///< `inputChatPhotoPrevious` (reuse user profile photo ID)
  Sticker,   ///< `inputChatPhotoSticker` (custom emoji/sticker + background)
  Clear,     ///< `null` (remove photo)
};

/// Options for building a TDLib `InputChatPhoto` JSON object.
struct InputChatPhotoOptions {
  ChatPhotoKind kind{ChatPhotoKind::Auto};
  std::string_view file_path;
  double main_frame_timestamp{0.0};
  int64_t previous_photo_id{0};
  int64_t custom_emoji_id{0};
  int64_t sticker_set_id{0};
  int64_t sticker_id{0};
  int32_t bg_color{0x1E88E5};
};

/// Resolves `ChatPhotoKind::Auto` into `Static` or `Animation` by file
/// extension.
[[nodiscard]] ChatPhotoKind
resolve_chat_photo_kind(const InputChatPhotoOptions &opts);
/// Builds a TDLib `InputChatPhoto` JSON object (or `"null"` for `Clear`).
[[nodiscard]] std::string
build_input_chat_photo_json(const InputChatPhotoOptions &opts);
/// Builds `setProfilePhoto` payload for the current user.
[[nodiscard]] std::string
build_set_profile_photo_payload(const InputChatPhotoOptions &photo,
                                bool is_public = false);
/// Builds `deleteProfilePhoto` payload for the current user.
[[nodiscard]] std::string
build_delete_profile_photo_payload(int64_t profile_photo_id);
/// Builds `setChatPhoto` payload for basic groups, supergroups, and channels.
[[nodiscard]] std::string
build_set_chat_photo_payload(int64_t chat_id,
                             const InputChatPhotoOptions &photo);
/// Builds `setUserPersonalProfilePhoto` payload for a contact user.
[[nodiscard]] std::string build_set_user_personal_profile_photo_payload(
    int64_t user_id, const InputChatPhotoOptions &photo);
/// Builds `suggestUserProfilePhoto` payload for another regular user.
[[nodiscard]] std::string
build_suggest_user_profile_photo_payload(int64_t user_id,
                                         const InputChatPhotoOptions &photo);
/// Builds `setBotProfilePhoto` payload for an owned bot.
[[nodiscard]] std::string
build_set_bot_profile_photo_payload(int64_t bot_user_id,
                                    const InputChatPhotoOptions &photo);
/// Builds `setMessageSenderBlockList` payload
/// (`blockListMain`/`blockListStories`/`null`).
[[nodiscard]] std::string
build_set_message_sender_block_list_payload(int64_t sender_id, bool blocked,
                                            bool stories_only = false);
/// Builds `getBlockedMessageSenders` payload.
[[nodiscard]] std::string build_get_blocked_message_senders_payload(
    bool stories_only = false, int32_t offset = 0, int32_t limit = 50);
/// Builds `getSavedMessagesTags` payload.
[[nodiscard]] std::string
build_get_saved_messages_tags_payload(int64_t saved_messages_topic_id = 0);
/// Builds `setSavedMessagesTagLabel` payload.
[[nodiscard]] std::string build_set_saved_messages_tag_label_payload(
    std::string_view emoji, int64_t custom_emoji_id, std::string_view label);
/// Builds `searchSavedMessages` payload.
[[nodiscard]] std::string
build_search_saved_messages_payload(const SavedMessagesSearchOptions &opts);

// Active session payloads (TDLib 1.8.70)
/// Returns static `getActiveSessions` payload.
[[nodiscard]] std::string_view build_get_active_sessions_payload();
/// Builds `terminateSession` payload with string-quoted `session_id`.
[[nodiscard]] std::string build_terminate_session_payload(int64_t session_id);
/// Returns static `terminateAllOtherSessions` payload.
[[nodiscard]] std::string_view build_terminate_all_other_sessions_payload();

// Telegram Communities payloads (TDLib 1.8.71)
/// Returns static `getJoinedCommunities` payload.
[[nodiscard]] std::string_view build_get_joined_communities_payload();
/// Builds `getCommunityFullInfo` payload.
[[nodiscard]] std::string
build_get_community_full_info_payload(int64_t community_id);
/// Builds `getCommunityMemberChats` payload.
[[nodiscard]] std::string
build_get_community_member_chats_payload(int64_t community_id,
                                         int64_t member_id);
/// Returns static `getSuitableCommunityChats` payload.
[[nodiscard]] std::string_view build_get_suitable_community_chats_payload();
/// Builds `createCommunity` payload.
[[nodiscard]] std::string
build_create_community_payload(std::string_view name, int64_t chat_id = 0,
                               bool is_chat_hidden = false);
/// Builds `setCommunityName` payload.
[[nodiscard]] std::string
build_set_community_name_payload(int64_t community_id, std::string_view name);
/// Builds `setCommunityPhoto` payload (`photo` is `InputChatPhoto` or `null`).
[[nodiscard]] std::string
build_set_community_photo_payload(int64_t community_id,
                                  const InputChatPhotoOptions &photo);
/// Builds `addCommunityChat` payload.
[[nodiscard]] std::string
build_add_community_chat_payload(int64_t community_id, int64_t chat_id,
                                 bool is_hidden = false);
/// Builds `removeCommunityChat` payload.
[[nodiscard]] std::string
build_remove_community_chat_payload(int64_t community_id, int64_t chat_id);
/// Builds `getCommunityAddChatRequests` payload.
[[nodiscard]] std::string build_get_community_add_chat_requests_payload(
    int64_t community_id, std::string_view offset = "", int32_t limit = 50);
/// Builds `processCommunityAddChatRequest` payload for a single chat.
[[nodiscard]] std::string
build_process_community_add_chat_request_payload(int64_t community_id,
                                                 int64_t chat_id, bool approve);
/// Builds `processCommunityAddChatRequests` payload for bulk approval/denial.
[[nodiscard]] std::string
build_process_community_add_chat_requests_payload(int64_t community_id,
                                                  bool approve);
/// Builds `deleteCommunity` payload.
[[nodiscard]] std::string build_delete_community_payload(int64_t community_id);

} // namespace grm::payloads
