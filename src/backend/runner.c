/* runner.c — a run of a model: what is the same on this computer and by a server. */
#include "runner.h"

#include "platform.h"

#include <SDL3/SDL.h>

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int lab_run_fail(lab_run *x, int part, const char *format, ...) {
    va_list args;
    *x->part = part;
    va_start(args, format);
    vsnprintf(x->err, x->errn, format, args);
    va_end(args);
    return -1;
}

int lab_run_part(const lab_run *x, const char *option) {
    const lab_command *c = &x->r->base.command;
    size_t at = lab_command_find(c, option);
    return at < c->count ? c->parts[at] : LAB_PART_NONE;
}

int lab_run_tell(lab_run *x, const char *phase) {
    x->stopped |= x->fn(phase, NULL, 0, x->user);
    return x->stopped;
}

/* ------------------------------------------------------------- the text */

int lab_run_write(lab_run *x, const char *s, size_t n) {
    size_t from = x->text.n, i, k;
    if (!x->ask.escape) lab_text_add(&x->text, s, n);
    for (i = 0; x->ask.escape && i < n; i = k + 1) {
        for (k = i; k < n && s[k] != '\n' && s[k] != '\\'; k++) {
        }
        lab_text_add(&x->text, s + i, k - i);
        if (k < n) lab_text_add(&x->text, s[k] == '\n' ? "\\n" : "\\\\", 2);
    }
    if (x->text.n > from) x->stopped |= x->fn(NULL, x->text.s + from, x->text.n - from, x->user);
    return x->stopped;
}

void lab_run_window(lab_run *x, long long window) {
    if (window <= 0) return;
    lab_text_say(&x->notes, "The text goes past what the model sees at once (%lld positions): from there on it sees "
                            "only the newest %lld, so it may lose the thread\n",
                 window, window / 2 > 0 ? window / 2 : 1);
}

/* ------------------------------------------------------------ the files */

/* a name with {n} and {out} filled in, to free */
static char *fill(const char *pattern, int n, const char *file) {
    lab_text t = {0};
    while (*pattern) {
        size_t plain = strcspn(pattern, "{");
        lab_text_add(&t, pattern, plain);
        pattern += plain;
        if (!strncmp(pattern, "{n}", 3)) {
            lab_text_say(&t, "%d", n);
            pattern += 3;
        } else if (file && !strncmp(pattern, "{out}", 5)) {
            lab_text_say(&t, "%s", file);
            pattern += 5;
        } else if (*pattern) lab_text_add(&t, pattern++, 1);
    }
    if (!t.is_broken && t.s) return t.s;
    lab_text_free(&t);
    return NULL;
}

void lab_run_path(const lab_run *x, const char *pattern, int n, char *out, size_t size) {
    char *name = fill(pattern, n, NULL);
    (void)x;
    lab_platform_resolve(name ? name : "", "", out, size);
    free(name);
}

static int note_file(lab_run *x, const char *path) {
    lab_result *out = x->out;
    lab_written *more = realloc(out->files, (out->file_count + 1) * sizeof *more);
    if (!more) return lab_run_fail(x, LAB_PART_NONE, "Out of memory");
    out->files = more;
    snprintf(more[out->file_count++].path, sizeof more->path, "%s", path);
    return 0;
}

/* Make the folders of a file. */
static void make_folders(const char *path) {
    char *folder = SDL_strdup(path), *slash = folder ? strrchr(folder, '/') : NULL;
#if defined(_WIN32)
    char *other = folder ? strrchr(folder, '\\') : NULL;
    if (other > slash) slash = other;
#endif
    if (slash && slash != folder) {
        *slash = '\0';
        SDL_CreateDirectory(folder); /* (if it fails, so does the writing) */
    }
    SDL_free(folder);
}

