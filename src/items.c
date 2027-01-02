/* items.c — a table of models, datasets, jobs or saved versions: what its cells say, and what a click does. */
#include "items.h"

#include "app.h"
#include "backend/rights.h"
#include "backend/states.h"
#include "dataset.h"
#include "format.h"
#include "jobcells.h"
#include "ui.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------- the things */

const lab_details *lab_items_known(const lab_items *x) { return x->changer->known(x->changer->page); }

int lab_item_is_job(lab_item_kind kind) {
    return kind == LAB_ITEMS_JOBS || kind == LAB_ITEMS_QUEUE || kind == LAB_ITEMS_JOB;
}

const char *lab_item_name(const lab_details *d, lab_item_kind kind, size_t i) {
    if (lab_item_is_job(kind)) return d->jobs[i].id;
    if (kind == LAB_ITEMS_BATCHES) return d->batches[i].id;
    if (kind == LAB_ITEMS_USERS) return d->users[i].name;
    if (kind == LAB_ITEMS_TOKENS) return d->tokens[i].id;
    if (kind == LAB_ITEMS_KEPT) return d->kept[i].id;
    if (kind == LAB_ITEMS_PROJECTS) return d->projects[i].name;
    return kind == LAB_ITEMS_DATASETS ? d->datasets[i].name : d->models[i].name;
}

const char *lab_item_owner(const lab_details *d, lab_item_kind kind, size_t i) {
    if (lab_item_is_job(kind)) return d->jobs[i].owner;
    if (kind == LAB_ITEMS_BATCHES) return d->batches[i].owner;
    if (kind == LAB_ITEMS_USERS) return d->users[i].name;
    if (kind == LAB_ITEMS_TOKENS) return d->tokens[i].user;
    if (kind == LAB_ITEMS_KEPT) return "";
    if (kind == LAB_ITEMS_PROJECTS) return d->projects[i].owner;
    return kind == LAB_ITEMS_DATASETS ? d->datasets[i].owner : d->models[i].owner;
}

const char *lab_item_role(const lab_details *d, lab_item_kind kind, size_t i) {
    if (kind == LAB_ITEMS_PROJECTS) return d->projects[i].role;
    return lab_item_is_job(kind) && d->jobs[i].role[0] ? d->jobs[i].role : d->role;
}

size_t lab_item_count(const lab_details *d, lab_item_kind kind) {
    if (kind == LAB_ITEMS_BATCHES) return d->batch_count;
    if (kind == LAB_ITEMS_USERS) return d->user_count;
    if (kind == LAB_ITEMS_TOKENS) return d->token_count;
    if (kind == LAB_ITEMS_KEPT) return d->kept_count;
    if (kind == LAB_ITEMS_PROJECTS) return d->project_count;
    return lab_item_is_job(kind) ? d->job_count : kind == LAB_ITEMS_DATASETS ? d->dataset_count : d->model_count;
}

static const char *name_at(void *user, size_t i) {
    const lab_items *x = user;
    return lab_item_name(lab_items_known(x), x->kind, i);
}

/* (one's own job, in a project that one only reads, while something can be done with it, and a batch of others; a user
 * or a token only then) */
static int may_select(void *user, size_t i) {
    const lab_items *x = user;
    const lab_details *d = lab_items_known(x);
    const lab_item_action *a = lab_item_actions(x->kind);
    int is_there = x->kind == LAB_ITEMS_USERS || x->kind == LAB_ITEMS_TOKENS || x->kind == LAB_ITEMS_PROJECTS;
    if (!is_there &&
        lab_may_change(x->changer->app->status, lab_item_role(d, x->kind, i), lab_item_owner(d, x->kind, i)))
        return 1;
    while (a->text && !(a->is_bulk && lab_item_fits(x, a, i))) a++;
    return (is_there || lab_item_is_job(x->kind) || x->kind == LAB_ITEMS_BATCHES) && a->text;
}

static int has_menu(void *user, size_t i) {
    const lab_items *x = user;
    const lab_item_action *a = lab_item_actions(x->kind);
    while (a->text && !lab_item_fits(x, a, i)) a++;
    return a->text != NULL;
}

/* -------------------------------------------------------------- the cells */

