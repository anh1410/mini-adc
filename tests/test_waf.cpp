#include "doctest.h"
#include "waf.hpp"

namespace {
void add_default_patterns(Waf& waf) {
    waf.add_block_pattern("<script>");
    waf.add_block_pattern("union select");
    waf.add_block_pattern("' or '1'='1");
    waf.add_block_pattern("../../");
}

HttpRequest make_request(const std::string& path, const std::string& client_ip = "1.2.3.4") {
    HttpRequest req;
    req.method = "GET";
    req.path = path;
    req.version = "HTTP/1.1";
    req.client_ip = client_ip;
    return req;
}
}

TEST_CASE("clean requests are allowed") {
    Waf waf(1000, 1);
    add_default_patterns(waf);
    auto req = make_request("/api/users?id=42");
    auto verdict = waf.inspect(req);
    CHECK(verdict.allowed);
}

TEST_CASE("XSS pattern in path is blocked") {
    Waf waf(1000, 1);
    add_default_patterns(waf);
    auto req = make_request("/search?q=<script>alert(1)</script>");
    auto verdict = waf.inspect(req);
    CHECK_FALSE(verdict.allowed);
}

TEST_CASE("SQL injection pattern in path is blocked") {
    Waf waf(1000, 1);
    add_default_patterns(waf);
    auto req = make_request("/login?user=' or '1'='1");
    auto verdict = waf.inspect(req);
    CHECK_FALSE(verdict.allowed);
}

TEST_CASE("URL-encoded attack payloads are still caught") {
    Waf waf(1000, 1);
    add_default_patterns(waf);
    // "%27 or %271%27=%271" decodes to "' or '1'='1"
    auto req = make_request("/login?user=%27+or+%271%27%3d%271");
    auto verdict = waf.inspect(req);
    CHECK_FALSE(verdict.allowed);
}

TEST_CASE("path traversal pattern is blocked") {
    Waf waf(1000, 1);
    add_default_patterns(waf);
    auto req = make_request("/files?name=../../etc/passwd");
    auto verdict = waf.inspect(req);
    CHECK_FALSE(verdict.allowed);
}

TEST_CASE("matching is case-insensitive") {
    Waf waf(1000, 1);
    add_default_patterns(waf);
    auto req = make_request("/search?q=<SCRIPT>alert(1)</SCRIPT>");
    auto verdict = waf.inspect(req);
    CHECK_FALSE(verdict.allowed);
}

TEST_CASE("malicious body content is blocked") {
    Waf waf(1000, 1);
    add_default_patterns(waf);
    auto req = make_request("/submit");
    req.body = "comment=UNION SELECT password FROM users";
    auto verdict = waf.inspect(req);
    CHECK_FALSE(verdict.allowed);
}

TEST_CASE("rate limit allows requests under the threshold") {
    Waf waf(5, 60);
    add_default_patterns(waf);
    auto req = make_request("/ping");

    for (int i = 0; i < 5; ++i) {
        CHECK(waf.inspect(req).allowed);
    }
}

TEST_CASE("rate limit blocks requests over the threshold from the same IP") {
    Waf waf(5, 60);
    add_default_patterns(waf);
    auto req = make_request("/ping");

    for (int i = 0; i < 5; ++i) {
        waf.inspect(req);
    }
    auto verdict = waf.inspect(req); // 6th request in the window
    CHECK_FALSE(verdict.allowed);
}

TEST_CASE("rate limit is tracked independently per client IP") {
    Waf waf(2, 60);
    add_default_patterns(waf);
    auto req_a = make_request("/ping", "1.1.1.1");
    auto req_b = make_request("/ping", "2.2.2.2");

    CHECK(waf.inspect(req_a).allowed);
    CHECK(waf.inspect(req_a).allowed);
    CHECK_FALSE(waf.inspect(req_a).allowed); // IP A now over limit

    // IP B has made no requests yet, so it should still be allowed.
    CHECK(waf.inspect(req_b).allowed);
}

TEST_CASE("blocked_count increments for each blocked request") {
    Waf waf(1000, 1);
    add_default_patterns(waf);
    auto clean = make_request("/ok");
    auto malicious = make_request("/x?q=<script>");

    waf.inspect(clean);
    CHECK(waf.blocked_count() == 0);

    waf.inspect(malicious);
    waf.inspect(malicious);
    CHECK(waf.blocked_count() == 2);
}
