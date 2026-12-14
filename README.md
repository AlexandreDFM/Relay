# Relay

Relay is a real-time chat application, originally built as a class project by the SK Butterflies group: users join servers, talk in chats and see who is online. It is made of two parts that talk over a single WebSocket connection:

| Part | Stack | Folder |
|---|---|---|
| Server | C++20, Boost.Beast / Asio (asynchronous, multi-threaded), Boost.JSON, SQLite, Argon2 | [backend/](backend/) |
| Client | Expo SDK 58, React Native 0.88, React 19, expo-router, NativeWind, zustand (web, iOS, Android) | [frontend/](frontend/) |

The wire protocol (v2) is documented in [docs/protocol.md](docs/protocol.md), the architecture, with diagrams, in [docs/architecture.md](docs/architecture.md), and load test results in [docs/performance.md](docs/performance.md).

```
┌────────────────────┐   WebSocket :8080   ┌───────────────────────────┐
│  Expo app          │ ◄─────────────────► │  relay_socket_server      │
│  web / iOS / Andr. │  requests, replies, │  sessions, router,        │
└────────────────────┘  real-time events   │  services ──► SQLite      │
                                           └───────────────────────────┘
```

## Quick start with Docker

```bash
docker compose up --build
```

- Web app: <http://localhost:3000>
- WebSocket server: `ws://localhost:3000/ws` through the nginx proxy of the web app, or `ws://localhost:8080` directly from this machine (for the mobile apps in development)

In production, put a TLS terminator (Caddy, Traefik, a load balancer…) in front of port 3000: the web app then connects in `wss://` to `/ws` on its own origin, with no other setting. The server trusts the `X-Forwarded-For` header set by nginx (`RELAY_TRUST_PROXY=1`), which is why port 8080 is only published on `127.0.0.1`.

The server data lives in the `relay-data` named volume, as a single SQLite database (`relay.db`). On first start, when the database has no users, it is filled with the demo data from [backend/seed/](backend/seed/). Run `docker compose down -v` to start over from the seed.

### Demo accounts

| User | Password |
|---|---|
| Bob, Bill, Bull, Jack | `pass` |

These accounts exist for demos only. New accounts need a password of at least 8 characters.

## Security model

- Passwords are hashed with Argon2id (t=2, m=19 MiB, p=1); the plain password is never stored or logged.
- Logging in returns a random session token (32 bytes). The server stores only its BLAKE2b hash, and the token expires after `RELAY_SESSION_TTL_DAYS` days without use. The client keeps the token, never the password, and only when "stay signed in" is checked (secure storage on iOS and Android, `localStorage` on the web). Logging out revokes it.
- Every change checks ownership or role on the server (owner, admin, member).
- Requests are rate-limited per connection, and login and registration attempts per IP address.

## Local development

### Server

Requirements: a C++20 compiler with `<format>` support (GCC 13+, Clang 18+, Apple Clang 16+ or MSVC 2022), CMake 3.25+ and Ninja. Dependencies are fetched by CMake (CPM) at pinned versions and checksums: SQLite, the Argon2 reference implementation and Catch2. Boost is taken from the system when it is recent enough (1.83+), otherwise a pinned Boost release is downloaded too. Downloads are cached in `build/_cpm-cache`.

Database migrations live in [backend/migrations/](backend/migrations/) and are compiled into the binary; they run on start-up.

```bash
cd backend
./build.sh                      # debug build in build/debug (build.bat on Windows)
./build/debug/relay_socket_server

ctest --preset debug            # unit tests
./build.sh asan && ctest --preset asan   # with AddressSanitizer and UBSan
node scripts/smoke-test.mjs     # end-to-end check against a running server (Node 22+)
node scripts/bench.mjs          # load test, see docs/performance.md
```

Available presets: `debug`, `release`, `asan`, `ci` (warnings as errors, sanitizers). Static analysis uses the [.clang-tidy](.clang-tidy) file at the root: `run-clang-tidy -p build/debug 'backend/(src|tests)/'` (clang-tidy 19 on Linux, as in CI).

### Client

Requirements: Node 22+ and pnpm (`corepack enable` installs the version pinned in `package.json`).

```bash
cd frontend
pnpm install
cp .env.example .env            # optional, see below
pnpm start                      # Expo dev server: press w (web), i (iOS) or a (Android)
```

