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

`grm` (Group & Telegram Manager CLI) is a high-performance, asynchronous CLI client for Telegram built in C++23 powered directly by Telegram's official **TDLib** (`libtdjson`) engine (TDLib 1.8.71). It replaces older wrappers (such as `tgcli`) by providing native protocol fidelity, eliminating access hash resolution bugs, supporting configurable rich-text formatting, Supergroup forum topics, story lifecycle management, custom emoji statuses, chat folders, Telegram Communities, multi-profile isolation, and deep cross-domain search.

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
| `~/.config/grm/config.json` | API credentials (`api_id`, `api_hash`) and default settings (`0600`) |
| `~/.local/share/grm/profiles/<profile>/` | Per-profile persistent TDLib session database, encryption keys, and cache |
| `~/.local/bin/grm` | User executable installation path |
| `~/.local/share/man/man1/grm.1` | User manual page |
| `~/.local/share/bash-completion/completions/grm` | Bash autocompletion script |
| `~/.local/share/zsh/site-functions/_grm` | Zsh autocompletion script |
| `~/.local/share/fish/vendor_completions.d/grm.fish` | Fish autocompletion script |

### Environment Variables

- `GRM_FORMAT`: Output format default (`human`, `markdown`, `json`, `jsonl`, `ndjson`, `plain`, `csv`). Default is `auto`.
- `GRM_COLOR`: ANSI color mode (`auto`, `always`, `never`).
- `GRM_PROFILE`: Default isolated session profile name (overridden by `--profile`).
- `GRM_SENDER_NAME_FORMAT`: Sender display format (`username` or `fullname`; legacy alias `GRM_NAME_FORMAT`).
- `GRM_API_ID` / `GRM_API_HASH`: Override Telegram API credentials (fallback aliases: `TELEGRAM_API_ID`, `TELEGRAM_API_HASH`).
- `NO_COLOR`: When set and non-empty, suppresses all ANSI color escapes.

---

## 3. Core Automation & AI Agent Rules

1. **JSON-First Output (`-F json` / `-F jsonl`) & `--fields`**:
   For programmatic parsing, data extraction, or piped scripts, pass global `-F json` (or `-F json -p` for pretty-printed JSON, `-F jsonl` for streaming NDJSON, or `-F csv` for tabular exports) **before the subcommand** (for example `grm -F json chat ls`). Note that `grm chat ls` defines a local `-F`/`--folder` flag that shadows global `-F`/`--format` when placed after `chat ls`. Use `--fields <csv>` to project specific JSON/table fields.
2. **Dry-Run Previews (`--dry-run`)**:
   Pass `--dry-run` before mutating commands (`msg send`, `msg forward`, `msg edit`, `file upload`, `chat create`, etc.) to validate arguments and preview planned TDLib actions without executing state changes.
3. **Deterministic Exit Codes (`0`..`6`)**:
   - `0` (`Ok`): Success.
   - `1` (`Error`): General failure.
   - `2` (`Usage`): Invalid CLI arguments or syntax.
   - `3` (`Auth`): Authentication/credential failure.
   - `4` (`TdError`): TDLib API failure.
   - `5` (`Timeout`): Operation/network timeout.
   - `6` (`PartialBatch`): Partial success in `msg send --batch` or multi-file `file get`.
4. **Machine-Readable CLI Self-Introspection**:
   `grm` dynamically emits JSON schemas for all commands and subcommands:
   ```bash
   # Emits schema of all available commands and global options in JSON
   grm --help=all -F json -p

   # Emits schema and options for a specific subcommand
   grm msg send --help -F json -p
   ```
5. **Chat & Entity ID Formats**:
   - Supergroups and Channels always carry negative 64-bit IDs, usually prefixed with `-100` (e.g. `-1002312480906`). **Always preserve the leading minus sign**.
   - Basic groups carry negative IDs without the `-100` prefix (e.g. `-456789012`).
   - Private user chats carry positive integers (e.g. `123456789`).
