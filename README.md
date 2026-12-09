# Campus Print Spooler

UFAZ L3 – Operating Systems Architecture, 2026–2027.

A print spooler in C on Linux, built in three separately runnable versions:

- **V1** – client and one simulated printer over a System V message queue
- **V2** – two printer threads (POSIX threads) sharing a FIFO of waiting jobs
- **V3** – cancel a waiting job with `SIGUSR1` + the message queue

**Build, run and test: see [HOW_TO_RUN.md](HOW_TO_RUN.md).** Short report: [report.pdf](report.pdf).

## Group
- Shahin Alakparov
- Fidan Alizada
- Parviz Bayramli

## Report and documentation

- `report.pdf`: the short project report (design, the explanations the assignment
  asks for, test results, limitations, where each deliverable is)
- `docs/v1_explained.pdf`, `docs/v2_explained.pdf`, `docs/v3_explained.pdf`: code
  walkthroughs; the `_short` versions list each technique and why it is used

## Sample inputs

`samples/` holds the input files used in the traces, created exactly as in the assignment:

```sh
printf 'Line 1\nLine 2\nLine 3\n' > samples/notes.txt
seq 1 30 > samples/long.txt
printf 'Note\n' > samples/short.txt
printf 'Draft\n' > samples/draft.txt
```

## Version 1 – one printer

```sh
cd v1
make
./server                                 # Terminal 1 (./server 0: no delay)
./client submit ../samples/notes.txt     # Terminal 2, also in v1/
cmp ../samples/notes.txt output/job_1.txt && echo MATCH
```

Automated trace: `tests/test_v1.sh` (writes `tests/transcripts/v1_trace.txt`).

## Version 2 – two printers

```sh
cd v2
make
./server                                 # Terminal 1
./client submit ../samples/long.txt      # Terminal 2, also in v2/
./client submit ../samples/short.txt
```

Automated trace: `tests/test_v2.sh` (writes `tests/transcripts/v2_trace.txt`).

## Version 3 – cancel a waiting job

Build:

```sh
cd v3
make            # builds ./server and ./client (gcc, -pthread)
```

Run (two terminals, both in `v3/`):

```sh
# Terminal 1
./server        # 1 s per line (demo); ./server 0 for no delay
# Terminal 2
./client submit ../samples/long.txt
./client status <job-id>
./client cancel <server-pid> <job-id>
```

Stop the server with Ctrl+C. Automated trace: `tests/test_v3.sh` (writes
`tests/transcripts/v3_trace.txt`).

## Tests

```sh
tests/test_v1.sh    # about 10 s
tests/test_v2.sh    # about 35 s
tests/test_v3.sh    # about 35 s
```

Each script follows the matching trace from the assignment step by step, with the same
commands (it creates `notes.txt`, `long.txt`, ... in the version folder with the trace's
`printf` and `seq`), checks every reply and output file, and writes a transcript to
`tests/transcripts/`. The transcript shows each step's Terminal 2 commands next to the
server lines from Terminal 1, then the list of checks and the complete server log.
