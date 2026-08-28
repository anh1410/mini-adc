#include "load_balancer.hpp"
#include <algorithm>
#include <limits>

Strategy strategy_from_string(const std::string& s) {
    if (s == "least_connections") return Strategy::LeastConnections;
    if (s == "weighted_round_robin") return Strategy::WeightedRoundRobin;
    return Strategy::RoundRobin;
}

LoadBalancer::LoadBalancer(Strategy strategy) : strategy_(strategy) {}

void LoadBalancer::add_backend(const std::string& host, unsigned short port, int weight) {
    backends_.push_back(std::make_unique<Backend>(host, port, weight));
}

std::vector<std::unique_ptr<Backend>>& LoadBalancer::backends() {
    return backends_;
}

Backend* LoadBalancer::pick() {
    if (backends_.empty()) return nullptr;

    switch (strategy_) {
        case Strategy::LeastConnections:
            return pick_least_connections();
        case Strategy::WeightedRoundRobin:
            return pick_weighted_round_robin();
        case Strategy::RoundRobin:
        default:
            return pick_round_robin();
    }
}

// Cycle through backends in order, skipping unhealthy ones.
Backend* LoadBalancer::pick_round_robin() {
    size_t n = backends_.size();
    for (size_t attempts = 0; attempts < n; ++attempts) {
        size_t idx = rr_index_.fetch_add(1) % n;
        if (backends_[idx]->healthy.load()) {
            return backends_[idx].get();
        }
    }
    return nullptr;
}

// Pick the healthy backend with the fewest currently active connections.
Backend* LoadBalancer::pick_least_connections() {
    Backend* best = nullptr;
    int best_count = std::numeric_limits<int>::max();
    for (auto& b : backends_) {
        if (!b->healthy.load()) continue;
        int count = b->active_connections.load();
        if (count < best_count) {
            best_count = count;
            best = b.get();
        }
    }
    return best;
}

// Weighted round robin: backends with higher weight get picked proportionally
// more often. Implemented with a simple expanding counter over cumulative weights.
Backend* LoadBalancer::pick_weighted_round_robin() {
    int total_weight = 0;
    for (auto& b : backends_) {
        if (b->healthy.load()) total_weight += b->weight;
    }
    if (total_weight <= 0) return nullptr;

    int target = weighted_counter_.fetch_add(1) % total_weight;
    int cumulative = 0;
    for (auto& b : backends_) {
        if (!b->healthy.load()) continue;
        cumulative += b->weight;
        if (target < cumulative) {
            return b.get();
        }
    }
    return nullptr;
}