6. **Rich Text & Parse Modes**:
   Text passed to `grm msg send`, `grm msg edit`, `grm msg draft`, `grm file upload`, and story captions defaults to TDLib `parseMarkdown` (`**bold**`, `__italic__`, `~~strikethrough~~`, `||spoiler||`, `[link](https://...)`, `` `code` ``). Override via `--parse-mode <markdown|markdownv2|html|plain>`.
   - **Critical TDLib `parseMarkdown` Limitation**: TDLib's default `parseMarkdown` does **not** support nested formatting spans such as inline `` `code` `` inside `**bold**` (for example `` **`dev/code-guardian`** `` or `` **Gemini via `agy`** ``); it breaks delimiter matching and leaves literal `**` markers in the sent message.
   - **Rule for Technical Reports & Mixed Formatting**: Whenever sending structured reports, bullet lists combining bold labels and code paths, or messages containing `**`, `*`, `_`, or CLI flags, **use `--parse-mode html`** with `<b>`, `<i>`, `<code>`, `<pre>`, and `<a href="...">` (escaping literal `&`, `<`, `>` as `&amp;`, `&lt;`, `&gt;`), and verify the rendered text via `grm -F json msg ls` when publishing high-visibility updates.
7. **Reporting on Rénich's Behalf (Communication Directives)**:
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
- `--profile <name>`: Select isolated session profile (overrides `GRM_PROFILE` and config default).
- `--dry-run`: Validate and preview planned mutations without executing TDLib mutating calls.
- `--daemon`: Auto-start and route command through per-profile daemon over `AF_UNIX` IPC.
- `--no-daemon`: Bypass daemon IPC routing and execute directly in-process.
- `-T, --test-dc`: Connect to Telegram Test Data Center environment.
- `-F, --format <fmt>`: Output format (`human`, `markdown`, `json`, `jsonl`, `ndjson`, `plain`, `csv`).
- `-p, -P, --pretty`: Pretty-print JSON output when combined with `-F json`.
- `--fields <csv>`: Comma-separated field projection for structured output.
- `-N, --name-format <fmt>`: Sender name format (`username` [default] or `fullname`).
- `-u, --username` or `--full-name`: Shortcuts for sender name format.
- `--color <mode>`: Control ANSI colors (`auto`, `always`, `never` or `--no-color`).

---

## 5. Subcommand Reference & Usage Workflows

### 5.1 Authentication, Config & Diagnostics

```bash
# Initialize config.json (0600) and run environment/TDLib diagnostics
grm config init --api-id 123456 --api-hash "<hash>" --profile default
grm config path
grm config get
grm config set format json
grm config set daemon_auto_start true
grm doctor

# Manage persistent per-profile daemon & systemd unit
grm daemon start
grm daemon status -F json
grm daemon systemd > ~/.config/systemd/user/grm-default.service
grm daemon stop

# Interactive or non-interactive login (with optional --profile isolation)
grm login
grm --profile ops auth login --phone +523312345678 --code 12345 --password-file ~/.secret/tg2fa
grm login --qr
echo "my2fa" | grm login --phone +523312345678 --password-stdin

# Inspect active authenticated user and terminate session
grm auth whoami
grm auth logout
```

---

### 5.2 Chat Management (`chat`)

Manage conversations, groups, supergroups, and channels.

