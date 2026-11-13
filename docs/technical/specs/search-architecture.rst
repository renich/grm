======================================================
[TECH-007] Universal Search Architecture Specification
======================================================

Architecture Overview
=====================

The Universal Cross-Domain Search module (``src/cmd_search.cpp``) routes query requests to TDLib ``1.8.70`` endpoints based on domain selection.

TDLib API Endpoints
===================

1. Chat Search (``searchChats`` & ``searchPublicChats``)
--------------------------------------------------------

* Request: ``{"query": "<text>", "limit": <count>}``
* Returns ``chats`` object containing ``chat_ids`` vector.

2. Message Search (``searchMessages`` & ``searchChatMessages``)
---------------------------------------------------------------

* Global (``searchMessages``): accepts ``chat_list`` (``chatListMain``/``chatListArchive`` or ``null``), ``query``,
  ``offset``, ``limit``, ``filter`` (``SearchMessagesFilter``), ``chat_type_filter`` (``SearchMessagesChatTypeFilter``),
  ``min_date``, and ``max_date``.
* Per-Chat (``searchChatMessages``): accepts ``chat_id``, ``topic_id`` (``MessageTopic`` or ``null``), ``query``,
  ``sender_id``, ``from_message_id``, ``offset``, ``limit``, and ``filter`` (``SearchMessagesFilter``).
* Supported ``-t|--type`` filters map to ``searchMessagesFilterEmpty``, ``searchMessagesFilterDocument``,
  ``searchMessagesFilterPhoto``, ``searchMessagesFilterVideo``, ``searchMessagesFilterAudio``,
  ``searchMessagesFilterVoiceNote``, ``searchMessagesFilterVideoNote``, ``searchMessagesFilterAnimation``,
  ``searchMessagesFilterPoll``, ``searchMessagesFilterUrl``, ``searchMessagesFilterMention``, and
  ``searchMessagesFilterPinned``.
* Returns ``messages`` object containing ``messages`` array.

3. User Search (``searchContacts`` & ``searchUserByUsername``)
--------------------------------------------------------------

* ``searchContacts`` (``{"query": "<text>", "limit": <count>}``)
* ``searchUserByUsername`` (``{"username": "<handle>"}``)
* Returns ``users`` or ``user`` object.

4. Universal Multi-Domain Aggregator
------------------------------------

Executing ``grm search "<query>"`` queries chat, user, and message domains and aggregates top matches into a ``SearchSummary`` structure rendered by ``Formatter``.

Data Structures
===============

.. code-block:: cpp

   struct SearchSummary {
     std::string query;
     std::vector<ChatItem> chats;
     std::vector<ChatItem> supergroups;
     std::vector<UserItem> users;
     std::vector<MessageItem> messages;
     std::vector<MessageItem> files;
   };
