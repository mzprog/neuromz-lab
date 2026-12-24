/* server.h — a NeuroMZ server, over the NeuroMZ protocol (server.c; jobs.c for its jobs, projects.c for its
 * projects). */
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
/* Ask for the projects that the user can see. */
int lab_server_check_projects(lab_server *v, lab_status *s, nmzp_error *e);
/* Ask for all about a project: *out, to free. What the server says instead, when it does not show it, is there too. */
int lab_server_details(lab_server *v, const char *name, lab_details **out, nmzp_error *e);
void lab_details_free(lab_details *d);
/* NULL when there is no memory */
lab_details *lab_details_copy(const lab_details *d);

/* what is changed about a project: each is a command of the neuromz program */
typedef enum lab_change_kind {
    LAB_CHANGE_CREATE = 0, /* project create NAME */
    LAB_CHANGE_USE,        /* project use NAME; NAME "" is `project use -`, the user's default project */
    LAB_CHANGE_DELETE,     /* project delete NAME */
    LAB_CHANGE_DELETE_ALL, /* project delete NAME --force */
    LAB_CHANGE_GRANT,      /* grant USER ROLE --project NAME */
    LAB_CHANGE_REVOKE,     /* revoke USER --project NAME */
    LAB_CHANGE_COUNT
} lab_change_kind;

typedef struct lab_change {
    lab_change_kind kind;
    char name[65], user[65], role[16];
} lab_change;

int lab_server_change(lab_server *v, const lab_change *c, nmzp_error *e);

/* ---- for the files that make requests */

typedef struct lab_request {
    nmzp_buf b;
    nmzp_mw w; /* a map, for the arguments */
} lab_request;

/* Begin a request, with the project if it is not "". */
void lab_request_begin(lab_request *r, const char *op, const char *project);
/* Send it, and free it. 0 = *out is the answer, to free; -1 = *e says why there is none. */
int lab_request_send(lab_server *v, lab_request *r, nmzp_val **out, nmzp_error *e);
/* the string at key, or ""; the number, or `none` */
void lab_get_text(const nmzp_val *map, const char *key, char *out, size_t n);
long long lab_get_int(const nmzp_val *map, const char *key, long long none);
/* What went wrong, in words: a server's message without the error's name, and without what it says in parentheses about
 * the protocol: " (PROTOCOL §1)" or " ("force": true ...)". */
void lab_error_text(const nmzp_error *e, char *out, size_t n);
/* *e: out of memory; returns -1 */
int lab_no_memory(nmzp_error *e);

#endif /* LAB_SERVER_H */
