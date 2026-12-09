#!/usr/bin/env bash
# Replays Trace 1 (Version 1) from the assignment and checks every reply.
# Extra check: two accepted jobs print in submission order.
#
# Usage: tests/test_v1.sh        (takes about 10 s: 1 s per line, as in the demo)
# Writes the transcript to tests/transcripts/v1_trace.txt

set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
V1="$ROOT/v1"
SAMPLES="../samples"                        # relative to v1/
TRANSCRIPT="$ROOT/tests/transcripts/v1_trace.txt"
SERVER_LOG="$(mktemp)"
FAILS=0

cd "$V1" || exit 1
make -s || exit 1
rm -rf output

T2=""
log() { T2+="$1"$'\n'; echo "$1"; }

expect() {      # expect "<reply>" <client args...>
    local want="$1"; shift
    local got
    got="$(./client "$@" 2>&1)"
    log "\$ ./client $*"
    log "$got"
    if [[ "$got" != "$want" ]]; then
        log "  ^ FAIL: expected '$want'"
        FAILS=$((FAILS + 1))
    fi
}

wait_log() {    # wait (max 60 s) until the server prints the text
    for _ in $(seq 1 600); do
        grep -q -- "$1" "$SERVER_LOG" && return 0
        sleep 0.1
    done
    log "  FAIL: server never printed '$1'"
    FAILS=$((FAILS + 1))
    return 1
}

check() {       # check "<description>" <command...>
    local what="$1"; shift
    if "$@"; then log "$what: OK"; else log "$what: FAIL"; FAILS=$((FAILS + 1)); fi
}

# 01 Fresh server, one second per line.
./server 1 > "$SERVER_LOG" 2>&1 &
SPID=$!
wait_log "READY pid=$SPID"
log "# server READY pid=$SPID"

# 03-05 Submit the three-line file and wait for DONE 1.
expect "ACCEPTED 1" submit "$SAMPLES/notes.txt"
wait_log "^DONE 1"

# 06 Compare the printed copy.
check "cmp notes.txt output/job_1.txt" cmp -s "$SAMPLES/notes.txt" output/job_1.txt

# 07 Missing file: rejected, no ID used.
expect "REJECTED" submit "$SAMPLES/missing.txt"

# Extra: two jobs print one after the other, in submission order.
# (Job 3's receipt waits until job 2 is printed: V1 has one loop.)
expect "ACCEPTED 2" submit "$SAMPLES/notes.txt"
expect "ACCEPTED 3" submit "$SAMPLES/short.txt"
wait_log "^DONE 3"
check "job 2 done before job 3 starts" \
    test "$(grep -n '^DONE 2$' "$SERVER_LOG" | cut -d: -f1)" -lt \
         "$(grep -n '^PRINTING 3$' "$SERVER_LOG" | cut -d: -f1)"
check "cmp notes.txt output/job_2.txt" cmp -s "$SAMPLES/notes.txt" output/job_2.txt
check "cmp short.txt output/job_3.txt" cmp -s "$SAMPLES/short.txt" output/job_3.txt
check "input files unchanged" test "$(cat "$SAMPLES/notes.txt")" = "$(printf 'Line 1\nLine 2\nLine 3')"

kill -INT "$SPID"
wait "$SPID"
check "server stopped cleanly" grep -q "Server stopped." "$SERVER_LOG"

{
    echo "=== Terminal 2 | Client and shell ==="
    printf '%s' "$T2"
    echo
    echo "=== Terminal 1 | Server ==="
    cat "$SERVER_LOG"
} > "$TRANSCRIPT"
rm -f "$SERVER_LOG"

echo
if [[ $FAILS -eq 0 ]]; then
    echo "ALL V1 CHECKS PASSED (transcript: tests/transcripts/v1_trace.txt)"
else
    echo "$FAILS CHECK(S) FAILED (transcript: tests/transcripts/v1_trace.txt)"
    exit 1
fi
