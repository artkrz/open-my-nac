#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

cc -Wall -Wextra -Werror -fsanitize=address,undefined \
    -I"$ROOT/main" \
    "$ROOT/main/oled_ui.c" \
    "$ROOT/test/host/test_oled_ui.c" \
    -o "$TMP/test_oled_ui"

"$TMP/test_oled_ui" "$@"
