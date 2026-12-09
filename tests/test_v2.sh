#!/usr/bin/env bash
# Replays both Version 2 demonstrations from the assignment:
#   1. a 30-line job then a 1-line job: the short one finishes first;
#   2. ten more jobs: each has one PRINTING, one DONE and a matching copy.
#
# Usage: tests/test_v2.sh        (takes about 35 s: 1 s per line, as in the demo)
# Writes the transcript to tests/transcripts/v2_trace.txt

set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
V2="$ROOT/v2"
SAMPLES="../samples"                        # relative to v2/
TRANSCRIPT="$ROOT/tests/transcripts/v2_trace.txt"
SERVER_LOG="$(mktemp)"
FAILS=0

cd "$V2" || exit 1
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

line_of() { grep -n -- "$1" "$SERVER_LOG" | head -1 | cut -d: -f1; }

# 01 Fresh server, both printers idle.
./server 1 > "$SERVER_LOG" 2>&1 &
SPID=$!
wait_log "READY pid=$SPID"
log "# server READY pid=$SPID"

# 02-03 Long job, then short job.
expect "ACCEPTED 1" submit "$SAMPLES/long.txt"
expect "ACCEPTED 2" submit "$SAMPLES/short.txt"

# 04 The short job finishes while the long one is still printing.
wait_log ": DONE 2$"
check "cmp short.txt output/job_2.txt" cmp -s "$SAMPLES/short.txt" output/job_2.txt
check "job 2 done while job 1 still printing" bash -c "! grep -q ': DONE 1$' '$SERVER_LOG'"

# 05 Then the long job.
wait_log ": DONE 1$"
check "cmp long.txt output/job_1.txt" cmp -s "$SAMPLES/long.txt" output/job_1.txt
check "DONE 2 logged before DONE 1" test "$(line_of ': DONE 2$')" -lt "$(line_of ': DONE 1$')"

# Ten more jobs.
log "\$ for i in \$(seq 1 10); do ./client submit short.txt; done"
for i in $(seq 1 10); do
    expect "ACCEPTED $((i + 2))" submit "$SAMPLES/short.txt"
done
wait_log ": DONE 12$"
for id in $(seq 3 12); do wait_log ": DONE $id$" >/dev/null; done

for id in $(seq 1 12); do
    p=$(grep -c ": PRINTING $id\$" "$SERVER_LOG")
    d=$(grep -c ": DONE $id\$" "$SERVER_LOG")
    [[ $p -eq 1 && $d -eq 1 ]] || { log "job $id: $p PRINTING, $d DONE: FAIL"; FAILS=$((FAILS + 1)); }
done
log "every job 1-12 has exactly one PRINTING and one DONE: checked"
for id in $(seq 3 12); do
    if cmp -s "$SAMPLES/short.txt" "output/job_$id.txt"; then
        log "MATCH $id"
    else
        log "MISMATCH $id: FAIL"; FAILS=$((FAILS + 1))
    fi
done
check "both printers were used" bash -c "grep -q '^A: PRINTING' '$SERVER_LOG' && grep -q '^B: PRINTING' '$SERVER_LOG'"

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
    echo "ALL V2 CHECKS PASSED (transcript: tests/transcripts/v2_trace.txt)"
else
    echo "$FAILS CHECK(S) FAILED (transcript: tests/transcripts/v2_trace.txt)"
    exit 1
fi
