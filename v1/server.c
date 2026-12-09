/*
 * server.c - V1 print spooler server: one process, one simulated printer.
 *
 * The loop is: receive a request, check the file, reply ACCEPTED <id> or
 * REJECTED, and print an accepted file before taking the next request.
 * Requests that arrive meanwhile wait in the message queue, which delivers
 * them in the order they were sent, so jobs print in submission order.
 *
 * Usage: ./server [seconds-per-line]     (default 1, use 0 for tests)
 * Stop with Ctrl+C.
 */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <sys/stat.h>
#include <unistd.h>

#include "common.h"

/* ---- Job record (as suggested in the assignment) ---------------------- */

typedef enum { QUEUED, PRINTING, DONE, CANCELLED } JobState;

typedef struct {
    int id;
    char path[128];
    JobState state;
} PrintJob;

static int qid;
static unsigned delay_sec = 1;
static int next_id = 1;

/* Set by the SIGINT/SIGTERM handler; nothing else happens in the handler. */
static volatile sig_atomic_t stop_requested = 0;
static void on_stop(int sig) { (void)sig; stop_requested = 1; }

static void reply(pid_t client, const char *text)
{
    Reply r;
    memset(&r, 0, sizeof r);
    r.mtype = client;
    snprintf(r.text, sizeof r.text, "%s", text);
    if (msgsnd(qid, &r, REPLY_SIZE, 0) == -1)
        perror("msgsnd reply");
}

static int is_readable_file(const char *path)
{
    struct stat st;
    if (stat(path, &st) == -1 || !S_ISREG(st.st_mode))
        return 0;
    FILE *f = fopen(path, "r");
    if (f == NULL)
        return 0;
    fclose(f);
    return 1;
}

/* Copy job->path to output/job_<id>.txt line by line. Returns 0 on success. */
static int print_file(const PrintJob *job)
{
    char out_path[64];
    snprintf(out_path, sizeof out_path, "output/job_%d.txt", job->id);

    FILE *in = fopen(job->path, "r");
    if (in == NULL) {
        printf("ERROR job %d: cannot open %s: %s\n", job->id, job->path, strerror(errno));
        return -1;
    }
    /* Create output/ if needed: it may have been removed since startup. */
    if (mkdir("output", 0755) == -1 && errno != EEXIST) {
        printf("ERROR job %d: cannot create output/: %s\n", job->id, strerror(errno));
        fclose(in);
        return -1;
    }
    FILE *out = fopen(out_path, "w");
    if (out == NULL) {
        printf("ERROR job %d: cannot create %s: %s\n", job->id, out_path, strerror(errno));
        fclose(in);
        return -1;
    }

    char *line = NULL;
    size_t size = 0;
    ssize_t len;
    int n = 0, ok = 1;

    /* getline keeps the '\n', so text and line breaks are preserved
     * exactly, including a last line without a newline. */
    while ((len = getline(&line, &size, in)) != -1) {
        if (fwrite(line, 1, (size_t)len, out) != (size_t)len) {
            ok = 0;
            break;
        }
        fflush(out);
        printf("  Copied line %d\n", ++n);
        if (delay_sec > 0)
            sleep(delay_sec);
    }
    if (ferror(in))
        ok = 0;
    free(line);
    fclose(in);
    if (fclose(out) != 0)
        ok = 0;

    if (!ok)
        printf("ERROR job %d: copy failed\n", job->id);
    return ok ? 0 : -1;
}

int main(int argc, char *argv[])
{
    if (argc > 2) {
        fprintf(stderr, "Usage: %s [seconds-per-line]\n", argv[0]);
        return 2;
    }
    if (argc == 2) {
        char *end;
        long d = strtol(argv[1], &end, 10);
        if (*argv[1] == '\0' || *end != '\0' || d < 0) {
            fprintf(stderr, "Invalid delay: %s\n", argv[1]);
            return 2;
        }
        delay_sec = (unsigned)d;
    }

    setvbuf(stdout, NULL, _IOLBF, 0);   /* keep logs in order when redirected */

    if (mkdir("output", 0755) == -1 && errno != EEXIST) {
        perror("mkdir output");
        return 1;
    }

    key_t key = ftok(KEY_PATH, KEY_PROJ);
    if (key == -1) {
        perror("ftok");
        return 1;
    }
    /* Start fresh: remove a queue left over from a crashed run. */
    int old = msgget(key, 0);
    if (old != -1)
        msgctl(old, IPC_RMID, NULL);
    qid = msgget(key, IPC_CREAT | IPC_EXCL | 0600);
    if (qid == -1) {
        perror("msgget");
        return 1;
    }

    /* No SA_RESTART: Ctrl+C must interrupt the blocking msgrcv(). */
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sigemptyset(&sa.sa_mask);
    sa.sa_handler = on_stop;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    printf("READY pid=%d\n", (int)getpid());

    Request req;
    while (!stop_requested) {
        if (msgrcv(qid, &req, REQ_SIZE, MT_REQUEST, 0) == -1) {
            if (errno == EINTR)
                continue;       /* Ctrl+C: the loop test ends the server */
            perror("msgrcv");
            break;
        }

        req.path[PATH_LEN - 1] = '\0';
        if (!is_readable_file(req.path)) {
            printf("REJECTED %s\n", req.path);
            reply(req.client_pid, "REJECTED");      /* no ID used */
            continue;
        }

        PrintJob job;
        job.id = next_id++;
        strcpy(job.path, req.path);
        job.state = QUEUED;

        char text[TEXT_LEN];
        snprintf(text, sizeof text, "ACCEPTED %d", job.id);
        reply(req.client_pid, text);    /* the receipt comes before printing */

        job.state = PRINTING;
        printf("PRINTING %d\n", job.id);
        if (print_file(&job) == 0) {
            job.state = DONE;           /* only after a successful close */
            printf("DONE %d\n", job.id);
        }
    }

    printf("Shutting down...\n");
    msgctl(qid, IPC_RMID, NULL);
    printf("Server stopped.\n");
    return 0;
}
