/// @file command_specs.hpp
/// @brief Global CLI specification getters (`search` flags and option
/// descriptors).
#pragma once

#include "grm/command_registry.hpp"

namespace grm {

[[nodiscard]] CommandSpec get_auth_spec();
[[nodiscard]] CommandSpec get_login_spec();
[[nodiscard]] CommandSpec get_logout_spec();
[[nodiscard]] CommandSpec get_config_spec();
[[nodiscard]] CommandSpec get_doctor_spec();
[[nodiscard]] CommandSpec get_daemon_spec();
[[nodiscard]] CommandSpec get_watch_spec();
[[nodiscard]] CommandSpec get_chat_spec();
[[nodiscard]] CommandSpec get_msg_spec();
[[nodiscard]] CommandSpec get_topic_spec();
[[nodiscard]] CommandSpec get_file_spec();
[[nodiscard]] CommandSpec get_folder_spec();
[[nodiscard]] CommandSpec get_community_spec();
[[nodiscard]] CommandSpec get_search_spec();
[[nodiscard]] CommandSpec get_member_spec();
[[nodiscard]] CommandSpec get_invite_spec();
[[nodiscard]] CommandSpec get_user_spec();
[[nodiscard]] CommandSpec get_session_spec();
[[nodiscard]] CommandSpec get_story_spec();
[[nodiscard]] CommandSpec get_status_spec();
[[nodiscard]] CommandSpec get_completion_spec();

} // namespace grm
