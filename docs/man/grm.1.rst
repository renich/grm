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

grm config init [--api-id *ID*] [--api-hash *HASH*] [--profile *NAME*] [--format *FMT*] [--color *MODE*] [--force]
   Initialize a new ``config.json`` with ``0600`` permissions.

grm config path
   Print resolved configuration file path and active profile paths.

grm config get [*KEY*]
   Display active configuration or retrieve a single setting.

grm config set *KEY* *VALUE*
   Update a configuration key in ``config.json``.

doctor
------

grm doctor
   Run local environment, config, profile, credentials, and TDLib library diagnostics.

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
   Display detailed chat or supergroup metadata.

grm chat set-title *CHAT_ID* "*TITLE*"
   Update group or channel title.

grm chat set-desc *CHAT_ID* "*DESCRIPTION*"
   Update the description of a supergroup or channel.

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

grm msg export [-f csv|json|jsonl|ndjson] [-o *FILE*] [-t *TOPIC_ID*] [-n *LIMIT*] *CHAT_ID*
   Export chat history to CSV, JSON, or JSONL/NDJSON file.

   -f, --format *FMT*
      Export format: ``csv``, ``json``, ``jsonl``, or ``ndjson``.

   -o, --output *FILE*
      Output target file path.

   -t, --topic *TOPIC_ID*
      Target specific forum topic ID.

   -n, --limit *N*
      Maximum number of messages to export.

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
      Text parser mode: ``markdown`` (default), ``markdownv2``, ``html``, or ``plain``.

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

grm search *QUERY* [-n *LIMIT*] [-o *OFFSET*] [-v]
   Execute an aggregated multi-domain search across chats, users, messages, and files.

   -n, --limit *LIMIT*
      Maximum search results per domain category (default: 20).

   -o, --offset *OFFSET*
      Offset starting result index (default: 0).

   -v, --verbose
      Display verbose entity metadata.

grm search chats *QUERY* [-n *LIMIT*] [-o *OFFSET*] [-v]
   Search public and private chats, supergroups, and broadcast channels.

grm search supergroups *QUERY* [-n *LIMIT*] [-o *OFFSET*] [-v]
   Search supergroups specifically, including forum supergroups.

grm search channels *QUERY* [-n *LIMIT*] [-o *OFFSET*] [-v]
   Search broadcast channels specifically.

grm search msgs *QUERY* [-c *CHAT*] [--topic *ID*] [-t *KIND*] [-S *SINCE*] [-U *UNTIL*] [options]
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

grm search users *QUERY* [-n *LIMIT*] [-o *OFFSET*] [-v]
   Search contacts, direct messages, and public user profiles.

grm search files *QUERY* [-t *TYPE*] [-c *CHAT*] [--topic *ID*] [-S *SINCE*] [-U *UNTIL*] [options]
   Search file attachments and media across chats.

   -t, --type *TYPE*
      Filter attachment type: ``doc``, ``document``, ``photo``, ``image``, ``video``, ``audio``, ``voice``, ``video_note``,
      ``animation``, ``gif``, or ``all`` (default: ``doc``). Also supports ``--chat-list``, ``--chat-type``, ``-n``, ``-o``, ``-v``.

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
