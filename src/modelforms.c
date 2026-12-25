/* modelforms.c — the dialogs that ask for something to do with a model: as `models copy`, `models grow`,
 * `models rename`, `reinit` and `save` of the neuromz program. */
#include "model.h"

#include "app.h"
#include "backend/name.h"
#include "format.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_BLOCKS 1000 /* that a model grows by at once */

/* the fields */
enum { COPY_NAME = 0, COPY_REPLACE };
enum { GROW_BLOCKS = 0, GROW_NAME };
enum { SAVE_PATH = 0, SAVE_WITHOUT_OPTIMIZER, SAVE_REPLACE };

/* a whole number from `least` on */
static int read_number(const char *text, long long least, long long *out) {
    char *end;
    *out = strtoll(text, &end, 10);
    return *text && !*end && *out >= least;
}

/* what was changed about it; the dialog closes when that went well, and the page says `text` */
static void end(lab_form *f, const char *error, const char *text) {
    lab_form_end(f, error);
    if (!error) lab_model_view_say(f->user, text);
}

static void send(lab_form *f, const lab_change *change, lab_done_fn fn) {
    lab_model_view *v = f->user;
    lab_change c = *change;
    snprintf(v->other, sizeof v->other, "%s", c.other ? c.other : "");
    c.name = v->name;
    lab_backend_change(f->app->backend, &c, fn, f);
}

/* ------------------------------------------------------------------ copy */

static int check_copy(lab_form *f, char *why, size_t n) {
    const char *name = lab_form_value(f, COPY_NAME);
    return !*name || lab_name_problem(name, why, n) ? -1 : 0;
}

static void on_copied(const char *error, void *user) {
    lab_form *f = user;
    lab_model_view *v = f->user;
    char text[300];
    snprintf(text, sizeof text, "%s is copied as %s", v->name, v->other);
    end(f, error, text);
}

static void copy(lab_form *f) {
    lab_change c = {LAB_CHANGE_COPY, NULL, NULL, NULL, 0, 0};
    c.other = lab_form_value(f, COPY_NAME);
    c.flag = lab_form_is_checked(f, COPY_REPLACE);
    send(f, &c, on_copied);
}

static void fill_copy(lab_form *f) {
    lab_form_input(f, "Name of the copy", "");
    lab_form_say(f, LAB_NAME_RULE);
    lab_form_checkbox(f, "Replace a model of this name");
}

/* ---------------------------------------------------------------- rename */

static int check_rename(lab_form *f, char *why, size_t n) {
    const lab_model_view *v = f->user;
    const char *name = lab_form_value(f, 0);
    return !*name || !strcmp(name, v->name) || lab_name_problem(name, why, n) ? -1 : 0;
}

static void on_renamed(const char *error, void *user) {
    lab_form *f = user;
    lab_model_view *v = f->user;
    char text[300], name[sizeof v->name];
    snprintf(text, sizeof text, "%s is renamed to %s", v->name, v->other);
    snprintf(name, sizeof name, "%s", v->other);
    if (!error) lab_models_page_open(&f->app->models, name);
    end(f, error, text);
}

static void rename_model(lab_form *f) {
    lab_change c = {LAB_CHANGE_RENAME, NULL, NULL, NULL, 0, 0};
    c.other = lab_form_value(f, 0);
    send(f, &c, on_renamed);
}

static void fill_rename(lab_form *f) {
    const lab_model_view *v = f->user;
    lab_form_input(f, "New name", v->name);
    lab_form_say(f, LAB_NAME_RULE);
    lab_form_say(f, "Its saved versions are renamed with it.");
}

/* ------------------------------------------------------------------ grow */

static int check_grow(lab_form *f, char *why, size_t n) {
    const char *blocks = lab_form_value(f, GROW_BLOCKS), *name = lab_form_value(f, GROW_NAME);
    long long add;
    if (*blocks && (!read_number(blocks, 1, &add) || add > MAX_BLOCKS)) {
        snprintf(why, n, "The blocks are a whole number from 1 to %d", MAX_BLOCKS);
        return -1;
    }
    if (*name && lab_name_problem(name, why, n)) return -1;
    return *blocks && (*name || lab_model_view_may_change(f->user)) ? 0 : -1;
}

static void on_grown(const char *error, void *user) {
    lab_form *f = user;
    const lab_model_view *v = f->user;
    char text[200];
    if (v->other[0]) snprintf(text, sizeof text, "%s is made: the model with more blocks", v->other);
    else snprintf(text, sizeof text, "%s has more blocks now", v->name);
    end(f, error, text);
}

