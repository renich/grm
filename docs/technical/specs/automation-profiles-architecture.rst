================================================================
[TECH-011] Automation, Profiles, Config & Exit-Code Architecture
================================================================

Overview
========

This technical specification defines the C++23 architecture for multi-profile XDG storage, configuration persistence, system diagnostics (``grm doctor``), semantic exit codes, dry-run evaluation, NDJSON batch execution, extended ``ListOptions``, and TDLib ``1.8.70`` protocol hygiene (fulfills ``[FUNC-016]`` and ``ADR-003``).

Profile & Configuration Storage (``Config``)
============================================

Defined in ``include/grm/config.hpp`` and ``src/config.cpp``:

* **Profile Resolution Order**:

  1. CLI ``--profile <name>`` (``CliOptions::profile``)
  2. Environment variable ``GRM_PROFILE``
  3. ``"profile"`` or explicit ``"db_dir"`` in ``config.json``
  4. Default ``"default"``

* **Profile Validation**: Profile names must match ``[A-Za-z0-9._-]+`` (rejecting empty names, ``..``, or path separators).
* **Storage Layout**: ``$XDG_DATA_HOME/grm/profiles/<name>/`` (or ``~/.local/share/grm/profiles/<name>/``). Test DC mode
  (``-T|--test-dc``) isolates state under ``$XDG_DATA_HOME/grm/profiles/<name>/test_dc/``.
* **No Legacy Fallback**: Pre-1.0 fallback probing for ``tdlib_db/`` is removed per ``ADR-003``.
* **Config Mutation API**: ``Config::save()``, ``Config::resolve_paths()``, ``App::cmd_config()`` (``init``, ``path``, ``get``,
  ``set``), and ``App::cmd_doctor()``.

Semantic Exit Codes & Error Routing
===================================

Defined in ``include/grm/app.hpp``, ``src/app.cpp``, and ``src/main.cpp``:

.. code-block:: cpp

   enum class ExitCode : int {
     Ok = 0,
     Error = 1,
     Usage = 2,
     Auth = 3,
     TdError = 4,
     Timeout = 5,
     PartialBatch = 6
   };

* ``App::fail(ExitCode code, std::string msg)`` records ``last_exit_code_`` and returns ``std::unexpected(std::move(msg))``.
* ``App::last_exit_code()`` provides the semantic code to ``main()``, falling back to ``App::classify_error(std::string_view)``
  when legacy call sites return plain ``std::unexpected(...)``.
* When ``-F json`` or ``-F jsonl`` is active, ``main()`` routes failures to ``Formatter::print_error()`` with
  ``ErrorPayload{code, error_type, message, remediation}``.

Dry-Run & NDJSON Batch Execution
================================

* **Dry-Run Mode**: ``CliOptions::dry_run`` short-circuits TDLib network mutations after full argument and payload validation,
  returning the resolved TDLib request payload or summary via ``Formatter::print_mutation_result()`` with ``"dry_run": true``.
* **Stdin & Batch Mode**:

  * ``grm msg send --stdin`` or positional ``"-"`` reads the entire message body from ``std::cin`` into memory prior to entity
    parsing.
  * ``grm msg send --batch`` parses one JSON object per line from ``std::cin`` (``chat_id``, ``text``, optional ``topic_id``,
    ``reply_to``, ``attach``, ``media``, ``media_type``, ``parse_mode``, ``schedule``, ``silent``, ``protect``), validates and
    dispatches sequentially, emits one JsonL status record per line, and sets ``ExitCode::PartialBatch`` (``6``) if some lines
    succeed and others fail.

TDLib 1.8.70 Protocol Alignment
===============================

* **Removed Auth Encryption Key Handshake**: ``authorizationStateWaitEncryptionKey`` handling and ``checkDatabaseEncryptionKey``
  requests are removed from ``src/app.cpp``, ``src/cmd_auth.cpp``, and ``src/td_client.cpp``.
* **Cleaned ``setTdlibParameters`` Schema**: Removed obsolete ``enable_storage_optimizer`` and ``ignore_file_names`` fields
  not present in TDLib ``1.8.70`` ``td_api.h``.
* **``MessageTopic`` Migration**: ``message_thread_id`` is replaced by ``"topic_id": {"@type": "messageTopicForum",
  "forum_topic_id": <id>}`` across ``sendMessage``, ``sendMessageAlbum``, ``forwardMessages``, ``setChatDraftMessage``, and
  ``searchChatMessages``, and by ``forum_topic_id`` or ``offset_forum_topic_id`` in ``getForumTopic``/``getForumTopics``.
