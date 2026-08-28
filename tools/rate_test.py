import socket
import time

def one_request(i):
    s = socket.create_connection(("127.0.0.1", 8080), timeout=2)
    req = f"GET /rl{i} HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n"
    s.sendall(req.encode())
    data = s.recv(200)
    s.close()
    return data.split(b"\r\n")[0].decode()

start = time.time()
statuses = [one_request(i) for i in range(150)]
elapsed = time.time() - start

from collections import Counter
print(f"elapsed: {elapsed:.3f}s")
print(Counter(statuses))
