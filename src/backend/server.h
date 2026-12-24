/* server.h — a NeuroMZ server, over the NeuroMZ protocol (server.c, and jobs.c for its jobs). */
#ifndef LAB_SERVER_H
#define LAB_SERVER_H

#include "config.h"
#include "status.h"

#include <nmzp.h>

typedef struct lab_server {
    nmzp_client client;
    char project[65]; /* the profile's ("": the user's default) */
    int answered;     /* the last request that failed: the server was there, and said no or was refused itself */
    int needs_login;  /* ... and no login was sent: the server takes none that the profile has */
    lab_job job;      /* the job that ran at the last look (id "": none) */
    double stage_s;   /* its plan's stages before it: the time of those that succeeded, */
    int stages_done;  /* and how many */
} lab_server;

/* Prepare the connection that the configuration describes, its password in it; nothing is sent yet. */
void lab_server_init(lab_server *v, const lab_config *c);
void lab_server_close(lab_server *v);

/* These connect if need be. 0 = ok; -1 = *e says why not. */

/* Ask the server only what it is and who the user is. */
int lab_server_hello(lab_server *v, lab_status *s, nmzp_error *e);
/* Ask the server for everything that is in the status. */
int lab_server_check(lab_server *v, lab_status *s, nmzp_error *e);
/* Ask only for the user's jobs that run (the status has the user already). */
int lab_server_check_jobs(lab_server *v, lab_status *s, nmzp_error *e);
int lab_server_create_project(lab_server *v, const char *name, nmzp_error *e);

/* ---- for the files that make requests */

typedef struct lab_request {
    nmzp_buf b;
    nmzp_mw w; /* a map, for the arguments */
} lab_request;

/* Begin a request, with the project if it is not "". */
void lab_request_begin(lab_request *r, const char *op, const char *project);
/* Send it, and free it. 0 = *out is the answer, to free; -1 = *e says why there is none. */
int lab_request_send(lab_server *v, lab_request *r, nmzp_val **out, nmzp_error *e);
/* the string at key, or "" */
void lab_get_text(const nmzp_val *map, const char *key, char *out, size_t n);

#endif /* LAB_SERVER_H */
