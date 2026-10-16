#pragma once

#include <charconv>
#include <cstdint>
#include <expected>
#include <format>
#include <string>
#include <string_view>

namespace grm {
namespace str {

inline std::expected<int64_t, std::string> parse_int64(std::string_view input) {
  int64_t val = 0;
  auto [ptr, ec] =
      std::from_chars(input.data(), input.data() + input.size(), val);
  if (ec != std::errc{} || ptr != input.data() + input.size()) {
    return std::unexpected(std::format("Invalid integer: '{}'", input));
  }
  return val;
}

inline std::expected<int32_t, std::string> parse_int32(std::string_view input) {
  int32_t val = 0;
  auto [ptr, ec] =
      std::from_chars(input.data(), input.data() + input.size(), val);
  if (ec != std::errc{} || ptr != input.data() + input.size()) {
    return std::unexpected(std::format("Invalid integer: '{}'", input));
  }
  return val;
}

inline std::string_view trim(std::string_view s) noexcept {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t' ||
                        s.front() == '\r' || s.front() == '\n')) {
    s.remove_prefix(1);
  }
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' ||
                        s.back() == '\r' || s.back() == '\n')) {
    s.remove_suffix(1);
  }
  return s;
}

} // namespace str

using str::parse_int32;
using str::parse_int64;
using str::trim;

} // namespace grm
