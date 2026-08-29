#pragma once
#include <string>
#include <vector>

struct BackendConfig {
    std::string host;
    unsigned short port;
    int weight = 1;
};

struct RouteConfig {
    std::string path_prefix; // e.g. "/api/users"
    std::string pool_name;   // which backend pool this maps to (default: "default")
};

struct Config {
    unsigned short listen_port = 8080;
    unsigned short metrics_port = 9090;
    std::string strategy = "round_robin";

    int health_check_interval_seconds = 5;
    int health_check_failure_threshold = 3;

    int waf_rate_limit_per_ip = 100;
    int waf_rate_limit_window_seconds = 1;
    std::vector<std::string> waf_block_patterns;

    std::string api_key; // if non-empty, required via X-API-Key header

    std::vector<BackendConfig> backends;

    static Config load_from_file(const std::string& path);

    // Checks the loaded values make sense (valid strategy name, at least one
    // backend, sane port numbers, no negative intervals, etc.). Throws
    // std::runtime_error with a human-readable message on the first problem
    // found, so startup fails fast with a clear reason instead of the
    // program crashing or misbehaving later.
    void validate() const;
};
