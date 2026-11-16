======================================================================
Phase 11: Daemon IPC, Live Watch, Admin Suites & Search/Export (v0.12)
======================================================================

:Author: Rénich Bon Ćirić
:Status: In Progress
:Type: Project Roadmap Specification
:Date: 2026-11-15

Overview
========

Phase 11 (``v0.12.0``) introduces a persistent per-profile daemon over ``AF_UNIX`` sockets, real-time TDLib update streaming
(``grm watch``/``grm msg tail``), four new administrative suites (``member``, ``invite``, ``user``, ``session``), bounded
parallel search with progressive NDJSON streaming (``<200ms`` TTFR), and extended ``Exporter`` transcripts with media bundling.

Milestones & Tracks
===================

Track 1: Daemon IPC Transport & Live Event Watch
------------------------------------------------

* **Task 11.1.1**: Implement ``DaemonProtocol``, ``DaemonServer``, and ``DaemonClient`` (``AF_UNIX`` ``SOCK_STREAM``, ``0600``
  permissions, ``SO_PEERCRED`` UID check, ``poll`` disconnect cancellation, NDJSON ``request``/``stdout``/``stderr``/``exit``
  framing, ``exec_mutex_`` serialization) (``[FUNC-017]``, ``[TECH-012]``, ``ADR-004``).
* **Task 11.1.2**: Implement ``grm daemon run|start|stop|status|systemd``, global ``--daemon``/``--no-daemon`` routing, and
  ``config`` ``daemon_auto_start`` persistence (``[FUNC-017]``, ``[TECH-012]``, ``ADR-004``).
* **Task 11.1.3**: Implement ``grm watch`` (``grm msg tail`` alias) covering all 9 TDLib updates with concurrent ``CallbackGuard``
  fan-out, unbuffered JsonL/table/json output, ``SIGINT``/``SIGTERM`` graceful shutdown, and injection-safe ``--exec <cmd>``
  subprocess execution (``[FUNC-017]``, ``[TECH-012]``, ``ADR-004``).

Track 2: Member, Invite, User & Session Administration Suites
-------------------------------------------------------------

* **Task 11.2.1**: Add TDLib ``1.8.70`` payload builders in ``grm::payloads`` for member moderation, invite links, join
  requests, contacts/blocklists/saved tags, and active sessions (``[TECH-013]``).
* **Task 11.2.2**: Implement ``src/cmd_member.cpp`` (``ls``, ``info``, ``add``, ``ban``, ``unban``, ``kick``, ``promote``,
  ``restrict``, ``tag``, ``transfer-owner``, ``audit-log``) (``[FUNC-018]``, ``[TECH-013]``).
* **Task 11.2.3**: Implement ``src/cmd_invite.cpp`` (``ls``, ``create``, ``edit``, ``revoke``, ``check``, ``join``, ``requests``,
  ``approve``, ``deny``) (``[FUNC-018]``, ``[TECH-013]``).
* **Task 11.2.4**: Implement ``src/cmd_user.cpp`` (``contacts``, ``add-contact``, ``rm-contact``, ``import-contacts``, ``info``,
  ``photos``, ``block``, ``unblock``, ``blocked``, ``saved-tags``, ``saved-tag-label``, ``saved-search``) and
  ``src/cmd_session.cpp`` (``ls``, ``terminate``, ``terminate-others``) (``[FUNC-018]``, ``[TECH-013]``).

Track 3: Parallel Search Streaming, Export Enhancements & Hardening
-------------------------------------------------------------------

* **Task 11.3.1**: Refactor ``grm search`` for bounded ``std::jthread`` worker-pool parallel RPC gathering, progressive
  NDJSON/table streaming (``<200ms`` TTFR), server-side offset pagination, and TDLib ``1.8.70`` ``SearchChatTypeFilter`` parity
  (``[FUNC-014]``, ``[TECH-008]``).
* **Task 11.3.2**: Extend ``Exporter`` and ``grm msg export`` with ``html`` and ``txt`` transcript formats, ``--since``,
  ``--until``, ``--filter``, ``--sender``, and ``--with-media <dir>`` attachment bundling (``[FUNC-006]``).
* **Task 11.3.3**: Deliver unit tests, ASan/UBSan/TSan and ``clang-tidy`` verification, Bash/Zsh/Fish completions, man page,
  user manual, and skill synchronization.