| Command | What it does |
|---|---|
| `pnpm web` | start on the web |
| `pnpm test` | unit tests (Jest) |
| `pnpm lint` / `pnpm typecheck` / `pnpm format:check` | quality checks |
| `pnpm build:web` | static web export in `dist/` |
| `pnpm e2e:ios` / `pnpm e2e:android` | end-to-end tests on a simulator or emulator, with Maestro (see [frontend/e2e/](frontend/e2e/README.md)) |
| `pnpm doctor` | Expo dependency check (runs `expo-doctor` through `pnpm dlx`; some checks need `npm` on the `PATH`) |

## Configuration

### Server (environment variables)

| Variable | Default | Description |
|---|---|---|
| `RELAY_HOST` | `0.0.0.0` | listening address |
| `RELAY_PORT` | `8080` | listening port |
| `RELAY_DATA_DIR` | `backend/Database` (`/data` in Docker) | data folder; JSON files from version 1 found there are imported into a new database |
| `RELAY_DB_PATH` | `$RELAY_DATA_DIR/relay.db` | SQLite database file |
| `RELAY_SEED_DIR` | `backend/seed` | demo data imported into an empty database |
| `RELAY_SESSION_TTL_DAYS` | `30` | days a session token stays valid without use |
| `RELAY_TRUST_PROXY` | `0` | set to `1` behind a reverse proxy to rate-limit on the last `X-Forwarded-For` address |
| `RELAY_ALLOWED_ORIGINS` | empty (all) | comma-separated list of web origins allowed to connect |
| `RELAY_THREADS` | number of CPU cores | I/O threads |
| `RELAY_AUTH_THREADS` | `2` | threads for the `auth.*` requests: each password hash takes about 19 MiB and some CPU time, so this caps both |
| `RELAY_LOG_LEVEL` | `info` | `debug`, `info`, `warn` or `error` |

### Client

| Variable | Description |
|---|---|
| `EXPO_PUBLIC_WS_URL` | WebSocket URL of the server. On the web, a path such as `/ws` is resolved against the page (`wss://` when the page uses HTTPS). When unset, the web app connects to port 8080 of the host serving the page, and a device in development to the machine running Expo. |

The Docker image is built with `/ws` and proxies it to `RELAY_BACKEND` (default `backend:8080`, set at run time). To point the bundle at another server, pass it at build time: `EXPO_PUBLIC_WS_URL=wss://relay.example.com docker compose build frontend`.

Mobile release builds (`expo run:ios --configuration Release`, `expo run:android --variant release`, or EAS) have no Metro host to fall back on: set `EXPO_PUBLIC_WS_URL` to the public `wss://` address. Android release builds refuse unencrypted `ws://` connections; only debug builds allow them, for local development.

## Repository layout

```
backend/        C++ server (include/, src/, tests/, seed/, scripts/)
frontend/       Expo application (app/ routes, components/, lib/ protocol and client, store/)
docs/           protocol specification and architecture (with diagrams)
CHANGELOG.md    release notes
.github/        CI workflows: backend (build, tests, smoke test, clang-tidy), frontend, Docker images
```

## Continuous integration

GitHub Actions runs on every pull request and on `main`:

- **Backend**: `ci` preset build with ASan and UBSan, unit tests, the smoke test against a running server, and clang-tidy.
- **Frontend**: type checking, lint, formatting, unit tests and the web export.
- **Docker**: both images are built; version tags (`v*`) push them to the GitHub Container Registry.

A nightly workflow (also run by hand, or on pull requests that change it) fuzzes the server for 10 minutes and runs the mobile end-to-end tests ([frontend/e2e/](frontend/e2e/README.md)) on an Android emulator and an iOS simulator. It is not a required check.

## Roadmap

Done: SQLite storage, password hashing and session tokens, direct messages, paginated history, message editing and deletion, roles. Planned: account management (profile, password change), server and channel administration screens, push notifications, then voice and video calls.

## Background

Relay started as a class project of the SK Butterflies group, from October to December 2024 (final delivery on 23 December 2024). The goal was a real-time communication platform for gamers: text, then voice and video, with low latency and a small CPU and memory footprint while a game is running. The 2024 version delivered text chat over WebSocket; voice was started but not finished in time. A [demo of that version](https://youtu.be/PMgWmSL77a4) is on YouTube.

| Member | Role in 2024 |
|---|---|
| Alexandre De Freitas Martins | server and client |
| Ewen Briand | server |
| Hugo Martins Gandra | client |
| Tom Daniel | client |

Since then the project has been reworked (see [CHANGELOG.md](CHANGELOG.md)).

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). The original class documentation of the SK Butterflies group is kept in a [private folder](https://drive.google.com/drive/folders/1LbJxxX0sLiDyU4Rw9Cms9bR6e1Bu_dvf?usp=drive_link).

## License

[MIT](LICENSE) © 2024 SK Butterflies
