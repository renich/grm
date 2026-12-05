====================================================================
[TECH-013] Administration Suites & TDLib 1.8.70 Payload Architecture
====================================================================

Overview
========

This technical specification defines the modular C++23 command suites and centralized ``grm::payloads`` builders for chat member
moderation, invite links and join requests, user/contact/blocklist/saved-tag management, and active session control (fulfills
``[FUNC-018]`` and ``ADR-004``).

Modular Translation Unit Boundaries
===================================

Each administrative domain is isolated into a decoupled unit wired through ``include/grm/cmd_admin_runtime.hpp``
(``AdminRuntime``, ``AdminError``, ``admin_detail``), ``include/grm/app.hpp``, and ``include/grm/command_specs.hpp``:

* ``src/cmd_member.cpp`` (``get_member_spec()``, ``grm::cmd_member``): Chat member discovery, moderation, granular admin
  promotion, permission restriction, member tags, ownership transfer, and audit-log querying.
* ``src/cmd_invite.cpp`` (``get_invite_spec()``, ``grm::cmd_invite``): Chat invite link lifecycle, ``ChatJoinResult``
  handling, and pending join request inspection/approval/denial.
* ``src/cmd_user.cpp`` (``get_user_spec()``, ``grm::cmd_user``): Address-book contacts, batch contact import, user profile
  inspection, profile photo listing, blocklist management, and Saved Messages tag labels/search.
* ``src/cmd_photo.cpp`` & ``include/grm/cmd_photo.hpp``: Shared photo/avatar parsing, client CWD resolution for daemon IPC, and
  TDLib dispatch for ``grm user set-photo``/``rm-photo`` and ``grm chat set-photo``/``rm-photo``.
* ``src/cmd_session.cpp`` (``get_session_spec()``, ``grm::cmd_session``): Active session inspection and single/bulk session
  termination.
* ``include/grm/payloads.hpp`` & ``src/payloads.cpp``: Centralized JSON payload construction (including ``build_get_chat_payload``,
  ``build_get_me_payload``, ``build_get_chat_invite_link_payload``, ``build_search_public_chat_payload``,
  ``build_sender_id_wrapper_json``, and ``build_message_sender_json``) using ``escape_json_string()``, keeping all
  ``cmd_*.cpp`` files and ``cmd_admin_runtime.hpp`` free of raw inline JSON literals.

TDLib 1.8.70 Payload Contracts (``grm::payloads``)
==================================================

All field names below are verified against TDLib ``1.8.70`` (``td_api.h``):

1. **Member Suite Builders**:

   * ``build_get_supergroup_members_payload`` and ``build_search_chat_members_payload``: Use ``supergroupMembersFilterRecent``,
     ``supergroupMembersFilterContacts``, ``supergroupMembersFilterAdministrators``, ``supergroupMembersFilterSearch``,
     ``supergroupMembersFilterRestricted``, ``supergroupMembersFilterBanned``, ``supergroupMembersFilterMention``, and
     ``supergroupMembersFilterBots`` for supergroups, and ``chatMembersFilterContacts``, ``chatMembersFilterAdministrators``,
     ``chatMembersFilterMembers``, ``chatMembersFilterRestricted``, ``chatMembersFilterBanned``, ``chatMembersFilterBots``, and
     ``chatMembersFilterMention`` for ``searchChatMembers``.
   * ``build_get_chat_member_payload`` (``getChatMember``): ``chat_id``, ``member_id`` (``messageSenderUser``).
   * ``build_add_chat_member_payload`` and ``build_add_chat_members_payload``: ``chat_id``, ``user_id``/``user_ids``,
     ``forward_limit``.
   * ``build_ban_chat_member_payload`` (``banChatMember``): ``chat_id``, ``member_id``, ``banned_until_date``,
     ``revoke_messages``.
   * ``build_promote_chat_member_payload``, ``build_restrict_chat_member_payload``, ``build_unban_chat_member_payload``, and
     ``build_set_chat_member_regular_payload`` (``setChatMemberStatus``): ``chat_id``, ``member_id``, ``status`` supporting:

     * ``chatMemberStatusAdministrator`` with ``can_be_edited`` and ``rights`` (``chatAdministratorRights``:
       ``can_manage_chat``, ``can_change_info``, ``can_post_messages``, ``can_edit_messages``, ``can_delete_messages``,
       ``can_invite_users``, ``can_restrict_members``, ``can_pin_messages``, ``can_manage_topics``, ``can_promote_members``,
       ``can_manage_video_chats``, ``can_post_stories``, ``can_edit_stories``, ``can_delete_stories``,
       ``can_manage_direct_messages``, ``can_manage_tags``, ``can_send_welcome_messages``, ``is_anonymous``).
     * ``chatMemberStatusRestricted`` with ``is_member``, ``restricted_until_date``, and ``permissions`` (``chatPermissions``:
       ``can_send_basic_messages``, ``can_send_audios``, ``can_send_documents``, ``can_send_photos``, ``can_send_videos``,
       ``can_send_video_notes``, ``can_send_voice_notes``, ``can_send_polls``, ``can_send_other_messages``,
       ``can_add_link_previews``, ``can_react_to_messages``, ``can_edit_tag``, ``can_change_info``, ``can_invite_users``,
       ``can_pin_messages``, ``can_create_topics``).
     * ``chatMemberStatusLeft`` (unban/kick) and ``chatMemberStatusMember``.

   * ``build_set_chat_member_tag_payload`` (``setChatMemberTag``): ``chat_id``, ``user_id``, ``tag``.
   * ``build_transfer_chat_ownership_payload`` (``transferChatOwnership``): ``chat_id``, ``user_id``, ``password`` (read via
     ``--password-file`` or ``--password-stdin``).
   * ``build_get_chat_event_log_payload`` (``getChatEventLog``): ``chat_id``, ``query``, ``from_event_id``, ``limit``,
     ``filters`` (``chatEventLogFilters``: ``message_edits``, ``message_deletions``, ``message_pins``, ``member_joins``,
     ``member_leaves``, ``member_invites``, ``member_promotions``, ``member_restrictions``, ``member_tag_changes``,
     ``info_changes``, ``setting_changes``, ``invite_link_changes``, ``video_chat_changes``, ``forum_changes``,
     ``subscription_extensions``), ``user_ids``.

