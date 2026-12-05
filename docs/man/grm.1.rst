===
grm
===

----------------------------
Group & Telegram Manager CLI
----------------------------

:Author: Rénich Bon Ćirić <renich@evalinux.com>
:Date: 2026-11-13
:Manual section: 1
:Manual group: User Commands

SYNOPSIS
========

**grm** [*GLOBAL_OPTIONS*] *COMMAND* [*SUBCOMMAND*] [*OPTIONS*] [*ARGS*]

DESCRIPTION
===========

**grm** is a high-performance command-line interface for managing Telegram chats, supergroups, channels, forum topics,
messages, stories, statuses, folders, and media files. Built with modern C++23 and TDLib 1.8.70, **grm** provides fast
asynchronous operation with POSIX/GNU flag parsing, isolated profiles, dry-run previews, and structured output formatting
(human tables, Markdown, JSON, JSONL/NDJSON, plain, CSV).

GLOBAL OPTIONS
==============

-h, --help
   Display command or subcommand help message and exit.

-H, --help=all
   Display comprehensive help across all commands and exit.

-V, --version
   Output version and build information.

-v, --verbose
   Enable verbose TDLib logging.

-d, --debug
   Enable low-level debug tracing and JSON payload dumps.

-q, --quiet
   Suppress non-error messages.

-c, --config *FILE*
   Specify custom path to configuration file (default: ``~/.config/grm/config.json``).

--profile *NAME*
   Select isolated session profile name (overrides ``GRM_PROFILE`` and config default).

--dry-run
   Validate arguments and preview planned mutations without sending modifying TDLib requests.

--daemon
   Auto-start and route command through the persistent per-profile daemon over AF_UNIX IPC.

--no-daemon
   Bypass daemon IPC routing and execute the command directly in-process.

-T, --test-dc
   Connect to Telegram Test Data Center (DC) environment.

-F, --format *FMT*
   Set output format: ``human``, ``markdown``, ``json``, ``jsonl`` (or ``ndjson``), ``plain``, or ``csv`` (default: ``auto``).

-p, -P, --pretty
   Pretty-print JSON output (only applies to ``-F json``).

--fields *CSV*
   Select comma-separated fields for structured output projection.

-N, --name-format *FMT*
   Set sender name display format: ``username`` (default, e.g. ``@username``) or ``fullname`` (e.g. ``First Last``).

-u, --username
   Shortcut to set sender name format to ``username``.

--full-name
   Shortcut to set sender name format to ``fullname``.

--color *MODE*
   Control ANSI color output: ``auto``, ``always``, or ``never`` (or ``--no-color``).

COMMANDS
========

auth
----

grm auth whoami
   Display currently authenticated Telegram account details.

grm auth login [-p *PHONE*] [-k *CODE*] [-q] [--password-file *PATH*] [--password-stdin]
   Authenticate Telegram session (alias for ``grm login``).

grm auth logout
   Log out from Telegram and clear local session state (alias for ``grm logout``).

login
-----

grm login [-p *PHONE*] [-k *CODE*] [-q] [--password-file *PATH*] [--password-stdin]
   Authenticate Telegram session via terminal phone verification or browser QR code.

   -p, --phone *PHONE*
      Pre-fill international phone number (e.g. ``+523330000000``).

   -k, --code *CODE*
      Pre-fill authentication code for non-interactive logins.

   -q, --qr
      Authenticate via QR code by generating an HTML QR page and opening it via ``xdg-open``.

   --password-file *PATH*
      Read 2FA cloud password from file.

   --password-stdin
      Read 2FA cloud password from stdin.

logout
------

grm logout
   Log out from Telegram, terminate the active TDLib session, and clear local session state.

config
------

grm config init [--api-id *ID*] [--api-hash *HASH*] [--profile *NAME*] [--format *FMT*] [--color *MODE*] [--sender-name-format *FMT*] [--force]
   Initialize a new ``config.json`` with ``0600`` permissions.

grm config path
   Print resolved configuration file path and active profile paths.

grm config get [*KEY*]
   Display active configuration or retrieve a single setting (supports ``daemon_auto_start``).

grm config set *KEY* *VALUE*
   Update a configuration key in ``config.json`` (including ``daemon_auto_start``).

doctor
------

grm doctor
   Run local environment, config, profile, credentials, and TDLib library diagnostics.

daemon
------

grm daemon run
   Run the persistent per-profile TDLib AF_UNIX daemon in the foreground.

grm daemon start
   Start a detached background daemon for the active profile and await readiness.

grm daemon stop
   Gracefully stop the running profile daemon and remove its socket.

grm daemon status
   Display daemon reachability, PID, UID, socket path, ping latency, active watches, and uptime.

grm daemon systemd [--exec-path *PATH*]
   Print a ``systemd`` user unit template (``Type=simple``) for the active profile.

watch
-----

