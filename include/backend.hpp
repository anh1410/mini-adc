#pragma once
#include <string>
#include <atomic>

// One real server behind the load balancer.
struct Backend {
    std::string host;
    unsigned short port;
    int weight = 1;

    std::atomic<bool> healthy{true};
    std::atomic<int> active_connections{0};
    std::atomic<long long> total_requests{0};

    Backend(std::string h, unsigned short p, int w = 1)
        : host(std::move(h)), port(p), weight(w) {}

    // Backend is not copyable because of the atomics, but we need to store
    // these in a vector, so provide a way to move/construct safely via pointers.
    Backend(const Backend&) = delete;
    Backend& operator=(const Backend&) = delete;
};
