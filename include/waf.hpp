#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <mutex>
#include <chrono>
#include <atomic>

struct HttpRequest {
    std::string method;
    std::string path;
    std::string version;
    std::unordered_map<std::string, std::string> headers;
    std::string body;
    std::string client_ip;
};

struct WafVerdict {
    bool allowed;
    std::string reason; // populated when allowed == false
};

// Inspects incoming requests for known attack signatures and enforces
// a simple per-IP rate limit before anything is forwarded to a backend.
class Waf {
public:
    Waf(int rate_limit_per_ip, int rate_limit_window_seconds);

    void add_block_pattern(const std::string& pattern);

    WafVerdict inspect(const HttpRequest& req);

    long long blocked_count() const { return blocked_count_; }

private:
    bool matches_block_pattern(const std::string& haystack) const;
    bool exceeds_rate_limit(const std::string& ip);

    std::vector<std::string> block_patterns_;

    int rate_limit_per_ip_;
    int rate_limit_window_seconds_;

    struct RateState {
        int count = 0;
        std::chrono::steady_clock::time_point window_start;
    };
    std::unordered_map<std::string, RateState> rate_map_;
    std::mutex rate_mutex_;

    std::atomic<long long> blocked_count_{0};
};
