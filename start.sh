#!/usr/bin/env bash
# Build system-watch if anything changed and start it.
# All arguments are passed to system-watch, e.g. ./start.sh --no-gpu
set -euo pipefail

ROOT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="${BUILD_DIR:-build}"
if [[ "$BUILD_DIR" != /* ]]; then
    BUILD_DIR="$ROOT_DIR/$BUILD_DIR"
fi
export BUILD_DIR

# Keep the build output out of the way unless the build fails.
printf 'Building system-watch...\n' >&2
if ! output="$("$ROOT_DIR/build.sh" --no-tests 2>&1)"; then
    printf '%s\n' "$output" >&2
    printf 'start.sh: build failed\n' >&2
    exit 1
fi

exec "$BUILD_DIR/system-watch" "$@"
