/* model.c — all about one model, or one saved version of it: what the server tells, as `show`, `models list` and
 * `status` of the neuromz program print it, and what that program can do with a model on a server. The way back stays
 * at the top; under it scroll the model's name with its facts and its actions, a tab for each of its layers, versions,
 * jobs and settings, and what else is known. What the user may not do is not offered, and a refusal is said. */
#include "model.h"

#include "app.h"
#include "backend/rights.h"
#include "backend/states.h"
#include "backend/text.h"
#include "format.h"
#include "jobcells.h"
#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TITLE_MIN_WIDTH 240
#define DETAILS_WIDTH 560
#define OUTCOME_MIN_WIDTH 200

static const nodis_theme *theme_of(const lab_model_view *v) { return nodis_window_theme(v->app->win); }

/* It is a file of this computer: only a server has versions, jobs and rights. */
static int is_file(const lab_model_view *v) { return v->app->status && v->app->status->local; }

static int is_version(const lab_model_view *v) { return !is_file(v) && strchr(v->name, '@') != NULL; }

/* what is known of the open model; NULL: nothing yet, or the server does not show it */
static const lab_model *known(const lab_model_view *v) {
    const lab_status *s = v->app->status;
    const lab_model *m = s && s->connection == LAB_CONNECTION_CONNECTED ? s->model : NULL;
    return m && v->name[0] && !strcmp(m->name, v->name) && !m->error ? m : NULL;
}

/* its versions, for their table */
static const lab_details *known_versions(void *page) {
    lab_model_view *v = page;
    const lab_model *m = known(v);
    if (!m) return NULL;
    snprintf(v->list.name, sizeof v->list.name, "%s", v->app->status->role_project);
    snprintf(v->list.role, sizeof v->list.role, "%s", v->app->status->role);
    v->list.models = m->versions;
    v->list.model_count = m->version_count;
    return &v->list;
}

/* ----------------------------------------------------- what the user may do */

/* the model and all its versions, which some changes are about */
static int may_change_all(const lab_model_view *v, const lab_model *m) {
    const lab_status *s = v->app->status;
    size_t i;
    if (!lab_may_change(s, s->role, m->about.owner)) return 0;
    for (i = 0; i < m->version_count; i++)
        if (!lab_may_change(s, s->role, m->versions[i].owner)) return 0;
    return 1;
}

static int may_change(const lab_model_view *v) {
    const lab_model *m = known(v);
    const lab_status *s = v->app->status;
    /* (a version stays as it is) */
    return m && !is_version(v) && (is_file(v) || lab_may_change(s, s->role, m->about.owner));
}

static int may(const lab_model_view *v, lab_model_action a) {
    const lab_model *m = known(v);
    const lab_status *s = v->app->status;
    int is_loaded = m && !strcmp(s->loaded, v->name);
    if (m && a == LAB_MODEL_RUN) return 1; /* (who can see it) */
    if (m && a == LAB_MODEL_TRAIN) return is_file(v) || lab_may_add(s->role); /* (a copy, if it is another user's) */
    if (m && is_file(v)) return a == LAB_MODEL_COPY || a == LAB_MODEL_GROW || a == LAB_MODEL_REINIT;
    if (!m) return 0;
    if (m->is_partial && a == LAB_MODEL_GROW) return 0; /* (its dialog needs the structure: it comes next) */
    switch (a) {
    case LAB_MODEL_LOAD: return !is_loaded;
    case LAB_MODEL_UNLOAD: return is_loaded;
    case LAB_MODEL_COPY:
    case LAB_MODEL_GROW: return lab_may_add(s->role); /* (it may become a new model) */
    case LAB_MODEL_RENAME: return !is_version(v) && may_change_all(v, m);
    case LAB_MODEL_REINIT: return may_change(v);
    case LAB_MODEL_DELETE_LATEST: return m->version_count && may_change(v);
    case LAB_MODEL_DELETE: return may_change_all(v, m);
    case LAB_MODEL_DELETE_DATA: /* (the datasets that trained it, and those it was validated on: the server says which,
                                 * and refuses one that is not the user's to delete) */
        return !is_version(v) && s->can_delete_data && lab_may_add(s->role);
    default: return 1; /* (who sees a model may download it) */
    }
}

/* One change at a time, and none before the model is known. */
static void allow_changes(void *page, int allowed) {
    lab_model_view *v = page;
    int i;
    for (i = 0; i < LAB_MODEL_ACTION_COUNT; i++) lab_enable(v->actions[i], allowed);
    lab_items_enable(&v->versions, allowed);
    lab_colls_enable(&v->colls, allowed);
}

/* ------------------------------------------------------------ the changes */

static void on_changed(const char *error, void *user) {
    lab_model_view *v = user;
    char text[300 + LAB_NAME_SIZE];
    switch (v->doing) {
    case LAB_CHANGE_LOAD: snprintf(text, sizeof text, "%s is the loaded model now", v->name); break;
    case LAB_CHANGE_UNLOAD: snprintf(text, sizeof text, "No model is loaded now"); break;
    default: snprintf(text, sizeof text, "%s is deleted", v->name); break;
    }
    lab_changer_end(&v->changer, error, text);
}

