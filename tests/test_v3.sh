#!/usr/bin/env bash
# The Version 3 terminal trace from the assignment (a successful and a late
# cancellation), then the other replies and two cancellations answered
# after a single, merged SIGUSR1.
# Usage: tests/test_v3.sh        (about 35 s: one second per line)
# Writes tests/transcripts/v3_trace.txt

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
source "$ROOT/tests/lib.sh"
init "$ROOT/v3" "$ROOT/tests/transcripts/v3_trace.txt" \
     "Version 3 | Cancel a waiting job with SIGUSR1" no

step 01 "Start the server; create the inputs."
start_server
run_lines "seq 1 30 > long.txt
printf 'Draft\n' > draft.txt"

step 02 "Both printers are busy."
run "./client submit long.txt"
expect "ACCEPTED 1"
run "./client submit long.txt"
expect "ACCEPTED 2"
wait_log ": PRINTING 1$"
wait_log ": PRINTING 2$"

step 03 "Job 3 enters the waiting list."
run "./client submit draft.txt"
expect "ACCEPTED 3"

step 04 "Job 3 is still waiting."
run "./client status 3"
expect "QUEUED"

step 05 "Read the CANCEL record; mark job 3 cancelled."
run "./client cancel $SPID 3"
expect "CANCELLED"

step 06 "Job 1 has already been claimed; keep printing."
run "./client cancel $SPID 1"
expect "TOO_LATE"

step 07 "Read the stored state."
run "./client status 3"
expect "CANCELLED"

step EXTRA-1 "The other replies from the table."
run "./client cancel $SPID 3"
expect "ALREADY_CANCELLED"
run "./client cancel $SPID 99"
expect "NOT_FOUND"
run "./client status 99"
expect "NOT_FOUND"
run "./client submit missing.txt"
expect "REJECTED"

step EXTRA-2 "Two cancellations, one wake-up: the server is frozen, so both SIGUSR1 merge."
run "./client submit draft.txt"
expect "ACCEPTED 4"
run "./client submit draft.txt"
expect "ACCEPTED 5"
before=$(wc -l < "$SERVER_LOG")
run_lines "kill -STOP $SPID
./client cancel $SPID 4 &
./client cancel $SPID 5 &
sleep 1; kill -CONT $SPID; wait"
expect "CANCELLED
CANCELLED"
sleep 0.2
after="$(tail -n +"$((before + 1))" "$SERVER_LOG")"
check "one SIGUSR1 wake-up answered both cancellations" \
    test "$(grep -c '^SIGUSR1:' <<< "$after")" = 1 -a "$(grep -c '^CANCEL [45] -> CANCELLED$' <<< "$after")" = 2

step 08 "Either job may finish first. After both DONE events:"
wait_log ": DONE 1$"
wait_log ": DONE 2$"
run "cmp long.txt output/job_1.txt && echo MATCH"
expect "MATCH"
run "cmp long.txt output/job_2.txt && echo MATCH"
expect "MATCH"

step 09 "Job 3 created no output."
run 'test ! -e output/job_3.txt && \
  echo "No printed copy"'
expect "No printed copy"
check "jobs 4 and 5 created no output" test ! -e output/job_4.txt -a ! -e output/job_5.txt
for id in 1 2; do
    check "job $id has exactly one PRINTING and one DONE event" \
        test "$(count_log ": PRINTING $id\$")" = 1 -a "$(count_log ": DONE $id\$")" = 1
done

finish V3
