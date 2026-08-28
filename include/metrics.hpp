#pragma once
#include <atomic>
#include <string>
#include "load_balancer.hpp"
#include "waf.hpp"

// Holds process-wide counters and renders them as a Prometheus-style
// text response for the /metrics endpoint.
class Metrics {
public:
    void record_request();
    void record_backend_selected();
    void record_response_time_ms(long long ms);

    std::string render(LoadBalancer& lb, Waf& waf) const;

private:
    std::atomic<long long> total_requests_{0};
    std::atomic<long long> total_response_time_ms_{0};
};
