#include "grm/app.hpp"
#include "grm/downloader.hpp"
#include "grm/formatter.hpp"
#include "grm/json_utils.hpp"
#include "grm/logger.hpp"
#include "grm/payloads.hpp"
#include "grm/string_utils.hpp"
#include "grm/uploader.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <format>
#include <iostream>
#include <limits>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

namespace grm {

namespace {

struct CommandError {
  ExitCode code{ExitCode::Error};
  std::string message;
};

struct ExtractedMedia {
  int32_t file_id{0};
  std::string content_type;
  std::string file_name;
};

std::string to_lower_ascii(std::string_view input) {
  std::string out(input);
  for (char &ch : out) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return out;
}

bool is_valid_media_type(std::string_view type) {
  const std::string lower = to_lower_ascii(type);
  return lower == "all" || lower == "photo" || lower == "image" ||
         lower == "video" || lower == "doc" || lower == "document" ||
         lower == "audio" || lower == "voice" || lower == "voice_note" ||
         lower == "voice-note" || lower == "sticker" || lower == "video_note" ||
         lower == "video-note" || lower == "videonote" ||
         lower == "animation" || lower == "gif";
}

std::expected<MediaType, CommandError>
parse_upload_media_type(std::string_view raw) {
  const std::string lower = to_lower_ascii(raw);
  if (lower == "auto") {
    return MediaType::Auto;
  }
  if (lower == "photo" || lower == "image") {
    return MediaType::Photo;
  }
  if (lower == "video") {
    return MediaType::Video;
  }
  if (lower == "audio") {
    return MediaType::Audio;
  }
  if (lower == "voice" || lower == "voice_note") {
    return MediaType::Voice;
  }
  if (lower == "video_note" || lower == "video-note" || lower == "videonote") {
    return MediaType::VideoNote;
  }
  if (lower == "animation" || lower == "gif") {
    return MediaType::Animation;
  }
  if (lower == "sticker") {
    return MediaType::Sticker;
  }
  if (lower == "document" || lower == "doc") {
    return MediaType::Document;
  }
  return std::unexpected(CommandError{
      ExitCode::Usage,
      "Invalid media type '" + std::string(raw) +
          "': expected auto, photo, video, audio, voice, video_note, "
          "animation, sticker, or document",
  });
}

std::string_view media_type_name(MediaType mt) {
  switch (mt) {
  case MediaType::Auto:
    return "auto";
  case MediaType::Photo:
    return "photo";
  case MediaType::Video:
    return "video";
  case MediaType::Audio:
    return "audio";
  case MediaType::Voice:
    return "voice";
  case MediaType::VideoNote:
    return "video_note";
  case MediaType::Animation:
    return "animation";
  case MediaType::Sticker:
    return "sticker";
  case MediaType::Document:
    return "document";
  }
  return "auto";
}

fmt::RenderOptions make_render_options(const CliOptions &opts) {
  return fmt::RenderOptions{
      .format = opts.format,
      .color_mode = opts.color_mode,
      .verbose = opts.verbosity >= log::VerbosityLevel::Verbose,
      .pretty = opts.pretty,
      .fields = opts.fields,
  };
}

void emit_mutation(const CliOptions &opts, const fmt::MutationResult &res) {
  fmt::Formatter::print_mutation_result(res, make_render_options(opts),
                                        std::cout);
}

std::string format_int64_list(const std::vector<int64_t> &ids) {
  std::string out;
  for (size_t i = 0; i < ids.size(); ++i) {
    if (i > 0) {
      out += ',';
    }
    out += std::to_string(ids[i]);
  }
  return out;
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

std::expected<std::vector<int64_t>, CommandError>
send_album_and_wait(TdClient &client, const std::string &payload,
                    double timeout_seconds) {
  struct WaitState {
    std::mutex mutex;
    std::condition_variable cv;
    std::unordered_map<int64_t, int64_t> succeeded_ids;
    std::unordered_map<int64_t, std::string> failed_ids;
    std::unordered_set<int64_t> pending_ids;
    bool finished{false};
    bool success{false};
    std::string error;
  };

  auto state = std::make_shared<WaitState>();
  auto guard = client.subscribe_update([state](const JsonValue &val) {
    const std::string type = val.get_type().value_or("");
    if (type == "updateMessageSendSucceeded") {
      const int64_t old_id = val.get_int("old_message_id").value_or(0);
      int64_t new_id = old_id;
      if (auto msg_obj = val.get_object("message")) {
        new_id = msg_obj->get_int("id").value_or(old_id);
      }
      std::scoped_lock lock(state->mutex);
      if (old_id != 0) {
        state->succeeded_ids[old_id] = new_id;
      }
      if (new_id != 0) {
        state->succeeded_ids[new_id] = new_id;
      }
      if (!state->pending_ids.empty()) {
        bool all_done = true;
        bool any_failed = false;
        for (int64_t pid : state->pending_ids) {
          if (state->failed_ids.contains(pid)) {
            any_failed = true;
          } else if (!state->succeeded_ids.contains(pid)) {
            all_done = false;
            break;
          }
        }
        if (all_done) {
          state->finished = true;
          state->success = !any_failed;
          state->cv.notify_one();
        }
      }
    } else if (type == "updateMessageSendFailed") {
      const int64_t old_id = val.get_int("old_message_id").value_or(0);
      int64_t new_id = 0;
      std::string err_msg = "Send failed";
      int64_t code = 0;
      if (auto err_obj = val.get_object("error")) {
        err_msg = err_obj->get_string("message").value_or("Send failed");
        code = err_obj->get_int("code").value_or(0);
      }
      if (auto msg_obj = val.get_object("message")) {
        new_id = msg_obj->get_int("id").value_or(0);
      }
      const std::string formatted =
          std::format("TDLib Error [{}]: {}", code, err_msg);
      std::scoped_lock lock(state->mutex);
      if (old_id != 0) {
        state->failed_ids[old_id] = formatted;
      }
      if (new_id != 0) {
        state->failed_ids[new_id] = formatted;
      }
      if (!state->pending_ids.empty()) {
        if ((old_id != 0 && state->pending_ids.contains(old_id)) ||
            (new_id != 0 && state->pending_ids.contains(new_id))) {
          state->success = false;
          state->error = formatted;
        }
        bool all_done = true;
        for (int64_t pid : state->pending_ids) {
          if (!state->succeeded_ids.contains(pid) &&
              !state->failed_ids.contains(pid)) {
            all_done = false;
            break;
          }
        }
        if (all_done) {
          state->finished = true;
          state->cv.notify_one();
        }
      }
    }
  });

  auto res = client.send_request("sendMessageAlbum", payload, timeout_seconds);
  if (!res) {
    return std::unexpected(CommandError{ExitCode::TdError, res.error()});
  }

  auto msg_array = res->get_array("messages");
  if (msg_array.empty()) {
    return std::unexpected(
        CommandError{ExitCode::TdError, "sendMessageAlbum returned no items"});
  }

  std::vector<int64_t> returned_ids;
  std::vector<int64_t> pending_to_wait;
  for (const auto &msg_elem : msg_array) {
    const int64_t mid = msg_elem.get_int("id").value_or(0);
    if (mid != 0) {
      returned_ids.push_back(mid);
      if (msg_elem.get_object("sending_state")) {
        pending_to_wait.push_back(mid);
      }
    }
  }

  if (returned_ids.empty()) {
    return std::unexpected(
        CommandError{ExitCode::TdError, "sendMessageAlbum returned no IDs"});
  }
  if (pending_to_wait.empty()) {
    return returned_ids;
  }

  {
    std::scoped_lock lock(state->mutex);
    for (int64_t pid : pending_to_wait) {
      state->pending_ids.insert(pid);
    }
    bool all_done = true;
    for (int64_t pid : state->pending_ids) {
      if (auto fail_it = state->failed_ids.find(pid);
          fail_it != state->failed_ids.end()) {
        state->success = false;
        state->error = fail_it->second;
      } else if (!state->succeeded_ids.contains(pid)) {
        all_done = false;
      }
    }
    if (all_done) {
      state->finished = true;
    }
  }

  std::unique_lock<std::mutex> lock(state->mutex);
  const bool signaled =
      state->cv.wait_for(lock, std::chrono::duration<double>(timeout_seconds),
                         [&] { return state->finished; });
  if (!signaled) {
    grm::log::warn("Timeout waiting for album send confirmation.");
    return returned_ids;
  }
  if (!state->success) {
    return std::unexpected(CommandError{ExitCode::TdError, state->error});
  }

  std::vector<int64_t> final_ids;
  final_ids.reserve(returned_ids.size());
  for (int64_t rid : returned_ids) {
    if (auto it = state->succeeded_ids.find(rid);
        it != state->succeeded_ids.end()) {
      final_ids.push_back(it->second);
    } else {
      final_ids.push_back(rid);
    }
  }
  return final_ids;
}

struct FileGetOptions {
  int64_t chat_id{0};
  bool download_all{false};
  std::filesystem::path out_dir{"."};
  int64_t topic_id{0};
  int limit{100};
  std::string requested_type{"all"};
  std::vector<int64_t> message_ids;
};

std::expected<FileGetOptions, CommandError>
parse_file_get_args(const std::vector<std::string> &args) {
  FileGetOptions opts;
  bool chat_set = false;
  bool end_of_options = false;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
    } else if (!end_of_options &&
               (arg == "-a" || arg == "--all" || arg == "-A")) {
      opts.download_all = true;
    } else if (!end_of_options && (arg == "-o" || arg == "--output")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            std::format("Missing value for {}", std::string(arg)),
        });
      }
      opts.out_dir = args[++i];
      if (opts.out_dir.empty()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Output path cannot be empty"});
      }
    } else if (!end_of_options && arg.starts_with("--output=")) {
      opts.out_dir = arg.substr(9);
      if (opts.out_dir.empty()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Output path cannot be empty"});
      }
    } else if (!end_of_options && (arg == "-t" || arg == "--topic")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            std::format("Missing value for {}", std::string(arg)),
        });
      }
      auto tid = parse_int64(args[++i]);
      if (!tid || *tid <= 0) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Invalid topic ID: " + args[i]});
      }
      opts.topic_id = *tid;
    } else if (!end_of_options && arg.starts_with("--topic=")) {
      const std::string_view val = arg.substr(8);
      auto tid = parse_int64(val);
      if (!tid || *tid <= 0) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid topic ID: " + std::string(val),
        });
      }
      opts.topic_id = *tid;
    } else if (!end_of_options && (arg == "-n" || arg == "--limit")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            std::format("Missing value for {}", std::string(arg)),
        });
      }
      auto lim = parse_int32(args[++i]);
      if (!lim || *lim <= 0) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid limit (must be > 0): " + args[i],
        });
      }
      opts.limit = *lim;
    } else if (!end_of_options && arg.starts_with("--limit=")) {
      const std::string_view val = arg.substr(8);
      auto lim = parse_int32(val);
      if (!lim || *lim <= 0) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid limit (must be > 0): " + std::string(val),
        });
      }
      opts.limit = *lim;
    } else if (!end_of_options && arg == "--type") {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for --type"});
      }
      opts.requested_type = to_lower_ascii(args[++i]);
      if (!is_valid_media_type(opts.requested_type)) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid media type '" + opts.requested_type +
                "': expected photo, image, video, doc, document, audio, "
                "voice, sticker, video_note, animation, or all",
        });
      }
    } else if (!end_of_options && arg.starts_with("--type=")) {
      opts.requested_type = to_lower_ascii(arg.substr(7));
      if (!is_valid_media_type(opts.requested_type)) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid media type '" + opts.requested_type +
                "': expected photo, image, video, doc, document, audio, "
                "voice, sticker, video_note, animation, or all",
        });
      }
    } else if (!end_of_options && arg.starts_with('-') &&
               !parse_int64(arg).has_value()) {
      return std::unexpected(
          CommandError{ExitCode::Usage, "Unknown option: " + std::string(arg)});
    } else if (!chat_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return std::unexpected(CommandError{ExitCode::Usage, cid.error()});
      }
      opts.chat_id = *cid;
      chat_set = true;
    } else {
      auto mid = parse_int64(arg);
      if (!mid) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid message ID: " + std::string(arg),
        });
      }
      opts.message_ids.push_back(*mid);
    }
  }

  if (!chat_set) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "Usage: grm file get [-A|--all] [-o|--output <dir|file>] [-t|--topic "
        "<id>] [-n|--limit <N>] [--type <kind>] <chat_id> [<message_ids...>]",
    });
  }
  return opts;
}