grm watch [-c *CHAT_ID*] [-t *TYPES*] [--exec *CMD*] [-n *N*] [--timeout *SEC*] [*CHAT_ID*]
   Stream live normalized TDLib events (``message``, ``edit``, ``delete``, ``reaction``, ``story``, ``chat``).

   -c, --chat *CHAT_ID*
      Filter events to a single chat ID.

   -t, --type *TYPES*
      Comma-separated event types: ``message``, ``edit``, ``delete``, ``reaction``, ``story``, ``chat``, or ``all``.

   --exec *CMD*
      Spawn subprocess directly without ``/bin/sh``, piping event JSON on stdin and setting ``GRM_*`` environment variables.

   -n, --limit *N*
      Stop after emitting *N* events.

   --timeout *SEC*
      Stop after *SEC* seconds.

chat
----

grm chat ls [-n *N*] [-S *SINCE*] [-U *UNTIL*] [-f *PATTERN*] [--sender *PATTERN*] [-F *ID*] [--archived] [--unread] [--sort asc|desc] [-r]
   List active conversations, groups, channels, and private chats.

   -n, --limit *N*
      Maximum number of chats to display (default: 100).

   -S, --since *SINCE*
      Filter chats active since natural duration (e.g. ``"1 day ago"``, ``"2h"``), ISO date, or timestamp.

   -U, --until *UNTIL*
      Filter chats active at or before timestamp or duration.

   -f, --filter, --sender *PATTERN*
      Filter chats by title or ID pattern (case-insensitive substring or regex). Can be passed multiple times.

   -F, --folder *ID*
      Filter chats by folder ID (cannot combine with ``--archived``).

   --archived
      List chats from the Archive chat list.

   --unread
      Only show chats with unread messages.

   --sort *ORDER*
      Sort order: ``asc`` or ``desc``.

   -r, --reverse
      Reverse chat display order.

grm chat create <group|channel> [--private|--public *USERNAME*] [--forum] [-d "*DESC*"] "*TITLE*"
   Create a new basic group, supergroup, or broadcast channel.

   --private
      Create as a private group or channel.

   --public *USERNAME*
      Create as a public supergroup or channel with username.

   --forum
      Enable forum topics on created supergroup.

   -d, --description *TEXT*
      Initial group or channel description.

grm chat info *CHAT_ID*
   Display detailed chat or supergroup metadata, including active ``username`` and ``usernames``, ``has_photo``, ``photo_id``,
   ``photo_file_id``, and non-zero ``community_id``.

grm chat set-title *CHAT_ID* "*TITLE*"
   Update group or channel title.

grm chat set-desc *CHAT_ID* "*DESCRIPTION*"
   Update the description of a supergroup or channel.

grm chat set-username [--clear] *CHAT_ID* [*USERNAME*]
   Assign, change, or clear the public ``@username`` of an existing supergroup or broadcast channel; supports ``--dry-run``
   and ``-F json``.

grm chat set-photo [*OPTIONS...*] *CHAT_ID|@USERNAME* [*FILE*]
   Set or clear photo for a group, supergroup, channel, or private chat. Options: ``--animation``, ``--static``,
   ``--timestamp <sec>``, ``--previous <id>``, ``--custom-emoji-id <id>``, ``--sticker <set:id>``, ``--bg-color <hex>``,
   ``--suggest``, ``--clear``/``--delete``.

grm chat get-photo [-o|--output *PATH*] [--small|--big] *CHAT_ID|@USERNAME*
   Download the active avatar photo of a basic group, supergroup, channel, or private chat via ``downloadFile``.

grm chat rm-photo *CHAT_ID|@USERNAME*
   Remove chat photo or clear private-chat personal photo override.

grm chat pin *CHAT_ID*
   Pin a chat or group to the top of the chat list.

grm chat unpin *CHAT_ID*
   Unpin a chat or group from the chat list.

grm chat delete [--revoke] *CHAT_ID*
   Delete chat history or leave group/channel.

   --revoke
      Delete chat history for all participants.

grm chat leave *CHAT_ID*
   Leave a group, supergroup, or channel.

grm chat archive *CHAT_ID*
   Move chat to Archive chat list.

grm chat unarchive *CHAT_ID*
   Restore chat from Archive to Main chat list.

grm chat mute [--for|--duration *DURATION*] *CHAT_ID*
   Mute chat notifications (e.g. ``1h``, ``8h``, ``7d``; default forever).

grm chat unmute *CHAT_ID*
   Unmute chat notifications.

grm chat unread [--clear|--read|--unread] *CHAT_ID*
   Toggle or explicitly set marked-as-unread status on chat.

Message Lifecycle
-----------------

