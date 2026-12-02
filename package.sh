#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="${BUILD_DIR:-build-package}"
PACKAGE_DIR="${PACKAGE_DIR:-dist}"
BUILD_TYPE="${BUILD_TYPE:-Release}"
GENERATOR="${GENERATOR:-Ninja}"
JOBS="${JOBS:-}"
WERROR="${WERROR:-OFF}"
BUILD_TESTING="${BUILD_TESTING:-ON}"
RUN_TESTS="${RUN_TESTS:-1}"
VERSION="${VERSION:-${SYSTEM_WATCH_VERSION:-}}"
PACKAGE_GENERATORS=()
CMAKE_EXTRA=()

usage() {
    cat <<EOF
Usage: ./package.sh [OPTIONS] [CMAKE_ARGS...]

Build DEB and/or RPM packages from the current tree, no release required.

Options:
  -b, --build-dir DIR      Build directory (default: build-package; env BUILD_DIR)
  -o, --output-dir DIR     Package output directory (default: dist; env PACKAGE_DIR)
  -t, --build-type TYPE    CMake build type (default: Release; env BUILD_TYPE)
  -g, --generator NAME     CMake generator (default: Ninja; env GENERATOR)
  -p, --package-generator G  CPack generator: DEB or RPM (repeatable;
                             default: DEB and RPM; env PACKAGE_GENERATORS="DEB RPM")
  -j, --jobs N             Parallel build jobs (env JOBS)
      --version VER        Package version (e.g. 1.2.3; otherwise auto-detected
                             from a git tag, else project default; env VERSION)
      --werror             Treat compiler warnings as errors (default off)
      --no-tests           Do not build or run the test suite
      --skip-tests         Build tests but do not run them
      --                   Pass remaining arguments directly to cmake
  -h, --help               Show this help

Examples:
  ./package.sh                         # DEB + RPM into ./dist
  ./package.sh -p DEB                  # only Debian package
  ./package.sh -p RPM -p DEB           # both, explicitly
  ./package.sh --version 1.2.3         # override version
  PACKAGE_GENERATORS=DEB ./package.sh  # via environment

RPM packaging requires 'rpmbuild' to be installed; DEB requires 'dpkg-deb'.
EOF
}

die() {
    printf 'package.sh: %s\n' "$*" >&2
    exit 2
}

need_value() {
    if (($# < 2)); then
        die "$1 requires a value"
    fi
}

# env-provided generators (space-separated)
if [[ -n "${PACKAGE_GENERATORS:-}" ]]; then
    # shellcheck disable=SC2206
    PACKAGE_GENERATORS=( ${PACKAGE_GENERATORS} )
fi

while (($#)); do
    case "$1" in
        -b|--build-dir) need_value "$@"; BUILD_DIR="$2"; shift 2 ;;
        --build-dir=*) BUILD_DIR="${1#*=}"; shift ;;
        -o|--output-dir) need_value "$@"; PACKAGE_DIR="$2"; shift 2 ;;
        --output-dir=*) PACKAGE_DIR="${1#*=}"; shift ;;
        -t|--build-type) need_value "$@"; BUILD_TYPE="$2"; shift 2 ;;
        --build-type=*) BUILD_TYPE="${1#*=}"; shift ;;
        -g|--generator) need_value "$@"; GENERATOR="$2"; shift 2 ;;
        --generator=*) GENERATOR="${1#*=}"; shift ;;
        -p|--package-generator) need_value "$@"; PACKAGE_GENERATORS+=("$2"); shift 2 ;;
        --package-generator=*) PACKAGE_GENERATORS+=("${1#*=}"); shift ;;
        -j|--jobs) need_value "$@"; JOBS="$2"; shift 2 ;;
        --jobs=*) JOBS="${1#*=}"; shift ;;
        --version) need_value "$@"; VERSION="$2"; shift 2 ;;
        --version=*) VERSION="${1#*=}"; shift ;;
        --werror) WERROR=ON; shift ;;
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

if [[ ${#PACKAGE_GENERATORS[@]} -eq 0 ]]; then
    PACKAGE_GENERATORS=(DEB RPM)
fi

# Normalize generator names to upper case.
for index in "${!PACKAGE_GENERATORS[@]}"; do
    PACKAGE_GENERATORS[$index]="$(printf '%s' "${PACKAGE_GENERATORS[$index]}" | tr '[:lower:]' '[:upper:]')"
done

if [[ "$GENERATOR" == "Ninja" ]] && ! command -v ninja >/dev/null 2>&1; then
    printf 'ninja not found; using Unix Makefiles instead\n'
    GENERATOR="Unix Makefiles"
fi

AVAILABLE_GENERATORS=()
for gen in "${PACKAGE_GENERATORS[@]}"; do
    case "$gen" in
        DEB)
            if command -v dpkg-deb >/dev/null 2>&1; then
                AVAILABLE_GENERATORS+=("DEB")
            else
                printf "package.sh: 'dpkg-deb' is not installed; skipping DEB\n" >&2
            fi ;;
        RPM)
            if command -v rpmbuild >/dev/null 2>&1; then
                AVAILABLE_GENERATORS+=("RPM")
            else
                printf "package.sh: 'rpmbuild' is not installed; skipping RPM (Debian/Ubuntu: install 'rpm'; Fedora/RHEL: install 'rpm-build')\n" >&2
            fi ;;
        *)
            die "unsupported package generator '$gen' (use DEB or RPM)" ;;
    esac
done

if [[ ${#AVAILABLE_GENERATORS[@]} -eq 0 ]]; then
    die "no packaging tools available for requested generators (${PACKAGE_GENERATORS[*]})"
fi
PACKAGE_GENERATORS=("${AVAILABLE_GENERATORS[@]}")

if [[ "$BUILD_DIR" != /* ]]; then
    BUILD_DIR="$ROOT_DIR/$BUILD_DIR"
fi
if [[ "$PACKAGE_DIR" != /* ]]; then
    PACKAGE_DIR="$ROOT_DIR/$PACKAGE_DIR"
fi

if command -v realpath >/dev/null 2>&1; then
    BUILD_DIR="$(realpath -m -- "$BUILD_DIR")"
    PACKAGE_DIR="$(realpath -m -- "$PACKAGE_DIR")"
fi

if [[ -z "$BUILD_DIR" || "$BUILD_DIR" == "/" || "$BUILD_DIR" == "$ROOT_DIR" || "$BUILD_DIR" == "${HOME:-/nonexistent}" ]]; then
    die "refusing to use unsafe build directory '$BUILD_DIR'"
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
if [[ -n "$VERSION" ]]; then
    configure_cmd+=("-DSYSTEM_WATCH_VERSION=$VERSION")
fi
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

mkdir -p "$PACKAGE_DIR"

for gen in "${PACKAGE_GENERATORS[@]}"; do
    printf '==> Packaging (%s)\n' "$gen"
    cpack --config "$BUILD_DIR/CPackConfig.cmake" -B "$PACKAGE_DIR" -G "$gen"
done

printf '==> Packages written to: %s\n' "$PACKAGE_DIR"
find "$PACKAGE_DIR" -maxdepth 1 -type f \( -name '*.deb' -o -name '*.rpm' \) -print | sort