static void change(lab_model_view *v, lab_change_kind kind) {
    lab_change c = {LAB_CHANGE_LOAD, NULL, "", "", 0, 0, NULL};
    const char *what = kind == LAB_CHANGE_LOAD ? "Loading…" : "Unloading…";
    c.kind = v->doing = kind;
    c.name = v->name;
    lab_changer_start(&v->changer, what, &c, 1, on_changed, v);
}

/* the version that a delete of the latest state of `model` goes on from, as the server said it; 0: it did not */
static int from_version(const lab_deletion *d, const char *model, char *out, size_t n) {
    const char *at = d->restored ? d->restored : "";
    size_t k = strlen(model);
    for (; *at; at += strcspn(at, "\n") + (at[strcspn(at, "\n")] != '\0'))
        if (!strncmp(at, model, k) && at[k] == ' ') {
            snprintf(out, n, "%.*s", (int)strcspn(at + k + 1, "\n"), at + k + 1);
            return *out != '\0';
        }
    return 0;
}

/* A delete has ended: the server's list was shown first, with what it really frees (round 5e). */
static void on_deleted(void *user, const char *error, const lab_deletion *d) {
    lab_model_view *v = user;
    char *text = NULL, freed[64], version[2 * LAB_NAME_SIZE]; /* (whole) */
    lab_deleting_freed(d, freed, sizeof freed);
    if (v->doing == LAB_CHANGE_DELETE_LATEST && from_version(d, v->name, version, sizeof version))
        lab_say(&text, "The latest state of %s is deleted: it goes on from %s, its newest version%s", v->name, version,
                freed); /* (round 6a: the server's choice, named) */
    else if (v->doing == LAB_CHANGE_DELETE_LATEST)
        lab_say(&text, "The latest state of %s is deleted: it is what its newest version was%s", v->name, freed);
    else if (v->doing == LAB_CHANGE_DELETE_DATA)
        lab_say(&text, "The data of %s is deleted%s", v->name, freed);
    else lab_say(&text, "%s is deleted%s", v->name, freed);
    if (lab_changer_end(&v->changer, error, lab_or_none(text)) && !error && v->doing == LAB_CHANGE_DELETE_MODEL)
        lab_models_page_close(&v->app->models, lab_or_none(text));
    free(text);
}

static void ask_to_delete(lab_model_view *v, lab_model_action a) {
    char *what = NULL; /* (whole) */
    if (a == LAB_MODEL_DELETE_LATEST) v->doing = LAB_CHANGE_DELETE_LATEST, lab_say(&what, "the latest state of %s", v->name);
    else if (a == LAB_MODEL_DELETE_DATA) v->doing = LAB_CHANGE_DELETE_DATA, lab_say(&what, "the data of %s", v->name);
    else if (is_version(v)) v->doing = LAB_CHANGE_DELETE_MODEL, lab_say(&what, "the version %s", v->name);
    else v->doing = LAB_CHANGE_DELETE_MODEL, lab_say(&what, "the model %s", v->name);
    lab_deleting_start(&v->deleting, &v->changer, v->doing, v->name, "", lab_or_none(what), on_deleted, v);
    free(what);
}

/* A dialog has done what it is for. */
static void on_form_done(void *user, const char *text) {
    lab_model_view *v = user;
    if (v->target.action == LAB_MODEL_RENAME) lab_models_page_open(&v->app->models, v->target.other);
    lab_changer_end(&v->changer, NULL, text);
}

static void open_form(lab_model_view *v, lab_model_action a) {
    lab_model_target *x = &v->target;
    x->app = v->app;
    lab_held_set(&x->name, v->name);
    x->may_change = may_change(v);
    x->is_file = is_file(v);
    lab_held_set(&x->project, x->is_file ? lab_or_none(v->app->models.folder) : "");
    x->goes_when_loaded = known(v)->about.goes_when_loaded;
    x->done = on_form_done;
    x->user = v;
    lab_model_form_open(x, a);
}

/* Go to the page that runs or trains it. */
static void use(const lab_model_view *v, lab_model_action a) {
    char *path = NULL; /* (whole: a path has any length) */
    if (is_file(v) ? lab_say(&path, "%s/%s.nmz", lab_or_none(v->app->models.folder), v->name)
                   : lab_say(&path, "%s", v->name))
        return;
    if (a == LAB_MODEL_RUN) lab_app_open_run(v->app, path);
    else lab_app_open_train(v->app, path);
    free(path);
}

static void on_action(nodis_event *ev, void *user) {
    lab_model_view *v = user;
    lab_model_action a = 0;
    while (a < LAB_MODEL_ACTION_COUNT && v->actions[a] != ev->current) a++;
    if (v->changer.waiting || a == LAB_MODEL_ACTION_COUNT || !known(v)) return;
    if (a == LAB_MODEL_LOAD) change(v, LAB_CHANGE_LOAD);
    else if (a == LAB_MODEL_UNLOAD) change(v, LAB_CHANGE_UNLOAD);
    else if (a == LAB_MODEL_RUN || a == LAB_MODEL_TRAIN) use(v, a);
    else if (a == LAB_MODEL_DELETE || a == LAB_MODEL_DELETE_LATEST || a == LAB_MODEL_DELETE_DATA) ask_to_delete(v, a);
    else open_form(v, a);
}