enum {
    MODEL_NAME = 0,
    MODEL_PARAMS,
    MODEL_VERSIONS,
    MODEL_SIZE,
    MODEL_TOTAL, /* with its versions */
    MODEL_LOSS,
    MODEL_VAL,
    MODEL_OWNER,
    MODEL_JOB,
    MODEL_CHANGED,
    MODEL_KIND,   /* (round 6a: model-summary) */
    MODEL_CONTEXT
};
enum { DATASET_NAME = 0, DATASET_FORMAT, DATASET_SIZE, DATASET_PARTS, DATASET_OWNER, DATASET_CREATED };

static int is_version(void *user, size_t i) { return lab_items_known(user)->models[i].is_version; }

/* the loaded model is this one, or a version of it */
static int is_loaded(const lab_items *x, const char *name) {
    const char *loaded = x->changer->app->status->loaded;
    size_t n = strlen(name);
    if (x->kind == LAB_ITEMS_MODELS) return 0; /* (the project may be another one) */
    return !strncmp(loaded, name, n) && (!loaded[n] || (loaded[n] == '@' && !strchr(name, '@')));
}

static void model_cell(void *user, size_t i, int what, char *out, size_t n) {
    const lab_stored *x = &lab_items_known(user)->models[i];
    switch (what) {
    case MODEL_NAME:
        snprintf(out, n, "%s%s%s", x->name, is_loaded(user, x->name) ? " · loaded" : "",
                 x->is_weights_only ? " · weights only" : ""); /* (round 5e: an older version without its optimizer's state) */
        break;
    case MODEL_PARAMS: lab_format_count(x->params, out, n); break;
    case MODEL_VERSIONS:
        if (x->versions) snprintf(out, n, "%zu version%s", x->versions, x->versions == 1 ? "" : "s");
        break;
    case MODEL_SIZE: lab_format_bytes(x->size, out, n); break;
    case MODEL_TOTAL:
        if (!x->is_version) lab_format_bytes(x->total, out, n);
        break;
    case MODEL_LOSS:
    case MODEL_VAL: lab_format_loss(what == MODEL_LOSS ? x->loss : x->val, out, n); break;
    case MODEL_OWNER: snprintf(out, n, "%s", x->owner); break;
    case MODEL_JOB: snprintf(out, n, "%s", x->made_by); break;
    case MODEL_KIND: snprintf(out, n, "%s", x->model_kind[0] ? x->model_kind : "-"); break;
    case MODEL_CONTEXT: /* (0: none, as `models list` says it) */
        if (x->context > 0) lab_format_count(x->context, out, n);
        else snprintf(out, n, "-");
        break;
    default: lab_format_time(x->changed, out, n); break;
    }
}

static int model_number(void *user, size_t i, int what, long long *out) {
    const lab_stored *x = &lab_items_known(user)->models[i];
    switch (what) {
    case MODEL_PARAMS: *out = x->params; return 1;
    case MODEL_VERSIONS: *out = (long long)x->versions; return 1;
    case MODEL_SIZE: *out = x->size; return 1;
    case MODEL_TOTAL: *out = x->total; return 1;
    case MODEL_LOSS: *out = lab_loss_place(x->loss); return 1;
    case MODEL_VAL: *out = lab_loss_place(x->val); return 1;
    case MODEL_CHANGED: *out = x->changed; return 1;
    case MODEL_CONTEXT: *out = x->context; return 1;
    default: return 0;
    }
}

static void dataset_cell(void *user, size_t i, int what, char *out, size_t n) {
    const lab_stored *x = &lab_items_known(user)->datasets[i];
    switch (what) {
    case DATASET_NAME: snprintf(out, n, "%s", x->name); break;
    case DATASET_FORMAT: snprintf(out, n, "%s", x->kind); break;
    case DATASET_SIZE: lab_format_bytes(x->size, out, n); break;
    case DATASET_PARTS: { /* (round 5e: split the old way, its parts are on the server's disk beside it) */
        char parts[48];
        *out = '\0';
        if (!x->parts) break;
        lab_format_bytes(x->parts_size, parts, sizeof parts);
        snprintf(out, n, "%lld, %s", x->parts, parts);
        break;
    }
    case DATASET_OWNER: snprintf(out, n, "%s", x->owner); break;
    default: lab_format_time(x->created, out, n); break;
    }
}

static int dataset_number(void *user, size_t i, int what, long long *out) {
    const lab_stored *x = &lab_items_known(user)->datasets[i];
    if (what == DATASET_SIZE) *out = x->size;
    if (what == DATASET_PARTS) *out = x->parts_size;
    if (what == DATASET_CREATED) *out = x->created;
    return what == DATASET_SIZE || what == DATASET_PARTS || what == DATASET_CREATED;
}

