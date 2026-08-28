#pragma once
#include <asio.hpp>
#include <thread>
#include <atomic>
#include <chrono>
#include "load_balancer.hpp"

// Periodically opens a TCP connection to each backend to see if it's alive.
// Runs on its own background thread so it never blocks the proxy's main loop.
class HealthChecker {
public:
    HealthChecker(LoadBalancer& lb, int interval_seconds, int failure_threshold = 3);
    ~HealthChecker();

    void start();
    void stop();

private:
    void run();
    bool check_one(Backend& backend);

    LoadBalancer& lb_;
    int interval_seconds_;
    int failure_threshold_;
    std::atomic<bool> running_{false};
    std::thread thread_;
    asio::io_context io_ctx_;
};
