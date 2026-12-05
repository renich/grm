==============================
GRM - Group & Telegram Manager
==============================

----------------------------------------------
C++23/TDLib Telegram CLI User & Operator Guide
----------------------------------------------

:Authors: Rénich Bon Ćirić & Antigravity AI (Google DeepMind)
:Contact: renich@evalinux.com

:Manual section: 1
:Manual group: User Commands

Description
===========

**grm** is a high-performance, asynchronous CLI manager for Telegram built with modern C++23 and TDLib 1.8.70. It provides
comprehensive CRUD management for private chats, basic groups, supergroups, channels, stories, custom emoji statuses, folders,
and forum topics, alongside isolated session profiles, dry-run previews, and a multi-kind file upload/download engine.

Features
--------

* **Full Authentication & Profiles**: Interactive or non-interactive phone code, QR code, 2FA password verification,
  ``--profile`` isolation, ``grm config``, and ``grm doctor``.
* **Complete CRUD Lifecycle**: Full lifecycle support for chats, groups, forum topics, stories, statuses, folders, and
  text/media messages.
* **File Upload & Download Engine**: Upload up to 10 files or albums across 8 media kinds with spoilers, TTL, and
  view-once options, or batch download attachments with type filtering.
* **Context-Aware Shell Autocompletion**: Full Bash, Zsh, and Fish tab completion covering commands, subcommands, options,
  and choices.
* **Telegram Rich Text & Emoji Icons**: Configurable text parsing (``--parse-mode``), synchronized drafts, message
  reactions, and custom supergroup topic and profile emoji icons.
* **Multiple Output Formats**: Supports human-readable tables, ANSI color, Markdown, JSON, JSONL/NDJSON, plain text,
  CSV export, and ``--fields`` projection.
* **POSIX & GNU Standard Compliance**: Supports GNU short/long option flags, positional parameters, and deterministic
  exit codes ``0``–``6``.

Synopsis
========

.. code-block:: text

   grm [global-options] <command> [<subcommand>] [options] [args]

Global Options
==============

-h, --help
   Show command or subcommand help message and exit.

-H, --help=all
   Show exhaustive help screen for all commands and subcommands.

-V, --version
   Display version, git commit, and build environment information.

-v, --verbose
   Enable verbose TDLib log output to stdout.

-d, --debug
   Enable low-level debug tracing and JSON payload logging.

-q, --quiet
   Suppress informational messages and output only errors or data.

-c, --config <file>
   Specify alternative path to configuration file (default: ``~/.config/grm/config.json``).

--profile <name>
   Select isolated session profile name (overrides ``GRM_PROFILE`` and config default).

--dry-run
   Validate arguments and preview planned mutations without sending modifying TDLib requests.

--daemon
   Auto-start and route command through the persistent per-profile daemon over AF_UNIX IPC.

--no-daemon
   Bypass daemon IPC routing and execute the command directly in-process.

-T, --test-dc
   Connect to Telegram Test Data Center (DC) environment.

-F, --format <fmt>
   Set output format: ``human``, ``markdown``, ``json``, ``jsonl`` (or ``ndjson``), ``plain``, or ``csv``
   (default: ``auto``). Note: JSON format outputs compact single-line JSON by default.

-p, -P, --pretty
   Pretty-print JSON output with multi-line indentation and spacing (when used with ``-F json``).

--fields <csv>
   Select comma-separated fields for structured output projection.

-N, --name-format <fmt>
   Set sender name display format: ``username`` (default, e.g. ``@username``) or ``fullname`` (e.g. ``First Last``).

-u, --username
   Shortcut to set sender name format to ``username``.

--full-name
   Shortcut to set sender name format to ``fullname``.

--color <mode>
   Control ANSI color output: ``auto``, ``always``, or ``never`` (or ``--no-color``).

Commands & Subcommands
======================

Authentication, Config & Diagnostics
------------------------------------

grm auth whoami
   Display currently authenticated Telegram account details.

grm auth login [-p|--phone <num>] [-k|--code <code>] [-q|--qr] [--password-file <path>] [--password-stdin]
   Authenticate Telegram session (alias for ``grm login``).

grm auth logout
   Log out from Telegram and clear local session state (alias for ``grm logout``).

grm login [-p|--phone <num>] [-k|--code <code>] [-q|--qr] [--password-file <path>] [--password-stdin]
   Authenticate against Telegram servers using terminal phone code flow or browser QR code.

   -p, --phone <num>
      International phone number (e.g. ``+523330000000``).

   -k, --code <code>
      SMS or Telegram login code.

   -q, --qr
      Authenticate via QR code by generating an interactive HTML QR code page and opening it via ``xdg-open``.

   --password-file <path>
      Read 2FA cloud password from file.

   --password-stdin
      Read 2FA cloud password from stdin.

grm logout
   Log out from Telegram, terminate the active TDLib session, and clear local session state.

grm config init [--api-id <id>] [--api-hash <hash>] [--profile <name>] [--format <fmt>] [--color <mode>] [--sender-name-format <fmt>] [--force]
   Initialize a new ``config.json`` with secure ``0600`` permissions.

grm config path
   Print resolved configuration file path and active profile paths.

grm config get [<key>]
   Display active configuration or retrieve a single setting (supports ``daemon_auto_start``).

grm config set <key> <value>
   Update a configuration key in ``config.json`` (including ``daemon_auto_start``).

grm doctor
   Run local environment, config, profile, credentials, and TDLib diagnostics.

Profile Daemon & Live Watch
---------------------------

grm daemon run
   Run the persistent per-profile TDLib AF_UNIX daemon in the foreground.

grm daemon start
   Start a detached background daemon for the active profile and await readiness.

grm daemon stop
   Gracefully stop the running profile daemon and remove its socket.