static void on_back(nodis_event *ev, void *user) {
    lab_model_view *v = user;
    (void)ev;
    lab_models_page_close(&v->app->models, "");
}

static void on_monitor(nodis_event *ev, void *user) {
    const lab_model_view *v = user;
    lab_jobs_wanted w = {0};
    (void)ev;
    snprintf(w.model, sizeof w.model, "%s", v->name);
    lab_app_open_plan(v->app, &w);
}

static void on_to_model(nodis_event *ev, void *user) {
    lab_model_view *v = user;
    char name[sizeof v->name];
    (void)ev;
    snprintf(name, sizeof name, "%.*s", (int)strcspn(v->name, "@"), v->name);
    lab_models_page_open(&v->app->models, name);
}

/* -------------------------------------------------------------- a setting */

/* what may be typed; the others are numbers */
static const char *hint_of(const char *name) {
    static const struct {
        const char *name, *hint;
    } hints[] = {
        {"optimizer", "sgd, adam or adamw"},
        {"schedule", "constant, step, cosine, warmup-cosine or steps"},
        {"loss", "mse, ce, huber, gauss, bce, l1 or heads, as in the neuromz program"},
        {"decay-all", "on or off"},
        {"shuffle", "on or off"},
        {"carry", "on or off"},
        {"val", "The part of the rows to validate on, 0 to 1"},
        {"warmup", "A number of updates, or a percentage: 5%"},
        {"min-lr", "A number, or a percentage of the learning rate: 10%"},
        {"lr-steps", "EPOCH:RATE pairs with commas between them, or none"},
        {"normalize", "none, minmax or zscore: fitted again at the next training"},
        {"length", "How many characters or tokens it writes at most, or none"},
        {"temperature", "A number above 0, or none"},
        {"end", "The text that it stops at; \\n is a new line; none when it is empty"},
        {"chat-user", "The text before a user's message; \\n is a new line"},
        {"chat-agent", "The text before the model's answer; \\n is a new line"},
    };
    size_t i;
    for (i = 0; i < sizeof hints / sizeof hints[0]; i++)
        if (!strcmp(hints[i].name, name)) return hints[i].hint;
    return "A number";
}

static int check_nothing(lab_form *f, char **why) { /* (the server says what is wrong with a value) */
    (void)f, (void)why;
    return 0;
}

static void on_set(const char *error, void *user) {
    lab_form *f = user;
    lab_model_view *v = f->user;
    char text[64];
    snprintf(text, sizeof text, "%s is changed", v->setting);
    if (!error) lab_changer_end(&v->changer, NULL, text);
    lab_form_end(f, error);
}

static void set(lab_form *f) {
    lab_model_view *v = f->user;
    lab_change c = {LAB_CHANGE_SET, NULL, NULL, NULL, 0, 0, NULL};
    c.name = v->edited;
    c.other = v->setting;
    c.value = lab_form_value(f, 0);
    if (is_file(v)) c.project = lab_or_none(v->app->models.folder);
    lab_backend_change(f->app->backend, &c, on_set, f);
}

static void open_setting(void *user, size_t i, nodis_node *button) {
    static const lab_form_kind kind = {NULL, "Save", "Saving…", check_nothing, set, NULL};
    lab_model_view *v = user;
    const lab_fact *x = &known(v)->settings[i];
    lab_form *f = &v->app->form;
    (void)button;
    if (v->changer.waiting) return;
    snprintf(v->edited, sizeof v->edited, "%s", v->name);
    snprintf(v->setting, sizeof v->setting, "%s", x->name);
    snprintf(v->edit_title, sizeof v->edit_title, "Edit %s", x->name);
    v->edit = kind;
    v->edit.title = v->edit_title;
    lab_form_begin(f, v->app, &v->edit, v);
    lab_form_input(f, x->name, x->value);
    lab_form_say(f, hint_of(x->name));
    lab_form_show(f);
}

/* ------------------------------------------------------------- the tables */

enum { LAYER_NUMBER = 0, LAYER_TEXT, LAYER_PARAMS };
enum { SETTING_NAME = 0, SETTING_VALUE };

static const char *layer_name(void *user, size_t i) {
    lab_model_view *v = user;
    snprintf(v->number, sizeof v->number, "%d", (int)i);
    return v->number;
}

static void layer_cell(void *user, size_t i, int what, char *out, size_t n) {
    const lab_layer *x = &known(user)->layers[i];
    if (what == LAYER_NUMBER) snprintf(out, n, "%d", (int)i);
    else if (what == LAYER_TEXT) snprintf(out, n, "%s", lab_or_none(x->description));
    else lab_format_count(x->params, out, n);
}

static int layer_number(void *user, size_t i, int what, long long *out) {
    if (what == LAYER_TEXT) return 0;
    *out = what == LAYER_NUMBER ? (long long)i : known(user)->layers[i].params;
    return 1;
}

