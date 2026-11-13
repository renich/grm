=====================================================
Technical Architecture: Chat Folder Management Engine
=====================================================

Overview
--------

This technical sub-specification details the TDLib ``1.8.70`` JSON API integration patterns for Telegram chat folder management (Requirement ID: ``[TECH-006]``).

TDLib Method Mappings
---------------------

1. **Get Chat Folders (``getChatFolders``)**:

   * Payload: ``{"@type": "getChatFolders", "main_chat_list_position": 0}``
   * Response: ``chatFolders`` object containing array ``chat_folders`` of ``chatFolderInfo`` items (``id``, ``title``, ``icon``,
     ``color_id``).

2. **Get Detailed Chat Folder Settings (``getChatFolder``)**:

   * Used by ``grm folder info <id>`` and ``grm folder edit <id>`` (read-modify-write merge).
   * Payload: ``{"@type": "getChatFolder", "chat_folder_id": <id>}``
   * Response: ``chatFolder`` object containing title, icon, colors, and all inclusion/exclusion chat filter criteria.

3. **Create Chat Folder (``createChatFolder``)**:

   Payload:

   .. code-block:: json

      {
        "@type": "createChatFolder",
        "folder": {
          "@type": "chatFolder",
          "title": "<title>",
          "icon": {"@type": "chatFolderIcon", "name": "Custom"},
          "color_id": -1,
          "pinned_chat_ids": [],
          "included_chat_ids": [],
          "excluded_chat_ids": [],
          "exclude_muted": false,
          "exclude_read": false,
          "exclude_archived": false,
          "include_contacts": false,
          "include_non_contacts": false,
          "include_bots": false,
          "include_groups": true,
          "include_channels": true
        }
      }

   Response: ``chatFolderInfo`` object containing assigned integer ID.

4. **Edit Chat Folder (``editChatFolder``)**:

   Reads current state via ``getChatFolder``, applies CLI updates across ``title``, ``icon``, ``color_id``,
   ``pinned_chat_ids``, ``included_chat_ids``, ``excluded_chat_ids``, and all eight inclusion/exclusion boolean flags, and
   submits the merged ``chatFolder`` object via ``editChatFolder``.

5. **Delete Chat Folder (``deleteChatFolder``)**:

   * Payload: ``{"@type": "deleteChatFolder", "chat_folder_id": <id>}``
   * Response: ``ok``.

6. **Chat Folder Invite Links**:

   * ``getChatFolderInviteLinks``: ``{"@type": "getChatFolderInviteLinks", "chat_folder_id": <id>}``
   * ``createChatFolderInviteLink``: ``{"@type": "createChatFolderInviteLink", "chat_folder_id": <id>, "name": "<label>",
     "chat_ids": [...]}``
   * ``deleteChatFolderInviteLink``: ``{"@type": "deleteChatFolderInviteLink", "chat_folder_id": <id>, "invite_link": "<url>"}``

7. **Filter Chat Listing by Folder (``getChats``)**:

   Payload:

   .. code-block:: json

      {
        "@type": "getChats",
        "chat_list": {
          "@type": "chatListFolder",
          "chat_folder_id": 1
        },
        "limit": 50
      }
