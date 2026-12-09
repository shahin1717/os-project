/*
 * server.c - V3 print spooler server.
 *
 * Threads:
 *   main            blocks SIGUSR1, waits in sigsuspend(), and handles CANCEL
 *   request thread  receives SUBMIT / STATUS (normal request type)
 *   printer A, B    take jobs from the shared FIFO and copy them
 *
 * Synchronisation (condition-variable option):
 *   one mutex protects the job table, the FIFO and every job state;
 *   printers sleep on a condition variable while the FIFO is empty.
 *
 * Usage: ./server [seconds-per-line]     (default 1, use 0 for tests)
 */
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "common.h"

/* ---- Job record (as suggested in the assignment) ---------------------- */

typedef enum { QUEUED, PRINTING, DONE, CANCELLED } JobState;

typedef struct {
    int id;
    char path[128];
    JobState state;
} PrintJob;

static const char *state_name(JobState s)
{
    switch (s) {
    case QUEUED:    return "QUEUED";
    case PRINTING:  return "PRINTING";
    case DONE:      return "DONE";
    case CANCELLED: return "CANCELLED";
    }
    return "?";
}

/* ---- Shared state, all protected by `lock` ---------------------------- */

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  work_ready = PTHREAD_COND_INITIALIZER;

static PrintJob *jobs = NULL;   /* jobs[id - 1]; kept until shutdown */
static int       njobs = 0;
static int       cap = 0;

/* FIFO of job ids that no printer has claimed yet */
typedef struct Node { int id; struct Node *next; } Node;
static Node *head = NULL, *tail = NULL;

static int stopping = 0;        /* printers exit when set */

/* ---- Set once in main, read-only afterwards --------------------------- */

static int qid;
static unsigned delay_sec = 1;

/* ---- Signal flags: the handlers only set these ------------------------ */

static volatile sig_atomic_t cancel_pending = 0;
static volatile sig_atomic_t stop_requested = 0;

static void on_sigusr1(int sig) { (void)sig; cancel_pending = 1; }
static void on_stop(int sig)    { (void)sig; stop_requested = 1; }

/* ---- Helpers ---------------------------------------------------------- */

static void reply(pid_t client, const char *text)
{
    Reply r;
    memset(&r, 0, sizeof r);
    r.mtype = client;
    snprintf(r.text, sizeof r.text, "%s", text);
    if (msgsnd(qid, &r, REPLY_SIZE, 0) == -1)
        perror("msgsnd reply");
}

