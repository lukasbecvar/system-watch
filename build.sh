#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="${BUILD_DIR:-build}"
BUILD_TYPE="${BUILD_TYPE:-Release}"
GENERATOR="${GENERATOR:-Ninja}"
GENERATOR_EXPLICIT=0
JOBS="${JOBS:-}"
WERROR="${WERROR:-OFF}"
BUILD_TESTING="${BUILD_TESTING:-ON}"
RUN_TESTS=1
CLEAN_FIRST=0
CMAKE_EXTRA=()

usage() {
    cat <<EOF
Usage: ./build.sh [OPTIONS] [CMAKE_ARGS...]

Options:
  -c, --clean              Run ./clean.sh before configuring
  -b, --build-dir DIR      Build directory (default: build)
  -t, --build-type TYPE    CMake build type (default: Release)
  -g, --generator NAME     CMake generator (default: Ninja)
  -j, --jobs N             Parallel build jobs
      --werror             Treat compiler warnings as errors
      --no-werror          Allow warnings (default)
      --tests              Build tests and run them after the build (default)
      --no-tests           Do not build tests
      --skip-tests         Build tests but do not run them
      --                   Pass remaining arguments directly to cmake
  -h, --help               Show this help

Extra arguments are appended to the cmake configure command, for example:
  ./build.sh -- -DCMAKE_INSTALL_PREFIX=/opt/system-watch

Environment overrides:
  BUILD_DIR BUILD_TYPE GENERATOR JOBS WERROR BUILD_TESTING
EOF
}

die() {
    printf 'build.sh: %s\n' "$*" >&2
    exit 2
}

need_value() {
    if (($# < 2)); then
        die "$1 requires a value"
    fi
}

while (($#)); do
    case "$1" in
        -c|--clean) CLEAN_FIRST=1; shift ;;
        -b|--build-dir) need_value "$@"; BUILD_DIR="$2"; shift 2 ;;
        --build-dir=*) BUILD_DIR="${1#*=}"; shift ;;
        -t|--build-type) need_value "$@"; BUILD_TYPE="$2"; shift 2 ;;
        --build-type=*) BUILD_TYPE="${1#*=}"; shift ;;
        -g|--generator) need_value "$@"; GENERATOR="$2"; GENERATOR_EXPLICIT=1; shift 2 ;;
        --generator=*) GENERATOR="${1#*=}"; GENERATOR_EXPLICIT=1; shift ;;
        -j|--jobs) need_value "$@"; JOBS="$2"; shift 2 ;;
        --jobs=*) JOBS="${1#*=}"; shift ;;
        --werror) WERROR=ON; shift ;;
        --no-werror) WERROR=OFF; shift ;;
        --tests) BUILD_TESTING=ON; RUN_TESTS=1; shift ;;
        --no-tests) BUILD_TESTING=OFF; RUN_TESTS=0; shift ;;
        --skip-tests) RUN_TESTS=0; shift ;;
        --) shift; CMAKE_EXTRA+=("$@"); break ;;
        -h|--help) usage; exit 0 ;;
        *) CMAKE_EXTRA+=("$1"); shift ;;
    esac
done

if [[ -n "$JOBS" && ! "$JOBS" =~ ^[1-9][0-9]*$ ]]; then
    die "jobs must be a positive integer, got '$JOBS'"
fi

if [[ "$BUILD_TESTING" == "OFF" ]]; then
    RUN_TESTS=0
fi

if ((GENERATOR_EXPLICIT == 0)) && [[ "$GENERATOR" == "Ninja" ]] && \
   ! command -v ninja >/dev/null 2>&1; then
    printf 'ninja not found; using Unix Makefiles instead\n'
    GENERATOR="Unix Makefiles"
fi

if [[ "$BUILD_DIR" != /* ]]; then
    BUILD_DIR="$ROOT_DIR/$BUILD_DIR"
fi
if command -v realpath >/dev/null 2>&1; then
    BUILD_DIR="$(realpath -m -- "$BUILD_DIR")"
fi

if [[ -z "$BUILD_DIR" || "$BUILD_DIR" == "/" || \
      "$BUILD_DIR" == "$ROOT_DIR" || "$BUILD_DIR" == "${HOME:-/nonexistent}" ]]; then
    die "refusing to use unsafe build directory '$BUILD_DIR'"
fi
export BUILD_DIR

if ((CLEAN_FIRST)); then
    printf '==> Cleaning\n'
    "$ROOT_DIR/clean.sh"
fi

configure_cmd=(
    cmake
    -S "$ROOT_DIR"
    -B "$BUILD_DIR"
    -G "$GENERATOR"
    "-DCMAKE_BUILD_TYPE=$BUILD_TYPE"
    "-DSYSTEM_WATCH_WERROR=$WERROR"
    "-DBUILD_TESTING=$BUILD_TESTING"
)
if ((${#CMAKE_EXTRA[@]})); then
    configure_cmd+=("${CMAKE_EXTRA[@]}")
fi

printf '==> Configuring (%s, %s)\n' "$BUILD_TYPE" "$GENERATOR"
"${configure_cmd[@]}"

build_cmd=(cmake --build "$BUILD_DIR" --parallel)
if [[ -n "$JOBS" ]]; then
    build_cmd+=("$JOBS")
fi

printf '==> Building\n'
"${build_cmd[@]}"

if ((RUN_TESTS)); then
    printf '==> Testing\n'
    ctest --test-dir "$BUILD_DIR" --output-on-failure
fi

binary="$BUILD_DIR/system-watch"
if [[ ! -x "$binary" && -x "$BUILD_DIR/$BUILD_TYPE/system-watch" ]]; then
    binary="$BUILD_DIR/$BUILD_TYPE/system-watch"
fi

if [[ -x "$binary" ]]; then
    printf '==> Ready: %s\n' "$binary"
else
    printf 'build.sh: build finished but executable was not found\n' >&2
    exit 1
fi
