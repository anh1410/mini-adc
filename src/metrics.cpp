#include "metrics.hpp"
#include <sstream>

void Metrics::record_request() {
    total_requests_++;
}

void Metrics::record_backend_selected() {
    // Placeholder hook in case we want separate counters later.
}

void Metrics::record_response_time_ms(long long ms) {
    total_response_time_ms_ += ms;
}

std::string Metrics::render(LoadBalancer& lb, Waf& waf) const {
    std::ostringstream out;

    long long total = total_requests_.load();
    long long total_time = total_response_time_ms_.load();
    double avg_ms = total > 0 ? (double)total_time / (double)total : 0.0;

    out << "# HELP miniadc_requests_total Total number of requests handled\n";
    out << "# TYPE miniadc_requests_total counter\n";
    out << "miniadc_requests_total " << total << "\n";

    out << "# HELP miniadc_avg_response_ms Average backend response time in ms\n";
    out << "# TYPE miniadc_avg_response_ms gauge\n";
    out << "miniadc_avg_response_ms " << avg_ms << "\n";

    out << "# HELP miniadc_waf_blocked_total Requests blocked by the WAF\n";
    out << "# TYPE miniadc_waf_blocked_total counter\n";
    out << "miniadc_waf_blocked_total " << waf.blocked_count() << "\n";

    for (auto& b : lb.backends()) {
        out << "miniadc_backend_healthy{backend=\"" << b->host << ":" << b->port
            << "\"} " << (b->healthy.load() ? 1 : 0) << "\n";
        out << "miniadc_backend_active_connections{backend=\"" << b->host << ":" << b->port
            << "\"} " << b->active_connections.load() << "\n";
        out << "miniadc_backend_requests_total{backend=\"" << b->host << ":" << b->port
            << "\"} " << b->total_requests.load() << "\n";
    }

    return out.str();
}
