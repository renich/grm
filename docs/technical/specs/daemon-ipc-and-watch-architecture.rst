=============================================================
[TECH-012] Daemon IPC & Live Watch Architecture Specification
=============================================================

Overview
========

This technical specification defines the C++23 architecture for the persistent per-profile daemon, ``AF_UNIX`` NDJSON streaming
IPC, client auto-routing, and injection-safe live event watching (fulfills ``[FUNC-017]`` and ``ADR-004``).

Module Boundaries
=================

* ``include/grm/daemon.hpp``: ``DaemonProtocol``, ``DaemonServer``, and ``DaemonClient`` declarations plus socket path
  resolution helpers.
* ``src/daemon.cpp``: Socket lifecycle, ``SO_PEERCRED`` peer verification, NDJSON framing, ``poll`` disconnect monitoring, and
  client RPC routing.
* ``src/cmd_daemon.cpp``: ``App::cmd_daemon`` subcommand handlers (``run``, ``start``, ``stop``, ``status``, ``systemd``).
* ``src/cmd_watch.cpp``: ``App::cmd_watch`` (and ``msg tail`` alias), TDLib update normalization, streaming output, and
  subprocess dispatch.

Socket Path & Permissions
=========================

* **Primary Path**: ``$XDG_RUNTIME_DIR/grm-<profile>.sock`` created with mode ``0600`` (via ``umask``/``chmod``).
* **Fallback Path**: When ``XDG_RUNTIME_DIR`` is unset or non-writable, ``$XDG_STATE_HOME/grm/profiles/<name>/grm.sock`` (or
  ``~/.local/state/grm/profiles/<name>/grm.sock``) with ``0700`` parent directory permissions and ``0600`` socket permissions.
* **Stale Socket Recovery**: On ``daemon run`` startup, ``DaemonServer`` attempts a non-blocking ``connect()`` probe; if
  ``ECONNREFUSED`` is returned, the stale socket file is unlinked before ``bind()``.

DaemonProtocol & NDJSON Wire Framing
====================================

Every message on the ``AF_UNIX`` ``SOCK_STREAM`` connection is a single newline-delimited JSON object (``\n``):

.. code-block:: text

   {"type": "ping"}
   {"type": "pong", "pid": 4210, "profile": "default", "active_watches": 1}
   {"type": "request", "argv": ["msg", "ls", "123"], "format": "jsonl", "pretty": false}
   {"type": "stdout", "data": "{...}\n"}
   {"type": "stderr", "data": "info: ...\n"}
   {"type": "exit", "code": 0}

* **Client Routing (``DaemonClient``)**:

  1. Unless ``--no-daemon`` is set (or command is ``daemon``, ``login``, ``logout``, ``config``, ``doctor``, ``completion``),
     ``main()`` probes the resolved socket with ``{"type": "ping"}``.
  2. If responsive, ``DaemonClient`` transmits the ``request`` frame and relays streamed ``stdout``/``stderr`` frames directly to
     the CLI's streams until the terminal ``exit`` frame determines the process ``ExitCode``.
  3. If unresponsive and ``--daemon`` or ``config.daemon_auto_start`` is ``true``, the CLI spawns ``grm --profile <name> daemon
     start``, awaits readiness, and then routes over IPC.

Concurrency, Fan-Out & Disconnect Cancellation
==============================================

* **Shared Warm ``TdClient``**: ``DaemonServer`` owns one long-lived ``TdClient`` instance for the profile.
* **Serialized RPC Execution (``exec_mutex_``)**: Standard request/response commands (``chat``, ``msg``, ``member``, ``invite``,
  ``user``, ``session``, ``search``, etc.) acquire ``exec_mutex_`` and redirect scoped output streams into NDJSON ``stdout`` and
  ``stderr`` frames back to the connected client.
* **Concurrent Watch Fan-Out (``CallbackGuard``)**: ``grm watch`` connections register per-subscriber RAII ``CallbackGuard``
  hooks on ``TdClient::subscribe_update()`` without holding ``exec_mutex_``, allowing multiple concurrent ``watch`` streams to
  receive all 9 normalized TDLib updates simultaneously alongside normal RPC commands.
* **``poll`` Disconnect Cancellation**: Streaming handlers monitor the client socket descriptor with ``poll(..., POLLIN)``,
  ``POLLHUP``, and ``POLLERR`` (plus ``MSG_PEEK`` EOF check) so an abandoned client (``Ctrl-C`` or pipe break) cancels the watch
  loop and releases its ``CallbackGuard`` immediately.
* **Peer Authentication (``SO_PEERCRED``)**: ``DaemonServer`` queries ``getsockopt(fd, SOL_SOCKET, SO_PEERCRED, ...)`` after
  ``accept()`` and closes any connection whose ``cred.uid != geteuid()``.

Watch Event Normalization & Safe ``--exec``
===========================================

``cmd_watch.cpp`` normalizes 9 TDLib update types into ``WatchEvent`` records:

* ``message``: ``updateNewMessage``
* ``edit``: ``updateMessageContent``, ``updateMessageEdited``
* ``delete``: ``updateDeleteMessages``
* ``reaction``: ``updateMessageInteractionInfo``
* ``chat``: ``updateChatLastMessage``, ``updateChatReadInbox``, ``updateConnectionState``
* ``story``: ``updateStory``

For ``--exec <cmd>``, ``cmd_watch.cpp`` parses ``<cmd>`` into executable + static arguments without invoking ``/bin/sh``,
spawns the child process directly (``fork``/``execvp``), pipes the serialized ``WatchEvent`` JSON to child ``stdin``, and sets
only ``GRM_EVENT_TYPE``, ``GRM_CHAT_ID``, ``GRM_MESSAGE_ID``, and ``GRM_SENDER_ID`` in the child environment. Signal handlers for
``SIGINT`` and ``SIGTERM`` toggle an atomic stop flag to drain and exit cleanly.

Systemd User Unit Template (``grm daemon systemd``)
===================================================

``grm daemon systemd`` emits a ``Type=simple`` unit tailored to the active profile:

.. code-block:: ini

   [Unit]
   Description=grm Telegram TDLib Daemon (%i)
   After=network-online.target
   Wants=network-online.target

   [Service]
   Type=simple
   ExecStart=/usr/bin/grm --profile %i daemon run
   Restart=on-failure
   RestartSec=3
   NoNewPrivileges=true
   PrivateTmp=true

   [Install]
   WantedBy=default.target
