==============================================
Rich Text, Topic Custom Emojis & Branding Spec
==============================================

This specification covers Telegram Rich Text Entity parsing (Markdown V2/HTML), Supergroup Forum Topic Custom Emoji Icons, and Project Branding Assets.

Functional Requirements
=======================

[FUNC-010] Telegram Rich Text Entity Formatting
-----------------------------------------------

- **Requirement**: ``grm msg send``, ``grm msg edit``, ``grm msg draft``, and ``grm story post|edit`` must parse user text
  using TDLib's ``parseMarkdown`` function for human-friendly Telegram Markdown (default), or ``parseTextEntities`` for
  ``html`` (``textParseModeHTML``) and ``markdownv2`` (``textParseModeMarkdown`` version 2) when selected via
  ``--parse-mode html|markdownv2|markdown``.
- **Behavior**:

  - Text input containing Markdown entities (e.g., ``**bold**``, ``__italic__``, ``~~strikethrough~~``, ``||spoiler||``,
    ``code``, ``[text](url)``) is transformed into TDLib ``formattedText`` JSON structure containing an ``entities``
    array of ``textEntity`` objects (``textEntityTypeBold``, ``textEntityTypeItalic``, ``textEntityTypeStrikethrough``,
    ``textEntityTypeSpoiler``, ``textEntityTypeCode``, ``textEntityTypeTextUrl``).
  - Tolerates unescaped punctuation characters without syntax errors.
  - Preserves raw string fallbacks if entity parsing fails.

[FUNC-011] Supergroup Forum Topic Custom Emoji Icons
----------------------------------------------------

- **Requirement**: ``grm topic create`` and ``grm topic edit`` must support custom Telegram emoji icon IDs.
- **Behavior**:

  - Accepts ``-e | --emoji | --icon <custom_emoji_id>`` CLI parameter.
  - Passes ``icon_custom_emoji_id`` string parameter in TDLib ``createForumTopic`` and ``editForumTopic`` requests.
  - Allows zero or numeric 64-bit integer Telegram custom emoji identifier strings.

[FUNC-012] Project Branding & Visual Logo Assets
------------------------------------------------

- **Requirement**: The project must maintain vector and raster logo assets styled after modern Crystal shard/flaw geometric design patterns.
- **Behavior**:

  - Vector SVG logo located at ``assets/logo.svg`` and raster PNG located at ``assets/logo.png``.
  - Embedded into ``README.rst`` and Sphinx documentation templates.
  - Features geometric faceted crystal shard visuals with vibrant gradient tones symbolizing TDLib high-performance C++23 message processing.
