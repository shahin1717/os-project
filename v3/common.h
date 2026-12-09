/*
 * common.h - shared definitions for the V3 print spooler (client + server).
 *
 * One System V message queue carries everything:
 *   - client -> server requests use mtype MT_REQUEST (SUBMIT, STATUS)
 *     or mtype MT_CANCEL (CANCEL, read by main after SIGUSR1);
 *   - server -> client replies use mtype = the client's PID, so each
 *     client only receives the reply addressed to it.
 */
#ifndef COMMON_H
#define COMMON_H

#include <sys/types.h>

#define KEY_PATH    "."     /* server and client run in the same directory */
#define KEY_PROJ    '3'     /* version 3 */

#define MT_REQUEST  1L      /* normal request type: SUBMIT and STATUS */
#define MT_CANCEL   2L      /* dedicated CANCEL type */

#define PATH_LEN    128
#define TEXT_LEN    64

typedef enum { OP_SUBMIT, OP_STATUS, OP_CANCEL } Op;

typedef struct {
    long  mtype;                /* MT_REQUEST or MT_CANCEL */
    Op    op;
    pid_t client_pid;           /* where to send the reply */
    int   job_id;               /* STATUS / CANCEL */
    char  path[PATH_LEN];       /* SUBMIT */
} Request;

typedef struct {
    long mtype;                 /* client PID */
    char text[TEXT_LEN];        /* e.g. "ACCEPTED 3", "TOO_LATE" */
} Reply;

#define REQ_SIZE   (sizeof(Request) - sizeof(long))
#define REPLY_SIZE (sizeof(Reply) - sizeof(long))

#endif
