#!/usr/bin/env bash
# Configure and build the Relay server.
#
#   ./build.sh            debug build (build/debug)
#   ./build.sh release    release build (build/release)
#   ./build.sh asan       debug build with AddressSanitizer/UBSan
#   ./build.sh -c [preset] remove the preset build directory first
set -euo pipefail

cd "$(dirname "$0")"

clean=false
if [[ "${1:-}" == "-c" ]]; then
    clean=true
    shift
fi
preset="${1:-debug}"

if $clean; then
    rm -rf "build/${preset}"
fi

cmake --preset "${preset}"
cmake --build --preset "${preset}" --parallel

echo
echo "Built build/${preset}/relay_socket_server"
