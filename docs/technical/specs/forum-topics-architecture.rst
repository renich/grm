====================================================
Technical Sub-Spec: Forum Topics Engine Architecture
====================================================

Architecture Overview
=====================

This technical sub-specification details the TDLib ``1.8.70`` integration patterns for Supergroup Forum Topics (``[TECH-005]``).

Topic Discovery & Inspection via TDLib API
------------------------------------------

Forum topics are retrieved using TDLib's ``getForumTopics`` function (using ``offset_forum_topic_id`` in TDLib ``1.8.70``):

.. code-block:: json

   {
     "@type": "getForumTopics",
     "chat_id": -1001789902965,
     "query": "",
     "offset_date": 0,
     "offset_message_id": 0,
     "offset_forum_topic_id": 0,
     "limit": 100
   }

Single-topic inspection (``grm topic info``) invokes ``getForumTopic`` with ``chat_id`` and ``forum_topic_id`` (omitting legacy ``message_thread_id``) and renders results via ``Formatter``. Topic permalinks (``grm topic link``) invoke ``getForumTopicLink``.

Topic Creation & Editing
------------------------

* ``createForumTopic`` accepts ``icon: {"@type": "forumTopicIcon", "color": <int32>, "custom_emoji_id": <int64>}``.
* ``editForumTopic`` in TDLib ``1.8.70`` accepts ``chat_id``, ``forum_topic_id``, ``name``, ``edit_icon_custom_emoji``, and
  ``icon_custom_emoji_id``; TDLib ``editForumTopic`` does not expose an icon color field, so ``grm topic edit --icon-color``
  validates the flag and returns an explicit usage/validation error.

Thread-Scoped Message & File Dispatch
-------------------------------------

When dispatching messages or files to a topic thread, TDLib ``1.8.70`` ``sendMessage``, ``sendMessageAlbum``, ``forwardMessages``, ``setChatDraftMessage``, and ``searchChatMessages`` accept ``topic_id`` as a ``MessageTopic`` object:

.. code-block:: json

   {
     "@type": "sendMessage",
     "chat_id": -1001789902965,
     "topic_id": {
       "@type": "messageTopicForum",
       "forum_topic_id": 42
     },
     "input_message_content": {
       "@type": "inputMessageText",
       "text": {
         "@type": "formattedText",
         "text": "Message sent into Topic Thread 42"
       }
     }
   }