grm daemon status
   Display daemon reachability, PID, UID, socket path, ping latency, active watches, and uptime.

grm daemon systemd [--exec-path <path>]
   Print a ``systemd`` user unit template (``Type=simple``) for the active profile.

grm watch [-c|--chat <id>] [-t|--type <types>] [--exec <cmd>] [-n|--limit <N>] [--timeout <sec>] [<chat_id>]
   Stream live normalized TDLib events (``message``, ``edit``, ``delete``, ``reaction``, ``story``, ``chat``). Also aliased
   as ``grm msg tail``.

   -c, --chat <chat_id>
      Filter events to a single chat ID.

   -t, --type <types>
      Comma-separated event types: ``message``, ``edit``, ``delete``, ``reaction``, ``story``, ``chat``, or ``all``.

   --exec <cmd>
      Spawn subprocess directly without ``/bin/sh``, piping event JSON on stdin and setting ``GRM_*`` environment variables.

   -n, --limit <N>
      Stop after emitting ``N`` events.

   --timeout <sec>
      Stop after ``<sec>`` seconds.

Chat & Group Management
-----------------------

grm chat ls [-n|--limit <N>] [-S|--since <time>] [-U|--until <time>] [-f|--filter <pat>] [options]
   List active chats, supergroups, channels, and private conversations.

   -n, --limit <N>
      Maximum number of chats to list (default: 100).

   -S, --since <duration|date>
      Filter chats active since natural duration (e.g. ``"1 day ago"``, ``"2h"``), ISO date, or timestamp.

   -U, --until <duration|date>
      Filter chats active at or before timestamp or duration.

   -f, --filter, --sender <pattern>
      Filter chats by title or ID pattern (case-insensitive substring or regex). Repeatable.

   -F, --folder <id>
      Filter chats by folder ID (mutually exclusive with ``--archived``).

   --archived
      List chats from the Archive chat list.

   --unread
      Only show chats with unread messages.

   --sort <asc|desc>
      Sort order: ``asc`` or ``desc``.

   -r, --reverse
      Reverse chat display order.

grm chat create <group|channel> [--private|--public <username>] [--forum] [-d|--description "<text>"] "<title>"
   Create a new basic group, supergroup, or broadcast channel.

   --private
      Create as a private chat/channel.

   --public <username>
      Create as a public supergroup/channel with username.

   --forum
      Enable forum topics on created supergroup.

   -d, --description "<text>"
      Initial group or channel description.

grm chat info <chat_id>
   Display detailed metadata for a specific chat or group, including active ``username`` and ``usernames``, ``has_photo``,
   ``photo_id``, ``photo_file_id``, and non-zero ``community_id``.

grm chat set-title <chat_id> "<new_title>"
   Update the title of a group or channel.

grm chat set-desc <chat_id> "<description>"
   Update the description of a supergroup or channel.

grm chat set-username [--clear] <chat_id> [<username>]
   Assign, change, or clear the public ``@username`` of an existing supergroup or broadcast channel via
   ``setSupergroupUsername``; supports ``--dry-run`` and ``-F json``.

grm chat set-photo [options...] <chat_id|@username> [<file>]
   Set, suggest, or clear a chat photo (groups, supergroups, channels via ``setChatPhoto``; private chats via
   ``setUserPersonalProfilePhoto`` or ``--suggest``). Options: ``--animation``, ``--static``, ``--timestamp <sec>``,
   ``--previous <id>``, ``--custom-emoji-id <id>``, ``--sticker <set:id>``, ``--bg-color <hex>``, ``--suggest``,
   ``--clear``/``--delete``.

grm chat get-photo [-o|--output <path>] [--small|--big] <chat_id|@username>
   Download the active avatar photo of a basic group, supergroup, channel, or private chat via ``downloadFile``, returning
   structured metadata with file path, dimensions, variant, ``file_id``, and ``photo_id``.

grm chat rm-photo <chat_id|@username>
   Remove a group/channel photo or clear a private-chat personal photo override.

grm chat pin <chat_id>
   Pin a chat or group at the top of the chat list.

grm chat unpin <chat_id>
   Unpin a chat or group from the top of the chat list.

grm chat delete [--revoke] <chat_id>
   Delete chat history or leave group/channel (use ``--revoke`` to delete for all participants).

grm chat leave <chat_id>
   Leave a group, supergroup, or channel.

grm chat archive <chat_id>
   Move chat to Archive chat list.

grm chat unarchive <chat_id>
   Restore chat from Archive to Main chat list.

grm chat mute [--for|--duration <duration>] <chat_id>
   Mute chat notifications (e.g. ``1h``, ``8h``, ``7d``; default forever).

grm chat unmute <chat_id>
   Unmute chat notifications.

grm chat unread [--clear|--read|--unread] <chat_id>
   Toggle or explicitly set marked-as-unread status on chat.

Message Lifecycle
-----------------

grm msg ls [-t|--topic <id>] [-n|--limit <N>] [-S|--since <time>] [-U|--until <time>] [options] <chat_id>
   List messages from a chat or forum topic in chronological order (oldest first at top, newest at bottom).

   -n, --limit <N>
      Maximum number of messages to display (default: 20).

   -t, --topic <id>
      Filter messages by forum topic ID.

   -S, --since <duration|date>
      Filter messages since natural duration (e.g. ``"1 day ago"``, ``"2h"``, ``"yesterday"``), ISO date, or timestamp.

   -U, --until <duration|date>
      Filter messages at or before natural duration, ISO date, or timestamp.

   -f, --filter, --sender <pattern>
      Filter messages by sender username, display name, or pattern (case-insensitive substring or regex). Repeatable.

   --has-media
      Only show messages with attachments or media.

   --unread
      Only show unread messages.

   --sort <asc|desc>
      Sort order: ``asc`` or ``desc``.

   -r, --reverse
      Display messages in reverse-chronological order (newest first at top).

