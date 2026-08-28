#include "health_checker.hpp"
#include <iostream>
#include <unordered_map>

HealthChecker::HealthChecker(LoadBalancer& lb, int interval_seconds, int failure_threshold)
    : lb_(lb), interval_seconds_(interval_seconds), failure_threshold_(failure_threshold) {}

HealthChecker::~HealthChecker() {
    stop();
}

void HealthChecker::start() {
    running_ = true;
    thread_ = std::thread(&HealthChecker::run, this);
}

void HealthChecker::stop() {
    if (running_.exchange(false)) {
        if (thread_.joinable()) thread_.join();
    }
}

// Just tries to open a plain TCP connection. If the backend accepts it,
// we consider it "alive" for now (a real ADC would send an actual HTTP
// request to a /health path and check the status code).
bool HealthChecker::check_one(Backend& backend) {
    try {
        asio::ip::tcp::socket sock(io_ctx_);
        asio::ip::tcp::resolver resolver(io_ctx_);
        auto endpoints = resolver.resolve(backend.host, std::to_string(backend.port));

        asio::error_code ec;
        asio::connect(sock, endpoints, ec);
        if (ec) return false;

        sock.close();
        return true;
    } catch (...) {
        return false;
    }
}

void HealthChecker::run() {
    std::unordered_map<Backend*, int> consecutive_failures;

    while (running_.load()) {
        for (auto& b : lb_.backends()) {
            bool ok = check_one(*b);

            if (ok) {
                consecutive_failures[b.get()] = 0;
                if (!b->healthy.load()) {
                    b->healthy.store(true);
                    std::cout << "[health] " << b->host << ":" << b->port
                              << " is back UP\n";
                }
            } else {
                int fails = ++consecutive_failures[b.get()];
                if (fails >= failure_threshold_ && b->healthy.load()) {
                    b->healthy.store(false);
                    std::cout << "[health] " << b->host << ":" << b->port
                              << " marked DOWN after " << fails << " failed checks\n";
                }
            }
        }

        for (int i = 0; i < interval_seconds_ * 10 && running_.load(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
}
