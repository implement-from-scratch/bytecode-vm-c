#!/bin/sh
# Integration test: run every tests/programs/*.mini and compare what it
# prints (stdout and stderr together) with the .expected file beside it.
# A program that should fail says so in a comment: # expect-status: 70
# Usage: tests/integration.sh ./mini [wrapper...]
set -u

APP=$1
shift
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$(mktemp)
trap 'rm -f "$OUT"' EXIT

failures=0
for program in "$HERE"/programs/*.mini; do
    name=$(basename "$program" .mini)
    want_status=$(sed -n 's/^# expect-status: //p' "$program")
    want_status=${want_status:-0}
    "$@" "$APP" "$program" > "$OUT" 2>&1
    status=$?
    if [ "$status" -ne "$want_status" ]; then
        echo "FAIL: $name: exit status $status, expected $want_status"
        sed 's/^/      /' "$OUT" | head -20
        failures=$((failures + 1))
    elif ! diff -u "$HERE/programs/$name.expected" "$OUT" > /dev/null; then
        echo "FAIL: $name: output differs"
        diff -u "$HERE/programs/$name.expected" "$OUT" | head -30
        failures=$((failures + 1))
    else
        echo "ok:   $name"
    fi
done

# Every program again, collecting garbage before every allocation: a
# missing root would free a live object and change the output.
for program in "$HERE"/programs/*.mini; do
    name=$(basename "$program" .mini)
    want_status=$(sed -n 's/^# expect-status: //p' "$program")
    want_status=${want_status:-0}
    MINI_GC_STRESS=1 "$@" "$APP" "$program" > "$OUT" 2>&1
    status=$?
    if [ "$status" -eq "$want_status" ] && diff -u "$HERE/programs/$name.expected" "$OUT" > /dev/null; then
        echo "ok:   $name (gc stress)"
    else
        echo "FAIL: $name under MINI_GC_STRESS=1"
        diff -u "$HERE/programs/$name.expected" "$OUT" | head -20
        failures=$((failures + 1))
    fi
done

# -g reports the collector's work; the garbage program must collect.
"$@" "$APP" -g "$HERE/programs/garbage.mini" > "$OUT" 2>&1
if grep -Eq "^gc: [1-9][0-9]* collections, [1-9][0-9]* objects freed" "$OUT"; then
    echo "ok:   -g reports collections"
else
    echo "FAIL: -g output:"
    cat "$OUT"
    failures=$((failures + 1))
fi

# Reading the program from standard input, and the bytecode listing.
printf 'print 6 * 7;\n' | "$@" "$APP" > "$OUT" 2>&1
if [ "$(cat "$OUT")" = "42" ]; then
    echo "ok:   program from stdin"
else
    echo "FAIL: program from stdin printed: $(cat "$OUT")"
    failures=$((failures + 1))
fi
printf 'print 1 + 2;\n' | "$@" "$APP" -d > "$OUT" 2>&1
if grep -q "OP_ADD" "$OUT" && grep -q "== output ==" "$OUT" && tail -n 1 "$OUT" | grep -qx 3; then
    echo "ok:   -d prints the bytecode, then runs"
else
    echo "FAIL: -d output:"
    cat "$OUT"
    failures=$((failures + 1))
fi
# The exact bytecode listing for one small program (the guide shows it).
"$@" "$APP" -d "$HERE/listing/add.mini" > "$OUT" 2>&1
if diff -u "$HERE/listing/add.expected" "$OUT" > /dev/null; then
    echo "ok:   bytecode listing of add.mini"
else
    echo "FAIL: bytecode listing of add.mini differs"
    diff -u "$HERE/listing/add.expected" "$OUT"
    failures=$((failures + 1))
fi
"$@" "$APP" /nonexistent/file.mini > "$OUT" 2>&1
if [ $? -eq 66 ]; then
    echo "ok:   a missing file exits with 66"
else
    echo "FAIL: a missing file did not exit with 66"
    failures=$((failures + 1))
fi

if [ "$failures" -ne 0 ]; then
    echo "$failures integration test(s) failed."
    exit 1
fi
echo "All integration tests passed."