grm msg pin [--silent] [--only-for-self] <chat_id> <message_id>
   Pin a specific message in a chat or supergroup (supports ``--silent`` and ``--only-for-self``/``--self``).

grm msg unpin [-a|--all] <chat_id> [<message_ids...>]
   Unpin specific message(s) or all pinned messages in a chat or supergroup.

   -a, --all
      Unpin all pinned messages in the chat.

grm msg export [-f|--format csv|json|jsonl|ndjson|markdown|html|txt] [-o|--output <file>] [-t|--topic <id>] [-n|--limit <N>] [-S|--since <time>] [-U|--until <time>] [-F|--filter <pattern>] [--sender <pattern>] [--with-media <dir>] [-r|--reverse] <chat_id>
   Export chat or topic history to CSV, JSON, JSONL/NDJSON, Markdown, standalone HTML, or plain text.

   -f, --format <fmt>
      Export file format: ``csv``, ``json``, ``jsonl``, ``ndjson``, ``markdown``, ``html``, or ``txt``.

   -o, --output <file>
      Output target file path.

   -t, --topic <id>
      Target specific forum topic ID.

   -n, --limit <N>
      Maximum number of messages to export.

   -S, --since <time>, -U, --until <time>
      Filter exported messages by start/end timestamp or duration.

   -F, --filter <pattern>, --sender <pattern>
      Filter exported messages by content or sender regex pattern.

   --with-media <dir>
      Download referenced media attachments into ``<dir>`` and record relative paths.

   -r, --reverse
      Export messages in reverse chronological order.

grm msg tail [-c|--chat <id>] [-t|--type <types>] [--exec <cmd>] [-n|--limit <N>] [--timeout <sec>] [<chat_id>]
   Stream live message and chat updates (alias for ``grm watch``).

grm msg search [-t|--topic <id>] [-q|--query "<query>"] [-S|--since <time>] [-f|--filter <pat>] [--sender <pat>] [-n <N>] <chat_id>
   Search message history using query pattern or regex.

   -q, --query "<query>"
      Search query substring or regex pattern.

   -n, --limit <N>
      Maximum matching messages to return.

   -t, --topic <id>
      Target specific forum topic ID.

   -S, --since <duration|date>
      Filter messages from date or duration.

   -f, --filter, --sender <pattern>
      Filter matched messages by sender name, ID, or pattern.

grm msg send [-a|-A|--attach <file>] [-m|--media] [-T|--type <kind>] [-C|--caption "<text>"] [options] <chat_id> ["<message>"]
   Send a text message, file attachment(s), or media album.

   -a, -A, --attach, --attachment <file>
      Path to local file attachment (repeatable; multiple compatible files group into an album).

   -m, --media
      Send attachment as inline visual media.

   -T, --type, --media-type <kind>
      Media kind: ``auto``, ``photo``, ``video``, ``audio``, ``voice``, ``video_note``, ``animation``, ``sticker``, ``document``.

   -C, --caption "<text>"
      Caption text for file attachment.

   --parse-mode <mode>
      Text parser mode: ``markdown`` (default, via TDLib ``parseMarkdown``), ``markdownv2``, ``html``, or ``plain``.
      Note: TDLib ``parseMarkdown`` does not support nested inline `` `code` `` inside ``**bold**``; use ``--parse-mode html`` with ``<b><code>...</code></b>`` for structured technical reports mixing bold and code spans.

   --stdin
      Read message body from stdin (also triggered by trailing ``-``).

   --batch
      Read NDJSON batch send items from stdin (returns exit code ``6`` on partial failure).

   --silent, --protect
      Send silently without sound, or protect message from forwarding/saving.

   --spoiler, --ttl <sec>, --once, --caption-above
      Media presentation and self-destruct controls.

   --schedule <time>
      Schedule send time (ISO timestamp, duration, or ``when-online``).

   -t, --topic <id>
      Target specific forum topic ID.

   -r, --reply-to <msg_id>
      Reply to a specific message ID.

grm msg info <chat_id> <message_id>
   View detailed message metadata.

grm msg edit [-C|--caption "<text>"] [--media <file>] [-T|--type <kind>] [options] <chat_id> <message_id> ["<new_text>"]
   Edit sent text message, media caption, replacement media (``--spoiler``, ``--ttl``, ``--once``, ``--caption-above``),
   or scheduled send time (``--schedule <time|now>``). Supports ``--parse-mode`` and ``--stdin``/``-``.

grm msg delete [-e|--for-everyone] <chat_id> <message_ids...>
   Delete one or more messages.

   -e, --for-everyone
      Delete message for all participants in group.

grm msg forward [-f|--from <src>] [--to <dst>] [-t|--topic <id>] [-c|--copy] [--remove-caption] [options] <dst> <message_ids...>
   Forward one or more messages to another chat or forum topic (positional ``<source_chat_id>`` optional when ``-f`` given).
   Supports ``--silent`` and ``--schedule <time>``.

grm msg react [--remove] [--big] [--custom-emoji <id>] <chat_id> <message_id> [<emoji>]
   Add or remove an emoji or custom emoji reaction on a message.

grm msg reactions [-n|--limit <N>] [--emoji <emoji>] [--offset <token>] <chat_id> <message_id>
   List added reactions on a message.

grm msg scheduled <chat_id>
   List scheduled messages in a chat.

grm msg read <chat_id> <message_ids...>
   Mark specific messages in chat as read.

grm msg draft [-t|--topic <id>] [-r|--reply-to <id>] [--parse-mode <mode>] [--stdin] [--clear] <chat_id> ["<text>"]
   Set or clear a synchronized chat or topic message draft.

