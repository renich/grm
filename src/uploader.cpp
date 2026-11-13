#include "grm/uploader.hpp"

#include "grm/json_utils.hpp"

#include <algorithm>
#include <cctype>
#include <format>
#include <sstream>
#include <system_error>

namespace grm {

namespace {

[[nodiscard]] std::string to_lower_ascii(std::string_view input) {
  std::string out(input);
  std::ranges::transform(out, out.begin(), [](unsigned char ch) {
    return static_cast<char>(std::tolower(ch));
  });
  return out;
}

[[nodiscard]] std::expected<std::string, std::string>
validate_regular_file_escaped(const std::filesystem::path &file_path) {
  std::error_code ec;
  if (!std::filesystem::exists(file_path, ec) || ec) {
    return std::unexpected("File does not exist: " + file_path.string());
  }
  if (!std::filesystem::is_regular_file(file_path, ec) || ec) {
    return std::unexpected("Target is not a regular file: " +
                           file_path.string());
  }
  const std::filesystem::path abs_path =
      std::filesystem::absolute(file_path, ec);
  if (ec) {
    return std::unexpected("Failed to resolve absolute path for " +
                           file_path.string() + ": " + ec.message());
  }
  return escape_json_string(abs_path.string());
}

[[nodiscard]] std::string build_caption_json(const MediaUploadOptions &opts) {
  if (!opts.caption_json.empty()) {
    return opts.caption_json;
  }
  return std::format(
      R"({{"@type": "formattedText", "text": "{}", "entities": []}})",
      escape_json_string(opts.caption));
}

[[nodiscard]] std::string
build_self_destruct_field(const MediaUploadOptions &opts) {
  if (opts.self_destruct_once) {
    return R"(, "self_destruct_type": {"@type": "messageSelfDestructTypeImmediately"})";
  }
  if (opts.self_destruct_seconds > 0) {
    return std::format(
        R"(, "self_destruct_type": {{"@type": "messageSelfDestructTypeTimer", "self_destruct_time": {}}})",
        opts.self_destruct_seconds);
  }
  return {};
}

[[nodiscard]] SendOptions to_send_options(const MediaUploadOptions &opts) {
  return {
      .topic_id = opts.topic_id,
      .reply_to_message_id = opts.reply_to_message_id,
      .disable_notification = opts.disable_notification,
      .protect_content = opts.protect_content,
      .schedule_date = opts.schedule_date,
      .schedule_when_online = opts.schedule_when_online,
  };
}

[[nodiscard]] std::string build_routing_fields(const SendOptions &send_opts) {
  std::ostringstream out;
  if (send_opts.topic_id > 0) {
    out << std::format(
        R"(, "topic_id": {{"@type": "messageTopicForum", "forum_topic_id": {}}})",
        send_opts.topic_id);
  }
  if (send_opts.reply_to_message_id > 0) {
    out << std::format(
        R"(, "reply_to": {{"@type": "inputMessageReplyToMessage", "message_id": {}}})",
        send_opts.reply_to_message_id);
  }
  return out.str();
}

} // namespace

MediaType Uploader::detect_media_type(const std::filesystem::path &file_path,
                                      MediaType requested) {
  if (requested != MediaType::Auto) {
    return requested;
  }
  const std::string ext = to_lower_ascii(file_path.extension().string());
  if (ext == ".jpg" || ext == ".jpeg" || ext == ".png" || ext == ".bmp" ||
      ext == ".webp") {
    return MediaType::Photo;
  }
  if (ext == ".mp4" || ext == ".mov" || ext == ".mkv" || ext == ".avi" ||
      ext == ".webm" || ext == ".m4v") {
    return MediaType::Video;
  }
  if (ext == ".gif") {
    return MediaType::Animation;
  }
  if (ext == ".mp3" || ext == ".flac" || ext == ".wav" || ext == ".m4a" ||
      ext == ".aac") {
    return MediaType::Audio;
  }
  if (ext == ".ogg" || ext == ".oga" || ext == ".opus") {
    return MediaType::Voice;
  }
  if (ext == ".tgs") {
    return MediaType::Sticker;
  }
  return MediaType::Document;
}

std::string Uploader::build_message_send_options(const SendOptions &opts) {
  std::string scheduling;
  if (opts.schedule_when_online) {
    scheduling =
        R"(, "scheduling_state": {"@type": "messageSchedulingStateSendWhenOnline"})";
  } else if (opts.schedule_date > 0) {
    scheduling = std::format(
        R"(, "scheduling_state": {{"@type": "messageSchedulingStateSendAtDate", "send_date": {}, "repeat_period": 0}})",
        opts.schedule_date);
  }
  return std::format(
      R"({{"@type": "messageSendOptions", "disable_notification": {}, "protect_content": {}{}}})",
      opts.disable_notification ? "true" : "false",
      opts.protect_content ? "true" : "false", scheduling);
}

std::expected<std::string, std::string>
Uploader::build_input_message_content(const std::filesystem::path &file_path,
                                      const MediaUploadOptions &opts) {
  auto path_res = validate_regular_file_escaped(file_path);
  if (!path_res) {
    return std::unexpected(path_res.error());
  }
  const std::string &escaped_path = *path_res;
  const std::string caption = build_caption_json(opts);
  const std::string self_destruct = build_self_destruct_field(opts);
  const std::string_view bool_spoiler = opts.has_spoiler ? "true" : "false";
  const std::string_view bool_above =
      opts.show_caption_above_media ? "true" : "false";
  const MediaType kind = detect_media_type(file_path, opts.media_type);

  switch (kind) {
  case MediaType::Photo:
    return std::format(
        R"({{"@type": "inputMessagePhoto", "photo": {{"@type": "inputPhoto", "photo": {{"@type": "inputFileLocal", "path": "{}"}}}}, "caption": {}, "show_caption_above_media": {}, "has_spoiler": {}{}}})",
        escaped_path, caption, bool_above, bool_spoiler, self_destruct);

  case MediaType::Video:
    return std::format(
        R"({{"@type": "inputMessageVideo", "video": {{"@type": "inputVideo", "video": {{"@type": "inputFileLocal", "path": "{}"}}, "supports_streaming": true}}, "caption": {}, "show_caption_above_media": {}, "has_spoiler": {}{}}})",
        escaped_path, caption, bool_above, bool_spoiler, self_destruct);

  case MediaType::Audio:
    return std::format(
        R"({{"@type": "inputMessageAudio", "audio": {{"@type": "inputAudio", "audio": {{"@type": "inputFileLocal", "path": "{}"}}}}, "caption": {}}})",
        escaped_path, caption);

  case MediaType::Voice:
    return std::format(
        R"({{"@type": "inputMessageVoiceNote", "voice_note": {{"@type": "inputVoiceNote", "voice_note": {{"@type": "inputFileLocal", "path": "{}"}}}}, "caption": {}{}}})",
        escaped_path, caption, self_destruct);

  case MediaType::VideoNote:
    return std::format(
        R"({{"@type": "inputMessageVideoNote", "video_note": {{"@type": "inputVideoNote", "video_note": {{"@type": "inputFileLocal", "path": "{}"}}}}{}}})",
        escaped_path, self_destruct);

  case MediaType::Animation:
    return std::format(
        R"({{"@type": "inputMessageAnimation", "animation": {{"@type": "inputAnimation", "animation": {{"@type": "inputFileLocal", "path": "{}"}}}}, "caption": {}, "show_caption_above_media": {}, "has_spoiler": {}}})",
        escaped_path, caption, bool_above, bool_spoiler);

  case MediaType::Sticker:
    return std::format(
        R"({{"@type": "inputMessageSticker", "sticker": {{"@type": "inputSticker", "sticker": {{"@type": "inputFileLocal", "path": "{}"}}}}, "emoji": "{}"}})",
        escaped_path, escape_json_string(opts.sticker_emoji));

  case MediaType::Auto:
  case MediaType::Document:
    // TDLib 1.8.70: disable_content_type_detection belongs on inputDocument,
    // not on inputMessageDocument.
    return std::format(
        R"({{"@type": "inputMessageDocument", "document": {{"@type": "inputDocument", "document": {{"@type": "inputFileLocal", "path": "{}"}}, "disable_content_type_detection": {}}}, "caption": {}}})",
        escaped_path, opts.disable_content_type_detection ? "true" : "false",
        caption);
  }
  return std::unexpected("Unsupported media type");
}

std::expected<std::string, std::string> Uploader::build_send_document_payload(
    int64_t chat_id, const std::filesystem::path &file_path,
    const std::string &caption, int64_t message_thread_id) {
  MediaUploadOptions opts;
  opts.media_type = MediaType::Document;
  opts.caption = caption;
  auto content_res = build_input_message_content(file_path, opts);
  if (!content_res) {
    return std::unexpected(content_res.error());
  }

  std::string thread_part;
  if (message_thread_id > 0) {
    thread_part = std::format(
        R"(, "topic_id": {{"@type": "messageTopicForum", "forum_topic_id": {}}}, "message_thread_id": {})",
        message_thread_id, message_thread_id);
  }

  return std::format(
      R"({{"@type": "sendMessage", "chat_id": {}{}, "input_message_content": {}}})",
      chat_id, thread_part, *content_res);
}

std::expected<std::string, std::string> Uploader::build_send_media_payload(
    int64_t chat_id, const std::filesystem::path &file_path,
    const std::string &caption, int64_t message_thread_id) {
  MediaUploadOptions opts;
  opts.media_type = MediaType::Photo;
  opts.caption = caption;
  auto content_res = build_input_message_content(file_path, opts);
  if (!content_res) {
    return std::unexpected(content_res.error());
  }

  std::string thread_part;
  if (message_thread_id > 0) {
    thread_part = std::format(
        R"(, "topic_id": {{"@type": "messageTopicForum", "forum_topic_id": {}}}, "message_thread_id": {})",
        message_thread_id, message_thread_id);
  }

  return std::format(
      R"({{"@type": "sendMessage", "chat_id": {}{}, "input_message_content": {}}})",
      chat_id, thread_part, *content_res);
}

std::expected<std::string, std::string>
Uploader::build_send_media_payload(int64_t chat_id,
                                   const std::filesystem::path &file_path,
                                   const MediaUploadOptions &opts) {
  auto content_res = build_input_message_content(file_path, opts);
  if (!content_res) {
    return std::unexpected(content_res.error());
  }
  const SendOptions send_opts = to_send_options(opts);
  const std::string routing = build_routing_fields(send_opts);
  const std::string send_options_json = build_message_send_options(send_opts);

  return std::format(
      R"({{"@type": "sendMessage", "chat_id": {}{}, "options": {}, "input_message_content": {}}})",
      chat_id, routing, send_options_json, *content_res);
}

std::expected<std::string, std::string> Uploader::build_send_album_payload(
    int64_t chat_id, const std::vector<std::filesystem::path> &file_paths,
    const MediaUploadOptions &opts) {
  if (file_paths.empty()) {
    return std::unexpected("Album requires at least one media file");
  }
  if (file_paths.size() > 10) {
    return std::unexpected("TDLib sendMessageAlbum supports at most 10 items");
  }

  std::ostringstream items;
  items << '[';
  for (size_t i = 0; i < file_paths.size(); ++i) {
    MediaUploadOptions item_opts = opts;
    if (i > 0) {
      // Telegram displays the album caption on the first media item.
      item_opts.caption.clear();
      item_opts.caption_json.clear();
    }
    auto content_res = build_input_message_content(file_paths[i], item_opts);
    if (!content_res) {
      return std::unexpected(content_res.error());
    }
    if (i > 0) {
      items << ", ";
    }
    items << *content_res;
  }
  items << ']';

  const SendOptions send_opts = to_send_options(opts);
  const std::string routing = build_routing_fields(send_opts);
  const std::string send_options_json = build_message_send_options(send_opts);

  return std::format(
      R"({{"@type": "sendMessageAlbum", "chat_id": {}{}, "options": {}, "input_message_contents": {}}})",
      chat_id, routing, send_options_json, items.str());
}

} // namespace grm