```bash
# List active or archived chats (table or JSON, with date/unread/sort filters)
grm chat ls
grm -F json chat ls --limit 20 --unread --until "1h" --sort desc
grm chat ls --filter "EVALinux" --since "2 days ago"
grm chat ls --folder 11
grm chat ls --archived

# Inspect detailed chat metadata (usernames, member counts, permissions, photo metadata, community_id)
grm chat info -1002312480906 -F json

# Create private or public group/supergroup/forum/channel
grm chat create group --private --forum -d "Ops coordination" "Internal Ops"
grm chat create channel --public "nortk_news" "News Wire"

# Update chat title, description, username, photo, download active avatar, pin, archive, mute, unread, leave, or delete
grm chat set-title -1002312480906 "NorTK Operations"
grm chat set-desc -1002312480906 "Infrastructure, deployment, and monitoring coordination"
grm chat set-username -1002312480906 nortk_ops
grm chat set-username --clear -1002312480906
grm chat set-photo -1002312480906 group_avatar.jpg
grm chat set-photo --animation --timestamp 1.5 -1002312480906 loop.mp4
grm chat set-photo @alice contact_override.jpg
grm chat set-photo --suggest @alice suggestion.jpg
grm chat get-photo -o /tmp/avatar.jpg -1002312480906
grm chat get-photo --small -o /tmp/thumb.jpg -1002312480906
grm chat rm-photo -1002312480906
grm chat pin -1002312480906
grm chat unpin -1002312480906
grm chat archive -1002312480906
grm chat unarchive -1002312480906
grm chat mute --for 8h -1002312480906
grm chat unmute -1002312480906
grm chat unread -1002312480906
grm chat unread --clear -1002312480906
grm chat leave -1002312480906
grm chat delete --revoke -1002312480906
```

---

### 5.3 Message Lifecycle (`msg`)

Inspect, send, forward, edit, react, schedule, search, export, pin, draft, link, and delete messages.

```bash
# List messages with topic, date range, media/unread filters, and sorting
grm msg ls -1002312480906
grm msg ls -t 2 -n 50 --has-media --unread --since "1 day ago" --until "1h" -1002312480906
grm msg ls -f "@renichbon" --sort desc -r -n 10 -1002312480906

# Send text, stdin, parse modes, scheduled, silent/protected, attachments, or albums
grm msg send -1002312480906 "Deploy completed **successfully** to production!"
echo "<b>HTML</b> body" | grm msg send --parse-mode html --stdin -1002312480906
grm msg send --schedule "2h" --silent --protect -t 2 -r 3801088000 -1002312480906 "Scheduled update"
grm msg send -a /var/log/app.log -C "Failure logs" -1002312480906
grm msg send -a /tmp/chart.png -m -T photo --spoiler --ttl 30 --caption-above -C "Metrics" -1002312480906
grm msg send --batch < batch_messages.jsonl

# Forward messages (copy, remove caption, silent, scheduled)
grm msg forward --from -1002312480906 --to -1002549279967 --silent --schedule "30m" 3801088000 3801088005
grm msg forward -c --remove-caption -t 2 -1002312480906 -1002549279967 3801088000

# Inspect, edit text/media/schedule, react, read, draft, link, search, export
grm msg info -1002312480906 3801088000 -F json
grm msg edit --parse-mode markdown -1002312480906 3801088000 "Updated deployment instructions."
grm msg edit --media /tmp/new.png -C "Updated diagram" --spoiler -1002312480906 3801088000
grm msg edit --schedule now -1002312480906 3801088001
grm msg react --big -1002312480906 3801088000 "👍"
grm msg react --custom-emoji 5368560552786271734 -1002312480906 3801088000
grm msg reactions -n 20 -1002312480906 3801088000
grm msg scheduled -1002312480906
grm msg read -1002312480906 3801088000 3801088005
grm msg draft -t 2 -r 3801088000 -1002312480906 "Draft note"
grm msg draft -t 2 --clear -1002312480906
grm msg link --thread -1002312480906 3801088000
grm msg search -q "outage" -n 10 -1002312480906
grm msg export -f jsonl -o /tmp/history.jsonl -n 500 -1002312480906
grm msg export -f html -o /tmp/history.html --since "7 days ago" --with-media /tmp/media -1002312480906
grm msg tail -t message,edit -n 10 -1002312480906

# Pin/unpin and delete messages
grm msg pin --silent --only-for-self -1002312480906 3801088000
grm msg unpin --all -1002312480906
grm msg delete --for-everyone -1002312480906 3801088000
```

---

### 5.4 Supergroup Forum Topics (`topic`)

Full lifecycle management for forum supergroups and thread channels.

