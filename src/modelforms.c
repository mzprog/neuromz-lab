/* modelforms.c — the dialogs that ask for something to do with a model: as `models copy`, `models grow`,
 * `models rename`, `reinit` and `save` of the neuromz program. */
#include "modelforms.h"

#include "app.h"
#include "backend/backend.h"
#include "backend/name.h"
#include "format.h"
#include "backend/platform.h"
#include "backend/structure.h"
#include "backend/text.h"

#include <SDL3/SDL.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the fields */
enum { COPY_NAME = 0, COPY_REPLACE, COPY_WITHOUT_OPTIMIZER /* (a file) */ };
enum { GROW_BLOCKS = 0, GROW_NAME };
enum { SAVE_WITHOUT_OPTIMIZER = 1, SAVE_REPLACE }; /* (after the path) */

/* a whole number from `least` on */
static int read_number(const char *text, long long least, long long *out) {
    char *end;
    *out = strtoll(text, &end, 10);
    return *text && !*end && *out >= least;
}

/* the model that was read to tell what it grows to goes */
static void drop_measured(lab_model_target *x) {
    lab_model_free(x->measured);
    x->measured = NULL;
}

/* The dialog closes when it went well, and `text` says so. */
static void end(lab_form *f, const char *error, const char *text) {
    const lab_model_target *x = f->user;
    if (!error) x->done(x->user, text);
    lab_form_end(f, error);
}

static void send(lab_form *f, const lab_change *change, lab_done_fn fn) {
    lab_model_target *x = f->user;
    lab_change c = *change;
    lab_held_set(&x->other, c.other ? c.other : "");
    c.name = lab_or_none(x->name);
    c.project = lab_or_none(x->project);
    lab_backend_change(f->app->backend, &c, fn, f);
}

/* A new file is written at the path in this field; a relative one starts in the model's folder. */
static int check_new_file(lab_form *f, size_t field, int may_replace, char **why) {
    const lab_model_target *x = f->user;
    char *whole = lab_platform_resolve(lab_form_value(f, field), lab_or_none(x->project));
    SDL_PathInfo info;
    int is_there = whole && SDL_GetPathInfo(whole, &info);
    free(whole);
    if (!is_there) return 0;
    if (info.type != SDL_PATHTYPE_FILE) lab_say(why, "This is a folder: add the name of a file");
    else if (!may_replace) lab_say(why, "This file is there already");
    return lab_or_none(*why)[0] ? -1 : 0;
}

/* "FOLDER/xor-copy.nmz": whole, to free; NULL: no memory */
static char *suggest_file(const lab_form *f, const char *ending) {
    const lab_model_target *x = f->user;
    char *out = NULL;
    return lab_say(&out, "%s/%s%s.nmz", lab_or_none(x->project), lab_or_none(x->name), ending) ? NULL : out;
}

/* the dialog ends with this text, whole */
#if defined(__GNUC__)
__attribute__((format(printf, 3, 4)))
#endif
static void end_saying(lab_form *f, const char *error, const char *format, ...) {
    char *text = NULL;
    va_list args;
    va_start(args, format);
    if (lab_vsay(&text, format, args)) text = NULL;
    va_end(args);
    end(f, error, text ? text : "Out of memory");
    free(text);
}

/* ------------------------------------------------------------------ copy */

static int check_copy(lab_form *f, char **why) {
    const lab_model_target *x = f->user;
    const char *name = lab_form_value(f, COPY_NAME);
    if (!*name) return -1;
    if (x->is_file) return check_new_file(f, COPY_NAME, lab_form_is_checked(f, COPY_REPLACE), why);
    return lab_name_problem(name, why) ? -1 : 0;
}

static void on_copied(const char *error, void *user) {
    lab_form *f = user;
    lab_model_target *x = f->user;
    end_saying(f, error, "%s is copied as %s", lab_or_none(x->name), lab_or_none(x->other));
}

static void copy(lab_form *f) {
    lab_change c = {LAB_CHANGE_COPY, NULL, NULL, NULL, 0, 0, NULL};
    c.other = lab_form_value(f, COPY_NAME);
    c.flag = lab_form_is_checked(f, COPY_REPLACE);
    if (((const lab_model_target *)f->user)->is_file) c.number = lab_form_is_checked(f, COPY_WITHOUT_OPTIMIZER);
    send(f, &c, on_copied);
}

static void fill_copy(lab_form *f) {
    if (((const lab_model_target *)f->user)->is_file) {
        char *path = suggest_file(f, "-copy");
        lab_form_file(f, "File of the copy", lab_or_none(path), LAB_FORM_SAVES);
        free(path);
        lab_form_checkbox(f, "Replace the file if it is there");
        lab_form_checkbox(f, "Without the optimizer's state (smaller)");
        return;
    }
    lab_form_input(f, "Name of the copy", "");
    lab_form_say(f, LAB_NAME_RULE);
    lab_form_checkbox(f, "Replace a model of this name");
}