static const char *job_name(void *user, size_t i) { return known(user)->jobs[i].id; }

static void job_cell(void *user, size_t i, int what, char *out, size_t n) {
    lab_job_cell(&known(user)->jobs[i], what, out, n);
}

static int job_number(void *user, size_t i, int what, long long *out) {
    return lab_job_number(&known(user)->jobs[i], what, out);
}

static const char *job_state(void *user, size_t i, int what) {
    return what == LAB_JOB_STATE ? lab_job_state(&known(user)->jobs[i]) : NULL;
}

static void open_job(void *user, size_t i) {
    const lab_model_view *v = user;
    lab_app_open_job(v->app, known(v)->jobs[i].id);
}

static const char *setting_name(void *user, size_t i) { return known(user)->settings[i].name; }

static void setting_cell(void *user, size_t i, int what, char *out, size_t n) {
    const lab_fact *x = &known(user)->settings[i];
    snprintf(out, n, "%s", what == SETTING_NAME ? x->name : x->value[0] ? x->value : "-");
}

static int setting_number(void *user, size_t i, int what, long long *out) {
    (void)user, (void)i, (void)what, (void)out;
    return 0;
}

static int may_set(void *user, size_t i) {
    (void)i;
    return may_change(user);
}

static const lab_table_kind layers_kind = {
    "layer", "layers",
    {{"#", 56, 0, 0, 0, LAYER_NUMBER}, {"Layer", 200, 1, 0, 0, LAYER_TEXT}, {"Parameters", 130, 0, 1, 0, LAYER_PARAMS}},
    3, 0, 0, NULL, -1, layer_name, NULL, layer_cell, layer_number, NULL, NULL, NULL, NULL, NULL, NULL, NULL, 0, NULL};

static const lab_table_kind jobs_kind = {
    "job", "jobs",
    {{"Job", 64, 0, 0, 0, LAB_JOB_ID},
     {"Kind", 90, 0, 0, 500, LAB_JOB_TYPE},
     {"State", 100, 0, 0, 0, LAB_JOB_STATE},
     {"Progress", 130, 1, 0, 0, LAB_JOB_PROGRESS},
     {"Stage", 76, 0, 0, 850, LAB_JOB_STAGE},
     {"Data", 110, 1, 0, 410, LAB_JOB_DATASET},
     {"Saved version", 130, 0, 0, 770, LAB_JOB_VERSION},
     {"Created", 140, 0, 0, 640, LAB_JOB_CREATED}},
    8, 8, 0, NULL, -1, job_name, NULL, job_cell, job_number, NULL, NULL, open_job, NULL, NULL, NULL, NULL, 0,
    job_state};

static const lab_table_kind settings_kind = {
    "setting", "settings",
    {{"Setting", 140, 0, 0, 0, SETTING_NAME}, {"Value", 160, 1, 0, 0, SETTING_VALUE}},
    2, 2, 0, "Edit", -1, setting_name, NULL, setting_cell, setting_number, NULL, may_set, NULL, open_setting,
    NULL, NULL, NULL, 0, NULL};

/* ------------------------------------------------------------ what it says */

/* "loss 0.1234 · val loss 0.2345"; "": not known */
static void format_losses(const lab_stored *x, char *out, size_t n) {
    size_t used = 0;
    *out = '\0';
    if (!isnan(x->loss)) used = (size_t)snprintf(out, n, "loss %.6g", x->loss);
    if (!isnan(x->val)) snprintf(out + used, n - used, "%sval loss %.6g", used ? " · " : "", x->val);
}

static void show_hero(lab_model_view *v, const lab_model *m) {
    const lab_stored *x = &m->about;
    char params[32], size[48], total[48], all[120] = "", losses[80], when[48];
    char text[600 + 2 * LAB_NAME_SIZE]; /* (made by, and the owner) */
    long long bytes = x->size;
    size_t i;
    for (i = 0; i < m->version_count; i++) bytes += m->versions[i].size;
    lab_clear(v->hero.marks);
    if (!strcmp(v->app->status->loaded, v->name)) lab_mark(v->hero.marks, "loaded", theme_of(v));
    if (x->is_weights_only) lab_mark(v->hero.marks, "weights only", theme_of(v)); /* (round 5e) */
    lab_format_count(x->params, params, sizeof params);
    lab_format_bytes(x->size, size, sizeof size);
    lab_format_bytes(bytes, total, sizeof total);
    lab_format_time(x->changed, when, sizeof when);
    format_losses(x, losses, sizeof losses);
    if (m->version_count)
        snprintf(all, sizeof all, " (%s with its %d version%s)", total, (int)m->version_count,
                 m->version_count == 1 ? "" : "s");
    if (is_file(v))
        snprintf(text, sizeof text, "%s parameter%s · %s · changed %s", params, x->params == 1 ? "" : "s", size, when);
    else snprintf(text, sizeof text, "%s parameter%s · %s%s%s%s · made by %s · owner %s · changed %s", params,
                  x->params == 1 ? "" : "s", size, all, losses[0] ? " · " : "", losses,
                  x->made_by[0] ? x->made_by : "no job", x->owner, when);
    if (x->model_kind[0]) { /* (round 6a: model-summary) "text model · context 128 · ..." */
        char kind[200 + sizeof text], context[32];
        lab_format_count(x->context, context, sizeof context);
        snprintf(kind, sizeof kind, "%s model%s%s · %s", x->model_kind, x->context > 0 ? " · context " : "",
                 x->context > 0 ? context : "", text);
        lab_str(v->hero.facts, "text", kind);
        return;
    }
    lab_str(v->hero.facts, "text", text);
}