struct FileUploadOptions {
  int64_t chat_id{0};
  std::vector<std::filesystem::path> files;
  MediaType media_type{MediaType::Auto};
  bool type_explicit{false};
  std::string caption;
  std::string parse_mode{"markdown"};
  int64_t topic_id{0};
  int64_t reply_to_message_id{0};
  bool spoiler{false};
  int32_t ttl{0};
  bool once{false};
  bool caption_above{false};
  bool silent{false};
  bool protect{false};
};

std::expected<FileUploadOptions, CommandError>
parse_file_upload_args(const std::vector<std::string> &args) {
  FileUploadOptions opts;
  bool chat_set = false;
  bool end_of_options = false;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options &&
        (arg == "-T" || arg == "--type" || arg == "--media-type")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + args[i]});
      }
      auto mt = parse_upload_media_type(args[++i]);
      if (!mt) {
        return std::unexpected(mt.error());
      }
      opts.media_type = *mt;
      opts.type_explicit = true;
    } else if (!end_of_options && (arg.starts_with("--type=") ||
                                   arg.starts_with("--media-type="))) {
      const size_t eq = arg.find('=');
      auto mt = parse_upload_media_type(arg.substr(eq + 1));
      if (!mt) {
        return std::unexpected(mt.error());
      }
      opts.media_type = *mt;
      opts.type_explicit = true;
    } else if (!end_of_options && (arg == "-m" || arg == "--media")) {
      if (!opts.type_explicit) {
        opts.media_type = MediaType::Auto;
      }
    } else if (!end_of_options && (arg == "-C" || arg == "--caption")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + args[i]});
      }
      opts.caption = args[++i];
    } else if (!end_of_options && arg.starts_with("--caption=")) {
      opts.caption = std::string(arg.substr(10));
    } else if (!end_of_options && (arg == "-t" || arg == "--topic")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + args[i]});
      }
      auto tid = parse_int64(args[++i]);
      if (!tid || *tid <= 0) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Invalid topic ID: " + args[i]});
      }
      opts.topic_id = *tid;
    } else if (!end_of_options && arg.starts_with("--topic=")) {
      auto tid = parse_int64(arg.substr(8));
      if (!tid || *tid <= 0) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid topic ID: " + std::string(arg.substr(8)),
        });
      }
      opts.topic_id = *tid;
    } else if (!end_of_options && (arg == "-r" || arg == "--reply-to")) {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for " + args[i]});
      }
      auto rid = parse_int64(args[++i]);
      if (!rid || *rid <= 0) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid reply-to message ID: " + args[i],
        });
      }
      opts.reply_to_message_id = *rid;
    } else if (!end_of_options && arg.starts_with("--reply-to=")) {
      auto rid = parse_int64(arg.substr(11));
      if (!rid || *rid <= 0) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid reply-to message ID: " + std::string(arg.substr(11)),
        });
      }
      opts.reply_to_message_id = *rid;
    } else if (!end_of_options && arg == "--parse-mode") {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for --parse-mode"});
      }
      const std::string lower = to_lower_ascii(args[++i]);
      if (lower != "markdown" && lower != "markdownv2" &&
          lower != "markdown_v2" && lower != "html" && lower != "plain") {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Invalid parse mode: " + args[i]});
      }
      opts.parse_mode = (lower == "markdown_v2") ? "markdownv2" : lower;
    } else if (!end_of_options && arg.starts_with("--parse-mode=")) {
      const std::string lower = to_lower_ascii(arg.substr(13));
      if (lower != "markdown" && lower != "markdownv2" &&
          lower != "markdown_v2" && lower != "html" && lower != "plain") {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid parse mode: " + std::string(arg.substr(13)),
        });
      }
      opts.parse_mode = (lower == "markdown_v2") ? "markdownv2" : lower;
    } else if (!end_of_options && arg == "--spoiler") {
      opts.spoiler = true;
    } else if (!end_of_options && arg == "--once") {
      opts.once = true;
    } else if (!end_of_options && arg == "--caption-above") {
      opts.caption_above = true;
    } else if (!end_of_options && arg == "--silent") {
      opts.silent = true;
    } else if (!end_of_options && arg == "--protect") {
      opts.protect = true;
    } else if (!end_of_options && arg == "--ttl") {
      if (i + 1 >= args.size()) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "Missing value for --ttl"});
      }
      auto ttl = parse_int32(args[++i]);
      if (!ttl || *ttl <= 0) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "TTL must be a positive integer."});
      }
      opts.ttl = *ttl;
    } else if (!end_of_options && arg.starts_with("--ttl=")) {
      auto ttl = parse_int32(arg.substr(6));
      if (!ttl || *ttl <= 0) {
        return std::unexpected(
            CommandError{ExitCode::Usage, "TTL must be a positive integer."});
      }
      opts.ttl = *ttl;
    } else if (!end_of_options &&
               (arg.starts_with("--") ||
                (arg.size() >= 2 && arg[0] == '-' &&
                 std::isalpha(static_cast<unsigned char>(arg[1])) != 0))) {
      return std::unexpected(
          CommandError{ExitCode::Usage, "Unknown option: " + std::string(arg)});
    } else if (!chat_set) {
      auto cid = parse_int64(arg);
      if (!cid) {
        return std::unexpected(CommandError{
            ExitCode::Usage,
            "Invalid chat ID: " + std::string(arg),
        });
      }
      opts.chat_id = *cid;
      chat_set = true;
    } else {
      opts.files.emplace_back(arg);
    }
  }

  if (opts.ttl > 0 && opts.once) {
    return std::unexpected(
        CommandError{ExitCode::Usage, "Cannot combine --ttl with --once."});
  }
  if (!chat_set || opts.files.empty()) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "Usage: grm file upload [--type <kind>] [-C|--caption \"<text>\"] "
        "[-t|--topic <id>] [-r|--reply-to <id>] [--parse-mode <mode>] "
        "[--spoiler] [--ttl <sec>] [--once] [--caption-above] [--silent] "
        "[--protect] <chat_id> <file...>",
    });
  }
  if (opts.files.size() > 10) {
    return std::unexpected(CommandError{
        ExitCode::Usage,
        "Telegram albums support at most 10 files per upload.",
    });
  }
  return opts;
}

} // namespace

