/// @file cmd_community.hpp
/// @brief Telegram Communities management suite (TDLib 1.8.71).
#pragma once

#include "grm/cmd_admin_runtime.hpp"
#include "grm/cmd_photo.hpp"
#include "grm/command_registry.hpp"
#include <cstdint>
#include <expected>
#include <string>
#include <vector>

namespace grm {

/// Parsed CLI options for `grm community create`.
struct CommunityCreateOptions {
  std::string name;
  int64_t chat_id{0};
  bool is_chat_hidden{false};
};

/// Parsed CLI options for `grm community set-name`.
struct CommunitySetNameOptions {
  int64_t community_id{0};
  std::string name;
};

/// Parsed CLI options for `grm community set-photo`.
struct CommunitySetPhotoOptions {
  int64_t community_id{0};
  PhotoSourceOptions photo;
};

/// Parsed CLI options for `grm community chats`.
struct CommunityChatsOptions {
  int64_t community_id{0};
  int64_t member_id{0};
  bool suitable{false};
};

/// Parsed CLI options for `grm community add-chat` and `rm-chat`.
struct CommunityChatLinkOptions {
  int64_t community_id{0};
  int64_t chat_id{0};
  bool is_hidden{false};
};

/// Parsed CLI options for `grm community requests`.
struct CommunityRequestsOptions {
  int64_t community_id{0};
  std::string offset;
  int32_t limit{50};
};

/// Parsed CLI options for `grm community approve` and `deny`.
struct CommunityProcessRequestOptions {
  int64_t community_id{0};
  int64_t chat_id{0};
  bool all{false};
};

/// Parses arguments for `grm community create`.
[[nodiscard]] bool
parse_community_create_args(const std::vector<std::string> &args,
                            CommunityCreateOptions &opts, std::string &err);
/// Parses arguments for `grm community set-name`.
[[nodiscard]] bool
parse_community_set_name_args(const std::vector<std::string> &args,
                              CommunitySetNameOptions &opts, std::string &err);
/// Parses arguments for `grm community set-photo`.
[[nodiscard]] bool
parse_community_set_photo_args(const std::vector<std::string> &args,
                               CommunitySetPhotoOptions &opts,
                               std::string &err);
/// Parses arguments for `grm community chats`.
[[nodiscard]] bool
parse_community_chats_args(const std::vector<std::string> &args,
                           CommunityChatsOptions &opts, std::string &err);
/// Parses arguments for `grm community add-chat`.
[[nodiscard]] bool
parse_community_add_chat_args(const std::vector<std::string> &args,
                              CommunityChatLinkOptions &opts, std::string &err);
/// Parses arguments for `grm community rm-chat`.
[[nodiscard]] bool
parse_community_rm_chat_args(const std::vector<std::string> &args,
                             CommunityChatLinkOptions &opts, std::string &err);
/// Parses arguments for `grm community requests`.
[[nodiscard]] bool
parse_community_requests_args(const std::vector<std::string> &args,
                              CommunityRequestsOptions &opts, std::string &err);
/// Parses arguments for `grm community approve` and `deny`.
[[nodiscard]] bool
parse_community_process_args(const std::vector<std::string> &args,
                             CommunityProcessRequestOptions &opts, bool approve,
                             std::string &err);

/// Executes `grm community <subcommand>` via `AdminRuntime`.
[[nodiscard]] std::expected<int, AdminError>
cmd_community(AdminRuntime &rt, const std::vector<std::string> &args);

} // namespace grm
