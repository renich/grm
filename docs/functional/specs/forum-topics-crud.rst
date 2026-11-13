============================================================
Functional Sub-Spec: Supergroup Forum Topics CRUD Operations
============================================================

Requirements Traceability
=========================

* **[FUNC-009]**: Supergroup Forum Topics CRUD Operations

Detailed Functional Descriptions
================================

[FUNC-009] Supergroup Forum Topics CRUD Operations
--------------------------------------------------
The system must provide complete CRUD lifecycle management for Telegram Supergroup Forum Topics (threads):

1. **Create Forum Topic**:

   - ``grm topic create [-e|--emoji|--icon <id>] [--icon-color <color>] <supergroup_id> "<topic_name>"``: Create a new forum
     topic thread in a supergroup with optional RGB ``--icon-color`` and custom emoji icon.

2. **Read/List/Info/Link Forum Topics**:

   - ``grm topic ls [-n|--limit <N>] [-S|--since <time>] [--until <time>] [-f|--filter <pattern>] [--unread] [--sort asc|desc] <supergroup_id>``:
     List active forum topics in a supergroup (ID, Name, Message Count, Icon, Last Activity).
   - ``grm topic info <supergroup_id> <topic_id>``: Display detailed topic metadata (ID, Title, Icon Emoji, Creator, Status,
     Message Count) respecting ``-F|--format``.
   - ``grm topic link <supergroup_id> <topic_id>``: Retrieve HTTPS permalink for a forum topic via ``getForumTopicLink``,
     respecting ``-F|--format``.

3. **Update/Edit/Toggle Forum Topics**:

   - ``grm topic edit [-e|--emoji|--icon <id>] [--icon-color <color>] [--name "<new_name>"] <supergroup_id> <topic_id> ["<new_name>"]``:
     Rename or change custom emoji icon for an existing topic via ``editForumTopic`` (note: TDLib ``1.8.70``
     ``editForumTopic`` does not accept an icon color field; passing ``--icon-color`` on ``edit`` reports an explicit
     unsupported/validation error).
   - ``grm topic close <supergroup_id> <topic_id>``: Close a forum topic thread (preventing new messages).
   - ``grm topic reopen <supergroup_id> <topic_id>``: Reopen a closed forum topic thread.
   - ``grm topic pin <supergroup_id> <topic_id>`` or ``grm topic unpin <supergroup_id> <topic_id>``: Pin/unpin topic in
     supergroup topic list.

4. **Delete Forum Topic**:

   - ``grm topic delete <supergroup_id> <topic_id>``: Permanently delete a forum topic thread and all its history.
