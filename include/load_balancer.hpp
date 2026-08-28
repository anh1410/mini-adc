#pragma once
#include <vector>
#include <memory>
#include <atomic>
#include <string>
#include "backend.hpp"

enum class Strategy {
    RoundRobin,
    LeastConnections,
    WeightedRoundRobin
};

Strategy strategy_from_string(const std::string& s);

// Owns the pool of backends and decides which one gets the next request.
class LoadBalancer {
public:
    LoadBalancer(Strategy strategy);

    void add_backend(const std::string& host, unsigned short port, int weight = 1);

    // Returns nullptr if no healthy backend is available.
    Backend* pick();

    std::vector<std::unique_ptr<Backend>>& backends();

private:
    Backend* pick_round_robin();
    Backend* pick_least_connections();
    Backend* pick_weighted_round_robin();

    Strategy strategy_;
    std::vector<std::unique_ptr<Backend>> backends_;
    std::atomic<size_t> rr_index_{0};
    std::atomic<int> weighted_counter_{0};
};