grm msg link [--thread] [-t|--topic <id>] [--album] <chat_id> <message_id>
   Generate an HTTPS permalink for a message.

Forum Topic Management
----------------------

grm topic ls [-n|--limit <N>] [-S|--since <time>] [-U|--until <time>] [-f|--filter <pat>] [--unread] [--sort asc|desc] [-r] <sg_id>
   List active forum topics in a Telegram supergroup.

grm topic create [-e|--emoji|--icon <id>] [--icon-color <color>] <supergroup_id> "<topic_name>"
   Create a new forum topic in a supergroup with optional custom emoji icon and RGB ``--icon-color`` (e.g. ``0x6FB9F0``).

grm topic info <supergroup_id> <topic_id>
   View detailed metadata for a forum topic.

grm topic edit [-e|--emoji|--icon <id>] [--name "<name>"] <supergroup_id> <topic_id> ["<new_name>"]
   Rename an existing forum topic or change its custom emoji icon.

grm topic close <supergroup_id> <topic_id>
   Close a forum topic.

grm topic reopen <supergroup_id> <topic_id>
   Reopen a closed forum topic.

grm topic pin <supergroup_id> <topic_id>
   Pin a forum topic.

grm topic unpin <supergroup_id> <topic_id>
   Unpin a forum topic.

grm topic delete <supergroup_id> <topic_id>
   Delete a forum topic and its history.

grm topic link <supergroup_id> <topic_id>
   Generate an HTTPS permalink for a forum topic.

Story Management
----------------

grm story post [-f|--file <path>|-p|--photo <path>|-v|--video <path>] [-c|--caption <caption>] [--parse-mode <mode>] [options]
   Publish a new photo or video story with optional link and reaction sticker overlays.

   -f, --file <path>
      Path to local media file to publish as story (auto-detects photo or video by extension).

   -p, --photo <path>
      Path to local photo image file to publish as story.

   -v, --video <path>
      Path to local video file to publish as story.

   -c, --caption <caption>
      Story caption (supports URLs and Markdown formatting).

   --parse-mode <mode>
      Caption parser mode: ``markdown`` (default), ``markdownv2``, ``html``, or ``plain``.

   --privacy <setting>
      Privacy setting: ``everyone`` (default), ``contacts``, or ``close_friends``.

   --period <time>
      Active story duration: ``6h``, ``12h``, ``24h`` (default), or ``48h``.

   --pinned
      Pin story to chat page/profile under the permanent "Posts" tab (sets ``is_posted_to_chat_page: true``).

   --protect
      Protect story content from saving and forwarding.

   -l, --link <url>
      Add a clickable link sticker overlay on the story.

   -r, --reaction <emoji>
      Add an interactive suggested reaction sticker button.

   -C, --chat <id>
      Target chat or channel ID (default: personal account).

grm story edit -s|--story-id <id> [-p|--photo <path>|-v|--video <path>] [-c|--caption <caption>] [--parse-mode <mode>] [options]
   Edit media content, caption, or interactive stickers of an existing story.

   -s, --story-id <id>
      Story identifier to edit.

   -p, --photo <path>
      New photo image file for story.

   -v, --video <path>
      New video file for story.

   -c, --caption <caption>
      New story caption.

   --parse-mode <mode>
      Caption parser mode: ``markdown`` (default), ``markdownv2``, ``html``, or ``plain``.

   -l, --link <url>
      Add or update clickable link sticker overlay URL (requires ``-p``/``-v`` media replacement).

   -r, --reaction <emoji>
      Add or update interactive reaction button emoji (requires ``-p``/``-v`` media replacement).

   -C, --chat <id>
      Target chat or channel ID (default: personal account).

grm story info -s|--story-id <id> [-C|--chat <id>]
   Display full story metadata, interaction counters, views, forwards, and attached interactive stickers.

   -s, --story-id <id>
      Story identifier to inspect.

   -C, --chat <id>
      Target chat or channel ID.

grm story viewers -s|--story-id <id> [-n|--limit <N>] [-q|--query <text>]
   List viewers and reactions for a story posted by your account.

   -s, --story-id <id>
      Story identifier.

   -n, --limit <N>
      Maximum number of viewers to display (default: 50).

   -q, --query <text>
      Filter viewers by name or username.

grm story pin -s|--story-id <id> [-C|--chat <id>]
   Pin an active story to your profile page under the permanent "Posts" tab.

   -s, --story-id <id>
      Story identifier to pin.

   -C, --chat <id>
      Target chat or channel ID.

grm story unpin -s|--story-id <id> [-C|--chat <id>]
   Unpin a story from your profile page "Posts" tab.

   -s, --story-id <id>
      Story identifier to unpin.

   -C, --chat <id>
      Target chat or channel ID.

grm story react -s|--story-id <id> -e|--emoji <emoji> [-C|--chat <id>]
   Set or remove a reaction on a story.

   -s, --story-id <id>
      Story identifier.

   -e, --emoji <emoji>
      Reaction emoji (pass empty string ``""`` to remove reaction).

   -C, --chat <id>
      Target chat or channel ID.

grm story privacy -s|--story-id <id> --privacy <everyone|contacts|close_friends>
   Update the privacy scope of an existing story.

   -s, --story-id <id>
      Story identifier to modify.

   --privacy <setting>
      New privacy scope (``everyone``, ``contacts``, ``close_friends``).

grm story stealth
   Activate story stealth mode for 25 minutes, hiding your story views (Telegram Premium).

