/* subject.c — the model that a page is about. */
#include "subject.h"

#include "app.h"
#include "backend/platform.h"
#include "backend/sources.h"
#include "card.h"
#include "trainform.h"
#include "ui.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int lab_subject_is_connected(const lab_subject *x) {
    return x->app->status && x->app->status->connection == LAB_CONNECTION_CONNECTED;
}

void lab_subject_name(const lab_subject *x, char *out, size_t n) {
    const lab_status *s = x->app->status;
    const char *file = lab_entry_text(&x->file);
    *out = '\0';
    if (!x->is_local) SDL_strlcpy(out, x->chosen[0] || !s ? x->chosen : s->loaded, n);
    else if (*file) lab_platform_resolve(file, "", out, n);
}

/* the name of a model, and the folder that it is in: "" for one on a server */
static const char *split(const lab_subject *x, const char *model, char *folder, size_t n) {
    const char *name = x->is_local ? lab_source_file_name(model) : model;
    int at = (int)(name - model);
    snprintf(folder, n, "%.*s", at > 1 ? at - 1 : at, model);
    return name;
}

void lab_subject_wants(const lab_subject *x, char *model, size_t n, char *folder, size_t folder_n) {
    char path[1024];
    lab_subject_name(x, path, sizeof path);
    SDL_strlcpy(model, split(x, path, folder, folder_n), n);
}

const lab_stored *lab_subject_find(const lab_subject *x, const char *name) {
    const lab_models *m = x->app->status ? x->app->status->models : NULL;
    size_t i;
    for (i = 0; m && i < m->count; i++)
        if (!strcmp(m->all[i].name, name)) return &m->all[i];
    return NULL;
}

/* ------------------------------------------------------------ the command */

void lab_subject_read(const lab_subject *x, lab_training *t) {
    lab_subject_wants(x, t->model, sizeof t->model, t->folder, sizeof t->folder);
    t->is_local = x->is_local;
    t->traits = x->traits;
    t->knows_model = x->knows_model;
    t->knows_datasets = x->knows_datasets;
    lab_command_copy(&t->datasets, &x->datasets, NULL, NULL);
}

int lab_subject_is_relative(const lab_subject *x, const char *text) {
    if (!*text || strchr("/\\~", *text) || text[1] == ':') return 0;
    if (*text == '@') return lab_subject_is_relative(x, text + 1);
    return lab_command_find(&x->datasets, text) == x->datasets.count;
}

char *lab_subject_command(const lab_subject *x, const char *word, const lab_command *c, int is_relative, char *title,
                          size_t n) {
    const lab_status *s = x->app->status;
    char model[1024], words[5200], *here = SDL_GetCurrentDirectory();
    lab_subject_name(x, model, sizeof model);
    if (!strcmp(word, "compare") && *model) { /* (it is the first of those that this compares) */
        *lab_write_word(words + sprintf(words, "%s", word), model) = '\0';
        *model = '\0';
        word = words;
    }
    snprintf(title, n, "The same command%s%s", here && is_relative ? ", in the folder " : "",
             here && is_relative ? here : "");
    SDL_free(here);
    return lab_command_line(s && strcmp(s->profile, s->default_profile) ? s->profile : "", model, word, c);
}

/* ------------------------------------------------------------ the way back */

static void on_back(nodis_event *ev, void *user) {
    lab_subject *x = user;
    (void)ev;
    lab_app_show_top(x->app, LAB_PAGE_MODELS);
}

static void on_to_model(nodis_event *ev, void *user) {
    lab_subject *x = user;
    char model[sizeof x->current], folder[sizeof x->current];
    const char *name;
    (void)ev;
    snprintf(model, sizeof model, "%s", x->current); /* (to show its page may change that) */
    name = split(x, model, folder, sizeof folder);
    if (x->is_local) lab_app_open_file(x->app, folder, name);
    else lab_app_open_model(x->app, model);
}

/* The way has the model that is chosen now, "Models › xor › Train"; without one it is "Models › Train". */
static void show_model(lab_subject *x) {
    const nodis_theme *t = nodis_window_theme(x->app->win);
    char folder[sizeof x->current];
    const char *name = split(x, x->current, folder, sizeof folder);
    if (x->to_model && *name) { /* (it may have the focus) */
        lab_str(x->to_model, "text", name);
        return;
    }
    if (x->back && !x->to_model && !*name) return;
    lab_clear(x->way);
    x->back = lab_step(x->way, lab_page_title(LAB_PAGE_MODELS), t);
    lab_on_click(x->back, on_back, x);
    x->to_model = *name ? lab_step(x->way, name, t) : NULL;
    if (x->to_model) lab_on_click(x->to_model, on_to_model, x);
    lab_label(x->way, lab_page_title(x->page));
}

