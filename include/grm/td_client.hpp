/// @file td_client.hpp
/// @brief Thread-safe TDLib JSON client wrapper and RAII `CallbackGuard`.
///
/// Use `TdClient::subscribe_update` (which returns an RAII `CallbackGuard` that
/// auto-unsubscribes on destruction) for transient waits rather than permanent
/// `on_update` hooks, preventing callback and memory leaks across requests.
#pragma once

#include "grm/config.hpp"
#include "grm/json_utils.hpp"
#include <atomic>
#include <condition_variable>
#include <expected>
#include <functional>
#include <future>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>

namespace grm {

class TdClient {
public:
  using UpdateCallback = std::function<void(const JsonValue &)>;

  explicit TdClient(Config config);
  ~TdClient();

  TdClient(const TdClient &) = delete;
  TdClient &operator=(const TdClient &) = delete;

  TdClient(TdClient &&) = delete;
  TdClient &operator=(TdClient &&) = delete;

  class CallbackGuard {
  public:
    CallbackGuard() noexcept = default;
    CallbackGuard(TdClient *client, uint64_t id) noexcept
        : client_(client), id_(id) {}
    ~CallbackGuard();

    CallbackGuard(const CallbackGuard &) = delete;
    CallbackGuard &operator=(const CallbackGuard &) = delete;

    CallbackGuard(CallbackGuard &&other) noexcept
        : client_(std::exchange(other.client_, nullptr)),
          id_(std::exchange(other.id_, 0)) {}

    CallbackGuard &operator=(CallbackGuard &&other) noexcept {
      if (this != &other) {
        reset();
        client_ = std::exchange(other.client_, nullptr);
        id_ = std::exchange(other.id_, 0);
      }
      return *this;
    }

    void reset();
    void release() noexcept {
      client_ = nullptr;
      id_ = 0;
    }

  private:
    TdClient *client_{nullptr};
    uint64_t id_{0};
  };

  [[nodiscard]] std::expected<void, std::string> start();
  void stop();

  [[nodiscard]] std::expected<JsonValue, std::string>
  send_request(const std::string &type, std::string_view payload_json = "{}",
               double timeout_seconds = 10.0);

  void send_async(const std::string &type,
                  std::string_view payload_json = "{}") const;

  [[nodiscard]] CallbackGuard subscribe_update(UpdateCallback callback);
  void unsubscribe_update(uint64_t id);
  void on_update(UpdateCallback callback);

  [[nodiscard]] std::vector<JsonValue> get_cached_chat_folders() const;

  /// Injects a synthetic TDLib update/response JSON object for deterministic
  /// offline unit testing (e.g. `run_watch_command` filter/limit/exec tests).
  void inject_update_for_test(const JsonValue &value) {
    handle_incoming(value);
  }

  [[nodiscard]] const Config &config() const noexcept { return config_; }
  [[nodiscard]] int client_id() const noexcept { return client_id_.load(); }

private:
  void receiver_loop();
  void handle_incoming(const JsonValue &value);
  [[nodiscard]] std::string generate_extra_id();

  Config config_;
  std::atomic<int> client_id_{-1};
  std::atomic<bool> is_started_{false};
  std::atomic<bool> is_running_{false};
  std::atomic<bool> stop_requested_{false};
  std::atomic<bool> is_closed_{false};
  std::thread receiver_thread_;

  std::mutex promises_mutex_;
  std::unordered_map<std::string, std::promise<JsonValue>> pending_promises_;
  std::atomic<uint64_t> request_counter_{0};

  std::mutex callback_mutex_;
  uint64_t next_callback_id_{1};
  std::unordered_map<uint64_t, UpdateCallback> callbacks_;

  mutable std::mutex chat_folders_mutex_;
  std::vector<JsonValue> cached_chat_folders_;
};

} // namespace grm
