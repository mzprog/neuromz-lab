/* trainer.c — a training on this computer: the neuromz program's `-m FILE -o FILE train ...`, run by its command
 * layer, which reads the data, trains, writes the checkpoints and saves the model as the program does; Lab shows its
 * figures as they come and what it says. */
#include "trainer.h"

#include "backend.h"
#include "config.h"
#include "layer.h"
#include "library.h"
#include "platform.h"
#include "server.h"
#include "text.h"

#include <SDL3/SDL.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TELL_MS 100 /* how often the figures are told at most, between changes worth showing at once */

typedef struct trainer {
    lab_trainer_fn fn;
    void *user;
    lab_local_run *run;
    lab_text log;            /* run->log is its text */
    size_t most;             /* how much of it is kept: client.conf's local_log_bytes */
    unsigned long long told; /* when */
    int stopped;
} trainer;

static int is_file(const char *path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE;
}

char *lab_trainer_find(const char *folder, const char *model) {
    char *exact = NULL, *out = NULL;
    if (lab_say(&exact, "%s/%s", folder, model) || lab_say(&out, "%s/%s.nmz", folder, model)) {
        free(exact);
        return NULL;
    }
    if (!is_file(out)) { /* (and when neither is there: the one named, which the program names then, round 5d) */
        free(out);
        return exact;
    }
    free(exact);
    return out;
}

/* ----------------------------------------------------------- how far it is */

static void tell(trainer *x, int now) {
    unsigned long long clock = SDL_GetTicks();
    if (x->stopped || (!now && clock < x->told + TELL_MS)) return;
    x->told = clock;
    x->stopped = x->fn(x->run, x->user) != 0;
}

/* Add a line to what happened, whole; the oldest lines go when it is past x->most (but the newest stays). */
static void note(trainer *x, const char *line, size_t n) {
    lab_text *log = &x->log;
    if (log->n) lab_text_add(log, "\n", 1);
    lab_text_add(log, line, n);
    while (log->n > x->most && !log->is_broken) {
        size_t first = strcspn(log->s, "\n");
        if (first == log->n) break; /* (the newest line alone) */
        first++;
        memmove(log->s, log->s + first, log->n - first + 1);
        log->n -= first;
    }
    x->run->log = log->is_broken ? NULL : log->s;
}

static void on_progress(const nmzc_progress *p, void *user) {
    trainer *x = user;
    lab_live *l = &x->run->live;
    long long stage = 0, stages = 0;
    if (p->what == NMZC_PROGRESS_TEXT) {
        lab_held_set(&l->phase, lab_or_none(p->text)); /* (the layer's line, whole) */
        tell(x, 1);
        return;
    }
    if (p->what != NMZC_PROGRESS_LINE) return;
    if (p->lead && sscanf(p->lead, "stage %lld/%lld", &stage, &stages) == 2) l->stage = stage, l->stages = stages;
    l->epoch = p->epoch;
    l->epochs = p->max_epochs;
    l->done = p->fraction;
    lab_held_set(&l->phase, p->phase ? p->phase : "");
    l->is_validating = p->phase && !strncmp(p->phase, "validating", 10); /* (round 6a) */
    l->loss = p->loss;
    l->val = p->val;
    l->left_s = p->left;
    l->plan_left_s = p->left >= 0 && p->after >= 0 ? p->left + p->after : -1;
    tell(x, p->now);
}

/* what it says, as it says it: each line of it into the log; how it ended is taken from there at its end */
static void on_text(void *user, int stream, const char *text, size_t n) {
    trainer *x = user;
    (void)stream;
    while (n) {
        size_t line = 0;
        while (line < n && text[line] != '\n') line++;
        if (line) note(x, text, line);
        line += line < n;
        text += line;
        n -= line;
    }
}

/* polled between two batches: others may use the library then */
static int on_stop(void *user) {
    trainer *x = user;
    lab_library_yield();
    tell(x, 0);
    return x->stopped;
}

/* ------------------------------------------------------------ how it ended */

static int is_end(const char *line) {
    static const char *const ends[] = {"Trained ", "Converged ", "Early stop", "Stopped "};
    size_t i;
    for (i = 0; i < sizeof ends / sizeof ends[0]; i++)
        if (!strncmp(line, ends[i], strlen(ends[i]))) return 1;
    return 0;
}

/* The sentence that the program ends with, and what follows it, is how it ended, whole; the lines of its output before
 * it stay in the log, as they came. */
