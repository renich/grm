=====================================================================
Phase 10: Automation, Rich Messaging, Symmetry & TDLib 1.8.70 (v0.11)
=====================================================================

:Author: Rénich Bon Ćirić
:Status: In Progress
:Type: Project Roadmap Specification
:Date: 2026-11-13

Overview
========

Phase 10 (``v0.11.0``) transforms **grm** into a script-first, multi-account Telegram CLI aligned with TDLib ``1.8.70``: isolated XDG profile storage, semantic exit codes, structured JSON/JsonL mutation and error outputs, full media and messaging parity, CRUD symmetry across all command domains, and option-complete Bash/Zsh/Fish shell completions.

Milestones & Tracks
===================

Track 1: Core Infrastructure, Profiles, Exit Codes & TDLib 1.8.70 Hygiene
-------------------------------------------------------------------------

* **Task 10.1.1**: Implement isolated XDG profile layout ``$XDG_DATA_HOME/grm/profiles/<name>/`` via ``--profile``, ``GRM_PROFILE``, and ``config.json`` with zero legacy ``tdlib_db`` fallback (``[FUNC-016]``, ``[TECH-011]``, ``ADR-003``).
* **Task 10.1.2**: Implement ``grm config init|path|get|set`` and ``grm doctor`` diagnostics (``[FUNC-016]``, ``[TECH-011]``).
* **Task 10.1.3**: Define ``ExitCode`` (``0``..``6``), ``App::fail()``/``last_exit_code()``/``classify_error()``, and wire ``Formatter::print_error()`` in ``main.cpp`` for ``-F json``/``jsonl`` (``[FUNC-016]``, ``[TECH-003]``, ``[TECH-011]``, ``ADR-003``).
* **Task 10.1.4**: Implement global ``--dry-run``, ``--fields <csv>``, ``--pretty`` JSON control, and ``Formatter::print_mutation_result()`` (``[FUNC-016]``, ``[TECH-011]``, ``ADR-003``).
* **Task 10.1.5**: Remove obsolete TDLib handshake/parameter fields (``authorizationStateWaitEncryptionKey``, ``checkDatabaseEncryptionKey``, ``enable_storage_optimizer``, ``ignore_file_names``) and migrate ``message_thread_id`` to ``topic_id`` (``MessageTopic``) and ``offset_forum_topic_id`` (``[TECH-001]``, ``[TECH-004]``, ``[TECH-005]``, ``[TECH-011]``).
* **Task 10.1.6**: Extend ``ListOptions`` with ``--until``, ``--has-media``, ``--unread``, and ``--sort asc|desc`` (``[FUNC-016]``, ``[TECH-011]``).

Track 2: Rich Messaging & Uploader Parity
-----------------------------------------

* **Task 10.2.1**: Wire ``Uploader`` into ``cmd_msg_send`` and ``cmd_file_upload`` with ``inputDocument.disable_content_type_detection``, full media types (``photo``, ``video``, ``audio``, ``voice``, ``video_note``, ``animation``, ``sticker``, ``document``), ``--spoiler``, ``--ttl``, ``--caption-above``, and ``sendMessageAlbum`` (``[FUNC-003]``, ``[FUNC-007]``, ``[TECH-004]``).
* **Task 10.2.2**: Add ``--parse-mode html|markdownv2|markdown``, ``--stdin``/``-``, ``--batch`` NDJSON (returning exit ``6`` on partial failure), ``--schedule``, ``--silent``, and ``--protect`` (``[FUNC-003]``, ``[FUNC-010]``, ``[FUNC-016]``, ``[TECH-003]``, ``[TECH-011]``).
* **Task 10.2.3**: Implement ``msg react``, ``msg reactions``, ``msg scheduled``, ``msg read`` (``viewMessages`` + ``closeChat``), ``msg draft``, ``msg link``, and ``msg edit --caption|--media|--schedule`` (``[FUNC-003]``, ``[TECH-003]``).

Track 3: Domain Symmetry, Completions & Formatting Parity
---------------------------------------------------------

* **Task 10.3.1**: Implement ``auth whoami`` and ``login --password-file|--password-stdin`` (``[FUNC-001]``, ``[TECH-003]``).
* **Task 10.3.2**: Complete ``chat`` symmetry: ``leave``, ``delete --revoke``, ``archive|unarchive``, ``mute|unmute``, ``unread``, ``create --public|--forum|--description``, and full-info + ``-F`` on ``chat info`` (``[FUNC-002]``, ``[TECH-003]``).
* **Task 10.3.3**: Complete ``folder`` and ``topic`` parity: ``folder info``, full ``folder edit`` flags, ``folder invite ls|create|delete``, ``topic link``, ``topic edit --icon-color`` validation, and ``-F`` on ``topic info`` and ``msg info`` (``[FUNC-009]``, ``[FUNC-013]``, ``[TECH-005]``, ``[TECH-006]``).
* **Task 10.3.4**: Complete ``search msgs -t`` + date/chat-list/chat-type filters, ``file info|upload`` + ``sticker``/``video_note`` download filters, ``status current``, and ``Formatter`` support across ``story`` and ``status`` (``[FUNC-007]``, ``[FUNC-008]``, ``[FUNC-014]``, ``[FUNC-015]``, ``[TECH-004]``, ``[TECH-007]``, ``[TECH-009]``).
* **Task 10.3.5**: Upgrade ``CommandRegistry::render_completion`` for option-complete Bash/Zsh/Fish scripts and install targets in ``GNUmakefile`` and ``packaging/grm.spec`` (``ADR-002``).
