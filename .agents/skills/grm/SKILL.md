---
name: grm
description: Operational standards, CLI syntax, and automation workflows for the native C++23/TDLib Telegram CLI client (grm). Use when sending messages, forwarding messages/media across chats or topics, managing chats/supergroups/channels, forum topics, stories, custom emoji statuses, downloading media, searching Telegram entities, or scripting Telegram automations.
license: GPL-3.0-or-later
compatibility: local
metadata:
  audience: developers
  workflow: communication/automation
---

# Telegram Manager CLI (`grm`) Standards & Reference

`grm` (Group & Telegram Manager CLI) is a high-performance, asynchronous CLI client for Telegram built in C++23 powered directly by Telegram's official **TDLib** (`libtdjson`) engine (TDLib 1.8.67/MTProto Layer 228). It replaces older wrappers (such as `tgcli`) by providing native protocol fidelity, eliminating access hash resolution bugs, supporting native Telegram Markdown formatting, Supergroup forum topics, story lifecycle management, custom emoji statuses, chat folders, and deep cross-domain search.

---

## 1. Reference Documentation & Codebase

- **Source Codebase**: [~/Projects/c++/grm/](file:///home/renich/Projects/c++/grm/)
- **User Guide & Reference**: [docs/user/grm.rst](file:///home/renich/Projects/c++/grm/docs/user/grm.rst)
- **Manual Page**: [docs/man/grm.1.rst](file:///home/renich/Projects/c++/grm/docs/man/grm.1.rst)
- **Architecture Specification**: [docs/technical/spec.rst](file:///home/renich/Projects/c++/grm/docs/technical/spec.rst)
- **Binary Path**: `~/.local/bin/grm` (user installation) or `/usr/local/bin/grm` (system-wide)

---

## 2. Directory Structure & Environment

`grm` adheres strictly to the **FreeDesktop XDG Base Directory Specification** and **FHS 3.0**:

| Path/File | Purpose |
| :--- | :--- |
| `~/.config/grm/config.json` | API credentials (`api_id`, `api_hash`) and default settings |
| `~/.local/lib/grm/tdlib_db/` | Persistent TDLib session database (`db.sqlite`), encryption keys, and cache |
| `~/.local/bin/grm` | User executable installation path |
| `~/.local/share/man/man1/grm.1` | User manual page |
| `~/.local/share/bash-completion/completions/grm` | Dynamic Bash autocompletion wrapper calling `grm completion bash` |

### Environment Variables

- `GRM_FORMAT`: Output format default (`human`, `markdown`, `json`, `jsonl`, `ndjson`, `plain`). Default is `auto`.
- `GRM_COLOR`: ANSI color mode (`auto`, `always`, `never`).
- `NO_COLOR`: When set and non-empty, suppresses all ANSI color escapes.

---

## 3. Core Automation & AI Agent Rules

1. **JSON-First Output (`-F json`)**:
   For programmatic parsing, data extraction, or piped scripts, **always** pass `-F json` (or `-F json -p` for pretty-printed JSON). The returned envelope follows `{ "status": "success", "count": N, "data": [...] }` or JSON arrays for clean `jq` ingestion.
2. **Machine-Readable CLI Self-Introspection**:
   `grm` can dynamically emit JSON schemas for all commands and subcommands:
   ```bash
   # Emits schema of all available commands and global options in JSON
   grm --help=all -F json -p

   # Emits schema and options for a specific subcommand
   grm msg send --help -F json -p
   ```
3. **Chat & Entity ID Formats**:
   - Supergroups and Channels always carry negative 64-bit IDs, usually prefixed with `-100` (e.g. `-1002312480906`). **Always preserve the leading minus sign**.
   - Basic groups carry negative IDs without the `-100` prefix (e.g. `-456789012`).
   - Private user chats carry positive integers (e.g. `123456789`).
4. **Rich Text & Markdown Parsing**:
   Text passed to `grm msg send`, `grm msg edit`, and story captions supports native Telegram Markdown formatting (`**bold**`, `__italic__`, `~~strikethrough~~`, `||spoiler||`, `[link](https://...)`, ```code```, ```` ```language\npre\n``` ````). Markdown formatting is parsed using TDLib's native human-friendly parser, tolerating unescaped punctuation without errors and falling back cleanly to plain text if needed.
5. **Reporting on Rénich's Behalf (Communication Directives)**:
   When sending messages, broadcasting updates, or posting to channels/groups (such as `NorTK`, `EVALinux`, etc.) on Rénich's behalf:
   - **Identity Statement**: Explicitly declare reporting on behalf of Rénich (e.g. *"De parte de Rénich..."*).
   - **Mexican Spanish Tone**: Use a friendly, natural Mexican Spanish tone (e.g. *"¡Qué tal, equipo!"*, *"Les comparto los avances..."*, *"Saludos"*).
   - **Spaced-Out Formatting**: Use generous vertical spacing (double line breaks between headers, paragraphs, and list items) so messages render clearly in mobile and desktop Telegram viewports.

---

## 4. Global Options

These flags apply to all `grm` commands:

```bash
grm [GLOBAL_OPTIONS] <COMMAND> [<SUBCOMMAND>] [OPTIONS] [ARGS]
```

- `-h, --help`: Show summary help screen.
- `-H, --help=all`: Show exhaustive help screen for all commands and subcommands.
- `-V, --version`: Display version, git commit, and compiler build info.
- `-v, --verbose`: Enable verbose TDLib log output.
- `-d, --debug`: Enable debug tracing and JSON payload logging.
- `-q, --quiet`: Suppress non-error informational messages.
- `-c, --config <file>`: Override configuration file path.
- `-T, --test-dc`: Connect to Telegram Test Data Center environment.
- `-F, --format <fmt>`: Output format (`human`, `markdown`, `json`, `jsonl`, `ndjson`, `plain`).
- `-p, -P, --pretty`: Pretty-print JSON output when combined with `-F json`.
- `-N, --name-format <fmt>`: Sender name format (`username` [default] or `fullname`).
- `-u, --username` or `--full-name`: Shortcuts for sender name format.
- `--color <mode>`: Control ANSI colors (`auto`, `always`, `never` or `--no-color`).

---

## 5. Subcommand Reference & Usage Workflows

### 5.1 Authentication (`login`, `logout`)

```bash
# Interactive login (prompts for phone number, login code, and 2FA password)
grm login

# Non-interactive terminal login with phone and pre-received code
grm login --phone +523312345678 --code 12345

# QR code login (launches an HTML QR page via xdg-open)
grm login --qr

# Terminate TDLib session and purge local authorization state
grm logout
```

---

### 5.2 Chat Management (`chat`)

Manage conversations, groups, supergroups, and channels.

```bash
# List active chats (table format)
grm chat ls

# List chats formatted as JSON with limit
grm chat ls --limit 20 -F json

# Filter chats by title or regex pattern
grm chat ls --filter "EVALinux"

# Filter chats active since duration
grm chat ls --since "2 days ago"

# Restrict chat listing to a specific folder filter ID
grm chat ls --folder 11

# Inspect detailed chat metadata (member counts, permissions, photo)
grm chat info -1002312480906 -F json

# Create a new private or public basic group/supergroup
grm chat create group --private "Internal Ops"

# Create a new broadcast channel
grm chat create channel --public "News Wire"

# Update chat title or description
grm chat set-title -1002312480906 "NorTK Operations"
grm chat set-desc -1002312480906 "Infrastructure, deployment, and monitoring coordination"

# Pin/unpin chat at top of dialogs list
grm chat pin -1002312480906
grm chat unpin -1002312480906

# Delete chat history or leave group/channel (alias: rm)
grm chat delete -1002312480906
```

---

### 5.3 Message Lifecycle (`msg`)

Inspect, send, forward, edit, search, export, pin, and delete messages.

```bash
# List latest messages from a chat (oldest first at top, newest at bottom)
grm msg ls -1002312480906

# List messages from a specific supergroup forum topic
grm msg ls -t 2 -n 50 -1002312480906

# Filter messages by sender handle or display name
grm msg ls -f "@renichbon" -1002312480906

# Filter messages active since natural duration or date
grm msg ls --since "1 day ago" -1002312480906

# Reverse chronological order (newest first)
grm msg ls -r -n 10 -1002312480906

# Send a plain or native Telegram Markdown text message
grm msg send -1002312480906 "Deploy completed **successfully** to production!"

# Send message to a specific forum topic thread
grm msg send -t 2 -1002312480906 "Daily check-in for ops topic."

# Reply inline to an existing message ID
grm msg send -r 3801088000 -1002312480906 "Acknowledged. Investigating now."

# Send uncompressed document attachment with custom caption
grm msg send -a /var/log/app.log -C "System failure log extract" -1002312480906

# Send inline visual media (photo/video with compressed preview)
grm msg send -a /tmp/chart.png -m -C "Weekly traffic metrics" -1002312480906

# Forward message(s) to another chat or forum topic
grm msg forward --from -1002312480906 --to -1002549279967 3801088000 3801088005

# Forward as a copy without original forward header attribution
grm msg forward -c -1002312480906 -1002549279967 3801088000

# Forward messages into a specific destination forum topic thread
grm msg forward -t 2 -1002312480906 -1002549279967 3801088000

# Forward media and strip existing caption
grm msg forward --remove-caption -1002312480906 -1002549279967 3801088000

# Inspect message details
grm msg info -1002312480906 3801088000 -F json

# Edit content of a previously sent message (alias: update)
grm msg edit -1002312480906 3801088000 "Updated deployment instructions: all nodes green."

# Search messages in a chat by substring or regex
grm msg search -q "outage" -n 10 -1002312480906

# Export chat or topic message history to JSON or CSV
grm msg export -f json -o /tmp/history.json -n 500 -1002312480906

# Pin/unpin message
grm msg pin -1002312480906 3801088000
grm msg unpin -1002312480906 3801088000

# Unpin all messages in a chat
grm msg unpin --all -1002312480906

# Delete message (alias: rm; optional: --for-everyone)
grm msg delete --for-everyone -1002312480906 3801088000
```

---

### 5.4 Supergroup Forum Topics (`topic`)

Full lifecycle management for forum supergroups and thread channels.

```bash
# List forum topics in a supergroup
grm topic ls -1003950065700

# Create a new forum topic with custom emoji icon
grm topic create -e 5368560552786271734 --icon-color 0x6FB9F0 -1003950065700 "Site Reliability"

# Inspect forum topic metadata
grm topic info -1003950065700 2 -F json

# Edit forum topic name or icon (alias: update)
grm topic edit -e 5368560552786271734 -1003950065700 2 "SRE & Incident Management"

# Close or reopen topic
grm topic close -1003950065700 2
grm topic reopen -1003950065700 2

# Pin or unpin topic
grm topic pin -1003950065700 2
grm topic unpin -1003950065700 2

# Delete topic and all thread messages
grm topic delete -1003950065700 2
```

---

### 5.5 File & Media Download Engine (`file`)

Download attachments directly from chat history or bulk download media by type.

```bash
# Download specific attachments by message ID (use -A|--all to bulk download)
grm file get -o ~/Downloads -1002312480906 3801088000 3801088005

# Bulk download all documents from a chat or topic
grm file get --all --type doc -o ~/Downloads/docs -1002312480906

# Bulk download photos from a specific forum topic
grm file get -A -t 2 --type photo -o ~/Downloads/photos -1003950065700
```

---

### 5.6 Chat Folders & Filters (`folder`)

Manage Telegram folders and classification filters.

```bash
# List configured folders with their included/excluded rules
grm folder ls -v -F json

# Create a new folder filtering groups and contacts
grm folder create "Infra Ops" --include-groups --include-contacts -i -1002312480906,-1002549279967

# Edit an existing folder (add/remove chats, pin chats)
grm folder edit 4 --title "Personal & Close" --add-chat -1002289735000 --pin-chat -1002289735000

# Delete a folder
grm folder delete 4
```

---

### 5.7 Universal Cross-Domain Search (`search`)

Unified server-side and local search across all Telegram domains.

```bash
# Search public and private chats
grm search chats "devops" -n 10 -F json

# Search supergroups specifically
grm search supergroups "linux" -n 15

# Search broadcast channels
grm search channels "security" -n 10

# Search messages globally or scoped to a chat
grm search msgs "CVE-2026" -n 20
grm search msgs "backup failed" -c -1002312480906 -n 10

# Search users/contacts by username, phone, or name
grm search users "renich" -n 5

# Search attachments/files across chats by type (doc, photo, video, audio, all)
grm search files "report" --type doc -n 10
```

---

### 5.8 Telegram Stories (`story`)

Publish, edit, inspect, and manage 24-hour Stories.

```bash
# Post a photo story with caption, link sticker, and pinned to profile page
grm story post --photo /path/to/banner.png --caption "New post live: https://blog.woralelandia.com" --link "https://blog.woralelandia.com" --pinned --period 24h

# Post a video story with interactive suggested reaction button
grm story post --video /path/to/clip.mp4 --caption "Quick recap 🔥" --reaction "🔥" --privacy everyone

# List active, profile-pinned, and archived stories
grm story ls --all -F json

# Inspect story views, forwards, and metadata
grm story info --story-id 42 -F json

# List story viewers and reactions (alias: interactions)
grm story viewers --story-id 42 --limit 50

# Edit story media and/or caption (interactive overlays require -p or -v media replacement)
grm story edit --story-id 42 --caption "Updated caption text"

# Pin/unpin story to profile page "Posts" tab
grm story pin --story-id 42
grm story unpin --story-id 42

# React to someone else's story
grm story react --story-id 42 --emoji "👍"

# Update story privacy scope (everyone, contacts, close_friends)
grm story privacy --story-id 42 --privacy contacts

# Activate stealth mode for 25 minutes (Telegram Premium)
grm story stealth

# Delete story
grm story delete --story-id 42
```

---

### 5.9 Custom Emoji Statuses (`status`)

Search, set, and clear 3D/animated custom emoji status badges.

```bash
# Search emojis across installed packs
grm status ls 💻
grm status ls --packs
grm status ls --recent

# Set an emoji status badge for 8 hours
grm status set --emoji 5431376038628171216 --duration 8h

# Set status for a boosted channel/supergroup
grm status set --emoji 5431376038628171216 -C -1002312480906

# Clear custom status
grm status clear
```

---

### 5.10 Shell Autocompletion (`completion`)

Generate shell completion scripts directly from the C++ `CommandRegistry`:

```bash
# Generate Bash completion
grm completion bash

# Generate Zsh completion
grm completion zsh

# Generate Fish completion
grm completion fish

# Dynamically source in current shell session:
source <(grm completion bash)
```

---

## 6. Automation & Scripting Recipes

When writing Bash scripts invoking `grm`:

1. **Header & Strict Mode**:
   ```bash
   #!/usr/bin/bash
   set -euo pipefail
   IFS=$'\n\t'
   ```

2. **Pre-flight TDLib Session Check**:
   Before executing batch operations, confirm the local TDLib session is active:
   ```bash
   if ! grm chat ls --limit 1 >/dev/null 2>&1; then
       echo "ERROR: grm TDLib session is not authenticated. Run 'grm login' first." >&2
       exit 1
   fi
   ```

3. **Safe Parsing with `jq`**:
   Extract target chat IDs dynamically:
   ```bash
   local target_chat
   target_chat=$(grm chat ls -F json | jq -r '.data[] | select(.title=="NorTK") | .id')
   if [[ -z "${target_chat}" ]]; then
       echo "ERROR: Target chat not found." >&2
       exit 1
   fi
   ```

4. **Multi-Channel Dispatching**:
   Broadcast announcements across multiple channels with error resilience:
   ```bash
   local -a channels=(
       "-1002312480906"
       "-1002549279967"
   )
   local msg="De parte de Rénich:

¡Qué tal, equipo!

Les informo que la ventana de mantenimiento concluyó exitosamente.

Saludos."

   for cid in "${channels[@]}"; do
       if ! grm msg send "${cid}" "${msg}" >/dev/null 2>&1; then
           echo "WARN: Failed to deliver message to ${cid}" >&2
       fi
   done
   ```

5. **Forwarding Alerts to Ops Forum Topic**:
   Forward critical incident messages into an incident tracking forum topic:
   ```bash
   local source_chat="-1002312480906"
   local ops_supergroup="-1002549279967"
   local incident_topic="5"
   local incident_msg_id="3801088000"

   grm msg forward -c -t "${incident_topic}" "${source_chat}" "${ops_supergroup}" "${incident_msg_id}"
   ```
