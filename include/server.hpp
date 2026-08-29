#pragma once
#include <asio.hpp>
#include "load_balancer.hpp"
#include "waf.hpp"
#include "metrics.hpp"
#include "config.hpp"

// Accepts incoming client connections on the main listen port and spins
// up a ProxySession for each one. Also runs a tiny second listener for
// the /metrics endpoint.
class Server {
public:
    Server(asio::io_context& io_ctx, const Config& config, LoadBalancer& lb, Waf& waf, Metrics& metrics);

private:
    // Opens, binds (without SO_REUSEADDR), and starts listening on the given
    // port. Throws asio::system_error immediately if the port is already in
    // use, instead of silently sharing it with another process.
    asio::ip::tcp::acceptor make_acceptor(unsigned short port);

    void accept_proxy_connections();
    void accept_metrics_connections();
    void handle_metrics_connection(std::shared_ptr<asio::ip::tcp::socket> socket);

    asio::io_context& io_ctx_;
    const Config& config_;
    LoadBalancer& lb_;
    Waf& waf_;
    Metrics& metrics_;

    asio::ip::tcp::acceptor proxy_acceptor_;
    asio::ip::tcp::acceptor metrics_acceptor_;
};
