# Contributing to Relay

## Setup

Follow the "Local development" section of the [README](README.md) to build the server and run the client. The architecture is described in [docs/architecture.md](docs/architecture.md) and the protocol in [docs/protocol.md](docs/protocol.md).

## Workflow

Changes flow from a working branch to `dev`, then from `dev` to `main`:

- `main` holds released code only; it changes through a pull request from `dev`.
- `dev` is the integration branch; every working branch starts from it and goes back to it.

1. Create a branch from `dev`: `feat/…`, `fix/…`, `docs/…` or `chore/…`.
2. Keep each commit focused, and write its message in the [Conventional Commits](https://www.conventionalcommits.org/) style, with the part in parentheses: `feat(frontend): …`, `fix(backend): …`, `docs: …`.
3. Open a pull request against `dev`. CI must pass before merging.
4. To release, open a pull request from `dev` to `main`.
5. List user-facing changes under `[Unreleased]` in [CHANGELOG.md](CHANGELOG.md).

## Checks to run before a pull request

Server, from `backend/`:

```bash
./build.sh asan && ctest --preset asan
./build/asan/relay_socket_server &          # then, in another terminal:
node scripts/smoke-test.mjs
```

The CI also runs clang-tidy with the root [.clang-tidy](.clang-tidy) file. On macOS, the Homebrew clang-tidy reports false positives from the system headers, so run it on Linux (in a container, for example).

Client, from `frontend/`:

```bash
pnpm typecheck && pnpm lint && pnpm format:check && pnpm test
```

For a change to the screens, also run the mobile end-to-end tests on iOS and Android ([frontend/e2e/README.md](frontend/e2e/README.md)). The flows find elements by `testID`: keep the existing ones when you rework a screen.

## Changing the protocol

A protocol change touches both parts in the same pull request:

1. Update [docs/protocol.md](docs/protocol.md).
2. Server: the route in `src/handlers/`, the service method, and a test in `tests/`.
3. Client: the `Commands` or `RelayEvent` types in `lib/protocol.ts`, the store in `store/relay.ts`, and the reducers in `store/reducers.ts` with their tests.
4. Extend `backend/scripts/smoke-test.mjs` when the change affects authentication or permissions.

## Changing the database

Add a new numbered file in `backend/migrations/` (`002_….sql`). Never edit a migration that has already been released: databases that have already applied it would not see the change. Migrations are compiled into the server and run on start-up.

## Style

- C++: `.clang-format` at the root (C++20).
- TypeScript: Prettier and ESLint, as configured in `frontend/`.
- `.editorconfig` covers the other files.
- User-visible text in the client goes through `lib/i18n.ts`, in English and French.
