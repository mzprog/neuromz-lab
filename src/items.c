/* items.c — a project's models, datasets and jobs: a tab with a table for each. */
#include "items.h"

#include "app.h"
#include "backend/rights.h"
#include "dataset.h"
#include "format.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

/* ------------------------------------------------------------- the things */

/* the tables ask only while there are some */
static const lab_details *details_of(const lab_item_tab *tab) { return lab_project_view_known(tab->items->project); }

const char *lab_item_name(const lab_details *d, lab_item_kind kind, size_t i) {
    return kind == LAB_ITEMS_JOBS ? d->jobs[i].id : kind == LAB_ITEMS_MODELS ? d->models[i].name : d->datasets[i].name;
}

const char *lab_item_owner(const lab_details *d, lab_item_kind kind, size_t i) {
    return kind == LAB_ITEMS_JOBS     ? d->jobs[i].owner
           : kind == LAB_ITEMS_MODELS ? d->models[i].owner
                                      : d->datasets[i].owner;
}

size_t lab_item_count(const lab_details *d, lab_item_kind kind) {
    return kind == LAB_ITEMS_JOBS ? d->job_count : kind == LAB_ITEMS_MODELS ? d->model_count : d->dataset_count;
}

static const char *name_at(void *user, size_t i) {
    const lab_item_tab *tab = user;
    return lab_item_name(details_of(tab), tab->kind, i);
}

static int may_select(void *user, size_t i) {
    const lab_item_tab *tab = user;
    const lab_details *d = details_of(tab);
    return lab_may_change(tab->items->project->app->status, d->role, lab_item_owner(d, tab->kind, i));
}

static int has_menu(void *user, size_t i) {
    const lab_item_tab *tab = user;
    const lab_item_action *a = lab_item_actions(tab->kind);
    while (a->text && !lab_item_fits(tab->items, tab->kind, a, i)) a++;
    return a->text != NULL;
}

/* -------------------------------------------------------------- the cells */

enum { MODEL_NAME = 0, MODEL_VERSIONS, MODEL_SIZE, MODEL_OWNER, MODEL_JOB, MODEL_CHANGED };
enum { DATASET_NAME = 0, DATASET_FORMAT, DATASET_SIZE, DATASET_OWNER, DATASET_CREATED };
enum { JOB_ID = 0, JOB_MODEL, JOB_TYPE, JOB_STATE, JOB_DATASET, JOB_OWNER, JOB_CREATED };

static int is_version(void *user, size_t i) { return details_of(user)->models[i].is_version; }

static void model_cell(void *user, size_t i, size_t column, char *out, size_t n) {
    const lab_stored *x = &details_of(user)->models[i];
    switch (column) {
    case MODEL_NAME: snprintf(out, n, "%s", x->name); break;
    case MODEL_VERSIONS:
        if (x->versions) snprintf(out, n, "%d version%s", (int)x->versions, x->versions == 1 ? "" : "s");
        break;
    case MODEL_SIZE: lab_format_bytes(x->size, out, n); break;
    case MODEL_OWNER: snprintf(out, n, "%s", x->owner); break;
    case MODEL_JOB: snprintf(out, n, "%s", x->made_by); break;
    default: lab_format_time(x->changed, out, n); break;
    }
}

static int model_number(void *user, size_t i, size_t column, long long *out) {
    const lab_stored *x = &details_of(user)->models[i];
    if (column == MODEL_VERSIONS) *out = (long long)x->versions;
    if (column == MODEL_SIZE) *out = x->size;
    if (column == MODEL_CHANGED) *out = x->changed;
    return column == MODEL_VERSIONS || column == MODEL_SIZE || column == MODEL_CHANGED;
}

static void dataset_cell(void *user, size_t i, size_t column, char *out, size_t n) {
    const lab_stored *x = &details_of(user)->datasets[i];
    switch (column) {
    case DATASET_NAME: snprintf(out, n, "%s", x->name); break;
    case DATASET_FORMAT: snprintf(out, n, "%s", x->kind); break;
    case DATASET_SIZE: lab_format_bytes(x->size, out, n); break;
    case DATASET_OWNER: snprintf(out, n, "%s", x->owner); break;
    default: lab_format_time(x->created, out, n); break;
    }
}

static int dataset_number(void *user, size_t i, size_t column, long long *out) {
    const lab_stored *x = &details_of(user)->datasets[i];
    if (column == DATASET_SIZE) *out = x->size;
    if (column == DATASET_CREATED) *out = x->created;
    return column == DATASET_SIZE || column == DATASET_CREATED;
}

static void job_cell(void *user, size_t i, size_t column, char *out, size_t n) {
    const lab_project_job *j = &details_of(user)->jobs[i];
    switch (column) {
    case JOB_ID: snprintf(out, n, "%s", j->id); break;
    case JOB_MODEL: snprintf(out, n, "%s", j->model); break;
    case JOB_TYPE: snprintf(out, n, "%s", j->type); break;
    case JOB_STATE: snprintf(out, n, "%s", j->is_paused ? "paused" : j->state); break;
    case JOB_DATASET: snprintf(out, n, "%s", j->dataset); break;
    case JOB_OWNER: snprintf(out, n, "%s", j->owner); break;
    default: lab_format_time(j->created, out, n); break;
    }
}