/* --------------------------------------------------- what the server tells */

/* Offer the models of the project, and the versions of the one that is chosen. */
static void offer_models(lab_subject *x) {
    const lab_status *s = x->app->status;
    const lab_models *m = s->models;
    lab_command names = {0}, versions = {0};
    char model[1024], base[130], text[200];
    size_t i;
    lab_subject_name(x, model, sizeof model);
    snprintf(base, sizeof base, "%.*s", (int)strcspn(model, "@"), model);
    for (i = 0; m && i < m->count; i++) {
        const char *name = m->all[i].name, *at = strchr(name, '@');
        if (!at) lab_command_add(&names, name, 0);
        else if ((size_t)(at - name) == strlen(base) && !strncmp(name, base, strlen(base)))
            lab_command_add(&versions, at + 1, 0);
    }
    lab_chooser_offer(&x->models, &names);
    lab_chooser_offer(&x->versions, &versions);
    if (s->loaded[0]) snprintf(text, sizeof text, "The loaded one: %s", s->loaded);
    else snprintf(text, sizeof text, "Choose a model");
    lab_entry_set_default(&x->model, text);
    lab_entry_set(&x->model, x->chosen[0] ? base : "", "");
    lab_entry_set(&x->version, model[strlen(base)] ? model + strlen(base) + 1 : "", "");
}

/* Learn what is known of the model. Returns 1 when that is something else than before. */
static int learn_model(lab_subject *x, const lab_status *s) {
    static const lab_traits none;
    const lab_model *m = s->connection == LAB_CONNECTION_CONNECTED ? s->model : NULL;
    lab_traits before = x->traits;
    char name[130], folder[1024], *refusal = x->refusal; /* (the one before) */
    int knew = x->knows_model, is_other;
    lab_subject_wants(x, name, sizeof name, folder, sizeof folder);
    if (m && strcmp(m->name, name)) m = NULL;
    if (!m && *name && s->connection != LAB_CONNECTION_CONNECTED) return 0; /* (it is as it was, once that is back) */
    x->knows_model = m && !m->error;
    x->traits = x->knows_model ? m->traits : none;
    x->refusal = NULL;
    if (m && m->error && lab_say(&x->refusal, "%s", m->error)) lab_say(&x->refusal, "Out of memory");
    x->defaults(x->knows_model ? m : NULL, x->user);
    is_other = strcmp(lab_or_none(refusal), lab_or_none(x->refusal)) != 0;
    free(refusal);
    return knew != x->knows_model || memcmp(&before, &x->traits, sizeof before) || is_other;
}

static int learn_datasets(lab_subject *x, const lab_status *s) {
    const lab_details *d = s->connection == LAB_CONNECTION_CONNECTED ? s->details : NULL;
    size_t i, count = x->datasets.count;
    int knew = x->knows_datasets, is_same;
    if (!s->local && (!d || strcmp(d->name, s->role_project))) return 0;
    is_same = knew == !s->local && count == (s->local ? 0 : d->dataset_count);
    for (i = 0; is_same && i < count; i++) is_same = !strcmp(x->datasets.args[i], d->datasets[i].name);
    if (is_same) return 0;
    lab_command_free(&x->datasets);
    for (i = 0; !s->local && i < d->dataset_count; i++) lab_command_add(&x->datasets, d->datasets[i].name, 0);
    x->knows_datasets = !s->local && !d->error;
    return 1;
}

/* Forget the model that was chosen before, if it is another one now. Returns whether it is. */
static int forget_model(lab_subject *x) {
    char now[sizeof x->current];
    lab_subject_name(x, now, sizeof now);
    if (!strcmp(now, x->current)) return 0;
    snprintf(x->current, sizeof x->current, "%s", now);
    show_model(x);
    x->knows_model = 0;
    free(x->refusal);
    x->refusal = NULL;
    lab_app_follow(x->app);
    return 1;
}

