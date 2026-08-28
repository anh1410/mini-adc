#include "server.hpp"
#include "proxy_session.hpp"
#include <iostream>
#include <sstream>

Server::Server(asio::io_context& io_ctx, const Config& config, LoadBalancer& lb, Waf& waf, Metrics& metrics)
    : io_ctx_(io_ctx), config_(config), lb_(lb), waf_(waf), metrics_(metrics),
      proxy_acceptor_(io_ctx, asio::ip::tcp::endpoint(asio::ip::tcp::v4(), config.listen_port)),
      metrics_acceptor_(io_ctx, asio::ip::tcp::endpoint(asio::ip::tcp::v4(), config.metrics_port)) {
    accept_proxy_connections();
    accept_metrics_connections();

    std::cout << "[server] proxy listening on port " << config.listen_port << "\n";
    std::cout << "[server] metrics listening on port " << config.metrics_port << " (GET /metrics)\n";
}

void Server::accept_proxy_connections() {
    proxy_acceptor_.async_accept(
        [this](std::error_code ec, asio::ip::tcp::socket socket) {
            if (!ec) {
                std::make_shared<ProxySession>(std::move(socket), lb_, waf_, metrics_, config_)->start();
            }
            accept_proxy_connections();
        });
}

void Server::accept_metrics_connections() {
    metrics_acceptor_.async_accept(
        [this](std::error_code ec, asio::ip::tcp::socket socket) {
            if (!ec) {
                handle_metrics_connection(std::make_shared<asio::ip::tcp::socket>(std::move(socket)));
            }
            accept_metrics_connections();
        });
}

void Server::handle_metrics_connection(std::shared_ptr<asio::ip::tcp::socket> socket) {
    auto buf = std::make_shared<asio::streambuf>();
    asio::async_read_until(*socket, *buf, "\r\n\r\n",
        [this, socket, buf](std::error_code ec, std::size_t) {
            if (ec) return;

            std::string body = metrics_.render(lb_, waf_);
            auto out = std::make_shared<std::string>();
            *out += "HTTP/1.1 200 OK\r\n";
            *out += "Content-Type: text/plain\r\n";
            *out += "Content-Length: " + std::to_string(body.size()) + "\r\n";
            *out += "Connection: close\r\n\r\n";
            *out += body;

            asio::async_write(*socket, asio::buffer(*out),
                [socket, out](std::error_code, std::size_t) {
                    std::error_code ignore;
                    socket->close(ignore);
                });
        });
}
