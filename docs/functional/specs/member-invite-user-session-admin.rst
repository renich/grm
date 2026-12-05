==================================================================
Functional Sub-Spec: Member, Invite, User & Session Administration
==================================================================

Requirements Traceability
=========================

* **[FUNC-018]**: Chat Member Moderation, Invite Link & Join Request Workflows, User/Contact/Saved-Tag Management, and Active
  Session Control (``grm member``, ``grm invite``, ``grm user``, ``grm session``)

Detailed Functional Descriptions
================================

[FUNC-018] Member, Invite, User & Session Administration
--------------------------------------------------------
The system must provide complete administrative and account-hygiene CLI suites across four command namespaces, honoring global
``-F``/``--fields``/``--dry-run``/``--profile`` flags and semantic ``ExitCode`` reporting:

1. **Chat Member & Moderation Suite (``grm member``)**:

   - ``grm member ls [-f|--filter recent|admins|banned|restricted|bots|contacts|mention|search] [-q|--query <text>]``
     ``[-t|--topic <id>] [-o|--offset <N>] [-n|--limit <N>] <chat_id>``: List or search chat members using TDLib
     ``getSupergroupMembers``/``searchChatMembers``/``getBasicGroupFullInfo``.
   - ``grm member info <chat_id> <user_id>``: Inspect a member's status, tag, join date, and granular rights via
     ``getChatMember``.
   - ``grm member add [-f|--forward-limit <N>] <chat_id> <user_ids...>``: Add one or more users via ``addChatMember`` or
     ``addChatMembers``, inspecting ``failedToAddMembers`` to report partial (``ExitCode::PartialBatch``) or total
     (``ExitCode::TdError``) rejections.
   - ``grm member ban [--until <ts|duration>] [--revoke] <chat_id> <user_id>``: Ban a member permanently or until a timestamp,
     optionally revoking recent messages via ``banChatMember``.
   - ``grm member unban <chat_id> <user_id>``: Lift a ban via ``setChatMemberStatus`` (``chatMemberStatusLeft``).
   - ``grm member kick <chat_id> <user_id>``: Remove a member without permanent ban (ban and immediately unban via
     ``setChatMemberStatus``).
   - ``grm member promote [rights...] <chat_id> <user_id>``: Grant granular ``chatAdministratorRights``
     (``--manage-chat``, ``--change-info``, ``--post-messages``, ``--edit-messages``, ``--delete-messages``,
     ``--invite-users``, ``--restrict-members``, ``--pin-messages``, ``--manage-topics``, ``--promote-members``,
     ``--manage-video-chats``, ``--post-stories``, ``--edit-stories``, ``--delete-stories``, ``--manage-direct-messages``,
     ``--manage-tags``, ``--send-welcome``, ``--anonymous``).
   - ``grm member restrict [permissions...] [--until <ts|duration>] <chat_id> <user_id>``: Configure granular
     ``chatPermissions`` (``--send-messages``, ``--send-audios``, ``--send-documents``, ``--send-photos``, ``--send-videos``,
     ``--send-video-notes``, ``--send-voice-notes``, ``--send-polls``, ``--send-other``, ``--add-previews``, ``--react``,
     ``--edit-tag``, ``--change-info``, ``--invite-users``, ``--pin-messages``, ``--create-topics``) via
     ``setChatMemberStatus``. Positive flags define an explicit allowlist; negative-only ``--no-*`` flags merge onto existing
     member/chat permissions in live execution.
   - ``grm member tag [--clear] <chat_id> <user_id> [<tag>]``: Assign or clear a member custom tag via TDLib ``1.8.70``
     ``setChatMemberTag``.
   - ``grm member transfer-owner [--password-file <path>|--password-stdin] <chat_id> <user_id>``: Transfer group/channel
     ownership via ``transferChatOwnership`` without exposing the 2FA password in CLI ``argv``.
   - ``grm member audit-log [-q|--query <text>] [-f|--filter <types...>] [-u|--user <user_id>] [--from-event <id>]``
     ``[-n|--limit <N>] <chat_id>``: Query administrative audit events via ``getChatEventLog`` with ``chatEventLogFilters``.

