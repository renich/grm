================================================
Functional Specification: Chat Folder Management
================================================

Overview
--------

This specification details the **Chat Folder Management** CLI subcommand suite (``grm folder``) and chat list folder filtering (``grm chat ls --folder <id>``) for **grm** (Requirement ID: ``[FUNC-013]``).

Functional Requirements
-----------------------

* **[FUNC-013.1] Chat Folder Listing**:

  * Command: ``grm folder ls`` (or ``grm folder list``).
  * Displays all configured chat folders/filters in the user's Telegram account including Folder ID, Title, Included entity
    categories (groups, channels, bots, contacts, non-contacts), Excluded status flags (muted, read, archived), Pinned chat
    count, and Included chat count.
  * Formats: Human TTY Table (with color badges), Markdown Table, Plain, and structured JSON/JsonL (``grm -F json folder ls``).

* **[FUNC-013.2] Chat Folder Creation**:

  * Command: ``grm folder create <title> [options...]``
  * Creates a new chat folder with custom title, icon/color, and filter criteria.
  * Options:

    * ``--include-groups``/``-g``: Include group chats.
    * ``--include-channels``/``-c``: Include channels.
    * ``--include-bots``/``-b``: Include bots.
    * ``--include-contacts``/``-C``: Include contacts.
    * ``--include-non-contacts``/``-N``: Include non-contacts.
    * ``--exclude-muted``: Exclude muted chats.
    * ``--exclude-read``: Exclude read chats.
    * ``--exclude-archived``: Exclude archived chats.
    * ``--include-chats <id...>``/``-i <id>``: Include explicit chat IDs.
    * ``--pinned-chats <id...>``/``-p <id>``: Pin explicit chat IDs within folder.
    * ``--exclude-chats <id...>``/``-e <id>``: Exclude explicit chat IDs.
    * ``--icon <name>`` or ``--color <id>``: Optional folder icon name and accent color ID.

* **[FUNC-013.3] Chat Folder Editing**:

  * Command: ``grm folder edit <folder_id> [options...]``
  * Modifies an existing chat folder with full parity to ``folder create``:

    * ``--title <title>``/``-t <title>``: Update folder title.
    * ``--add-chat <id>``/``-a <id>`` or ``--remove-chat <id>``/``-r <id>``: Add or remove included chat IDs.
    * ``--pin-chat <id>``/``-P <id>`` or ``--unpin-chat <id>``/``-U <id>``: Pin or unpin chat IDs.
    * ``--add-excluded-chat <id>`` or ``--remove-excluded-chat <id>``: Add or remove excluded chat IDs.
    * ``--include-groups[=true|false]``, ``--include-channels[=true|false]``, ``--include-bots[=true|false]``,
      ``--include-contacts[=true|false]``, ``--include-non-contacts[=true|false]``: Toggle inclusion categories.
    * ``--exclude-muted[=true|false]``, ``--exclude-read[=true|false]``, ``--exclude-archived[=true|false]``: Toggle
      exclusion flags.
    * ``--icon <name>`` or ``--color <id>``: Update folder icon name or color ID.

* **[FUNC-013.4] Chat Folder Deletion**:

  * Command: ``grm folder delete <folder_id>``
  * Removes a chat folder filter by ID.

* **[FUNC-013.5] Chat Listing Folder Filter**:

  * Command: ``grm chat ls --folder <folder_id>`` (or ``-F <folder_id>``)
  * Restricts chat listing strictly to chats contained within the specified chat folder.

* **[FUNC-013.6] Chat Folder Detail Inspection**:

  * Command: ``grm folder info <folder_id>``
  * Fetches complete ``chatFolder`` details via ``getChatFolder`` and renders via ``Formatter`` (Human/Markdown/JSON/JsonL/Plain).

* **[FUNC-013.7] Chat Folder Invite Links**:

  * Commands:

    * ``grm folder invite ls <folder_id>``: List shareable invite links via ``getChatFolderInviteLinks``.
    * ``grm folder invite create [--name "<label>"] [--chats <id,id...>] <folder_id>``: Create a shareable folder invite link
      via ``createChatFolderInviteLink``.
    * ``grm folder invite delete <folder_id> <invite_link>``: Revoke/delete a folder invite link via
      ``deleteChatFolderInviteLink``.
