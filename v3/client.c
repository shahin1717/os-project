/*
 * client.c - V3 print spooler client.
 *
 *   ./client submit <path>
 *   ./client status <job-id>
 *   ./client cancel <server-pid> <job-id>
 *
 * SUBMIT and STATUS go to the server with the normal request type.
 * CANCEL is sent with the dedicated CANCEL type, then the client calls
 * kill(server_pid, SIGUSR1) to tell the server to look at the queue.
 * In every case the client then waits for the reply whose mtype is its PID.
 */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <unistd.h>

#include "common.h"

#define REPLY_TIMEOUT 10    /* seconds to wait before giving up */

static void usage(const char *prog)
{
    fprintf(stderr,
            "Usage:\n"
            "  %s submit <path>\n"
            "  %s status <job-id>\n"
            "  %s cancel <server-pid> <job-id>\n",
            prog, prog, prog);
    exit(2);
}

/* Parse a strictly positive integer; exit with a message otherwise. */
static long parse_positive(const char *s, const char *what)
{
    char *end;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (errno != 0 || *s == '\0' || *end != '\0' || v <= 0) {
        fprintf(stderr, "Invalid %s: %s\n", what, s);
        exit(2);
    }
    return v;
}

/* SIGALRM only has to interrupt msgrcv(); no SA_RESTART on purpose. */
static void on_alarm(int sig) { (void)sig; }

int main(int argc, char *argv[])
{
    if (argc < 2)
        usage(argv[0]);

    Request req;
    memset(&req, 0, sizeof req);
    req.client_pid = getpid();
    pid_t server_pid = 0;

    if (strcmp(argv[1], "submit") == 0 && argc == 3) {
        if (strlen(argv[2]) >= PATH_LEN) {
            fprintf(stderr, "Path too long (max %d characters)\n", PATH_LEN - 1);
            return 2;
        }
        req.mtype = MT_REQUEST;
        req.op = OP_SUBMIT;
        strcpy(req.path, argv[2]);
    } else if (strcmp(argv[1], "status") == 0 && argc == 3) {
        req.mtype = MT_REQUEST;
        req.op = OP_STATUS;
        req.job_id = (int)parse_positive(argv[2], "job id");
    } else if (strcmp(argv[1], "cancel") == 0 && argc == 4) {
        req.mtype = MT_CANCEL;
        req.op = OP_CANCEL;
        server_pid = (pid_t)parse_positive(argv[2], "server pid");
        req.job_id = (int)parse_positive(argv[3], "job id");
    } else {
        usage(argv[0]);
    }

    key_t key = ftok(KEY_PATH, KEY_PROJ);
    if (key == -1) {
        perror("ftok");
        return 1;
    }
    int qid = msgget(key, 0);
    if (qid == -1) {
        fprintf(stderr, "Server is not running (no message queue here)\n");
        return 1;
    }

    /* 1. Store the request in the message queue. */
    if (msgsnd(qid, &req, REQ_SIZE, 0) == -1) {
        perror("msgsnd");
        return 1;
    }

    /* 2. CANCEL only: send the notification. */
    if (req.op == OP_CANCEL && kill(server_pid, SIGUSR1) == -1) {
        perror("kill");
        return 1;
    }

    /* 3. Wait for the reply addressed to this client. */
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_alarm;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGALRM, &sa, NULL);
    alarm(REPLY_TIMEOUT);

    Reply rep;
    if (msgrcv(qid, &rep, REPLY_SIZE, (long)getpid(), 0) == -1) {
        if (errno == EINTR)
            fprintf(stderr, "No reply from the server after %d seconds\n",
                    REPLY_TIMEOUT);
        else
            perror("msgrcv");
        return 1;
    }
    alarm(0);

    rep.text[TEXT_LEN - 1] = '\0';
    printf("%s\n", rep.text);
    return 0;
}