int lab_run_save(lab_run *x, const char *path, const void *bytes, size_t n) {
    make_folders(path);
    /* (bytes NULL: the file is there, written by the library) */
    if (bytes && !SDL_SaveFile(path, bytes, n))
        return lab_run_fail(x, lab_run_part(x, "--out"), "%s cannot be written: %s", path, SDL_GetError());
    return note_file(x, path);
}

static int run_command(lab_run *x, int n, const char *file) {
    char *command = fill(x->ask.run, n, file), *said = NULL;
    int code;
    if (!command) return lab_run_fail(x, LAB_PART_NONE, "Out of memory");
    lab_run_tell(x, "running the command");
    code = lab_platform_run(command, &said);
    if (said && *said) lab_text_say(&x->notes, "%s%s", said, said[strlen(said) - 1] == '\n' ? "" : "\n");
    if (code < 0) lab_text_say(&x->notes, "The command for result %d could not run: %s\n", n, command);
    if (code > 0) lab_text_say(&x->notes, "The command for result %d ended with code %d: %s\n", n, code, command);
    x->bad_runs += code != 0;
    free(said);
    free(command);
    return 0;
}

int lab_run_finish(lab_run *x, int n, const char *prime, const char *text) {
    char path[1024] = "";
    int failed = 0;
    x->results++;
    if (x->ask.out && text) {
        lab_text all = {0};
        lab_run_path(x, x->ask.out, n, path, sizeof path);
        if (prime) lab_text_add(&all, prime, strlen(prime));
        lab_text_add(&all, text, strlen(text));
        failed = all.is_broken ? lab_run_fail(x, LAB_PART_NONE, "Out of memory") : lab_run_save(x, path, all.s, all.n);
        if (!failed) lab_text_say(&x->notes, "Wrote %s (%zu bytes)\n", path, all.n);
        lab_text_free(&all);
    }
    return failed || (x->ask.run && run_command(x, n, x->ask.out ? path : NULL)) ? -1 : 0;
}

/* ----------------------------------------------------------- the numbers */

void lab_run_number(lab_run *x, const char *name, const char *format, ...) {
    lab_result *out = x->out;
    lab_number *more = realloc(out->numbers, (out->number_count + 1) * sizeof *more);
    va_list args;
    if (!more) return; /* (the text has it, too) */
    out->numbers = more;
    more += out->number_count++;
    snprintf(more->name, sizeof more->name, "%s", name);
    va_start(args, format);
    vsnprintf(more->value, sizeof more->value, format, args);
    va_end(args);
}

void lab_run_outputs(lab_run *x, const float *y, int count, const char *const *names, int is_one,
                     const char *true_name) {
    lab_text *t = &x->text;
    char name[sizeof x->out->numbers->name];
    int k, best = 0;
    lab_text_say(t, "output:");
    for (k = 0; k < count; k++) {
        if (y[k] > y[best]) best = k;
        if (names) lab_text_say(t, "  %s %.4f", names[k], (double)y[k]);
        else lab_text_say(t, "  %.6g", (double)y[k]);
        snprintf(name, sizeof name, count > 1 ? "Output %d" : "Output", k + 1);
        if (is_one) lab_run_number(x, names ? names[k] : name, names ? "%.4f" : "%.6g", (double)y[k]);
    }
    lab_text_add(t, "\n", 1);
    if (count < 2 || !x->t->tells_classes) return;
    snprintf(name, sizeof name, "%d", best + 1);
    lab_text_say(t, "predicted class: %s (%.1f%%)", names ? names[best] : name, 100.0 * (double)y[best]);
    if (true_name) lab_text_say(t, "   true class: %s", true_name);
    lab_text_add(t, "\n", 1);
    if (is_one) lab_run_number(x, "Predicted class", "%.50s (%.1f%%)", names ? names[best] : name,
                               100.0 * (double)y[best]);
    if (is_one && true_name) lab_run_number(x, "True class", "%.60s", true_name);
}

void lab_run_accuracy(lab_run *x, double accuracy) {
    if (isnan(accuracy)) lab_run_number(x, "Accuracy", "n/a");
    else lab_run_number(x, "Accuracy", "%.1f%%", 100 * accuracy);
}

