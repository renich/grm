============================================
Technical Architecture: Shell Autocompletion
============================================

Overview
--------

This technical architecture document describes the design of subcommand-level help dispatch and AOT multi-shell completion script generation in ``CommandRegistry`` (``include/grm/command_registry.hpp``, ``src/command_registry.cpp``, and ``src/command_specs.cpp``).

C++23 Subcommand Help Dispatch
------------------------------

In ``src/app.cpp``, ``App::run()`` routes ``-h``/``--help`` on any command or subcommand directly to ``CommandRegistry`` help renderers (``print_command_help()``, ``print_subcommand_help()``) supporting ``human``, ``markdown``, ``json``, and ``jsonl`` formats without initializing TDLib.

Multi-Shell AOT Completion Engine
---------------------------------

Defined in ``CommandRegistry::render_completion(std::string_view shell)`` and invoked via ``grm completion <bash|zsh|fish>``:

1. **Single Source of Truth**:

   * Global flags (including ``--profile``, ``--dry-run``, ``--fields``, ``-p|-P|--pretty``, ``-N|--name-format``, ``-u``,
     ``--full-name``, ``-F|--format``, ``--color``, ``-T|--test-dc``, etc.) and all ``CommandSpec``/``SubcommandSpec``/``OptionSpec``
     entries are introspected directly from ``CommandRegistry``.

2. **Full Option-Complete Parity Across Shells**:

   * ``completions/grm.bash`` (Bash): Completes global flags, top-level commands, subcommands, subcommand option flags, and
     static ``OptionSpec::value_hints`` enums.
   * ``completions/_grm`` (Zsh): Uses ``_arguments``/``_describe`` with per-command and per-subcommand option specifications and
     descriptions.
   * ``completions/grm.fish`` (Fish): Emits ``complete -c grm`` rules for global flags, commands, subcommands, and per-subcommand
     short/long flags and argument value lists.

3. **Build & Packaging Integration**:

   * ``GNUmakefile`` and ``packaging/grm.spec`` install and package all three completion artifacts into system and user
     directories (``bash-completion/completions/grm``, ``zsh/site-functions/_grm``, ``fish/vendor_completions.d/grm.fish``).