grm msg ls [-t *TOPIC*] [-n *N*] [-S *SINCE*] [-U *UNTIL*] [-f *PAT*] [--sender *PAT*] [--has-media] [--unread] [--sort asc|desc] [-r] *CHAT_ID*
   List messages from a chat or forum topic in chronological order (oldest first at top, newest at bottom).

   -n, --limit *N*
      Maximum number of messages to display (default: 20).

   -t, --topic *TOPIC_ID*
      Filter messages by forum topic ID.

   -S, --since *SINCE*
      Filter messages since natural duration (e.g. ``"1 day ago"``, ``"2h"``, ``"yesterday"``), ISO date, or timestamp.

   -U, --until *UNTIL*
      Filter messages at or before natural duration, ISO date, or timestamp.

   -f, --filter, --sender *PATTERN*
      Filter messages by sender username, display name, or pattern (case-insensitive substring or regex). Repeatable.

   --has-media
      Only show messages with attachments or media.

   --unread
      Only show unread messages.

   --sort *ORDER*
      Sort order: ``asc`` or ``desc``.

   -r, --reverse
      Display messages in reverse-chronological order (newest first at top).

grm msg pin [--silent] [--only-for-self] *CHAT_ID* *MESSAGE_ID*
   Pin a specific message in a chat or supergroup.

   --silent
      Pin without sending notification.

   --only-for-self, --self
      Pin message only for current user in private chats.

grm msg unpin [-a] *CHAT_ID* [*MESSAGE_IDS...*]
   Unpin specific message(s) or all pinned messages in a chat or supergroup.

   -a, --all
      Unpin all pinned messages in the chat.

grm msg export [-f csv|json|jsonl|ndjson|markdown|html|txt] [-o *FILE*] [-t *TOPIC_ID*] [-n *LIMIT*] [-S *SINCE*] [-U *UNTIL*] [-F *PATTERN*] [--sender *PATTERN*] [--with-media *DIR*] [-r] *CHAT_ID*
   Export chat history to CSV, JSON, JSONL/NDJSON, Markdown, standalone HTML, or plain text.

   -f, --format *FMT*
      Export format: ``csv``, ``json``, ``jsonl``, ``ndjson``, ``markdown``, ``html``, or ``txt``.

   -o, --output *FILE*
      Output target file path.

   -t, --topic *TOPIC_ID*
      Target specific forum topic ID.

   -n, --limit *N*
      Maximum number of messages to export.

   -S, --since *SINCE*, -U, --until *UNTIL*
      Filter exported messages by start/end timestamp or duration.

   -F, --filter *PATTERN*, --sender *PATTERN*
      Filter exported messages by content/sender regex pattern.

   --with-media *DIR*
      Download referenced media attachments into *DIR* and record relative paths.

   -r, --reverse
      Export messages in reverse chronological order.

grm msg tail [-c *CHAT_ID*] [-t *TYPES*] [--exec *CMD*] [-n *N*] [--timeout *SEC*] [*CHAT_ID*]
   Stream live message and chat updates (alias for ``grm watch``).

grm msg search [-t *TOPIC*] [-q "*QUERY*"] [-S *SINCE*] [-f *PAT*] [--sender *PAT*] [-n *N*] *CHAT_ID*
   Search message history using query pattern or regex filter.

   -q, --query "*QUERY*"
      Search query substring or regex pattern.

   -n, --limit *N*
      Maximum matching messages to return.

   -t, --topic *TOPIC_ID*
      Target specific forum topic ID.

   -S, --since *SINCE*
      Filter messages from date or duration.

   -f, --filter, --sender *PATTERN*
      Filter matched messages by sender name, ID, or pattern.

grm msg send [-a|-A *FILE*] [-m] [-T *KIND*] [-C "*CAP*"] [--parse-mode *MODE*] [--stdin] [--batch] [-t *TOPIC*] [-r *MSG*] *CHAT_ID* ["*MSG*"]
   Send text, file attachment(s), or media album. Supports ``--silent``, ``--protect``, ``--spoiler``, ``--ttl <sec>``,
   ``--once``, ``--caption-above``, and ``--schedule <time>``.

   -a, -A, --attach, --attachment *FILE*
      Path to local file attachment (repeatable; multiple files group as album when compatible).

   -m, --media
      Send attachment as inline visual media.

   -T, --type, --media-type *KIND*
      Media kind: ``auto``, ``photo``, ``video``, ``audio``, ``voice``, ``video_note``, ``animation``, ``sticker``, ``document``.

   -C, --caption "*CAPTION*"
      Caption text for file attachment.

   --parse-mode *MODE*
      Text parser mode: ``markdown`` (default, via TDLib ``parseMarkdown``), ``markdownv2``, ``html``, or ``plain``.
      TDLib ``parseMarkdown`` does not support nested inline `` `code` `` inside ``**bold**``; prefer ``--parse-mode html`` with ``<b><code>...</code></b>`` when combining bold and code formatting.

   --stdin
      Read message body from stdin (also triggered by trailing ``-``).

   --batch
      Read NDJSON batch send items from stdin (returns exit code ``6`` on partial failure).

   --silent, --protect
      Send silently without sound, or protect from forwarding and saving.

   --spoiler, --ttl *SEC*, --once, --caption-above
      Media presentation and self-destruct controls.

   --schedule *TIME*
      Schedule send time (ISO timestamp, duration, or ``when-online``).

   -t, --topic *TOPIC_ID*
      Target specific forum topic ID.

   -r, --reply-to *MSG_ID*
      Reply to a specific message ID.