static void show_details(lab_model_view *v, const lab_model *m) {
    const nodis_theme *t = theme_of(v);
    const lab_stored *x = &m->about;
    char text[120];
    size_t i;
    lab_clear(v->lines);
    for (i = 0; i < m->fact_count; i++) lab_line(v->lines, m->facts[i].name, m->facts[i].value, t);
    if (!is_file(v)) {
        lab_line(v->lines, "Kept", !strcmp(x->kind, "client") ? "until it is downloaded" : "on the server", t);
        if (x->is_weights_only) /* (an older version: the server keeps its weights only, weights-only-versions) */
            lab_line(v->lines, "Optimizer's state", "not kept: it runs, is tested and copied as before; a training from "
                                                    "it starts the optimizer's state from zero", t);
        snprintf(text, sizeof text, "%lld", x->version);
        lab_line(v->lines, "Changes", text, t);
    }
    lab_format_time(x->created, text, sizeof text);
    lab_line(v->lines, "Created", text, t);
    lab_format_time(x->expires, text, sizeof text);
    if (x->expires) lab_line(v->lines, "Deleted", text, t);
}

static void hold_tables(lab_model_view *v) {
    lab_table_hold(&v->layers);
    lab_table_hold(&v->jobs);
    lab_table_hold(&v->settings);
    lab_table_hold(&v->versions.table);
}

/* The tab that is in front; the others are shown when they are chosen. */
static void show_tabs(lab_model_view *v) {
    const lab_model *m = known(v);
    nodis_node *n = nodis_node_first_child(v->tabs);
    int64_t selected = 0;
    hold_tables(v);
    if (!m) return;
    lab_table_title(v->tab[LAB_MODEL_VERSIONS], "Versions", m->version_count);
    if (m->is_partial) { /* (what the list of models tells: the rest comes with the next status) */
        lab_str(v->tab[LAB_MODEL_LAYERS], "title", "Layers");
        lab_str(v->tab[LAB_MODEL_JOBS], "title", "Jobs");
        lab_str(v->tab[LAB_MODEL_SETTINGS], "title", "Settings");
    } else {
        lab_table_title(v->tab[LAB_MODEL_LAYERS], "Layers", m->layer_count);
        lab_table_title(v->tab[LAB_MODEL_JOBS], "Jobs", m->job_count);
        lab_table_title(v->tab[LAB_MODEL_SETTINGS], "Settings", m->setting_count);
    }
    nodis_node_get_int(v->tabs, "selected", &selected);
    while (selected-- > 0) n = nodis_node_next_sibling(n);
    if (n == v->tab[LAB_MODEL_VERSIONS]) lab_items_show(&v->versions);
    else if (m->is_partial) return;
    else if (n == v->tab[LAB_MODEL_LAYERS]) lab_table_show(&v->layers, m->layer_count);
    else if (n == v->tab[LAB_MODEL_JOBS]) lab_table_show(&v->jobs, m->job_count);
    else if (n == v->tab[LAB_MODEL_TOKENIZE]) lab_vocab_show_units(&v->units);
    else if (n == v->tab[LAB_MODEL_PREDICT]) lab_vocab_show_predict(&v->units, m);
    else if (n == v->tab[LAB_MODEL_BUILD]) lab_build_show(&v->build);
    else if (n == v->tab[LAB_MODEL_VOCABULARY]) lab_vocab_show_vocabulary(&v->units);
    else if (n == v->tab[LAB_MODEL_NETWORK]) lab_net_show(&v->net);
    else if (n == v->tab[LAB_MODEL_COLLECTIONS]) lab_colls_show(&v->colls, v->app->status, "");
    else lab_table_show(&v->settings, m->setting_count);
}

static void on_tab(nodis_event *ev, void *user) {
    (void)ev;
    show_tabs(user);
}

/* --------------------------------------------------------------- building */

static void build_bar(lab_model_view *v, const nodis_theme *t) {
    nodis_node *head = lab_page_head(v->view, t);
    v->way = lab_row(head, "way");
    lab_check(nodis_node_set_bool(v->way, "flex_wrap", 1)); /* (names can be long) */
    lab_num(v->way, "gap", t->spacing[2]);
    lab_changer_build(&v->changer, head, OUTCOME_MIN_WIDTH, t);
}