grm story ls [-C|--chat <id>] [-n|--limit <N>] [-p|--pinned] [-a|--archived] [-A|--all]
   List active stories, pinned profile posts, and archived stories.

   -C, --chat <id>
      Target chat or channel ID (default: personal account).

   -n, --limit <N>
      Maximum number of stories to display (default: 20).

   -p, --pinned, --posts
      List stories posted to profile/chat page.

   -a, --archived
      List archived stories.

   -A, --all
      List active, pinned profile, and archived stories combined.

grm story delete -s|--story-id <id> [-C|--chat <id>]
   Delete a published story by identifier.

   -s, --story-id <id>
      Story identifier to delete.

   -C, --chat <id>
      Target chat or channel ID (default: personal account).

Emoji Status Management
-----------------------

grm status ls [-f|--filter <query>] [-r|--recent] [-p|--packs] [<query>]
   List and search available default, recent, and custom status emojis across installed packs (including official ``Animated Emoji``).

   -f, --filter <query>
      Filter emojis by unicode character, description, pack name, or ID.

   -r, --recent
      Show recent custom emoji statuses.

   -p, --packs
      Show installed custom emoji packs.

grm status set -e|--emoji <id> [-d|--duration <time>] [-C|--chat <id>]
   Set a custom Telegram emoji status badge.

   -e, --emoji <id>
      Custom Telegram emoji identifier (int64 string).

   -d, --duration <time>
      Status badge duration (e.g. ``30m``, ``1h``, ``8h``, ``2d``, ``1w``).

   -C, --chat <id>
      Target boosted channel or supergroup chat ID.

grm status clear [-C|--chat <id>]
   Clear active custom emoji status badge.

   -C, --chat <id>
      Target boosted channel or supergroup chat ID.

grm status current [-C|--chat <id>]
   Show currently active custom emoji status badge.

   -C, --chat <id>
      Target supergroup or channel ID (default: personal account).

File Upload & Download Engine
-----------------------------

grm file get [-a|-A|--all] [-o|--output <dir|file>] [-t|--topic <id>] [-n|--limit <N>] [--type <kind>] <chat_id> [<msg_ids...>]
   Download specific attachment files by message ID, or bulk download all media files when ``-a``, ``-A``, or ``--all``
   is specified (returns exit code ``6`` on partial batch failure).

   -a, -A, --all
      Bulk download all attachment files in chat or topic.

   -o, --output <dir|file>
      Destination directory path or target file path.

   -t, --topic <id>
      Target specific forum topic ID.

   -n, --limit <N>
      Maximum messages to scan during bulk download (default: 100).

   --type <type>
      Filter media type: ``photo``, ``image``, ``video``, ``doc``, ``document``, ``audio``, ``voice``, ``animation``,
      ``gif``, ``sticker``, ``video_note``, or ``all``.

grm file info <file_id> | <chat_id> <message_id>
   Inspect TDLib file metadata and local/remote download state by TDLib ``file_id`` or message coordinates.

grm file upload [-m|--media] [-T|--type <kind>] [-C|--caption "<text>"] [-t|--topic <id>] [options] <chat_id> <file...>
   Upload up to 10 file(s) or a media album to a chat or topic. Supports ``-r|--reply-to <id>``, ``--parse-mode <mode>``,
   ``--spoiler``, ``--ttl <sec>``, ``--once``, ``--caption-above``, ``--silent``, and ``--protect``.

Chat Folder Management
----------------------

grm folder ls [-v|--verbose]
   List all custom chat folders with included and excluded chat counts.

   -v, --verbose
      Display detailed folder metadata including full chat ID lists.

grm folder create "<title>" [-g|--include-groups] [-c|--include-channels] [-b|--include-bots] [options]
   Create a new chat folder. Supports ``-C|--include-contacts``, ``-N|--include-non-contacts``, ``--exclude-muted``,
   ``--exclude-read``, ``--exclude-archived``, ``-i|--include-chats <ids>``, ``-p|--pinned-chats <ids>``,
   ``-e|--exclude-chats <ids>``, ``--icon <name>``, ``--color|--color-id <-1..6>``, and ``--shareable|--is-shareable``.

grm folder edit <folder_id> [-t|--title "<name>"] [-a|-r|-P|-U <chat_id>] [options]
   Edit an existing chat folder configuration. Supports ``--icon <name>``, ``--color|--color-id <-1..6>``,
   ``--shareable|--is-shareable|--no-shareable``, ``--add-excluded-chat <id>``, ``--remove-excluded-chat <id>``,
   ``-i|--include-chats <ids>``, ``-p|--pinned-chats <ids>``, ``-e|--exclude-chats <ids>``, and all 8 boolean filter
   flags (``=true|false`` supported).

grm folder info <folder_id>
   Display detailed metadata and chat lists for a folder.

grm folder delete <folder_id>
   Delete a chat folder by its numeric identifier.

grm folder invite [ls|create|delete] [--create|--delete <link>] [-N|--name "<label>"] [-c|--chats <csv>] <folder_id>
   List, create, or delete shareable chat folder invite links (pass ``--link <url>`` or positional link for delete).

Universal Cross-Domain Search
-----------------------------

grm search <query> [-t|--type <all|bot|channel>] [-n|--limit <count>] [-o|--offset <count>] [--stream] [-v|--verbose]
   Execute an aggregated parallel multi-domain search across chats, users, messages, and files.

   -t, --type <kind>
      Filter chat results by type: ``all``, ``bot``, or ``channel``.

   --stream
      Emit matching results progressively as workers resolve.

   -n, --limit <count>
      Maximum search results per domain category (default: 10).

   -o, --offset <count>
      Offset starting result index (default: 0).

   -v, --verbose
      Display verbose entity metadata.

grm search chats <query> [-t|--type <all|bot|channel>] [-n|--limit <count>] [-o|--offset <count>] [--stream] [-v|--verbose]
   Search public and private chats, supergroups, and broadcast channels.

