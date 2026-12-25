/* server.h — a NeuroMZ server, over the NeuroMZ protocol (server.c; jobs.c for its jobs, projects.c for its
 * projects, models.c for its models, changes.c for what is changed there). */
#ifndef LAB_SERVER_H
#define LAB_SERVER_H

#include "change.h"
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

/* Ask for the models of a project: *out, to free, as the next two; an error of the server is in it, as above. */
int lab_server_models(lab_server *v, const char *project, lab_models **out, nmzp_error *e);
void lab_models_free(lab_models *m);
lab_models *lab_models_copy(const lab_models *m);
/* Ask for all about one of them, or about a version. `before` (or NULL) is what was known: what cannot have changed
 * is taken from it. */
int lab_server_model(lab_server *v, const lab_models *all, const char *name, const lab_model *before, lab_model **out,
                     nmzp_error *e);
void lab_model_free(lab_model *m);
lab_model *lab_model_copy(const lab_model *m);

/* Do what one of the program's commands does (change.h; not LAB_CHANGE_UNLOAD, which is no server's). */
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
/* The same for a download: the answer's first part into *head (NULL: none came), its bytes to write(user, ...). */
int lab_request_download(lab_server *v, lab_request *r, nmzp_val **head, nmzp_write_fn write, void *user,
                         nmzp_error *e);
/* The same for an upload: these bytes follow the request. What the server answers then is not told. */
int lab_request_upload(lab_server *v, lab_request *r, const void *data, size_t size, nmzp_error *e);
/* Connect, if it is not: from then on the server has said what it can do. */
int lab_server_connect(lab_server *v, nmzp_error *e);
/* The server can do this (a capability of the protocol). 0 = yes; -1 = *e says that it is too old, or not there. */
int lab_server_can(lab_server *v, const char *capability, nmzp_error *e);
/* all the models, or the datasets, of a project into *out, to free (also after a failure); the models are sorted */
int lab_server_list(lab_server *v, const char *project, int is_model, lab_stored **out, size_t *count, nmzp_error *e);
/* by name, the versions of a model right after it, and each knows what it is */
void lab_sort_models(lab_stored *all, size_t count);
/* the string at key, or ""; the number, or `none` */
void lab_get_text(const nmzp_val *map, const char *key, char *out, size_t n);
long long lab_get_int(const nmzp_val *map, const char *key, long long none);
/* What went wrong, in words: a server's message without the error's name, and without what it says in parentheses about
 * the protocol: " (PROTOCOL §1)" or " ("force": true ...)". */
void lab_error_text(const nmzp_error *e, char *out, size_t n);
/* *e: this text, or: out of memory; they return -1 */
int lab_refuse(nmzp_error *e, const char *text);
int lab_no_memory(nmzp_error *e);
/* a copy of an array; NULL when there is no memory */
void *lab_copy_of(const void *p, size_t bytes);

#endif /* LAB_SERVER_H */
