# Campus Print Spooler

UFAZ L3 – Operating Systems Architecture, 2026–2027.

A print spooler in C on Linux, built in three separately runnable versions:

- **V1** – client and one simulated printer over a System V message queue
- **V2** – two printer threads (POSIX threads) sharing a FIFO of waiting jobs
- **V3** – cancel a waiting job with `SIGUSR1` + the message queue

## Group
- Shahin Alakparov
- Fidan Alizada

## Sample inputs

`samples/` holds the input files used in the traces, created exactly as in the assignment:

```sh
printf 'Line 1\nLine 2\nLine 3\n' > samples/notes.txt
seq 1 30 > samples/long.txt
printf 'Note\n' > samples/short.txt
printf 'Draft\n' > samples/draft.txt
```

Build and run instructions will be added with each version.
