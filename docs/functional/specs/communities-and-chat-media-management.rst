================================================================
Functional Sub-Spec: Communities & Extended Chat Media Workflows
================================================================

Requirements Traceability
=========================

* **[FUNC-002]**: Extended Chat Username, Photo Metadata & Avatar Download Operations
* **[FUNC-019]**: Telegram Communities Command Suite

Detailed Functional Descriptions
================================

[FUNC-019] Telegram Communities Management
------------------------------------------

The system must expose a dedicated ``grm community`` command suite targeting TDLib ``1.8.71`` Communities APIs, supporting
``--dry-run`` on all mutations and structured output across ``-F human``, ``json``, ``jsonl``, ``markdown``, ``plain``, and
``csv``:

#. **Community Discovery & Inspection**:

   * ``grm community ls``: List joined communities via ``getJoinedCommunities``, enriched with cached ``updateCommunity``
     metadata and ``getCommunityFullInfo``, displaying community ID, title, member status, chat count, chat IDs, and pending
     request count.
   * ``grm community info <community_id>``: Retrieve detailed community metadata via ``getCommunityFullInfo`` combined with
     cached ``community`` state, exposing title, member status, access state, permissions, photo status, member chat list, and
     administrator, banned, and pending request counts.

#. **Community Lifecycle & Metadata**:

   * ``grm community create [--chat <chat_id>] [--hidden] "<name>" [<chat_id>]``: Create a Telegram Community via
     ``createCommunity``, optionally binding an initial chat and marking it hidden.
   * ``grm community set-name <community_id> "<name>"``: Rename an existing community via ``setCommunityName``.
   * ``grm community set-photo [--animation|--static] [--timestamp <sec>] [--custom-emoji-id <id>] [--sticker <set:id>]``
     ``[--bg-color <hex>] [--clear|--delete] <community_id> [<file>]``: Set, replace, or clear a community logo via
     ``setCommunityPhoto``.
   * ``grm community delete <community_id>``: Permanently delete a community via ``deleteCommunity``.

#. **Community Member Chats & Add-Chat Requests**:

   * ``grm community chats [--suitable] [--member <user_id|chat_id>] [<community_id>]``: List chats belonging to a community via
     ``getCommunityFullInfo``, list chats eligible for addition via ``getSuitableCommunityChats`` when ``--suitable`` is given,
     or list owned/joined community chats for a member via ``getCommunityMemberChats`` when ``--member`` is given.
   * ``grm community add-chat [--hidden] <community_id> <chat_id>``: Attach a channel or supergroup to a community via
     ``addCommunityChat``.
   * ``grm community rm-chat <community_id> <chat_id>``: Detach a chat from a community via ``removeCommunityChat``.
   * ``grm community requests [--offset <token>] [-n|--limit <N>] <community_id>``: Inspect pending add-chat requests via
     ``getCommunityAddChatRequests``.
   * ``grm community approve [--all] <community_id> [<chat_id>]`` and ``grm community deny [--all] <community_id> [<chat_id>]``:
     Approve or deny a single chat request via ``processCommunityAddChatRequest``, or process all pending requests in bulk via
     ``processCommunityAddChatRequests`` when ``--all`` is specified.

#. **Cross-Domain Chat Info Surface**:

   * ``grm chat info <chat_id>`` must include ``community_id`` from ``getSupergroupFullInfo`` whenever a supergroup or channel
     belongs to a non-zero Telegram Community.
