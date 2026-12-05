===================
grm Project Roadmap
===================

.. toctree::
   :maxdepth: 2

   roadmaps/phase-1-mvp
   roadmaps/phase-2-export-and-sync
   roadmaps/phase-3-file-uploads
   roadmaps/phase-4-forum-topics
   roadmaps/phase-5-output-formatter-and-llm-modes
   roadmaps/phase-6-full-crud-and-downloads
   roadmaps/phase-7-rich-text-emojis-and-branding
   roadmaps/phase-8-packaging
   roadmaps/phase-9-stories-and-status
   roadmaps/phase-10-automation-rich-messaging-and-tdlib-1.8.70
   roadmaps/phase-11-daemon-watch-admin-and-search-export
   roadmaps/phase-12-communities-and-chat-extensions
   development-workflow
   release-procedure
   audits/index

Executive Summary
=================

The **grm** project roadmap outlines the phased development sequence for the native C++23 Telegram CLI manager.

Phase Breakdown
===============

* **Phase 1 (MVP)**: Core TDLib C++23 Engine, Authentication, Chat Discovery, and Message Inspection. *(Completed & Deployed)*
* **Phase 2 (Data Export & Formatting)**: CSV/JSON Export, Unit Testing, App Modularization, and Interactive Search Filtering. *(Completed & Deployed)*
* **Phase 3 (File Uploads)**: Local File & Media Attachment Dispatch. *(Completed & Deployed)*
* **Phase 4 (Forum Topics)**: Supergroup Forum Topics Discovery & Thread-Scoped Messaging. *(Completed & Deployed)*
* **Phase 5 (Human & LLM Formatter Engine)**: ANSI Terminal Styling, Type Humanization, Markdown/JSON LLM Formats, and TTY Auto-Detection. *(Completed & Deployed)*
* **Phase 6 (Full CRUD & File Download Engine)**: Full CRUD operations across Chats, Groups, Channels, Forum Topics, Messages, and Single/Bulk File Attachment Downloading. *(Completed & Deployed)*
* **Phase 7 (Rich Text, Topic Emojis & Branding)**: Telegram Rich Text Entities, Supergroup Custom Topic Emojis, and Crystal Shard Visual Brand Assets. *(Completed & Deployed)*
* **Phase 8 (Automated Release Pipeline & FHS 3.0 Packaging)**: Tag-Triggered GitLab/GitHub Release Pipelines, POSIX Release Notes Extraction, and FHS 3.0/XDG Base Directory User Packaging. *(Completed & Deployed)*
* **Phase 9 (Stories & Custom Emoji Status Management)**: Photo/Video Stories, Interactive Sticker Overlays, Analytics, Pinning, Reactions, Privacy/Stealth Controls, Custom Emoji Status Badges, and Upstream Fallback Architecture. *(Completed & Deployed)*
* **Phase 10 (v0.11.0 Automation, Rich Messaging, Symmetry & TDLib 1.8.70)**: Isolated XDG profiles, ``config``/``doctor``,
  semantic exit codes, ``--dry-run``/``--fields``/``--batch``, structured JSON/JsonL mutation/error payloads, full ``Uploader``
  media/album parity, message reactions/scheduling/drafts/links/read-receipts, CRUD symmetry across
  ``auth``/``chat``/``folder``/``topic``/``file``/``search``/``status``, and option-complete Bash/Zsh/Fish completions.
  *(Completed & Deployed)*
* **Phase 11 (v0.12.0 Daemon IPC, Live Watch, Admin Suites & Search/Export)**: Persistent per-profile ``AF_UNIX`` daemon
  (``grm daemon``), real-time TDLib event streaming (``grm watch``/``grm msg tail`` with safe ``--exec``), modular
  ``member``/``invite``/``user``/``session`` administration suites, bounded parallel search with progressive NDJSON streaming,
  and ``Exporter`` ``html``/``txt`` transcripts with ``--with-media`` bundling (see
  `Phase 11 Roadmap <roadmaps/phase-11-daemon-watch-admin-and-search-export.rst>`_). *(Completed & Deployed)*
* **Phase 12: Telegram Communities & Chat Extensions for v0.13.0**: System Fedora TDLib ``1.8.71`` baseline, supergroup/channel
  ``grm chat set-username`` and active username inspection, ``grm chat get-photo`` avatar downloading and photo metadata in
  ``grm chat info``, and the full ``grm community`` management suite; see
  `Phase 12 Roadmap <roadmaps/phase-12-communities-and-chat-extensions.rst>`__. *Completed*

