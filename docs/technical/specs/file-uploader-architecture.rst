=====================================================
Technical Sub-Spec: File Uploader Engine Architecture
=====================================================

Architecture Overview
=====================

This technical sub-specification details the TDLib ``1.8.70`` integration patterns for local file and media attachment uploads and downloads (``[TECH-004]``).

Media & Document Payload Construction (``Uploader``)
----------------------------------------------------

Defined in ``include/grm/uploader.hpp`` and ``src/uploader.cpp``:

* **TDLib 1.8.70 Schema Alignment**:

  * ``sendMessage`` and ``sendMessageAlbum`` use ``"topic_id": {"@type": "messageTopicForum", "forum_topic_id": <id>}`` (or
    ``null`` when no topic is set) rather than the obsolete ``message_thread_id`` field.
  * For documents, ``disable_content_type_detection`` resides on ``inputDocument`` (not ``inputMessageDocument``):

  .. code-block:: json

     {
       "@type": "sendMessage",
       "chat_id": -1001789902965,
       "topic_id": null,
       "options": {
         "@type": "messageSendOptions",
         "disable_notification": false,
         "protect_content": false,
         "scheduling_state": null
       },
       "input_message_content": {
         "@type": "inputMessageDocument",
         "document": {
           "@type": "inputFileLocal",
           "path": "/absolute/path/to/file.pdf",
           "disable_content_type_detection": false
         },
         "caption": {
           "@type": "formattedText",
           "text": "Optional file caption"
         }
       }
     }

* **Full Media Parity**:

  * ``Uploader`` constructs ``inputMessagePhoto``, ``inputMessageVideo``, ``inputMessageAudio``, ``inputMessageVoiceNote``,
    ``inputMessageVideoNote``, ``inputMessageAnimation``, ``inputMessageSticker``, and ``inputMessageDocument``.
  * Supports ``has_spoiler``, ``self_destruct_type`` (``messageSelfDestructTypeTimer`` via ``--ttl``), and
    ``show_caption_above_media`` where supported by TDLib ``1.8.70``.
  * ``build_send_album_payload()`` groups 2-10 compatible media/document ``InputMessageContent`` items into TDLib
    ``sendMessageAlbum``.
  * ``build_message_send_options()`` constructs ``messageSendOptions`` with ``disable_notification``, ``protect_content``, and
    ``scheduling_state`` (``messageSchedulingStateSendAtDate`` or ``messageSchedulingStateSendWhenOnline``).

Download & Inspection Lifecycle (``Downloader`` & ``cmd_file``)
---------------------------------------------------------------

1. **Validation**: The CLI validates local file existence, readability, and non-empty status prior to upload.
2. **File Metadata (``grm file info``)**: Inspects message content file IDs and queries TDLib ``getFile`` for size, local
   download/upload progress, and remote identifiers.
3. **Standalone Upload (``grm file upload``)**: Exposes ``Uploader`` dispatch directly under ``grm file``.
4. **Type Filtering (``Downloader::matches_file_type``)**: Supports ``photo``, ``video``, ``doc``, ``audio``, ``voice``,
   ``animation``, ``sticker``, ``video_note``, and ``all``.
5. **Partial Download Accounting**: ``cmd_file_get`` tracks per-message success/failure counts and returns
   ``ExitCode::PartialBatch`` (``6``) on mixed outcomes or ``ExitCode::Error``/``TdError`` when all downloads fail.
