/* server.h — a NeuroMZ server, over the NeuroMZ protocol (server.c; jobs.c for its jobs, job.c for one of them, plan.c
 * for a model's plan, projects.c for its projects, site.c for the server itself and its users, models.c for its
 * models, changes.c for what is changed there). */
#ifndef LAB_SERVER_H
#define LAB_SERVER_H

#include "change.h"
#include "config.h"
#include "status.h"
#include "text.h"

#include <nmzp.h>

/* the stages of a plan that are done: the time that they took, and how many they are */
typedef struct lab_pace {
    double s;
    int stages;
} lab_pace;

typedef struct lab_reader lab_reader;
typedef struct lab_server {
    lab_reader *reader; /* the command layer's context on the profile: its connection is this one */
    int keep_structure; /* a model's structure that is read stays with it (lab_model's) */
    char *project;     /* the profile's, whole, never NULL while it is open ("": the user's default; round 5c:
                        * project[LAB_NAME_SIZE], cut there: a longer name asked in another project) */
    int answered;      /* the last request that failed: the server was there, and said no or was refused itself */
    int needs_login;   /* ... and no login was sent: the server takes none that the profile has */
    lab_live live;     /* the user's job that ran at the last look (id "": none), */
    lab_pace pace;     /* and its plan's stages before it */
    lab_pruned pruned; /* what the last LAB_CHANGE_PRUNE did, */
    char made[32];     /* which batch the last LAB_CHANGE_CREATE_BATCH made, */
    char secret[512];  /* the token of the last LAB_CHANGE_CREATE_TOKEN, */
    lab_released released; /* and what the last LAB_CHANGE_RELEASE did */
} lab_server;

/* The user has another password now: sign in with this one when the connection is made anew. */
void lab_server_renew(lab_server *v, const char *user, const char *password);
/* Prepare the connection that the configuration describes, its password in it; nothing is sent yet. The command layer
 * makes it as the neuromz program would: the profile of the file (or, for a profile that is not saved, its values as
 * the command line's --host, --token, --user and --project). 0 = ok; -1 = no memory. */
int lab_server_init(lab_server *v, const lab_config *c);
/* the same, with the values of c whether the file has them or not */
int lab_server_init_unsaved(lab_server *v, const lab_config *c);
/* There is a connection now. */
int lab_server_is_connected(const lab_server *v);
/* The server has this capability (it is connected to for it). */
int lab_server_has(lab_server *v, const char *capability);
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
/* What the list tells of one of them at once, before all about it is read (round 5e): is_partial; NULL when the list
 * does not have it, or there is no memory. */
lab_model *lab_server_model_quick(const lab_models *all, const char *name);
/* Ask for all about one of them, or about a version. `before` (or NULL) is what was known: what cannot have changed
 * is taken from it. */
int lab_server_model(lab_server *v, const lab_models *all, const char *name, const lab_model *before, lab_model **out,
                     nmzp_error *e);
/* All about a model that is a file of this computer; what is wrong with it is in its error. NULL: no memory. */
lab_model *lab_model_of_file(const char *path, const char *name);

/* Ask for the jobs and the batches of a project, or (is_everywhere) the jobs of all that the user sees: *out, to free,
 * as the next ones; an error of the server is in it, as above. */
int lab_server_jobs(lab_server *v, const char *project, int is_everywhere, lab_jobs **out, nmzp_error *e);
void lab_jobs_free(lab_jobs *j);
lab_jobs *lab_jobs_copy(const lab_jobs *j);
/* Ask for all about one job, of any project. `before` (or NULL) is what was known of it. */
int lab_server_job(lab_server *v, const char *id, const lab_job_details *before, lab_job_details **out, nmzp_error *e);
void lab_job_details_free(lab_job_details *d);
lab_job_details *lab_job_details_copy(const lab_job_details *d);
/* The jobs of a model's plan, as the neuromz program's `jobs wait MODEL` takes them (the layer's nmzc_plan), in a
 * project ("": the profile's): *jobs, an array of them, to free; its batch into batch. */
int lab_server_plan_jobs(lab_server *v, const char *project, const char *model, const char *batch_in, char *batch,
                         size_t n, nmzp_val **jobs, nmzp_error *e);
/* Ask for the plan of a model. `before` (or NULL) is what was known of it: it stays about the same jobs. */
int lab_server_plan(lab_server *v, const lab_jobs_wanted *w, const lab_plan *before, lab_plan **out, nmzp_error *e);
void lab_plan_free(lab_plan *p);
lab_plan *lab_plan_copy(const lab_plan *p);
/* For a status that follows one with the plan: only what changed since (lab_plan's is_change), and from now on all is
 * as it was in that one (settle: the whole plan went with it). NULL: no memory. */
lab_plan *lab_plan_change(lab_plan *p);
void lab_plan_settle(lab_plan *p);
/* The change into the plan it follows (which takes it over, and frees it); -1: it is not of that plan. */
int lab_plan_apply(lab_plan *base, lab_plan *change);
/* Two changes, one after the other, as the newer one (the older stays the caller's); -1: no memory. */
int lab_plan_join(lab_plan *older, lab_plan *newer);
/* Bring what the status has of these three up to date: the job, else the plan, else the list. It asks only about the
 * jobs that work, and about all when others work than before. */
