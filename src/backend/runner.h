/* runner.h — a run of a model, as the neuromz program's `generate`, `predict` and `test` do it (runner.c; runhere.c on
 * this computer, runthere.c by a server), and a chat (talk.c). */
#ifndef LAB_RUNNER_H
#define LAB_RUNNER_H

#include "asking.h"
#include "config.h"
#include "json.h"
#include "server.h"
#include "text.h"
#include "upload.h"

#include <signal.h>

/* It is told what the run is at now, and what the model wrote since the last time (n bytes); either may be NULL. Not
 * 0: it shall stop. */
typedef int (*lab_run_fn)(const char *phase, const char *piece, size_t n, void *user);

/* Do it. stop: is set, by any thread, when fn starts to say so; what waits for a server looks at it. 0 = ok, also when
 * it was stopped: *out has what came of it, to free; -1 = err says why not, and *part what in the request it is
 * about; *out may have what came before that, or is NULL. */
int lab_runner_run(const lab_config *c, const lab_running *r, const volatile sig_atomic_t *stop, lab_run_fn fn,
                   void *user, lab_result **out, int *part, char *err, size_t errn);

/* A chat. next waits for the user's next line, to free; NULL: it is over. tell gets what happens; not 0: it is over. */
typedef struct lab_talker {
    char *(*next)(void *user);
    int (*tell)(lab_talk what, const char *text, size_t n, void *user);
    void *user;
} lab_talker;

/* Hold it to its end. 0 = ok; -1 = it could not begin: err says why, and *part. */
int lab_talk_run(const lab_config *c, const lab_running *r, const lab_talker *with, int *part, char *err, size_t errn);

/* ---- for the files that run a model */

typedef struct lab_run {
    const lab_config *c;
    const lab_running *r;
    const lab_traits *t;
    lab_ask ask;
    lab_run_fn fn;
    void *user;
    const volatile sig_atomic_t *stop;
    int stopped;
    lab_text text, notes;
    lab_result *out;
    unsigned long long seed; /* of generate */
    char *prime;             /* the text that the model goes on with; NULL: none */
    lab_json said;           /* the result's output; */
    int is_list;             /* that is a list, which goes on */
    int results, bad_runs;   /* what --out and --run had to do, and how many of its commands failed */
    int *part;
    char *err;
    size_t errn;
} lab_run;

#if defined(__GNUC__)
__attribute__((format(printf, 3, 4)))
#endif
int lab_run_fail(lab_run *x, int part, const char *format, ...); /* it returns -1 */
/* the part of the form that an option comes from; LAB_PART_NONE: none */
int lab_run_part(const lab_run *x, const char *option);
/* Say what it is at (NULL: as before). 1 = it shall stop. */
int lab_run_tell(lab_run *x, const char *phase);
/* The model wrote this; it shows at once. 1 = it shall stop. */
int lab_run_write(lab_run *x, const char *s, size_t n);
/* What it wrote, without the text that it was given: the only one, */
void lab_run_wrote(lab_run *x, const char *text);
/* or one of several, with its own seed, or a name, which begins with `before` (NULL: with nothing else). */
void lab_run_wrote_one(lab_run *x, const char *text, unsigned long long seed);
void lab_run_wrote_name(lab_run *x, const char *before, const char *name, int is_known);
/* A result of generate is ready, the n-th: the file and the command that were asked for. text NULL: it is shown
 * already. */
int lab_run_finish(lab_run *x, int n, const char *prime, const char *text);
/* A file with these bytes, its folders made too; it is in the result then. */
int lab_run_save(lab_run *x, const char *path, const void *bytes, size_t n);
/* The library has written the last one, an image, itself: the result keeps its bytes. */
int lab_run_keep_image(lab_run *x);
/* the path that a name with {n} stands for */
void lab_run_path(const lab_run *x, const char *pattern, int n, char *out, size_t size);
void lab_run_window(lab_run *x, long long window); /* the text goes past what the model sees at once */
/* a figure of a test, or an output */
#if defined(__GNUC__)
__attribute__((format(printf, 3, 4)))
#endif
void lab_run_number(lab_run *x, const char *name, const char *format, ...);
/* the outputs of a sample as the program prints them; names NULL: they have none. is_one: as numbers, too */
void lab_run_outputs(lab_run *x, const float *y, int count, const char *const *names, int is_one,
                     const char *true_name);
void lab_run_accuracy(lab_run *x, double accuracy);
void lab_run_output_accuracy(lab_run *x, const double *accuracy, int count);
/* The table of how classes were taken for others, all 0; names NULL: they have none. 0 = ok. */
int lab_run_confusion(lab_run *x, int classes, const char *const *names);

int lab_run_here(lab_run *x);
int lab_run_there(lab_run *x);

#endif /* LAB_RUNNER_H */
