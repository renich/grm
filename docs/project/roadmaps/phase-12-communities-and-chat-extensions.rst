============================================================
Phase 12: Telegram Communities & Chat Extensions for v0.13.0
============================================================

:Author: Rénich Bon Ćirić
:Status: Completed
:Type: Project Roadmap Specification
:Date: 2026-12-05

Overview
========

Phase 12 targets ``v0.13.0`` on top of Fedora's system ``tdlib-1.8.71`` package. It delivers GitHub tickets ``#1``, ``#2``,
and ``#3``: supergroup/channel public username management, active chat avatar inspection and downloading, enriched
``grm chat info`` metadata, and the full ``grm community`` management suite.

Milestones & Tracks
===================

Track 1: System TDLib 1.8.71 Build Baseline
-------------------------------------------

* **Task 12.1.1**: Remove legacy local ``~/.local`` TDLib ``1.8.70`` artifacts and verify clean CMake discovery, linkage
  against ``/usr/lib64/libtdjson.so.1.8.71``, and full test/doc pass under Fedora ``tdlib-devel-1.8.71``.

Track 2: Chat Usernames & Avatar Inspection and Download
--------------------------------------------------------

* **Task 12.2.1**: Implement ``grm chat set-username [--clear] <chat_id> [<username>]`` via ``setSupergroupUsername`` with
  ``--dry-run`` and ``-F json``, and expose ``username`` and active ``usernames`` from ``getSupergroup`` in ``grm chat info``
  for GitHub ``#2`` and ``[FUNC-002]``/``[TECH-014]``.
* **Task 12.2.2**: Implement ``grm chat get-photo [-o|--output <path>] [--small|--big] <chat_id|@username>`` via
  ``downloadFile``, and expose ``has_photo``, ``photo_id``, and ``photo_file_id`` in ``grm chat info`` for GitHub ``#3`` and
  ``[FUNC-002]``/``[TECH-014]``.
* **Task 12.2.3**: Add TDD unit tests covering CLI validation, ``--dry-run``, daemon ``client_cwd`` resolution, and mocked
  TDLib RPC responses across ``test_chat_crud`` and ``test_photo``.

Track 3: Telegram Communities Command Suite
-------------------------------------------

* **Task 12.3.1**: Add ``updateCommunity`` caching in ``App`` and ``AdminRuntime::lookup_community``, plus TDLib ``1.8.71``
  Communities payload builders in ``grm::payloads`` for ``[FUNC-019]`` and ``[TECH-014]``.
* **Task 12.3.2**: Implement ``src/cmd_community.cpp`` covering ``ls``, ``info``, ``create``, ``set-name``, ``set-photo``,
  ``chats``, ``add-chat``, ``rm-chat``, ``requests``, ``approve``, ``deny``, and ``delete``, and surface ``community_id`` in
  ``grm chat info`` for GitHub ``#1``.
* **Task 12.3.3**: Add dedicated ``test_community`` unit test suite plus ``test_cli_routing`` and ``test_command_registry``
  assertions verifying help, completions, dry-run previews, and mocked TDLib execution.

Track 4: Documentation, Completions & Sanitizer Verification
------------------------------------------------------------

* **Task 12.4.1**: Synchronize ``CHANGELOG.rst``, ``docs/user/grm.rst``, ``docs/man/grm.1.rst``, ``README.rst``,
  ``CONTRIBUTING.rst``, Bash/Zsh/Fish completions, and workspace/global ``SKILL.md`` manuals.
* **Task 12.4.2**: Verify ``make check``, ``make asan``, ``make tsan``, ``clang-format``, and ``crstlint``/``rstcheck`` pass
  cleanly with zero warnings or leaks.
