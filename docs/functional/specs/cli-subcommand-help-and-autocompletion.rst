==========================================================
Functional Specification: Subcommand Help & Autocompletion
==========================================================

Overview
--------

This specification details subcommand-level help screen handling (e.g. ``grm login --help``) and the multi-shell AOT autocompletion architecture for **grm**.

Subcommand Help Screens
-----------------------

When ``-h`` or ``--help`` is passed alongside any command or subcommand, **grm** displays a focused help screen detailing that subcommand's usage, positional parameters, and accepted GNU/POSIX flags (rendered via ``CommandRegistry`` in ``human``, ``markdown``, or ``json``/``jsonl`` format; ``--help-all`` outputs the complete command tree).

Shell Autocompletion Architecture
---------------------------------

Autocompletion scripts reside in a dedicated top-level directory: ``completions/`` and are generated ahead-of-time via ``grm completion <bash|zsh|fish>`` directly from ``CommandRegistry``.

Supported Shell Extensions:
~~~~~~~~~~~~~~~~~~~~~~~~~~~

- ``completions/grm.bash``: Native Bash completion script with full global flags, commands, subcommands, and subcommand option
  flags/value enums.
- ``completions/_grm``: Native Zsh completion script with full global flags, commands, subcommands, and subcommand option flags.
- ``completions/grm.fish``: Native Fish completion script with full global flags, commands, subcommands, and subcommand option
  flags.

Installation Targets
--------------------

The build system provides dedicated installation targets across all three shells:

- ``make install-completions``: Installs Bash (``/usr/share/bash-completion/completions/grm``), Zsh
  (``/usr/share/zsh/site-functions/_grm``), and Fish (``/usr/share/fish/vendor_completions.d/grm.fish``) completions.
- ``make install-user-completions``: Installs Bash, Zsh, and Fish completions into user XDG/local directories under
  ``~/.local/share/``.
