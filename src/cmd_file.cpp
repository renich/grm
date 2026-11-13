#include "grm/app.hpp"
#include "grm/downloader.hpp"
#include "grm/json_utils.hpp"
#include "grm/logger.hpp"
#include "grm/string_utils.hpp"
#include <algorithm>
#include <charconv>
#include <filesystem>
#include <format>
#include <iostream>

namespace grm {

namespace {

struct ExtractedMedia {
  int32_t file_id{0};
  std::string content_type;
  std::string file_name;
};

bool is_valid_media_type(std::string_view type) {
  return type == "all" || type == "photo" || type == "image" ||
         type == "video" || type == "doc" || type == "document" ||
         type == "audio" || type == "sticker";
}

bool matches_requested_media_type(const std::string &content_type,
                                  const std::string &requested_type) {
  if (requested_type == "sticker") {
    return content_type == "messageSticker";
  }
  if (Downloader::matches_file_type(content_type, requested_type)) {
    return true;
  }
  return requested_type == "video" && content_type == "messageVideoNote";
}

ExtractedMedia extract_message_media(const JsonValue &msg) {
  ExtractedMedia media;
  auto content = msg.get_object("content");
  if (!content) {
    return media;
  }

  media.content_type = content->get_string("@type").value_or("messageText");
  if (media.content_type == "messagePhoto") {
    if (auto photo = content->get_object("photo")) {
      auto sizes = photo->get_array("sizes");
      if (!sizes.empty()) {
        if (auto pf = sizes.back().get_object("photo")) {
          media.file_id = static_cast<int32_t>(pf->get_int("id").value_or(0));
        }
      }
    }
  } else if (media.content_type == "messageVideo") {
    if (auto video = content->get_object("video")) {
      media.file_name = video->get_string("file_name").value_or("");
      if (auto vf = video->get_object("video")) {
        media.file_id = static_cast<int32_t>(vf->get_int("id").value_or(0));
      }
    }
  } else if (media.content_type == "messageDocument") {
    if (auto doc = content->get_object("document")) {
      media.file_name = doc->get_string("file_name").value_or("");
      if (auto df = doc->get_object("document")) {
        media.file_id = static_cast<int32_t>(df->get_int("id").value_or(0));
      }
    }
  } else if (media.content_type == "messageAudio") {
    if (auto audio = content->get_object("audio")) {
      media.file_name = audio->get_string("file_name").value_or("");
      if (auto af = audio->get_object("audio")) {
        media.file_id = static_cast<int32_t>(af->get_int("id").value_or(0));
      }
    }
  } else if (media.content_type == "messageAnimation") {
    if (auto anim = content->get_object("animation")) {
      media.file_name = anim->get_string("file_name").value_or("");
      if (auto af = anim->get_object("animation")) {
        media.file_id = static_cast<int32_t>(af->get_int("id").value_or(0));
      }
    }
  } else if (media.content_type == "messageVoiceNote") {
    if (auto voice = content->get_object("voice_note")) {
      if (auto vf = voice->get_object("voice")) {
        media.file_id = static_cast<int32_t>(vf->get_int("id").value_or(0));
      }
    }
  } else if (media.content_type == "messageVideoNote") {
    if (auto vnote = content->get_object("video_note")) {
      if (auto vf = vnote->get_object("video")) {
        media.file_id = static_cast<int32_t>(vf->get_int("id").value_or(0));
      }
    }
  } else if (media.content_type == "messageSticker") {
    if (auto sticker = content->get_object("sticker")) {
      if (auto sf = sticker->get_object("sticker")) {
        media.file_id = static_cast<int32_t>(sf->get_int("id").value_or(0));
      }
    }
  }

  return media;
}

std::expected<std::filesystem::path, std::string>
download_and_save_file(TdClient &client, const ExtractedMedia &media,
                       int64_t msg_id, const std::filesystem::path &out_dir) {
  auto dl_payload = Downloader::build_download_file_payload(media.file_id, 3);
  if (!dl_payload) {
    return std::unexpected(dl_payload.error());
  }

  auto dl_res = client.send_request("downloadFile", *dl_payload, 120.0);
  if (!dl_res) {
    return std::unexpected(dl_res.error());
  }

  std::string local_path;
  if (auto local_obj = dl_res->get_object("local")) {
    local_path = local_obj->get_string("path").value_or("");
  }
  std::error_code ec;
  if (local_path.empty() || !std::filesystem::exists(local_path, ec)) {
    return std::unexpected(
        std::format("Downloaded file {} missing local path", media.file_id));
  }

  std::string dest_name = media.file_name;
  if (dest_name.empty()) {
    dest_name = std::filesystem::path(local_path).filename().string();
  }
  if (dest_name.empty()) {
    dest_name = std::format("msg_{}_file_{}", msg_id, media.file_id);
  }

  auto dest_res = Downloader::resolve_destination(out_dir, dest_name);
  if (!dest_res) {
    return std::unexpected(dest_res.error());
  }

  const auto src_canon = std::filesystem::weakly_canonical(local_path, ec);
  const auto dst_canon = std::filesystem::weakly_canonical(*dest_res, ec);
  if (src_canon != dst_canon &&
      !std::filesystem::copy_file(
          local_path, *dest_res,
          std::filesystem::copy_options::overwrite_existing, ec)) {
    return std::unexpected(std::format("Failed to copy '{}' to '{}': {}",
                                       local_path, dest_res->string(),
                                       ec.message()));
  }

  return *dest_res;
}

} // namespace

std::expected<int, std::string>
App::cmd_file_get(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("file", "get");
    return 0;
  }

