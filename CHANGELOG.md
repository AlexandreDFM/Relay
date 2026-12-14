# Changelog

All notable changes to this project are listed here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and versions follow [Semantic Versioning](https://semver.org/).

## [Unreleased]

Repository clean-up, a rewritten server and a rewritten client (roadmap phases 0, 1 and 3), then protocol v2 on SQLite with real authentication (phase 2).

### Added

- Protocol v2 (`docs/protocol.md`): string request types (`auth.login`, `message.send`, …), request ids echoed in replies, typed error codes and events. Version 1.1 is no longer accepted.
- SQLite storage with migrations compiled into the server; JSON data from version 1 (or the demo seed) is imported into an empty database.
- Argon2id password hashing and session tokens (stored hashed, sliding expiry, revoked on logout); the client stores the token instead of the password.
- Account screen: change the password (other devices are signed out), list and sign out devices, delete the account (messages stay, shown as from a deleted user). Protocol: `auth.password`, `auth.delete`, `session.list`, `session.revoke`, `user.deleted`; signed-in password checks are rate-limited per account.
- Roles (owner, admin, member), invite codes with optional expiry and use limit, direct messages, channel kinds.
- Server administration in the client: create or join a server, share an invite, add and delete channels, promote or demote admins, remove members, leave or delete a server; new `server.leave`, `member.remove` and `member.setRole` commands.
- Paginated message history (`before` cursor) and message deletion, with confirmation in the client.
- Rate limiting per connection and on login and registration per IP address (`RELAY_TRUST_PROXY` behind a proxy).
- Client: open a direct conversation from Home, load older messages when scrolling up, minimum password length of 8 characters on registration.
- The web image proxies `/ws` to the server, so the web app connects on its own origin (`wss://` behind HTTPS); in Docker Compose the server trusts that proxy and its port is published on `127.0.0.1` only.
- `docs/architecture.md` with Mermaid diagrams (components, request flow, sessions, data model) and `CONTRIBUTING.md`.
- Messages written offline are queued and sent when the connection comes back; a refused message can be retried or discarded. `message.send` takes an optional `clientId`, so a message sent again after a lost reply is stored and announced once (database migration 002).
- The queue of messages not yet sent survives closing the app: it is kept in a file of the app's private folder (localStorage on the web), given back only to the same user, and removed on logout.
- Profiles: a display name, a status and a profile picture (`user.update`, event `user.updated`). The app shows them in place of the account name, and makes the picture a small square JPEG stored by the server.
- Mobile end-to-end tests with Maestro (`frontend/e2e/`), run on iOS and Android against a local server, with a second user checking real-time delivery.
- GitHub Actions workflows for the backend (sanitizers, tests, smoke test, clang-tidy), the frontend and the Docker images; `.clang-tidy` configuration.
- Protocol v1.1, documented in `docs/protocol.md`: one reply per request, JSON payloads, events that carry their data, presence (opcode 14); since replaced by v2.
- Server configuration through `RELAY_*` environment variables.
- CMake presets (`debug`, `release`, `asan`, `ci`), Catch2 unit tests and a Node smoke test with a fuzzing pass.
- Load test script (`backend/scripts/bench.mjs`) and its results in `docs/performance.md`.
- Demo seed in `backend/seed/`, copied into an empty data folder on first start.
- Client: automatic reconnection with session restore, live presence, unread badges and in-app notifications, message editing, light and dark themes, French and English.
- Client unit tests (Jest) for the protocol, the WebSocket client and the state reducers.
- Docker images for both parts (non-root server, nginx for the web app) and a working `docker-compose.yml`.
- `.editorconfig`, `.clang-format`, ESLint and Prettier configuration, `.env.example`.
- MIT license.

### Changed

- Server rewritten on asynchronous Boost.Beast: one strand and one write queue per session; shared data guarded by the store and session-registry locks.
- Data files written atomically; IDs are never reused; legacy files are still read (superseded by SQLite).
- Invite codes are random 12-character strings; owner and author checks on every change.
- Client migrated from npm to pnpm, and from Expo SDK 51 to SDK 58 (React Native 0.88, React 19, TypeScript 6).
- All server dependencies (SQLite, Argon2, Catch2 and Boost when the system one is too old) fetched through CPM at pinned versions and checksums.
- Web build exported as a single-page app.

### Fixed

- Password hashing ran on the network threads: many logins at once used about 19 MiB per CPU core and held up other users' messages. `auth.*` requests now run on their own pool (`RELAY_AUTH_THREADS`, default 2).
- iOS and Android: long press on a message opened the system copy menu instead of the edit and delete actions; the first touch with the keyboard open was lost; the conversation list started under the transparent iOS 26 header; the composer sat away from, or behind, the iOS keyboard.
- VoiceOver read the composer label twice, and some actions had no label or button role.
- Server crashes on malformed or truncated frames.
- Dangling session references after a disconnection.
- Joining a server now gives access to its chats; deleting a server cleans up its chats and members.
- Messages keep their exact content (no trailing space, separators preserved).

### Removed

- Runtime database and personal data from the repository.
- Pre-filled credentials on the login screen.
- Expo template leftovers and unused code on both sides.
- Plain-text passwords, on the server and in client storage.
- Outdated UML diagrams and their generator script (`documentation/`), replaced by `docs/architecture.md`.
- The personal photo used as profile picture (replaced by the user's initials), and unused images and test dependencies.