static void grow(lab_form *f) {
    lab_change c = {LAB_CHANGE_GROW, NULL, NULL, NULL, 0, 0};
    read_number(lab_form_value(f, GROW_BLOCKS), 1, &c.number);
    c.other = lab_form_value(f, GROW_NAME);
    send(f, &c, on_grown);
}

static void fill_grow(lab_form *f) {
    int in_place = lab_model_view_may_change(f->user);
    lab_form_say(f, "Adds Transformer blocks. The model answers as before until it is trained on.");
    lab_form_input(f, "Blocks to add", "1");
    lab_form_input(f, in_place ? "Name of a new model (this one, when it is empty)" : "Name of the new model", "");
}

/* ---------------------------------------------------------------- reinit */

static int check_reinit(lab_form *f, char *why, size_t n) {
    const char *seed = lab_form_value(f, 0);
    long long number;
    if (!*seed || read_number(seed, 0, &number)) return 0;
    snprintf(why, n, "The seed is a whole number, 0 or more");
    return -1;
}

static void on_reinit(const char *error, void *user) {
    lab_form *f = user;
    const lab_model_view *v = f->user;
    char text[200];
    snprintf(text, sizeof text, "%s has new random weights", v->name);
    end(f, error, text);
}

static void reinit(lab_form *f) {
    lab_change c = {LAB_CHANGE_REINIT, NULL, NULL, NULL, -1, 0};
    if (!read_number(lab_form_value(f, 0), 0, &c.number)) c.number = -1;
    send(f, &c, on_reinit);
}

static void fill_reinit(lab_form *f) {
    const lab_model_view *v = f->user;
    char text[400];
    snprintf(text, sizeof text, "%s gets new random weights: what it has learned is lost. Its saved versions stay. "
                                "This cannot be undone.", v->name);
    lab_form_say(f, text);
    lab_form_input(f, "Seed (a random one, when it is empty)", "");
}

/* -------------------------------------------------------------- download */

static int check_download(lab_form *f, char *why, size_t n) {
    const char *path = lab_form_value(f, SAVE_PATH);
    SDL_PathInfo info;
    if (!*path) return -1;
    if (!SDL_GetPathInfo(path, &info)) return 0;
    if (info.type != SDL_PATHTYPE_FILE) snprintf(why, n, "This is a folder: add the name of a file");
    else if (!lab_form_is_checked(f, SAVE_REPLACE)) snprintf(why, n, "This file is there already");
    else return 0;
    return -1;
}

static void on_progress(long long done, long long size, void *user) {
    char text[120], of[48], all[48];
    lab_format_bytes(done, of, sizeof of);
    lab_format_bytes(size, all, sizeof all);
    if (size > 0) snprintf(text, sizeof text, "%d%% · %s of %s", (int)(100 * done / size), of, all);
    else snprintf(text, sizeof text, "Asking the server…");
    lab_form_progress(user, text);
}

static void on_downloaded(const char *error, void *user) {
    lab_form *f = user;
    const lab_model_view *v = f->user;
    char text[1200];
    snprintf(text, sizeof text, "%s is downloaded to %s", v->name, v->path);
    end(f, error, text);
}

static void download(lab_form *f) {
    lab_model_view *v = f->user;
    snprintf(v->path, sizeof v->path, "%s", lab_form_value(f, SAVE_PATH));
    on_progress(0, 0, f);
    lab_backend_download(f->app->backend, v->name, v->path, lab_form_is_checked(f, SAVE_WITHOUT_OPTIMIZER),
                         on_progress, on_downloaded, f);
}

static void stop_download(lab_form *f) { lab_backend_stop_download(f->app->backend); }

static void fill_download(lab_form *f) {
    const lab_model_view *v = f->user;
    const char *folder = SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS);
    const lab_model *m = lab_model_view_known(v);
    char path[1024];
    snprintf(path, sizeof path, "%s%s.nmz", folder ? folder : "", v->name); /* (it ends with a separator) */
    lab_form_say(f, "Only for sending the model elsewhere: Lab works with it on the server, and never with this file.");
    if (m && m->about.goes_when_loaded) lab_form_say(f, "The server deletes this model once it is downloaded.");
    lab_form_file(f, "File", path);
    lab_form_checkbox(f, "Without the optimizer's state (smaller)");
    lab_form_checkbox(f, "Replace the file if it is there");
}

/* ------------------------------------------------------------ all of them */

void lab_model_form_open(lab_model_view *v, lab_model_action a) {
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
    lab_form *f = &v->app->form;
    lab_form_begin(f, v->app, &forms[a].kind, v);
    forms[a].fill(f);
    lab_form_show(f);
}
