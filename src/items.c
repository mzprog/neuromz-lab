/* items.c — a table of models, datasets, jobs or saved versions: what its cells say, and what a click does. */
#include "items.h"

#include "app.h"
#include "backend/rights.h"
#include "backend/states.h"
#include "dataset.h"
#include "format.h"
#include "jobcells.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

/* ------------------------------------------------------------- the things */

const lab_details *lab_items_known(const lab_items *x) { return x->changer->known(x->changer->page); }

int lab_item_is_job(lab_item_kind kind) {
    return kind == LAB_ITEMS_JOBS || kind == LAB_ITEMS_QUEUE || kind == LAB_ITEMS_JOB;
}

const char *lab_item_name(const lab_details *d, lab_item_kind kind, size_t i) {
    if (lab_item_is_job(kind)) return d->jobs[i].id;
    return kind == LAB_ITEMS_DATASETS ? d->datasets[i].name : d->models[i].name;
}

const char *lab_item_owner(const lab_details *d, lab_item_kind kind, size_t i) {
    if (lab_item_is_job(kind)) return d->jobs[i].owner;
    return kind == LAB_ITEMS_DATASETS ? d->datasets[i].owner : d->models[i].owner;
}

size_t lab_item_count(const lab_details *d, lab_item_kind kind) {
    return lab_item_is_job(kind) ? d->job_count : kind == LAB_ITEMS_DATASETS ? d->dataset_count : d->model_count;
}

static const char *name_at(void *user, size_t i) {
    const lab_items *x = user;
    return lab_item_name(lab_items_known(x), x->kind, i);
}

/* (one's own job, in a project that one only reads, while something can be done with it) */
static int may_select(void *user, size_t i) {
    const lab_items *x = user;
    const lab_details *d = lab_items_known(x);
    const lab_item_action *a = lab_item_actions(x->kind);
    if (lab_may_change(x->changer->app->status, d->role, lab_item_owner(d, x->kind, i))) return 1;
    while (a->text && !(a->is_bulk && lab_item_fits(x, a, i))) a++;
    return lab_item_is_job(x->kind) && a->text;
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
    MODEL_CHANGED
};
enum { DATASET_NAME = 0, DATASET_FORMAT, DATASET_SIZE, DATASET_OWNER, DATASET_CREATED };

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
    case MODEL_NAME: snprintf(out, n, "%s%s", x->name, is_loaded(user, x->name) ? " · loaded" : ""); break;
    case MODEL_PARAMS: lab_format_count(x->params, out, n); break;
    case MODEL_VERSIONS:
        if (x->versions) snprintf(out, n, "%d version%s", (int)x->versions, x->versions == 1 ? "" : "s");
        break;
    case MODEL_SIZE: lab_format_bytes(x->size, out, n); break;
    case MODEL_TOTAL:
        if (!x->is_version) lab_format_bytes(x->total, out, n);
        break;
    case MODEL_LOSS:
    case MODEL_VAL: lab_format_loss(what == MODEL_LOSS ? x->loss : x->val, out, n); break;
    case MODEL_OWNER: snprintf(out, n, "%s", x->owner); break;
    case MODEL_JOB: snprintf(out, n, "%s", x->made_by); break;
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
    default: return 0;
    }
}

static void dataset_cell(void *user, size_t i, int what, char *out, size_t n) {
    const lab_stored *x = &lab_items_known(user)->datasets[i];
    switch (what) {
    case DATASET_NAME: snprintf(out, n, "%s", x->name); break;
    case DATASET_FORMAT: snprintf(out, n, "%s", x->kind); break;
    case DATASET_SIZE: lab_format_bytes(x->size, out, n); break;
    case DATASET_OWNER: snprintf(out, n, "%s", x->owner); break;
    default: lab_format_time(x->created, out, n); break;
    }
}