std::expected<int, std::string>
App::cmd_file_get(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("file", "get");
    return 0;
  }

  auto parsed = parse_file_get_args(args);
  if (!parsed) {
    if (parsed.error().message.starts_with("Usage:")) {
      print_subcommand_help("file", "get");
    }
    return fail(parsed.error().code, parsed.error().message);
  }
  const FileGetOptions &opts = *parsed;

  if (options_.dry_run) {
    fmt::MutationResult out;
    out.status = "dry_run";
    out.action = "file.get";
    out.dry_run = true;
    out.message = std::format("Would download media from chat {} to {}",
                              opts.chat_id, opts.out_dir.string());
    out.details = {
        {"chat_id", std::to_string(opts.chat_id), true},
        {"topic_id", std::to_string(opts.topic_id), true},
        {"output", opts.out_dir.string(), false},
        {"type", opts.requested_type, false},
        {"limit", std::to_string(opts.limit), true},
        {"message_ids", "[" + format_int64_list(opts.message_ids) + "]", true},
    };
    emit_mutation(options_, out);
    return 0;
  }

  if (auto auth = ensure_authenticated(); !auth) {
    return std::unexpected(auth.error());
  }
  ensure_chat_loaded(opts.chat_id);

  if (opts.topic_id > 0) {
    const std::string topic_req = std::format(
        R"({{"chat_id":{},"forum_topic_id":{}}})", opts.chat_id, opts.topic_id);
    [[maybe_unused]] auto unused_topic =
        client_->send_request("getForumTopic", topic_req, 2.0);
  }

  std::error_code dir_ec;
  if (!opts.out_dir.empty() && !std::filesystem::exists(opts.out_dir, dir_ec) &&
      !std::filesystem::create_directories(opts.out_dir, dir_ec)) {
    return fail(ExitCode::Error,
                std::format("Failed to create output directory '{}': {}",
                            opts.out_dir.string(), dir_ec.message()));
  }

  int downloaded_count = 0;
  int failed_count = 0;
  std::string last_error;

  if (opts.download_all || opts.message_ids.empty()) {
    grm::log::info(
        std::format("Scanning chat {} (topic {}) for media attachments...",
                    opts.chat_id, opts.topic_id));

    const std::string method =
        (opts.topic_id > 0) ? "getForumTopicHistory" : "getChatHistory";
    int remaining = opts.limit;
    int64_t from_msg_id = 0;

    while (remaining > 0) {
      const int batch_limit = std::min(100, remaining);
      const std::string req_payload =
          (opts.topic_id > 0)
              ? std::format(
                    R"({{"chat_id":{},"forum_topic_id":{},"from_message_id":{},"offset":0,"limit":{}}})",
                    opts.chat_id, opts.topic_id, from_msg_id, batch_limit)
              : std::format(
                    R"({{"chat_id":{},"from_message_id":{},"offset":0,"limit":{}}})",
                    opts.chat_id, from_msg_id, batch_limit);

      auto hist_res = client_->send_request(method, req_payload, 5.0);
      if (!hist_res) {
        if (from_msg_id == 0 && downloaded_count == 0) {
          return fail(ExitCode::TdError,
                      "Failed to fetch history for attachments: " +
                          hist_res.error());
        }
        break;
      }

      auto msgs = hist_res->get_array("messages");
      if (msgs.empty()) {
        break;
      }

      const int64_t prev_from = from_msg_id;
      for (const auto &msg : msgs) {
        const int64_t msg_id = msg.get_int("id").value_or(0);
        if (msg_id != 0) {
          from_msg_id = msg_id;
        }
        const ExtractedMedia media = extract_message_media(msg);
        if (media.file_id > 0 && Downloader::matches_file_type(
                                     media.content_type, opts.requested_type)) {
          auto saved =
              download_and_save_file(*client_, media, msg_id, opts.out_dir);
          if (!saved) {
            ++failed_count;
            last_error = saved.error();
            grm::log::error(std::format("Failed to download message {}: {}",
                                        msg_id, saved.error()));
          } else {
            ++downloaded_count;
            grm::log::info(std::format("Saved {}", saved->string()));
          }
        }
      }

      remaining -= static_cast<int>(msgs.size());
      if (from_msg_id == prev_from) {
        break;
      }
    }
  } else {
    for (int64_t msg_id : opts.message_ids) {
      const std::string get_msg_req = std::format(
          R"({{"chat_id":{},"message_id":{}}})", opts.chat_id, msg_id);
      auto msg_res = client_->send_request("getMessage", get_msg_req, 5.0);
      if (!msg_res) {
        ++failed_count;
        last_error = msg_res.error();
        grm::log::warn("Failed to get message " + std::to_string(msg_id) +
                       ": " + msg_res.error());
        continue;
      }

      const ExtractedMedia media = extract_message_media(*msg_res);
      if (media.file_id <= 0) {
        ++failed_count;
        last_error = "No downloadable attachment found in message " +
                     std::to_string(msg_id);
        grm::log::warn(last_error);
        continue;
      }
      if (!Downloader::matches_file_type(media.content_type,
                                         opts.requested_type)) {
        grm::log::info(std::format(
            "Skipping message {} (type {} does not match --type={})", msg_id,
            media.content_type, opts.requested_type));
        continue;
      }

      grm::log::info(std::format("Downloading file_id {} from message {}...",
                                 media.file_id, msg_id));
      auto saved =
          download_and_save_file(*client_, media, msg_id, opts.out_dir);
      if (!saved) {
        ++failed_count;
        last_error = saved.error();
        grm::log::error("Failed to download file: " + saved.error());
      } else {
        ++downloaded_count;
        grm::log::info("File saved to: " + saved->string());
      }
    }
  }

  if (failed_count > 0 && downloaded_count > 0) {
    return fail(ExitCode::PartialBatch,
                std::format("Downloaded {} file(s), {} failed ({})",
                            downloaded_count, failed_count, last_error));
  }
  if (failed_count > 0) {
    return fail(ExitCode::TdError,
                std::format("Failed to download {} file(s): {}", failed_count,
                            last_error));
  }

  fmt::MutationResult out;
  out.status = "success";
  out.action = "file.get";
  out.message = std::format("Downloaded {} attachment(s) to {}",
                            downloaded_count, opts.out_dir.string());
  out.details = {
      {"chat_id", std::to_string(opts.chat_id), true},
      {"downloaded", std::to_string(downloaded_count), true},
      {"failed", std::to_string(failed_count), true},
      {"output", opts.out_dir.string(), false},
  };
  emit_mutation(options_, out);
  return 0;
}

