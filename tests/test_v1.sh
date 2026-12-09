#!/usr/bin/env bash
# Trace 1 from the assignment (Version 1), plus a check of submission order.
# Usage: tests/test_v1.sh        (about 10 s: one second per line)
# Writes tests/transcripts/v1_trace.txt

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
source "$ROOT/tests/lib.sh"
init "$ROOT/v1" "$ROOT/tests/transcripts/v1_trace.txt" \
     "Version 1 | Trace 1: submit and check a three-line file" yes

step 01 "Start the server; open Terminal 2 in the same directory."
start_server

step 02 "Waiting for a request."
run "printf 'Line 1\nLine 2\nLine 3\n' > notes.txt"

step 03-04 "Check the path; assign job 1. Send the job number."
run "./client submit notes.txt"
expect "ACCEPTED 1"

step 05 "One line is copied each second. Wait for DONE 1 before comparing."
wait_log "^DONE 1$"

step 06 "Server stays running."
run "cmp notes.txt output/job_1.txt && echo MATCH"
expect "MATCH"

step 07 "File missing: reject the request without assigning a job ID."
run "./client submit missing.txt"
expect "REJECTED"

step EXTRA "Submission order: job 3 starts only after job 2 is DONE."
run "printf 'Note\n' > short.txt"
run "./client submit notes.txt"
expect "ACCEPTED 2"
run "./client submit short.txt"
expect "ACCEPTED 3"
wait_log "^DONE 3$"
run "cmp notes.txt output/job_2.txt && echo MATCH"
expect "MATCH"
run "cmp short.txt output/job_3.txt && echo MATCH"
expect "MATCH"
check "job 2 DONE before job 3 PRINTING" \
    test "$(grep -n '^DONE 2$' "$SERVER_LOG" | cut -d: -f1)" -lt \
         "$(grep -n '^PRINTING 3$' "$SERVER_LOG" | cut -d: -f1)"
check "REJECTED used no ID (accepted IDs are 1, 2, 3)" \
    test "$(count_log '^PRINTING ')" = 3
check "input file unchanged" \
    test "$(cat notes.txt)" = "$(printf 'Line 1\nLine 2\nLine 3')"

finish V1