static void job_cell(void *user, size_t i, int what, char *out, size_t n) {
    lab_job_cell(&lab_items_known(user)->jobs[i], what, out, n);
}

static int job_number(void *user, size_t i, int what, long long *out) {
    return lab_job_number(&lab_items_known(user)->jobs[i], what, out);
}

static const char *job_state(void *user, size_t i, int what) {
    return what == LAB_JOB_STATE ? lab_job_state(&lab_items_known(user)->jobs[i]) : NULL;
}

enum { BATCH_ID = 0, BATCH_LABEL, BATCH_STATE, BATCH_JOBS, BATCH_DONE, BATCH_OWNER, BATCH_CREATED };

/* as `batch list` says it */
static void batch_cell(void *user, size_t i, int what, char *out, size_t n) {
    const lab_batch *b = &lab_items_known(user)->batches[i];
    char some[32], all[32];
    switch (what) {
    case BATCH_ID: snprintf(out, n, "%s", b->id); break;
    case BATCH_LABEL: snprintf(out, n, "%s", lab_or_none(b->label)); break; /* (one that fills it is asked again) */
    case BATCH_STATE: snprintf(out, n, "%s", b->state); break;
    case BATCH_JOBS: lab_batch_jobs(b, out, n); break;
    case BATCH_DONE:
        lab_format_count(b->done, some, sizeof some);
        lab_format_count(b->total, all, sizeof all);
        snprintf(out, n, "%s of %s%s", some, all, b->is_open ? "+" : "");
        break;
    case BATCH_OWNER: snprintf(out, n, "%s", b->owner); break;
    default: lab_format_time(b->created, out, n); break;
    }
}

static int batch_number(void *user, size_t i, int what, long long *out) {
    const lab_batch *b = &lab_items_known(user)->batches[i];
    switch (what) {
    case BATCH_ID: *out = atoll(b->id + 1); return 1;
    case BATCH_JOBS: *out = b->jobs; return 1;
    case BATCH_DONE: *out = b->done; return 1;
    case BATCH_CREATED: *out = b->created; return 1;
    default: return 0;
    }
}

static const char *batch_state(void *user, size_t i, int what) {
    return what == BATCH_STATE ? lab_items_known(user)->batches[i].state : NULL;
}

enum { USER_NAME = 0, USER_KIND, USER_LOGIN, USER_TOKENS, USER_PROJECT, USER_PROJECTS, USER_CREATED };

static void user_cell(void *user, size_t i, int what, char *out, size_t n) {
    const lab_user *u = &lab_items_known(user)->users[i];
    switch (what) {
    case USER_NAME: snprintf(out, n, "%s", u->name); break;
    case USER_KIND: snprintf(out, n, "%s", u->is_admin ? "admin" : ""); break;
    case USER_LOGIN: snprintf(out, n, "%s", u->has_password ? "password" : "tokens only"); break;
    case USER_TOKENS: lab_format_count(u->tokens, out, n); break;
    case USER_PROJECT: snprintf(out, n, "%s", u->project); break;
    case USER_PROJECTS: snprintf(out, n, "%s", u->projects); break;
    default: lab_format_time(u->created, out, n); break;
    }
}

static int user_number(void *user, size_t i, int what, long long *out) {
    const lab_user *u = &lab_items_known(user)->users[i];
    if (what == USER_TOKENS) *out = u->tokens;
    if (what == USER_CREATED) *out = u->created;
    return what == USER_TOKENS || what == USER_CREATED;
}

enum { TOKEN_ID = 0, TOKEN_SCOPE, TOKEN_KEY, TOKEN_EXPIRES, TOKEN_USED, TOKEN_CREATED };

static void token_cell(void *user, size_t i, int what, char *out, size_t n) {
    const lab_token *t = &lab_items_known(user)->tokens[i];
    switch (what) {
    case TOKEN_ID: snprintf(out, n, "%s", t->id); break;
    case TOKEN_SCOPE: snprintf(out, n, "%s", t->scope); break;
    case TOKEN_KEY: snprintf(out, n, "%s", t->key); break;
    case TOKEN_EXPIRES:
    case TOKEN_USED:
        if (what == TOKEN_EXPIRES ? t->expires : t->used)
            lab_format_time(what == TOKEN_EXPIRES ? t->expires : t->used, out, n);
        else snprintf(out, n, "never");
        break;
    default: lab_format_time(t->created, out, n); break;
    }
}

