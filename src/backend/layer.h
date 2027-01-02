/* layer.h — the neuromz program's commands, run by its command layer (neuromz-client) as the program runs them: the
 * same command line, the same checks, requests and messages (layer.c). Lab gives the layer what a terminal would: the
 * password the user typed, a stop, and somewhere for the text and the progress to go. */
#ifndef LAB_LAYER_H
#define LAB_LAYER_H

#include "command.h"
#include "jsonread.h"
#include "status.h"
#include "text.h"

#include <neuromz_client.h>
#include <signal.h>
#include <stdint.h>

/* A context of the layer that only reads: the client configuration (this file; NULL: NEUROMZ_CLIENT_CONFIG or the
 * system's place), and a server when it is started on a profile; it writes nothing anywhere, asks nobody for a
 * password, and its connections go past the tests' guard. NULL: no memory. Free with lab_reader_close. */
typedef struct lab_reader lab_reader;
lab_reader *lab_reader_open(const char *config);
nmzc_ctx *lab_reader_ctx(const lab_reader *r);
void lab_reader_close(lab_reader *r);

/* who runs it: the profile and its login */
typedef struct lab_login {
    const char *profile;  /* "": the default one */
    const char *password; /* the one the user gave for this run; NULL: none (the profile says where it is) */
    const char *config;   /* the client configuration to read; NULL: the one of the neuromz program */
} lab_login;

/* what Lab hears while it runs; any may be NULL */
typedef struct lab_layer_calls {
    void *user;
    /* not 0: what can be stopped stops (a training after its batch, a generation, an upload) */
    int (*stop)(void *user);
    /* a long command's progress, as the program's line shows it, and bytes on their way */
    void (*progress)(const nmzc_progress *p, void *user);
    /* the text as it comes: stream NMZC_OUT or NMZC_ERR */
    void (*text)(void *user, int stream, const char *text, size_t n);
    /* the next line the command reads (chat, `predict --rows -`), malloc'd; NULL: the end */
    char *(*read_line)(void *user);
    /* a chat's answer begins (1), after the agent's prefix, and ends (0), or fails (-1: an error follows) */
    void (*turn)(int begins, void *user);
    /* a server's job that the command follows is in another state (waiting: why it waits, or NULL) */
    void (*job)(const char *job, const char *state, const char *waiting, void *user);
    /* set by another thread to stop it: the layer is asked to (nmzc_request_stop), also while it waits for the server,
     * which the stop callback does not break off (NULL: none) */
    const volatile sig_atomic_t *stop_flag;
    /* (round 6a) with a model saved after the command (-o): its result is the command's, not the save's */
    int keeps_work_step;
    /* the command runs as at a terminal: a chat greets, and goes on after a line that fails */
    int interactive;
    /* a new password, for the command that asks for one (`user create`, `user passwd`) */
    const char *secret;
} lab_layer_calls;

/* what came of it */
typedef struct lab_layer_ran {
    int rc;            /* the program's exit code: 0 = it worked */
    lab_text out, err; /* what it wrote: its output, and its messages ("error: ...", "note: ...") */
    json *step;        /* its result, the step object of `--json` (NULL: none came) */
    lab_text error;    /* why it failed, in words, whole: what the server wrote when it refused, else the program's
                          message (lab_text_of) */
    int reached;       /* a server answered, and refused or failed the request */
    int code;          /* then its error's code (NMZP_E_*) */
    int64_t retry_after_s; /* a login that was locked out: when to try again */
    lab_text sending;   /* the last file that it sent to the server, whole (round 5c: char[1024]) ("": none) */
    char followed[32];  /* the last job of the server that it followed ("": none) */
    int detached;       /* it was stopped while it followed that job, which goes on there: */
    lab_text where;     /* where that is, as the layer says it: "server HOST:PORT" ("": it did not say) */
} lab_layer_ran;

/* Run `neuromz [--profile P] [--project X] [-m MODEL] WORD ARGS...`: project and model may be "" (or NULL). The
 * command's words are c's, as the UI shows them. 0 = it worked; else *out says why not. */
int lab_layer_run(const lab_login *l, const char *project, const char *model, const char *word, const lab_command *c,
                  const lab_layer_calls *calls, lab_layer_ran *out);
/* the same with the words alone: argv[0] is the command */
int lab_layer_run_words(const lab_login *l, const char *project, const char *model, int argc, const char *const *argv,
                        const lab_layer_calls *calls, lab_layer_ran *out);
/* and with `-o SAVE` (NULL: none): the model is saved there after the command */
int lab_layer_run_saving(const lab_login *l, const char *project, const char *model, const char *save, int argc,
                         const char *const *argv, const lab_layer_calls *calls, lab_layer_ran *out);
void lab_layer_ran_free(lab_layer_ran *r);

/* (round 6b) `neuromz [--profile P] [--project X] [-m MODEL]` without a command: a session of the layer that stays, for
 * the calls of its own that Lab makes (nmzc_steps_*: a text built one unit at a time) and for more commands. Its login
 * is copied; calls stays valid until lab_layer_close. NULL: *error says why (the server's words as it wrote them, as
 * lab_layer_run's). */
typedef struct lab_layer_session lab_layer_session;
lab_layer_session *lab_layer_open(const lab_login *l, const char *project, const char *model,
                                  const lab_layer_calls *calls, lab_text *error);
nmzc_ctx *lab_layer_ctx(const lab_layer_session *s);
/* One more command in it (argv[0] is its name): 0 = it worked; else *error says why. */
int lab_layer_again(lab_layer_session *s, int argc, const char *const *argv, lab_text *error);
/* why its last call failed (nmzc_failure_get), in words as lab_layer_run says them, into *error */
void lab_layer_failure(lab_layer_session *s, lab_text *error);
/* its end (NULL is allowed) */
void lab_layer_close(lab_layer_session *s);

/* A file on its way, as Lab tells it: 1 = p is that (NMZC_PROGRESS_BYTES), and *s says how far it is. */
int lab_layer_sent(const nmzc_progress *p, lab_sent *s);
/* (round 6d) The work on files that were sent, or on those here, as the program's line says it: 1 = p is that
 * (NMZC_PROGRESS_LINE: its phase; NMZC_PROGRESS_TEXT: its text, the line of a server's job), and *s is
 * LAB_SENT_WORKING with it. */
int lab_layer_working(const nmzc_progress *p, lab_sent *s);

/* the text of a field of the step, or "" */
const char *lab_layer_text(const lab_layer_ran *r, const char *key);
/* the id of the step's job, or "": its "job" is the job object (`--detach`, 2.3.0) or the id (a job followed) */
const char *lab_layer_job(const lab_layer_ran *r);

#endif /* LAB_LAYER_H */