```bash
# List forum topics with date/unread/sort filters
grm topic ls --unread --sort desc -1003950065700

# Create, inspect, edit, link, close/reopen, pin/unpin, and delete topics
grm topic create -e 5368560552786271734 --icon-color 0x6FB9F0 -1003950065700 "Site Reliability"
grm topic info -1003950065700 2 -F json
grm topic edit -e 5368560552786271734 --name "SRE & Incident Management" -1003950065700 2
grm topic link -1003950065700 2
grm topic close -1003950065700 2
grm topic reopen -1003950065700 2
grm topic pin -1003950065700 2
grm topic unpin -1003950065700 2
grm topic delete -1003950065700 2
```

---

### 5.5 File & Media Upload/Download Engine (`file`)

Inspect, upload, and download attachments or bulk media by type.

```bash
# Inspect file metadata by TDLib file_id or by <chat_id> <message_id>
grm file info 4821 -F json
grm file info -1002312480906 3801088000 -F json

# Upload up to 10 file(s) or an album with presentation flags
grm file upload -m -T photo --spoiler --ttl 60 -t 2 -C "Preview" -1003950065700 shot.png
grm file upload -r 3801088000 --parse-mode markdown --silent -1002312480906 report.pdf notes.txt

# Download specific attachments or bulk download by type
grm file get -o ~/Downloads -1002312480906 3801088000 3801088005
grm file get --all --type doc -o ~/Downloads/docs -1002312480906
grm file get -A -t 2 --type photo -o ~/Downloads/photos -1003950065700
```

---

### 5.6 Chat Folders & Filters (`folder`)

Manage Telegram folders, icons, color tags, filters, and shareable invite links.

```bash
# List and inspect configured folders
grm folder ls -v -F json
grm folder info 4 -F json

# Create a new folder with icon, color (-1..6), shareable toggle, and include/exclude rules
grm folder create "Infra Ops" --include-groups --include-contacts --icon Custom --color 2 --shareable -i -1002312480906,-1002549279967

# Edit an existing folder (title, icon, color, filters, included/pinned/excluded chats)
grm folder edit 4 --title "Personal & Close" --add-chat -1002289735000 --pin-chat -1002289735000 --exclude-muted=true

# Manage shareable folder invite links
grm folder invite ls 4
grm folder invite create --name "Ops Team" --chats -1002312480906,-1002549279967 4
grm folder invite delete 4 "https://t.me/addlist/..."

# Delete a folder
grm folder delete 4
```

---

### 5.7 Universal Cross-Domain Search (`search`)

Unified server-side and local search across all Telegram domains.

```bash
# Search chats, supergroups, channels, and users (supports --stream and --offset)
grm search "devops" --stream -F jsonl -n 10
grm search chats "bot" --type bot -n 10 -F json
grm search supergroups "linux" -n 15 -o 0
grm search channels "security" -n 10 --stream
grm search users "renich" -n 5

# Search messages globally (with chat-list/chat-type) or scoped to chat/topic/kind/date
grm search msgs "CVE-2026" --chat-list main --chat-type group -t url --since "7 days ago" -n 20
grm search msgs "backup failed" -c -1002312480906 --topic 2 -t pinned -n 10

# Search attachments/files across chats or scoped to chat/topic
grm search files "report" --type doc -n 10
grm search files "demo" -c -1002312480906 --type video --since "30 days ago" -n 10
```

---

### 5.8 Telegram Stories (`story`)

Publish, edit, inspect, and manage 24-hour Stories.

```bash
# Post a photo or video story (supports --parse-mode markdown|markdownv2|html|plain)
grm story post --photo /path/to/banner.png --caption "New post live: https://blog.woralelandia.com" --parse-mode markdown --link "https://blog.woralelandia.com" --pinned --period 24h
grm story post --video /path/to/clip.mp4 --caption "Quick recap 🔥" --reaction "🔥" --privacy everyone

# List, inspect, view interactions, edit, pin/unpin, react, privacy, stealth, delete
grm story ls --all -F json
grm story info --story-id 42 -F json
grm story viewers --story-id 42 --limit 50
grm story edit --story-id 42 --caption "Updated caption text" --parse-mode html
grm story pin --story-id 42
grm story unpin --story-id 42
grm story react --story-id 42 --emoji "👍"
grm story privacy --story-id 42 --privacy contacts
grm story stealth
grm story delete --story-id 42
```

