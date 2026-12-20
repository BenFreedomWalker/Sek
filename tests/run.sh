#!/bin/sh
set -eu
actual="$(./build/sektor tests/basic.sek)"
expected='Building:
Sample APK
Hello
Hello, Sektor!
Welcome to Sektor.
Numeric variable: Hello'
if [ "$actual" != "$expected" ]; then
    printf 'FAIL\nExpected:\n%s\nGot:\n%s\n' "$expected" "$actual" >&2
    exit 1
fi
printf 'PASS: basic language execution and f-strings\n'