static int token_number(void *user, size_t i, int what, long long *out) {
    const lab_token *t = &lab_items_known(user)->tokens[i];
    if (what == TOKEN_EXPIRES) *out = t->expires ? t->expires : INT64_MAX;
    if (what == TOKEN_USED) *out = t->used;
    if (what == TOKEN_CREATED) *out = t->created;
    return what == TOKEN_EXPIRES || what == TOKEN_USED || what == TOKEN_CREATED;
}

enum { KEPT_NAME = 0, KEPT_KIND, KEPT_PROJECT, KEPT_SIZE };

static void kept_cell(void *user, size_t i, int what, char *out, size_t n) {
    const lab_kept *k = &lab_items_known(user)->kept[i];
    switch (what) {
    case KEPT_NAME: snprintf(out, n, "%s", k->name); break;
    case KEPT_KIND:
        snprintf(out, n, "%s", !strcmp(k->kind, "client_model") ? "model for a client"
                                : !strcmp(k->kind, "upload") ? "unfinished upload"
                                : !strcmp(k->kind, "import") ? "file of an import" : k->kind);
        break;
    case KEPT_PROJECT: snprintf(out, n, "%s", k->project); break;
    default: lab_format_bytes(k->size, out, n); break;
    }
}

static int kept_number(void *user, size_t i, int what, long long *out) {
    if (what == KEPT_SIZE) *out = lab_items_known(user)->kept[i].size;
    return what == KEPT_SIZE;
}

enum {
    PROJECT_NAME = 0,
    PROJECT_OWNER,
    PROJECT_ROLE,
    PROJECT_STORED,
    PROJECT_DESCRIPTION, /* (round 6a: project-info) */
    PROJECT_MODELS,
    PROJECT_DATASETS,
    PROJECT_REST,
    PROJECT_COLLECTIONS, /* (round 6d) */
    PROJECT_USED
};

/* (round 6a) bytes of its usage; -1: not known */
static long long project_part(const lab_project *p, int what) {
    if (!p->detail.is_known || (what == PROJECT_COLLECTIONS && !p->detail.has_collections)) return -1;
    if (what == PROJECT_COLLECTIONS) return p->detail.collections;
    return what == PROJECT_MODELS ? p->detail.models : what == PROJECT_DATASETS ? p->detail.datasets : p->detail.rest;
}

/* as `project list` says it: "music · current · your default" for the name */
static void project_cell(void *user, size_t i, int what, char *out, size_t n) {
    const lab_items *x = user;
    const lab_project *p = &lab_items_known(x)->projects[i];
    switch (what) {
    case PROJECT_NAME:
        snprintf(out, n, "%s%s%s", p->name, strcmp(p->name, x->changer->app->status->role_project) ? "" : " · current",
                 p->is_default ? " · your default" : "");
        break;
    case PROJECT_OWNER: snprintf(out, n, "%s", p->owner); break;
    case PROJECT_ROLE: snprintf(out, n, "%s", p->role); break;
    case PROJECT_DESCRIPTION: snprintf(out, n, "%s", lab_or_none(p->description)); break;
    case PROJECT_MODELS:
    case PROJECT_DATASETS:
    case PROJECT_REST:
    case PROJECT_COLLECTIONS:
        if (project_part(p, what) >= 0) lab_format_bytes(project_part(p, what), out, n);
        break;
    case PROJECT_USED:
        if (p->last_used > 0) lab_format_time(p->last_used, out, n);
        break;
    default:
        if (p->usage >= 0) lab_format_bytes(p->usage, out, n);
        break;
    }
}

static int project_number(void *user, size_t i, int what, long long *out) {
    const lab_project *p = &lab_items_known(user)->projects[i];
    switch (what) {
    case PROJECT_STORED: *out = p->usage; return 1;
    case PROJECT_MODELS:
    case PROJECT_DATASETS:
    case PROJECT_REST:
    case PROJECT_COLLECTIONS: *out = project_part(p, what); return 1;
    case PROJECT_USED: *out = p->last_used; return 1;
    default: return 0;
    }
}

/* the states that `jobs list --state` knows, after what `jobs queue` lists */
static const char *const job_choices[] = {"All states", "In the queue", "queued", "held", "preparing", "running",
                                          "succeeded", "failed", "cancelled", "interrupted", NULL};

