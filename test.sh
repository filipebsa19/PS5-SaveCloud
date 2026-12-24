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

cc -Isrc -Wno-deprecated-declarations tests/savecloud_changes_test.c -lcrypto -lminizip -lz -o "$work/content"
"$work/content"
cc -Isrc tests/audit_test.c src/savecloud_recovery.c src/savecloud_sources.c -o "$work/audit" -lminizip -lz -lpthread
"$work/audit"