grm search supergroups <query> [-n|--limit <count>] [-o|--offset <count>] [--stream] [-v|--verbose]
   Search supergroups specifically, including forum supergroups.

grm search channels <query> [-n|--limit <count>] [-o|--offset <count>] [--stream] [-v|--verbose]
   Search broadcast channels specifically.

grm search msgs <query> [-c|--chat <chat_id>] [--topic <id>] [-t|--type <kind>] [-S|--since <time>] [-U|--until <time>] [--stream] [options]
   Search message history globally across all chats or scoped to a specific chat/topic.

   -c, --chat <chat_id>
      Restrict message search to target chat ID.

   --topic <id>
      Restrict search to forum topic thread (requires ``-c|--chat``).

   -t, --type <kind>
      Filter message content/status kind (e.g. ``all``, ``photo``, ``video``, ``doc``, ``audio``, ``voice``, ``animation``,
      ``poll``, ``url``, ``mention``, ``pinned``).

   -S, --since <time>, -U, --until <time>
      Filter messages by date or duration range.

   --chat-list <main|archive>, --chat-type <private|group|channel|community>
      Scope global message search to chat list or chat type (cannot combine with ``-c``).

grm search users <query> [-n|--limit <count>] [-o|--offset <count>] [--stream] [-v|--verbose]
   Search contacts, direct messages, and public user profiles.

grm search files <query> [-t|--type <kind>] [-c|--chat <chat_id>] [--topic <id>] [-S|--since <time>] [-U|--until <time>] [--stream] [options]
   Search file attachments and media across chats.

   -t, --type <type>
      Filter attachment type: ``doc``, ``document``, ``photo``, ``image``, ``video``, ``audio``, ``voice``, ``video_note``,
      ``animation``, ``gif``, or ``all`` (default: ``doc``). Also supports ``--chat-list``, ``--chat-type``, ``--stream``,
      ``-n``, ``-o``, and ``-v``.

Member Moderation & Rights
--------------------------

grm member ls [-f|--filter <type>] [-q|--query <text>] [-t|--topic <id>] [-o|--offset <N>] [-n|--limit <N>] <chat_id>
   List or search chat members (``recent``, ``admins``, ``banned``, ``restricted``, ``bots``, ``contacts``, ``mention``,
   ``search``).

grm member info <chat_id> <user_id>
   Inspect member status, custom tag, and administrator rights.

grm member add [-f|--forward-limit <N>] <chat_id> <user_ids...>
   Add one or more users to a chat.

grm member ban [--until <ts|duration>] [--revoke] <chat_id> <user_id>
   Ban a member permanently or until a timestamp/duration.

grm member unban <chat_id> <user_id>
   Lift a ban on a member.

grm member kick <chat_id> <user_id>
   Remove a member without permanent ban.

grm member promote [rights...] <chat_id> <user_id>
   Grant or update granular administrator rights (e.g. ``--all``, ``--manage-chat``, ``--pin-messages``, ``--manage-tags``,
   ``--anonymous``).

grm member restrict [permissions...] [--until <ts|duration>] <chat_id> <user_id>
   Restrict member permissions (e.g. ``--no-send-messages``, ``--no-send-photos``, ``--until 24h``). Positive flags define an
   allowlist; negative-only ``--no-*`` flags merge onto existing member/chat permissions during live execution.

grm member tag [--clear] <chat_id> <user_id> [<tag>]
   Assign or clear a member custom tag.

grm member transfer-owner [--password-file <path>|--password-stdin] <chat_id> <user_id>
   Transfer chat ownership using 2FA cloud password.

grm member audit-log [-q|--query <text>] [-f|--filter <types>] [-u|--user <id>] [--from-event <id>] [-n|--limit <N>] <chat_id>
   Query chat administrative audit log.

Invite Links & Join Requests
----------------------------

grm invite ls [--revoked] [--creator <user_id>] [-n|--limit <N>] <chat_id>
   List active or revoked invite links.

grm invite create [--name <label>] [--expire <ts|duration>] [--limit <N>] [--request] <chat_id>
   Create a new chat invite link.

grm invite edit [--name <label>] [--expire <ts|duration>] [--limit <N>] [--request|--no-request] <chat_id> <invite_link>
   Modify an existing invite link.

grm invite revoke <chat_id> <invite_link>
   Revoke an invite link.

grm invite check <invite_link>
   Inspect invite link metadata without joining.

grm invite join <invite_link>
   Join a chat or submit a join request via invite link.

grm invite requests [-l|--link <invite_link>] [-q|--query <text>] [-n|--limit <N>] <chat_id>
   List pending join requests.

grm invite approve [--all] [-l|--link <invite_link>] <chat_id> [<user_id>]
   Approve a single or all pending join requests.

grm invite deny [--all] [-l|--link <invite_link>] <chat_id> [<user_id>]
   Deny a single or all pending join requests.

User, Contacts, Blocklist & Saved Tags
--------------------------------------

grm user contacts
   List address-book contacts.

grm user add-contact [--phone <number>] --first-name <name> [--last-name <name>] [--note <text>] [--share-phone] [<user_id>]
   Add or update a contact (``--phone`` is optional when ``<user_id>`` is supplied).

grm user rm-contact <user_ids...>
   Remove contacts by user ID.

grm user import-contacts [-f|--file <json|csv>] [--format json|csv]
   Batch-import contacts from JSON/CSV file or stdin.

grm user info <user_id|@username|me>
   Inspect user profile and full info.

grm user photos [-o|--offset <N>] [-n|--limit <N>] <user_id|@username|me>
   List user profile photos.