static int job_passes(void *user, size_t i, size_t choice) {
    const char *state = lab_items_known(user)->jobs[i].state;
    return choice == 1 ? lab_job_waits(state) : !strcmp(state, job_choices[choice]);
}

/* -------------------------------------------------------- what is clicked */

/* The Models page is about the project in use: when this is another one, it must be used first. */
static void on_used(const char *error, void *user) {
    lab_items *x = user;
    lab_changer_end(x->changer, error, "");
    if (!error) lab_app_open_model(x->changer->app, x->name);
}

static void use_and_open(void *user) {
    lab_items *x = user;
    lab_change c = {LAB_CHANGE_USE, NULL, NULL, NULL, 0, 0, NULL};
    c.name = x->project;
    lab_changer_start(x->changer, "Switching the project…", &c, 1, on_used, x);
}

static void remember(lab_items *x, size_t i) {
    const lab_details *d = lab_items_known(x);
    snprintf(x->project, sizeof x->project, "%s", d->name);
    snprintf(x->name, sizeof x->name, "%.*s", LAB_ITEM_NAME - 1, lab_item_name(d, x->kind, i));
}

static void open_model(void *user, size_t i) {
    lab_items *x = user;
    lab_app *app = x->changer->app;
    const char *current = app->status->role_project;
    char *title = NULL, *text = NULL; /* (whole) */
    remember(x, i);
    if (!strcmp(x->project, current)) {
        lab_app_open_model(app, x->name);
        return;
    }
    if (x->changer->waiting) return;
    if (!lab_say(&title, "Use the project %s?", x->project) &&
        !lab_say(&text, "The Models page shows the models of the current project, which is %s. To open %s there, %s "
                        "becomes the current project.", current, x->name, x->project))
        lab_changer_ask(x->changer, title, text, "Use it and open", NULL, 0, use_and_open, x);
    free(title);
    free(text);
}

static void open_dataset(void *user, size_t i) {
    const lab_items *x = user;
    lab_dataset_open(x->changer->app, &lab_items_known(x)->datasets[i]);
}

static void open_job(void *user, size_t i) {
    const lab_items *x = user;
    lab_app_open_job(x->changer->app, lab_items_known(x)->jobs[i].id);
}

static void open_batch(void *user, size_t i) {
    const lab_items *x = user;
    x->open_batch(x->changer->page, lab_items_known(x)->batches[i].id);
}

static void open_project(void *user, size_t i) {
    const lab_items *x = user;
    lab_app_open_project(x->changer->app, lab_items_known(x)->projects[i].name);
}

static void open_user(void *user, size_t i) {
    const lab_items *x = user;
    x->open_user(x->changer->page, lab_items_known(x)->users[i].name);
}

static void on_menu_item(nodis_event *ev, void *user) {
    lab_items *x = user;
    int64_t k = 0;
    nodis_node_get_int(ev->current, "action", &k);
    if (!x->changer->waiting) lab_item_do(x, &lab_item_actions(x->kind)[k], 0);
}

static void open_menu(void *user, size_t i, nodis_node *button) {
    lab_items *x = user;
    const lab_item_action *a;
    nodis_rect r = nodis_node_rect(button);
    if (x->changer->waiting) return;
    remember(x, i);
    lab_clear(x->menu);
    for (a = lab_item_actions(x->kind); a->text; a++) {
        nodis_node *n;
        if (!lab_item_fits(x, a, i)) continue;
        n = lab_node(x->menu, "menuitem");
        lab_check(nodis_node_set_int(n, "action", a - lab_item_actions(x->kind)));
        if (lab_item_deletes(a)) /* (red, as its button: the text is a label of that colour) */
            lab_color(lab_label(n, a->text), "color", nodis_window_theme(x->changer->app->win)->danger_text);
        else lab_str(n, "text", a->text);
        lab_on_click(n, on_menu_item, x);
    }
    lab_check(nodis_window_open_menu(x->changer->app->win, x->menu, r.x, r.y + r.h));
}

static void on_bulk(nodis_event *ev, void *user) {
    lab_items *x = user;
    int k = 0;
    while (x->bulk[k] != ev->current) k++;
    if (!x->changer->waiting) lab_item_do(x, &lab_item_actions(x->kind)[k], 1);
}