static int job_number(void *user, size_t i, size_t column, long long *out) {
    if (column == JOB_CREATED) *out = details_of(user)->jobs[i].created;
    return column == JOB_CREATED;
}

/* -------------------------------------------------------- what is clicked */

/* The Models page is about the project in use: when this is another one, it must be used first. */
static void on_used(const char *error, void *user) {
    lab_items *x = user;
    lab_project_view_end(x->project, error, "");
    if (!error) lab_app_open_model(x->project->app, x->name);
}

static void use_and_open(struct lab_project_view *v) {
    lab_change c = {LAB_CHANGE_USE, NULL, NULL, NULL, 0, 0, NULL};
    c.name = v->name;
    lab_project_view_change(v, "Asking the server…", &c, 1, on_used, &v->items);
}

static void open_model(void *user, size_t i) {
    lab_items *x = ((lab_item_tab *)user)->items;
    lab_project_view *v = x->project;
    char title[120], text[500];
    snprintf(x->name, sizeof x->name, "%.*s", LAB_ITEM_NAME - 1, name_at(user, i));
    if (!strcmp(v->name, v->app->status->role_project)) {
        lab_app_open_model(v->app, x->name);
        return;
    }
    if (v->waiting) return;
    snprintf(title, sizeof title, "Use the project %s?", v->name);
    snprintf(text, sizeof text, "The Models page shows the models of the current project, which is %s. To open %s "
                                "there, %s becomes the current project.", v->app->status->role_project, x->name, v->name);
    lab_project_view_ask(v, title, text, "Use it and open", NULL, use_and_open);
}

static void open_dataset(void *user, size_t i) {
    const lab_item_tab *tab = user;
    lab_dataset_open(tab->items->project->app, &details_of(tab)->datasets[i]);
}

static void on_menu_item(nodis_event *ev, void *user) {
    lab_items *x = user;
    const lab_item_action *a = lab_item_actions(x->kind);
    const char *text = "";
    nodis_node_get_string(ev->current, "text", &text);
    while (a->text && strcmp(a->text, text)) a++;
    if (a->text && !x->project->waiting) lab_item_do(x, x->kind, a, 0);
}

static void open_menu(void *user, size_t i, nodis_node *button) {
    const lab_item_tab *tab = user;
    lab_items *x = tab->items;
    const lab_item_action *a;
    nodis_rect r = nodis_node_rect(button);
    if (x->project->waiting) return;
    x->kind = tab->kind;
    snprintf(x->name, sizeof x->name, "%.*s", LAB_ITEM_NAME - 1, name_at(user, i));
    lab_clear(x->menu);
    for (a = lab_item_actions(x->kind); a->text; a++) {
        nodis_node *n;
        if (!lab_item_fits(x, x->kind, a, i)) continue;
        n = lab_node(x->menu, "menuitem");
        lab_str(n, "text", a->text);
        lab_on_click(n, on_menu_item, x);
    }
    lab_check(nodis_window_open_menu(x->project->app->win, x->menu, r.x, r.y + r.h));
}

static void on_bulk(nodis_event *ev, void *user) {
    lab_item_tab *tab = user;
    int k = 0;
    while (tab->bulk[k] != ev->current) k++;
    if (!tab->items->project->waiting) lab_item_do(tab->items, tab->kind, &lab_item_actions(tab->kind)[k], 1);
}

/* The buttons for the selected ones are those that fit one of them; the server refuses the others. */
static void show_bulk(void *user) {
    lab_item_tab *tab = user;
    const lab_item_action *all = lab_item_actions(tab->kind);
    const lab_details *d = details_of(tab);
    nodis_node *next = NULL; /* the button after it */
    int k, fits;
    size_t i;
    for (k = 0; all[k].text; k++) {
    }
    while (k-- > 0) {
        if (!tab->bulk[k]) continue;
        for (i = 0, fits = 0; tab->table.selected.count && i < tab->table.count && !fits; i++)
            fits = lab_names_has(&tab->table.selected, lab_item_name(d, tab->kind, i)) &&
                   lab_item_fits(tab->items, tab->kind, &all[k], i);
        lab_place(tab->table.tools, tab->bulk[k], next, fits);
        if (fits) next = tab->bulk[k];
    }
}

