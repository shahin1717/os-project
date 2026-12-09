# How to build and run

Campus Print Spooler, UFAZ L3 Operating Systems Architecture, 2026–2027.
This file covers the three items the assignment asks for: **build instructions**,
**sample inputs** and **test transcripts**.

## 1. Requirements

- Linux (tested on Ubuntu 24.04 under WSL2)
- `gcc` and `make` (`sudo apt install build-essential`)

## 2. Build

From the project root, build all three versions:

```sh
make
```

Or build one version:

```sh
cd v1 && make        # same for v2 and v3
```

Each version folder then contains its own `server` and `client`.

## 3. Run

Open two terminals and go to the **same version folder** in both (for example `v3/`).
The client finds the server's message queue through the current directory, so both must
run in the same folder.

The server prints `READY pid=<pid>`. It pauses one second per copied line (demo);
`./server 0` turns the pause off. Stop it with **Ctrl+C**. Printed copies appear in
`output/job_<id>.txt` in that folder.

### Version 1: one printer (Trace 1)

```sh
# Terminal 1
cd v1
./server

# Terminal 2
cd v1
printf 'Line 1\nLine 2\nLine 3\n' > notes.txt
./client submit notes.txt                    # ACCEPTED 1
# wait for DONE 1 in Terminal 1
cmp notes.txt output/job_1.txt && echo MATCH # MATCH
./client submit missing.txt                  # REJECTED
```

### Version 2: two printers

```sh
# Terminal 1
cd v2
./server

# Terminal 2
cd v2
seq 1 30 > long.txt
printf 'Note\n' > short.txt
./client submit long.txt                     # ACCEPTED 1
./client submit short.txt                    # ACCEPTED 2
# job 2 finishes first; after DONE 2:
cmp short.txt output/job_2.txt && echo MATCH
# after DONE 1:
cmp long.txt output/job_1.txt && echo MATCH

# ten more jobs
for i in $(seq 1 10); do
  ./client submit short.txt
done
for id in $(seq 3 12); do
  cmp short.txt "output/job_$id.txt" || break
  echo "MATCH $id"
done
```

### Version 3: cancel a waiting job

Use the PID the server prints in place of `<pid>`.

```sh
# Terminal 1
cd v3
./server                                     # READY pid=<pid>

# Terminal 2
cd v3
seq 1 30 > long.txt
printf 'Draft\n' > draft.txt
./client submit long.txt                     # ACCEPTED 1
./client submit long.txt                     # ACCEPTED 2  (both printers busy)
./client submit draft.txt                    # ACCEPTED 3  (waiting)
./client status 3                            # QUEUED
./client cancel <pid> 3                      # CANCELLED
./client cancel <pid> 1                      # TOO_LATE
./client status 3                            # CANCELLED
# after both DONE events:
cmp long.txt output/job_1.txt && echo MATCH
cmp long.txt output/job_2.txt && echo MATCH
test ! -e output/job_3.txt && echo "No printed copy"
```

Send the two `cancel` commands while the 30-line jobs are still printing (about 30 s).

## 4. Sample inputs

`samples/` holds the input files from the traces, made with the same commands:

| File | Made with | Used in |
|---|---|---|
| `samples/notes.txt` | `printf 'Line 1\nLine 2\nLine 3\n'` | V1 |
| `samples/long.txt` | `seq 1 30` | V2, V3 |
| `samples/short.txt` | `printf 'Note\n'` | V2 |
| `samples/draft.txt` | `printf 'Draft\n'` | V3 |

To use them in place of creating the files: `cp ../samples/*.txt .` inside a version folder.
`missing.txt` is meant not to exist.

## 5. Tests and transcripts

```sh
make test            # all three, about 80 s
tests/test_v1.sh     # or one at a time: about 10 s
tests/test_v2.sh     # about 35 s
tests/test_v3.sh     # about 35 s
```

Each script replays the matching trace from the assignment with the same commands, checks
every reply and output file, and prints `ALL Vn CHECKS PASSED`. It writes a transcript:

| Transcript | Shows |
|---|---|
| `tests/transcripts/v1_trace.txt` | Trace 1: an accepted and a rejected request, the copy matches |
| `tests/transcripts/v2_trace.txt` | idle trace (long then short job) and batch trace (ten jobs) |
| `tests/transcripts/v3_trace.txt` | a successful and a late cancellation, plus two cancels answered by one wake-up |

Each transcript is laid out by step, like the traces: the Terminal 2 commands with their
output, the server lines from Terminal 1, then the list of checks and the full server log.

## 6. If something goes wrong

- **`Server is not running (no message queue here)`**: start `./server` first, and run the
  client in the same folder as the server.
- **A server crashed and left its queue behind**: starting `./server` again removes the old
  queue. To check by hand: `ipcs -q`; to remove one: `ipcrm -q <msqid>`.
- **`cancel` needs the server's PID**: it is the number in `READY pid=...`.

## 7. More

- `report.pdf`: the short report (design, required explanations, test results)
- `docs/v1_explained.pdf`, `v2_explained.pdf`, `v3_explained.pdf`: code walkthroughs, with
  `_short` versions for a quick read