---

### 5.9 Custom Emoji Statuses (`status`)

Search, set, inspect, and clear 3D/animated custom emoji status badges.

```bash
# Search emojis across installed packs
grm status ls 💻
grm status ls --packs
grm status ls --recent

# Inspect active status, set badge for 8h (personal or boosted chat), and clear
grm status current -F json
grm status current -C -1002312480906
grm status set --emoji 5431376038628171216 --duration 8h
grm status set --emoji 5431376038628171216 -C -1002312480906
grm status clear
```

---

### 5.10 Live Event Watching (`watch`)

Stream normalized TDLib updates (`message`, `edit`, `delete`, `reaction`, `story`, `chat`) with optional shell-free `--exec`:

```bash
grm watch -t message,edit -n 20 -F jsonl
grm watch -c -1002312480906 --timeout 30 --exec '/usr/local/bin/on_event.bash'
```

---

### 5.11 Administration Suites (`member`, `invite`, `user`, `session`)

```bash
# Members, rights, restrictions, tags, ownership transfer, and audit log
grm member ls --filter admins -n 50 -1002312480906
grm member info -1002312480906 123456789
grm member add -1002312480906 123456789
grm member promote --manage-chat --pin-messages --manage-tags -1002312480906 123456789
grm member restrict --no-send-messages --until 24h -1002312480906 123456789
grm member ban --until 7d --revoke -1002312480906 123456789
grm member unban -1002312480906 123456789
grm member kick -1002312480906 123456789
grm member tag -1002312480906 123456789 "On-Call SRE"
grm member transfer-owner --password-file ~/.secret/tg2fa -1002312480906 123456789
grm member audit-log -f promotions,restrictions -n 25 -1002312480906

# Invite links and pending join requests
grm invite ls -1002312480906
grm invite create --name "Ops Onboarding" --expire 7d --request -1002312480906
grm invite edit --limit 50 -1002312480906 "https://t.me/+..."
grm invite check "https://t.me/+..."
grm invite join "https://t.me/+..."
grm invite requests -1002312480906
grm invite approve --all -1002312480906
grm invite deny -1002312480906 123456789
grm invite revoke -1002312480906 "https://t.me/+..."

# Users, contacts, blocklist, and Saved Messages tags
grm user contacts -F json
grm user add-contact --phone +523312345678 --first-name "Alice" --note "SRE"
grm user import-contacts --file contacts.csv
grm user info me
grm user info @username
grm user photos me
grm user photos 123456789
grm user set-photo avatar.jpg
grm user set-photo --public public_fallback.jpg
grm user set-photo --previous 987654321
grm user set-photo --user @alice personal_avatar.jpg
grm user set-photo --suggest @alice suggestion.jpg
grm user set-photo --bot @my_bot bot_avatar.jpg
grm user rm-photo --current
grm user rm-photo --public
grm user rm-photo 987654321
grm user rm-photo --user @alice
grm user block --stories 123456789
grm user blocked
grm user unblock 123456789
grm user saved-tags
grm user saved-tag-label "🔥" "Incidents"
grm user saved-search --tag "🔥" -n 20

# Active Telegram sessions
grm session ls -F json
grm session terminate 987654321
grm session terminate-others

# Telegram Communities management
grm community ls -F json
grm community info 9001 -F json
grm community create --chat -1002312480906 "EVALinux Ecosystem"
grm community set-name 9001 "EVALinux & MxOS"
grm community set-photo 9001 logo.jpg
grm community chats 9001 -F json
grm community chats --suitable -F json
grm community chats --member 123456789 9001 -F json
grm community add-chat --hidden 9001 -1002549279967
grm community rm-chat 9001 -1002549279967
grm community requests 9001 -F json
grm community approve 9001 -1002549279967
grm community deny --all 9001
grm community delete 9001
```

---

### 5.12 Shell Autocompletion (`completion`)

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
   target_chat=$(grm -F json chat ls | jq -r '.data[] | select(.title=="NorTK") | .id')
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
