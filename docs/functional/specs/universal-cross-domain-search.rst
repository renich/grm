=================================================================
[FUNC-014] Universal Cross-Domain Search Functional Specification
=================================================================

Overview
========

The Universal Cross-Domain Search engine (``grm search``) provides unified, server-side and local search across all Telegram entity domains: chats, supergroups, broadcast channels, messages, users, and files/media.

Requirements
============

1. Subcommand Hierarchy
-----------------------

* ``grm search chats <query> [-n <limit>] [-o <offset>]``: Searches public and private chats, supergroups, and broadcast channels.
* ``grm search supergroups <query> [-n <limit>]`` and ``grm search channels <query> [-n <limit>]``: Domain-filtered chat searches.
* ``grm search msgs <query> [-c <chat_id>] [-t <type>] [-S|--since <ts>] [--until <ts>] [--chat-list main|archive] [--chat-type private|group|channel|community] [-n <limit>] [-o <offset>]``:
  Searches message history across all chats or scoped to a target chat with content-type, date-range, chat-list, and
  chat-type filters.
* ``grm search users <query|phone|handle> [-n <limit>]``: Searches contacts and public user profiles by name, handle, or
  phone number.
* ``grm search files <query> [-t <doc|photo|video|audio|voice|video_note|animation|all>] [-n <limit>]``: Searches file and media
  attachments.
* ``grm search "<query>" [-n <limit>]``: Aggregates matches across chats, users, and messages into a grouped summary view.

2. Formatting & UX
------------------

* **Human TTY View**: Formats search results in clear tables with term highlighting where appropriate.
* **Markdown View**: Generates AI-parseable GitHub Flavored Markdown tables.
* **JSON/JSONL View**: Programmatic JSON objects with ISO-8601 timestamps and count metadata.

3. Options & Limits
-------------------

* ``-n, --limit <count>``: Maximum number of search results to return per domain (default: 20).
* ``-o, --offset <count>``: Offset starting result index (default: 0).
* ``-c, --chat <chat_id>``: Restricts message search to a specific chat.
* ``-t, --type <type>``: Restricts ``search msgs``/``search files`` by TDLib ``SearchMessagesFilter``
  (``all``, ``doc``, ``photo``, ``video``, ``audio``, ``voice``, ``video_note``, ``animation``, ``poll``, ``url``,
  ``mention``, ``pinned``).
* ``-S, --since <ts>`` and ``--until <ts>``: Date range bounds (mapped to ``min_date``/``max_date`` in ``searchMessages`` or
  client-side filtering in ``searchChatMessages``).
* ``--chat-list <main|archive>``: Restricts global message search to Main or Archive chat list.
* ``--chat-type <private|group|channel|community>``: Restricts global message search via ``SearchMessagesChatTypeFilter``.
* ``-v, --verbose``: Includes extended metadata (chat IDs, message IDs, user handles).

Specification Status: In Progress/Unresolved
============================================

.. note::

   **Status: In Progress/Unresolved**

   While ``v0.11.0`` completes ``search msgs -t``, date bounds, chat-list, and chat-type filtering, performance optimization
   (Asynchronous Parallel RPC Gathering) and progressive output streaming remain active open items. The spec MUST NOT be
   marked fully complete until sub-second time-to-first-result and 100+ public supergroup discovery are achieved.
