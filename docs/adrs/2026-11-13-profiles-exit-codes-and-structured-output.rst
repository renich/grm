===========================================================================
ADR-003: Profile Storage Layout, Semantic Exit Codes, and Structured Output
===========================================================================

Date: 2026-11-13
Status: Accepted

Context
=======

Prior to ``v0.11.0``, **grm** exhibited three operational friction points for multi-account workflows and shell/LLM automation:

1. **Single Hardcoded Session Directory**: ``Config::load()`` resolved a single ``tdlib_db/`` path (``$XDG_DATA_HOME/grm/tdlib_db/`` or ``~/.local/lib/grm/tdlib_db/``) with no profile selector. Switching Telegram accounts required overriding ``HOME`` or ``XDG_DATA_HOME``.
2. **Collapsed Exit Codes**: ``main()`` returned ``1`` for every non-zero failure regardless of whether the error stemmed from invalid CLI syntax, missing authentication, a TDLib RPC rejection, a timeout, or a partial batch failure, while ``file get`` masked failures by returning ``0``.
3. **Unstructured Mutation & Error Output**: Mutating commands wrote only human log lines to ``stderr`` and omitted ``stdout`` records even when ``-F json`` or ``-F jsonl`` was requested, and ``Formatter::print_error()`` had no callers in ``main()``.

Decision
========

We adopt three coordinated architectural contracts starting in ``v0.11.0``:

1. **Clean XDG Profile Layout Without Legacy Fallback**:

   * Session databases live strictly under ``$XDG_DATA_HOME/grm/profiles/<name>/`` (defaulting to ``~/.local/share/grm/profiles/default/`` when ``XDG_DATA_HOME`` is unset).
   * Profile resolution precedence is: ``--profile <name>`` CLI flag > ``GRM_PROFILE`` environment variable > ``config.json`` ``"profile"`` or ``"db_dir"`` > ``"default"``.
   * Profile names are validated against ``[A-Za-z0-9._-]+`` to prevent path traversal.
   * **Pre-1.0 Clean Break**: No retro-compatibility fallback to legacy ``tdlib_db/`` directories is implemented. Pre-1.0 users re-authenticate or move an existing database directory explicitly into ``profiles/default/``.

2. **Semantic Process Exit Codes**:

   * ``grm`` defines ``enum class ExitCode : int``:

     * ``0`` (``Ok``): Command completed successfully.
     * ``1`` (``Error``): Internal error, runtime fault, or local filesystem/I/O error.
     * ``2`` (``Usage``): Invalid CLI syntax, unknown option/subcommand, or argument validation failure.
     * ``3`` (``Auth``): Missing or invalid authentication state, API credentials, or configuration error.
     * ``4`` (``TdError``): TDLib RPC failure or missing/not-found Telegram entity.
     * ``5`` (``Timeout``): TDLib RPC, upload/download, or authentication wait timeout.
     * ``6`` (``PartialBatch``): One or more items succeeded while one or more items failed in batch/NDJSON or multi-item execution.

   * ``App`` retains ``std::expected<int, std::string>`` command signatures and records typed failures via ``App::fail(ExitCode, std::string)``, ``last_exit_code()``, and a ``classify_error()`` fallback for legacy error strings.

3. **Structured Mutation & Error Output Under JSON/JsonL**:

   * Mutating commands emit structured records via ``Formatter::print_mutation_result()`` on ``stdout`` when ``-F json`` or ``-F jsonl`` is selected (including ``--dry-run`` previews marked with ``"dry_run": true``), while preserving concise human logging in interactive/human modes.
   * Under ``-F json`` or ``-F jsonl``, ``main()`` routes failures through ``Formatter::print_error()`` to emit structured ``ErrorPayload`` objects (``code``, ``error_type``, ``message``, ``remediation``).

Rationale
=========

1. **Deterministic Multi-Account Isolation**: Putting all profiles under ``$XDG_DATA_HOME/grm/profiles/<name>/`` without hidden fallback probes eliminates ambiguity in ``grm config path`` and ``grm doctor`` and prevents accidental cross-account database mixing.
2. **Scriptable Failure Handling**: Distinguishing usage errors (``2``), auth/config faults (``3``), TDLib/not-found errors (``4``), timeouts (``5``), and partial batch runs (``6``) allows CI/automation scripts to retry transient timeouts or halt immediately on usage/auth errors without parsing prose.
3. **End-to-End Machine Pipelines**: Emitting JSON/JsonL on both mutations and errors makes ``grm -F json`` and ``grm -F jsonl`` safe to pipe unconditionally into ``jq`` or LLM tool wrappers.

Consequences
============

* Pre-1.0 installations using ``tdlib_db/`` must migrate manually to ``profiles/default/`` or re-authenticate; ``grm doctor`` detects stale/missing profile directories and prints remediation guidance.
* All new and existing mutating subcommands must use ``Formatter::print_mutation_result()`` rather than logging only to ``stderr``.
* All batch and multi-target commands (``msg send --batch``, ``file get``, ``msg delete``) must return ``ExitCode::PartialBatch`` (``6``) on mixed outcomes.