2. **Invite Suite Builders**:

   * ``getChatInviteLinks``: ``chat_id``, ``creator_user_id``, ``is_revoked``, ``offset_date``, ``offset_invite_link``,
     ``limit``.
   * ``createChatInviteLink``: ``chat_id``, ``name``, ``expiration_date``, ``member_limit``, ``creates_join_request``.
   * ``editChatInviteLink``: ``chat_id``, ``invite_link``, ``name``, ``expiration_date``, ``member_limit``,
     ``creates_join_request``.
   * ``revokeChatInviteLink`` (``chat_id``, ``invite_link``), ``checkChatInviteLink`` (``invite_link``), ``joinChatByInviteLink``
     (``invite_link``).
   * ``getChatJoinRequests``: ``chat_id``, ``invite_link``, ``query``, ``offset_request``, ``limit``.
   * ``processChatJoinRequest`` (``chat_id``, ``user_id``, ``approve``) and ``processChatJoinRequests`` (``chat_id``,
     ``invite_link``, ``approve``).

3. **User, Contact, Blocklist & Saved-Tag Builders**:

   * ``getContacts`` (empty payload), ``removeContacts`` (``user_ids``), ``importContacts`` (``contacts`` array).
   * ``addContact``: ``user_id``, ``contact`` (``importedContact`` with ``phone_number``, ``first_name``, ``last_name``, and
     TDLib ``1.8.70`` ``note`` field as ``formattedText``), ``share_phone_number``.
   * ``getUser`` (``user_id``), ``getUserFullInfo`` (``user_id``), ``getUserProfilePhotos`` (``user_id``, ``offset``,
     ``limit``).
   * ``setProfilePhoto`` (``photo`` as ``inputChatPhotoStatic``/``inputChatPhotoAnimation``/``inputChatPhotoPrevious``/
     ``inputChatPhotoSticker``, ``is_public``), ``deleteProfilePhoto`` (``profile_photo_id`` as JSON string/``int64``),
     ``setChatPhoto`` (``chat_id``, ``photo`` or ``null``), ``setUserPersonalProfilePhoto`` (``user_id``, ``photo`` or ``null``),
     ``suggestUserProfilePhoto`` (``user_id``, ``photo``), and ``setBotProfilePhoto`` (``bot_user_id``, ``photo`` or ``null``).
   * ``setMessageSenderBlockList`` (``sender_id``, ``block_list``: ``blockListMain``, ``blockListStories``, or ``null``) and
     ``getBlockedMessageSenders`` (``block_list``, ``offset``, ``limit``).
   * ``getSavedMessagesTags`` (``saved_messages_topic_id``), ``setSavedMessagesTagLabel`` (``tag``, ``label``),
     ``searchSavedMessages`` (``saved_messages_topic_id``, ``tag``, ``query``, ``from_message_id``, ``offset``, ``limit``).

4. **Session Suite Builders**:

   * ``getActiveSessions`` (empty payload).
   * ``terminateSession`` (``session_id`` as JSON string/int64 per TDLib schema).
   * ``terminateAllOtherSessions`` (empty payload).

Dry-Run, Formatter & ExitCode Compliance
========================================

* Every mutating command in ``cmd_member``, ``cmd_invite``, ``cmd_user``, and ``cmd_session`` honors ``CliOptions::dry_run``
  (emitting the resolved payload via ``Formatter::print_mutation_result()`` without dispatching network calls) and emits
  structured mutation records under ``-F json``/``jsonl``.
* Validation errors return ``App::fail(ExitCode::Usage, ...)``; TDLib RPC rejections map to ``ExitCode::TdError``.