grm msg info *CHAT_ID* *MESSAGE_ID*
   Display detailed metadata and payload for a message.

grm msg edit [-C "*CAP*"] [--media *FILE*] [-T *KIND*] [--parse-mode *MODE*] [--schedule *TIME*] *CHAT_ID* *MSG_ID* ["*TEXT*"]
   Edit text, caption, replacement media (with ``--spoiler``, ``--ttl``, ``--once``, ``--caption-above``), or scheduled time.
   Supports ``--stdin`` or trailing ``-``, and ``--schedule now`` to dispatch scheduled messages immediately.

grm msg delete [-e] *CHAT_ID* *MESSAGE_IDS...*
   Delete one or more messages by ID.

   -e, --for-everyone
      Delete messages for all chat participants.

grm msg forward [-f *SRC*] [--to *DST*] [-t *TOPIC*] [-c] [--remove-caption] [--silent] [--schedule *TIME*] [*SRC*] *DST* *MSG_IDS...*
   Forward one or more messages to another chat or forum topic.

   -f, --from *CHAT_ID*
      Source chat ID (optional when specified as first positional argument).

   --to *CHAT_ID*
      Target chat ID (optional when specified as second positional argument).

   -t, --topic *TOPIC_ID*
      Target forum topic ID in destination chat.

   -c, --copy
      Send messages as a fresh copy without original forward header attribution.

   --remove-caption
      Remove media captions from copied messages.

   --silent, --schedule *TIME*
      Forward silently, or schedule forward time (ISO, duration, or ``when-online``).

grm msg react [--remove] [--big] [--custom-emoji *ID*] *CHAT_ID* *MESSAGE_ID* [*EMOJI*]
   Add or remove an emoji or custom emoji reaction on a message.

grm msg reactions [-n *N*] [--emoji *EMOJI*] [--offset *TOKEN*] *CHAT_ID* *MESSAGE_ID*
   List added reactions on a message.

grm msg scheduled *CHAT_ID*
   List scheduled messages in a chat.

grm msg read *CHAT_ID* *MESSAGE_IDS...*
   Mark specific messages in chat as read.

grm msg draft [-t *TOPIC*] [-r *MSG_ID*] [--parse-mode *MODE*] [--stdin] [--clear] *CHAT_ID* ["*TEXT*"]
   Set or clear a synchronized chat or topic message draft.

grm msg link [--thread] [-t *TOPIC_ID*] [--album] *CHAT_ID* *MESSAGE_ID*
   Generate an HTTPS permalink for a message.

Supergroup Topic Management
---------------------------

grm topic ls [-n *N*] [-S *SINCE*] [-U *UNTIL*] [-f *PATTERN*] [--unread] [--sort asc|desc] [-r] *SUPERGROUP_ID*
   List forum topics in a supergroup.

grm topic create [-e|--icon *CUSTOM_EMOJI_ID*] [--icon-color *COLOR*] *SUPERGROUP_ID* "*TOPIC_NAME*"
   Create a new forum topic in a supergroup with optional custom emoji icon and RGB ``--icon-color`` (e.g. ``0x6FB9F0``).

grm topic info *SUPERGROUP_ID* *TOPIC_ID*
   View detailed metadata for a forum topic.

grm topic edit [-e|--icon *CUSTOM_EMOJI_ID*] [--name "*NAME*"] *SUPERGROUP_ID* *TOPIC_ID* ["*NEW_NAME*"]
   Rename an existing forum topic or change its custom emoji icon.

grm topic close *SUPERGROUP_ID* *TOPIC_ID*
   Close a forum topic.

grm topic reopen *SUPERGROUP_ID* *TOPIC_ID*
   Reopen a closed forum topic.

grm topic pin *SUPERGROUP_ID* *TOPIC_ID*
   Pin a forum topic.

grm topic unpin *SUPERGROUP_ID* *TOPIC_ID*
   Unpin a forum topic.

grm topic delete *SUPERGROUP_ID* *TOPIC_ID*
   Delete a forum topic and its message history.

grm topic link *SUPERGROUP_ID* *TOPIC_ID*
   Generate an HTTPS permalink for a forum topic.

file
----

grm file get [-a|-A] [-o *OUTPUT*] [-t *TOPIC*] [-n *N*] [--type *TYPE*] *CHAT_ID* [*MESSAGE_IDS...*]
   Download attachment files by message ID, or bulk download when ``-a``, ``-A``, or ``--all`` is specified (returns exit code
   ``6`` on partial batch failure).

   --type *TYPE*
      Filter media type: ``photo``, ``image``, ``video``, ``doc``, ``document``, ``audio``, ``voice``, ``animation``, ``gif``,
      ``sticker``, ``video_note``, or ``all``.

grm file info *FILE_ID* | *CHAT_ID* *MESSAGE_ID*
   Inspect TDLib file metadata and local/remote download state by TDLib ``file_id`` or message coordinates.

