/* jobforms.c — the dialogs about jobs, as `jobs prune`, `jobs output ID --out FILE` and `batch create` of the neuromz
 * program. */
#include "jobforms.h"

#include "app.h"
#include "backend/server.h"
#include "backend/text.h"
#include "format.h"
#include "ui.h"

#include <SDL3/SDL_filesystem.h>

#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ----------------------------------------------------------------- prune */

enum { PRUNE_STATE = 0, PRUNE_AGE, PRUNE_MODEL, PRUNE_TAG, PRUNE_EVERYWHERE };

/* the first one: any of them */
static const char *const ends[] = {"Any that finished", "succeeded", "failed", "cancelled", NULL};

/* "90m", "72h", "3d" in seconds; -1: it is none */
static long long read_age(const char *text) {
    static const struct {
        char unit;
        double seconds;
    } units[] = {{'s', 1}, {'m', 60}, {'h', 3600}, {'d', 86400}};
    char *end;
    double number = strtod(text, &end);
    size_t i;
    if (end == text || !isfinite(number) || number < 0 || number > 1e6) return -1;
    for (i = 0; i < sizeof units / sizeof units[0]; i++)
        if (end[0] == units[i].unit && !end[1]) return (long long)(number * units[i].seconds);
    return -1;
}

static int check_prune(lab_form *f, char **why) {
    const char *age = lab_form_value(f, PRUNE_AGE);
    if (!*age || read_age(age) >= 0) return 0;
    lab_say(why, "The time is a number with its unit: 90m, 72h, 3d");
    return -1;
}

static void put_change(const lab_prune *x, lab_change *c, int is_question) {
    memset(c, 0, sizeof *c);
    c->kind = LAB_CHANGE_PRUNE;
    c->name = lab_or_none(x->tag);
    c->other = lab_or_none(x->model);
    c->value = x->state;
    c->number = x->older_than;
    c->flag = is_question;
    c->project = x->is_everywhere ? LAB_ALL_PROJECTS : NULL;
}

/* "12 jobs", "1 job" */
static void count_jobs(long long count, char *out, size_t n) {
    char number[32];
    lab_format_count(count, number, sizeof number);
    snprintf(out, n, "%s job%s", number, count == 1 ? "" : "s");
}

static void on_pruned(const char *error, void *user) {
    lab_prune *x = user;
    char some[48], text[80];
    if (!error) count_jobs((long long)x->changer->app->status->pruned.jobs, some, sizeof some);
    snprintf(text, sizeof text, "%s deleted", error ? "" : some);
    lab_changer_end(x->changer, error, text);
}

static void prune(void *user) {
    lab_prune *x = user;
    lab_change c;
    put_change(x, &c, 0);
    lab_changer_start(x->changer, "Deleting the jobs…", &c, 1, on_pruned, x);
}

/* what is asked for, in words: "Those of the project music that failed, more than 3d ago, on the model xor.", whole */
static void describe(const lab_prune *x, lab_text *out) {
    const char *how = !x->state[0] ? "finished" : !strcmp(x->state, "cancelled") ? "were cancelled" : x->state;
    if (x->is_everywhere) lab_text_say(out, "Those of all projects that you see that %s", how);
    else lab_text_say(out, "Those of the project %s that %s", x->changer->app->status->role_project, how);
    if (x->age[0]) lab_text_say(out, ", more than %s ago", x->age);
    if (x->model && x->model[0]) lab_text_say(out, ", on the model %s", x->model);
    if (x->tag && x->tag[0]) lab_text_say(out, ", with the tag %s", x->tag);
    lab_text_say(out, ". Models stay; the output of predictions is deleted. This cannot be undone.");
}

/* The server has said how many there are: the user is asked about these. */
static void on_counted(const char *error, void *user) {
    lab_form *f = user;
    lab_prune *x = f->user;
    const lab_pruned *found = &f->app->status->pruned;
    char title[100], some[48];
    lab_text text = {0};
    lab_form_end(f, error);
    if (error) return;
    if (!found->jobs) {
        lab_changer_end(x->changer, NULL, found->followed ? "All that fit are being followed: they stay"
                                                          : "No finished job fits this: there is nothing to delete");
        return;
    }
    count_jobs((long long)found->jobs, some, sizeof some);
    snprintf(title, sizeof title, "Delete %s?", some);
    describe(x, &text);
    lab_changer_ask(x->changer, title, text.is_broken ? "Out of memory" : lab_text_of(&text), "Delete", NULL,
                    NODIS_CONFIRM_DANGER, prune, x);
    lab_text_free(&text);
}

static void count_them(lab_form *f) {
    lab_prune *x = f->user;
    const char *state = lab_form_value(f, PRUNE_STATE);
    lab_change c;
    snprintf(x->state, sizeof x->state, "%s", strcmp(state, ends[0]) ? state : "");
    snprintf(x->age, sizeof x->age, "%s", lab_form_value(f, PRUNE_AGE));
    lab_prune_free(x);
    if (!lab_copy_text(&x->model, lab_form_value(f, PRUNE_MODEL)) ||
        !lab_copy_text(&x->tag, lab_form_value(f, PRUNE_TAG))) {
        lab_form_end(f, "Out of memory");
        return;
    }
    x->older_than = x->age[0] ? read_age(x->age) : 0;
    x->is_everywhere = lab_form_is_checked(f, PRUNE_EVERYWHERE);
    put_change(x, &c, 1);
    lab_backend_change(f->app->backend, &c, on_counted, f);
}