/* Caller holds `lock`. Returns NULL for an unknown id. */
static PrintJob *find_job(int id)
{
    if (id < 1 || id > njobs)
        return NULL;
    return &jobs[id - 1];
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

/* Copy `path` to output/job_<id>.txt line by line. Returns 0 on success. */
static int print_file(char label, int id, const char *path)
{
    char out_path[64];
    snprintf(out_path, sizeof out_path, "output/job_%d.txt", id);

    FILE *in = fopen(path, "r");
    if (in == NULL) {
        printf("%c: ERROR job %d: cannot open %s: %s\n", label, id, path, strerror(errno));
        return -1;
    }
    /* Create output/ if needed: it may have been removed since startup. */
    if (mkdir("output", 0755) == -1 && errno != EEXIST) {
        printf("%c: ERROR job %d: cannot create output/: %s\n", label, id, strerror(errno));
        fclose(in);
        return -1;
    }
    FILE *out = fopen(out_path, "w");
    if (out == NULL) {
        printf("%c: ERROR job %d: cannot create %s: %s\n", label, id, out_path, strerror(errno));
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
        printf("%c:   Copied line %d of job %d\n", label, ++n, id);
        if (delay_sec > 0)
            sleep(delay_sec);   /* simulated work, not an idle wait */
    }
    if (ferror(in))
        ok = 0;
    free(line);
    fclose(in);
    if (fclose(out) != 0)
        ok = 0;

    if (!ok)
        printf("%c: ERROR job %d: copy failed\n", label, id);
    return ok ? 0 : -1;
}

/* ---- Printer threads -------------------------------------------------- */

static void *printer(void *arg)
{
    char label = *(char *)arg;

    for (;;) {
        pthread_mutex_lock(&lock);
        PrintJob *job = NULL;
        while (job == NULL) {
            while (head == NULL && !stopping)
                pthread_cond_wait(&work_ready, &lock);
            if (stopping)
                break;
            /* Claim the oldest waiting job. */
            Node *n = head;
            head = n->next;
            if (head == NULL)
                tail = NULL;
            PrintJob *j = find_job(n->id);
            free(n);
            if (j->state == QUEUED)
                job = j;        /* a CANCELLED entry is skipped */
        }
        if (job == NULL) {      /* stopping */
            pthread_mutex_unlock(&lock);
            break;
        }
        job->state = PRINTING;
        int id = job->id;
        char path[128];
        strcpy(path, job->path);    /* jobs[] may be reallocated later */
        pthread_mutex_unlock(&lock);
        printf("%c: PRINTING %d\n", label, id);   /* log outside the lock */

        /* File I/O and the per-line delay happen outside the lock. */
        int rc = print_file(label, id, path);

        if (rc == 0) {
            pthread_mutex_lock(&lock);
            find_job(id)->state = DONE;
            pthread_mutex_unlock(&lock);
            printf("%c: DONE %d\n", label, id);
        }
    }
    return NULL;
}

/* ---- Request thread: SUBMIT and STATUS -------------------------------- */

static void handle_submit(const Request *req)
{
    char path[PATH_LEN];
    memcpy(path, req->path, PATH_LEN);
    path[PATH_LEN - 1] = '\0';

    if (!is_readable_file(path)) {
        printf("REJECTED %s\n", path);
        reply(req->client_pid, "REJECTED");
        return;
    }

    Node *n = malloc(sizeof *n);
    if (n == NULL) {
        reply(req->client_pid, "REJECTED");
        return;
    }

    pthread_mutex_lock(&lock);
    if (njobs == cap) {
        int new_cap = cap ? cap * 2 : 16;
        PrintJob *p = realloc(jobs, (size_t)new_cap * sizeof *p);
        if (p == NULL) {
            pthread_mutex_unlock(&lock);
            free(n);
            reply(req->client_pid, "REJECTED");
            return;
        }
        jobs = p;
        cap = new_cap;
    }
    PrintJob *job = &jobs[njobs];
    job->id = ++njobs;
    strcpy(job->path, path);
    job->state = QUEUED;

    n->id = job->id;
    n->next = NULL;
    if (tail)
        tail->next = n;
    else
        head = n;
    tail = n;
    int id = job->id;
    pthread_cond_signal(&work_ready);   /* wake one sleeping printer */
    pthread_mutex_unlock(&lock);
    printf("QUEUED %d (%s)\n", id, path);

    char text[TEXT_LEN];
    snprintf(text, sizeof text, "ACCEPTED %d", id);
    reply(req->client_pid, text);
}

static void handle_status(const Request *req)
{
    char text[TEXT_LEN];
    pthread_mutex_lock(&lock);
    PrintJob *job = find_job(req->job_id);
    snprintf(text, sizeof text, "%s", job ? state_name(job->state) : "NOT_FOUND");
    pthread_mutex_unlock(&lock);
    reply(req->client_pid, text);
}

static void *request_thread(void *arg)
{
    (void)arg;
    Request req;
    for (;;) {
        if (msgrcv(qid, &req, REQ_SIZE, MT_REQUEST, 0) == -1) {
            if (errno == EINTR)
                continue;
            break;              /* EIDRM: queue removed at shutdown */
        }
        if (req.op == OP_SUBMIT)
            handle_submit(&req);
        else if (req.op == OP_STATUS)
            handle_status(&req);
    }
    return NULL;
}

/* ---- main: CANCEL handling -------------------------------------------- */

/* Read every pending CANCEL message. Several clients may have signalled
 * while only one SIGUSR1 was delivered, so drain until ENOMSG. */
static void handle_cancels(void)
{
    Request req;
    for (;;) {
        if (msgrcv(qid, &req, REQ_SIZE, MT_CANCEL, IPC_NOWAIT) == -1) {
            if (errno != ENOMSG)
                perror("msgrcv cancel");
            return;             /* empty queue: nothing more to do */
        }

        const char *answer;
        pthread_mutex_lock(&lock);
        PrintJob *job = find_job(req.job_id);
        if (job == NULL) {
            answer = "NOT_FOUND";
        } else if (job->state == QUEUED) {
            job->state = CANCELLED; /* printers skip it in the FIFO */
            answer = "CANCELLED";
        } else if (job->state == CANCELLED) {
            answer = "ALREADY_CANCELLED";
        } else {
            answer = "TOO_LATE";    /* PRINTING or DONE */
        }
        pthread_mutex_unlock(&lock);
        printf("CANCEL %d -> %s\n", req.job_id, answer);

        reply(req.client_pid, answer);
    }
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

    /* Block SIGUSR1 (and the shutdown signals) before creating threads,
     * so every thread inherits the block and only main handles them. */
    sigset_t block, oldmask;
    sigemptyset(&block);
    sigaddset(&block, SIGUSR1);
    sigaddset(&block, SIGINT);
    sigaddset(&block, SIGTERM);
    if (sigprocmask(SIG_BLOCK, &block, &oldmask) == -1) {
        perror("sigprocmask");
        return 1;
    }

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sigemptyset(&sa.sa_mask);
    sa.sa_handler = on_sigusr1;
    sigaction(SIGUSR1, &sa, NULL);
    sa.sa_handler = on_stop;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    pthread_t printers[2], requests;
    static char labels[2] = { 'A', 'B' };
    for (int i = 0; i < 2; i++) {
        if (pthread_create(&printers[i], NULL, printer, &labels[i]) != 0) {
            fprintf(stderr, "pthread_create failed\n");
            return 1;
        }
    }
    if (pthread_create(&requests, NULL, request_thread, NULL) != 0) {
        fprintf(stderr, "pthread_create failed\n");
        return 1;
    }

    printf("READY pid=%d\n", (int)getpid());

    /* Wait with the old mask minus SIGUSR1 (and minus the stop signals).
     * Outside sigsuspend the signals stay blocked, so testing the flags
     * cannot race with the handler. */
    sigset_t waitmask = oldmask;
    sigdelset(&waitmask, SIGUSR1);
    sigdelset(&waitmask, SIGINT);
    sigdelset(&waitmask, SIGTERM);

    while (!stop_requested) {
        while (!cancel_pending && !stop_requested)
            sigsuspend(&waitmask);
        if (cancel_pending) {
            cancel_pending = 0;
            printf("SIGUSR1: reading pending CANCEL requests\n");
            handle_cancels();
        }
    }

    /* Shutdown: removing the queue ends the request thread's msgrcv. */
    printf("Shutting down (printers finish their current job)...\n");
    msgctl(qid, IPC_RMID, NULL);
    pthread_join(requests, NULL);

    pthread_mutex_lock(&lock);
    stopping = 1;
    pthread_cond_broadcast(&work_ready);
    pthread_mutex_unlock(&lock);
    for (int i = 0; i < 2; i++)
        pthread_join(printers[i], NULL);

    while (head) {
        Node *n = head;
        head = n->next;
        free(n);
    }
    free(jobs);
    printf("Server stopped.\n");
    return 0;
}