grm file upload [-m] [-T *KIND*] [-C "*CAP*"] [-t *TOPIC*] [-r *MSG*] [--parse-mode *MODE*] *CHAT_ID* *FILE...*
   Upload up to 10 file(s) or a media album to a chat or topic. Supports ``--spoiler``, ``--ttl <sec>``, ``--once``,
   ``--caption-above``, ``--silent``, and ``--protect``.

story
-----

grm story post [-f *PATH* | -p *PATH* | -v *PATH*] [-c *CAPTION*] [--parse-mode *MODE*] [--privacy *SCOPE*] [--period *TIME*] [--pinned] [--protect] [-l *URL*] [-r *EMOJI*] [-C *CHAT_ID*]
   Publish a photo or video story.

   -f, --file *PATH*
      Path to media file to publish as story (auto-detects photo or video by extension).

   -p, --photo *PATH*
      Path to image file to publish as story.

   -v, --video *PATH*
      Path to video file to publish as story.

   -c, --caption "*CAPTION*"
      Caption text for the story.

   --parse-mode *MODE*
      Caption parser mode: ``markdown`` (default), ``markdownv2``, ``html``, or ``plain``.

   --privacy *SETTING*
      Story privacy scope (``everyone``, ``contacts``, ``close_friends``; default: ``everyone``).

   --period *TIME*
      Active story duration (``6h``, ``12h``, ``24h``, ``48h``; default: ``24h``).

   --pinned
      Post story to profile/chat page after expiration.

   --protect
      Prevent story forwarding and saving.

   -l, --link *URL*
      Clickable link sticker overlay URL.

   -r, --reaction *EMOJI*
      Interactive suggested reaction sticker button.

   -C, --chat *CHAT_ID*
      Target chat or channel ID (default: personal account).

grm story ls [-C *CHAT_ID*] [-n *LIMIT*] [-p] [-a] [-A]
   List active, pinned profile, and archived stories.

   -C, --chat *CHAT_ID*
      Target chat or channel ID.

   -n, --limit *LIMIT*
      Maximum stories to display (default: 20).

   -p, --pinned, --posts
      List stories posted to profile/chat page (profile posts).

   -a, --archived
      List archived stories.

   -A, --all
      List active, pinned profile, and archived stories combined.

grm story edit -s *STORY_ID* [-p *PHOTO*] [-v *VIDEO*] [-c *CAPTION*] [--parse-mode *MODE*] [-l *URL*] [-r *EMOJI*] [-C *CHAT_ID*]
   Edit media content, caption, or interactive stickers of an existing story.

   -s, --story-id *ID*
      Story identifier to edit.

   -p, --photo *PATH*
      New photo image file.

   -v, --video *PATH*
      New video file.

   -c, --caption *TEXT*
      New story caption.

   --parse-mode *MODE*
      Caption parser mode: ``markdown`` (default), ``markdownv2``, ``html``, or ``plain``.

   -l, --link *URL*
      Clickable link sticker overlay URL (requires ``-p``/``-v`` media replacement).

   -r, --reaction *EMOJI*
      Interactive suggested reaction sticker button (requires ``-p``/``-v`` media replacement).

   -C, --chat *CHAT_ID*
      Target chat or channel ID.

grm story info -s *STORY_ID* [-C *CHAT_ID*]
   Show detailed story metadata, capabilities, views count, forwards, and interactive stickers.

   -s, --story-id *ID*
      Story identifier to inspect.

   -C, --chat *CHAT_ID*
      Target chat or channel ID.

grm story viewers -s *STORY_ID* [-n *LIMIT*] [-q *QUERY*]
   List viewers and reactions for a published story.

   -s, --story-id *ID*
      Story identifier.

   -n, --limit *LIMIT*
      Maximum viewers to return (default: 50).

   -q, --query *TEXT*
      Filter viewers by name or username.

grm story pin -s *STORY_ID* [-C *CHAT_ID*]
   Pin story to chat page/profile under permanent Posts.

   -s, --story-id *ID*
      Story identifier to pin.

   -C, --chat *CHAT_ID*
      Target chat or channel ID.

grm story unpin -s *STORY_ID* [-C *CHAT_ID*]
   Unpin story from chat page/profile.

   -s, --story-id *ID*
      Story identifier to unpin.

   -C, --chat *CHAT_ID*
      Target chat or channel ID.

grm story react -s *STORY_ID* -e *EMOJI* [-C *CHAT_ID*]
   Set or remove reaction on a story.

   -s, --story-id *ID*
      Story identifier to react to.

   -e, --emoji *EMOJI*
      Reaction emoji to set (empty string to remove reaction).

   -C, --chat *CHAT_ID*
      Target chat or channel ID.

grm story privacy -s *STORY_ID* --privacy *SETTING*
   Update privacy visibility settings of a published story.

   -s, --story-id *ID*
      Story identifier to modify.

   --privacy *SETTING*
      Privacy scope (``everyone``, ``contacts``, ``close_friends``).

grm story stealth
   Activate story stealth mode for 25 minutes (Telegram Premium).

grm story delete -s *STORY_ID* [-C *CHAT_ID*]
   Delete a published story.

   -s, --story-id *ID*
      Story identifier to delete.

   -C, --chat *CHAT_ID*
      Target chat or channel ID.

