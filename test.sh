#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/service"
work=$(mktemp -d)
cc -Isrc tests/savecloud_sources_test.c src/savecloud_sources.c -o "$work/sources"
cc -Isrc tests/recovery_test.c src/savecloud_recovery.c src/savecloud_events.c -lminizip -lz -o "$work/recovery"
cc -Isrc tests/title_recovery_test.c src/savecloud_recovery.c src/savecloud_sources.c -lminizip -lz -o "$work/title"
"$work/sources"
"$work/recovery"
"$work/title"
