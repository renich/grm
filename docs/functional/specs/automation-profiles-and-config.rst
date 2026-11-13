===============================================================
Functional Sub-Spec: Automation, Profiles, Config & Diagnostics
===============================================================

Requirements Traceability
=========================

* **[FUNC-016]**: Automation, Multi-Profile Isolation, Configuration Management & System Diagnostics

Detailed Functional Descriptions
================================

[FUNC-016] Automation, Profiles, Config & Diagnostics
-----------------------------------------------------
The system must support deterministic scripting, multi-account profile isolation, configuration management, and self-diagnostics:

1. **Multi-Account Profiles**:

   - Global flag ``--profile <name>`` and environment variable ``GRM_PROFILE`` select an isolated session profile.
   - Precedence: ``--profile <name>`` > ``GRM_PROFILE`` > ``config.json`` (``profile``/``db_dir``) > ``default``.
   - Profile session databases reside at ``$XDG_DATA_HOME/grm/profiles/<name>/`` with zero legacy ``tdlib_db`` fallback.
   - Profile names must match ``[A-Za-z0-9._-]+``.

2. **Configuration Management (``grm config``)**:

   - ``grm config init [--api-id <id>] [--api-hash <hash>] [--profile <name>] [--force]``: Initialize ``config.json`` and
     profile directory with restrictive permissions (``0700`` dir, ``0600`` config file).
   - ``grm config path``: Print resolved ``config.json`` and active profile database directory paths.
   - ``grm config get <key>``: Read a configuration key (``api_id``, ``api_hash``, ``profile``, ``db_dir``, ``default_format``,
     ``default_color_mode``, ``default_name_format``).
   - ``grm config set <key> <value>``: Validate and persist a configuration key atomically to ``config.json``.

3. **Environment & Session Diagnostics (``grm doctor``)**:

   - ``grm doctor``: Inspect and report ``config.json`` readability/permissions, active profile name and database directory
     state, API credential presence, compiled/runtime TDLib version (``1.8.70``), and session file presence.
   - Supports ``-F json``/``jsonl``/``markdown``/``human`` output and exits non-zero (``3`` for auth/config issues, ``1`` for
     I/O errors) when critical checks fail.

4. **Dry-Run, Field Projection & Pretty Printing**:

   - ``--dry-run``: Validate inputs and print the resolved mutation action/TDLib payload preview without executing server calls.
   - ``--fields <csv>``: Project only the comma-separated field names across JSON, JsonL, CSV, and table outputs.
   - ``-p, -P, --pretty``: Emit compact single-line JSON by default in ``-F json`` mode and indented JSON when ``--pretty`` is set.

5. **Stdin & NDJSON Batch Execution**:

   - ``grm msg send`` accepts ``--stdin`` or ``-`` as the message body operand to read UTF-8 text from ``stdin``.
   - ``grm msg send --batch`` reads newline-delimited JSON (NDJSON) dispatch records from ``stdin``, emitting one JsonL outcome
     record per input line and returning exit code ``6`` on partial batch failure.

6. **Extended List Filtering & Sorting (``ListOptions``)**:

   - ``--until <ts|duration>``: Upper-bound timestamp filter complementing ``-S|--since``.
   - ``--has-media``: Restrict message listings to items containing media or document attachments.
   - ``--unread``: Restrict chat/topic listings to items with ``unread_count > 0``.
   - ``--sort <asc|desc>``: Deterministic chronological or primary-key sort order.

7. **Semantic Exit Codes & Structured Mutation/Error Payloads**:

   - Process exit codes: ``0`` (ok), ``1`` (internal/I/O error), ``2`` (usage/validation), ``3`` (auth/config), ``4`` (TDLib
     RPC/not-found), ``5`` (timeout), ``6`` (partial batch failure).
   - Under ``-F json``/``jsonl``, mutating commands emit structured result records on ``stdout`` and errors emit structured
     JSON/JsonL ``ErrorPayload`` objects via ``Formatter::print_error``.