status
------

grm status ls [-f *QUERY*] [-r] [-p] [*QUERY*]
   List and search available default, recent, and custom status emojis.

   -f, --filter *QUERY*
      Filter emojis by unicode character, description, pack name, or ID.

   -r, --recent
      Show recent custom emoji statuses.

   -p, --packs
      Show installed custom emoji packs.

grm status set -e *EMOJI_ID* [-d *DURATION*] [-C *CHAT_ID*]
   Set custom Telegram emoji status badge.

   -e, --emoji *ID*
      Custom Telegram emoji identifier.

   -d, --duration *DURATION*
      Active status duration (e.g. ``30m``, ``1h``, ``2d``, or seconds; default: indefinite).

   -C, --chat *CHAT_ID*
      Target supergroup or channel ID (for boosted chat status).

grm status clear [-C *CHAT_ID*]
   Clear custom Telegram emoji status badge.

   -C, --chat *CHAT_ID*
      Target supergroup or channel ID.

grm status current [-C *CHAT_ID*]
   Show currently active custom emoji status.

   -C, --chat *CHAT_ID*
      Target supergroup or channel ID (default: personal account).

folder
------

grm folder ls [-v]
   List all custom chat folders.

   -v, --verbose
      Display detailed folder metadata and included chat ID lists.

grm folder create "*TITLE*" [-g] [-c] [-b] [-C] [-N] [--exclude-muted] [--exclude-read] [--exclude-archived] [options]
   Create a new chat folder.

   -g, --include-groups
      Include group and supergroup chats.

   -c, --include-channels
      Include broadcast channels.

   -b, --include-bots
      Include bot conversations.

   -C, --include-contacts
      Include contact conversations.

   -N, --include-non-contacts
      Include non-contact conversations.

   --exclude-muted, --exclude-read, --exclude-archived
      Exclude muted, read, or archived chats.

   -i, --include-chats, -p, --pinned-chats, -e, --exclude-chats *CHAT_IDS*
      Specific chat IDs to include, pin, or exclude (comma-separated or repeatable).

   --icon *NAME*, --color, --color-id *<-1..6>*, --shareable, --is-shareable
      Set folder icon name, color tag ID, and shareable invite capability.

grm folder edit *FOLDER_ID* [-t "*TITLE*"] [-a|-r|-P|-U *CHAT_ID*] [options]
   Edit an existing chat folder configuration. Supports ``--icon``, ``--color``/``--color-id``,
   ``--shareable``/``--is-shareable``/``--no-shareable``, ``--add-excluded-chat``, ``--remove-excluded-chat``,
   ``-i``/``--include-chats``, ``-p``/``--pinned-chats``, ``-e``/``--exclude-chats``, and all 8 boolean filter flags
   (``=true|false`` supported).

grm folder info *FOLDER_ID*
   Display detailed metadata and chat lists for a folder.

grm folder delete *FOLDER_ID*
   Delete a chat folder by its numeric identifier.

grm folder invite [ls|create|delete] [--create|--delete *LINK*] [-N *LABEL*] [-c *CSV*] [--link *URL*] *FOLDER_ID*
   List, create, or delete shareable chat folder invite links.

search
------

grm search *QUERY* [-t *all|bot|channel*] [-n *LIMIT*] [-o *OFFSET*] [--stream] [-v]
   Execute an aggregated parallel multi-domain search across chats, users, messages, and files.

   -t, --type *KIND*
      Filter chat results by type: ``all``, ``bot``, or ``channel``.

   --stream
      Emit results progressively as NDJSON/lines as workers resolve.

   -n, --limit *LIMIT*
      Maximum search results per domain category (default: 10).

   -o, --offset *OFFSET*
      Offset starting result index (default: 0).

   -v, --verbose
      Display verbose entity metadata.

grm search chats *QUERY* [-t *all|bot|channel*] [-n *LIMIT*] [-o *OFFSET*] [--stream] [-v]
   Search public and private chats, supergroups, and broadcast channels.

grm search supergroups *QUERY* [-n *LIMIT*] [-o *OFFSET*] [--stream] [-v]
   Search supergroups specifically, including forum supergroups.

grm search channels *QUERY* [-n *LIMIT*] [-o *OFFSET*] [--stream] [-v]
   Search broadcast channels specifically.

grm search msgs *QUERY* [-c *CHAT*] [--topic *ID*] [-t *KIND*] [-S *SINCE*] [-U *UNTIL*] [--stream] [options]
   Search message history globally across all chats or scoped to a specific chat/topic.

   -c, --chat *CHAT_ID*
      Restrict message search to target chat ID.

   --topic *ID*
      Restrict search to forum topic thread (requires ``-c``/``--chat``).

   -t, --type *KIND*
      Filter message kind (e.g. ``all``, ``photo``, ``video``, ``doc``, ``audio``, ``voice``, ``animation``, ``poll``,
      ``url``, ``mention``, ``pinned``).

   -S, --since *TIME*, -U, --until *TIME*
      Filter messages by date/duration range.

   --chat-list *<main|archive>*, --chat-type *<private|group|channel|community>*
      Scope global message search to chat list or chat type (cannot combine with ``-c``).