2. **Invite Links & Join Request Suite (``grm invite``)**:

   - ``grm invite ls [--revoked] [--creator <user_id>] [-n|--limit <N>] <chat_id>``: List active or revoked chat invite links
     via ``getChatInviteLinks``.
   - ``grm invite create [--name <label>] [--expire <ts|duration>] [--limit <N>] [--request] <chat_id>``: Create an invite link
     via ``createChatInviteLink``.
   - ``grm invite edit [--name <label>] [--expire <ts|duration>] [--limit <N>] [--request|--no-request] <chat_id> <invite_link>``:
     Modify an existing invite link via ``editChatInviteLink``.
   - ``grm invite revoke <chat_id> <invite_link>``: Revoke an invite link via ``revokeChatInviteLink``.
   - ``grm invite check <invite_link>``: Inspect invite link metadata, chat title, and member count via ``checkChatInviteLink``.
   - ``grm invite join <invite_link>``: Join a chat or submit a join request via ``joinChatByInviteLink``.
   - ``grm invite requests [-l|--link <invite_link>] [-q|--query <text>] [-n|--limit <N>] <chat_id>``: List pending join
     requests via ``getChatJoinRequests``.
   - ``grm invite approve [--all] [-l|--link <invite_link>] <chat_id> [<user_id>]``: Approve a single join request
     (``processChatJoinRequest``) or all pending requests for a chat/link (``processChatJoinRequests``).
   - ``grm invite deny [--all] [-l|--link <invite_link>] <chat_id> [<user_id>]``: Deny a single join request or bulk-deny via
     ``processChatJoinRequests``.

3. **User, Contact, Blocklist & Saved-Messages Tag Suite (``grm user``)**:

   - ``grm user contacts``: List address-book contacts via ``getContacts``.
   - ``grm user add-contact [--phone <number>] --first-name <name> [--last-name <name>] [--note <text>] [--share-phone]``
     ``[<user_id>]``: Add or update a contact via ``addContact`` (when ``<user_id>`` is provided, ``--phone`` is optional and
     ``importedContact.note`` is populated) or ``importContacts``.
   - ``grm user rm-contact <user_ids...>``: Remove contacts via ``removeContacts``.
   - ``grm user import-contacts [-f|--file <json|csv>] [--format json|csv]``: Batch-import contacts from file or ``stdin`` via
     ``importContacts``.
   - ``grm user info <user_id|@username|me>``: Inspect user profile and full info (``getUser`` + ``getUserFullInfo``).
   - ``grm user photos [-o|--offset <N>] [-n|--limit <N>] <user_id|@username|me>``: List user profile photos via
     ``getUserProfilePhotos``.
   - ``grm user set-photo [--user <target>|--bot <target>] [--public] [--suggest] [--animation|--static] [--timestamp <sec>]``
     ``[--previous <id>] [--custom-emoji-id <id>] [--sticker <set:id>] [--bg-color <hex>] [--clear|--delete] [<target>] [<file>]``:
     Set or clear profile photo for self (``setProfilePhoto``/``deleteProfilePhoto``), a contact user
     (``setUserPersonalProfilePhoto``), a user suggestion (``suggestUserProfilePhoto``), or an owned bot (``setBotProfilePhoto``).
   - ``grm user rm-photo [--current|--public] [--user <target>] [--bot <target>] [me|self|<photo_id...>]``: Delete own profile
     photo(s) (active, public fallback, or by ID) via ``deleteProfilePhoto``, or clear personal/bot profile photos.
   - ``grm user block [--stories] <sender_id>`` and ``grm user unblock <sender_id>``: Manage blocklist entries via
     ``setMessageSenderBlockList``.
   - ``grm user blocked [--stories] [-o|--offset <N>] [-n|--limit <N>]``: List blocked users/chats via
     ``getBlockedMessageSenders``.
   - ``grm user saved-tags [-t|--topic <saved_topic_id>]``: List Saved Messages reaction tags via ``getSavedMessagesTags``.
   - ``grm user saved-tag-label [--custom-emoji-id <id>] [--clear] [<emoji>] [<label>]``: Set or clear a Saved Messages tag
     label via ``setSavedMessagesTagLabel``.
   - ``grm user saved-search [-t|--topic <saved_topic_id>] [--tag <emoji>] [--custom-emoji-id <id>] [-q|--query <text>]``
     ``[--from-message <id>] [-o|--offset <N>] [-n|--limit <N>]``: Search Saved Messages via ``searchSavedMessages``.

4. **Active Session Control Suite (``grm session``)**:

   - ``grm session ls``: List active Telegram sessions (device model, application, IP, country, last active) via
     ``getActiveSessions``.
   - ``grm session terminate <session_id>``: Terminate a specific session via ``terminateSession``.
   - ``grm session terminate-others``: Terminate all other active sessions except the current client via
     ``terminateAllOtherSessions``.
