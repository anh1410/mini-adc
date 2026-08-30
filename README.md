# MiniADC

A simplified Application Delivery Controller written in C++17: a Layer 7
reverse proxy / load balancer with an integrated Web Application Firewall,
active health checks, and Prometheus-style metrics. Modeled loosely on
what BIG-IP / NGINX do in production, scoped down to something one person
can build and fully understand.

## Features

- **Reverse proxy** — accepts HTTP connections and forwards them to a pool
  of backend servers, built on standalone Asio (async I/O, no thread-per-connection).
- **Load balancing strategies** — round robin, least connections, weighted
  round robin — selected via config, swappable without touching proxy code.
- **Active health checks** — a background thread probes every backend on
  an interval and pulls it out of rotation after N consecutive failures,
  restoring it automatically once it recovers.
- **Web Application Firewall** — blocks requests matching configurable
  signature patterns (SQLi, XSS, path traversal, etc.), with URL-decoding
  so percent-encoded payloads can't slip through. Also enforces a
  per-IP sliding-window rate limit.
- **API gateway basics** — optional `X-API-Key` header enforcement.
- **Metrics** — a `/metrics` endpoint in Prometheus text format: request
  counts, average latency, WAF block count, and per-backend health/load.
- **Config-driven** — all of the above is controlled by `config/config.yaml`,
  no recompiling needed to change backends or rules.

## Build

Requires a C++17 compiler and CMake. No package manager needed — Asio is
vendored as headers under `third_party/asio`.

```bash
mkdir build && cd build
cmake -G "MinGW Makefiles" ..   # or just `cmake ..` on Linux/macOS
cmake --build .
```

The MinGW build statically links the runtime, so `miniadc.exe` has no
external DLL dependencies beyond standard Windows system libraries.

## Run

```bash
./miniadc config/config.yaml
```

This starts the proxy on `listen_port` (default 8080) and metrics on
`metrics_port` (default 9090).

To try it locally, spin up a few dummy backends with the included test
server, then point traffic at MiniADC instead of them directly:

```bash
python tools/fake_backend.py 9001
python tools/fake_backend.py 9002
python tools/fake_backend.py 9003

curl http://127.0.0.1:8080/hello
curl http://127.0.0.1:9090/metrics
```

Kill one of the backend processes and watch the health checker mark it
down in the logs, then bring it back and watch it rejoin rotation.

## Tests

Unit tests cover the load balancing strategies, WAF pattern/rate-limit
logic, and config validation (30 test cases, using
[doctest](https://github.com/doctest/doctest), vendored as a single header):

```bash
cd build
./miniadc_tests
```

## Architecture

```
Client → [Listener accepts]
       → [WAF: rate limit + signature check]
       → [Load balancer: pick a healthy backend]
       → [Proxy: open connection to backend, forward request]
       → [Relay backend's response back to client]
       → [Metrics updated]

(background thread, independent of request path)
Health Checker → periodically TCP-probes each backend
              → marks unhealthy after N consecutive failures
              → load balancer skips unhealthy backends automatically
```

## Project layout

```
include/        headers for each component
src/            implementations
config/         config.yaml
third_party/    vendored Asio headers
tools/          fake_backend.py (test server) + rate_test.py (rate-limit demo)
```

## Config validation

Startup fails fast with a specific, human-readable error instead of crashing
or silently misbehaving when the config is broken — bad strategy name,
zero backends, colliding listen/metrics ports, non-numeric port values,
invalid weights, etc. Port binding is also strict (no `SO_REUSEADDR`), so
running two instances on the same port fails immediately with a clear error
rather than one silently swallowing the other's traffic.

## What's deliberately simplified vs. a real ADC

- **No TLS termination** (HTTP only, not HTTPS). The design for this is
  straightforward with Asio: wrap `tcp::socket` in `asio::ssl::stream<tcp::socket>`
  on the client-facing side only (the ADC decrypts client traffic and speaks
  plain HTTP to backends — standard "TLS termination"), configure an
  `ssl::context` with a cert + private key, and switch `async_read`/`async_write`
  calls in `ProxySession` to go through the SSL stream instead of the raw
  socket. Not implemented here because this machine's MinGW toolchain has no
  OpenSSL dev libraries installed, and pulling in a prebuilt OpenSSL package
  compatible with this exact GCC/MinGW ABI was a real risk of burning time on
  toolchain issues rather than the project itself — a good trade-off to flag
  in an interview rather than silently avoid.
- No chunked transfer-encoding awareness (relay is a raw byte passthrough).
- WAF rules are substring signatures, not a rule engine like ModSecurity.
- Health checks only test TCP connect, not an actual `/health` HTTP status.

These are natural "what I'd add next" talking points for an interview.
