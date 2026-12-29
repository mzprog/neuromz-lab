/* runner.h — a run of a model: the neuromz program's `generate`, `predict`, `test` and the commands that look inside a
 * model, run by its command layer, here or by a server (runner.c); and a chat (talk.c). */
#ifndef LAB_RUNNER_H
#define LAB_RUNNER_H

#include "config.h"
#include "running.h"

#include <signal.h>

/* It is told what the run is at now, and what the model wrote since the last time (n bytes); either may be NULL. Not
 * 0: it shall stop. */
typedef int (*lab_run_fn)(const char *phase, const char *piece, size_t n, void *user);

/* Do it. stop: is set, by any thread, when fn starts to say so; what waits for a server looks at it. 0 = ok, also when
 * it was stopped: *out has what came of it, to free; -1 = *err says why not (whole, to free), and *part what in the request it is
 * about; *out may have what came before that, or is NULL. */
int lab_runner_run(const lab_config *c, const lab_running *r, const volatile sig_atomic_t *stop, lab_run_fn fn,
                   void *user, lab_result **out, int *part, char **err);

/* A chat. next waits for the user's next line, to free; NULL: it is over. tell gets what happens; not 0: it is over. */
typedef struct lab_talker {
    char *(*next)(void *user);
    int (*tell)(lab_talk what, const char *text, size_t n, void *user);
    void *user;
} lab_talker;

/* Hold it to its end. 0 = ok; -1 = it could not begin: *err says why (whole, to free), and *part. */
int lab_talk_run(const lab_config *c, const lab_running *r, const lab_talker *with, int *part, char **err);

/* ---- for runner.c and talk.c */

/* the words of the run's command, after the program's options: to free (not the words) */
const char **lab_run_words(const lab_running *r, int *count);
/* the model as the command names it: its file here, its name on a server */
void lab_run_model(const lab_running *r, char *out, size_t n);
/* the part of the form that an option comes from; LAB_PART_NONE: none */
int lab_run_option_part(const lab_running *r, const char *option);

#endif /* LAB_RUNNER_H */