void lab_prune_free(lab_prune *x) {
    free(x->model);
    free(x->tag);
    x->model = x->tag = NULL;
}

void lab_prune_open(lab_prune *x, lab_changer *changer, const char *tag, int is_everywhere) {
    static const lab_form_kind kind = {"Delete finished jobs", "Find them", "Looking for them…", check_prune,
                                       count_them, NULL};
    lab_form *f = &changer->app->form;
    x->changer = changer;
    lab_form_begin(f, changer->app, &kind, x);
    lab_form_say(f, "Which of the jobs that you may delete. Nothing is deleted before you have seen how many.");
    lab_form_choice(f, ends);
    lab_form_input(f, "Finished longer ago than, as 72h or 3d (any time)", "");
    lab_form_input(f, "On the model (any)", "");
    lab_form_input(f, "With the tag (any)", tag);
    lab_form_checkbox(f, "In all projects that you see");
    lab_check(nodis_node_set_bool(f->fields[PRUNE_EVERYWHERE], "checked", is_everywhere));
    lab_form_show(f);
}

/* ------------------------------------------------------------ a new batch */

enum { BATCH_LABEL = 0, BATCH_JOBS };

/* 0: none is said; -1: it is no number that a batch can have (a label of any length, and any number of jobs: the
 * server says what it does not take, and the command layer what a server before 2.3 does not; round 5c refused a label
 * over 128 bytes and more than 100,000 jobs itself) */
static int64_t read_jobs(const char *text) {
    char *end;
    long long count;
    if (!*text) return 0;
    errno = 0;
    count = strtoll(text, &end, 10); /* (64 bits: a long is 32 on Windows) */
    return *end || errno == ERANGE || count < 1 ? -1 : (int64_t)count;
}

static int check_batch(lab_form *f, char **why) {
    if (read_jobs(lab_form_value(f, BATCH_JOBS)) >= 0) return 0;
    lab_say(why, "The number of jobs that the batch will have is a whole number, 1 or more");
    return -1;
}

static void on_batch_made(const char *error, void *user) {
    lab_form *f = user;
    lab_new_batch *x = f->user;
    const char *id = f->app->status->made;
    char text[200];
    snprintf(text, sizeof text, "%s is created: \"Batch of the queue\" on the Train page puts jobs into it", id);
    lab_form_end(f, error);
    if (error) return;
    lab_changer_end(x->changer, NULL, text);
    x->made(x->changer->page);
}

static void make_batch(lab_form *f) {
    lab_change c = {LAB_CHANGE_CREATE_BATCH, NULL, NULL, NULL, 0, 0, NULL};
    c.name = lab_form_value(f, BATCH_LABEL);
    c.number = read_jobs(lab_form_value(f, BATCH_JOBS));
    lab_backend_change(f->app->backend, &c, on_batch_made, f);
}

void lab_new_batch_open(lab_new_batch *x, lab_changer *changer) {
    static const lab_form_kind kind = {"New batch", "Create", "Creating…", check_batch, make_batch, NULL};
    lab_form *f = &changer->app->form;
    x->changer = changer;
    lab_form_begin(f, changer->app, &kind, x);
    lab_form_say(f, "A batch keeps jobs together: they are followed, cancelled and deleted as one. When you say how "
                    "many it will have, the server makes it only if there is room for all of them.");
    lab_form_input(f, "Label (none)", "");
    lab_form_input(f, "Jobs that it will have (not said)", "");
    lab_form_show(f);
}

/* ------------------------------------------------- the output of a prediction */

#define OUTPUT_REPLACE 1 /* the field after the path */

static int check_output(lab_form *f, char **why) { return lab_form_check_path(f, OUTPUT_REPLACE, why); }

static void on_saved(const char *error, void *user) {
    lab_form *f = user;
    lab_output_target *x = f->user;
    char *text = NULL;
    if (lab_say(&text, "The output of %s is saved in %s", x->id, lab_or_none(x->path))) text = NULL;
    if (!error) lab_changer_end(x->changer, NULL, text ? text : "Out of memory");
    free(text);
    lab_form_end(f, error);
}

static void save_output(lab_form *f) {
    lab_output_target *x = f->user;
    lab_held_set(&x->path, lab_form_value(f, 0)); /* (the one before is let go) */
    lab_form_download(0, 0, f);
    lab_backend_save_output(f->app->backend, x->id, x->path, lab_form_download, on_saved, f);
}

static void stop_saving(lab_form *f) { lab_backend_stop_download(f->app->backend); }

void lab_output_open(lab_output_target *x, lab_changer *changer, const char *id) {
    static const lab_form_kind kind = {"Save the output", "Save", "Saving…", check_output, save_output, stop_saving};
    lab_form *f = &changer->app->form;
    const char *folder = SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS);
    char *path = NULL; /* (whole: round 5c had 1024 bytes) */
    x->changer = changer;
    snprintf(x->id, sizeof x->id, "%s", id);
    lab_say(&path, "%s%s.csv", folder ? folder : "", id); /* (it ends with a separator) */
    lab_form_begin(f, changer->app, &kind, x);
    lab_form_say(f, "All the rows that the job predicted, as CSV.");
    lab_form_file(f, "File", lab_or_none(path), 0);
    free(path);
    lab_form_checkbox(f, "Replace the file if it is there");
    lab_form_show(f);
}