std::expected<int, std::string>
App::cmd_file_info(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("file", "info");
    return 0;
  }

  std::vector<int64_t> positionals;
  bool end_of_options = false;
  for (const auto &raw_arg : args) {
    const std::string_view arg(raw_arg);
    if (!end_of_options && arg == "--") {
      end_of_options = true;
      continue;
    }
    if (!end_of_options && arg.starts_with('-') &&
        !parse_int64(arg).has_value()) {
      return fail(ExitCode::Usage, "Unknown option: " + raw_arg);
    }
    auto val = parse_int64(arg);
    if (!val) {
      return fail(ExitCode::Usage, "Invalid numeric ID: " + raw_arg);
    }
    positionals.push_back(*val);
  }

  if (positionals.empty() || positionals.size() > 2) {
    print_subcommand_help("file", "info");
    return fail(ExitCode::Usage,
                "Usage: grm file info <file_id> | <chat_id> <message_id>");
  }

  if (auto auth = ensure_authenticated(); !auth) {
    return std::unexpected(auth.error());
  }

  int32_t file_id = 0;
  ExtractedMedia msg_media;
  if (positionals.size() == 1) {
    if (positionals[0] <= 0 ||
        positionals[0] > std::numeric_limits<int32_t>::max()) {
      return fail(ExitCode::Usage,
                  "Invalid file ID: " + std::to_string(positionals[0]));
    }
    file_id = static_cast<int32_t>(positionals[0]);
  } else {
    const int64_t chat_id = positionals[0];
    const int64_t message_id = positionals[1];
    ensure_chat_loaded(chat_id);
    const std::string msg_req =
        std::format(R"({{"chat_id":{},"message_id":{}}})", chat_id, message_id);
    auto msg_res = client_->send_request("getMessage", msg_req, 5.0);
    if (!msg_res) {
      return fail(ExitCode::TdError,
                  "Failed to fetch message: " + msg_res.error());
    }
    msg_media = extract_message_media(*msg_res);
    if (msg_media.file_id <= 0) {
      return fail(ExitCode::Error,
                  std::format("Message {} in chat {} has no file attachment",
                              message_id, chat_id));
    }
    file_id = msg_media.file_id;
  }

  const std::string payload = payloads::build_get_file_payload(file_id);
  auto res = client_->send_request("getFile", payload, 5.0);
  if (!res) {
    return fail(ExitCode::TdError, "Failed to get file info: " + res.error());
  }

  const int64_t size = res->get_int("size").value_or(0);
  const int64_t expected_size = res->get_int("expected_size").value_or(0);
  std::string local_path;
  bool can_download = false;
  bool downloading = false;
  bool download_complete = false;
  int64_t downloaded_size = 0;
  if (auto loc = res->get_object("local")) {
    local_path = loc->get_string("path").value_or("");
    can_download = loc->get_bool("can_be_downloaded").value_or(false);
    downloading = loc->get_bool("is_downloading_active").value_or(false);
    download_complete =
        loc->get_bool("is_downloading_completed").value_or(false);
    downloaded_size = loc->get_int("downloaded_size").value_or(0);
  }

  std::string remote_id;
  std::string remote_unique_id;
  bool upload_complete = false;
  int64_t uploaded_size = 0;
  if (auto rem = res->get_object("remote")) {
    remote_id = rem->get_string("id").value_or("");
    remote_unique_id = rem->get_string("unique_id").value_or("");
    upload_complete = rem->get_bool("is_uploading_completed").value_or(false);
    uploaded_size = rem->get_int("uploaded_size").value_or(0);
  }

  std::vector<fmt::MutationField> details = {
      {"file_id", std::to_string(res->get_int("id").value_or(file_id)), true},
      {"size", std::to_string(size), true},
      {"expected_size", std::to_string(expected_size), true},
      {"local_path", local_path.empty() ? "-" : local_path, false},
      {"can_be_downloaded", can_download ? "true" : "false", true},
      {"is_downloading_active", downloading ? "true" : "false", true},
      {"is_downloading_completed", download_complete ? "true" : "false", true},
      {"downloaded_size", std::to_string(downloaded_size), true},
      {"remote_id", remote_id.empty() ? "-" : remote_id, false},
      {
          "remote_unique_id",
          remote_unique_id.empty() ? "-" : remote_unique_id,
          false,
      },
      {"is_uploading_completed", upload_complete ? "true" : "false", true},
      {"uploaded_size", std::to_string(uploaded_size), true},
  };
  if (!msg_media.content_type.empty()) {
    details.push_back({"content_type", msg_media.content_type, false});
  }
  if (!msg_media.file_name.empty()) {
    details.push_back({"file_name", msg_media.file_name, false});
  }

  fmt::MutationResult out;
  out.status = "success";
  out.action = "file.info";
  out.message = std::format("File {} ({} bytes)", file_id, size);
  out.details = std::move(details);
  emit_mutation(options_, out);
  return 0;
}