static void take_outcome(trainer *x, const lab_text *out) {
    lab_local_run *run = x->run;
    const char *all = lab_text_of(out), *line, *end = NULL, *found;
    char *first = NULL;
    size_t at;
    for (line = all; *line; line += strcspn(line, "\n"), line += *line == '\n')
        if (is_end(line)) end = line;
    if (!end || !lab_copy_text(&run->outcome, end)) return;
    at = strlen(run->outcome);
    while (at && run->outcome[at - 1] == '\n') run->outcome[--at] = '\0';
    for (at = 0; run->outcome[at]; at++)
        if (run->outcome[at] == '\n') run->outcome[at] = ' ';
    /* (the log has it, too: it goes from there) */
    if (!run->log || lab_say(&first, "%.*s", (int)strcspn(end, "\n"), end) < 0) return;
    for (line = NULL, found = run->log; (found = strstr(found, first)) != NULL; found++) line = found;
    free(first);
    if (line) {
        size_t keep = (size_t)(line - run->log);
        while (keep && run->log[keep - 1] == '\n') keep--;
        run->log[keep] = '\0';
        x->log.n = keep;
    }
}

void lab_local_run_free(lab_local_run *run) {
    free(run->log);
    free(run->outcome);
    run->log = run->outcome = NULL;
    lab_live_let_go(&run->live);
}

int lab_local_run_copy(lab_local_run *out, const lab_local_run *in) {
    lab_local_run copy = *in;
    copy.log = copy.outcome = NULL;
    lab_live_hold(&copy.live);
    if (!lab_copy_text(&copy.log, in->log) || !lab_copy_text(&copy.outcome, in->outcome)) {
        lab_local_run_free(&copy);
        return -1;
    }
    lab_local_run_free(out);
    *out = copy;
    return 0;
}

/* ----------------------------------------------------------------- the run */

/* The command's words, -o given the file it is saved to: the one it names, read in the model's folder, or else the
 * model's own. */
static const char **words_of(const lab_training *t, const char *output, int *count) {
    const char **all = calloc(t->command.count + 4, sizeof *all);
    size_t i;
    int n = 0, has_output = 0;
    if (!all) return NULL;
    all[n++] = "train";
    for (i = 0; i < t->command.count; i++) {
        all[n++] = t->command.args[i];
        if (!strcmp(t->command.args[i], "-o") && i + 1 < t->command.count) {
            all[n++] = output;
            i++;
            has_output = 1;
        }
    }
    if (!has_output) all[n++] = "-o", all[n++] = output;
    *count = n;
    return all;
}

int lab_trainer_run(const lab_config *c, const lab_training *t, lab_trainer_fn fn, void *user, lab_local_run *result,
                    int *part, char **err) {
    lab_login l = {c->profile, c->password, NULL};
    trainer x = {0};
    lab_layer_calls calls = {0};
    lab_layer_ran ran;
    char *path, *output;
    const char **words;
    size_t at = lab_command_find(&t->command, "-o");
    int count = 0, failed;
    lab_live_let_go(&result->live);
    memset(result, 0, sizeof *result);
    result->live.loss = result->live.val = result->live.last_val = NAN;
    result->live.left_s = result->live.plan_left_s = -1;
    snprintf(result->live.model, sizeof result->live.model, "%s", lab_or_none(t->model)); /* (shown while it trains: the file is there then, so its name has 255 bytes at most) */
    *part = LAB_PART_NONE;
    path = lab_trainer_find(lab_or_none(t->folder), lab_or_none(t->model));
    output = path ? lab_platform_resolve(at + 1 < t->command.count ? t->command.args[at + 1] : path, t->folder) : NULL;
    words = output ? words_of(t, output, &count) : NULL;
    if (!words) {
        free(path);
        free(output);
        lab_say(err, "Out of memory");
        return -1;
    }
    x.fn = fn;
    x.user = user;
    x.run = result;
    x.most = (size_t)lab_config_lab_number("local_log_bytes", LAB_LOCAL_LOG_BYTES);
    calls.user = &x;
    calls.progress = on_progress;
    calls.text = on_text;
    calls.stop = on_stop;
    lab_held_set(&result->live.phase, "reading the model");
    tell(&x, 1);
    lab_library_lock();
    failed = lab_layer_run_words(&l, "", path, count, words, &calls, &ran);
    lab_library_unlock();
    free(words);
    take_outcome(&x, &ran.out); /* (result->log is x.log's text: it is the caller's now) */
    if (failed) {
        lab_say(err, "%s", lab_text_of(&ran.error));
        if (strstr(lab_text_of(&ran.error), path)) *part = LAB_PART_MODEL;
    }
    lab_layer_ran_free(&ran);
    free(path);
    free(output);
    return failed ? -1 : 0;
}
