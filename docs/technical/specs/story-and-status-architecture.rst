==========================================
Story & Status Subsystem Architecture Spec
==========================================

:Author: Rénich Bon Ćirić
:Status: Approved
:Type: Technical Architecture Specification
:Date: 2026-11-13

Architectural Overview
======================

The **grm** Story and Custom Emoji Status subsystem (``[TECH-009]``) provides stateless C++23 CLI endpoints for TDLib ``1.8.70`` Story and Status APIs, routing all list, inspection, and mutation outputs through ``Formatter`` with semantic exit codes.

Component Architecture
======================

1. Module Layout
----------------

* ``include/grm/cmd_story.hpp``/``src/cmd_story.cpp``: Story argument parsing, interactive sticker payload builders, metadata
  prefetching, and execution handlers.
* ``include/grm/cmd_status.hpp``/``src/cmd_status.cpp``: Emoji status parsing, duration calculation, current status inspection
  (``cmd_status_current``), and execution handlers.
* ``include/grm/json_utils.hpp``/``src/json_utils.cpp``: RAII JSON utility wrappers including ``JsonValue::get_double`` and
  ``JsonValue::as_double``.
* ``include/grm/command_registry.hpp``/``src/command_registry.cpp``: Self-registering subcommand metadata for global help and
  autocompletions.

2. TDLib JSON Dispatching & Preload Protocols
---------------------------------------------

* **Story Posting & Overlays**: Dispatches ``postStory`` with ``inputStoryContentPhoto`` or ``inputStoryContentVideo``,
  ``storyPrivacySettings`` (``everyone``, ``contacts``, ``close_friends``), and interactive sticker areas via
  ``inputStoryAreas``:

  * Clickable link sticker: ``inputStoryAreaTypeLink`` with normalized ``storyAreaPosition`` coordinates.
  * Suggested reaction sticker: ``inputStoryAreaTypeSuggestedReaction`` with ``reactionTypeEmoji``.
  * Upload tracking: Listens for ``updateStoryPostSucceeded`` matching ``old_story_id`` against the provisional story ID to
    confirm upload and obtain the finalized server story ID.

* **Story Listing & Inspection**: Dispatches ``getChatActiveStories``, ``getChatPostedToChatPageStories``,
  ``getChatArchivedStories``, and ``getStory``, rendering via ``Formatter`` (Human/Markdown/JSON/JsonL/Plain).
* **Viewers & Analytics**: Dispatches ``getStoryInteractions`` (or ``getChatStoryInteractions`` when scoped to a chat) with
  query filtering and pagination limits.
* **Pin, Reactions, Privacy, Stealth, Edit & Delete**: Dispatches ``toggleStoryIsPostedToChatPage``, ``setStoryReaction``,
  ``setStoryPrivacySettings``, ``activateStoryStealthMode``, ``editStory``, and ``deleteStory``, emitting structured mutation
  results via ``Formatter::print_mutation_result()``. Single-story operations covering ``edit``, ``delete``, ``viewers``, ``pin``,
  ``unpin``, ``react``, and ``privacy`` pre-warm cold single-shot sessions via ``prefetch_story`` using ``getStory`` with
  ``only_local: false``, falling back to ``getChatActiveStories``, ``getChatPostedToChatPageStories``, and
  ``getChatArchivedStories`` plus a retry when the initial ``getStory`` misses to prevent ``400 Story not found`` errors.
* **Emoji Status Discovery & Current Inspection**:

  * ``cmd_status_ls`` dispatches ``getDefaultEmojiStatuses``, ``getRecentEmojiStatuses``, and ``getInstalledStickerSets``.
  * ``cmd_status_current`` dispatches ``getMe`` (or ``getChat`` + ``getSupergroup``/``getUser`` when ``--chat`` is set) to
    inspect the active ``emoji_status`` (``custom_emoji_id`` and ``expiration_date``) and formats via ``Formatter``.
  * ``cmd_status_set``/``clear`` dispatch ``setEmojiStatus`` or ``setChatEmojiStatus``.

3. Local TDLib Dependency Hierarchy & Fallback
----------------------------------------------

CMake discovery prioritizes ``~/.local/lib64/pkgconfig`` and ``~/.local/lib/pkgconfig`` before system paths. When Fedora packages update to ``tdlib-devel >= 1.8.70``, removal of the local prefix triggers an immediate fallback to the system library without build system reconfiguration.