static void build_actions(lab_model_view *v, const nodis_theme *t) {
    static const char *const names[LAB_MODEL_ACTION_COUNT] = {
        [LAB_MODEL_LOAD] = "Load",           [LAB_MODEL_UNLOAD] = "Unload",
        [LAB_MODEL_RUN] = "Run",             [LAB_MODEL_TRAIN] = "Train",
        [LAB_MODEL_COPY] = "Copy…",          [LAB_MODEL_GROW] = "Grow…",
        [LAB_MODEL_RENAME] = "Rename…",      [LAB_MODEL_REINIT] = "Reinitialize…",
        [LAB_MODEL_DOWNLOAD] = "Download…",  [LAB_MODEL_DELETE_DATA] = "Delete its data…",
        [LAB_MODEL_DELETE_LATEST] = "Delete latest…", [LAB_MODEL_DELETE] = "Delete…",
    };
    int i;
    v->monitor = lab_quiet_button(v->hero.buttons, "Open monitor");
    lab_on_click(v->monitor, on_monitor, v);
    lab_detach(v->monitor);
    for (i = 0; i < LAB_MODEL_ACTION_COUNT; i++) {
        int deletes = i == LAB_MODEL_DELETE || i == LAB_MODEL_DELETE_LATEST || i == LAB_MODEL_DELETE_DATA;
        nodis_node *n = v->actions[i] = lab_node(v->hero.buttons, "button");
        lab_str(n, "text", names[i]);
        lab_str(n, "variant", i == LAB_MODEL_LOAD ? "primary" : deletes ? "danger" : "secondary");
        lab_num(n, "padding_left", t->spacing[3]); /* (there are many) */
        lab_num(n, "padding_right", t->spacing[3]);
        lab_on_click(n, on_action, v);
        lab_detach(n);
    }
    lab_str(v->actions[LAB_MODEL_DOWNLOAD], "tooltip", "To send the model elsewhere");
    lab_str(v->actions[LAB_MODEL_DELETE_DATA], "tooltip", "The datasets that trained it, and those it was validated on: "
                                                         "one that another model used too stays for that one");
}

static void build_tabs(lab_model_view *v) {
    nodis_window *win = v->app->win;
    int i;
    v->tabs = lab_node(v->known, "tabs");
    for (i = 0; i < LAB_MODEL_TAB_COUNT; i++) v->tab[i] = lab_node(v->tabs, "tab");
    lab_table_build(&v->layers, win, v->tab[LAB_MODEL_LAYERS], &layers_kind, v);
    lab_items_build(&v->versions, LAB_ITEMS_VERSIONS, &v->changer, v->tab[LAB_MODEL_VERSIONS]);
    lab_table_build(&v->jobs, win, v->tab[LAB_MODEL_JOBS], &jobs_kind, v);
    lab_table_build(&v->settings, win, v->tab[LAB_MODEL_SETTINGS], &settings_kind, v);
    lab_str(v->tab[LAB_MODEL_TOKENIZE], "title", "Tokenize");
    lab_str(v->tab[LAB_MODEL_PREDICT], "title", "Predict");
    lab_str(v->tab[LAB_MODEL_BUILD], "title", "Build");
    lab_str(v->tab[LAB_MODEL_VOCABULARY], "title", "Vocabulary");
    lab_vocab_build(&v->units, v->app, &v->changer, v->tab[LAB_MODEL_TOKENIZE], v->tab[LAB_MODEL_PREDICT],
                    v->tab[LAB_MODEL_VOCABULARY], nodis_window_theme(win));
    lab_build_build(&v->build, v->app, &v->changer, v->tab[LAB_MODEL_BUILD], nodis_window_theme(win));
    lab_str(v->tab[LAB_MODEL_NETWORK], "title", "Network");
    lab_colls_build(&v->colls, v->app, &v->changer, v->tab[LAB_MODEL_COLLECTIONS], nodis_window_theme(win));
    lab_detach(v->tab[LAB_MODEL_COLLECTIONS]);
    lab_net_build(&v->net, v->app, &v->changer, v->tab[LAB_MODEL_NETWORK], v->scroll, nodis_window_theme(win));
    lab_detach(v->tab[LAB_MODEL_NETWORK]);
    lab_detach(v->tab[LAB_MODEL_TOKENIZE]);
    lab_detach(v->tab[LAB_MODEL_PREDICT]);
    lab_detach(v->tab[LAB_MODEL_BUILD]);
    lab_detach(v->tab[LAB_MODEL_VOCABULARY]);
    lab_check(nodis_node_add_handler(v->tabs, NODIS_EVENT_TYPE_CHANGE, on_tab, v));
}

void lab_model_view_build(lab_model_view *v, struct lab_app *app, const nodis_theme *t) {
    v->app = app;
    v->changer.app = app;
    v->changer.page = v;
    v->changer.about = v->name;
    v->changer.known = known_versions;
    v->changer.allow = allow_changes;
    lab_check(nodis_node_create(&v->view, "model"));
    lab_num(v->view, "grow", 1);
    build_bar(v, t);
    v->scroll = lab_node(v->view, "scroll");
    lab_num(v->scroll, "grow", 1);
    v->content = lab_page_content(v->scroll, t);
    lab_hero_build(&v->hero, v->content, TITLE_MIN_WIDTH, t);
    build_actions(v, t);
    v->known = lab_node(v->content, "known");
    lab_num(v->known, "gap", t->spacing[4]);
    v->filling = lab_loading("Loading its layers, settings and jobs", t);
    build_tabs(v);
    v->choices = lab_node(v->known, "collapsible");
    lab_str(v->choices, "title", "Why it is made so: each choice");
    v->reasons = lab_paragraph(v->choices, "", t->text);
    lab_str(v->reasons, "font_family", "mono");
    lab_num(v->reasons, "font_size", t->font_small);
    lab_detach(v->choices);
    v->details = lab_node(v->known, "collapsible");
    lab_str(v->details, "title", "Details");
    v->lines = lab_node(v->details, "lines");
    lab_num(v->lines, "max_width", DETAILS_WIDTH);
    lab_num(v->lines, "gap", t->spacing[2]);
    lab_detach(v->known);
    v->loading = lab_loading("Loading the model", t);
}