std::expected<int, std::string>
App::cmd_file_upload(const std::vector<std::string> &args) {
  if (is_help_requested(args)) {
    print_subcommand_help("file", "upload");
    return 0;
  }

  auto parsed = parse_file_upload_args(args);
  if (!parsed) {
    if (parsed.error().message.starts_with("Usage:")) {
      print_subcommand_help("file", "upload");
    }
    return fail(parsed.error().code, parsed.error().message);
  }
  const FileUploadOptions &opts = *parsed;

  for (const auto &file_path : opts.files) {
    std::error_code ec;
    if (!std::filesystem::exists(file_path, ec) ||
        !std::filesystem::is_regular_file(file_path, ec)) {
      return fail(ExitCode::Error,
                  "Upload file not found: " + file_path.string());
    }
  }

  std::string caption_json;
  if (!opts.caption.empty()) {
    if (opts.parse_mode == "plain" || options_.dry_run || !client_) {
      caption_json = std::format(
          R"({{"@type":"formattedText","text":"{}","entities":[]}})",
          escape_json_string(opts.caption));
    }
  }

  if (!options_.dry_run) {
    if (auto auth = ensure_authenticated(); !auth) {
      return std::unexpected(auth.error());
    }
    ensure_chat_loaded(opts.chat_id);

    if (!opts.caption.empty() && opts.parse_mode != "plain") {
      auto parsed_caption = parse_formatted_text(opts.caption, opts.parse_mode);
      if (!parsed_caption) {
        return fail(ExitCode::TdError,
                    "Failed to format caption: " + parsed_caption.error());
      }
      caption_json = parsed_caption->to_string();
    }
  }

  MediaUploadOptions upload_opts;
  upload_opts.media_type = opts.media_type;
  upload_opts.topic_id = opts.topic_id;
  upload_opts.reply_to_message_id = opts.reply_to_message_id;
  upload_opts.disable_notification = opts.silent;
  upload_opts.protect_content = opts.protect;
  upload_opts.has_spoiler = opts.spoiler;
  upload_opts.self_destruct_seconds = opts.ttl;
  upload_opts.self_destruct_once = opts.once;
  upload_opts.show_caption_above_media = opts.caption_above;
  upload_opts.caption_json = caption_json;

  std::vector<int64_t> sent_ids;
  const std::string resolved_kind(
      (opts.files.size() == 1) ? media_type_name(Uploader::detect_media_type(
                                     opts.files[0], opts.media_type))
                               : std::string_view("album"));

  if (opts.files.size() == 1) {
    auto payload = Uploader::build_send_media_payload(
        opts.chat_id, opts.files[0], upload_opts);
    if (!payload) {
      return fail(ExitCode::Error, payload.error());
    }
    if (!options_.dry_run) {
      auto mid = send_message_and_wait(*payload, 60.0);
      if (!mid) {
        return fail(ExitCode::TdError, "Failed to upload file: " + mid.error());
      }
      sent_ids.push_back(*mid);
    }
  } else {
    auto payload = Uploader::build_send_album_payload(opts.chat_id, opts.files,
                                                      upload_opts);
    if (!payload) {
      return fail(ExitCode::Usage, payload.error());
    }
    if (!options_.dry_run) {
      auto mids = send_album_and_wait(*client_, *payload, 90.0);
      if (!mids) {
        return fail(mids.error().code, mids.error().message);
      }
      sent_ids = std::move(*mids);
    }
  }

  fmt::MutationResult out;
  out.status = options_.dry_run ? "dry_run" : "success";
  out.action = "file.upload";
  out.dry_run = options_.dry_run;
  out.message =
      options_.dry_run
          ? std::format("Would upload {} file(s) ({}) to chat {}",
                        opts.files.size(), resolved_kind, opts.chat_id)
          : std::format("Uploaded {} file(s) ({}) to chat {}",
                        opts.files.size(), resolved_kind, opts.chat_id);
  out.details = {
      {"chat_id", std::to_string(opts.chat_id), true},
      {"topic_id", std::to_string(opts.topic_id), true},
      {"file_count", std::to_string(opts.files.size()), true},
      {"media_type", resolved_kind, false},
      {"message_ids", "[" + format_int64_list(sent_ids) + "]", true},
  };
  emit_mutation(options_, out);
  return 0;
}

} // namespace grm
