# Relay

Relay is a real-time chat application: users join servers, talk in chats and see who is online. It is made of two parts that talk over a single WebSocket connection:

| Part | Stack | Folder |
|---|---|---|
| Server | C++20, Boost.Beast / Asio (asynchronous, multi-threaded), Boost.JSON, JSON files on disk | [backend/](backend/) |
| Client | Expo SDK 58, React Native 0.88, React 19, expo-router, NativeWind, zustand (web, iOS, Android) | [frontend/](frontend/) |

The wire protocol is documented in [docs/protocol.md](docs/protocol.md).

```
┌────────────────────┐   WebSocket :8080   ┌───────────────────────────┐
│  Expo app          │ ◄─────────────────► │  relay_socket_server      │
│  web / iOS / Andr. │  requests, replies, │  sessions, commands,      │
└────────────────────┘  real-time events   │  store ──► JSON files     │
                                           └───────────────────────────┘
```

## Quick start with Docker

```bash
docker compose up --build
```

- Web app: <http://localhost:3000>
- WebSocket server: `ws://localhost:8080`

The server data lives in the `relay-data` named volume. On first start it is filled with the demo data from [backend/seed/](backend/seed/). Run `docker compose down -v` to start over from the seed.

### Demo accounts

| User | Password |
|---|---|
| Bob, Bill, Bull, Jack | `pass` |

These accounts exist for demos only. Passwords are not hashed yet: see [UPDATE.md](UPDATE.md), phase 2.

## Local development

### Server

Requirements: a C++20 compiler with `<format>` support (GCC 13+, Clang 18+, Apple Clang 16+ or MSVC 2022), CMake 3.25+ and Ninja. Boost is taken from the system when it is recent enough (1.83+), otherwise CMake downloads a pinned Boost release.

```bash
cd backend
./build.sh                      # debug build in build/debug (build.bat on Windows)
./build/debug/relay_socket_server

ctest --preset debug            # unit tests
./build.sh asan && ctest --preset asan   # with AddressSanitizer and UBSan
node scripts/smoke-test.mjs     # end-to-end check against a running server (Node 22+)
```

Available presets: `debug`, `release`, `asan`, `ci` (warnings as errors).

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
| `pnpm doctor` | Expo dependency check |

## Configuration

### Server (environment variables)

| Variable | Default | Description |
|---|---|---|
| `RELAY_HOST` | `0.0.0.0` | listening address |
| `RELAY_PORT` | `8080` | listening port |
| `RELAY_DATA_DIR` | `backend/Database` (`/data` in Docker) | where the JSON data files are written |
| `RELAY_SEED_DIR` | `backend/seed` | demo data copied into an empty data folder |
| `RELAY_ALLOWED_ORIGINS` | empty (all) | comma-separated list of web origins allowed to connect |
| `RELAY_THREADS` | number of CPU cores | I/O threads |
| `RELAY_LOG_LEVEL` | `info` | `debug`, `info`, `warn` or `error` |

### Client

| Variable | Description |
|---|---|
| `EXPO_PUBLIC_WS_URL` | WebSocket URL of the server. When unset, the web app connects to port 8080 of the host serving the page, and a device in development to the machine running Expo. |

With Docker, pass it at build time: `EXPO_PUBLIC_WS_URL=wss://relay.example.com docker compose build frontend`.

## Repository layout

```
backend/        C++ server (include/, src/, tests/, seed/, scripts/)
frontend/       Expo application (app/ routes, components/, lib/ protocol and client, store/)
docs/           protocol specification
documentation/  UML diagrams and their generator
REPORT.md       audit of the project
UPDATE.md       feature roadmap
CHANGELOG.md    release notes
```

## Roadmap

[UPDATE.md](UPDATE.md) lists the planned work: SQLite storage and password hashing, accounts, direct messages, server and chat management, notifications, then voice and video calls.
