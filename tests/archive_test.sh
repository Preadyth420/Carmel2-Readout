#!/bin/sh
# SPDX-License-Identifier: MIT
# Host-only tests with synthetic archive fixtures.
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/carmel2-archive-tests.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM
"${HOSTCC:-cc}" -std=c11 -Wall -Wextra -Werror -O2 -fshort-wchar \
    "$@" archive_test.c -o "$tmp/archive_test"
"$tmp/archive_test"
