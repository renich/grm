==========================
grm Technical Architecture
==========================

.. toctree::
   :maxdepth: 2

   specs/tdlib-client-architecture
   specs/file-uploader-architecture
   specs/forum-topics-architecture
   specs/chat-folder-architecture
   specs/search-architecture
   specs/search-refactoring-and-hardening
   specs/story-and-status-architecture
   specs/autocompletion-architecture
   specs/cli-options-architecture
   specs/formatter-architecture
   specs/coding-standards
   specs/threat-model
   specs/release-procedure
   specs/automation-profiles-architecture
   specs/daemon-ipc-and-watch-architecture
   specs/administration-suites-architecture
   specs/communities-and-chat-extensions-architecture

Architectural Blueprint
=======================

The **grm** tool is implemented as a modern C++23 native application linking against Telegram's official C++ engine **TDLib** (``libtdjson.so``) and ``json-c``.

System Design Principles
========================

1. **Modern C++23**: Enforces ``std::expected`` for error handling, smart pointers for RAII, and explicit type conversions.
2. **Asynchronous Receiver Thread**: Dedicated worker thread invoking ``td_receive`` to process incoming JSON events without blocking the main CLI.
3. **Promise-Based Synchronization**: Requests sent via ``td_send`` carry a unique ``@extra`` request ID mapped to a ``std::promise<JsonValue>`` for synchronous CLI commands.
4. **Zero Peer Hash Bugs**: Relies on TDLib's internal state machine for automatic ``AccessHash`` resolution across all supergroups and channels.

Technical Traceability Matrix
=============================

+-------------------+----------------------------+-----------------------+
| Technical Spec ID | Component                  | Fulfills Requirement  |
+===================+============================+=======================+
| ``[TECH-001]``    | ``grm::TdClient``          | ``[FUNC-001]``,       |
|                   |                            | ``[FUNC-002]``        |
+-------------------+----------------------------+-----------------------+
| ``[TECH-002]``    | ``grm::JsonValue``         | ``[FUNC-003]``,       |
|                   |                            | ``[FUNC-004]``        |
+-------------------+----------------------------+-----------------------+
| ``[TECH-003]``    | ``grm::App`` Controller    | ``[FUNC-005]``,       |
|                   |                            | ``[FUNC-006]``        |
+-------------------+----------------------------+-----------------------+
| ``[TECH-004]``    | File Transfer Engine       | ``[FUNC-007]``,       |
|                   | (Uploader & Downloader)    | ``[FUNC-008]``        |
+-------------------+----------------------------+-----------------------+
| ``[TECH-005]``    | Forum Topics Engine        | ``[FUNC-009]``,       |
|                   |                            | ``[FUNC-011]``        |
+-------------------+----------------------------+-----------------------+
| ``[TECH-006]``    | Chat Folder Engine         | ``[FUNC-013]``        |
+-------------------+----------------------------+-----------------------+
| ``[TECH-007]``    | Search Engine              | ``[FUNC-014]``        |
+-------------------+----------------------------+-----------------------+
| ``[TECH-008]``    | Search Hardening Engine    | ``[FUNC-014]``        |
+-------------------+----------------------------+-----------------------+
| ``[TECH-009]``    | Story & Status Engine      | ``[FUNC-015]``        |
+-------------------+----------------------------+-----------------------+
| ``[TECH-010]``    | Release Procedure Playbook | ``[FUNC-001]``        |
+-------------------+----------------------------+-----------------------+
| ``[TECH-011]``    | Automation, Profiles &     | ``[FUNC-016]``        |
|                   | Exit-Code Engine           |                       |
+-------------------+----------------------------+-----------------------+
| ``[TECH-012]``    | Daemon IPC & Live Watch    | ``[FUNC-017]``        |
|                   | Engine                     |                       |
+-------------------+----------------------------+-----------------------+
| ``[TECH-013]``    | Administration Suites &    | ``[FUNC-018]``        |
|                   | TDLib 1.8.70 Payloads      |                       |
+-------------------+----------------------------+-----------------------+
| ``[TECH-014]``    | Communities Suite, Chat    | ``[FUNC-002]``,       |
|                   | Usernames & Avatar Engine  | ``[FUNC-019]``        |
+-------------------+----------------------------+-----------------------+

