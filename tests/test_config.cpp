#include "doctest.h"
#include "config.hpp"
#include <stdexcept>

namespace {
Config make_valid_config() {
    Config cfg;
    cfg.listen_port = 8080;
    cfg.metrics_port = 9090;
    cfg.strategy = "round_robin";
    cfg.backends.push_back({"127.0.0.1", 9001, 1});
    return cfg;
}

// doctest's CHECK_THROWS_AS macro trips a template instantiation error with
// this compiler version, so check manually instead.
template <typename F>
bool throws_runtime_error(F&& fn) {
    try {
        fn();
    } catch (const std::runtime_error&) {
        return true;
    }
    return false;
}
}

TEST_CASE("a well-formed config passes validation") {
    Config cfg = make_valid_config();
    CHECK_NOTHROW(cfg.validate());
}

TEST_CASE("unknown strategy is rejected") {
    Config cfg = make_valid_config();
    cfg.strategy = "random_pick";
    CHECK(throws_runtime_error([&] { cfg.validate(); }));
}

TEST_CASE("listen_port and metrics_port colliding is rejected") {
    Config cfg = make_valid_config();
    cfg.metrics_port = cfg.listen_port;
    CHECK(throws_runtime_error([&] { cfg.validate(); }));
}

TEST_CASE("empty backend pool is rejected") {
    Config cfg = make_valid_config();
    cfg.backends.clear();
    CHECK(throws_runtime_error([&] { cfg.validate(); }));
}

TEST_CASE("backend with empty host is rejected") {
    Config cfg = make_valid_config();
    cfg.backends[0].host = "";
    CHECK(throws_runtime_error([&] { cfg.validate(); }));
}

TEST_CASE("backend with port 0 is rejected") {
    Config cfg = make_valid_config();
    cfg.backends[0].port = 0;
    CHECK(throws_runtime_error([&] { cfg.validate(); }));
}

TEST_CASE("backend with non-positive weight is rejected") {
    Config cfg = make_valid_config();
    cfg.backends[0].weight = 0;
    CHECK(throws_runtime_error([&] { cfg.validate(); }));
}

TEST_CASE("non-positive health check interval is rejected") {
    Config cfg = make_valid_config();
    cfg.health_check_interval_seconds = 0;
    CHECK(throws_runtime_error([&] { cfg.validate(); }));
}

TEST_CASE("non-positive health check failure threshold is rejected") {
    Config cfg = make_valid_config();
    cfg.health_check_failure_threshold = -1;
    CHECK(throws_runtime_error([&] { cfg.validate(); }));
}

TEST_CASE("non-positive WAF rate limit is rejected") {
    Config cfg = make_valid_config();
    cfg.waf_rate_limit_per_ip = 0;
    CHECK(throws_runtime_error([&] { cfg.validate(); }));
}

TEST_CASE("non-positive WAF rate limit window is rejected") {
    Config cfg = make_valid_config();
    cfg.waf_rate_limit_window_seconds = 0;
    CHECK(throws_runtime_error([&] { cfg.validate(); }));
}

TEST_CASE("load_from_file reports a clear error for a missing file") {
    CHECK(throws_runtime_error([] { Config::load_from_file("this/path/does/not/exist.yaml"); }));
}
