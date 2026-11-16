=========================================================
Functional Sub-Spec: Live Event Watch & Daemon Socket IPC
=========================================================

Requirements Traceability
=========================

* **[FUNC-017]**: Live Event Watch Stream (``grm watch``/``grm msg tail``) & Persistent Profile Daemon IPC (``grm daemon``)

Detailed Functional Descriptions
================================

[FUNC-017] Live Event Watch & Daemon IPC
----------------------------------------
The system must support real-time TDLib update streaming and a persistent per-profile background daemon over local UNIX domain
sockets:

1. **Live Event Stream (``grm watch`` or ``grm msg tail``)**:

   - ``grm watch [-c|--chat <chat_id>] [-t|--type <message|edit|delete|reaction|story|chat|all>] [--exec <cmd>] [-n|--limit <N>]``
     ``[--timeout <sec>]`` (aliased as ``grm msg tail``): Subscribe to live TDLib updates and emit normalized events continuously
     until ``--limit`` events are processed, ``--timeout`` expires, or ``SIGINT``/``SIGTERM`` requests graceful termination.
   - **Covered TDLib Updates (9 Update Types)**:

     * ``message``: ``updateNewMessage``
     * ``edit``: ``updateMessageContent``, ``updateMessageEdited``
     * ``delete``: ``updateDeleteMessages``
     * ``reaction``: ``updateMessageInteractionInfo``
     * ``chat``: ``updateChatLastMessage``, ``updateChatReadInbox``, ``updateConnectionState``
     * ``story``: ``updateStory``
     * ``all`` (default): All 9 update types listed above.

   - **Output & Buffering**:

     * ``-F jsonl`` (or piped non-TTY default when structured streaming is selected): Flushes one compact NDJSON event object
       per update without buffering.
     * ``-F json``: Emits compact or ``--pretty`` JSON event objects per update with immediate line flush.
     * ``-F human``/``markdown``/``plain``: Streams formatted table rows or single-line event records with immediate flush.

   - **Subprocess Dispatch (``--exec <cmd>``)**:

     * Executes ``<cmd>`` directly without invoking a shell (zero shell interpolation of message content or chat titles into
       ``argv``).
     * Writes the complete serialized event JSON object to the child process ``stdin``.
     * Exports strictly sanitized metadata environment variables: ``GRM_EVENT_TYPE``, ``GRM_CHAT_ID``, ``GRM_MESSAGE_ID``, and
       ``GRM_SENDER_ID``.

2. **Persistent Profile Daemon (``grm daemon``)**:

   - ``grm daemon run``: Run the profile daemon in the foreground (designed for ``systemd`` ``Type=simple`` services), listening
     on ``$XDG_RUNTIME_DIR/grm-<profile>.sock`` (mode ``0600``) or fallback ``$XDG_STATE_HOME/grm/profiles/<name>/grm.sock``
     (parent dir ``0700``, socket ``0600``).
   - ``grm daemon start``: Launch the profile daemon in the background and wait for a ``ping``/``pong`` readiness probe.
   - ``grm daemon stop``: Request graceful daemon shutdown, close ``TdClient``, and unlink the socket path.
   - ``grm daemon status``: Report daemon reachability, resolved socket path, PID, UID, active profile, ``ping`` latency, and
     active watch subscriber count (respects ``-F json``/``jsonl``/``markdown``/``human``).
   - ``grm daemon systemd``: Print a parameterized ``systemd`` user unit (``Type=simple``) invoking ``grm --profile <name> daemon
     run`` with hardening defaults.

3. **Global Routing Flags & Configuration**:

   - **Default Routing**: CLI commands probe the profile's socket with a short ``ping``; if a healthy daemon responds, the CLI
     routes the invocation over IPC automatically.
   - ``--no-daemon``: Bypass any running daemon socket and execute in-process with a transient ``TdClient``.
   - ``--daemon``: Opt-in auto-start; if no daemon is listening on the profile socket, spawn one automatically before routing
     the command over IPC.
   - ``config`` ``daemon_auto_start``: Boolean key in ``config.json`` (default ``false``) manageable via ``grm config get
     daemon_auto_start`` and ``grm config set daemon_auto_start true|false``; when ``true``, behaves identically to passing
     ``--daemon``.