void lab_run_output_accuracy(lab_run *x, const double *accuracy, int count) {
    int k, shown = 0;
    for (k = 0; k < count; k++) shown += !isnan(accuracy[k]);
    for (k = 0; k < count && shown > 1; k++) {
        char name[60];
        snprintf(name, sizeof name, "Accuracy of output %d", k + 1);
        if (!isnan(accuracy[k])) lab_run_number(x, name, "%.1f%%", 100 * accuracy[k]);
    }
}

int lab_run_confusion(lab_run *x, int classes, const char *const *names) {
    lab_result *out = x->out;
    int k;
    out->confusion = calloc((size_t)classes * (size_t)classes, sizeof *out->confusion);
    out->class_names = names ? calloc((size_t)classes, sizeof *out->class_names) : NULL;
    if (!out->confusion || (names && !out->class_names)) return lab_run_fail(x, LAB_PART_NONE, "Out of memory");
    out->classes = classes;
    for (k = 0; names && k < classes; k++)
        snprintf(out->class_names[k].name, sizeof out->class_names[k].name, "%s", names[k]);
    return 0;
}

/* ------------------------------------------------------------- all of it */

/* the text of --file, or the one in the command */
static int take_prime(lab_run *x) {
    const lab_ask *a = &x->ask;
    if (a->text_file) {
        x->prime = SDL_LoadFile(a->text_file, NULL); /* (it ends with a 0) */
        if (!x->prime)
            return lab_run_fail(x, lab_run_part(x, "--file"), "%s cannot be read: %s", a->text_file, SDL_GetError());
    } else if (a->text) x->prime = SDL_strdup(a->text);
    if (x->prime && !*x->prime) {
        SDL_free(x->prime);
        x->prime = NULL;
    }
    return 0;
}

/* What it wrote and said goes into the result. */
static void hand_over(lab_run *x) {
    if (x->bad_runs)
        lab_text_say(&x->notes, "The command failed for %d of %d result%s\n", x->bad_runs, x->results,
                     x->results == 1 ? "" : "s");
    x->out->is_stopped = x->stopped;
    x->out->text = x->text.s;
    x->out->notes = x->notes.s;
}

int lab_runner_run(const lab_config *c, const lab_running *r, const volatile sig_atomic_t *stop, lab_run_fn fn,
                   void *user, lab_result **out, int *part, char *err, size_t errn) {
    lab_run *x = calloc(1, sizeof *x);
    lab_startable checked;
    int failed;
    *part = LAB_PART_NONE;
    *out = calloc(1, sizeof **out);
    if (!x || !*out) {
        free(x);
        snprintf(err, errn, "Out of memory");
        return -1;
    }
    x->c = c;
    x->r = r;
    x->t = &r->base.traits;
    x->fn = fn;
    x->user = user;
    x->stop = stop;
    x->out = *out;
    x->part = part;
    x->err = err;
    x->errn = errn;
    if (lab_ask_read(&x->ask, r, &checked)) failed = lab_run_fail(x, checked.part, "%s", checked.error);
    else {
        x->seed = x->ask.o.has_seed ? x->ask.o.seed : 1 + nmz_random_seed() % 999999999u;
        /* (a text that the user likes can be written again) */
        if (r->way == LAB_WAY_WRITE && !x->ask.o.has_seed && x->ask.count <= 1)
            lab_text_say(&x->notes, "Seed %llu\n", x->seed);
        failed = take_prime(x) || (r->base.is_local ? lab_run_here(x) : lab_run_there(x)) ? -1 : 0;
    }
    if (!failed && (x->text.is_broken || x->notes.is_broken))
        failed = lab_run_fail(x, LAB_PART_NONE, "Out of memory");
    hand_over(x);
    SDL_free(x->prime);
    lab_ask_free(&x->ask);
    free(x);
    return failed;
}