/* ---------------------------------------------------------------- rename */

static int check_rename(lab_form *f, char **why) {
    const lab_model_target *x = f->user;
    const char *name = lab_form_value(f, 0);
    return !*name || !strcmp(name, lab_or_none(x->name)) || lab_name_problem(name, why) ? -1 : 0;
}

static void on_renamed(const char *error, void *user) {
    lab_form *f = user;
    lab_model_target *x = f->user;
    end_saying(f, error, "%s is renamed to %s", lab_or_none(x->name), lab_or_none(x->other));
}

static void rename_model(lab_form *f) {
    lab_change c = {LAB_CHANGE_RENAME, NULL, NULL, NULL, 0, 0, NULL};
    c.other = lab_form_value(f, 0);
    send(f, &c, on_renamed);
}

static void fill_rename(lab_form *f) {
    const lab_model_target *x = f->user;
    lab_form_input(f, "New name", lab_or_none(x->name));
    lab_form_say(f, LAB_NAME_RULE);
    lab_form_say(f, "Its saved versions are renamed with it.");
}

/* ------------------------------------------------------------------ grow */

static int check_grow(lab_form *f, char **why) {
    const lab_model_target *x = f->user;
    const char *blocks = lab_form_value(f, GROW_BLOCKS), *name = lab_form_value(f, GROW_NAME);
    long long add = 0;
    if (*blocks && !read_number(blocks, 1, &add)) {
        lab_say(why, "The blocks are a whole number, 1 or more");
        return -1;
    }
    if (*name && (x->is_file ? check_new_file(f, GROW_NAME, 0, why) : lab_name_problem(name, why))) return -1;
    if (*blocks && x->is_measured && x->grow_params > 0) { /* as the New model page tells it: by the library */
        long long params = 0, bytes = 0;
        char count[32], weights[32], now[32];
        if (!x->measured || lab_structure_grown(x->measured, add, &params, &bytes, why)) return -1;
        lab_format_count(params, count, sizeof count);
        lab_format_bytes(bytes, weights, sizeof weights);
        lab_format_count(x->params, now, sizeof now);
        lab_say(&f->hint, "It becomes %s parameters · %s of weights (now %s)", count, weights, now);
    } else if (x->is_measured && !x->grow_params) {
        lab_say(why, "This model has no Transformer blocks to grow by");
        return -1;
    }
    return *blocks && (*name || x->may_change) ? 0 : -1;
}

/* its structure is read: what it becomes is known */
static void on_measured(const lab_model *m, const char *error, void *user) {
    lab_form *f = user;
    lab_model_target *x = f->user;
    if (!f->dialog || x->action != LAB_MODEL_GROW || !m) return; /* (it is gone, or cannot be told) */
    (void)error;
    x->is_measured = 1;
    drop_measured(x);
    x->measured = lab_model_copy(m); /* (none: no memory, and what it becomes is not told) */
    x->params = m->about.params;
    x->grow_params = m->grow_params;
    if (!x->params) {
        size_t i;
        for (i = 0; i < m->layer_count; i++) x->params += m->layers[i].params;
    }
    lab_form_check(f);
}

static void on_grown(const char *error, void *user) {
    lab_form *f = user;
    const lab_model_target *x = f->user;
    if (lab_or_none(x->other)[0]) end_saying(f, error, "%s is made: the model with more blocks", x->other);
    else end_saying(f, error, "%s has more blocks now", lab_or_none(x->name));
}

static void grow(lab_form *f) {
    lab_change c = {LAB_CHANGE_GROW, NULL, NULL, NULL, 0, 0, NULL};
    read_number(lab_form_value(f, GROW_BLOCKS), 1, &c.number);
    c.other = lab_form_value(f, GROW_NAME);
    send(f, &c, on_grown);
}

void lab_model_target_free(lab_model_target *x) {
    drop_measured(x);
    lab_held_set(&x->project, NULL);
    lab_held_set(&x->name, NULL);
    lab_held_set(&x->other, NULL);
    lab_held_set(&x->path, NULL); /* (the last download's) */
}