grm search users *QUERY* [-n *LIMIT*] [-o *OFFSET*] [--stream] [-v]
   Search contacts, direct messages, and public user profiles.

grm search files *QUERY* [-t *TYPE*] [-c *CHAT*] [--topic *ID*] [-S *SINCE*] [-U *UNTIL*] [--stream] [options]
   Search file attachments and media across chats.

   -t, --type *TYPE*
      Filter attachment type: ``doc``, ``document``, ``photo``, ``image``, ``video``, ``audio``, ``voice``, ``video_note``,
      ``animation``, ``gif``, or ``all`` (default: ``doc``). Also supports ``--chat-list``, ``--chat-type``, ``--stream``,
      ``-n``, ``-o``, ``-v``.

member
------

grm member ls [-f *FILTER*] [-q *QUERY*] [-t *TOPIC*] [-o *OFFSET*] [-n *LIMIT*] *CHAT_ID*
   List or search chat members (filters: ``recent``, ``admins``, ``banned``, ``restricted``, ``bots``, ``contacts``,
   ``mention``, ``search``).

grm member info *CHAT_ID* *USER_ID*
   Inspect member status, custom tag, and administrator rights.

grm member add [-f *LIMIT*] *CHAT_ID* *USER_IDS...*
   Add one or more users to a chat (supports comma-separated user IDs).

grm member ban [--until *TS|DURATION*] [--revoke] *CHAT_ID* *USER_ID*
   Ban a member permanently or until a timestamp/duration.

grm member unban *CHAT_ID* *USER_ID*
   Lift a ban on a chat member.

grm member kick *CHAT_ID* *USER_ID*
   Remove a member without a permanent ban.

grm member promote [*RIGHTS...*] *CHAT_ID* *USER_ID*
   Grant or update granular TDLib 1.8.70 administrator rights (e.g. ``--all``, ``--manage-chat``, ``--pin-messages``,
   ``--manage-tags``, ``--anonymous``).

grm member restrict [*PERMISSIONS...*] [--until *TS|DURATION*] *CHAT_ID* *USER_ID*
   Restrict member permissions (e.g. ``--no-send-messages``, ``--no-send-photos``, ``--until 24h``). Positive flags set an
   explicit allowlist; negative-only ``--no-*`` flags merge onto existing member/chat permissions during live execution.

grm member tag [--clear] *CHAT_ID* *USER_ID* [*TAG*]
   Assign or clear a member custom tag.

grm member transfer-owner [--password-file *PATH*|--password-stdin] *CHAT_ID* *USER_ID*
   Transfer chat ownership using 2FA cloud password.

grm member audit-log [-q *QUERY*] [-f *TYPES*] [-u *USER*] [--from-event *ID*] [-n *LIMIT*] *CHAT_ID*
   Query chat administrative audit log entries.

invite
------

grm invite ls [--revoked] [--creator *USER_ID*] [-n *LIMIT*] *CHAT_ID*
   List active or revoked invite links for a chat.

grm invite create [--name *LABEL*] [--expire *TS|DURATION*] [--limit *N*] [--request] *CHAT_ID*
   Create a new chat invite link.

grm invite edit [--name *LABEL*] [--expire *TS|DURATION*] [--limit *N*] [--request|--no-request] *CHAT_ID* *LINK*
   Modify an existing invite link.

grm invite revoke *CHAT_ID* *LINK*
   Revoke an invite link.

grm invite check *LINK*
   Inspect invite link metadata without joining.

grm invite join *LINK*
   Join a chat or submit a join request via invite link.

grm invite requests [-l *LINK*] [-q *QUERY*] [-n *LIMIT*] *CHAT_ID*
   List pending join requests for a chat.

grm invite approve [--all] [-l *LINK*] *CHAT_ID* [*USER_ID*]
   Approve a single or all pending join requests.

grm invite deny [--all] [-l *LINK*] *CHAT_ID* [*USER_ID*]
   Deny a single or all pending join requests.

user
----

grm user contacts
   List address-book contacts.

grm user add-contact [--phone *PHONE*] --first-name *NAME* [--last-name *NAME*] [--note *TEXT*] [--share-phone] [*USER_ID*]
   Add or update a Telegram contact (``--phone`` is optional when *USER_ID* is given).

grm user rm-contact *USER_IDS...*
   Remove contacts by user ID.

grm user import-contacts [-f *FILE*] [--format json|csv]
   Batch-import contacts from JSON/CSV file or stdin.

grm user info *USER_ID|@USERNAME|me*
   Inspect user profile and full info.

grm user photos [-o *OFFSET*] [-n *LIMIT*] *USER_ID|@USERNAME|me*
   List user profile photos.