/* The buttons for the selected ones are those that fit one of them; the server refuses the others. */
static void show_bulk(void *user) {
    lab_items *x = user;
    const lab_item_action *all = lab_item_actions(x->kind);
    const lab_names *selected = &x->table.selected;
    const lab_details *d = lab_items_known(x);
    nodis_node *next = NULL; /* the button after it */
    int k, fits;
    size_t i;
    for (k = 0; all[k].text; k++) {
    }
    while (k-- > 0) {
        if (!x->bulk[k]) continue;
        for (i = 0, fits = 0; selected->count && i < x->table.count && !fits; i++)
            fits = lab_names_has(selected, lab_item_name(d, x->kind, i)) && lab_item_fits(x, &all[k], i);
        lab_place(x->table.tools, x->bulk[k], next, fits);
        if (fits) next = x->bulk[k];
    }
}

/* the functions of a table of models */
#define OF_MODELS model_cell, model_number, may_select, has_menu, open_model, open_menu, show_bulk, NULL, NULL, 0, NULL
#define OF_JOBS job_cell, job_number, may_select, has_menu, open_job, open_menu, show_bulk

static const lab_table_kind kinds[LAB_ITEMS_COUNT] = {
    [LAB_ITEMS_MODELS] = {"model", "models",
                          {{"Name", 130, 1, 0, 0, MODEL_NAME},
                           {"Versions", 114, 0, 0, 0, MODEL_VERSIONS},
                           {"Size", 88, 0, 1, 0, MODEL_SIZE},
                           {"Owner", 100, 0, 0, 660, MODEL_OWNER},
                           {"Made by", 96, 0, 0, 760, MODEL_JOB},
                           {"Changed", 140, 0, 0, 560, MODEL_CHANGED}},
                          6, 0, 0, NULL, 1, name_at, is_version, OF_MODELS},
    [LAB_ITEMS_DATASETS] = {"dataset", "datasets",
                            {{"Name", 130, 1, 0, 0, DATASET_NAME},
                             {"Type", 70, 0, 0, 0, DATASET_FORMAT},
                             {"Size", 88, 0, 1, 0, DATASET_SIZE},
                             {"Parts", 100, 0, 1, 760, DATASET_PARTS}, /* (of one split before 2.3: "4, 3.2 MiB") */
                             {"Uploaded by", 120, 0, 0, 640, DATASET_OWNER},
                             {"Created", 140, 0, 0, 520, DATASET_CREATED}},
                            6, 0, 0, NULL, -1, name_at, NULL, dataset_cell, dataset_number, may_select, has_menu,
                            open_dataset, open_menu, show_bulk, NULL, NULL, 0, NULL},
    [LAB_ITEMS_JOBS] = {"job", "jobs",
                        {{"Job", 64, 0, 0, 0, LAB_JOB_ID},
                         {"Model", 110, 1, 0, 0, LAB_JOB_MODEL},
                         {"Kind", 100, 0, 0, 570, LAB_JOB_TYPE},
                         {"State", 100, 0, 0, 0, LAB_JOB_STATE},
                         {"Data", 110, 1, 0, 470, LAB_JOB_DATASET},
                         {"Owner", 100, 0, 0, 810, LAB_JOB_OWNER},
                         {"Created", 140, 0, 0, 710, LAB_JOB_CREATED}},
                        7, 0, 1, NULL, -1, name_at, NULL, OF_JOBS, NULL, NULL, 0, job_state},
    [LAB_ITEMS_CURRENT] = {"model", "models",
                           {{"Name", 130, 1, 0, 0, MODEL_NAME},
                            {"Kind", 96, 0, 0, 1100, MODEL_KIND},
                            {"Parameters", 110, 0, 1, 800, MODEL_PARAMS},
                            {"Context", 90, 0, 1, 1200, MODEL_CONTEXT},
                            {"Versions", 114, 0, 0, 0, MODEL_VERSIONS},
                            {"Size", 88, 0, 1, 0, MODEL_SIZE},
                            {"With versions", 130, 0, 1, 550, MODEL_TOTAL},
                            {"Owner", 100, 0, 0, 1000, MODEL_OWNER},
                            {"Made by", 96, 0, 0, 900, MODEL_JOB},
                            {"Changed", 140, 0, 0, 690, MODEL_CHANGED}},
                           10, 0, 0, NULL, 4, name_at, is_version, OF_MODELS},
    [LAB_ITEMS_VERSIONS] = {"saved version", "saved versions",
                            {{"Name", 130, 1, 0, 0, MODEL_NAME},
                             {"Loss", 110, 0, 1, 560, MODEL_LOSS},
                             {"Validation loss", 130, 0, 1, 690, MODEL_VAL},
                             {"Size", 88, 0, 1, 0, MODEL_SIZE},
                             {"Owner", 100, 0, 0, 880, MODEL_OWNER},
                             {"Made by", 96, 0, 0, 780, MODEL_JOB},
                             {"Changed", 140, 0, 0, 450, MODEL_CHANGED}},
                            7, 6, 1, NULL, -1, name_at, NULL, OF_MODELS},
    [LAB_ITEMS_QUEUE] = {"job", "jobs",
                         {{"Job", 64, 0, 0, 0, LAB_JOB_ID},
                          {"Model", 110, 1, 0, 0, LAB_JOB_MODEL},
                          {"Kind", 100, 0, 0, 900, LAB_JOB_TYPE},
                          {"State", 100, 0, 0, 358, LAB_JOB_STATE}, /* (not beside "Project" in the least window) */
                          {"Stage", 76, 0, 0, 800, LAB_JOB_STAGE},
                          {"Data", 110, 1, 0, 620, LAB_JOB_DATASET},
                          {"Progress", 150, 0, 0, 510, LAB_JOB_HOW_FAR},
                          {"Started", 140, 0, 0, 1040, LAB_JOB_STARTED},
                          {"Duration", 100, 0, 0, 720, LAB_JOB_DURATION},
                          {"Queue", 80, 0, 0, 1120, LAB_JOB_PLACE},
                          {"Owner", 100, 0, 0, 1220, LAB_JOB_OWNER},
                          {"Tags", 100, 0, 0, 1320, LAB_JOB_TAGS},
                          {"Project", 110, 0, 0, LAB_TABLE_EXTRA, LAB_JOB_PROJECT}},
                         13, 0, 1, NULL, -1, name_at, NULL, OF_JOBS, job_choices, job_passes, 0,
                         job_state},
    [LAB_ITEMS_JOB] = {"job", "jobs", {{"Job", 64, 1, 0, 0, LAB_JOB_ID}}, 1, 0, 1, NULL, -1, name_at, NULL, OF_JOBS,
                       NULL, NULL, 0, NULL},
    [LAB_ITEMS_BATCHES] = {"batch", "batches",
                           {{"Batch", 76, 0, 0, 0, BATCH_ID},
                            {"Label", 130, 1, 0, 0, BATCH_LABEL},
                            {"State", 110, 0, 0, 0, BATCH_STATE},
                            {"Jobs", 220, 0, 0, 620, BATCH_JOBS},
                            {"Mini-batches", 150, 0, 0, 780, BATCH_DONE},
                            {"Owner", 100, 0, 0, 880, BATCH_OWNER},
                            {"Created", 140, 0, 0, 1020, BATCH_CREATED}},
                           7, 0, 1, NULL, -1, name_at, NULL, batch_cell, batch_number, may_select, has_menu,
                           open_batch, open_menu, show_bulk, NULL, NULL, 0, batch_state},
    [LAB_ITEMS_USERS] = {"user", "users",
                         {{"User", 110, 1, 0, 0, USER_NAME},
                          {"Rights", 80, 0, 0, 0, USER_KIND},
                          {"Signs in with", 126, 0, 0, 0, USER_LOGIN},
                          {"Tokens", 90, 0, 1, 510, USER_TOKENS},
                          {"Default project", 146, 0, 0, 640, USER_PROJECT},
                          {"Projects", 180, 1, 0, 820, USER_PROJECTS},
                          {"Created", 140, 0, 0, 960, USER_CREATED}},
                         7, 0, 0, NULL, -1, name_at, NULL, user_cell, user_number, may_select, has_menu, open_user,
                         open_menu, show_bulk, NULL, NULL, 0, NULL},
    [LAB_ITEMS_TOKENS] = {"token", "tokens",
                          {{"Token", 140, 1, 0, 0, TOKEN_ID},
                           {"Scope", 150, 0, 0, 0, TOKEN_SCOPE},
                           {"Expires", 140, 0, 0, 520, TOKEN_EXPIRES},
                           {"Last used", 140, 0, 0, 660, TOKEN_USED},
                           {"Created", 140, 0, 0, 800, TOKEN_CREATED},
                           {"Key id", 166, 0, 0, 966, TOKEN_KEY}},
                          6, 0, 0, NULL, -1, name_at, NULL, token_cell, token_number, may_select, has_menu, NULL,
                          open_menu, show_bulk, NULL, NULL, 0, NULL},
    [LAB_ITEMS_KEPT] = {"item", "items",
                        {{"Name", 130, 1, 0, 0, KEPT_NAME},
                         {"Kind", 150, 0, 0, 0, KEPT_KIND},
                         {"Project", 120, 0, 0, 500, KEPT_PROJECT},
                         {"Size", 88, 0, 1, 0, KEPT_SIZE}},
                        4, 3, 1, NULL, -1, name_at, NULL, kept_cell, kept_number, NULL, NULL, NULL, NULL, NULL, NULL,
                        NULL, 0, NULL},
    [LAB_ITEMS_PROJECTS] = {"project", "projects",
                            {{"Project", 160, 1, 0, 0, PROJECT_NAME},
                             {"Owner", 120, 0, 0, 520, PROJECT_OWNER},
                             {"Your role", 100, 0, 0, 640, PROJECT_ROLE},
                             {"Description", 180, 1, 0, 900, PROJECT_DESCRIPTION},
                             {"Stored", 96, 0, 1, 0, PROJECT_STORED},
                             {"Models", 96, 0, 1, 760, PROJECT_MODELS},
                             {"Datasets", 96, 0, 1, 1000, PROJECT_DATASETS},
                             {"Collections", 96, 0, 1, 1180, PROJECT_COLLECTIONS},
                             {"The rest", 96, 0, 1, 1240, PROJECT_REST},
                             {"Last used", 140, 0, 0, 1100, PROJECT_USED}},
                            10, 0, 0, NULL, -1, name_at, NULL, project_cell, project_number, may_select, has_menu,
                            open_project, open_menu, show_bulk, NULL, NULL, 0, NULL},
};

