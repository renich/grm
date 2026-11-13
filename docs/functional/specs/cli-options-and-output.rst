==============================================
Functional Specification: CLI Options & Output
==============================================

Overview
--------

This specification defines the user-facing GNU/POSIX CLI option interface and output formatting guidelines for **grm**. It establishes global options, non-interactive login parameters, verbosity levels, semantic exit codes, and clean terminal output formatting adhering to GNU Coding Standards.

GNU Option Design Principles
----------------------------

1. **Strict GNU Option Compatibility**:

   - Short options use a single dash (e.g. ``-n 50``).
   - Long options use double dashes (e.g. ``--limit 50`` or ``--limit=50``).
   - Positional operands are restricted strictly to primary target identifiers (e.g., ``<chat_id>`` or ``<file>``). Optional flags,
     limits, formats, and outputs are configured via explicit short/long options.

2. **No Emoji Clutter**: Terminal output is clean, professional, and free of emojis.
3. **Structured Level Prefixes**: Output messages use clear, bracketed level indicators on ``stderr``:

   - ``[INFO]``: General status and informational messages.
   - ``[WARN]``: Warning alerts and retries.
   - ``[ERROR]``: Fatal errors and failed operations.
   - ``[AUTH]``: Authentication progress and state transitions.

4. **Controlled Verbosity**: Internal TDLib protocol updates (e.g. ``authorizationStateWaitTdlibParameters``) are suppressed by
   default in normal mode and only displayed when ``-v, --verbose`` or ``-d, --debug`` is set.

Global Options (GNU Long & POSIX Short Pairs)
---------------------------------------------

The CLI accepts global flags preceding or following command targets:

.. code-block:: text

   grm [GLOBAL_OPTIONS] <COMMAND> [COMMAND_OPTIONS]

Global Options:
~~~~~~~~~~~~~~~

- ``-h, --help``: Display structured usage help screen and exit.
- ``--help-all``: Display complete recursive help across all commands and subcommands.
- ``-V, --version``: Display version and build information and exit.
- ``-v, --verbose``: Enable detailed progress logging and TDLib state transitions.
- ``-d, --debug``: Enable raw TDLib JSON request/response payload tracing.
- ``-q, --quiet``: Suppress non-essential output (output only command results or errors).
- ``-c, --config <path>``: Specify custom configuration file path (default: ``~/.config/grm/config.json``).
- ``--profile <name>``: Select isolated session profile under ``$XDG_DATA_HOME/grm/profiles/<name>/`` (overrides ``GRM_PROFILE``).
- ``-F, --format <fmt>``: Output format: ``auto``, ``human``, ``markdown``, ``json``, ``jsonl``, ``plain`` (default: ``auto``).
- ``-p, -P, --pretty``: Pretty-print JSON output (default is compact JSON in ``-F json`` mode).
- ``--fields <csv>``: Project comma-separated fields across JSON, JsonL, CSV, and table outputs.
- ``--dry-run``: Validate inputs and preview mutation payload/action without executing server changes.
- ``-N, --name-format <mode>``, ``-u, --username``, ``--full-name``: Select sender display format.
- ``--color <mode>``: Color mode: ``auto``, ``always``, ``never`` (or ``--no-color``).
- ``-T, --test-dc``: Connect to Telegram Test Data Center environment (isolated test DB and servers).

Subcommand GNU Options Matrix
-----------------------------

Login & Auth Commands:
~~~~~~~~~~~~~~~~~~~~~~

- ``grm login [-p|--phone <number>] [-k|--code <code>] [-q|--qr] [--password-file <path>] [--password-stdin]``

  - ``-p, --phone <number>``: Pre-fill Telegram phone number in E.164 format.
  - ``-k, --code <code>``: Pre-fill authentication code for non-interactive scripts.
  - ``-q, --qr``: Authenticate via QR code in browser.
  - ``--password-file <path>``: Read 2FA cloud password from file without interactive prompt.
  - ``--password-stdin``: Read 2FA cloud password from ``stdin``.

- ``grm auth whoami``: Display active authenticated account profile and session state.

Config & Diagnostics Commands:
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

- ``grm config init|path|get|set``: Manage ``config.json`` and active profile layout.
- ``grm doctor``: Validate config, profile database directory, API credentials, TDLib version, and session files.

Message Subcommands:
~~~~~~~~~~~~~~~~~~~~

- ``grm msg ls [-t|--topic <id>] [-n|--limit <N>] [-S|--since <time>] [--until <time>] [-f|--filter <pattern>] [--has-media] [--sort asc|desc] [-r|--reverse] <chat_id>``
- ``grm msg search [-t|--topic <id>] [-q|--query "<pattern>"] [-n|--limit <N>] <chat_id>``
- ``grm msg export [-f|--format csv|json|jsonl|markdown] [-o|--output <file>] [-t|--topic <id>] [-n|--limit <N>] [-S|--since <time>] [--until <time>] [-F|--filter <pattern>] [-r|--reverse] <chat_id>``
- ``grm msg send [-a|--attach <file>] [-m|--media] [--media-type <type>] [-C|--caption "<text>"] [--parse-mode <mode>] [-t|--topic <id>] [-r|--reply-to <id>] [--spoiler] [--ttl <sec>] [--caption-above] [--schedule <time|online>] [--silent] [--protect] [--stdin] [--batch] <chat_id> ["<message>"|-]``
- ``grm msg edit [--caption "<text>"] [--media <file>] [--parse-mode <mode>] [--schedule <time|online|now>] <chat_id> <message_id> ["<new_text>"]``
- ``grm msg react|reactions|scheduled|read|draft|link|info|pin|unpin|forward|delete``

Examples
--------

Dry-Run Send with Profile & JSON Output:
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   grm --profile work --dry-run -F json msg send --parse-mode html -1001789902965 "<b>Status</b>: ready"

Projected JSONL History Listing:
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   grm -F jsonl --fields id,date,sender,text msg ls -n 50 --has-media -1002289735000
