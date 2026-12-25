#!/bin/sh
# SPDX-License-Identifier: MIT
# Host-only tests with synthetic loader fixtures.
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/carmel2-loader-tests.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM
"${HOSTCC:-cc}" -std=c11 -Wall -Wextra -Werror -O2 -fshort-wchar \
    "$@" loader_test.c -o "$tmp/loader_test"
"$tmp/loader_test"
