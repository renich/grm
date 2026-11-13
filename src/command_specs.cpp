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
              {OptionSpec{"-h", "--help", "", "Show login help message", {}}},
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
              "[--format <fmt>] [--color <mode>] [--force]",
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
              "Display active configuration or retrieve a single setting",
              {OptionSpec{"-h", "--help", "", "Show config get help", {}}},
          },
          SubcommandSpec{
              "set",
              "<key> <value>",
              "Update a configuration key in config.json",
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

CommandSpec get_chat_spec() {
  return CommandSpec{
      "chat",
      "Manage Telegram chats, groups, and channels",
      {
          SubcommandSpec{
              "ls",
              "[-n|--limit <N>] [-S|--since <time>] [-f|--filter <pattern>] "
              "[-F|--folder <id>]",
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
                      "-f",
                      "--filter",
                      "<pattern>",
                      "Filter chats by title or ID pattern filter",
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
                      "-U",
                      "--until",
                      "<time>",
                      "Filter chats active at or before timestamp/duration",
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
                  OptionSpec{"-h", "--help", "", "Show list help message", {}},
              },
          },
          SubcommandSpec{
              "create",
              "<group|channel> [--private] \"<title>\"",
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
              "<chat_id>",
              "Delete chat history or leave group/channel",
              {OptionSpec{"-h", "--help", "", "Show delete help message", {}}},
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
              "[--for <duration>] <chat_id>",
              "Mute chat notifications",
              {
                  OptionSpec{
                      "",
                      "--for",
                      "<duration>",
                      "Mute duration (e.g. 1h, 8h, 7d; default forever)",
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
              "[--clear] <chat_id>",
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
              "[-t|--topic <id>] [-n|--limit <N>] <chat_id>",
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
                      "--has-media",
                      "",
                      "Only show messages with attachments or media",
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
              "[-a|--attach <file>] [-m|--media] [--type <kind>] [-C|--caption "
              "\"<text>\"] "
              "[--parse-mode <mode>] [--stdin] [--batch] [-t|--topic <id>] "
              "[-r|--reply-to <id>] [--silent] [--protect] [--schedule <time>] "
              "<chat_id> [\"<message>\"]",
              "Send text message, file attachment(s), or media album",
              {
                  OptionSpec{
                      "-a",
                      "--attach",
                      "<file>",
                      "Attach file or document path to message",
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
                      "",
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
              "[-c|--copy] "
              "[--remove-caption] "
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
              "<chat_id> <message_id> \"<new_text>\"",
              "Edit previously sent text message content",
              {OptionSpec{"-h", "--help", "", "Show edit help message", {}}},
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
              "[-f|--format csv|json|jsonl|ndjson] [-o|--output <file>] "
              "[-t|--topic <id>] [-n|--limit <N>] <chat_id>",
              "Export chat history to CSV, JSON, or JSONL file",
              {
                  OptionSpec{
                      "-f",
                      "--format",
                      "<fmt>",
                      "Export format: csv, json, jsonl, or ndjson (default: "
                      "json)",
                      {"csv", "json", "jsonl", "ndjson"},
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
                      "-h",
                      "--help",
                      "",
                      "Show export help message",
                      {},
                  },
              },
          },
          SubcommandSpec{
              "pin",
              "<chat_id> <message_id>",
              "Pin message in chat",
              {OptionSpec{"-h", "--help", "", "Show pin help message", {}}},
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
              "[--remove] [--big] <chat_id> <message_id> <emoji>",
              "Add or remove an emoji reaction on a message",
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
                  OptionSpec{"-h", "--help", "", "Show react help message", {}},
              },
          },
          SubcommandSpec{
              "reactions",
              "[-n|--limit <N>] [--emoji <emoji>] <chat_id> <message_id>",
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
              "[-t|--topic <id>] [--clear] <chat_id> [\"<text>\"]",
              "Set or clear a synchronized chat/topic message draft",
              {
                  OptionSpec{
                      "-t",
                      "--topic",
                      "<id>",
                      "Target forum topic ID",
                      {},
                  },
                  OptionSpec{"", "--clear", "", "Clear existing draft", {}},
                  OptionSpec{"-h", "--help", "", "Show draft help message", {}},
              },
          },
          SubcommandSpec{
              "link",
              "[--thread] [--album] <chat_id> <message_id>",
              "Generate an HTTPS permalink for a message",
              {
                  OptionSpec{
                      "",
                      "--thread",
                      "",
                      "Link inside message thread",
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
              "[-f|--filter <pattern>] <supergroup_id>",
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
                      "-f",
                      "--filter",
                      "<pattern>",
                      "Filter topics by title pattern or regex",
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
              "[-e|--emoji <id>] [--icon-color <color>] <supergroup_id> "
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
              "[-e|--emoji <id>] <supergroup_id> <topic_id> [\"<name>\"]",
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
              "[--type photo|video|doc|audio|sticker|video_note|all] <chat_id> "
              "[<message_ids...>]",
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
                      "Filter media type for bulk download (photo, video, doc, "
                      "audio, sticker, video_note, all)",
                      {
                          "photo",
                          "video",
                          "doc",
                          "audio",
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
              "<file_id>",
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
              "[--type <kind>] [-C|--caption \"<text>\"] [-t|--topic <id>] "
              "<chat_id> <file...>",
              "Upload file(s) or media album to a chat or topic",
              {
                  OptionSpec{
                      "",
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
                      "-C",
                      "--caption",
                      "<text>",
                      "Attachment caption",
                      {},
                  },
                  OptionSpec{"-t", "--topic", "<id>", "Forum topic ID", {}},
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
              "[--create] [--name \"<label>\"] [--chats <csv>] <folder_id>",
              "List or create shareable chat folder invite links",
              {
                  OptionSpec{
                      "",
                      "--create",
                      "",
                      "Create a new invite link",
                      {},
                  },
                  OptionSpec{"", "--name", "<label>", "Invite link name", {}},
                  OptionSpec{
                      "",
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
  spec.subcommands = {
      {
          "chats",
          "<query> [-n|--limit <count>] [-o|--offset <count>] [-v|--verbose]",
          "Search public and private chats, supergroups, and channels",
          {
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
          "<query> [-n|--limit <count>] [-o|--offset <count>] [-v|--verbose]",
          "Search supergroups specifically (including forum supergroups)",
          {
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
          "<query> [-n|--limit <count>] [-o|--offset <count>] [-v|--verbose]",
          "Search broadcast channels specifically",
          {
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
          "<query> [-c|--chat <chat_id>] [-n|--limit <count>] [-o|--offset "
          "<count>] [-v|--verbose]",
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
          "<query> [-n|--limit <count>] [-o|--offset <count>] [-v|--verbose]",
          "Search contacts, DMs, and public user profiles",
          {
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
          "<query> [-t|--type <doc|photo|video|audio|all>] [-n|--limit "
          "<count>] "
          "[-o|--offset <count>] [-v|--verbose]",
          "Search file and media attachments",
          {
              {
                  "-t",
                  "--type",
                  "<type>",
                  "Filter attachment type: doc, photo, video, audio, all "
                  "(default: doc)",
                  {"doc", "photo", "video", "audio", "all"},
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
              "[-c|--caption <caption>] [--privacy "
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
              "[-c|--caption <caption>] [-l|--link <url>] "
              "[-r|--reaction <emoji>] [-C|--chat <id>]",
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
              "[-h|--help]",
              "Show currently active custom emoji status",
              {OptionSpec{"-h", "--help", "", "Show status current help", {}}},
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
