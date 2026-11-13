#include "grm/list_options.hpp"
#include "grm/app.hpp"
#include <algorithm>
#include <charconv>
#include <format>
#include <ranges>

namespace grm {

namespace {

[[nodiscard]] std::expected<int32_t, std::string>
parse_int32_local(std::string_view str) {
  int32_t val = 0;
  auto [ptr, ec] = std::from_chars(str.data(), str.data() + str.size(), val);
  if (ec != std::errc{} || ptr != str.data() + str.size()) {
    return std::unexpected("Invalid integer: " + std::string(str));
  }
  return val;
}

[[nodiscard]] std::expected<int64_t, std::string>
parse_int64_local(std::string_view str) {
  int64_t val = 0;
  auto [ptr, ec] = std::from_chars(str.data(), str.data() + str.size(), val);
  if (ec != std::errc{} || ptr != str.data() + str.size()) {
    return std::unexpected("Invalid integer: " + std::string(str));
  }
  return val;
}

[[nodiscard]] std::expected<SortOrder, std::string>
parse_sort_order(std::string_view val) {
  if (val == "asc") {
    return SortOrder::Asc;
  }
  if (val == "desc") {
    return SortOrder::Desc;
  }
  return std::unexpected("Invalid --sort value '" + std::string(val) +
                         "': expected 'asc' or 'desc'");
}

} // namespace

std::expected<ListOptions, std::string>
ListOptions::parse(const std::vector<std::string> &args,
                   std::vector<std::string> &positional_args) {
  ListOptions opts;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg(args[i]);
    if (arg == "-n" || arg == "--limit") {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + args[i]);
      }
      auto lim = parse_int32_local(args[++i]);
      if (!lim) {
        return std::unexpected(lim.error());
      }
      if (*lim <= 0) {
        return std::unexpected("Limit must be a positive integer");
      }
      opts.limit = *lim;
    } else if (arg.starts_with("--limit=")) {
      auto lim = parse_int32_local(arg.substr(8));
      if (!lim) {
        return std::unexpected(lim.error());
      }
      if (*lim <= 0) {
        return std::unexpected("Limit must be a positive integer");
      }
      opts.limit = *lim;
    } else if (arg == "-t" || arg == "--topic") {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + args[i]);
      }
      auto tid = parse_int64_local(args[++i]);
      if (!tid) {
        return std::unexpected(tid.error());
      }
      opts.topic_id = *tid;
    } else if (arg.starts_with("--topic=")) {
      auto tid = parse_int64_local(arg.substr(8));
      if (!tid) {
        return std::unexpected(tid.error());
      }
      opts.topic_id = *tid;
    } else if (arg == "-S" || arg == "--since") {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + args[i]);
      }
      auto ts = App::parse_since_timestamp(args[++i]);
      if (!ts) {
        return std::unexpected(ts.error());
      }
      opts.since_timestamp = *ts;
    } else if (arg.starts_with("--since=")) {
      auto ts = App::parse_since_timestamp(arg.substr(8));
      if (!ts) {
        return std::unexpected(ts.error());
      }
      opts.since_timestamp = *ts;
    } else if (arg == "-U" || arg == "--until") {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + args[i]);
      }
      auto ts = App::parse_since_timestamp(args[++i]);
      if (!ts) {
        return std::unexpected(ts.error());
      }
      opts.until_timestamp = *ts;
    } else if (arg.starts_with("--until=")) {
      auto ts = App::parse_since_timestamp(arg.substr(8));
      if (!ts) {
        return std::unexpected(ts.error());
      }
      opts.until_timestamp = *ts;
    } else if (arg == "-f" || arg == "--filter" || arg == "--sender") {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for " + args[i]);
      }
      opts.filter_patterns.emplace_back(args[++i]);
    } else if (arg.starts_with("-f=") || arg.starts_with("--filter=") ||
               arg.starts_with("--sender=")) {
      const size_t eq = arg.find('=');
      opts.filter_patterns.emplace_back(arg.substr(eq + 1));
    } else if (arg == "-r" || arg == "--reverse") {
      opts.reverse_order = true;
    } else if (arg == "--has-media") {
      opts.has_media = true;
    } else if (arg == "--unread") {
      opts.unread_only = true;
    } else if (arg == "--sort") {
      if (i + 1 >= args.size()) {
        return std::unexpected("Missing value for --sort");
      }
      auto s = parse_sort_order(args[++i]);
      if (!s) {
        return std::unexpected(s.error());
      }
      opts.sort_order = *s;
      opts.sort_explicit = true;
      opts.reverse_order = (*s == SortOrder::Asc);
    } else if (arg.starts_with("--sort=")) {
      auto s = parse_sort_order(arg.substr(7));
      if (!s) {
        return std::unexpected(s.error());
      }
      opts.sort_order = *s;
      opts.sort_explicit = true;
      opts.reverse_order = (*s == SortOrder::Asc);
    } else if (arg == "--") {
      for (size_t j = i + 1; j < args.size(); ++j) {
        positional_args.push_back(args[j]);
      }
      break;
    } else if (arg.starts_with('-')) {
      if (parse_int64_local(arg).has_value()) {
        positional_args.push_back(args[i]);
      } else {
        return std::unexpected("Unknown option: " + args[i]);
      }
    } else {
      positional_args.push_back(args[i]);
    }
  }

  if (!opts.filter_patterns.empty()) {
    std::string combined;
    for (size_t i = 0; i < opts.filter_patterns.size(); ++i) {
      if (i > 0) {
        combined += '|';
      }
      combined += std::format("({})", opts.filter_patterns[i]);
    }
    try {
      opts.compiled_filter_regex = std::regex(combined, std::regex::icase);
      opts.has_filter = true;
    } catch (const std::regex_error &e) {
      return std::unexpected("Invalid filter pattern: " +
                             std::string(e.what()));
    }
  }

  return opts;
}

bool ListOptions::matches_filter(std::string_view text) const {
  if (!has_filter) {
    return true;
  }
  return std::regex_search(text.begin(), text.end(), compiled_filter_regex);
}

bool ListOptions::matches_filter_multi(
    const std::vector<std::string_view> &texts) const {
  if (!has_filter) {
    return true;
  }
  return std::ranges::any_of(texts, [this](std::string_view txt) {
    return !txt.empty() &&
           std::regex_search(txt.begin(), txt.end(), compiled_filter_regex);
  });
}

bool ListOptions::matches_since(int64_t timestamp) const {
  if (since_timestamp <= 0) {
    return true;
  }
  return timestamp >= since_timestamp;
}

bool ListOptions::matches_until(int64_t timestamp) const {
  if (until_timestamp <= 0) {
    return true;
  }
  return timestamp <= until_timestamp;
}

bool ListOptions::matches_time_range(int64_t timestamp) const {
  return matches_since(timestamp) && matches_until(timestamp);
}

} // namespace grm