void lab_model_view_free(lab_model_view *v) {
    int i;
    lab_model_target_free(&v->target);
    lab_model_target_free(&v->target); /* (its texts too, and the last download's path) */
    lab_deleting_free(&v->deleting);
    nodis_node_free(v->monitor);
    for (i = 0; i < LAB_MODEL_ACTION_COUNT; i++) nodis_node_free(v->actions[i]);
    lab_table_free(&v->layers);
    lab_table_free(&v->jobs);
    lab_table_free(&v->settings);
    lab_items_free(&v->versions);
    lab_vocab_free(&v->units);
    lab_build_free(&v->build);
    lab_net_free(&v->net);
    if (!nodis_node_parent(v->tab[LAB_MODEL_NETWORK])) nodis_node_free(v->tab[LAB_MODEL_NETWORK]);
    lab_colls_free(&v->colls);
    if (!nodis_node_parent(v->tab[LAB_MODEL_COLLECTIONS])) nodis_node_free(v->tab[LAB_MODEL_COLLECTIONS]);
    if (!nodis_node_parent(v->tab[LAB_MODEL_TOKENIZE])) nodis_node_free(v->tab[LAB_MODEL_TOKENIZE]);
    if (!nodis_node_parent(v->tab[LAB_MODEL_BUILD])) nodis_node_free(v->tab[LAB_MODEL_BUILD]);
    if (!nodis_node_parent(v->tab[LAB_MODEL_PREDICT])) nodis_node_free(v->tab[LAB_MODEL_PREDICT]);
    if (!nodis_node_parent(v->tab[LAB_MODEL_VOCABULARY])) nodis_node_free(v->tab[LAB_MODEL_VOCABULARY]);
    if (!nodis_node_parent(v->tab[LAB_MODEL_VERSIONS])) nodis_node_free(v->tab[LAB_MODEL_VERSIONS]);
    if (!nodis_node_parent(v->tab[LAB_MODEL_JOBS])) nodis_node_free(v->tab[LAB_MODEL_JOBS]);
    if (!nodis_node_parent(v->choices)) nodis_node_free(v->choices);
    nodis_node_free(v->known);
    nodis_node_free(v->loading);
    if (!nodis_node_parent(v->filling)) nodis_node_free(v->filling);
    lab_changer_free(&v->changer);
    nodis_node_free(v->view);
}

/* ---------------------------------------------------------------- showing */

/* there is something for the monitor to show: a job that has not ended, or a plan */
static int has_plan(const lab_model_view *v) {
    const lab_model *m = known(v);
    size_t i;
    for (i = 0; m && !is_version(v) && i < m->job_count; i++)
        if (m->jobs[i].stage || !lab_job_has_ended(m->jobs[i].state)) return 1;
    return 0;
}

static void place_actions(lab_model_view *v) {
    nodis_node *next = NULL;
    int i;
    for (i = LAB_MODEL_ACTION_COUNT - 1; i >= 0; i--) {
        lab_place(v->hero.buttons, v->actions[i], next, may(v, (lab_model_action)i));
        if (nodis_node_parent(v->actions[i])) next = v->actions[i];
    }
    lab_place(v->hero.buttons, v->monitor, next, has_plan(v));
}

/* n while it is in the tabs, else the next one (NULL: none; lab_place appends then) */
static nodis_node *there(nodis_node *n, nodis_node *next) {
    return nodis_node_parent(n) ? n : next && nodis_node_parent(next) ? next : NULL;
}

