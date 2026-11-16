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

* ``grm search chats <query> [--chat-type all|bot|channel] [-n <limit>] [-o <offset>]``: Searches public and private chats,
  supergroups, bots, and broadcast channels with TDLib ``1.8.70`` ``SearchChatTypeFilter`` parity.
* ``grm search supergroups <query> [-n <limit>]`` and ``grm search channels <query> [-n <limit>]``: Domain-filtered chat searches.
* ``grm search msgs <query> [-c <chat_id>] [-t <type>] [-S|--since <ts>] [--until <ts>] [--chat-list main|archive] [--chat-type private|group|channel|community] [-n <limit>] [-o <offset>]``:
  Searches message history across all chats or scoped to a target chat with content-type, date-range, chat-list, and
  chat-type filters.
* ``grm search users <query|phone|handle> [-n <limit>] [-o <offset>]``: Searches contacts and public user profiles by name,
  handle, or phone number.
* ``grm search files <query> [-t <doc|photo|video|audio|voice|video_note|animation|all>] [-n <limit>] [-o <offset>]``: Searches
  file and media attachments.
* ``grm search "<query>" [-n <limit>] [-o <offset>]``: Dispatches chat, user, and message searches concurrently across a bounded
  worker pool and aggregates or streams results.

2. Formatting & Streaming UX
----------------------------

* **Human TTY View**: Formats search results in clear tables with progressive row emission as batches resolve.
* **Markdown View**: Generates AI-parseable GitHub Flavored Markdown tables.
* **JSON/JSONL Progressive Streaming**: ``-F jsonl`` streams one compact NDJSON object per resolved match/domain immediately,
  achieving ``<200ms`` time-to-first-result (TTFR); ``-F json`` emits structured objects with ISO-8601 timestamps and counts.

3. Options & Limits
-------------------

* ``-n, --limit <count>``: Maximum number of search results to return per domain (default: 20).
* ``-o, --offset <count>``: Server-side/cursor offset starting result index (default: 0).
* ``-c, --chat <chat_id>``: Restricts message search to a specific chat.
* ``-t, --type <type>``: Restricts ``search msgs``/``search files`` by TDLib ``SearchMessagesFilter``
  (``all``, ``doc``, ``photo``, ``video``, ``audio``, ``voice``, ``video_note``, ``animation``, ``poll``, ``url``,
  ``mention``, ``pinned``).
* ``-S, --since <ts>`` and ``--until <ts>``: Date range bounds (mapped to ``min_date``/``max_date`` in ``searchMessages`` or
  client-side filtering in ``searchChatMessages``).
* ``--chat-list <main|archive>``: Restricts global message search to Main or Archive chat list.
* ``--chat-type``: On ``search chats``, maps to TDLib ``1.8.70`` ``SearchChatTypeFilter`` (``bot`` ->
  ``searchChatTypeFilterBot``, ``channel`` -> ``searchChatTypeFilterChannel``); on ``search msgs``, maps to
  ``SearchMessagesChatTypeFilter`` (``private``, ``group``, ``channel``, ``community``).
* ``-v, --verbose``: Includes extended metadata (chat IDs, message IDs, user handles).

Specification Status: Completed (v0.12.0)
=========================================

.. note::

   **Status: Completed**

   In ``v0.12.0``, parallel worker-pool RPC gathering, progressive NDJSON/table streaming (``<200ms`` TTFR), server-side offset
   pagination, and TDLib ``1.8.70`` ``SearchChatTypeFilter`` parity are complete.