static void fill_grow(lab_form *f) {
    lab_model_target *x = f->user;
    int in_place = x->may_change;
    x->is_measured = 0;
    drop_measured(x);
    lab_backend_read_model(f->app->backend, x->is_file, lab_or_none(x->project), lab_or_none(x->name), on_measured, f);
    lab_form_say(f, "Adds Transformer blocks. The model answers as before until it is trained on.");
    lab_form_input(f, "Blocks to add", "1");
    if (((const lab_model_target *)f->user)->is_file) {
        lab_form_file(f, "New file (or else this one)", "", LAB_FORM_SAVES);
        return;
    }
    lab_form_input(f, in_place ? "Name of a new model (this one, when it is empty)" : "Name of the new model", "");
}

/* ---------------------------------------------------------------- reinit */

static int check_reinit(lab_form *f, char **why) {
    const char *seed = lab_form_value(f, 0);
    long long number;
    if (!*seed || read_number(seed, 0, &number)) return 0;
    lab_say(why, "The seed is a whole number, 0 or more");
    return -1;
}

static void on_reinit(const char *error, void *user) {
    lab_form *f = user;
    const lab_model_target *x = f->user;
    end_saying(f, error, "%s has new random weights", lab_or_none(x->name));
}

static void reinit(lab_form *f) {
    lab_change c = {LAB_CHANGE_REINIT, NULL, NULL, NULL, -1, 0, NULL};
    if (!read_number(lab_form_value(f, 0), 0, &c.number)) c.number = -1;
    send(f, &c, on_reinit);
}

static void fill_reinit(lab_form *f) {
    const lab_model_target *x = f->user;
    char *text = NULL; /* (whole) */
    lab_say(&text, "%s gets new random weights: what it has learned is lost. %sThis cannot be undone.",
            lab_or_none(x->name), x->is_file ? "" : "Its saved versions stay. ");
    lab_form_say(f, lab_or_none(text));
    free(text);
    lab_form_input(f, "Seed (a random one, when it is empty)", "");
}

/* -------------------------------------------------------------- download */

static int check_download(lab_form *f, char **why) { return lab_form_check_path(f, SAVE_REPLACE, why); }

static void on_downloaded(const char *error, void *user) {
    lab_form *f = user;
    const lab_model_target *x = f->user;
    char *text = NULL;
    if (lab_say(&text, "%s is downloaded to %s", lab_or_none(x->name), lab_or_none(x->path))) text = NULL;
    end(f, error, text ? text : "Out of memory");
    free(text);
}

static void download(lab_form *f) {
    lab_model_target *x = f->user;
    lab_held_set(&x->path, lab_form_value(f, 0)); /* (the one before is let go) */
    lab_form_download(0, 0, f);
    lab_backend_download(f->app->backend, lab_or_none(x->name), x->path, lab_form_is_checked(f, SAVE_WITHOUT_OPTIMIZER),
                         lab_form_download, on_downloaded, f);
}

static void stop_download(lab_form *f) { lab_backend_stop_download(f->app->backend); }

static void fill_download(lab_form *f) {
    const lab_model_target *x = f->user;
    const char *folder = SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS);
    char *path = NULL; /* (whole: round 5c cut it at 1023 bytes) */
    lab_say(&path, "%s%s.nmz", folder ? folder : "", lab_or_none(x->name)); /* (it ends with a separator) */
    lab_form_say(f, "Only for sending the model elsewhere: Lab works with it on the server, and never with this file.");
    if (x->goes_when_loaded) lab_form_say(f, "The server deletes this model once it is downloaded.");
    lab_form_file(f, "File", lab_or_none(path), 0);
    free(path);
    lab_form_checkbox(f, "Without the optimizer's state (smaller)");
    lab_form_checkbox(f, "Replace the file if it is there");
}

/* ------------------------------------------------------------ all of them */

void lab_model_form_open(lab_model_target *x, lab_model_action a) {
    static const struct {
        lab_form_kind kind;
        void (*fill)(lab_form *f);
    } forms[LAB_MODEL_ACTION_COUNT] = {
        [LAB_MODEL_COPY] = {{"Copy the model", "Copy", "Copying…", check_copy, copy, NULL}, fill_copy},
        [LAB_MODEL_GROW] = {{"Grow the model", "Grow", "Growing…", check_grow, grow, NULL}, fill_grow},
        [LAB_MODEL_RENAME] = {{"Rename the model", "Rename", "Renaming…", check_rename, rename_model, NULL},
                              fill_rename},
        [LAB_MODEL_REINIT] = {{"New random weights", "Reinitialize", "Reinitializing…", check_reinit, reinit, NULL},
                              fill_reinit},
        [LAB_MODEL_DOWNLOAD] = {{"Download to send elsewhere", "Download", "Downloading…", check_download, download,
                                 stop_download}, fill_download},
    };
    lab_form *f = &x->app->form;
    x->action = a;
    lab_form_begin(f, x->app, &forms[a].kind, x);
    forms[a].fill(f);
    lab_form_show(f);
}