void lab_model_view_show(lab_model_view *v, const lab_status *s) {
    const lab_model *m = known(v);
    int is_told = s->model && !strcmp(s->model->name, v->name); /* (not while the page is not in front) */
    lab_changer_show(&v->changer, s);
    if (m) { /* (round 6a) the tabs of a text model's units: the last ones, so the others keep their places */
        nodis_node *predict = v->tab[LAB_MODEL_PREDICT], *vocabulary = v->tab[LAB_MODEL_VOCABULARY];
        nodis_node *build = v->tab[LAB_MODEL_BUILD]; /* (round 6b: after Predict) */
        nodis_node *tokenize = v->tab[LAB_MODEL_TOKENIZE];
        nodis_node *colls = v->tab[LAB_MODEL_COLLECTIONS]; /* (round 6d: the last) */
        /* (placed from the last one on, each before the first of those after it that is there: round 6d, a tab that
         * came with the others at once was appended after Collections) */
        if (is_file(v)) lab_colls_open_folder(&v->colls, lab_or_none(v->app->models.folder), v->name);
        lab_place(v->tabs, colls, NULL, is_file(v) && !m->is_partial && m->traits.has_units);
        lab_place(v->tabs, vocabulary, there(colls, NULL), lab_vocab_may_review(s, m));
        lab_place(v->tabs, build, there(vocabulary, colls), lab_build_may(s, m));
        lab_place(v->tabs, predict, there(build, there(vocabulary, colls)), lab_vocab_may_predict(s, m));
        lab_place(v->tabs, tokenize, there(predict, there(build, there(vocabulary, colls))),
                  lab_vocab_may_tokenize(s, m));
        lab_build_know(&v->build, m);
        /* (round 6c) after Settings, before a text model's tabs */
        lab_place(v->tabs, v->tab[LAB_MODEL_NETWORK],
                  there(tokenize, there(predict, there(build, there(vocabulary, colls)))), lab_net_may(s, m));
        lab_net_know(&v->net, m);
    }
    show_tabs(v);
    if (s->connection != LAB_CONNECTION_CONNECTED || !v->name[0] || !is_told) return;
    lab_detach(v->loading);
    lab_place(v->content, v->known, NULL, m != NULL);
    lab_place(v->known, v->filling, v->tabs, m && m->is_partial);
    place_actions(v);
    if (m) {
        show_hero(v, m);
        show_details(v, m);
    }
    if (m && v->is_refused) lab_changer_say(&v->changer, "", theme_of(v)->text_muted);
    if (!m) lab_changer_say(&v->changer, lab_or_none(s->model->error), theme_of(v)->danger_text);
    v->is_refused = !m;
    lab_changer_allow(&v->changer);
}

static nodis_node *add_step(lab_model_view *v, const char *text, nodis_handler_fn fn) {
    nodis_node *n = lab_step(v->way, text, theme_of(v));
    lab_on_click(n, fn, v);
    return n;
}

/* "Models › xor", or for a version "Models › xor › @best" */
static void show_way(lab_model_view *v) {
    char name[sizeof v->name];
    size_t n = strcspn(v->name, "@");
    snprintf(name, sizeof name, "%.*s", (int)n, v->name);
    lab_clear(v->way);
    v->back = add_step(v, lab_page_title(LAB_PAGE_MODELS), on_back);
    v->to_model = is_version(v) ? add_step(v, name, on_to_model) : NULL;
    lab_wrap(lab_label(v->way, is_version(v) ? v->name + n : v->name));
}

void lab_model_view_explain(lab_model_view *v, const char *lines) {
    lab_str(v->reasons, "text", lines);
    lab_check(nodis_node_clear_state(v->choices, NODIS_STATE_OPEN));
    lab_place(v->known, v->choices, v->details, *lines != '\0');
}

void lab_model_view_open(lab_model_view *v, const char *name) {
    int i;
    lab_num(v->scroll, "offset_y", 0);
    lab_detach(v->choices);
    if (!strcmp(name, v->name)) return;
    snprintf(v->name, sizeof v->name, "%s", name);
    lab_str(v->hero.title, "text", name);
    lab_str(v->hero.facts, "text", "");
    lab_clear(v->hero.marks);
    show_way(v);
    lab_table_reset(&v->layers);
    lab_table_reset(&v->jobs);
    lab_table_reset(&v->settings);
    lab_table_reset(&v->versions.table);
    lab_place(v->tabs, v->tab[LAB_MODEL_JOBS], v->tab[LAB_MODEL_SETTINGS], !is_file(v));
    lab_place(v->tabs, v->tab[LAB_MODEL_VERSIONS], v->tab[LAB_MODEL_JOBS], !is_file(v) && !is_version(v));
    lab_detach(v->tab[LAB_MODEL_TOKENIZE]);
    lab_detach(v->tab[LAB_MODEL_PREDICT]);
    lab_detach(v->tab[LAB_MODEL_BUILD]);
    lab_detach(v->tab[LAB_MODEL_VOCABULARY]);
    lab_detach(v->tab[LAB_MODEL_NETWORK]);
    lab_detach(v->tab[LAB_MODEL_COLLECTIONS]);
    if (is_file(v) && name[0]) lab_colls_open_folder(&v->colls, lab_or_none(v->app->models.folder), name);
    lab_vocab_open(&v->units, name, is_version(v));
    lab_build_open(&v->build, name);
    lab_net_open(&v->net, name, is_file(v));
    lab_check(nodis_node_set_int(v->tabs, "selected", 0));
    lab_check(nodis_node_clear_state(v->details, NODIS_STATE_OPEN));
    lab_detach(v->known);
    for (i = 0; i < LAB_MODEL_ACTION_COUNT; i++) lab_detach(v->actions[i]);
    lab_detach(v->monitor);
    lab_place(v->content, v->loading, NULL, name[0] != '\0');
    v->is_refused = 0;
    lab_changer_say(&v->changer, "", theme_of(v)->text_muted);
    lab_changer_allow(&v->changer);
}