static const lab_table_kind kinds[LAB_ITEMS_COUNT] = {
    [LAB_ITEMS_MODELS] = {"model", "models",
                          {{"Name", 130, 1, 0, 0},
                           {"Versions", 120, 0, 0, 0},
                           {"Size", 100, 0, 1, 0},
                           {"Owner", 100, 0, 0, 640},
                           {"Made by", 80, 0, 0, 720},
                           {"Changed", 140, 0, 0, 550}},
                          6, MODEL_NAME, 0, MODEL_VERSIONS, name_at, is_version, model_cell, model_number, may_select,
                          has_menu, open_model, open_menu, show_bulk},
    [LAB_ITEMS_DATASETS] = {"dataset", "datasets",
                            {{"Name", 130, 1, 0, 0},
                             {"Type", 70, 0, 0, 0},
                             {"Size", 100, 0, 1, 0},
                             {"Uploaded by", 120, 0, 0, 640},
                             {"Created", 140, 0, 0, 500}},
                            5, DATASET_NAME, 0, -1, name_at, NULL, dataset_cell, dataset_number, may_select, has_menu,
                            open_dataset, open_menu, show_bulk},
    [LAB_ITEMS_JOBS] = {"job", "jobs",
                        {{"Job", 64, 0, 0, 0},
                         {"Model", 110, 1, 0, 0},
                         {"Kind", 100, 0, 0, 570},
                         {"State", 100, 0, 0, 0},
                         {"Data", 110, 1, 0, 460},
                         {"Owner", 100, 0, 0, 800},
                         {"Created", 140, 0, 0, 700}},
                        7, JOB_ID, 1, -1, name_at, NULL, job_cell, job_number, may_select, has_menu, NULL, open_menu,
                        show_bulk},
};

/* --------------------------------------------------------------- building */

static void build_tab(lab_items *x, lab_item_kind kind, const nodis_theme *t) {
    lab_item_tab *tab = &x->tabs[kind];
    const lab_item_action *all = lab_item_actions(kind);
    int k;
    tab->items = x;
    tab->kind = kind;
    tab->tab = lab_node(x->view, "tab");
    lab_table_build(&tab->table, x->project->app->win, tab->tab, &kinds[kind], tab);
    for (k = 0; all[k].text; k++) {
        if (!all[k].is_bulk) continue;
        tab->bulk[k] = lab_quiet_button(tab->table.tools, all[k].text, t);
        if (!strcmp(all[k].done, "deleted")) lab_color(tab->bulk[k], "color", t->danger);
        lab_on_click(tab->bulk[k], on_bulk, tab);
        lab_detach(tab->bulk[k]);
    }
}

static void on_tab(nodis_event *ev, void *user) {
    lab_items *x = user;
    (void)ev;
    lab_items_show(x, lab_project_view_known(x->project));
}

void lab_items_build(lab_items *x, struct lab_project_view *project, nodis_node *parent, const nodis_theme *t) {
    int kind;
    x->project = project;
    x->view = lab_node(parent, "tabs");
    for (kind = 0; kind < LAB_ITEMS_COUNT; kind++) build_tab(x, (lab_item_kind)kind, t);
    lab_check(nodis_node_add_handler(x->view, NODIS_EVENT_TYPE_CHANGE, on_tab, x));
    x->menu = lab_node(parent, "menu");
}

void lab_items_free(lab_items *x) {
    int kind, k;
    for (kind = 0; kind < LAB_ITEMS_COUNT; kind++) {
        for (k = 0; k < LAB_ITEM_ACTIONS; k++) nodis_node_free(x->tabs[kind].bulk[k]);
        lab_table_free(&x->tabs[kind].table);
    }
    lab_item_forget(x);
}

/* ---------------------------------------------------------------- showing */

void lab_items_reset(lab_items *x) {
    int kind;
    for (kind = 0; kind < LAB_ITEMS_COUNT; kind++) lab_table_reset(&x->tabs[kind].table);
    lab_check(nodis_node_set_int(x->view, "selected", LAB_ITEMS_MODELS));
}

static void show_title(lab_item_tab *tab, const char *name, size_t count) {
    char number[32], text[64];
    lab_format_count((long long)count, number, sizeof number);
    snprintf(text, sizeof text, "%s (%s)", name, number);
    lab_str(tab->tab, "title", text);
}

void lab_items_show(lab_items *x, const lab_details *d) {
    int64_t selected = 0;
    size_t i, versions = 0;
    for (i = 0; i < LAB_ITEMS_COUNT; i++) lab_table_hold(&x->tabs[i].table);
    if (!d) return;
    for (i = 0; i < d->model_count; i++) versions += d->models[i].is_version != 0;
    show_title(&x->tabs[LAB_ITEMS_MODELS], "Models", d->model_count - versions);
    show_title(&x->tabs[LAB_ITEMS_DATASETS], "Datasets", d->dataset_count);
    show_title(&x->tabs[LAB_ITEMS_JOBS], "Jobs", d->job_count);
    nodis_node_get_int(x->view, "selected", &selected);
    lab_table_show(&x->tabs[selected].table, lab_item_count(d, (lab_item_kind)selected));
}

void lab_items_enable(lab_items *x, int enabled) {
    int kind, k;
    for (kind = 0; kind < LAB_ITEMS_COUNT; kind++)
        for (k = 0; k < LAB_ITEM_ACTIONS; k++)
            if (x->tabs[kind].bulk[k]) lab_enable(x->tabs[kind].bulk[k], enabled);
}