grm user set-photo [options...] [<target>] [<file>]
   Set or clear profile photo for yourself (``setProfilePhoto``/``deleteProfilePhoto``), a contact's private chat
   (``setUserPersonalProfilePhoto``), a user suggestion (``--suggest``), or an owned bot (``--bot``). Options:
   ``--user <target>``, ``--bot <target>``, ``--public``, ``--suggest``, ``--animation``, ``--static``,
   ``--timestamp <sec>``, ``--previous <id>``, ``--custom-emoji-id <id>``, ``--sticker <set:id>``, ``--bg-color <hex>``,
   ``--clear``/``--delete``.

grm user rm-photo [--current|--public] [--user <target>] [--bot <target>] [me|self|<photo_id...>]
   Delete own profile photo(s) by ID, ``--current``, or ``--public``, or clear a contact/bot profile photo.

grm user block [--stories] <sender_id>
   Block a user or chat.

grm user unblock <sender_id>
   Unblock a user or chat.

grm user blocked [--stories] [-o|--offset <N>] [-n|--limit <N>]
   List blocked users and chats.

grm user saved-tags [-t|--topic <saved_topic_id>]
   List Saved Messages reaction tags.

grm user saved-tag-label [--custom-emoji-id <id>] [--clear] [<emoji>] [<label>]
   Set or clear a Saved Messages tag label.

grm user saved-search [-t|--topic <saved_topic_id>] [--tag <emoji>] [--custom-emoji-id <id>] [-q|--query <text>] [--from-message <id>] [-o|--offset <N>] [-n|--limit <N>]
   Search Saved Messages.

Active Sessions
---------------

grm session ls
   List active Telegram sessions.

grm session terminate <session_id>
   Terminate a specific active session.

grm session terminate-others
   Terminate all other active sessions except current.

Telegram Communities
--------------------

grm community ls
   List joined Telegram Communities via ``getJoinedCommunities`` with ID, title, member status, chat count, chat IDs, and
   pending request count.

grm community info <community_id>
   Display detailed Telegram Community metadata, photo presence, member chats, and administrator, banned, and request counts.

grm community create [--chat <chat_id>] [--hidden] "<name>" [<chat_id>]
   Create a new Telegram Community via ``createCommunity``, optionally attaching an initial chat and marking it hidden.

grm community set-name <community_id> "<name>"
   Rename an existing Telegram Community via ``setCommunityName``.

grm community set-photo [options...] <community_id> [<file>]
   Set or clear a Telegram Community logo photo via ``setCommunityPhoto``. Options: ``--animation``, ``--static``,
   ``--timestamp <sec>``, ``--custom-emoji-id <id>``, ``--sticker <set:id>``, ``--bg-color <hex>``, ``--clear``/``--delete``.

grm community chats [--suitable] [--member <user_id|chat_id>] [<community_id>]
   List chats belonging to a community, eligible chats via ``--suitable``, or owned/joined chats for a member via ``--member``.

grm community add-chat [--hidden] <community_id> <chat_id>
   Add a channel or supergroup to a Telegram Community via ``addCommunityChat``.

grm community rm-chat <community_id> <chat_id>
   Remove a chat from a Telegram Community via ``removeCommunityChat``.

grm community requests [--offset <token>] [-n|--limit <N>] <community_id>
   List pending community add-chat requests via ``getCommunityAddChatRequests``.

grm community approve [--all] <community_id> [<chat_id>]
   Approve a single pending add-chat request or all pending requests with ``--all``.

grm community deny [--all] <community_id> [<chat_id>]
   Deny a single pending add-chat request or all pending requests with ``--all``.

grm community delete <community_id>
   Permanently delete a Telegram Community via ``deleteCommunity``.

Shell Autocompletion
--------------------

grm completion bash
   Generate dynamic, context-aware shell autocompletion rules for Bash.

grm completion zsh
   Generate native completion function script for Zsh.

grm completion fish
   Generate completion definitions for Fish shell.

Examples
========

#. List active chats in table format:

   .. code-block:: bash

      grm chat ls

#. Create a new forum topic with custom emoji icon in supergroup:

   .. code-block:: bash

      grm topic create -e 5368560552786271734 -1003750297693 "DevOps Operations"

#. Send document attachment to topic:

   .. code-block:: bash

      grm msg send -t 2 -a /var/log/syslog -C "System logs" -1003750297693

#. Bulk download all photos from topic:

   .. code-block:: bash

      grm file get -A -o ~/Downloads -t 2 --type photo -1003750297693

#. Publish a Telegram Story with clickable URL and pin to profile page:

   .. code-block:: bash

      grm story post --photo assets/logo.png --caption "grm ya soporta historias 🚀 https://gitlab.com/renich/grm" --pinned --period 24h

#. Edit an existing story's caption and media:

   .. code-block:: bash

      grm story edit --story-id 32 --caption "Updated caption with link: https://gitlab.com/renich/grm"

#. List active, profile, and archived stories:

   .. code-block:: bash

      grm story ls --all

#. Search and set a 3D animated emoji status badge for 8 hours:

   .. code-block:: bash

      # Search for laptop emojis across installed packs
      grm status ls 💻

      # Set 3D Animated Laptop badge for 8 hours
      grm status set --emoji 5431376038628171216 --duration 8h

#. Forward messages or media albums to another chat or forum topic:

   .. code-block:: bash

      # Forward message 42 from source chat to target chat
      grm msg forward --from -100123456789 -100987654321 42

      # Forward as a copy without original forward header into forum topic 5
      grm msg forward -c -t 5 -100123456789 -100987654321 42 43 44

Project Roadmap & Status
========================

The following features and specifications have been implemented and verified:

- [x] **Single-Source Command Registry**: Unified ``CommandRegistry`` powering ``--help`` and ``grm completion``.
- [x] **Introspective Shell Completion**: Native ``grm completion <bash|zsh|fish>`` engine with dynamic loader wrapper script.
- [x] **Multi-Profile & Config Management**: ``--profile``, ``GRM_PROFILE``, ``grm config``, ``grm auth``, and ``grm doctor``.
- [x] **GNU Standard Makefile**: Default ``PREFIX ?= /usr/local`` with ``PREFIX_USER ?= $(HOME)/.local`` for non-root ``make install-local`` and ``make install-user``.
- [x] **File Upload & Download Engine**: ``grm file upload`` (8 media kinds, albums, spoilers, TTL) and ``grm file get [-a|-A|--all] <chat_id> [<message_ids...>]``.
- [x] **Message Lifecycle & Automation**: ``react``, ``reactions``, ``scheduled``, ``read``, ``draft``, ``link``, ``--stdin``, ``--batch``, ``--dry-run``, and ``--fields``.
- [x] **Chat Folder Management**: Full CRUD plus ``info`` and ``invite`` via ``grm folder``.
- [x] **Universal Cross-Domain Search**: Bounded-pool parallel search and progressive streaming via ``grm search [chats|supergroups|channels|msgs|users|files]``.
- [x] **Story & Emoji Status Management**: Full lifecycle support via ``grm story`` and ``grm status`` (including ``current``).
- [x] **Profile Daemon & Live Watch**: Persistent per-profile AF_UNIX NDJSON daemon (``grm daemon``), auto-routing (``--daemon``/``--no-daemon``), and injection-safe ``grm watch`` (aliased as ``grm msg tail``).
- [x] **Administration Suites**: Member moderation (``grm member``), invite links and join requests (``grm invite``), contacts/blocklist/saved tags (``grm user``), and active sessions (``grm session``).
- [x] **Telegram Communities & Chat Extensions**: Full ``grm community`` suite, supergroup/channel ``grm chat set-username``, active avatar downloading via ``grm chat get-photo``, and enriched ``grm chat info`` metadata on TDLib ``1.8.71``.

Exit Status
===========

0
   Success (``Ok``).

1
   General runtime failure (``Error``).

2
   Invalid CLI arguments or usage syntax error (``Usage``).

3
   Authentication or session credential error (``Auth``).

4
   TDLib API error (``TdError``).

5
   Operation or network timeout (``Timeout``).

6
   Partial success in batch send or bulk file download (``PartialBatch``).

Environment Variables
=====================

GRM_FORMAT
   Set default output format: ``human``, ``markdown``, ``json``, ``jsonl`` (or ``ndjson``), ``plain``, or ``csv``.

GRM_COLOR
   Set default ANSI color mode: ``auto``, ``always``, or ``never``.

GRM_PROFILE
   Default isolated session profile name (overridden by ``--profile``).

GRM_SENDER_NAME_FORMAT
   Default sender name format: ``username`` or ``fullname`` (legacy alias: ``GRM_NAME_FORMAT``).

GRM_API_ID, GRM_API_HASH
   Override Telegram API credentials (fallback aliases: ``TELEGRAM_API_ID``, ``TELEGRAM_API_HASH``).

NO_COLOR
   Disables ANSI color output when present and non-empty.

Git Pre-Push Hook Setup
=======================

To register the repository pre-push quality automation hook (runs ``crstlint``, ``make doc-check``, ``make format``, ``make check``, and ``make lint`` prior to pushing to remote repositories):

.. code-block:: bash

   make install-hooks

Installation & Setup
====================

User/Build Dependencies
-----------------------

**grm** requires the following build toolchain and C++ libraries:

* **tdlib-devel** (>= 1.8.20): Telegram C++ JSON interface library (``libtdjson``)
* **json-c-devel** (>= 0.15): JSON parser and serialization engine
* **cmake** (>= 3.25): Build system generator
* **ninja-build** (>= 1.10): Fast build execution engine
* **gcc-c++**/**clang**: C++23 compiler suite
* **python3-docutils**: reStructuredText man page compiler (``rst2man``)

Developer Toolchain Dependencies
--------------------------------

Contributors running static analysis or documentation validation also require:

* **clang-tools-extra** (>= 16.0): ``clang-tidy`` static analyzer and ``clang-format``
* **rstcheck** (>= 6.0): reStructuredText syntax validator

Local User Installation
-----------------------

Per **FHS 3.0** and the **XDG Base Directory Specification**, install **grm** into your user profile without root privileges (defaults to ``PREFIX_USER ?= ~/.local``):

.. code-block:: bash

   # Installs binary to ~/.local/bin/grm, man page to ~/.local/share/man/man1/grm.1, and completion wrapper
   make install-local

   # Ensure ~/.local/bin is present in your PATH:
   export PATH="$HOME/.local/bin:$PATH"

System Installation
-------------------

Per **GNU Coding Standards Section 7.2.5**, system installation defaults to ``PREFIX ?= /usr/local``:

.. code-block:: bash

   make release && sudo make install

Files & Configuration
=====================

~/.config/grm/config.json
   User configuration file containing API credentials (``api_id``, ``api_hash``) and output format defaults.

~/.local/share/grm/profiles/<profile>/
   Persistent per-profile TDLib database directory containing encrypted session state, authorization keys, and cache.

~/.local/bin/grm
   User executable installation path per FHS 3.0.

~/.local/share/man/man1/grm.1
   User manual page installation path.

~/.local/share/bash-completion/completions/grm
   User Bash tab autocompletion script.

~/.local/share/zsh/site-functions/_grm
   User Zsh tab autocompletion script.

~/.local/share/fish/vendor_completions.d/grm.fish
   User Fish tab autocompletion script.

See Also
========

**rst2man**\(1), **sphinx-build**\(1), **tdlib**\(7)
