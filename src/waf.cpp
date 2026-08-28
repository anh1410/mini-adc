#include "waf.hpp"
#include <algorithm>
#include <cctype>

Waf::Waf(int rate_limit_per_ip, int rate_limit_window_seconds)
    : rate_limit_per_ip_(rate_limit_per_ip),
      rate_limit_window_seconds_(rate_limit_window_seconds) {}

void Waf::add_block_pattern(const std::string& pattern) {
    // Store lowercased so matching is case-insensitive.
    std::string lower = pattern;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    block_patterns_.push_back(lower);
}

namespace {
// Decode %XX and '+' so attackers can't dodge the block patterns just by
// URL-encoding their payload (e.g. "%27" instead of "'").
std::string url_decode(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() &&
            std::isxdigit((unsigned char)s[i + 1]) && std::isxdigit((unsigned char)s[i + 2])) {
            int value = std::stoi(s.substr(i + 1, 2), nullptr, 16);
            out += (char)value;
            i += 2;
        } else if (s[i] == '+') {
            out += ' ';
        } else {
            out += s[i];
        }
    }
    return out;
}
}

bool Waf::matches_block_pattern(const std::string& haystack) const {
    std::string lower = url_decode(haystack);
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);

    for (const auto& pattern : block_patterns_) {
        if (lower.find(pattern) != std::string::npos) {
            return true;
        }
    }
    return false;
}

// Simple fixed-window counter per IP: reset the count once the window elapses.
bool Waf::exceeds_rate_limit(const std::string& ip) {
    std::lock_guard<std::mutex> lock(rate_mutex_);
    auto now = std::chrono::steady_clock::now();

    auto& state = rate_map_[ip];
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - state.window_start).count();

    if (elapsed >= rate_limit_window_seconds_) {
        state.window_start = now;
        state.count = 0;
    }

    state.count++;
    return state.count > rate_limit_per_ip_;
}

WafVerdict Waf::inspect(const HttpRequest& req) {
    if (exceeds_rate_limit(req.client_ip)) {
        blocked_count_++;
        return {false, "rate limit exceeded for " + req.client_ip};
    }

    // Check path + query string against block patterns.
    if (matches_block_pattern(req.path)) {
        blocked_count_++;
        return {false, "malicious pattern in path"};
    }

    // Check body for injection attempts (e.g. POST form data).
    if (!req.body.empty() && matches_block_pattern(req.body)) {
        blocked_count_++;
        return {false, "malicious pattern in body"};
    }

    // Check headers (e.g. suspicious User-Agent).
    for (const auto& [key, value] : req.headers) {
        if (matches_block_pattern(value)) {
            blocked_count_++;
            return {false, "malicious pattern in header: " + key};
        }
    }

    return {true, ""};
}
