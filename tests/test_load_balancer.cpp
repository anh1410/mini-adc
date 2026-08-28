#include "doctest.h"
#include "load_balancer.hpp"

TEST_CASE("round robin cycles through backends in order") {
    LoadBalancer lb(Strategy::RoundRobin);
    lb.add_backend("127.0.0.1", 9001);
    lb.add_backend("127.0.0.1", 9002);
    lb.add_backend("127.0.0.1", 9003);

    Backend* first = lb.pick();
    Backend* second = lb.pick();
    Backend* third = lb.pick();
    Backend* fourth = lb.pick(); // should wrap back to the first backend

    CHECK(first != nullptr);
    CHECK(second != nullptr);
    CHECK(third != nullptr);
    CHECK(first != second);
    CHECK(second != third);
    CHECK(fourth == first);
}

TEST_CASE("round robin skips unhealthy backends") {
    LoadBalancer lb(Strategy::RoundRobin);
    lb.add_backend("127.0.0.1", 9001);
    lb.add_backend("127.0.0.1", 9002);

    lb.backends()[0]->healthy = false;

    Backend* picked = lb.pick();
    REQUIRE(picked != nullptr);
    CHECK(picked->port == 9002);
}

TEST_CASE("pick returns nullptr when no backends are healthy") {
    LoadBalancer lb(Strategy::RoundRobin);
    lb.add_backend("127.0.0.1", 9001);
    lb.backends()[0]->healthy = false;

    CHECK(lb.pick() == nullptr);
}

TEST_CASE("pick returns nullptr with an empty pool") {
    LoadBalancer lb(Strategy::RoundRobin);
    CHECK(lb.pick() == nullptr);
}

TEST_CASE("least connections picks the backend with the fewest active connections") {
    LoadBalancer lb(Strategy::LeastConnections);
    lb.add_backend("127.0.0.1", 9001);
    lb.add_backend("127.0.0.1", 9002);
    lb.add_backend("127.0.0.1", 9003);

    lb.backends()[0]->active_connections = 5;
    lb.backends()[1]->active_connections = 1;
    lb.backends()[2]->active_connections = 3;

    Backend* picked = lb.pick();
    REQUIRE(picked != nullptr);
    CHECK(picked->port == 9002);
}

TEST_CASE("weighted round robin favors higher-weight backends over many picks") {
    LoadBalancer lb(Strategy::WeightedRoundRobin);
    lb.add_backend("127.0.0.1", 9001, /*weight=*/3);
    lb.add_backend("127.0.0.1", 9002, /*weight=*/1);

    int count_9001 = 0, count_9002 = 0;
    for (int i = 0; i < 40; ++i) {
        Backend* picked = lb.pick();
        REQUIRE(picked != nullptr);
        if (picked->port == 9001) count_9001++;
        else count_9002++;
    }

    // With a 3:1 weight ratio, backend 9001 should get roughly 3x the traffic.
    CHECK(count_9001 > count_9002);
    CHECK(count_9001 == 30);
    CHECK(count_9002 == 10);
}

TEST_CASE("strategy_from_string maps config names to the right strategy") {
    CHECK(strategy_from_string("round_robin") == Strategy::RoundRobin);
    CHECK(strategy_from_string("least_connections") == Strategy::LeastConnections);
    CHECK(strategy_from_string("weighted_round_robin") == Strategy::WeightedRoundRobin);
    CHECK(strategy_from_string("something_unknown") == Strategy::RoundRobin);
}
