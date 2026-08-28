#include "proxy_session.hpp"
#include <iostream>
#include <sstream>

ProxySession::ProxySession(asio::ip::tcp::socket client_socket,
                            LoadBalancer& lb,
                            Waf& waf,
                            Metrics& metrics,
                            const Config& config)
    : client_socket_(std::move(client_socket)),
      backend_socket_(client_socket_.get_executor()),
      lb_(lb), waf_(waf), metrics_(metrics), config_(config) {}

void ProxySession::start() {
    start_time_ = std::chrono::steady_clock::now();
    try {
        request_.client_ip = client_socket_.remote_endpoint().address().to_string();
    } catch (...) {
        request_.client_ip = "unknown";
    }
    read_request();
}

// Reads the request line + headers first (up to the blank line separator),
// then reads the body if Content-Length says there is one.
void ProxySession::read_request() {
    auto self(shared_from_this());
    asio::async_read_until(client_socket_, request_buf_, "\r\n\r\n",
        [this, self](std::error_code ec, std::size_t) {
            if (ec) { fail("read_request", ec); return; }

            std::istream stream(&request_buf_);
            std::string line;
            std::getline(stream, line);
            if (!line.empty() && line.back() == '\r') line.pop_back();

            std::istringstream request_line(line);
            request_line >> request_.method >> request_.path >> request_.version;

            while (std::getline(stream, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.empty()) break;
                auto colon = line.find(':');
                if (colon == std::string::npos) continue;
                std::string key = line.substr(0, colon);
                std::string value = line.substr(colon + 1);
                while (!value.empty() && value.front() == ' ') value.erase(value.begin());
                request_.headers[key] = value;
            }

            // Any body bytes already pulled into request_buf_ past the header
            // terminator become the start of the body.
            std::ostringstream leftover;
            leftover << &request_buf_;
            request_.body = leftover.str();

            auto it = request_.headers.find("Content-Length");
            if (it == request_.headers.end()) it = request_.headers.find("content-length");

            if (it != request_.headers.end()) {
                size_t content_length = std::stoul(it->second);
                if (request_.body.size() < content_length) {
                    size_t remaining = content_length - request_.body.size();
                    auto buf = std::make_shared<std::vector<char>>(remaining);
                    asio::async_read(client_socket_, asio::buffer(*buf),
                        [this, self, buf](std::error_code ec2, std::size_t n) {
                            if (ec2) { fail("read_body", ec2); return; }
                            request_.body.append(buf->data(), n);
                            handle_request_parsed();
                        });
                    return;
                }
            }

            handle_request_parsed();
        });
}

void ProxySession::handle_request_parsed() {
    metrics_.record_request();

    // API key check, if configured.
    if (!config_.api_key.empty()) {
        auto it = request_.headers.find("X-API-Key");
        if (it == request_.headers.end() || it->second != config_.api_key) {
            send_simple_response(401, "Unauthorized", "Missing or invalid API key\n");
            return;
        }
    }

    WafVerdict verdict = waf_.inspect(request_);
    if (!verdict.allowed) {
        std::cout << "[waf] blocked " << request_.client_ip << " " << request_.method
                  << " " << request_.path << " -- " << verdict.reason << "\n";
        send_simple_response(403, "Forbidden", "Request blocked by WAF: " + verdict.reason + "\n");
        return;
    }

    connect_to_backend();
}

void ProxySession::connect_to_backend() {
    chosen_backend_ = lb_.pick();
    if (!chosen_backend_) {
        send_simple_response(503, "Service Unavailable", "No healthy backends available\n");
        return;
    }

    chosen_backend_->active_connections++;
    chosen_backend_->total_requests++;

    auto self(shared_from_this());
    auto endpoints = std::make_shared<asio::ip::tcp::resolver::results_type>();
    auto resolver = std::make_shared<asio::ip::tcp::resolver>(client_socket_.get_executor());

    resolver->async_resolve(chosen_backend_->host, std::to_string(chosen_backend_->port),
        [this, self, resolver](std::error_code ec, asio::ip::tcp::resolver::results_type results) {
            if (ec) { fail("resolve_backend", ec); return; }

            asio::async_connect(backend_socket_, results,
                [this, self](std::error_code ec2, const asio::ip::tcp::endpoint&) {
                    if (ec2) { fail("connect_backend", ec2); return; }
                    forward_request();
                });
        });
}

void ProxySession::forward_request() {
    auto self(shared_from_this());

    auto out = std::make_shared<std::string>();
    *out += request_.method + " " + request_.path + " " + request_.version + "\r\n";
    for (auto& [key, value] : request_.headers) {
        *out += key + ": " + value + "\r\n";
    }
    *out += "\r\n";
    *out += request_.body;

    asio::async_write(backend_socket_, asio::buffer(*out),
        [this, self, out](std::error_code ec, std::size_t) {
            if (ec) { fail("forward_request", ec); return; }
            relay_response();
        });
}

// Reads whatever the backend sends and streams it straight back to the
// client until the backend closes the connection (simple, not chunked-aware).
void ProxySession::relay_response() {
    auto self(shared_from_this());
    auto buf = std::make_shared<std::array<char, 8192>>();

    auto reader = std::make_shared<std::function<void()>>();
    *reader = [this, self, buf, reader]() {
        backend_socket_.async_read_some(asio::buffer(*buf),
            [this, self, buf, reader](std::error_code ec, std::size_t n) {
                if (n > 0) {
                    asio::async_write(client_socket_, asio::buffer(buf->data(), n),
                        [this, self, reader](std::error_code wec, std::size_t) {
                            if (wec) { fail("relay_write", wec); return; }
                            (*reader)();
                        });
                    return;
                }

                // Backend done or errored -- close out this session.
                auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - start_time_).count();
                metrics_.record_response_time_ms(elapsed);

                if (chosen_backend_) chosen_backend_->active_connections--;

                std::error_code ignore;
                backend_socket_.close(ignore);
                client_socket_.close(ignore);
            });
    };
    (*reader)();
}

void ProxySession::send_simple_response(int status_code, const std::string& reason, const std::string& body) {
    auto self(shared_from_this());
    auto out = std::make_shared<std::string>();
    *out += "HTTP/1.1 " + std::to_string(status_code) + " " + reason + "\r\n";
    *out += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    *out += "Connection: close\r\n\r\n";
    *out += body;

    asio::async_write(client_socket_, asio::buffer(*out),
        [this, self, out](std::error_code, std::size_t) {
            std::error_code ignore;
            client_socket_.close(ignore);
        });
}

void ProxySession::fail(const std::string& stage, const std::error_code& ec) {
    std::cerr << "[error] " << stage << ": " << ec.message() << "\n";
    if (chosen_backend_) chosen_backend_->active_connections--;
    std::error_code ignore;
    backend_socket_.close(ignore);
    client_socket_.close(ignore);
}
