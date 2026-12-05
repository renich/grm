#include "grm/command_specs.hpp"

namespace grm {

CommandSpec get_auth_spec() {
  return CommandSpec{
      "auth",
      "Inspect and manage Telegram authentication state",
      {
          SubcommandSpec{
              "whoami",
              "[-h|--help]",
              "Display currently authenticated Telegram account details",
              {OptionSpec{"-h", "--help", "", "Show whoami help message", {}}},
          },
          SubcommandSpec{
              "login",
              "[-p|--phone <number>] [-k|--code <code>] [-q|--qr] "
              "[--password-file <path>] [--password-stdin]",
              "Authenticate Telegram session",
              {
                  OptionSpec{
                      "-p",
                      "--phone",
                      "<number>",
                      "International phone number (e.g. +523330000000)",
                      {},
                  },
                  OptionSpec{
                      "-k",
                      "--code",
                      "<code>",
                      "Authentication code received via Telegram or SMS",
                      {},
                  },
                  OptionSpec{
                      "-q",
                      "--qr",
                      "",
                      "Authenticate via QR code (opens HTML QR code page in "
                      "browser via xdg-open)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--password-file",
                      "<path>",
                      "Read 2FA cloud password from file",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--password-stdin",
                      "",
                      "Read 2FA cloud password from stdin",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show login help message", {}},
              },
          },
          SubcommandSpec{
              "logout",
              "[-h|--help]",
              "Log out from Telegram and clear local session state",
              {OptionSpec{"-h", "--help", "", "Show logout help message", {}}},
          },
      },
      {},
  };
}

CommandSpec get_login_spec() {
  return CommandSpec{
      "login",
      "Authenticate Telegram account with TDLib",
      {
          SubcommandSpec{
              "login",
              "[-p|--phone <number>] [-k|--code <code>] [-q|--qr] "
              "[--password-file <path>] [--password-stdin]",
              "Authenticate Telegram session via terminal phone code or "
              "browser QR code",
              {
                  OptionSpec{
                      "-p",
                      "--phone",
                      "<number>",
                      "International phone number (e.g. +523330000000)",
                      {},
                  },
                  OptionSpec{
                      "-k",
                      "--code",
                      "<code>",
                      "Authentication code received via Telegram or SMS",
                      {},
                  },
                  OptionSpec{
                      "-q",
                      "--qr",
                      "",
                      "Authenticate via QR code (opens HTML QR code page in "
                      "browser via xdg-open)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--password-file",
                      "<path>",
                      "Read 2FA cloud password from file",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--password-stdin",
                      "",
                      "Read 2FA cloud password from stdin",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show login help message", {}},
              },
          },
      },
      {},
  };
}

CommandSpec get_logout_spec() {
  return CommandSpec{
      "logout",
      "Log out from Telegram and terminate TDLib session",
      {
          SubcommandSpec{
              "logout",
              "[-h|--help]",
              "Log out from Telegram and clear local session state",
              {OptionSpec{"-h", "--help", "", "Show logout help message", {}}},
          },
      },
      {},
  };
}

CommandSpec get_config_spec() {
  return CommandSpec{
      "config",
      "Initialize, inspect, and update grm configuration",
      {
          SubcommandSpec{
              "init",
              "[--api-id <id>] [--api-hash <hash>] [--profile <name>] "
              "[--format <fmt>] [--color <mode>] [--sender-name-format <fmt>] "
              "[--force]",
              "Initialize a new config.json with secure 0600 permissions",
              {
                  OptionSpec{"", "--api-id", "<id>", "Telegram API ID", {}},
                  OptionSpec{
                      "",
                      "--api-hash",
                      "<hash>",
                      "Telegram API hash",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--profile",
                      "<name>",
                      "Default profile name",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--format",
                      "<fmt>",
                      "Default output format",
                      {
                          "auto",
                          "human",
                          "markdown",
                          "json",
                          "jsonl",
                          "plain",
                          "csv",
                      },
                  },
                  OptionSpec{
                      "",
                      "--color",
                      "<mode>",
                      "Default color mode",
                      {"auto", "always", "never"},
                  },
                  OptionSpec{
                      "",
                      "--sender-name-format",
                      "<fmt>",
                      "Default sender name format (username or fullname)",
                      {"username", "fullname"},
                  },
                  OptionSpec{
                      "",
                      "--force",
                      "",
                      "Overwrite existing config file",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show config init help", {}},
              },
          },
          SubcommandSpec{
              "path",
              "[-h|--help]",
              "Print resolved configuration file path and active profile paths",
              {OptionSpec{"-h", "--help", "", "Show config path help", {}}},
          },
          SubcommandSpec{
              "get",
              "[<key>]",
              "Display active configuration or retrieve a setting (api_id, "
              "api_hash, profile, db_dir, config_path, format, color, "
              "sender_name_format, daemon_auto_start)",
              {OptionSpec{"-h", "--help", "", "Show config get help", {}}},
          },
          SubcommandSpec{
              "set",
              "<key> <value>",
              "Update a configuration key (api_id, api_hash, profile, db_dir, "
              "format, color, sender_name_format, daemon_auto_start)",
              {OptionSpec{"-h", "--help", "", "Show config set help", {}}},
          },
      },
      {},
  };
}

CommandSpec get_doctor_spec() {
  return CommandSpec{
      "doctor",
      "Run local environment, config, profile, and TDLib diagnostics",
      {
          SubcommandSpec{
              "doctor",
              "[-h|--help]",
              "Inspect config, profile DB directory, credentials, and TDLib",
              {OptionSpec{"-h", "--help", "", "Show doctor help message", {}}},
          },
      },
      {},
  };
}

CommandSpec get_daemon_spec() {
  return CommandSpec{
      "daemon",
      "Manage persistent per-profile TDLib AF_UNIX IPC daemon",
      {
          SubcommandSpec{
              "run",
              "[-h|--help]",
              "Run profile daemon in the foreground",
              {OptionSpec{"-h", "--help", "", "Show daemon run help", {}}},
          },
          SubcommandSpec{
              "start",
              "[-h|--help]",
              "Start detached profile daemon and await readiness",
              {OptionSpec{"-h", "--help", "", "Show daemon start help", {}}},
          },
          SubcommandSpec{
              "stop",
              "[-h|--help]",
              "Stop running profile daemon gracefully",
              {OptionSpec{"-h", "--help", "", "Show daemon stop help", {}}},
          },
          SubcommandSpec{
              "status",
              "[-h|--help]",
              "Display daemon reachability, PID, socket, and active watches",
              {OptionSpec{"-h", "--help", "", "Show daemon status help", {}}},
          },
          SubcommandSpec{
              "systemd",
              "[--exec-path <path>]",
              "Print systemd user unit template for this profile",
              {
                  OptionSpec{
                      "",
                      "--exec-path",
                      "<path>",
                      "Path to grm executable in unit file (default: "
                      "/usr/bin/grm)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show daemon systemd help",
                      {},
                  },
              },
          },
      },
      {},
  };
}

CommandSpec get_watch_spec() {
  return CommandSpec{
      "watch",
      "Stream live normalized TDLib updates with optional subprocess --exec",
      {
          SubcommandSpec{
              "watch",
              "[-c|--chat <id>] [-t|--type <types>] [--exec <cmd>] "
              "[-n|--limit <N>] [--timeout <sec>] [<chat_id>]",
              "Stream real-time message, edit, delete, reaction, story, and "
              "chat events",
              {
                  OptionSpec{
                      "-c",
                      "--chat",
                      "<chat_id>",
                      "Filter events to a single chat ID",
                      {},
                  },
                  OptionSpec{
                      "-t",
                      "--type",
                      "<types>",
                      "Filter event types: message, edit, delete, reaction, "
                      "story, chat, all (default: all)",
                      {
                          "message",
                          "edit",
                          "delete",
                          "reaction",
                          "story",
                          "chat",
                          "all",
                      },
                  },
                  OptionSpec{
                      "",
                      "--exec",
                      "<cmd>",
                      "Spawn command per event (JSON on stdin, GRM_* env "
                      "vars, no shell)",
                      {},
                  },
                  OptionSpec{
                      "-n",
                      "--limit",
                      "<N>",
                      "Stop after emitting N events",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--timeout",
                      "<sec>",
                      "Stop after <sec> seconds",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show watch help message", {}},
              },
          },
      },
      {},
  };
}

CommandSpec get_chat_spec() {
  return CommandSpec{
      "chat",
      "Manage Telegram chats, groups, and channels",
      {
          SubcommandSpec{
              "ls",
              "[-n|--limit <N>] [-S|--since <time>] [-U|--until <time>] "
              "[-f|--filter <pattern>] [--sender <pattern>] "
              "[-F|--folder <id>] [--archived] [--unread] "
              "[--sort <asc|desc>] [-r|--reverse]",
              "List active conversations, groups, channels, and private chats",
              {
                  OptionSpec{
                      "-n",
                      "--limit",
                      "<N>",
                      "Maximum number of chats to display (default: 100)",
                      {},
                  },
                  OptionSpec{
                      "-S",
                      "--since",
                      "<time>",
                      "Filter chats active since duration (e.g. '1 day ago')",
                      {},
                  },
                  OptionSpec{
                      "-U",
                      "--until",
                      "<time>",
                      "Filter chats active at or before timestamp/duration",
                      {},
                  },
                  OptionSpec{
                      "-f",
                      "--filter",
                      "<pattern>",
                      "Filter chats by title or ID pattern",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--sender",
                      "<pattern>",
                      "Filter chats by sender/title pattern (alias for "
                      "--filter)",
                      {},
                  },
                  OptionSpec{
                      "-F",
                      "--folder",
                      "<id>",
                      "Filter chat listing to specific chat folder ID",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--archived",
                      "",
                      "List chats from the Archive chat list",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--unread",
                      "",
                      "Only show chats with unread messages",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--sort",
                      "<asc|desc>",
                      "Sort order (asc or desc)",
                      {"asc", "desc"},
                  },
                  OptionSpec{
                      "-r",
                      "--reverse",
                      "",
                      "Reverse chat display order",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show list help message", {}},
              },
          },
          SubcommandSpec{
              "create",
              "<group|channel> [--private|--public <username>] [--forum] "
              "[-d|--description \"<text>\"] \"<title>\"",
              "Create a new basic group, supergroup, or broadcast channel",
              {
                  OptionSpec{
                      "",
                      "--private",
                      "",
                      "Create as a private chat/channel",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--public",
                      "<username>",
                      "Create as a public supergroup/channel with username",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--forum",
                      "",
                      "Enable forum topics on created supergroup",
                      {},
                  },
                  OptionSpec{
                      "-d",
                      "--description",
                      "<text>",
                      "Initial group or channel description",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show create help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "info",
              "<chat_id>",
              "Display detailed chat or supergroup metadata",
              {OptionSpec{"-h", "--help", "", "Show info help message", {}}},
          },
          SubcommandSpec{
              "set-title",
              "<chat_id> \"<title>\"",
              "Update group or channel title",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show set-title help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "set-desc",
              "<chat_id> \"<description>\"",
              "Update group or channel description",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show set-desc help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "set-username",
              "[--clear] <chat_id> [<username>]",
              "Assign, change, or clear a supergroup or channel @username",
              {
                  OptionSpec{
                      "",
                      "--clear",
                      "",
                      "Clear the supergroup or channel public username",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show set-username help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "set-photo",
              "[--animation|--static] [--timestamp <sec>] [--previous <id>] "
              "[--custom-emoji-id <id>] [--sticker <set_id:sticker_id>] "
              "[--bg-color <hex>] [--suggest] [--clear|--delete] "
              "<chat_id|@username> [<file>]",
              "Set or clear photo for a group, supergroup, channel, or "
              "private chat",
              {
                  OptionSpec{
                      "",
                      "--animation",
                      "",
                      "Treat file as square MP4 chat photo animation",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--static",
                      "",
                      "Treat file as static JPEG chat photo",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--timestamp",
                      "<sec>",
                      "Main frame timestamp in seconds for animation",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--previous",
                      "<id>",
                      "Reuse one of your previous profile photo IDs",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--custom-emoji-id",
                      "<id>",
                      "Create avatar from custom emoji ID",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--sticker",
                      "<set:id>",
                      "Create avatar from sticker_set_id:sticker_id",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--bg-color",
                      "<hex>",
                      "RGB hex background color for sticker avatar (e.g. "
                      "#1E88E5)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--suggest",
                      "",
                      "Suggest photo to private chat user instead of setting "
                      "personal override",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--clear",
                      "",
                      "Remove chat photo or personal private-chat override",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--delete",
                      "",
                      "Alias for --clear",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show set-photo help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "get-photo",
              "[-o|--output <path>] [--small|--big] <chat_id|@username>",
              "Download the active avatar photo of a group, supergroup, "
              "channel, or private chat",
              {
                  OptionSpec{
                      "-o",
                      "--output",
                      "<path>",
                      "Destination file path or directory for downloaded photo",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--small",
                      "",
                      "Download the small chat photo thumbnail",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--big",
                      "",
                      "Download the full-resolution or big chat photo",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show get-photo help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "rm-photo",
              "<chat_id|@username>",
              "Remove chat photo or clear private-chat personal photo override",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show rm-photo help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "pin",
              "<chat_id>",
              "Pin chat to top of chat list",
              {OptionSpec{"-h", "--help", "", "Show pin help message", {}}},
          },
          SubcommandSpec{
              "unpin",
              "<chat_id>",
              "Unpin chat from chat list",
              {OptionSpec{"-h", "--help", "", "Show unpin help message", {}}},
          },
          SubcommandSpec{
              "delete",
              "[--revoke] <chat_id>",
              "Delete chat history or leave group/channel",
              {
                  OptionSpec{
                      "",
                      "--revoke",
                      "",
                      "Delete chat history for all participants",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show delete help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "leave",
              "<chat_id>",
              "Leave a group, supergroup, or channel",
              {OptionSpec{"-h", "--help", "", "Show leave help message", {}}},
          },
          SubcommandSpec{
              "archive",
              "<chat_id>",
              "Move chat to Archive chat list",
              {OptionSpec{"-h", "--help", "", "Show archive help message", {}}},
          },
          SubcommandSpec{
              "unarchive",
              "<chat_id>",
              "Restore chat from Archive to Main chat list",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show unarchive help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "mute",
              "[--for|--duration <duration>] <chat_id>",
              "Mute chat notifications",
              {
                  OptionSpec{
                      "",
                      "--for",
                      "<duration>",
                      "Mute duration (e.g. 1h, 8h, 7d; default forever)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--duration",
                      "<duration>",
                      "Mute duration (alias for --for)",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show mute help message", {}},
              },
          },
          SubcommandSpec{
              "unmute",
              "<chat_id>",
              "Unmute chat notifications",
              {OptionSpec{"-h", "--help", "", "Show unmute help message", {}}},
          },
          SubcommandSpec{
              "unread",
              "[--clear|--read|--unread] <chat_id>",
              "Toggle marked-as-unread status on chat",
              {
                  OptionSpec{
                      "",
                      "--clear",
                      "",
                      "Mark chat as read instead of unread",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--read",
                      "",
                      "Mark chat as read (alias for --clear)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--unread",
                      "",
                      "Explicitly mark chat as unread",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show unread help message",
                      {},
                  },
              },
          },
      },
      {},
  };
}

CommandSpec get_msg_spec() {
  return CommandSpec{
      "msg",
      "Inspect, send, edit, search, pin, and export messages",
      {
          SubcommandSpec{
              "ls",
              "[-t|--topic <id>] [-n|--limit <N>] [-S|--since <time>] "
              "[-U|--until <time>] [-f|--filter <pattern>] [--sender "
              "<pattern>] "
              "[--has-media] [--unread] [--sort <asc|desc>] [-r|--reverse] "
              "<chat_id>",
              "List recent messages from chat or topic thread",
              {
                  OptionSpec{
                      "-t",
                      "--topic",
                      "<id>",
                      "Target specific forum topic thread ID",
                      {},
                  },
                  OptionSpec{
                      "-n",
                      "--limit",
                      "<N>",
                      "Maximum messages to fetch (default: 20)",
                      {},
                  },
                  OptionSpec{
                      "-S",
                      "--since",
                      "<time>",
                      "Filter messages since duration or ISO date",
                      {},
                  },
                  OptionSpec{
                      "-U",
                      "--until",
                      "<time>",
                      "Filter messages at or before duration or ISO date",
                      {},
                  },
                  OptionSpec{
                      "-f",
                      "--filter",
                      "<pattern>",
                      "Filter messages by regex pattern filter",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--sender",
                      "<pattern>",
                      "Filter messages by sender/pattern (alias for --filter)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--has-media",
                      "",
                      "Only show messages with attachments or media",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--unread",
                      "",
                      "Only show unread messages",
                      {},
                  },
                  OptionSpec{
                      "-r",
                      "--reverse",
                      "",
                      "Display messages in reverse chronological order",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--sort",
                      "<asc|desc>",
                      "Sort order (asc or desc)",
                      {"asc", "desc"},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show message list help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "send",
              "[-a|-A|--attach <file>] [-m|--media] [-T|--type <kind>] "
              "[-C|--caption \"<text>\"] [--parse-mode <mode>] [--stdin] "
              "[--batch] [-t|--topic <id>] [-r|--reply-to <id>] [--silent] "
              "[--protect] [--spoiler] [--ttl <sec>] [--once] "
              "[--caption-above] [--schedule <time>] <chat_id> "
              "[\"<message>\"|-]",
              "Send text message, file attachment(s), or media album",
              {
                  OptionSpec{
                      "-a, -A",
                      "--attach",
                      "<file>",
                      "Attach file or document path to message",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--attachment",
                      "<file>",
                      "Attach file or document path (alias for --attach)",
                      {},
                  },
                  OptionSpec{
                      "-m",
                      "--media",
                      "",
                      "Send attachment as inline visual media",
                      {},
                  },
                  OptionSpec{
                      "-T",
                      "--type",
                      "<kind>",
                      "Explicit media kind (auto, photo, video, audio, voice, "
                      "video_note, animation, sticker, document)",
                      {
                          "auto",
                          "photo",
                          "video",
                          "audio",
                          "voice",
                          "video_note",
                          "animation",
                          "sticker",
                          "document",
                      },
                  },
                  OptionSpec{
                      "",
                      "--media-type",
                      "<kind>",
                      "Explicit media kind (alias for --type)",
                      {
                          "auto",
                          "photo",
                          "video",
                          "audio",
                          "voice",
                          "video_note",
                          "animation",
                          "sticker",
                          "document",
                      },
                  },
                  OptionSpec{
                      "-C",
                      "--caption",
                      "<text>",
                      "Set caption for file attachment",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--parse-mode",
                      "<mode>",
                      "Text parser mode (markdown, markdownv2, html, plain)",
                      {"markdown", "markdownv2", "html", "plain"},
                  },
                  OptionSpec{
                      "",
                      "--stdin",
                      "",
                      "Read message body from stdin",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--batch",
                      "",
                      "Read NDJSON batch send items from stdin",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--silent",
                      "",
                      "Send without notification sound",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--protect",
                      "",
                      "Protect message from forwarding/saving",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--spoiler",
                      "",
                      "Mark photo/video as spoiler",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--ttl",
                      "<sec>",
                      "Self-destruct timer in seconds",
                      {},
                  },
                  OptionSpec{"", "--once", "", "View-once media", {}},
                  OptionSpec{
                      "",
                      "--caption-above",
                      "",
                      "Render caption above media",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--schedule",
                      "<time>",
                      "Schedule send time (ISO, duration, or online)",
                      {},
                  },
                  OptionSpec{
                      "-t",
                      "--topic",
                      "<id>",
                      "Target specific forum topic thread ID",
                      {},
                  },
                  OptionSpec{
                      "-r",
                      "--reply-to",
                      "<id>",
                      "Reply to specific message ID in chat",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show send help message", {}},
              },
          },
          SubcommandSpec{
              "forward",
              "[-f|--from <chat_id>] [--to <chat_id>] [-t|--topic <id>] "
              "[-c|--copy] [--remove-caption] [--silent] [--schedule <time>] "
              "[<source_chat_id>] <target_chat_id> <message_ids...>",
              "Forward one or more messages to another chat or topic",
              {
                  OptionSpec{
                      "-f",
                      "--from",
                      "<chat_id>",
                      "Source chat ID (if omitted, first positional arg is "
                      "used)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--to",
                      "<chat_id>",
                      "Target destination chat ID",
                      {},
                  },
                  OptionSpec{
                      "-t",
                      "--topic",
                      "<id>",
                      "Target forum topic thread ID in destination chat",
                      {},
                  },
                  OptionSpec{
                      "-c",
                      "--copy",
                      "",
                      "Copy message content without reference to original "
                      "sender",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--remove-caption",
                      "",
                      "Remove media caption when copying message",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--silent",
                      "",
                      "Forward silently without notification sound",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--schedule",
                      "<time>",
                      "Schedule forward time (ISO, duration, or when-online)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show forward help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "info",
              "<chat_id> <message_id>",
              "View message details and metadata",
              {OptionSpec{"-h", "--help", "", "Show info help message", {}}},
          },
          SubcommandSpec{
              "edit",
              "[-C|--caption \"<text>\"] [--media <file>] [-T|--type <kind>] "
              "[--parse-mode <mode>] [--schedule <time>] [--caption-above] "
              "[--spoiler] [--ttl <sec>] [--once] [--stdin] <chat_id> "
              "<message_id> [\"<new_text>\"|-]",
              "Edit message text, caption, media, or scheduled send time",
              {
                  OptionSpec{
                      "-C",
                      "--caption",
                      "<text>",
                      "Set or replace media caption text",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--media",
                      "<file>",
                      "Replace attached media file",
                      {},
                  },
                  OptionSpec{
                      "-T",
                      "--type",
                      "<kind>",
                      "Explicit media kind (auto, photo, video, audio, "
                      "animation, document)",
                      {
                          "auto",
                          "photo",
                          "video",
                          "audio",
                          "animation",
                          "document",
                      },
                  },
                  OptionSpec{
                      "",
                      "--media-type",
                      "<kind>",
                      "Explicit media kind (alias for --type)",
                      {
                          "auto",
                          "photo",
                          "video",
                          "audio",
                          "animation",
                          "document",
                      },
                  },
                  OptionSpec{
                      "",
                      "--parse-mode",
                      "<mode>",
                      "Text parser mode (markdown, markdownv2, html, plain)",
                      {"markdown", "markdownv2", "html", "plain"},
                  },
                  OptionSpec{
                      "",
                      "--schedule",
                      "<time>",
                      "Reschedule message (ISO, duration, when-online, or now)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--caption-above",
                      "",
                      "Render caption above media",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--spoiler",
                      "",
                      "Mark replacement photo/video as spoiler",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--ttl",
                      "<sec>",
                      "Self-destruct timer in seconds",
                      {},
                  },
                  OptionSpec{"", "--once", "", "View-once media", {}},
                  OptionSpec{
                      "",
                      "--stdin",
                      "",
                      "Read new text or caption from stdin",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show edit help message", {}},
              },
          },
          SubcommandSpec{
              "search",
              "[-t|--topic <id>] [-q|--query \"<query>\"] [-S|--since "
              "<duration|date>] [-f|--filter <pattern>] [--sender <name|id>] "
              "[-n|--limit <N>] <chat_id>",
              "Search chat history using query pattern filter",
              {
                  OptionSpec{
                      "-q",
                      "--query",
                      "<query>",
                      "Search query substring or regex pattern",
                      {},
                  },
                  OptionSpec{
                      "-t",
                      "--topic",
                      "<id>",
                      "Target specific forum topic thread ID",
                      {},
                  },
                  OptionSpec{
                      "-S",
                      "--since",
                      "<duration|date>",
                      "Filter messages from date/duration (e.g. 24h, "
                      "2026-08-01)",
                      {},
                  },
                  OptionSpec{
                      "-f",
                      "--filter",
                      "<pattern>",
                      "Filter matched messages by sender name/ID or pattern",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--sender",
                      "<name|id>",
                      "Filter messages by sender name, @username, or user ID",
                      {},
                  },
                  OptionSpec{
                      "-n",
                      "--limit",
                      "<N>",
                      "Maximum search results to return",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show search help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "export",
              "[-f|--format csv|json|jsonl|ndjson|markdown|html|txt] "
              "[-o|--output <file>] [-t|--topic <id>] [-n|--limit <N>] "
              "[-S|--since <time>] [-U|--until <time>] [-F|--filter <pattern>] "
              "[--sender <pattern>] [--with-media <dir>] [-r|--reverse] "
              "<chat_id>",
              "Export chat history to CSV, JSON, JSONL, Markdown, HTML, or "
              "plain text",
              {
                  OptionSpec{
                      "-f",
                      "--format",
                      "<fmt>",
                      "Export format: csv, json, jsonl, ndjson, markdown, "
                      "html, or txt (default: json)",
                      {
                          "csv",
                          "json",
                          "jsonl",
                          "ndjson",
                          "markdown",
                          "html",
                          "txt",
                      },
                  },
                  OptionSpec{
                      "-o",
                      "--output",
                      "<file>",
                      "Destination export filepath",
                      {},
                  },
                  OptionSpec{
                      "-t",
                      "--topic",
                      "<id>",
                      "Target specific forum topic thread ID",
                      {},
                  },
                  OptionSpec{
                      "-n",
                      "--limit",
                      "<N>",
                      "Maximum messages to export",
                      {},
                  },
                  OptionSpec{
                      "-S",
                      "--since",
                      "<time>",
                      "Export messages at or after timestamp/duration",
                      {},
                  },
                  OptionSpec{
                      "-U",
                      "--until",
                      "<time>",
                      "Export messages at or before timestamp/duration",
                      {},
                  },
                  OptionSpec{
                      "-F",
                      "--filter",
                      "<pattern>",
                      "Filter messages by text or sender pattern (regex)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--sender",
                      "<pattern>",
                      "Filter messages by sender name, @username, or ID",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--with-media",
                      "<dir>",
                      "Download media attachments into <dir> and link paths",
                      {},
                  },
                  OptionSpec{
                      "-r",
                      "--reverse",
                      "",
                      "Export messages in reverse chronological order",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show export help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "tail",
              "[-c|--chat <id>] [-t|--type <types>] [--exec <cmd>] "
              "[-n|--limit <N>] [--timeout <sec>] [<chat_id>]",
              "Stream live message and chat events (alias for grm watch)",
              {
                  OptionSpec{
                      "-c",
                      "--chat",
                      "<chat_id>",
                      "Filter events to a single chat ID",
                      {},
                  },
                  OptionSpec{
                      "-t",
                      "--type",
                      "<types>",
                      "Filter event types: message, edit, delete, reaction, "
                      "story, chat, all (default: all)",
                      {
                          "message",
                          "edit",
                          "delete",
                          "reaction",
                          "story",
                          "chat",
                          "all",
                      },
                  },
                  OptionSpec{
                      "",
                      "--exec",
                      "<cmd>",
                      "Spawn command per event (JSON on stdin, GRM_* env "
                      "vars, no shell)",
                      {},
                  },
                  OptionSpec{
                      "-n",
                      "--limit",
                      "<N>",
                      "Stop after emitting N events",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--timeout",
                      "<sec>",
                      "Stop after <sec> seconds",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show tail help message", {}},
              },
          },
          SubcommandSpec{
              "pin",
              "[--silent] [--only-for-self] <chat_id> <message_id>",
              "Pin message in chat",
              {
                  OptionSpec{
                      "",
                      "--silent",
                      "",
                      "Pin without sending notification",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--only-for-self",
                      "",
                      "Pin message only for current user in private chats",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--self",
                      "",
                      "Pin message only for current user (alias for "
                      "--only-for-self)",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show pin help message", {}},
              },
          },
          SubcommandSpec{
              "unpin",
              "[-a|--all] <chat_id> [<message_ids...>]",
              "Unpin message(s) or unpin all pinned messages in chat",
              {
                  OptionSpec{
                      "-a",
                      "--all",
                      "",
                      "Unpin all pinned messages in chat",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show unpin help message", {}},
              },
          },
          SubcommandSpec{
              "delete",
              "[-e|--for-everyone] <chat_id> <message_ids...>",
              "Delete message(s) from chat",
              {
                  OptionSpec{
                      "-e",
                      "--for-everyone",
                      "",
                      "Delete message for all members",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show delete help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "react",
              "[--remove] [--big] [--custom-emoji <id>] <chat_id> <message_id> "
              "[<emoji>]",
              "Add or remove an emoji or custom emoji reaction on a message",
              {
                  OptionSpec{
                      "",
                      "--remove",
                      "",
                      "Remove reaction instead of adding",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--big",
                      "",
                      "Send big reaction animation",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--custom-emoji",
                      "<id>",
                      "Custom emoji ID for premium/custom emoji reaction",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show react help message", {}},
              },
          },
          SubcommandSpec{
              "reactions",
              "[-n|--limit <N>] [--emoji <emoji>] [--offset <token>] "
              "<chat_id> <message_id>",
              "List added reactions on a message",
              {
                  OptionSpec{
                      "-n",
                      "--limit",
                      "<N>",
                      "Maximum reactions to fetch",
                      {},
                  },
                  OptionSpec{"", "--emoji", "<emoji>", "Filter by emoji", {}},
                  OptionSpec{
                      "",
                      "--offset",
                      "<token>",
                      "Pagination offset token for additional reactions",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show reactions help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "scheduled",
              "<chat_id>",
              "List scheduled messages in a chat",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show scheduled help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "read",
              "<chat_id> <message_ids...>",
              "Mark specific messages in chat as read",
              {OptionSpec{"-h", "--help", "", "Show read help message", {}}},
          },
          SubcommandSpec{
              "draft",
              "[-t|--topic <id>] [-r|--reply-to <id>] [--parse-mode <mode>] "
              "[--stdin] [--clear] <chat_id> [\"<text>\"|-]",
              "Set or clear a synchronized chat/topic message draft",
              {
                  OptionSpec{
                      "-t",
                      "--topic",
                      "<id>",
                      "Target forum topic ID",
                      {},
                  },
                  OptionSpec{
                      "-r",
                      "--reply-to",
                      "<id>",
                      "Reply to specific message ID in draft",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--parse-mode",
                      "<mode>",
                      "Text parser mode (markdown, markdownv2, html, plain)",
                      {"markdown", "markdownv2", "html", "plain"},
                  },
                  OptionSpec{
                      "",
                      "--stdin",
                      "",
                      "Read draft message text from stdin",
                      {},
                  },
                  OptionSpec{"", "--clear", "", "Clear existing draft", {}},
                  OptionSpec{"-h", "--help", "", "Show draft help message", {}},
              },
          },
          SubcommandSpec{
              "link",
              "[--thread] [-t|--topic <id>] [--album] <chat_id> <message_id>",
              "Generate an HTTPS permalink for a message",
              {
                  OptionSpec{
                      "",
                      "--thread",
                      "",
                      "Link inside message thread",
                      {},
                  },
                  OptionSpec{
                      "-t",
                      "--topic",
                      "<id>",
                      "Target forum topic thread ID (implies thread link)",
                      {},
                  },
                  OptionSpec{"", "--album", "", "Link full media album", {}},
                  OptionSpec{"-h", "--help", "", "Show link help message", {}},
              },
          },
      },
      {},
  };
}

CommandSpec get_topic_spec() {
  return CommandSpec{
      "topic",
      "Manage supergroup forum topics",
      {
          SubcommandSpec{
              "ls",
              "[-n|--limit <N>] [-S|--since <duration|date>] "
              "[-U|--until <duration|date>] [-f|--filter <pattern>] "
              "[--unread] [--sort <asc|desc>] [-r|--reverse] <supergroup_id>",
              "List forum topics in supergroup",
              {
                  OptionSpec{
                      "-n",
                      "--limit",
                      "<N>",
                      "Maximum topics to display (default: 100)",
                      {},
                  },
                  OptionSpec{
                      "-S",
                      "--since",
                      "<duration|date>",
                      "Filter topics active since duration or date",
                      {},
                  },
                  OptionSpec{
                      "-U",
                      "--until",
                      "<duration|date>",
                      "Filter topics active at or before duration or date",
                      {},
                  },
                  OptionSpec{
                      "-f",
                      "--filter",
                      "<pattern>",
                      "Filter topics by title pattern or regex",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--unread",
                      "",
                      "Only show topics with unread messages",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--sort",
                      "<asc|desc>",
                      "Sort order (asc or desc)",
                      {"asc", "desc"},
                  },
                  OptionSpec{
                      "-r",
                      "--reverse",
                      "",
                      "Reverse topic display order",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show topic list help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "create",
              "[-e|--emoji|--icon <id>] [--icon-color <color>] <supergroup_id> "
              "\"<name>\"",
              "Create a new forum topic in supergroup",
              {
                  OptionSpec{
                      "-e",
                      "--emoji",
                      "<id>",
                      "Custom Telegram emoji icon ID",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--icon",
                      "<id>",
                      "Custom Telegram emoji icon ID (alias for --emoji)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--icon-color",
                      "<color>",
                      "RGB icon color (e.g. 0x6FB9F0)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show create topic help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "info",
              "<supergroup_id> <topic_id>",
              "View topic metadata and settings",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show topic info help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "edit",
              "[-e|--emoji|--icon <id>] [--name \"<name>\"] <supergroup_id> "
              "<topic_id> [\"<new_name>\"]",
              "Edit topic title or icon",
              {
                  OptionSpec{
                      "-e",
                      "--emoji",
                      "<id>",
                      "Custom Telegram emoji icon ID",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--icon",
                      "<id>",
                      "Custom Telegram emoji icon ID (alias for --emoji)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--name",
                      "<name>",
                      "New forum topic title (or pass as trailing argument)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show edit topic help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "close",
              "<supergroup_id> <topic_id>",
              "Close forum topic thread",
              {OptionSpec{"-h", "--help", "", "Show close help message", {}}},
          },
          SubcommandSpec{
              "reopen",
              "<supergroup_id> <topic_id>",
              "Reopen closed forum topic thread",
              {OptionSpec{"-h", "--help", "", "Show reopen help message", {}}},
          },
          SubcommandSpec{
              "pin",
              "<supergroup_id> <topic_id>",
              "Pin topic to top of topic list",
              {OptionSpec{"-h", "--help", "", "Show pin help message", {}}},
          },
          SubcommandSpec{
              "unpin",
              "<supergroup_id> <topic_id>",
              "Unpin topic from topic list",
              {OptionSpec{"-h", "--help", "", "Show unpin help message", {}}},
          },
          SubcommandSpec{
              "delete",
              "<supergroup_id> <topic_id>",
              "Delete topic and message thread history",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show delete topic help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "link",
              "<supergroup_id> <topic_id>",
              "Generate an HTTPS permalink for a forum topic",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show link topic help message",
                      {},
                  },
              },
          },
      },
      {},
  };
}

CommandSpec get_file_spec() {
  return CommandSpec{
      "file",
      "Inspect, upload, and download attachments and media files",
      {
          SubcommandSpec{
              "get",
              "[-a|-A|--all] [-o|--output <dir|file>] [-t|--topic <id>] "
              "[-n|--limit <N>] "
              "[--type photo|video|doc|audio|voice|animation|sticker|"
              "video_note|all] <chat_id> [<message_ids...>]",
              "Download media and file attachments from chats and topics",
              {
                  OptionSpec{
                      "-a",
                      "--all",
                      "",
                      "Bulk download all attachment files in chat or topic",
                      {},
                  },
                  OptionSpec{
                      "-A",
                      "",
                      "",
                      "Bulk download all attachment files in chat or topic "
                      "(alias for -a)",
                      {},
                  },
                  OptionSpec{
                      "-o",
                      "--output",
                      "<dir|file>",
                      "Destination output directory or filepath",
                      {},
                  },
                  OptionSpec{
                      "-t",
                      "--topic",
                      "<id>",
                      "Target specific forum topic thread ID",
                      {},
                  },
                  OptionSpec{
                      "-n",
                      "--limit",
                      "<N>",
                      "Maximum messages to fetch or search",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--type",
                      "<type>",
                      "Filter media type for bulk download (photo, image, "
                      "video, doc, document, audio, voice, animation, gif, "
                      "sticker, video_note, all)",
                      {
                          "photo",
                          "image",
                          "video",
                          "doc",
                          "document",
                          "audio",
                          "voice",
                          "animation",
                          "gif",
                          "sticker",
                          "video_note",
                          "all",
                      },
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show file get help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "info",
              "<file_id> | <chat_id> <message_id>",
              "Inspect TDLib file metadata and local/remote download state",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show file info help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "upload",
              "[-m|--media] [-T|--type <kind>] [-C|--caption \"<text>\"] "
              "[-t|--topic <id>] [-r|--reply-to <id>] [--parse-mode <mode>] "
              "[--spoiler] [--ttl <sec>] [--once] [--caption-above] "
              "[--silent] [--protect] <chat_id> <file...>",
              "Upload file(s) or media album to a chat or topic",
              {
                  OptionSpec{
                      "-m",
                      "--media",
                      "",
                      "Send file(s) as inline visual media",
                      {},
                  },
                  OptionSpec{
                      "-T",
                      "--type",
                      "<kind>",
                      "Media kind (auto, photo, video, audio, voice, "
                      "video_note, animation, sticker, document)",
                      {
                          "auto",
                          "photo",
                          "video",
                          "audio",
                          "voice",
                          "video_note",
                          "animation",
                          "sticker",
                          "document",
                      },
                  },
                  OptionSpec{
                      "",
                      "--media-type",
                      "<kind>",
                      "Media kind (alias for --type)",
                      {
                          "auto",
                          "photo",
                          "video",
                          "audio",
                          "voice",
                          "video_note",
                          "animation",
                          "sticker",
                          "document",
                      },
                  },
                  OptionSpec{
                      "-C",
                      "--caption",
                      "<text>",
                      "Attachment caption",
                      {},
                  },
                  OptionSpec{"-t", "--topic", "<id>", "Forum topic ID", {}},
                  OptionSpec{
                      "-r",
                      "--reply-to",
                      "<id>",
                      "Reply to specific message ID in chat",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--parse-mode",
                      "<mode>",
                      "Caption parser mode (markdown, markdownv2, html, plain)",
                      {"markdown", "markdownv2", "html", "plain"},
                  },
                  OptionSpec{
                      "",
                      "--spoiler",
                      "",
                      "Mark uploaded photo/video as spoiler",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--ttl",
                      "<sec>",
                      "Self-destruct timer in seconds",
                      {},
                  },
                  OptionSpec{"", "--once", "", "View-once media", {}},
                  OptionSpec{
                      "",
                      "--caption-above",
                      "",
                      "Render caption above media",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--silent",
                      "",
                      "Upload silently without notification sound",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--protect",
                      "",
                      "Protect uploaded media from forwarding/saving",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show file upload help message",
                      {},
                  },
              },
          },
      },
      {},
  };
}

CommandSpec get_folder_spec() {
  return CommandSpec{
      "folder",
      "Manage Telegram chat folders and organization filters",
      {
          SubcommandSpec{
              "ls",
              "[-v|--verbose]",
              "List all configured chat folders and organization filters",
              {
                  OptionSpec{
                      "-v",
                      "--verbose",
                      "",
                      "Display verbose folder details and chat ID lists",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show folder list help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "create",
              "<title> [options...]",
              "Create a new chat folder filter",
              {
                  OptionSpec{
                      "-g",
                      "--include-groups",
                      "",
                      "Include group chats in folder",
                      {},
                  },
                  OptionSpec{
                      "-c",
                      "--include-channels",
                      "",
                      "Include channels in folder",
                      {},
                  },
                  OptionSpec{
                      "-b",
                      "--include-bots",
                      "",
                      "Include bots in folder",
                      {},
                  },
                  OptionSpec{
                      "-C",
                      "--include-contacts",
                      "",
                      "Include contacts in folder",
                      {},
                  },
                  OptionSpec{
                      "-N",
                      "--include-non-contacts",
                      "",
                      "Include non-contacts in folder",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--exclude-muted",
                      "",
                      "Exclude muted chats",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--exclude-read",
                      "",
                      "Exclude read chats",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--exclude-archived",
                      "",
                      "Exclude archived chats",
                      {},
                  },
                  OptionSpec{
                      "-i",
                      "--include-chats",
                      "<ids...>",
                      "Comma-separated chat IDs to include",
                      {},
                  },
                  OptionSpec{
                      "-p",
                      "--pinned-chats",
                      "<ids...>",
                      "Comma-separated chat IDs to pin",
                      {},
                  },
                  OptionSpec{
                      "-e",
                      "--exclude-chats",
                      "<ids...>",
                      "Comma-separated chat IDs to exclude",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--icon",
                      "<name>",
                      "Folder icon name (e.g. All, Custom, Unread, Bots)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--color",
                      "<-1..6>",
                      "Folder color tag ID (-1 to disable, or 0..6)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--color-id",
                      "<-1..6>",
                      "Folder color tag ID (alias for --color)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--shareable",
                      "",
                      "Enable folder invite links (make folder shareable)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--is-shareable",
                      "",
                      "Enable folder invite links (alias for --shareable)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show folder create help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "edit",
              "<folder_id> [options...]",
              "Modify an existing chat folder title, filters, or chats",
              {
                  OptionSpec{
                      "-t",
                      "--title",
                      "<title>",
                      "Update folder title",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--icon",
                      "<name>",
                      "Update folder icon name",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--color",
                      "<-1..6>",
                      "Update folder color tag ID (-1..6)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--color-id",
                      "<-1..6>",
                      "Update folder color tag ID (alias for --color)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--shareable",
                      "",
                      "Enable folder invite links",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--is-shareable",
                      "",
                      "Enable folder invite links (alias for --shareable)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--no-shareable",
                      "",
                      "Disable folder invite links",
                      {},
                  },
                  OptionSpec{
                      "-a",
                      "--add-chat",
                      "<id>",
                      "Add chat ID to included list",
                      {},
                  },
                  OptionSpec{
                      "-r",
                      "--remove-chat",
                      "<id>",
                      "Remove chat ID from included list",
                      {},
                  },
                  OptionSpec{
                      "-P",
                      "--pin-chat",
                      "<id>",
                      "Pin chat ID in folder",
                      {},
                  },
                  OptionSpec{
                      "-U",
                      "--unpin-chat",
                      "<id>",
                      "Unpin chat ID in folder",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--add-excluded-chat",
                      "<id>",
                      "Add chat ID to excluded list",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--remove-excluded-chat",
                      "<id>",
                      "Remove chat ID from excluded list",
                      {},
                  },
                  OptionSpec{
                      "-i",
                      "--include-chats",
                      "<ids...>",
                      "Replace included chat IDs (comma-separated)",
                      {},
                  },
                  OptionSpec{
                      "-p",
                      "--pinned-chats",
                      "<ids...>",
                      "Replace pinned chat IDs (comma-separated)",
                      {},
                  },
                  OptionSpec{
                      "-e",
                      "--exclude-chats",
                      "<ids...>",
                      "Replace excluded chat IDs (comma-separated)",
                      {},
                  },
                  OptionSpec{
                      "-g",
                      "--include-groups",
                      "",
                      "Toggle including group chats (=true|false supported)",
                      {},
                  },
                  OptionSpec{
                      "-c",
                      "--include-channels",
                      "",
                      "Toggle including channels (=true|false supported)",
                      {},
                  },
                  OptionSpec{
                      "-b",
                      "--include-bots",
                      "",
                      "Toggle including bots (=true|false supported)",
                      {},
                  },
                  OptionSpec{
                      "-C",
                      "--include-contacts",
                      "",
                      "Toggle including contacts (=true|false supported)",
                      {},
                  },
                  OptionSpec{
                      "-N",
                      "--include-non-contacts",
                      "",
                      "Toggle including non-contacts (=true|false supported)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--exclude-muted",
                      "",
                      "Toggle excluding muted chats (=true|false supported)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--exclude-read",
                      "",
                      "Toggle excluding read chats (=true|false supported)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--exclude-archived",
                      "",
                      "Toggle excluding archived chats (=true|false supported)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show folder edit help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "delete",
              "<folder_id>",
              "Remove a chat folder filter by ID",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show folder delete help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "info",
              "<folder_id>",
              "Display detailed metadata and chat lists for a folder",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show folder info help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "invite",
              "[ls|create|delete] [--create|--delete <link>] "
              "[-N|--name \"<label>\"] [-c|--chats <csv>] [--link <url>] "
              "<folder_id>",
              "List, create, or delete shareable chat folder invite links",
              {
                  OptionSpec{
                      "",
                      "--create",
                      "",
                      "Create a new invite link",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--delete",
                      "<link>",
                      "Delete an existing invite link URL",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--link",
                      "<url>",
                      "Invite link URL for delete action",
                      {},
                  },
                  OptionSpec{"-N", "--name", "<label>", "Invite link name", {}},
                  OptionSpec{
                      "-c",
                      "--chats",
                      "<csv>",
                      "Comma-separated chat IDs to include",
                      {},
                  },
                  OptionSpec{"-h", "--help", "", "Show folder invite help", {}},
              },
          },
      },
      {},
  };
}

CommandSpec get_search_spec() {
  CommandSpec spec;
  spec.name = "search";
  spec.description = "Universal cross-domain search across chats, supergroups, "
                     "channels, users, messages, and files";
  spec.global_options = {
      {
          "-t",
          "--type",
          "<kind>",
          "Filter chat type: all, bot, or channel",
          {"all", "bot", "channel"},
      },
      {
          "",
          "--stream",
          "",
          "Stream matching results progressively as they resolve",
          {},
      },
      {
          "-n",
          "--limit",
          "<count>",
          "Maximum search results per domain (default: 10)",
          {},
      },
      {
          "-o",
          "--offset",
          "<count>",
          "Offset starting result index (default: 0)",
          {},
      },
      {"-v", "--verbose", "", "Show verbose search metadata", {}},
  };
  spec.subcommands = {
      {
          "chats",
          "<query> [-t|--type <all|bot|channel>] [-n|--limit <count>] "
          "[-o|--offset <count>] [--stream] [-v|--verbose]",
          "Search public and private chats, supergroups, and channels",
          {
              {
                  "-t",
                  "--type",
                  "<kind>",
                  "Filter chat type: all, bot, or channel",
                  {"all", "bot", "channel"},
              },
              {
                  "",
                  "--stream",
                  "",
                  "Stream matching results progressively",
                  {},
              },
              {
                  "-n",
                  "--limit",
                  "<count>",
                  "Maximum search results (default: 20)",
                  {},
              },
              {
                  "-o",
                  "--offset",
                  "<count>",
                  "Offset starting result index (default: 0)",
                  {},
              },
              {"-v", "--verbose", "", "Show verbose search metadata", {}},
              {"-h", "--help", "", "Show search chats help message", {}},
          },
      },
      {
          "supergroups",
          "<query> [-n|--limit <count>] [-o|--offset <count>] [--stream] "
          "[-v|--verbose]",
          "Search supergroups specifically (including forum supergroups)",
          {
              {
                  "",
                  "--stream",
                  "",
                  "Stream matching results progressively",
                  {},
              },
              {
                  "-n",
                  "--limit",
                  "<count>",
                  "Maximum search results (default: 20)",
                  {},
              },
              {
                  "-o",
                  "--offset",
                  "<count>",
                  "Offset starting result index (default: 0)",
                  {},
              },
              {"-v", "--verbose", "", "Show verbose search metadata", {}},
              {"-h", "--help", "", "Show search supergroups help message", {}},
          },
      },
      {
          "channels",
          "<query> [-n|--limit <count>] [-o|--offset <count>] [--stream] "
          "[-v|--verbose]",
          "Search broadcast channels specifically",
          {
              {
                  "",
                  "--stream",
                  "",
                  "Stream matching results progressively",
                  {},
              },
              {
                  "-n",
                  "--limit",
                  "<count>",
                  "Maximum search results (default: 20)",
                  {},
              },
              {
                  "-o",
                  "--offset",
                  "<count>",
                  "Offset starting result index (default: 0)",
                  {},
              },
              {"-v", "--verbose", "", "Show verbose search metadata", {}},
              {"-h", "--help", "", "Show search channels help message", {}},
          },
      },
      {
          "msgs",
          "<query> [-c|--chat <chat_id>] [--topic <id>] [-t|--type <kind>] "
          "[-S|--since <time>] [-U|--until <time>] "
          "[--chat-list <main|archive>] "
          "[--chat-type <private|group|channel|community>] [--stream] "
          "[-n|--limit <count>] [-o|--offset <count>] [-v|--verbose]",
          "Search message history across all chats or scoped to a target chat",
          {
              {
                  "-c",
                  "--chat",
                  "<chat_id>",
                  "Restrict message search to target chat",
                  {},
              },
              {
                  "",
                  "--topic",
                  "<id>",
                  "Restrict search to forum topic thread (requires -c|--chat)",
                  {},
              },
              {
                  "-t",
                  "--type",
                  "<kind>",
                  "Filter message content/status kind (e.g. all, photo, video, "
                  "doc, audio, voice, animation, poll, url, mention, pinned)",
                  {
                      "all",
                      "empty",
                      "doc",
                      "document",
                      "photo",
                      "image",
                      "video",
                      "audio",
                      "voice",
                      "voice_note",
                      "video_note",
                      "animation",
                      "gif",
                      "poll",
                      "url",
                      "chat_photo",
                      "photo_and_video",
                      "voice_and_video_note",
                      "mention",
                      "unread_mention",
                      "unread_reaction",
                      "unread_poll_vote",
                      "failed_to_send",
                      "failed",
                      "pinned",
                  },
              },
              {
                  "-S",
                  "--since",
                  "<time>",
                  "Filter messages from date/duration",
                  {},
              },
              {
                  "-U",
                  "--until",
                  "<time>",
                  "Filter messages up to date/duration",
                  {},
              },
              {
                  "",
                  "--chat-list",
                  "<list>",
                  "Scope global search to chat list (main or archive)",
                  {"main", "archive"},
              },
              {
                  "",
                  "--chat-type",
                  "<kind>",
                  "Scope global search by chat type (private, group, channel, "
                  "community)",
                  {"private", "group", "channel", "community"},
              },
              {
                  "",
                  "--stream",
                  "",
                  "Stream matching results progressively",
                  {},
              },
              {
                  "-n",
                  "--limit",
                  "<count>",
                  "Maximum search results (default: 20)",
                  {},
              },
              {
                  "-o",
                  "--offset",
                  "<count>",
                  "Offset starting result index (default: 0)",
                  {},
              },
              {"-v", "--verbose", "", "Show verbose search metadata", {}},
              {"-h", "--help", "", "Show search msgs help message", {}},
          },
      },
      {
          "users",
          "<query> [-n|--limit <count>] [-o|--offset <count>] [--stream] "
          "[-v|--verbose]",
          "Search contacts, DMs, and public user profiles",
          {
              {
                  "",
                  "--stream",
                  "",
                  "Stream matching results progressively",
                  {},
              },
              {
                  "-n",
                  "--limit",
                  "<count>",
                  "Maximum search results (default: 20)",
                  {},
              },
              {
                  "-o",
                  "--offset",
                  "<count>",
                  "Offset starting result index (default: 0)",
                  {},
              },
              {"-v", "--verbose", "", "Show verbose search metadata", {}},
              {"-h", "--help", "", "Show search users help message", {}},
          },
      },
      {
          "files",
          "<query> [-t|--type <doc|photo|video|audio|voice|video_note|"
          "animation|all>] [-c|--chat <chat_id>] [--topic <id>] "
          "[-S|--since <time>] [-U|--until <time>] "
          "[--chat-list <main|archive>] "
          "[--chat-type <private|group|channel|community>] [--stream] "
          "[-n|--limit <count>] [-o|--offset <count>] [-v|--verbose]",
          "Search file and media attachments",
          {
              {
                  "-t",
                  "--type",
                  "<type>",
                  "Filter attachment type (doc, document, photo, image, video, "
                  "audio, voice, video_note, animation, gif, all; default: "
                  "doc)",
                  {
                      "doc",
                      "document",
                      "photo",
                      "image",
                      "video",
                      "audio",
                      "voice",
                      "video_note",
                      "animation",
                      "gif",
                      "all",
                  },
              },
              {
                  "-c",
                  "--chat",
                  "<chat_id>",
                  "Restrict file search to target chat",
                  {},
              },
              {
                  "",
                  "--topic",
                  "<id>",
                  "Restrict file search to forum topic (requires -c|--chat)",
                  {},
              },
              {
                  "-S",
                  "--since",
                  "<time>",
                  "Filter files from date/duration",
                  {},
              },
              {
                  "-U",
                  "--until",
                  "<time>",
                  "Filter files up to date/duration",
                  {},
              },
              {
                  "",
                  "--chat-list",
                  "<list>",
                  "Scope global search to chat list (main or archive)",
                  {"main", "archive"},
              },
              {
                  "",
                  "--chat-type",
                  "<kind>",
                  "Scope global search by chat type (private, group, channel, "
                  "community)",
                  {"private", "group", "channel", "community"},
              },
              {
                  "",
                  "--stream",
                  "",
                  "Stream matching results progressively",
                  {},
              },
              {
                  "-n",
                  "--limit",
                  "<count>",
                  "Maximum search results (default: 20)",
                  {},
              },
              {
                  "-o",
                  "--offset",
                  "<count>",
                  "Offset starting result index (default: 0)",
                  {},
              },
              {"-v", "--verbose", "", "Show verbose search metadata", {}},
              {"-h", "--help", "", "Show search files help message", {}},
          },
      },
  };
  return spec;
}

CommandSpec get_story_spec() {
  return CommandSpec{
      "story",
      "Manage and publish Telegram Stories",
      {
          SubcommandSpec{
              "post",
              "[-p|--photo <path>|-v|--video <path>|-f|--file <path>] "
              "[-c|--caption <caption>] [--parse-mode <mode>] [--privacy "
              "everyone|contacts|close_friends] "
              "[--period <time>] [--pinned] [--protect] "
              "[-l|--link <url>] [-r|--reaction <emoji>] [-C|--chat <id>]",
              "Publish a new photo or video story with optional link/reaction "
              "stickers",
              {
                  OptionSpec{
                      "-f",
                      "--file",
                      "<path>",
                      "Path to photo image or video file to publish as story",
                      {},
                  },
                  OptionSpec{
                      "-p",
                      "--photo",
                      "<path>",
                      "Path to photo image file to publish as story",
                      {},
                  },
                  OptionSpec{
                      "-v",
                      "--video",
                      "<path>",
                      "Path to video file to publish as story",
                      {},
                  },
                  OptionSpec{
                      "-c",
                      "--caption",
                      "<caption>",
                      "Story caption (supports URLs and Markdown formatting)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--parse-mode",
                      "<mode>",
                      "Caption parser mode (markdown, markdownv2, html, plain)",
                      {"markdown", "markdownv2", "html", "plain"},
                  },
                  OptionSpec{
                      "",
                      "--privacy",
                      "<setting>",
                      "Privacy setting (everyone, contacts, close_friends; "
                      "default: everyone)",
                      {"everyone", "contacts", "close_friends"},
                  },
                  OptionSpec{
                      "",
                      "--period",
                      "<time>",
                      "Active story duration (6h, 12h, 24h, 48h; default: 24h)",
                      {"6h", "12h", "24h", "48h"},
                  },
                  OptionSpec{
                      "",
                      "--pinned",
                      "",
                      "Post story to chat page/profile after expiration",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--protect",
                      "",
                      "Protect story content from saving and forwarding",
                      {},
                  },
                  OptionSpec{
                      "-l",
                      "--link",
                      "<url>",
                      "Clickable link sticker overlay URL",
                      {},
                  },
                  OptionSpec{
                      "-r",
                      "--reaction",
                      "<emoji>",
                      "Interactive suggested reaction sticker button",
                      {},
                  },
                  OptionSpec{
                      "-C",
                      "--chat",
                      "<id>",
                      "Target chat or channel ID (default: personal account)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show story post help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "edit",
              "-s|--story-id <id> [-p|--photo <path>|-v|--video <path>] "
              "[-c|--caption <caption>] [--parse-mode <mode>] "
              "[-l|--link <url>] [-r|--reaction <emoji>] [-C|--chat <id>]",
              "Edit content, caption, or interactive stickers of a posted "
              "story",
              {
                  OptionSpec{
                      "-s",
                      "--story-id",
                      "<id>",
                      "Story identifier to edit",
                      {},
                  },
                  OptionSpec{
                      "-p",
                      "--photo",
                      "<path>",
                      "New photo image file for story",
                      {},
                  },
                  OptionSpec{
                      "-v",
                      "--video",
                      "<path>",
                      "New video file for story",
                      {},
                  },
                  OptionSpec{
                      "-c",
                      "--caption",
                      "<caption>",
                      "New story caption (supports URLs and Markdown "
                      "formatting)",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--parse-mode",
                      "<mode>",
                      "Caption parser mode (markdown, markdownv2, html, plain)",
                      {"markdown", "markdownv2", "html", "plain"},
                  },
                  OptionSpec{
                      "-l",
                      "--link",
                      "<url>",
                      "Clickable link sticker overlay URL (requires --photo "
                      "or --video)",
                      {},
                  },
                  OptionSpec{
                      "-r",
                      "--reaction",
                      "<emoji>",
                      "Interactive suggested reaction sticker button (requires "
                      "--photo or --video)",
                      {},
                  },
                  OptionSpec{
                      "-C",
                      "--chat",
                      "<id>",
                      "Target chat or channel ID (default: personal account)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show story edit help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "info",
              "-s|--story-id <id> [-C|--chat <id>]",
              "Show detailed story metadata, views, forwards, and interactive "
              "stickers",
              {
                  OptionSpec{
                      "-s",
                      "--story-id",
                      "<id>",
                      "Story identifier to inspect",
                      {},
                  },
                  OptionSpec{
                      "-C",
                      "--chat",
                      "<id>",
                      "Target chat or channel ID (default: personal account)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show story info help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "viewers",
              "-s|--story-id <id> [-n|--limit <N>] [-q|--query <text>]",
              "List viewers and reactions for a published story",
              {
                  OptionSpec{
                      "-s",
                      "--story-id",
                      "<id>",
                      "Story identifier to inspect",
                      {},
                  },
                  OptionSpec{
                      "-n",
                      "--limit",
                      "<N>",
                      "Maximum viewers to display (default: 50)",
                      {},
                  },
                  OptionSpec{
                      "-q",
                      "--query",
                      "<text>",
                      "Filter viewers by name or username",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show story viewers help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "pin",
              "-s|--story-id <id> [-C|--chat <id>]",
              "Pin story to profile/chat page under permanent Posts",
              {
                  OptionSpec{
                      "-s",
                      "--story-id",
                      "<id>",
                      "Story identifier to pin",
                      {},
                  },
                  OptionSpec{
                      "-C",
                      "--chat",
                      "<id>",
                      "Target chat or channel ID (default: personal account)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show story pin help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "unpin",
              "-s|--story-id <id> [-C|--chat <id>]",
              "Unpin story from profile/chat page",
              {
                  OptionSpec{
                      "-s",
                      "--story-id",
                      "<id>",
                      "Story identifier to unpin",
                      {},
                  },
                  OptionSpec{
                      "-C",
                      "--chat",
                      "<id>",
                      "Target chat or channel ID (default: personal account)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show story unpin help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "react",
              "-s|--story-id <id> -e|--emoji <emoji> [-C|--chat <id>]",
              "Set or change reaction on a story",
              {
                  OptionSpec{
                      "-s",
                      "--story-id",
                      "<id>",
                      "Story identifier to react to",
                      {},
                  },
                  OptionSpec{
                      "-e",
                      "--emoji",
                      "<emoji>",
                      "Reaction emoji (e.g. 🔥, ❤️, 👍; empty string to clear)",
                      {},
                  },
                  OptionSpec{
                      "-C",
                      "--chat",
                      "<id>",
                      "Target chat or channel ID (default: personal account)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show story react help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "privacy",
              "-s|--story-id <id> --privacy <everyone|contacts|close_friends>",
              "Update privacy visibility settings of a published story",
              {
                  OptionSpec{
                      "-s",
                      "--story-id",
                      "<id>",
                      "Story identifier to modify",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--privacy",
                      "<setting>",
                      "Privacy setting (everyone, contacts, close_friends)",
                      {"everyone", "contacts", "close_friends"},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show story privacy help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "stealth",
              "",
              "Activate story stealth mode for 25 minutes (Telegram Premium)",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show story stealth help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "ls",
              "[-C|--chat <id>] [-n|--limit <N>] [-p|--pinned|--posts] "
              "[-a|--archived] [-A|--all]",
              "List active, pinned profile, and archived stories",
              {
                  OptionSpec{
                      "-C",
                      "--chat",
                      "<id>",
                      "Target chat or channel ID (default: personal account)",
                      {},
                  },
                  OptionSpec{
                      "-n",
                      "--limit",
                      "<N>",
                      "Maximum number of stories to display (default: 20)",
                      {},
                  },
                  OptionSpec{
                      "-p",
                      "--pinned",
                      "",
                      "List stories posted to profile/chat page",
                      {},
                  },
                  OptionSpec{
                      "",
                      "--posts",
                      "",
                      "Alias for --pinned (list profile/chat page posts)",
                      {},
                  },
                  OptionSpec{
                      "-a",
                      "--archived",
                      "",
                      "List archived stories",
                      {},
                  },
                  OptionSpec{
                      "-A",
                      "--all",
                      "",
                      "List active, pinned, and archived stories",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show story list help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "delete",
              "--story-id <id> [-C|--chat <id>]",
              "Delete a posted story",
              {
                  OptionSpec{
                      "-s",
                      "--story-id",
                      "<id>",
                      "Story identifier to delete",
                      {},
                  },
                  OptionSpec{
                      "-C",
                      "--chat",
                      "<id>",
                      "Target chat or channel ID (default: personal account)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show story delete help message",
                      {},
                  },
              },
          },
      },
      {},
  };
}

CommandSpec get_status_spec() {
  return CommandSpec{
      "status",
      "Manage Telegram custom emoji statuses",
      {
          SubcommandSpec{
              "ls",
              "[-f|--filter <query>] [--recent] [--packs] [query]",
              "List and search available default, recent, and custom status "
              "emojis",
              {
                  OptionSpec{
                      "-f",
                      "--filter",
                      "<query>",
                      "Filter emojis by unicode character, description, pack "
                      "name, or ID",
                      {},
                  },
                  OptionSpec{
                      "-r",
                      "--recent",
                      "",
                      "Show recent custom emoji statuses",
                      {},
                  },
                  OptionSpec{
                      "-p",
                      "--packs",
                      "",
                      "Show installed custom emoji packs",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show status ls help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "set",
              "--emoji <id> [--duration <time>] [-C|--chat <id>]",
              "Set custom emoji status badge",
              {
                  OptionSpec{
                      "-e",
                      "--emoji",
                      "<id>",
                      "Custom emoji sticker/status identifier (integer string)",
                      {},
                  },
                  OptionSpec{
                      "-d",
                      "--duration",
                      "<time>",
                      "Status active duration (e.g. '1h', '30m', '1d', or "
                      "seconds; default: indefinite)",
                      {},
                  },
                  OptionSpec{
                      "-C",
                      "--chat",
                      "<id>",
                      "Target supergroup or channel ID (for boosted chat "
                      "status)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show status set help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "clear",
              "[-C|--chat <id>]",
              "Clear custom emoji status badge",
              {
                  OptionSpec{
                      "-C",
                      "--chat",
                      "<id>",
                      "Target supergroup or channel ID (for boosted chat "
                      "status)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show status clear help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "current",
              "[-C|--chat <id>]",
              "Show currently active custom emoji status",
              {
                  OptionSpec{
                      "-C",
                      "--chat",
                      "<id>",
                      "Target supergroup/channel ID (default: personal "
                      "account)",
                      {},
                  },
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show status current help",
                      {},
                  },
              },
          },
      },
      {},
  };
}

CommandSpec get_completion_spec() {
  return CommandSpec{
      "completion",
      "Generate shell autocompletion script for bash, zsh, or fish",
      {
          SubcommandSpec{
              "bash",
              "",
              "Output context-aware Bash autocompletion script",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show completion bash help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "zsh",
              "",
              "Output Zsh autocompletion function script",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show completion zsh help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "fish",
              "",
              "Output Fish autocompletion definitions",
              {
                  OptionSpec{
                      "-h",
                      "--help",
                      "",
                      "Show completion fish help message",
                      {},
                  },
              },
          },
      },
      {},
  };
}

} // namespace grm