/* --------------------------------------------------------------- building */

void lab_items_build(lab_items *x, lab_item_kind kind, lab_changer *changer, nodis_node *parent) {
    const lab_item_action *all = lab_item_actions(kind);
    int k;
    x->changer = changer;
    x->kind = kind;
    lab_table_build(&x->table, changer->app->win, parent, &kinds[kind], x);
    x->menu = lab_node(parent, "menu");
    for (k = 0; all[k].text; k++) {
        if (!all[k].is_bulk) continue;
        x->bulk[k] = lab_item_button(x->table.tools, &all[k]);
        lab_on_click(x->bulk[k], on_bulk, x);
        lab_detach(x->bulk[k]);
    }
    x->busy = lab_node(x->table.tools, "spinner");
    lab_num(x->busy, "size", 16);
    lab_detach(x->busy);
}

void lab_items_free(lab_items *x) {
    int k;
    lab_model_target_free(&x->model);
    lab_model_target_free(&x->model); /* (its texts too, and the last download's path) */
    for (k = 0; k < LAB_ITEM_ACTIONS; k++) nodis_node_free(x->bulk[k]);
    if (!nodis_node_parent(x->busy)) nodis_node_free(x->busy);
    lab_table_free(&x->table);
    lab_deleting_free(&x->deleting);
    lab_item_forget(x);
}

