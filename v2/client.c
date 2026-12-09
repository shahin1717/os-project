/*
 * client.c - print spooler client for V1 and V2 (the same file in both).
 *
 *   ./client submit <path>
 *
 * Sends the path and this client's PID to the server, then waits for the
 * reply whose mtype is this PID: "ACCEPTED <id>" or "REJECTED".
 * The client may exit as soon as it has the receipt; printing goes on.
 * The queue key comes from common.h, which differs per version.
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

#define REPLY_TIMEOUT 60    /* seconds; a V1 receipt can wait behind a print job */

/* SIGALRM only has to interrupt msgrcv(); no SA_RESTART on purpose. */
static void on_alarm(int sig) { (void)sig; }

int main(int argc, char *argv[])
{
    if (argc != 3 || strcmp(argv[1], "submit") != 0) {
        fprintf(stderr, "Usage: %s submit <path>\n", argv[0]);
        return 2;
    }
    if (strlen(argv[2]) >= PATH_LEN) {
        fprintf(stderr, "Path too long (max %d characters)\n", PATH_LEN - 1);
        return 2;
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

    Request req;
    memset(&req, 0, sizeof req);
    req.mtype = MT_REQUEST;
    req.client_pid = getpid();
    strcpy(req.path, argv[2]);

    if (msgsnd(qid, &req, REQ_SIZE, 0) == -1) {
        perror("msgsnd");
        return 1;
    }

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
