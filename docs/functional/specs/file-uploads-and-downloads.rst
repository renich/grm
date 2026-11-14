=============================================================
Functional Sub-Spec: File Upload & Attachment Download Engine
=============================================================

Requirements Traceability
=========================

* **[FUNC-007]**: File & Media Upload Dispatch
* **[FUNC-008]**: File & Media Attachment Download Engine

Detailed Functional Descriptions
================================

[FUNC-007] File & Media Upload Dispatch
---------------------------------------
The system must support uploading local files and media attachments directly to Telegram chats, supergroups, channels, and forum topics:

1. Accept target ``chat_id``, optional text/caption, repeatable ``-a, --attach <file>`` flags, optional ``-m, --media`` mode
   flag, ``--media-type auto|photo|video|audio|voice|video_note|animation|sticker|document``, and optional ``-t, --topic <id>``.
2. Verify local file existence and readability before initiating TDLib upload.
3. Support documents, photos, videos, audio, voice notes, video notes, animations, and stickers via ``Uploader`` (including
   ``--spoiler``, ``--ttl <sec>``, ``--caption-above``, and multi-file album grouping via ``sendMessageAlbum``).
4. Provide standalone upload command ``grm file upload [-t|--topic <id>] [-m|--media] [--media-type <type>] [-C|--caption "<text>"] <chat_id> <file...>``.
5. Emit structured JSON/JsonL mutation results when ``-F json``/``jsonl`` is active, or human confirmation otherwise.

[FUNC-008] File & Media Attachment Download Engine
--------------------------------------------------
The system must support inspecting and downloading attachments from chats and forum topics:

1. **Attachment Metadata Inspection**:

   - ``grm file info <file_id> | <chat_id> <message_id>``: Inspect attachment file metadata (``file_id``, remote ID, size, MIME
     type, local download status/path) directly by TDLib ``file_id`` via ``getFile`` or by message reference via ``getMessage``
     and ``getFile``, respecting ``-F|--format``.

2. **Single/Selective File Download**:

   - ``grm file get [-o|--output <dir|file>] [-t|--topic <id>] <chat_id> <message_ids...>``: Download file attachment(s) from
     specified message ID(s) to a local path or directory (returning exit code ``6`` on partial multi-file failure).

3. **Bulk/Directory File Download**:

   - ``grm file get -a|-A|--all [-o|--output <dir>] [-t|--topic <id>] [-n|--limit <N>] [--type photo|image|video|doc|document|audio|voice|animation|gif|sticker|video_note|all] <chat_id>``
     (alias: ``grm file download-all``): Batch download attachments from a chat or forum topic matching file type filters.
