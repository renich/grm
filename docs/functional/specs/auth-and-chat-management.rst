=====================================================
Functional Sub-Spec: Authentication & Chat Management
=====================================================

Requirements Traceability
=========================

* **[FUNC-001]**: User Authentication
* **[FUNC-002]**: Chat & Group CRUD Operations

Detailed Functional Descriptions
================================

[FUNC-001] User Authentication
------------------------------
The system must support interactive and non-interactive terminal-based authentication:

1. Prompt for international phone number format (e.g., ``+12025550123``) or accept via ``-p|--phone``.
2. Validate Telegram login code via SMS or app notification or accept via ``-k|--code`` (or QR login via ``-q|--qr``).
3. Prompt for Telegram 2FA cloud password with terminal echo disabled when 2FA is active, or accept non-interactively via
   ``--password-file <path>`` or ``--password-stdin``.
4. Persist local TDLib session state inside ``$XDG_DATA_HOME/grm/profiles/<name>/`` (default profile ``default``, selected via
   ``--profile <name>`` or ``GRM_PROFILE``).
5. Inspect the active authenticated account via ``grm auth whoami`` (displaying user ID, username, phone number, full name, and
   active profile via ``getMe`` and supporting ``-F|--format``).

[FUNC-002] Chat & Group CRUD Operations
---------------------------------------
The system must provide full CRUD control over private chats, basic groups, supergroups, and channels:

1. **Create Chat/Group/Channel**:

   - ``grm chat create group [--private|--public] [--forum] [--description "<text>"] [--username <handle>] "<title>"``:
     Create a basic group, supergroup, or forum supergroup; ``--public`` sets a public username via ``setSupergroupUsername``.
   - ``grm chat create channel [--private|--public] [--description "<text>"] [--username <handle>] "<title>" ["<description>"]``:
     Create a public or private broadcasting channel with optional description and public handle.

2. **Read Chat List & Detailed Info**:

   - ``grm chat ls [-n|--limit <N>] [-S|--since <time>] [--until <time>] [-f|--filter <pattern>] [-F|--folder <id>] [--unread] [--sort asc|desc]``:
     Retrieve active chats with filtering and sort order.
   - ``grm chat info <chat_id>``: Display comprehensive chat metadata (ID, Title, Type, Username, Member Count, Description,
     Invite Link, Permissions) via ``getChat``, ``getBasicGroupFullInfo``, and ``getSupergroupFullInfo``, respecting ``-F|--format``.

3. **Update Chat Settings & State**:

   - ``grm chat set-title <chat_id> "<new_title>"``: Update chat or channel title.
   - ``grm chat set-desc <chat_id> "<description>"``: Update chat or channel description text.
   - ``grm chat pin <chat_id>`` or ``grm chat unpin <chat_id>``: Pin or unpin a chat in the active chat list.
   - ``grm chat archive <chat_id>`` or ``grm chat unarchive <chat_id>``: Move chat between ``chatListArchive`` and
     ``chatListMain`` via ``addChatToList``.
   - ``grm chat mute [--duration <dur>] <chat_id>`` or ``grm chat unmute <chat_id>``: Mute (default forever or specified
     duration) or unmute chat notifications via ``setChatNotificationSettings``.
   - ``grm chat unread <chat_id> [--read|--unread]``: Toggle marked-as-unread state via ``toggleChatIsMarkedAsUnread``.

4. **Leave & Delete Chat**:

   - ``grm chat leave <chat_id>``: Leave a basic group, supergroup, or channel via ``leaveChat``.
   - ``grm chat delete [--revoke] <chat_id>``: Delete chat history (optionally revoking for all participants via ``--revoke``).
