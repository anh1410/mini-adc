# MiniADC

A small load balancer with a built-in web firewall that I built in C++17.

## Why I built it

Load balancers like NGINX and F5 BIG-IP sit in front of most web apps, and I wanted to understand what they actually do with each request. So I built a scaled-down version myself: one program that takes in HTTP traffic, checks it, and passes it on to a pool of backend servers.

## What it does

- Forwards HTTP requests to a pool of backend servers, using async I/O (Asio) instead of one thread per connection.
- Picks a backend with round robin, least connections or weighted round robin, chosen in the config file.
- Checks every backend in the background and takes it out of rotation after a few failed checks. It comes back on its own once it recovers.
- Blocks requests that match attack patterns (SQL injection, XSS, path traversal). It decodes URLs first, so encoded payloads still get caught.
- Limits how many requests each IP can send per time window, and can require an `X-API-Key` header.
- Serves a `/metrics` page in Prometheus format: request counts, average latency, blocked requests and backend health.
- Checks the config at startup and stops with a clear error if something is wrong, like an unknown strategy or two ports that clash.

## Tech

C++17, standalone Asio, CMake, doctest. Asio and doctest are included in `third_party/`, so there's nothing extra to install.

## Run it locally

You need a C++17 compiler and CMake.

```bash
mkdir build && cd build
cmake -G "MinGW Makefiles" ..   # or just `cmake ..` on Linux/macOS
cmake --build .
```

Start a few test backends, then start MiniADC from the repo root:

```bash
python tools/fake_backend.py 9001
python tools/fake_backend.py 9002
python tools/fake_backend.py 9003

./build/miniadc config/config.yaml

curl http://127.0.0.1:8080/hello
curl http://127.0.0.1:9090/metrics
```

If you stop one of the backends, the logs show it being marked down. Start it again and it rejoins.

To run the 30 unit tests (load balancing, firewall and config checks):

```bash
cd build
./miniadc_tests
```

## What I'd improve next

- HTTPS support. I planned it (wrap the client socket in Asio's SSL stream), but I couldn't get OpenSSL working with my MinGW setup, so it's HTTP only for now.
- Health checks that call a real `/health` URL instead of only testing that a TCP connection opens.
- Proper handling of chunked responses, and a real rule engine for the firewall instead of simple text matching.
