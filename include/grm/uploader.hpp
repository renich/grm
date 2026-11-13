#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace grm {

enum class MediaType : std::uint8_t {
  Auto,
  Photo,
  Video,
  Audio,
  Voice,
  VideoNote,
  Animation,
  Sticker,
  Document,
};

struct SendOptions {
  int64_t topic_id{0};
  int64_t reply_to_message_id{0};
  bool disable_notification{false};
  bool protect_content{false};
  int32_t schedule_date{0};
  bool schedule_when_online{false};
};

struct MediaUploadOptions {
  MediaType media_type{MediaType::Auto};
  std::string caption;
  int64_t topic_id{0};
  int64_t reply_to_message_id{0};
  bool disable_notification{false};
  bool protect_content{false};
  int32_t schedule_date{0};
  bool schedule_when_online{false};
  bool has_spoiler{false};
  int32_t self_destruct_seconds{0};
  bool self_destruct_once{false};
  bool show_caption_above_media{false};
  bool disable_content_type_detection{false};
  std::string sticker_emoji;
  std::string caption_json;
};

class Uploader {
public:
  [[nodiscard]] static MediaType
  detect_media_type(const std::filesystem::path &file_path,
                    MediaType requested = MediaType::Auto);

  [[nodiscard]] static std::string
  build_message_send_options(const SendOptions &opts);

  [[nodiscard]] static std::expected<std::string, std::string>
  build_input_message_content(const std::filesystem::path &file_path,
                              const MediaUploadOptions &opts);

  [[nodiscard]] static std::expected<std::string, std::string>
  build_send_document_payload(int64_t chat_id,
                              const std::filesystem::path &file_path,
                              const std::string &caption = "",
                              int64_t message_thread_id = 0);

  [[nodiscard]] static std::expected<std::string, std::string>
  build_send_media_payload(int64_t chat_id,
                           const std::filesystem::path &file_path,
                           const std::string &caption = "",
                           int64_t message_thread_id = 0);

  [[nodiscard]] static std::expected<std::string, std::string>
  build_send_media_payload(int64_t chat_id,
                           const std::filesystem::path &file_path,
                           const MediaUploadOptions &opts);

  [[nodiscard]] static std::expected<std::string, std::string>
  build_send_album_payload(int64_t chat_id,
                           const std::vector<std::filesystem::path> &file_paths,
                           const MediaUploadOptions &opts);
};

} // namespace grm
