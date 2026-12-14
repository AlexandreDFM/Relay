# Performance

Relay was started to be light on resources while a game is running. This page measures the server
under load and explains how to repeat the measure.

## Method

[backend/scripts/bench.mjs](../backend/scripts/bench.mjs) connects many users and puts them all in
one channel. Then random users send messages at a steady rate, and every member records when each
message reaches them. While the test runs, the script samples the server's memory and CPU with `ps`.

Two latencies are measured:

- **Reply to the sender:** from `message.send` to its reply.
- **Event to every member:** from `message.send` to the `message.created` event, on each other
  member's connection. With 200 members, one message gives 199 events.

```bash
cd backend
cmake --preset release && cmake --build --preset release
RELAY_DATA_DIR=$(mktemp -d) RELAY_TRUST_PROXY=1 ./build/release/relay_socket_server &
node scripts/bench.mjs --clients 200 --rate 50 --seconds 30 --pid $!
```

Each simulated user connects with its own `X-Forwarded-For` address, so the server must trust it
(`RELAY_TRUST_PROXY=1`); otherwise the login rate limit stops the setup. Never set it on a server
exposed without a reverse proxy. Use a throwaway data folder: the script creates users and a server.

## Results

Release build on an Apple M2 Pro (12 cores, 16 GiB), macOS 27, client and server on the same
machine, 11 December 2026.

| Setting | Value |
|---|---|
| Connected users, all in one channel | 200 |
| Messages | 1,500 (50 per second for 30 seconds) |
| Events delivered | 298,500 of 298,500 |

| Latency | p50 | p95 | p99 | max |
|---|---|---|---|---|
| Reply to the sender | 5.7 ms | 6.8 ms | 7.8 ms | 12.0 ms |
| Event to every member | 3.4 ms | 5.9 ms | 6.7 ms | 12.0 ms |

| Server process | Value |
|---|---|
| Memory after start (demo data imported) | 24 MiB |
| Memory with 200 users connected | 49 MiB |
| Peak memory under load | 49 MiB |
| Average CPU under load | 21 % of one core |

## Password hashing

Passwords are hashed with Argon2id, which uses 19 MiB of memory per hash on purpose. These hashes
used to run on the network threads, one per CPU core. When many users logged in together, every
network thread could be hashing at the same time: the server then held about 19 MiB per core
(239 MiB at peak in the same test on 12 cores), and other users' messages waited meanwhile.

The `auth.*` requests now run on a small pool of their own (`RELAY_AUTH_THREADS`, 2 by default).
This caps the memory used for hashing, and messages keep flowing while users log in. Logging in
many users at once takes longer: 3.3 seconds instead of 1.5 for the 200 users of this test.
