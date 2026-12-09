#!/usr/bin/env bash
# The Version 2 terminal trace from the assignment: the idle demonstration
# (30-line job, then a one-line job) and the batch of ten jobs.
# Usage: tests/test_v2.sh        (about 35 s: one second per line)
# Writes tests/transcripts/v2_trace.txt

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
source "$ROOT/tests/lib.sh"
init "$ROOT/v2" "$ROOT/tests/transcripts/v2_trace.txt" \
     "Version 2 | Two printers share the waiting jobs" no

step 01 "Both printers are asleep."
start_server
run_lines "seq 1 30 > long.txt
printf 'Note\n' > short.txt"

step 02 "A printer wakes and takes the long job."
run "./client submit long.txt"
expect "ACCEPTED 1"
wait_log ": PRINTING 1$"

step 03 "The other printer wakes while the first is busy."
run "./client submit short.txt"
expect "ACCEPTED 2"
wait_log ": PRINTING 2$"

step 04 "Job 1 is still printing. After DONE 2:"
wait_log ": DONE 2$"
check "job 2 DONE while job 1 still printing" test "$(count_log ': DONE 1$')" = 0
run "cmp short.txt output/job_2.txt && echo MATCH"
expect "MATCH"

step 05 "Both printers block again. After DONE 1:"
wait_log ": DONE 1$"
run "cmp long.txt output/job_1.txt && echo MATCH"
expect "MATCH"
check "the long job was taken first" \
    test "$(grep -n ': PRINTING 1$' "$SERVER_LOG" | cut -d: -f1)" -lt \
         "$(grep -n ': PRINTING 2$' "$SERVER_LOG" | cut -d: -f1)"
check "the short job finished first" \
    test "$(grep -n ': DONE 2$' "$SERVER_LOG" | cut -d: -f1)" -lt \
         "$(grep -n ': DONE 1$' "$SERVER_LOG" | cut -d: -f1)"

emit ""
emit "Continue in the same terminals | Ten more jobs"

step 01 "Both workers wake as work arrives; each job is claimed once."
run 'for i in $(seq 1 10); do
  ./client submit short.txt
done'
expect "$(for i in $(seq 3 12); do echo "ACCEPTED $i"; done)"

step 02 "Wait until all ten IDs have one PRINTING and one DONE event each."
for id in $(seq 3 12); do wait_log ": DONE $id$" || break; done
run 'for id in $(seq 3 12); do
  cmp short.txt "output/job_$id.txt" || break
  echo "MATCH $id"
done'
expect "$(for id in $(seq 3 12); do echo "MATCH $id"; done)"

bad=0
for id in $(seq 1 12); do
    [[ "$(count_log ": PRINTING $id\$")" == 1 && "$(count_log ": DONE $id\$")" == 1 ]] || bad=$((bad + 1))
done
check "jobs 1-12 each have exactly one PRINTING and one DONE event" test "$bad" = 0
check "both printers did work" test "$(count_log '^A: PRINTING')" -gt 0 -a "$(count_log '^B: PRINTING')" -gt 0

finish V2
