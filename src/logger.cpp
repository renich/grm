/// @file logger.cpp
/// @brief Thread-safe logger implementation with thread-local RPC sink routing.
#include "grm/logger.hpp"
#include <format>
#include <iostream>
#include <mutex>
#include <utility>

namespace grm::log {

namespace {

struct LoggerState {
  VerbosityLevel verbosity{VerbosityLevel::Normal};
  std::mutex mutex;
};

struct ThreadLogContext {
  LogSinkFn sink;
  std::optional<VerbosityLevel> verbosity;
};

LoggerState &get_state() {
  static LoggerState state;
  return state;
}

ThreadLogContext &thread_context() {
  thread_local ThreadLogContext ctx;
  return ctx;
}

void emit_log(VerbosityLevel min_level, std::string_view tag,
              std::string_view msg) {
  if (get_verbosity() < min_level) {
    return;
  }
  const std::string line = std::format("[{}] {}\n", tag, msg);
  if (auto &tl = thread_context(); tl.sink) {
    tl.sink(line);
    return;
  }
  auto &state = get_state();
  std::scoped_lock lock(state.mutex);
  std::cerr << line;
}

} // namespace

ScopedThreadLogSink::ScopedThreadLogSink(LogSinkFn sink) {
  auto &tl = thread_context();
  prev_sink_ = std::move(tl.sink);
  prev_verbosity_ = tl.verbosity;
  tl.sink = std::move(sink);
}

ScopedThreadLogSink::ScopedThreadLogSink(LogSinkFn sink,
                                         VerbosityLevel thread_verbosity) {
  auto &tl = thread_context();
  prev_sink_ = std::move(tl.sink);
  prev_verbosity_ = tl.verbosity;
  tl.sink = std::move(sink);
  tl.verbosity = thread_verbosity;
}

ScopedThreadLogSink::~ScopedThreadLogSink() {
  auto &tl = thread_context();
  tl.sink = std::move(prev_sink_);
  tl.verbosity = prev_verbosity_;
}

void set_verbosity(VerbosityLevel level) {
  auto &state = get_state();
  std::scoped_lock lock(state.mutex);
  state.verbosity = level;
}

VerbosityLevel get_verbosity() {
  if (const auto &tl = thread_context(); tl.verbosity.has_value()) {
    return *tl.verbosity;
  }
  auto &state = get_state();
  std::scoped_lock lock(state.mutex);
  return state.verbosity;
}

void info(std::string_view msg) {
  emit_log(VerbosityLevel::Normal, "INFO", msg);
}

void warn(std::string_view msg) {
  emit_log(VerbosityLevel::Normal, "WARN", msg);
}

void error(std::string_view msg) {
  emit_log(VerbosityLevel::Quiet, "ERROR", msg);
}

void auth(std::string_view msg) {
  emit_log(VerbosityLevel::Normal, "AUTH", msg);
}

void verbose(std::string_view msg) {
  emit_log(VerbosityLevel::Verbose, "VERBOSE", msg);
}

void debug(std::string_view msg) {
  emit_log(VerbosityLevel::Debug, "DEBUG", msg);
}

} // namespace grm::log
