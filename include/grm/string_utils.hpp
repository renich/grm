/// @file string_utils.hpp
/// @brief Allocation-free integer parsing, whitespace trimming, and ASCII case
/// helpers.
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

/// Returns a lowercase copy of `s`, transforming only ASCII `A`-`Z`.
[[nodiscard]] inline std::string to_lower_ascii(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (const char ch : s) {
    out.push_back((ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch + ('a' - 'A'))
                                           : ch);
  }
  return out;
}

/// Case-insensitive ASCII equality comparison without heap allocation.
[[nodiscard]] inline bool iequals_ascii(std::string_view a,
                                        std::string_view b) noexcept {
  if (a.size() != b.size()) {
    return false;
  }
  auto to_low = [](char ch) noexcept -> char {
    return (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch + ('a' - 'A')) : ch;
  };
  for (size_t i = 0; i < a.size(); ++i) {
    if (to_low(a[i]) != to_low(b[i])) {
      return false;
    }
  }
  return true;
}

} // namespace str

using str::parse_int32;
using str::parse_int64;
using str::trim;

} // namespace grm