int lab_server_follow_jobs(lab_server *v, lab_status *s, nmzp_error *e);
/* That can change by itself: a job in it has not ended. */
int lab_jobs_are_busy(const lab_status *s);

/* Ask for all about the server itself, with what this user of it stores and may ("": oneself): *out, to free, as the
 * others; the status has the login already. */
int lab_server_site(lab_server *v, const lab_status *s, const char *user, lab_site **out, nmzp_error *e);
/* The same for this computer, whose devices the status has: `show device --full`, and what `version --full` says. NULL:
 * out of memory. */
lab_site *lab_site_here(const lab_config *c, const lab_status *s);
void lab_site_free(lab_site *x);
lab_site *lab_site_copy(const lab_site *x);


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
/* Connect, if it is not: from then on the server has said what it can do. */
int lab_server_connect(lab_server *v, nmzp_error *e);
/* The server can do this (a capability of the protocol). 0 = yes; -1 = *e says that it is too old, or not there. */
int lab_server_can(lab_server *v, const char *capability, nmzp_error *e);
/* the user's role in this project */
int lab_server_role(lab_server *v, const char *project, char *role, size_t n, nmzp_error *e);
/* Something has failed: 0 = the server is there, and *error says what is wrong, whole (what it had is freed); -1 = the
 * connection failed, or there is no memory to say it. */
int lab_note_refusal(const lab_server *v, const nmzp_error *e, char **error);
/* all the jobs of a project (NULL: of all projects) into *out, the newest first, to free (also after a failure) */
int lab_server_list_jobs(lab_server *v, const char *project, lab_job **out, size_t *count, nmzp_error *e);
/* the job object of one, to free; with_history: with its epochs, if the server can tell them */
int lab_server_ask_job(lab_server *v, const char *id, int with_history, nmzp_val **out, nmzp_error *e);
void lab_read_job(const nmzp_val *item, lab_job *j);
/* the settings of a level, all of them, into *out (what it had is freed; to free); -1 = no memory */
int lab_read_settings(const nmzp_val *all, lab_setting **out, size_t *count);
/* (round 6a: project-info) what a project object tells of its storage, its description (held in *description) and its
 * last use */
void lab_read_project_info(const nmzp_val *project, lab_usage *detail, const char **description, long long *last_used);
/* How far a job is that works. *live has what was known at the last look, or nothing: it does not go back. With `pace`
 * (or NULL) the time that is left for its plan is told, too. */
void lab_read_live(const nmzp_val *job, const lab_pace *pace, lab_live *live);
/* Ask again about a job, if it has not ended. */
int lab_server_follow_job(lab_server *v, lab_job_details **job, nmzp_error *e);
/* Ask about the job of the plan that works, or waits next; and about all when that has ended. */
int lab_server_follow_plan(lab_server *v, lab_plan **plan, nmzp_error *e);
/* all the models, or the datasets, of a project into *out, to free (also after a failure); the models are sorted */
int lab_server_list(lab_server *v, const char *project, int is_model, lab_stored **out, size_t *count, nmzp_error *e);
/* by name, the versions of a model right after it, and each knows what it is */
void lab_sort_models(lab_stored *all, size_t count);
/* the string at key, or ""; the number, or `none` */
void lab_get_text(const nmzp_val *map, const char *key, char *out, size_t n);
/* the same whole, into *out (what it had is freed; NULL: there is none, or it is ""); -1 = no memory for it */
int lab_take_text(const nmzp_val *map, const char *key, char **out);
long long lab_get_int(const nmzp_val *map, const char *key, long long none);
/* the number at key; NAN: there is none */
double lab_get_number(const nmzp_val *map, const char *key);
/* *e: this text, or: out of memory; they return -1 */
int lab_refuse(nmzp_error *e, const char *text);
int lab_no_memory(nmzp_error *e);
/* What went wrong, whole, into *out (what it had is freed); -1 = no memory for it. */
int lab_error_copy(const nmzp_error *e, char **out);

/* facts, and the like: their texts are their own */
/* one more at the end of *all; -1 = no memory (then it is not there) */
#if defined(__GNUC__)
__attribute__((format(printf, 4, 5)))
#endif
int lab_fact_add(lab_fact **all, size_t *count, const char *name, const char *format, ...);
int lab_fact_vadd(lab_fact **all, size_t *count, const char *name, const char *format, va_list args);
lab_fact *lab_facts_copy(const lab_fact *all, size_t count); /* NULL: no memory */
void lab_facts_free(lab_fact *all, size_t count);
lab_device *lab_devices_copy(const lab_device *all, size_t count);
void lab_devices_free(lab_device *all, size_t count);
lab_layer *lab_layers_copy(const lab_layer *all, size_t count);
void lab_layers_free(lab_layer *all, size_t count);
lab_rank *lab_ranks_copy(const lab_rank *all, size_t count);
void lab_ranks_free(lab_rank *all, size_t count);

#endif /* LAB_SERVER_H */
