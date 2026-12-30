#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
"${CC:-cc}" -std=c99 -Wall -Wextra -Werror -pedantic -Isrc \
    src/effect.c tests/effect.c -o "$build/effect"
"$build/effect"
