/// @file td_client.cpp
/// @brief Thread-safe TDLib JSON client lifecycle, promise-matched request
/// dispatch, and sensitive payload redaction.
#include "grm/td_client.hpp"
#include "grm/logger.hpp"
#include <chrono>
#include <format>
#include <json-c/json.h>
#include <stdexcept>
#include <td/telegram/td_json_client.h>

namespace grm {

namespace {

// Redact payloads carrying 2FA passwords, auth codes, phone numbers, or DB
// encryption keys so `-d`/`--debug` never logs secrets in plaintext.
[[nodiscard]] bool is_sensitive_type(std::string_view type) noexcept {
  return type == "checkAuthenticationPassword" ||
         type == "checkAuthenticationCode" ||
         type == "setAuthenticationPhoneNumber" ||
         type == "checkDatabaseEncryptionKey" ||
         type == "setDatabaseEncryptionKey" ||
         type == "checkAuthenticationEmailCode" ||
         type == "transferChatOwnership";
}

struct TdRequestSpec {
  std::string_view type;
  std::string_view payload_json;
  std::string_view extra_id;
};

[[nodiscard]] std::expected<std::string, std::string>
serialize_td_request(const TdRequestSpec &spec) {
  json_object *raw_obj = nullptr;
  if (spec.payload_json.empty() || spec.payload_json == "{}") {
    raw_obj = json_object_new_object();
  } else {
    raw_obj = json_tokener_parse(std::string(spec.payload_json).c_str());
    if (raw_obj == nullptr ||
        json_object_is_type(raw_obj, json_type_object) == 0) {
      if (raw_obj != nullptr) {
        json_c_put(raw_obj);
      }
      return std::unexpected(std::format(
          "Failed to parse JSON payload for request '{}'", spec.type));
    }
  }

  json_object_object_add(
      raw_obj, "@type", json_object_new_string(std::string(spec.type).c_str()));
  if (!spec.extra_id.empty()) {
    json_object_object_add(
        raw_obj, "@extra",
        json_object_new_string(std::string(spec.extra_id).c_str()));
  }

  const char *serialized = json_object_to_json_string_ext(
      raw_obj, JSON_C_TO_STRING_PLAIN | JSON_C_TO_STRING_NOSLASHESCAPE);
  std::string out = (serialized != nullptr) ? serialized : "{}";
  json_c_put(raw_obj);
  return out;
}

[[nodiscard]] std::expected<JsonValue, std::string>
await_td_future(std::future<JsonValue> &fut, std::string_view type,
                double timeout_seconds, std::string_view extra_id,
                std::mutex &promises_mutex,
                std::unordered_map<std::string, std::promise<JsonValue>>
                    &pending_promises) {
  const auto status =
      fut.wait_for(std::chrono::duration<double>(timeout_seconds));
  if (status == std::future_status::timeout) {
    std::scoped_lock lock(promises_mutex);
    pending_promises.erase(std::string(extra_id));
    return std::unexpected("Request timed out (" + std::string(type) + ")");
  }

  try {
    auto val = fut.get();
    if (auto t = val.get_type(); t && *t == "error") {
      const std::string msg =
          val.get_string("message").value_or("Unknown TDLib error");
      const int64_t code = val.get_int("code").value_or(0);
      return std::unexpected(std::format("TDLib Error [{}]: {}", code, msg));
    }
    return val;
  } catch (const std::exception &e) {
    return std::unexpected(e.what());
  }
}

} // namespace

TdClient::TdClient(Config config) : config_(std::move(config)) {}

TdClient::~TdClient() { stop(); }

std::expected<void, std::string> TdClient::start() {
  if (is_started_.load() && is_running_.load()) {
    return {};
  }
  if (receiver_thread_.joinable()) {
    receiver_thread_.join();
  }

  int td_verbosity = 0;
  if (log::get_verbosity() >= log::VerbosityLevel::Debug) {
    td_verbosity = 4;
  } else if (log::get_verbosity() == log::VerbosityLevel::Verbose) {
    td_verbosity = 1;
  }

  const std::string set_log_verb = std::format(
      R"({{"@type": "setLogVerbosityLevel", "new_verbosity_level": {}}})",
      td_verbosity);
  td_execute(set_log_verb.c_str());

  const int cid = td_create_client_id();
  if (cid < 0) {
    return std::unexpected("Failed to create TDLib client instance");
  }

  client_id_.store(cid);
  is_closed_.store(false);
  stop_requested_.store(false);
  is_running_.store(true);
  is_started_.store(true);
  receiver_thread_ = std::thread(&TdClient::receiver_loop, this);

  return {};
}

void TdClient::stop() {
  const bool was_started = is_started_.exchange(false);
  const int cid = client_id_.load();

  if (was_started) {
    stop_requested_.store(true);
    if (cid >= 0 && !is_closed_.load() && is_running_.load()) {
      send_async("close", "{}");

      // Allow receiver_thread_ up to 500ms to process authorizationStateClosed
      // and flush DB
      const auto start_tp = std::chrono::steady_clock::now();
      while (is_running_.load() && !is_closed_.load() &&
             std::chrono::steady_clock::now() - start_tp <
                 std::chrono::milliseconds(500)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
      }
    }
  }

  is_running_.store(false);

  if (receiver_thread_.joinable()) {
    receiver_thread_.join();
  }

  // Reject any in-flight promises so callers do not hang
  {
    std::scoped_lock lock(promises_mutex_);
    for (auto &[extra, promise] : pending_promises_) {
      try {
        promise.set_exception(std::make_exception_ptr(
            std::runtime_error("TDLib client stopped")));
      } catch (const std::future_error &e) {
        log::debug(
            std::format("Ignored promise exception on shutdown: {}", e.what()));
      }
    }
    pending_promises_.clear();
  }

  client_id_.store(-1);
}

std::string TdClient::generate_extra_id() {
  const uint64_t count = ++request_counter_;
  return "req_" + std::to_string(count);
}

TdClient::CallbackGuard::~CallbackGuard() { reset(); }

void TdClient::CallbackGuard::reset() {
  if (client_ != nullptr && id_ != 0) {
    client_->unsubscribe_update(id_);
    client_ = nullptr;
    id_ = 0;
  }
}

void TdClient::send_async(const std::string &type,
                          std::string_view payload_json) const {
  const int cid = client_id_.load();
  if (cid < 0) {
    return;
  }

  auto serialized = serialize_td_request({type, payload_json, ""});
  if (!serialized) {
    grm::log::error(std::format(
        "Failed to parse JSON payload for async request '{}'", type));
    return;
  }

  if (is_sensitive_type(type)) {
    grm::log::debug(std::format(
        R"(TD_ASYNC_SEND: {{"@type": "{}", ... [REDACTED]}})", type));
  } else {
    grm::log::debug("TD_ASYNC_SEND: " + *serialized);
  }
  td_send(cid, serialized->c_str());
}

std::expected<JsonValue, std::string>
TdClient::send_request(const std::string &type, std::string_view payload_json,
                       double timeout_seconds) {
  const int cid = client_id_.load();
  if (cid < 0) {
    return std::unexpected("TDLib client is not running");
  }

  const std::string extra_id = generate_extra_id();
  std::future<JsonValue> fut;
  {
    std::scoped_lock lock(promises_mutex_);
    fut = pending_promises_[extra_id].get_future();
  }

  auto serialized = serialize_td_request({type, payload_json, extra_id});
  if (!serialized) {
    std::scoped_lock lock(promises_mutex_);
    pending_promises_.erase(extra_id);
    return std::unexpected(serialized.error());
  }

  if (is_sensitive_type(type)) {
    grm::log::debug(
        std::format(R"({{"@type": "{}", "@extra": "{}", ... [REDACTED]}})",
                    type, extra_id));
  } else {
    grm::log::debug("TD_SEND: " + *serialized);
  }
  td_send(cid, serialized->c_str());

  return await_td_future(fut, type, timeout_seconds, extra_id, promises_mutex_,
                         pending_promises_);
}

TdClient::CallbackGuard TdClient::subscribe_update(UpdateCallback callback) {
  std::scoped_lock lock(callback_mutex_);
  const uint64_t id = next_callback_id_++;
  callbacks_[id] = std::move(callback);
  return {this, id};
}

void TdClient::unsubscribe_update(uint64_t id) {
  std::scoped_lock lock(callback_mutex_);
  callbacks_.erase(id);
}

void TdClient::on_update(UpdateCallback callback) {
  subscribe_update(std::move(callback)).release();
}

void TdClient::receiver_loop() {
  while (is_running_) {
    const char *raw_res = td_receive(0.5);
    if (raw_res == nullptr) {
      continue;
    }

    auto parsed = JsonValue::parse(raw_res);
    if (parsed) {
      handle_incoming(*parsed);
    }
  }
}

void TdClient::handle_incoming(const JsonValue &value) {
  if (auto type = value.get_type()) {
    if (*type == "updateChatFolders") {
      std::scoped_lock lock(chat_folders_mutex_);
      cached_chat_folders_ = value.get_array("chat_folders");
    } else if (*type == "updateAuthorizationState") {
      if (auto state = value.get_object("authorization_state")) {
        if (auto sttype = state->get_type();
            sttype && *sttype == "authorizationStateClosed") {
          is_closed_ = true;
          is_running_ = false;
        }
      }
    }
  }

  if (auto extra = value.get_string("@extra")) {
    std::promise<JsonValue> prom;
    bool found = false;

    {
      std::scoped_lock lock(promises_mutex_);
      auto it = pending_promises_.find(*extra);
      if (it != pending_promises_.end()) {
        prom = std::move(it->second);
        pending_promises_.erase(it);
        found = true;
      }
    }

    if (found) {
      prom.set_value(value);
    }
    // Early return for @extra responses so timed-out requests don't leak into
    // subscriber update callbacks
    return;
  }

  // Dispatch to subscriber callbacks
  std::vector<UpdateCallback> callbacks_copy;
  {
    std::scoped_lock lock(callback_mutex_);
    callbacks_copy.reserve(callbacks_.size());
    for (const auto &[id, cb] : callbacks_) {
      callbacks_copy.push_back(cb);
    }
  }

  for (const auto &cb : callbacks_copy) {
    cb(value);
  }
}

std::vector<JsonValue> TdClient::get_cached_chat_folders() const {
  std::scoped_lock lock(chat_folders_mutex_);
  return cached_chat_folders_;
}

} // namespace grm
