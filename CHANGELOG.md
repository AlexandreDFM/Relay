# Changelog

All notable changes to this project are listed here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and versions follow [Semantic Versioning](https://semver.org/).

## [Unreleased]

Repository clean-up, a rewritten server and a rewritten client (roadmap phases 0, 1 and 3).

### Added

- Protocol v1.1, documented in `docs/protocol.md`: one reply per request, JSON payloads, events that carry their data, presence (opcode 14).
- Server configuration through `RELAY_*` environment variables.
- CMake presets (`debug`, `release`, `asan`, `ci`), Catch2 unit tests and a Node smoke test with a fuzzing pass.
- Demo seed in `backend/seed/`, copied into an empty data folder on first start.
- Client: automatic reconnection with session restore, live presence, unread badges and in-app notifications, message editing, light and dark themes, French and English.
- Client unit tests (Jest) for the protocol, the WebSocket client and the state reducers.
- Docker images for both parts (non-root server, nginx for the web app) and a working `docker-compose.yml`.
- `.editorconfig`, `.clang-format`, ESLint and Prettier configuration, `.env.example`.
- MIT license.

### Changed

- Server rewritten on asynchronous Boost.Beast: one strand and one write queue per session; shared data guarded by the store and session-registry locks.
- Data files written atomically; IDs are never reused; legacy files are still read.
- Invite codes are random 12-character strings; owner and author checks on every change.
- Client migrated from npm to pnpm, and from Expo SDK 51 to SDK 58 (React Native 0.88, React 19, TypeScript 6).
- Web build exported as a single-page app.

### Fixed

- Server crashes on malformed or truncated frames.
- Dangling session references after a disconnection.
- Joining a server now gives access to its chats; deleting a server cleans up its chats and members.
- Messages keep their exact content (no trailing space, separators preserved).

### Removed

- Runtime database and personal data from the repository.
- Pre-filled credentials on the login screen.
- Expo template leftovers and unused code on both sides.
