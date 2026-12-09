/*
 * common.h - shared definitions for the V2 print spooler (client + server).
 *
 * One System V message queue carries both directions:
 *   - client -> server requests use mtype MT_REQUEST;
 *   - server -> client replies use mtype = the client's PID, so each
 *     client only receives the reply addressed to it.
 */
#ifndef COMMON_H
#define COMMON_H

#include <sys/types.h>

#define KEY_PATH    "."     /* server and client run in the same directory */
#define KEY_PROJ    '2'     /* version 2 */

#define MT_REQUEST  1L      /* every client request */

#define PATH_LEN    128
#define TEXT_LEN    64

typedef struct {
    long  mtype;                /* MT_REQUEST */
    pid_t client_pid;           /* where to send the reply */
    char  path[PATH_LEN];       /* file to print */
} Request;

typedef struct {
    long mtype;                 /* client PID */
    char text[TEXT_LEN];        /* "ACCEPTED <id>" or "REJECTED" */
} Reply;

#define REQ_SIZE   (sizeof(Request) - sizeof(long))
#define REPLY_SIZE (sizeof(Reply) - sizeof(long))

#endif
