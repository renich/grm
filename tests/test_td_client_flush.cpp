// TestTdClientFlush validates TdClient shutdown flush timing and lifecycle
// safety
#include "grm/config.hpp"
#include "grm/td_client.hpp"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>

static void test_assert(bool cond, const char *msg, int line) {
  if (!cond) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << '\n';
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

void test_td_client_flush_timing() {
  grm::Config cfg{};
  grm::TdClient client(cfg);

  auto start_res = client.start();
  TEST_ASSERT(start_res.has_value());

  auto t_start = std::chrono::steady_clock::now();
  client.stop();
  auto t_end = std::chrono::steady_clock::now();

  auto elapsed_ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(t_end - t_start)
          .count();

  // Verify that TdClient::stop shuts down cleanly and quickly (< 1000ms)
  TEST_ASSERT(elapsed_ms < 1000);
  std::cout << "[PASS] test_td_client_flush_timing (elapsed: " << elapsed_ms
            << "ms)\n";

  // Second call to stop should be a fast no-op since client is already stopped
  auto t2_start = std::chrono::steady_clock::now();
  client.stop();
  auto t2_end = std::chrono::steady_clock::now();

  auto elapsed2_ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(t2_end - t2_start)
          .count();
  TEST_ASSERT(elapsed2_ms < 200);
  std::cout << "[PASS] test_td_client_double_stop_idempotency\n";
}

void test_td_client_close_before_stop() {
  grm::Config cfg{};
  grm::TdClient client(cfg);
  auto start_res = client.start();
  TEST_ASSERT(start_res.has_value());

  // Trigger authorizationStateClosed while receiver_thread_ is running
  auto close_res = client.send_request("close", "{}", 2);
  TEST_ASSERT(close_res.has_value());
  client.stop();

  // Verify restart + stop also works cleanly without terminating
  auto restart_res = client.start();
  TEST_ASSERT(restart_res.has_value());
  client.stop();
  std::cout << "[PASS] test_td_client_close_before_stop\n";
}

int main() {
  std::cout << "Running TdClient flush and lifecycle unit tests...\n";
  test_td_client_flush_timing();
  test_td_client_close_before_stop();
  std::cout << "All TdClient flush unit tests passed successfully.\n";
  return 0;
}