/* ---------------------------------------------------------------- showing */

void lab_items_show(lab_items *x) {
    const lab_details *d = lab_items_known(x);
    if (x->kind == LAB_ITEMS_PROJECTS) { /* (round 6a) nor one without project-info these */
        const lab_status *s = x->changer->app->status;
        int is_known = s && s->can.project_info, what;
        size_t i;
        int has_collections = 0; /* (round 6d) a server before them does not say their part */
        for (what = PROJECT_DESCRIPTION; what <= PROJECT_USED; what++) lab_table_hide(&x->table, what, !is_known);
        for (i = 0; d && i < d->project_count; i++) has_collections |= d->projects[i].detail.has_collections;
        lab_table_hide(&x->table, PROJECT_COLLECTIONS, !is_known || !has_collections);
    }
    if (x->kind == LAB_ITEMS_CURRENT) { /* (round 6a) a server without model-summary does not say them */
        const lab_status *s = x->changer->app->status;
        int is_known = s && s->can.model_summary;
        lab_table_hide(&x->table, MODEL_KIND, !is_known);
        lab_table_hide(&x->table, MODEL_CONTEXT, !is_known);
    }
    if (d) lab_table_show(&x->table, lab_item_count(d, x->kind));
    else lab_table_hold(&x->table);
}

void lab_items_enable(lab_items *x, int enabled) {
    int k;
    for (k = 0; k < LAB_ITEM_ACTIONS; k++)
        if (x->bulk[k]) lab_enable(x->bulk[k], enabled);
}
