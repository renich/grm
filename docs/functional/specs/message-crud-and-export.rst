=================================================
Functional Sub-Spec: Message CRUD & Export Engine
=================================================

Requirements Traceability
=========================

* **[FUNC-003]**: Message CRUD Operations
* **[FUNC-006]**: Message Export Engine

Detailed Functional Descriptions
================================

[FUNC-003] Message CRUD Operations
----------------------------------
The system must support full CRUD management for messages in chats and forum topics:

1. **Create/Send Message & Rich Media Attachments**:

   - ``grm msg send [-a|--attach <file>]... [-m|--media] [--media-type <type>] [-C|--caption "<text>"] [--parse-mode <mode>] [-t|--topic <id>] [-r|--reply-to <id>] [--spoiler] [--ttl <sec>] [--caption-above] [--schedule <time|online>] [--silent] [--protect] [--stdin] [--batch] <chat_id> ["<message>"|-]``:
     Send text or upload single/multi-file attachments.
   - ``--parse-mode html|markdownv2|markdown`` selects text/caption entity parsing (default: ``markdown``).
   - ``--media-type auto|photo|video|audio|voice|video_note|animation|sticker|document`` exposes full ``Uploader`` media parity.
   - Multiple ``-a|--attach`` files in media mode dispatch together as a Telegram album via ``sendMessageAlbum`` (2-10 items).
   - ``--schedule <ts|duration|online>``, ``--silent``, and ``--protect`` configure ``messageSendOptions``.
   - ``--stdin`` or ``-`` reads the message body from ``stdin``; ``--batch`` processes NDJSON lines from ``stdin``.

2. **Read/List/Search/Info/Scheduled/Link**:

   - ``grm msg ls [-t|--topic <id>] [-n|--limit <N>] [-S|--since <time>] [--until <time>] [-f|--filter <pattern>] [--has-media] [--sort asc|desc] [-r|--reverse] <chat_id>``:
     List messages from a chat or forum topic.
   - ``grm msg info <chat_id> <message_id>``: View detailed metadata for a single message (ID, Sender, Timestamp, Edit State,
     Views, Reactions, Media) respecting ``-F|--format``.
   - ``grm msg search [-t|--topic <id>] [-q|--query "<pattern>"] [-n|--limit <N>] <chat_id>``: Search message stream.
   - ``grm msg scheduled <chat_id>``: List scheduled messages in a chat via ``getChatScheduledMessages``.
   - ``grm msg link [-t|--topic <id>] [--album] [--timestamp <sec>] <chat_id> <message_id>``: Retrieve HTTPS permalink via
     ``getMessageLink``.
   - ``grm msg read <chat_id> <message_ids...>``: Mark specified messages as read via ``viewMessages`` (``force_read=true``)
     followed by ``closeChat``.

3. **Reactions & Drafts**:

   - ``grm msg react <chat_id> <message_id> [<emoji>] [--remove] [--big]``: Add or remove an emoji reaction via
     ``addMessageReaction``/``removeMessageReaction``.
   - ``grm msg reactions <chat_id> <message_id> [-n|--limit <N>]``: List users and reactions added to a message via
     ``getMessageAddedReactions``.
   - ``grm msg draft [-t|--topic <id>] [--parse-mode <mode>] [--clear] <chat_id> ["<text>"]``: Set or clear a chat or forum
     topic draft via ``setChatDraftMessage``.

4. **Update/Edit/Pin Message**:

   - ``grm msg edit [--caption "<text>"] [--media <file>] [--parse-mode <mode>] [--schedule <time|online|now>] <chat_id> <message_id> ["<new_text>"]``:
     Edit message text (``editMessageText``), media caption (``editMessageCaption``), media content (``editMessageMedia``), or
     scheduled delivery state (``editMessageSchedulingState``).
   - ``grm msg pin [--silent] [--for-self] <chat_id> <message_id>`` or ``grm msg unpin <chat_id> [<message_id>]``: Pin or unpin
     message(s) in a chat.

5. **Delete & Forward Message**:

   - ``grm msg delete [--for-everyone] <chat_id> <message_ids...>``: Delete one or multiple messages (for self or all members).
   - ``grm msg forward [--from <source_chat_id>] [-t|--topic <id>] [-c|--copy] [--remove-caption] [--silent] [--schedule <time|online>] <source_chat_id> <target_chat_id> <message_ids...>``:
     Forward single or multiple messages across chats or forum topics.

[FUNC-006] Message Export Engine
--------------------------------
The system must export chat and topic histories to structured and human-readable transcript files with optional media bundling:

1. ``grm msg export [-f|--format csv|json|jsonl|markdown|html|txt] [-o|--output <file>] [-t|--topic <id>] [-n|--limit <N>]``
   ``[-S|--since <time>] [--until <time>] [-F|--filter <pattern>] [--sender <user_or_chat_id>] [--with-media <dir>]``
   ``[-r|--reverse] <chat_id>``: Extract up to ``N`` filtered messages and write to JSON, JsonL/NDJSON, CSV, Markdown,
   standalone HTML, or plain-text transcripts via ``Exporter``.
2. **Export Filtering**: Supports ``--since``, ``--until``, ``--filter`` (regex/substring text filter), and ``--sender``
   (restrict exported messages to a specific sender ID or username).
3. **Export Formats**:

   - ``json``/``jsonl``: Programmatic JSON array or newline-delimited JSON records.
   - ``csv``: RFC 4180 escaped CSV records.
   - ``markdown``: GitHub Flavored Markdown transcript.
   - ``html``: Self-contained HTML5 transcript with escaped message text, sender headers, timestamps, and relative media links
     when ``--with-media`` is provided.
   - ``txt``: Clean chronological plain-text transcript (``[ISO-8601] Sender: body``).

4. **Media Attachment Bundling (``--with-media <dir>``)**: Downloads attached media files from exported messages into
   ``<dir>`` (creating the directory if absent) and records sanitized relative attachment paths in exported records/transcripts.