int lab_subject_learn(lab_subject *x, const lab_status *s) {
    int is_new = forget_model(x);
    offer_models(x);
    is_new |= learn_model(x, s);
    return (is_new ? LAB_SUBJECT_MODEL : 0) | (learn_datasets(x, s) ? LAB_SUBJECT_DATASETS : 0);
}

/* --------------------------------------------------------------- choosing */

static void change_model(lab_subject *x) {
    forget_model(x);
    if (x->app->status) {
        offer_models(x);
        learn_model(x, x->app->status);
    }
    x->changed(x->user);
}

static void on_model(void *user) {
    lab_subject *x = user;
    snprintf(x->chosen, sizeof x->chosen, "%s", lab_entry_text(&x->model));
    change_model(x);
}

static void on_version(void *user) {
    lab_subject *x = user;
    const char *label = lab_entry_text(&x->version);
    char model[1024];
    lab_subject_name(x, model, sizeof model);
    snprintf(x->chosen, sizeof x->chosen, "%.*s%s%s", (int)strcspn(model, "@"), model, *label ? "@" : "", label);
    change_model(x);
}

static void on_file(void *user) { change_model(user); }

/* --------------------------------------------------------------- building */

/* Show the fields that a server has, or this computer. */
static void arrange(lab_subject *x) {
    nodis_node *fields = nodis_node_parent(x->is_local ? x->file.view : x->model.view);
    if (!fields) fields = nodis_node_parent(x->is_local ? x->model.view : x->file.view);
    lab_place(fields, x->model.view, nodis_node_first_child(fields), !x->is_local);
    lab_place(fields, x->file.view, nodis_node_first_child(fields), x->is_local);
    lab_place(fields, x->version.view, nodis_node_next_sibling(nodis_node_first_child(fields)), !x->is_local);
}

void lab_subject_build(lab_subject *x, struct lab_app *app, lab_page page, nodis_node *head, nodis_node *fields) {
    static const lab_choice none[] = {{NULL, NULL, NULL, NULL}};
    static const lab_field model = {LAB_FIELD_CHOICE, "", "Model", "Choose a model", none, NULL, NULL, 0},
                           version = {LAB_FIELD_CHOICE, "", "Version", "The latest state", none, NULL, NULL, 0},
                           file = {LAB_FIELD_FILE, "", "Model file", "A .nmz file", NULL, NULL, NULL, 0};
    x->app = app;
    x->page = page;
    x->way = head;
    lab_num(head, "gap", nodis_window_theme(app->win)->spacing[2]);
    lab_entry_build(&x->model, fields, &model, app->win, on_model, x);
    lab_entry_build(&x->version, fields, &version, app->win, on_version, x);
    lab_entry_build(&x->file, fields, &file, app->win, on_file, x);
    x->models.dropdown = x->model.control;
    x->versions.dropdown = x->version.control;
    arrange(x);
    show_model(x);
}

static void free_entry(lab_entry *e) {
    lab_entry_free(e);
    if (!nodis_node_parent(e->view)) nodis_node_free(e->view);
}

void lab_subject_free(lab_subject *x) {
    free(x->refusal);
    x->refusal = NULL;
    free_entry(&x->model);
    free_entry(&x->version);
    free_entry(&x->file);
    lab_chooser_free(&x->models);
    lab_chooser_free(&x->versions);
    lab_command_free(&x->datasets);
}

/* ---------------------------------------------------------------- showing */

int lab_subject_is_other(const lab_subject *x, const lab_status *s) {
    return strcmp(x->profile, s->profile) || x->is_local != s->local ||
           (s->connection == LAB_CONNECTION_CONNECTED && strcmp(x->project, s->role_project));
}

void lab_subject_forget(lab_subject *x, const lab_status *s) {
    int was_local = x->is_local;
    snprintf(x->profile, sizeof x->profile, "%s", s->profile);
    snprintf(x->project, sizeof x->project, "%s", s->role_project);
    x->is_local = s->local;
    x->chosen[0] = x->current[0] = '\0';
    x->knows_model = x->knows_datasets = 0;
    free(x->refusal);
    x->refusal = NULL;
    lab_command_free(&x->datasets);
    if (was_local != x->is_local) arrange(x);
    show_model(x);
}

void lab_subject_choose(lab_subject *x, const char *model) {
    if (!*model) return;
    if (x->is_local) lab_entry_set(&x->file, model, "");
    else snprintf(x->chosen, sizeof x->chosen, "%s", model);
}
