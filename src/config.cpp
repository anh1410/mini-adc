#include "config.hpp"
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <algorithm>

// A small hand-rolled parser for the subset of YAML this project needs.
// Not a general YAML parser -- just enough to read our config.yaml shape:
//
//   listen_port: 8080
//   waf:
//     rate_limit_per_ip: 100
//     block_patterns:
//       - "<script>"
//   backends:
//     - host: 127.0.0.1
//       port: 9001
//
// We avoid pulling in a full YAML library so the project builds with just
// a compiler + CMake, no package manager required.

namespace {

std::string trim(const std::string& s) {
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

std::string strip_quotes(const std::string& s) {
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') {
        return s.substr(1, s.size() - 2);
    }
    return s;
}

int indent_of(const std::string& line) {
    int count = 0;
    for (char c : line) {
        if (c == ' ') count++;
        else break;
    }
    return count;
}

// std::stoi/stoul throw fairly cryptic messages (e.g. "stoi") on bad input.
// Wrap them so a malformed config gives a message that names the offending
// key and value instead.
int parse_int(const std::string& key, const std::string& val) {
    try {
        size_t consumed = 0;
        int result = std::stoi(val, &consumed);
        if (consumed != val.size()) throw std::invalid_argument("trailing characters");
        return result;
    } catch (const std::exception&) {
        throw std::runtime_error("invalid integer for '" + key + "': \"" + val + "\"");
    }
}

unsigned short parse_port(const std::string& key, const std::string& val) {
    int parsed = parse_int(key, val);
    if (parsed < 1 || parsed > 65535) {
        throw std::runtime_error("'" + key + "' must be between 1 and 65535, got: " + val);
    }
    return (unsigned short)parsed;
}

} // namespace

Config Config::load_from_file(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        throw std::runtime_error("could not open config file: " + path);
    }

    Config cfg;
    std::string raw_line;

    // Track which top-level section we're inside ("waf", "health_check", "backends", or "").
    std::string section;
    BackendConfig current_backend;
    bool have_pending_backend = false;

    auto flush_backend = [&]() {
        if (have_pending_backend) {
            cfg.backends.push_back(current_backend);
            current_backend = BackendConfig{};
            have_pending_backend = false;
        }
    };

    while (std::getline(file, raw_line)) {
        // Strip comments.
        auto hash_pos = raw_line.find('#');
        std::string line = (hash_pos != std::string::npos) ? raw_line.substr(0, hash_pos) : raw_line;

        std::string trimmed = trim(line);
        if (trimmed.empty()) continue;

        int indent = indent_of(line);

        // Top-level section headers (indent == 0, ends with ':', no value).
        if (indent == 0 && trimmed.back() == ':') {
            flush_backend();
            section = trimmed.substr(0, trimmed.size() - 1);
            continue;
        }

        // List item, e.g. "  - host: 127.0.0.1" or "    - \"<script>\"".
        if (trimmed[0] == '-') {
            std::string rest = trim(trimmed.substr(1));

            if (section == "backends") {
                // Starting a new backend entry.
                flush_backend();
                have_pending_backend = true;
                current_backend = BackendConfig{};

                // rest looks like "host: 127.0.0.1"
                auto colon = rest.find(':');
                if (colon != std::string::npos) {
                    std::string key = trim(rest.substr(0, colon));
                    std::string val = trim(rest.substr(colon + 1));
                    if (key == "host") current_backend.host = strip_quotes(val);
                    else if (key == "port") current_backend.port = parse_port(key, val);
                    else if (key == "weight") current_backend.weight = parse_int(key, val);
                }
            } else if (section == "waf") {
                cfg.waf_block_patterns.push_back(strip_quotes(rest));
            }
            continue;
        }

        // Continuation of a backend entry, e.g. "    port: 9001" under a "- host: ..." line.
        if (section == "backends" && have_pending_backend && indent > 0) {
            auto colon = trimmed.find(':');
            if (colon != std::string::npos) {
                std::string key = trim(trimmed.substr(0, colon));
                std::string val = trim(trimmed.substr(colon + 1));
                if (key == "host") current_backend.host = strip_quotes(val);
                else if (key == "port") current_backend.port = parse_port(key, val);
                else if (key == "weight") current_backend.weight = parse_int(key, val);
            }
            continue;
        }

        // Nested key: value pair under a section (e.g. "  interval_seconds: 5").
        auto colon = trimmed.find(':');
        if (colon == std::string::npos) continue;

        std::string key = trim(trimmed.substr(0, colon));
        std::string val = trim(trimmed.substr(colon + 1));
        val = strip_quotes(val);

        if (indent == 0) {
            // Top-level scalar key.
            section = "";
            if (key == "listen_port") cfg.listen_port = parse_port(key, val);
            else if (key == "metrics_port") cfg.metrics_port = parse_port(key, val);
            else if (key == "strategy") cfg.strategy = val;
            else if (key == "api_key") cfg.api_key = val;
        } else if (section == "health_check") {
            if (key == "interval_seconds") cfg.health_check_interval_seconds = parse_int(key, val);
            else if (key == "failure_threshold") cfg.health_check_failure_threshold = parse_int(key, val);
        } else if (section == "waf") {
            if (key == "rate_limit_per_ip") cfg.waf_rate_limit_per_ip = parse_int(key, val);
            else if (key == "rate_limit_window_seconds") cfg.waf_rate_limit_window_seconds = parse_int(key, val);
        }
    }

    flush_backend();
    return cfg;
}

void Config::validate() const {
    static const std::vector<std::string> valid_strategies = {
        "round_robin", "least_connections", "weighted_round_robin"
    };
    if (std::find(valid_strategies.begin(), valid_strategies.end(), strategy) == valid_strategies.end()) {
        throw std::runtime_error("unknown strategy '" + strategy +
            "' (expected round_robin, least_connections, or weighted_round_robin)");
    }

    if (listen_port == metrics_port) {
        throw std::runtime_error("listen_port and metrics_port must be different (both are " +
            std::to_string(listen_port) + ")");
    }

    if (backends.empty()) {
        throw std::runtime_error("config must define at least one backend");
    }

    for (const auto& b : backends) {
        if (b.host.empty()) {
            throw std::runtime_error("a backend is missing its 'host' value");
        }
        if (b.port == 0) {
            throw std::runtime_error("backend '" + b.host + "' has an invalid port (0)");
        }
        if (b.weight < 1) {
            throw std::runtime_error("backend '" + b.host + ":" + std::to_string(b.port) +
                "' has invalid weight " + std::to_string(b.weight) + " (must be >= 1)");
        }
    }

    if (health_check_interval_seconds < 1) {
        throw std::runtime_error("health_check.interval_seconds must be >= 1");
    }
    if (health_check_failure_threshold < 1) {
        throw std::runtime_error("health_check.failure_threshold must be >= 1");
    }

    if (waf_rate_limit_per_ip < 1) {
        throw std::runtime_error("waf.rate_limit_per_ip must be >= 1");
    }
    if (waf_rate_limit_window_seconds < 1) {
        throw std::runtime_error("waf.rate_limit_window_seconds must be >= 1");
    }
}
