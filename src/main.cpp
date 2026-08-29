#include <asio.hpp>
#include <iostream>
#include <thread>
#include <vector>
#include "config.hpp"
#include "load_balancer.hpp"
#include "health_checker.hpp"
#include "waf.hpp"
#include "metrics.hpp"
#include "server.hpp"

int main(int argc, char** argv) {
    std::string config_path = (argc > 1) ? argv[1] : "config/config.yaml";

    Config config;
    try {
        config = Config::load_from_file(config_path);
        config.validate();
    } catch (const std::exception& e) {
        std::cerr << "Failed to load config '" << config_path << "': " << e.what() << "\n";
        return 1;
    }

    LoadBalancer lb(strategy_from_string(config.strategy));
    for (auto& b : config.backends) {
        lb.add_backend(b.host, b.port, b.weight);
        std::cout << "[config] backend " << b.host << ":" << b.port
                  << " (weight " << b.weight << ")\n";
    }

    Waf waf(config.waf_rate_limit_per_ip, config.waf_rate_limit_window_seconds);
    for (auto& pattern : config.waf_block_patterns) {
        waf.add_block_pattern(pattern);
    }

    Metrics metrics;

    HealthChecker health_checker(lb, config.health_check_interval_seconds,
                                  config.health_check_failure_threshold);
    health_checker.start();

    try {
        asio::io_context io_ctx;
        Server server(io_ctx, config, lb, waf, metrics);

        // Run the io_context on multiple threads so many connections can be
        // handled concurrently without one-thread-per-connection.
        unsigned int thread_count = std::max(2u, std::thread::hardware_concurrency());
        std::vector<std::thread> pool;
        for (unsigned int i = 0; i < thread_count - 1; ++i) {
            pool.emplace_back([&io_ctx]() { io_ctx.run(); });
        }
        io_ctx.run();

        for (auto& t : pool) t.join();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << "\n";
        health_checker.stop();
        return 1;
    }

    health_checker.stop();
    return 0;
}