grm user set-photo [*OPTIONS...*] [*TARGET*] [*FILE*]
   Set or clear profile photo for self, a contact user, a suggestion (``--suggest``), or an owned bot (``--bot``). Options:
   ``--user <target>``, ``--bot <target>``, ``--public``, ``--suggest``, ``--animation``, ``--static``,
   ``--timestamp <sec>``, ``--previous <id>``, ``--custom-emoji-id <id>``, ``--sticker <set:id>``, ``--bg-color <hex>``,
   ``--clear``/``--delete``.

grm user rm-photo [--current|--public] [--user *TARGET*] [--bot *TARGET*] [me|self|*PHOTO_ID...*]
   Delete own profile photo(s) (active, ``--public``, or by ID) or clear a contact/bot photo.

grm user block [--stories] *SENDER_ID*
   Block a user or chat (optionally stories only).

grm user unblock *SENDER_ID*
   Unblock a user or chat.

grm user blocked [--stories] [-o *OFFSET*] [-n *LIMIT*]
   List blocked users and chats.

grm user saved-tags [-t *SAVED_TOPIC_ID*]
   List Saved Messages reaction tags.

grm user saved-tag-label [--custom-emoji-id *ID*] [--clear] [*EMOJI*] [*LABEL*]
   Set or clear a Saved Messages reaction tag label.

grm user saved-search [-t *SAVED_TOPIC_ID*] [--tag *EMOJI*] [--custom-emoji-id *ID*] [-q *QUERY*] [--from-message *ID*] [-o *OFFSET*] [-n *LIMIT*]
   Search Saved Messages by query or reaction tag.

session
-------

grm session ls
   List active Telegram sessions.

grm session terminate *SESSION_ID*
   Terminate a specific active session.

grm session terminate-others
   Terminate all other active sessions except the current session.

community
---------

grm community ls
   List joined Telegram Communities with ID, title, member status, chat count, chat IDs, and pending request count.

grm community info *COMMUNITY_ID*
   Display detailed Telegram Community metadata, photo presence, member chats, and administrator, banned, and request counts.

grm community create [--chat *CHAT_ID*] [--hidden] "*NAME*" [*CHAT_ID*]
   Create a new Telegram Community, optionally attaching an initial chat and hiding it from non-admins.

grm community set-name *COMMUNITY_ID* "*NAME*"
   Rename an existing Telegram Community.

grm community set-photo [*OPTIONS...*] *COMMUNITY_ID* [*FILE*]
   Set or clear a Telegram Community logo photo. Options: ``--animation``, ``--static``, ``--timestamp <sec>``,
   ``--custom-emoji-id <id>``, ``--sticker <set:id>``, ``--bg-color <hex>``, ``--clear``/``--delete``.

grm community chats [--suitable] [--member *ID*] [*COMMUNITY_ID*]
   List chats in a community, eligible chats with ``--suitable``, or owned/joined chats for a member with ``--member``.

grm community add-chat [--hidden] *COMMUNITY_ID* *CHAT_ID*
   Add a channel or supergroup to a Telegram Community.

grm community rm-chat *COMMUNITY_ID* *CHAT_ID*
   Remove a chat from a Telegram Community.

grm community requests [--offset *TOKEN*] [-n|--limit *N*] *COMMUNITY_ID*
   List pending community add-chat requests.

grm community approve [--all] *COMMUNITY_ID* [*CHAT_ID*]
   Approve one or all pending add-chat requests in a Telegram Community.

grm community deny [--all] *COMMUNITY_ID* [*CHAT_ID*]
   Deny one or all pending add-chat requests in a Telegram Community.

grm community delete *COMMUNITY_ID*
   Delete a Telegram Community.

completion
----------

grm completion bash
   Generate dynamic, context-aware autocompletion rules for Bash.

grm completion zsh
   Generate native completion function script for Zsh.

grm completion fish
   Generate completion definitions for Fish shell.

EXIT STATUS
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

ENVIRONMENT
===========

GRM_FORMAT
   Default output format: ``human``, ``markdown``, ``json``, ``jsonl`` (or ``ndjson``), ``plain``, or ``csv``.

GRM_COLOR
   Default ANSI color mode: ``auto``, ``always``, or ``never``.

GRM_PROFILE
   Default isolated session profile name (overridden by ``--profile``).

GRM_SENDER_NAME_FORMAT
   Default sender name display format: ``username`` or ``fullname`` (legacy alias: ``GRM_NAME_FORMAT``).

GRM_API_ID, GRM_API_HASH
   Override Telegram API credentials (fallback aliases: ``TELEGRAM_API_ID``, ``TELEGRAM_API_HASH``).

NO_COLOR
   Disables ANSI color output when present and non-empty.

FILES
=====

~/.config/grm/config.json
   Configuration file containing Telegram API credentials and application defaults.

~/.local/share/grm/profiles/<profile>/
   Per-profile TDLib database directory storing local encryption keys and caches.

REPORTING BUGS
==============

Report bugs to <renich@evalinux.com> or via GitLab issue tracker at <https://gitlab.com/renich/grm>.

SEE ALSO
========

**rst2man**\(1), **tdlib**\(7)
