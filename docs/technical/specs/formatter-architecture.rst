=======================================================
Technical Architecture: Formatter & Output Distribution
=======================================================

Overview
--------

This specification describes the C++23 design for the **grm::fmt** domain module. The module encapsulates output formatting, ANSI color palette management, type humanization dictionaries, field projection (``--fields``), compact vs pretty JSON control (``--pretty``), structured mutation results, and structured JSON/JsonL error payloads across Human, Markdown, JSON, JsonL, and Plain output modes.

Architecture & Domain Boundaries
--------------------------------

- ``include/grm/formatter.hpp``: Public API declarations for format modes, ANSI color wrappers, field projection, mutation result
  rendering, error rendering, and table/JSON renderers.
- ``src/formatter.cpp``: Implementation of ANSI styling, TTY detection (``isatty``), string alignment, field projection, and
  format rendering.

Data Types & Enums
------------------

Output Format & Color Mode Enums
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: cpp

   namespace grm::fmt {

   enum class OutputFormat : std::uint8_t {
     Auto,      // Human-readable grid for TTY, plain for non-TTY
     Human,     // Rich ANSI colored grid with human labels
     Markdown,  // GitHub Flavored Markdown tables
     Json,      // Compact JSON by default; indented when pretty=true
     JsonL,     // One compact JSON object per line (NDJSON)
     Plain      // Grid alignment without ANSI colors
   };

   enum class ColorMode : std::uint8_t {
     Auto,    // Enable colors if stdout is TTY and NO_COLOR is unset
     Always,  // Force ANSI color codes
     Never    // Suppress all ANSI color codes
   };

   } // namespace grm::fmt

Formatter Rendering Interface
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

* ``Formatter::render(payload, command_name, format, color_mode, out, verbose, pretty, fields)``:

  * **Pretty Control**: ``OutputFormat::Json`` emits compact single-line JSON when ``pretty == false`` and indented JSON when
    ``pretty == true`` (via ``-p|-P|--pretty``). ``OutputFormat::JsonL`` always emits one compact JSON object per line.
  * **Field Projection**: When ``fields`` (from ``--fields <csv>``) is non-empty, JSON/JsonL objects include only requested
    keys, and Markdown/Human/CSV outputs render only requested columns in specified order.

* ``Formatter::print_mutation_result(...)``:

  * Under ``Json`` or ``JsonL``, emits a structured mutation record on ``stdout`` (``ok``, ``action``, target entity IDs,
    ``dry_run``, and action-specific metadata).
  * Under Human/Markdown/Plain, prints a clean confirmation or dry-run preview.

* ``Formatter::print_error(err, format, color_mode, out)``:

  * Invoked by ``main()`` when ``-F json`` or ``-F jsonl`` is active, serializing ``ErrorPayload{code, error_type, message,
    remediation}`` as structured JSON/JsonL.

TTY Auto-Detection Logic
------------------------

Colors are automatically disabled if:

1. ``color_mode == ColorMode::Never``
2. ``color_mode == ColorMode::Auto`` AND ``!isatty(STDOUT_FILENO)``
3. The ``NO_COLOR`` environment variable is set and non-empty.
