#!/usr/bin/env bash
# Mobile end-to-end tests: Maestro drives the app on a booted iOS simulator or
# Android emulator, while Bill (bill.mjs) sits on the other side of the chat.
#
#   e2e/run.sh ios|android [extra maestro options]
#
# Needs: Maestro, a server build (cd backend && ./build.sh), and a release build
# of the app installed on the device (see e2e/README.md). The app connects to
# ws://localhost:8080, so the port must be free.
set -euo pipefail

platform="${1:-}"
if [[ "$platform" != ios && "$platform" != android ]]; then
    echo "usage: $0 ios|android [maestro options]" >&2
    exit 2
fi
shift

here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
server_bin="${RELAY_SERVER_BIN:-$repo/backend/build/debug/relay_socket_server}"
output="${E2E_OUTPUT:-$here/output}"
port=8080

command -v maestro >/dev/null || { echo "Maestro is not installed: https://docs.maestro.dev" >&2; exit 1; }
[[ -x "$server_bin" ]] || { echo "No server at $server_bin: run ./build.sh in backend/ first" >&2; exit 1; }
if (echo >"/dev/tcp/127.0.0.1/$port") 2>/dev/null; then
    echo "Port $port is already in use: stop the other Relay server first" >&2
    exit 1
fi

data="$(mktemp -d)"
server_pid=""
bill_pid=""
cleanup() {
    [[ -n "$bill_pid" ]] && kill "$bill_pid" 2>/dev/null || true
    [[ -n "$server_pid" ]] && kill -INT "$server_pid" 2>/dev/null && wait "$server_pid" 2>/dev/null || true
    [[ "$platform" == android ]] && adb reverse --remove "tcp:$port" >/dev/null 2>&1 || true
    rm -rf "$data"
}
trap cleanup EXIT

mkdir -p "$output"
echo "Starting a Relay server on the demo seed"
RELAY_DATA_DIR="$data" RELAY_PORT="$port" RELAY_LOG_LEVEL=warn "$server_bin" >"$output/server.log" 2>&1 &
server_pid=$!
for _ in $(seq 1 50); do
    (echo >"/dev/tcp/127.0.0.1/$port") 2>/dev/null && break
    sleep 0.2
done

# The emulator reaches the server through adb; the iOS simulator shares localhost.
[[ "$platform" == android ]] && adb reverse "tcp:$port" "tcp:$port" >/dev/null

RELAY_URL="ws://127.0.0.1:$port" node "$here/bill.mjs" >"$output/bill.log" 2>&1 &
bill_pid=$!
for _ in $(seq 1 50); do
    grep -q "signed in" "$output/bill.log" 2>/dev/null && break
    sleep 0.2
done

echo "Running the Maestro flows on $platform"
status=0
maestro --platform "$platform" test --test-output-dir "$output/maestro" "$@" "$here/relay.yaml" || status=$?

kill -TERM "$bill_pid"
bill_status=0
wait "$bill_pid" || bill_status=$?
bill_pid=""
cat "$output/bill.log"

if [[ $status -ne 0 || $bill_status -ne 0 ]]; then
    echo "Mobile end-to-end tests failed (logs and screenshots in $output)" >&2
    exit 1
fi
echo "Mobile end-to-end tests passed (screenshots in $output/maestro)"
