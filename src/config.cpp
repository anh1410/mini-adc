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
                    else if (key == "port") current_backend.port = (unsigned short)std::stoi(val);
                    else if (key == "weight") current_backend.weight = std::stoi(val);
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
                else if (key == "port") current_backend.port = (unsigned short)std::stoi(val);
                else if (key == "weight") current_backend.weight = std::stoi(val);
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
            if (key == "listen_port") cfg.listen_port = (unsigned short)std::stoi(val);
            else if (key == "metrics_port") cfg.metrics_port = (unsigned short)std::stoi(val);
            else if (key == "strategy") cfg.strategy = val;
            else if (key == "api_key") cfg.api_key = val;
        } else if (section == "health_check") {
            if (key == "interval_seconds") cfg.health_check_interval_seconds = std::stoi(val);
            else if (key == "failure_threshold") cfg.health_check_failure_threshold = std::stoi(val);
        } else if (section == "waf") {
            if (key == "rate_limit_per_ip") cfg.waf_rate_limit_per_ip = std::stoi(val);
            else if (key == "rate_limit_window_seconds") cfg.waf_rate_limit_window_seconds = std::stoi(val);
        }
    }

    flush_backend();
    return cfg;
}
