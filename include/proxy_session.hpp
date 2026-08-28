#pragma once
#include <asio.hpp>
#include <memory>
#include "load_balancer.hpp"
#include "waf.hpp"
#include "metrics.hpp"
#include "config.hpp"

// Handles the full lifecycle of ONE client connection:
// read request -> WAF check -> pick backend -> forward -> relay response.
// Uses async Asio calls so one session never blocks the thread while
// waiting on network I/O -- many sessions share the same io_context.
class ProxySession : public std::enable_shared_from_this<ProxySession> {
public:
    ProxySession(asio::ip::tcp::socket client_socket,
                 LoadBalancer& lb,
                 Waf& waf,
                 Metrics& metrics,
                 const Config& config);

    void start();

private:
    void read_request();
    void handle_request_parsed();
    void connect_to_backend();
    void forward_request();
    void relay_response();
    void fail(const std::string& stage, const std::error_code& ec);
    void send_simple_response(int status_code, const std::string& reason, const std::string& body);

    asio::ip::tcp::socket client_socket_;
    asio::ip::tcp::socket backend_socket_;
    LoadBalancer& lb_;
    Waf& waf_;
    Metrics& metrics_;
    const Config& config_;

    asio::streambuf request_buf_;
    asio::streambuf response_buf_;
    HttpRequest request_;
    Backend* chosen_backend_ = nullptr;

    std::chrono::steady_clock::time_point start_time_;
};