static int dataset_number(void *user, size_t i, int what, long long *out) {
    const lab_stored *x = &lab_items_known(user)->datasets[i];
    if (what == DATASET_SIZE) *out = x->size;
    if (what == DATASET_CREATED) *out = x->created;
    return what == DATASET_SIZE || what == DATASET_CREATED;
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
    char title[120], text[500];
    remember(x, i);
    if (!strcmp(x->project, current)) {
        lab_app_open_model(app, x->name);
        return;
    }
    if (x->changer->waiting) return;
    snprintf(title, sizeof title, "Use the project %s?", x->project);
    snprintf(text, sizeof text, "The Models page shows the models of the current project, which is %s. To open %s "
                                "there, %s becomes the current project.", current, x->name, x->project);
    lab_changer_ask(x->changer, title, text, "Use it and open", NULL, 0, use_and_open, x);
}

static void open_dataset(void *user, size_t i) {
    const lab_items *x = user;
    lab_dataset_open(x->changer->app, &lab_items_known(x)->datasets[i]);
}

static void open_job(void *user, size_t i) {
    const lab_items *x = user;
    lab_app_open_job(x->changer->app, lab_items_known(x)->jobs[i].id);
}

static void on_menu_item(nodis_event *ev, void *user) {
    lab_items *x = user;
    const lab_item_action *a = lab_item_actions(x->kind);
    const char *text = "";
    nodis_node_get_string(ev->current, "text", &text);
    while (a->text && strcmp(a->text, text)) a++;
    if (a->text && !x->changer->waiting) lab_item_do(x, a, 0);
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
        lab_str(n, "text", a->text);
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
                             {"Uploaded by", 120, 0, 0, 640, DATASET_OWNER},
                             {"Created", 140, 0, 0, 520, DATASET_CREATED}},
                            5, 0, 0, NULL, -1, name_at, NULL, dataset_cell, dataset_number, may_select, has_menu,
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
                            {"Parameters", 110, 0, 1, 800, MODEL_PARAMS},
                            {"Versions", 114, 0, 0, 0, MODEL_VERSIONS},
                            {"Size", 88, 0, 1, 0, MODEL_SIZE},
                            {"With versions", 130, 0, 1, 550, MODEL_TOTAL},
                            {"Owner", 100, 0, 0, 1000, MODEL_OWNER},
                            {"Made by", 96, 0, 0, 900, MODEL_JOB},
                            {"Changed", 140, 0, 0, 690, MODEL_CHANGED}},
                           8, 0, 0, NULL, 2, name_at, is_version, OF_MODELS},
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
                          {"State", 100, 0, 0, 0, LAB_JOB_STATE},
                          {"Stage", 76, 0, 0, 800, LAB_JOB_STAGE},
                          {"Data", 110, 1, 0, 620, LAB_JOB_DATASET},
                          {"Progress", 150, 0, 0, 510, LAB_JOB_HOW_FAR},
                          {"Started", 140, 0, 0, 1040, LAB_JOB_STARTED},
                          {"Duration", 100, 0, 0, 720, LAB_JOB_DURATION},
                          {"Queue", 80, 0, 0, 1120, LAB_JOB_PLACE},
                          {"Owner", 100, 0, 0, 1220, LAB_JOB_OWNER}},
                         11, 0, 1, NULL, -1, name_at, NULL, OF_JOBS, job_choices, job_passes, 0,
                         job_state},
    [LAB_ITEMS_JOB] = {"job", "jobs", {{"Job", 64, 1, 0, 0, LAB_JOB_ID}}, 1, 0, 1, NULL, -1, name_at, NULL, OF_JOBS,
                       NULL, NULL, 0, NULL},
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
}

void lab_items_free(lab_items *x) {
    int k;
    for (k = 0; k < LAB_ITEM_ACTIONS; k++) nodis_node_free(x->bulk[k]);
    lab_table_free(&x->table);
    lab_item_forget(x);
}

/* ---------------------------------------------------------------- showing */

void lab_items_show(lab_items *x) {
    const lab_details *d = lab_items_known(x);
    if (d) lab_table_show(&x->table, lab_item_count(d, x->kind));
    else lab_table_hold(&x->table);
}

void lab_items_enable(lab_items *x, int enabled) {
    int k;
    for (k = 0; k < LAB_ITEM_ACTIONS; k++)
        if (x->bulk[k]) lab_enable(x->bulk[k], enabled);
}
