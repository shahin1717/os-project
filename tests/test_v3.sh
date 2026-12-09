#!/usr/bin/env bash
# Replays the Version 3 trace from the assignment and checks every reply.
# Extra checks: ALREADY_CANCELLED, NOT_FOUND, REJECTED, and two CANCEL
# requests answered after a single (merged) SIGUSR1.
#
# Usage: tests/test_v3.sh        (takes about 35 s: 1 s per line, as in the demo)
# Writes the transcript to tests/transcripts/v3_trace.txt

set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
V3="$ROOT/v3"
SAMPLES="../samples"                        # relative to v3/
TRANSCRIPT="$ROOT/tests/transcripts/v3_trace.txt"
SERVER_LOG="$(mktemp)"
FAILS=0

cd "$V3" || exit 1
make -s || exit 1
rm -rf output

T2=""                                       # Terminal 2 transcript
log() { T2+="$1"$'\n'; echo "$1"; }

# expect "<expected reply>" <client args...>
expect() {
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

# wait_log "<text>"  — wait (max 60 s) until the server prints the text
wait_log() {
    for _ in $(seq 1 600); do
        grep -q -- "$1" "$SERVER_LOG" && return 0
        sleep 0.1
    done
    log "  FAIL: server never printed '$1'"
    FAILS=$((FAILS + 1))
    return 1
}

check() {   # check "<description>" <command...>
    local what="$1"; shift
    if "$@"; then log "$what: OK"; else log "$what: FAIL"; FAILS=$((FAILS + 1)); fi
}

# 01 Start a fresh server, one second per line.
./server 1 > "$SERVER_LOG" 2>&1 &
SPID=$!
wait_log "READY pid=$SPID"
log "# server READY pid=$SPID"

# 02 Two long jobs keep both printers busy.
expect "ACCEPTED 1" submit "$SAMPLES/long.txt"
expect "ACCEPTED 2" submit "$SAMPLES/long.txt"
wait_log "PRINTING 1"
wait_log "PRINTING 2"

# 03-07 The assignment trace.
expect "ACCEPTED 3" submit "$SAMPLES/draft.txt"
expect "QUEUED"     status 3
expect "CANCELLED"  cancel "$SPID" 3
expect "TOO_LATE"   cancel "$SPID" 1
expect "CANCELLED"  status 3

# Remaining replies from the table.
expect "ALREADY_CANCELLED" cancel "$SPID" 3
expect "NOT_FOUND"         cancel "$SPID" 99
expect "NOT_FOUND"         status 99
expect "REJECTED"          submit "$SAMPLES/missing.txt"

# Two cancellations, one wake-up: freeze the server so both SIGUSR1
# signals are pending at once and merge into one delivery.
expect "ACCEPTED 4" submit "$SAMPLES/draft.txt"
expect "ACCEPTED 5" submit "$SAMPLES/draft.txt"
log "# kill -STOP server; two clients cancel 4 and 5; kill -CONT server"
kill -STOP "$SPID"
./client cancel "$SPID" 4 > "$V3/.r4" 2>&1 &
C4=$!
./client cancel "$SPID" 5 > "$V3/.r5" 2>&1 &
C5=$!
sleep 1
kill -CONT "$SPID"
wait "$C4" "$C5"
log "cancel 4 -> $(cat "$V3/.r4")"
log "cancel 5 -> $(cat "$V3/.r5")"
[[ "$(cat "$V3/.r4")" == "CANCELLED" ]] || { log "  FAIL"; FAILS=$((FAILS + 1)); }
[[ "$(cat "$V3/.r5")" == "CANCELLED" ]] || { log "  FAIL"; FAILS=$((FAILS + 1)); }
rm -f "$V3/.r4" "$V3/.r5"

# 08 Wait for both long jobs and compare the copies.
wait_log "DONE 1"
wait_log "DONE 2"
check "cmp long.txt output/job_1.txt" cmp -s "$SAMPLES/long.txt" output/job_1.txt
check "cmp long.txt output/job_2.txt" cmp -s "$SAMPLES/long.txt" output/job_2.txt

# 09 Cancelled jobs created no output.
for id in 3 4 5; do
    check "no output/job_$id.txt" test ! -e "output/job_$id.txt"
done

# Each printed job has exactly one PRINTING and one DONE event.
for id in 1 2; do
    check "job $id: one PRINTING, one DONE" \
        test "$(grep -c ": PRINTING $id\$" "$SERVER_LOG")" = 1 -a \
             "$(grep -c ": DONE $id\$" "$SERVER_LOG")" = 1
done

# Shut down cleanly with Ctrl+C (SIGINT).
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
    echo "ALL V3 CHECKS PASSED (transcript: tests/transcripts/v3_trace.txt)"
else
    echo "$FAILS CHECK(S) FAILED (transcript: tests/transcripts/v3_trace.txt)"
    exit 1
fi
