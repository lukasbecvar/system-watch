#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT_DIR/build}"
ALL=0
DRY_RUN=0

usage() {
    cat <<EOF
Usage: ./clean.sh [OPTIONS]

Options:
  -a, --all       Also remove cmake-build-*/ and out/ directories
  -n, --dry-run   Show what would be removed
  -h, --help      Show this help

Environment:
  BUILD_DIR       Build directory to clean (default: $ROOT_DIR/build)
EOF
}

die() {
    printf 'clean.sh: %s\n' "$*" >&2
    exit 2
}

while (($#)); do
    case "$1" in
        -a|--all) ALL=1; shift ;;
        -n|--dry-run) DRY_RUN=1; shift ;;
        -h|--help) usage; exit 0 ;;
        *) die "unknown option '$1' (try --help)" ;;
    esac
done

if [[ "$BUILD_DIR" != /* ]]; then
    BUILD_DIR="$ROOT_DIR/$BUILD_DIR"
fi
if command -v realpath >/dev/null 2>&1; then
    BUILD_DIR="$(realpath -m -- "$BUILD_DIR")"
fi

if [[ -z "$BUILD_DIR" || "$BUILD_DIR" == "/" || \
      "$BUILD_DIR" == "$ROOT_DIR" || "$BUILD_DIR" == "${HOME:-/nonexistent}" ]]; then
    die "refusing to remove unsafe path '$BUILD_DIR'"
fi

targets=()
add_target() {
    local path="$1"
    if [[ -e "$path" || -L "$path" ]]; then
        targets+=("$path")
    fi
}

add_target "$BUILD_DIR"

# Local packaging outputs from ./package.sh (names overridable there)
PACKAGE_BUILD_DIR="${PACKAGE_BUILD_DIR:-$ROOT_DIR/build-package}"
PACKAGE_DIR="${PACKAGE_DIR:-$ROOT_DIR/dist}"
if [[ "$PACKAGE_BUILD_DIR" != /* ]]; then
    PACKAGE_BUILD_DIR="$ROOT_DIR/$PACKAGE_BUILD_DIR"
fi
if [[ "$PACKAGE_DIR" != /* ]]; then
    PACKAGE_DIR="$ROOT_DIR/$PACKAGE_DIR"
fi
add_target "$PACKAGE_BUILD_DIR"
add_target "$PACKAGE_DIR"

if ((ALL)); then
    shopt -s nullglob
    for path in "$ROOT_DIR"/cmake-build-* "$ROOT_DIR"/out; do
        add_target "$path"
    done
    shopt -u nullglob
fi

if ((DRY_RUN)); then
    if ((${#targets[@]} == 0)); then
        printf 'Nothing to clean.\n'
    else
        printf 'Would remove:\n'
        printf '  %s\n' "${targets[@]}"
    fi
    exit 0
fi

if ((${#targets[@]} == 0)); then
    printf 'Nothing to clean.\n'
    exit 0
fi

for target in "${targets[@]}"; do
    rm -rf -- "$target"
    printf 'Removed %s\n' "$target"
done