  if (args.empty()) {
    print_subcommand_help("file", "get");
    return std::unexpected(
        "Usage: grm file get [-A|--all] [-o|--output <dir|file>] [-t|--topic "
        "<id>] [-n|--limit <N>] [--type photo|video|doc|audio|all] <chat_id> "
        "[<message_ids...>]");
  }

  int64_t chat_id = 0;
  bool chat_set = false;
  bool download_all = false;
  std::filesystem::path out_dir = ".";
  int64_t topic_id = 0;
  int limit = 100;
  std::string requested_type = "all";
  std::vector<int64_t> message_ids;
  bool end_of_options = false;

  for (size_t i = 0; i < args.size(); ++i) {
    std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
    } else if (!end_of_options &&
               (arg == "-a" || arg == "--all" || arg == "-A")) {
      download_all = true;
    } else if (!end_of_options && (arg == "-o" || arg == "--output")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      out_dir = args[++i];
      if (out_dir.empty()) {
        return std::unexpected("Output path cannot be empty");
      }
    } else if (!end_of_options && arg.starts_with("--output=")) {
      out_dir = arg.substr(9);
      if (out_dir.empty()) {
        return std::unexpected("Output path cannot be empty");
      }
    } else if (!end_of_options && (arg == "-t" || arg == "--topic")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto tid = parse_int64(args[++i]);
      if (!tid || *tid <= 0) {
        return std::unexpected("Invalid topic ID: " + args[i]);
      }
      topic_id = *tid;
    } else if (!end_of_options && arg.starts_with("--topic=")) {
      std::string_view val = arg.substr(8);
      auto tid = parse_int64(val);
      if (!tid || *tid <= 0) {
        return std::unexpected("Invalid topic ID: " + std::string(val));
      }
      topic_id = *tid;
    } else if (!end_of_options && (arg == "-n" || arg == "--limit")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            std::format("Missing value for {}", std::string(arg)));
      }
      auto lim = parse_int32(args[++i]);
      if (!lim || *lim <= 0) {
        return std::unexpected("Invalid limit (must be > 0): " + args[i]);
      }
      limit = *lim;
    } else if (!end_of_options && arg.starts_with("--limit=")) {
      std::string_view val = arg.substr(8);
      auto lim = parse_int32(val);
      if (!lim || *lim <= 0) {
        return std::unexpected("Invalid limit (must be > 0): " +
                               std::string(val));
      }
      limit = *lim;
    } else if (!end_of_options && arg == "--type") {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for --type");
      }
      requested_type = args[++i];
      if (!is_valid_media_type(requested_type)) {
        return std::unexpected(
            "Invalid media type '" + requested_type +
            "': expected photo, image, video, doc, document, audio, sticker, "
            "or all");
      }
    } else if (!end_of_options && arg.starts_with("--type=")) {
      requested_type = std::string(arg.substr(7));
      if (!is_valid_media_type(requested_type)) {
        return std::unexpected(
            "Invalid media type '" + requested_type +
            "': expected photo, image, video, doc, document, audio, sticker, "
            "or all");
      }
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return std::unexpected("Unknown option: " + std::string(arg));
    } else if (!chat_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return std::unexpected(cid.error());
      }
      chat_id = *cid;
      chat_set = true;
    } else {
      auto mid = parse_int64(arg);
      if (!mid) {
        return std::unexpected("Invalid message ID: " + std::string(arg));
      }
      message_ids.push_back(*mid);
    }
  }

  if (!chat_set) {
    print_subcommand_help("file", "get");
    return std::unexpected(
        "Usage: grm file get [-A|--all] [-o|--output <dir|file>] [-t|--topic "
        "<id>] [-n|--limit <N>] [--type photo|video|doc|audio|all] <chat_id> "
        "[<message_ids...>]");
  }

  if (auto res = ensure_authenticated(); !res)
    return std::unexpected(res.error());
  ensure_chat_loaded(chat_id);

  if (topic_id > 0) {
    const std::string topic_req = std::format(
        R"({{"chat_id": {}, "forum_topic_id": {}, "message_thread_id": {}}})",
        chat_id, topic_id, topic_id);
    auto unused_topic = client_->send_request("getForumTopic", topic_req, 2.0);
    (void)unused_topic;
  }

  std::error_code dir_ec;
  if (!out_dir.empty() && !std::filesystem::exists(out_dir, dir_ec) &&
      !std::filesystem::create_directories(out_dir, dir_ec)) {
    return std::unexpected(std::format("Failed to create output directory "
                                       "'{}': {}",
                                       out_dir.string(), dir_ec.message()));
  }

  if (download_all || message_ids.empty()) {
    grm::log::info(
        std::format("Scanning chat {} (topic {}) for media attachments...",
                    chat_id, topic_id));

    const std::string method =
        (topic_id > 0) ? "getForumTopicHistory" : "getChatHistory";
    int downloaded_count = 0;
    int remaining = limit;
    int64_t from_msg_id = 0;

    while (remaining > 0) {
      const int batch_limit = std::min(100, remaining);
      std::string req_payload;
      if (topic_id > 0) {
        req_payload = std::format(
            R"({{
              "chat_id": {},
              "forum_topic_id": {},
              "from_message_id": {},
              "offset": 0,
              "limit": {}
            }})",
            chat_id, topic_id, from_msg_id, batch_limit);
      } else {
        req_payload = std::format(
            R"({{
              "chat_id": {},
              "from_message_id": {},
              "offset": 0,
              "limit": {}
            }})",
            chat_id, from_msg_id, batch_limit);
      }

      auto hist_res = client_->send_request(method, req_payload, 5.0);
      if (!hist_res) {
        if (from_msg_id == 0) {
          return std::unexpected("Failed to fetch history for attachments: " +
                                 hist_res.error());
        }
        break;
      }

      auto msgs = hist_res->get_array("messages");
      if (msgs.empty()) {
        break;
      }

      int64_t prev_from = from_msg_id;
      for (const auto &msg : msgs) {
        int64_t msg_id = msg.get_int("id").value_or(0);
        if (msg_id != 0) {
          from_msg_id = msg_id;
        }
        ExtractedMedia media = extract_message_media(msg);
        if (media.file_id > 0 &&
            matches_requested_media_type(media.content_type, requested_type)) {
          auto saved = download_and_save_file(*client_, media, msg_id, out_dir);
          if (!saved) {
            grm::log::error(std::format("Failed to download message {}: {}",
                                        msg_id, saved.error()));
          } else {
            downloaded_count++;
            grm::log::info(std::format("Saved {}", saved->string()));
          }
        }
      }

      remaining -= static_cast<int>(msgs.size());
      if (from_msg_id == prev_from) {
        break;
      }
    }

    grm::log::info(std::format("Downloaded {} attachment(s) to {}",
                               downloaded_count, out_dir.string()));
    return 0;
  }

  // Specific message IDs download
  for (int64_t msg_id : message_ids) {
    const std::string get_msg_req =
        std::format(R"({{"chat_id": {}, "message_id": {}}})", chat_id, msg_id);
    auto msg_res = client_->send_request("getMessage", get_msg_req, 5.0);
    if (!msg_res) {
      grm::log::warn("Failed to get message " + std::to_string(msg_id) + ": " +
                     msg_res.error());
      continue;
    }

    ExtractedMedia media = extract_message_media(*msg_res);
    if (media.file_id <= 0) {
      grm::log::warn("No downloadable attachment found in message " +
                     std::to_string(msg_id));
      continue;
    }
    if (!matches_requested_media_type(media.content_type, requested_type)) {
      grm::log::info(
          std::format("Skipping message {} (type {} does not match --type={})",
                      msg_id, media.content_type, requested_type));
      continue;
    }

    grm::log::info(std::format("Downloading file_id {} from message {}...",
                               media.file_id, msg_id));
    auto saved = download_and_save_file(*client_, media, msg_id, out_dir);
    if (!saved) {
      grm::log::error("Failed to download file: " + saved.error());
    } else {
      grm::log::info("File saved to: " + saved->string());
    }
  }

  return 0;
}

std::expected<int, std::string>
App::cmd_file_info(const std::vector<std::string> & /*args*/) {
  return fail(ExitCode::Error, "file info is not implemented yet");
}

std::expected<int, std::string>
App::cmd_file_upload(const std::vector<std::string> & /*args*/) {
  return fail(ExitCode::Error, "file upload is not implemented yet");
}

} // namespace grm
