/// @file logger.hpp
/// @brief Structured stderr/journald logger with verbosity levels and
/// thread-local RPC sink routing.
#ifndef GRM_LOGGER_HPP
#define GRM_LOGGER_HPP

#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

namespace grm::log {

enum class VerbosityLevel : std::uint8_t {
  Quiet = 0,
  Normal = 1,
  Verbose = 2,
  Debug = 3,
};

using LogSinkFn = std::function<void(std::string_view)>;

/// RAII guard routing `grm::log::*` messages on the calling thread (and
/// optionally overriding thread verbosity) without touching global `std::cerr`.
class ScopedThreadLogSink {
public:
  explicit ScopedThreadLogSink(LogSinkFn sink);
  ScopedThreadLogSink(LogSinkFn sink, VerbosityLevel thread_verbosity);
  ~ScopedThreadLogSink();

  ScopedThreadLogSink(const ScopedThreadLogSink &) = delete;
  ScopedThreadLogSink &operator=(const ScopedThreadLogSink &) = delete;
  ScopedThreadLogSink(ScopedThreadLogSink &&) = delete;
  ScopedThreadLogSink &operator=(ScopedThreadLogSink &&) = delete;

private:
  LogSinkFn prev_sink_;
  std::optional<VerbosityLevel> prev_verbosity_;
};

void set_verbosity(VerbosityLevel level);
[[nodiscard]] VerbosityLevel get_verbosity();

void info(std::string_view msg);
void warn(std::string_view msg);
void error(std::string_view msg);
void auth(std::string_view msg);
void verbose(std::string_view msg);
void debug(std::string_view msg);

} // namespace grm::log

#endif // GRM_LOGGER_HPP
