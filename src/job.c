/* job.c — all about one job: what the server tells, as `jobs show`, `jobs wait` and `jobs output` of the neuromz
 * program print it, and what that program can do with a job. The way back stays at the top; under it scroll the job
 * with its facts and its actions, how far it is while it works, what it has written or measured, and the rest that is
 * known. */
#include "job.h"

#include "app.h"
#include "backend/memory.h"
#include "backend/rights.h"
#include "format.h"
#include "jobcells.h"
#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TITLE_MIN_WIDTH 200
#define OUTCOME_MIN_WIDTH 200
#define DETAILS_WIDTH 640
#define TEXT_HEIGHT 260
#define CHART_HEIGHT 220

static const nodis_theme *theme_of(const lab_job_view *v) { return nodis_window_theme(v->app->win); }

/* what is known of the open job; NULL: nothing yet, or the server does not show it */
static const lab_job_details *known(const lab_job_view *v) {
    const lab_status *s = v->app->status;
    const lab_job_details *d = s && s->connection == LAB_CONNECTION_CONNECTED ? s->job : NULL;
    return d && v->id[0] && !strcmp(d->job.id, v->id) && !d->error ? d : NULL;
}

/* the same as a list with this one job, for what can be done with it */
static const lab_details *known_list(void *page) {
    lab_job_view *v = page;
    const lab_job_details *d = known(v);
    if (!d) return NULL;
    snprintf(v->list.name, sizeof v->list.name, "%s", d->project);
    snprintf(v->list.role, sizeof v->list.role, "%s", d->role);
    v->list.jobs = (lab_job *)&d->job; /* (nobody changes what is in a list) */
    v->list.job_count = 1;
    return &v->list;
}

static void allow_changes(void *page, int allowed) {
    lab_job_view *v = page;
    int i;
    for (i = 0; i < LAB_ITEM_ACTIONS; i++)
        if (v->actions[i]) lab_enable(v->actions[i], allowed);
}

/* -------------------------------------------------------- what is clicked */

static void on_action(nodis_event *ev, void *user) {
    lab_job_view *v = user;
    int i = 0;
    while (v->actions[i] != ev->current) i++;
    if (v->changer.waiting || !known(v)) return;
    snprintf(v->items.name, sizeof v->items.name, "%s", v->id);
    lab_item_do(&v->items, &lab_item_actions(LAB_ITEMS_JOB)[i], 0);
}

static void on_monitor(nodis_event *ev, void *user) {
    const lab_job_view *v = user;
    const lab_job_details *d = known(v);
    lab_jobs_wanted w = {0};
    (void)ev;
    if (!d) return;
    snprintf(w.model, sizeof w.model, "%s", d->job.model);
    snprintf(w.project, sizeof w.project, "%s", d->project);
    snprintf(w.batch, sizeof w.batch, "%s", d->job.batch);
    lab_app_open_plan(v->app, &w);
}

static void on_save(nodis_event *ev, void *user) {
    lab_job_view *v = user;
    (void)ev;
    if (!v->changer.waiting && known(v)) lab_output_open(&v->saving, &v->changer, v->id);
}

static void on_back(nodis_event *ev, void *user) {
    lab_job_view *v = user;
    (void)ev;
    lab_jobs_page_close(&v->app->jobs, "");
}

/* the job is deleted */
static void on_gone(void *page, const char *text) {
    lab_job_view *v = page;
    lab_jobs_page_close(&v->app->jobs, text);
}

/* ------------------------------------------------- what it has measured */

enum { RANK_NAME = 0, RANK_INPUTS, RANK_DELTA, RANK_INTERVAL, RANK_WEIGHT, RANK_VERDICT, RANK_TARGETS };

static const char *rank_name(void *user, size_t i) { return known(user)->ranks[i].name; }

static void rank_cell(void *user, size_t i, int what, char *out, size_t n) {
    const lab_rank *x = &known(user)->ranks[i];
    switch (what) {
    case RANK_NAME: snprintf(out, n, "%s", x->name); break;
    case RANK_INPUTS: lab_format_count(x->inputs, out, n); break;
    case RANK_DELTA: snprintf(out, n, "%.4g", x->delta); break;
    case RANK_INTERVAL:
        if (!isnan(x->ci95)) snprintf(out, n, "%.4g to %.4g", x->delta - x->ci95, x->delta + x->ci95);
        break;
    case RANK_WEIGHT:
        if (!isnan(x->weight)) snprintf(out, n, "%.4g", x->weight);
        break;
    case RANK_VERDICT: snprintf(out, n, "%s", x->verdict); break;
    default: snprintf(out, n, "%s", lab_or_none(x->targets)); break;
    }
}

static int rank_number(void *user, size_t i, int what, long long *out) {
    const lab_rank *x = &known(user)->ranks[i];
    if (what == RANK_INPUTS) *out = x->inputs;
    if (what == RANK_DELTA || what == RANK_INTERVAL) *out = lab_loss_place(x->delta);
    if (what == RANK_WEIGHT) *out = lab_loss_place(x->weight);
    return what >= RANK_INPUTS && what <= RANK_WEIGHT;
}

static const lab_table_kind ranks_kind = {
    "group", "groups",
    {{"Inputs", 120, 1, 0, 0, RANK_NAME},
     {"Count", 80, 0, 1, 680, RANK_INPUTS},
     {"Loss rises by", 120, 0, 1, 0, RANK_DELTA},
     {"95% interval", 180, 0, 0, 430, RANK_INTERVAL},
     {"Weights", 100, 0, 1, 780, RANK_WEIGHT},
     {"That is", 170, 0, 0, 600, RANK_VERDICT},
     {"By target", 160, 1, 0, 940, RANK_TARGETS}},
    7, 7, 0, NULL, -1, rank_name, NULL, rank_cell, rank_number, NULL, NULL, NULL, NULL, NULL, NULL, NULL, 0,
    NULL};

/* ---------------------------------------------------------- its epochs */

enum {
    EPOCH_NUMBER = 0,
    EPOCH_LOSS,
    EPOCH_VAL,
    EPOCH_ACCURACY,
    EPOCH_VAL_ACCURACY,
    EPOCH_PSNR,
    EPOCH_VAL_PSNR,
    EPOCH_RATE,
    EPOCH_TIME,
    EPOCH_BEST,
    EPOCH_PER_FILE /* (round 6a: val-per-file) */
};

/* (its name is only for the table; one is asked for right after the other) */
static const char *epoch_name(void *user, size_t i) {
    static char name[32];
    snprintf(name, sizeof name, "%lld", known(user)->epochs[i].epoch);
    return name;
}

static double epoch_value(const lab_epoch *x, int what) {
    switch (what) {
    case EPOCH_LOSS: return x->loss;
    case EPOCH_VAL: return x->val;
    case EPOCH_ACCURACY: return x->accuracy;
    case EPOCH_VAL_ACCURACY: return x->val_accuracy;
    case EPOCH_PSNR: return x->psnr;
    case EPOCH_VAL_PSNR: return x->val_psnr;
    case EPOCH_RATE: return x->rate;
    default: return x->elapsed_s;
    }
}

/* (round 6a) the validation loss on each file: "books 0.1234 · news 0.2345" (NAN: "-") */
static void per_file_cell(const lab_job_details *d, size_t i, char *out, size_t n) {
    size_t f, used = 0;
    *out = '\0';
    for (f = 0; d->per_file && f < d->validation_count && used < n; f++) {
        char loss[40];
        lab_format_loss(d->per_file[2 * (i * d->validation_count + f)], loss, sizeof loss);
        used += (size_t)snprintf(out + used, n - used, "%s%s %s", f ? " · " : "", d->validations[f], loss[0] ? loss : "-");
    }
}

static void epoch_cell(void *user, size_t i, int what, char *out, size_t n) {
    const lab_epoch *x = &known(user)->epochs[i];
    double value = epoch_value(x, what);
    if (what == EPOCH_PER_FILE) per_file_cell(known(user), i, out, n);
    else if (what == EPOCH_NUMBER) lab_format_count(x->epoch, out, n);
    else if (what == EPOCH_BEST) snprintf(out, n, "%s", x->is_better ? "the best so far" : "");
    else if (isnan(value)) *out = '\0';
    else if (what == EPOCH_LOSS || what == EPOCH_VAL) lab_format_loss(value, out, n);
    else if (what == EPOCH_RATE) snprintf(out, n, "%g", value);
    else if (what == EPOCH_TIME) lab_format_duration(value, out, n);
    else snprintf(out, n, what == EPOCH_PSNR || what == EPOCH_VAL_PSNR ? "%.2f dB" : "%.1f%%",
                  what == EPOCH_PSNR || what == EPOCH_VAL_PSNR ? value : 100 * value);
}

static int epoch_number(void *user, size_t i, int what, long long *out) {
    const lab_epoch *x = &known(user)->epochs[i];
    if (what == EPOCH_PER_FILE) return 0; /* (by its text) */
    if (what == EPOCH_NUMBER) *out = x->epoch;
    else if (what == EPOCH_BEST) *out = x->is_better;
    else *out = lab_loss_place(epoch_value(x, what));
    return 1;
}

static const lab_table_kind epochs_kind = {
    "epoch", "epochs",
    {{"Epoch", 80, 0, 1, 0, EPOCH_NUMBER},
     {"Loss", 110, 1, 1, 0, EPOCH_LOSS},
     {"Validation loss", 130, 1, 1, 0, EPOCH_VAL},
     {"Validation per file", 200, 1, 0, 1410, EPOCH_PER_FILE}, /* (each column before it fits) */
     {"Accuracy", 100, 0, 1, 540, EPOCH_ACCURACY},
     {"Validation accuracy", 170, 0, 1, 800, EPOCH_VAL_ACCURACY},
     {"PSNR", 100, 0, 1, 640, EPOCH_PSNR},
     {"Validation PSNR", 146, 0, 1, 960, EPOCH_VAL_PSNR},
     {"Learning rate", 126, 0, 1, 1080, EPOCH_RATE},
     {"Time", 110, 0, 1, 480, EPOCH_TIME},
     {"", 130, 1, 0, 1210, EPOCH_BEST}},
    11, 0, 1, NULL, -1, epoch_name, NULL, epoch_cell, epoch_number, NULL, NULL, NULL, NULL, NULL, NULL, NULL, 0,
    NULL};

/* the lines of the chart, when there are others */
static void draw_epochs(lab_job_view *v, const lab_job_details *d) {
    double *points;
    size_t i;
    if (!strcmp(v->drawn, d->job.id) && v->drawn_count == d->epoch_count) return;
    points = malloc(3 * (d->epoch_count + 1) * sizeof *points);
    if (!points) return;
    for (i = 0; i < d->epoch_count; i++) {
        points[i] = (double)d->epochs[i].epoch;
        points[d->epoch_count + i] = d->epochs[i].loss;
        points[2 * d->epoch_count + i] = d->epochs[i].val;
    }
    lab_check(nodis_chart_clear_series(v->chart, v->loss));
    lab_check(nodis_chart_clear_series(v->chart, v->val));
    lab_check(nodis_chart_append(v->chart, v->loss, points, points + d->epoch_count, d->epoch_count));
    lab_check(nodis_chart_append(v->chart, v->val, points, points + 2 * d->epoch_count, d->epoch_count));
    free(points);
    snprintf(v->drawn, sizeof v->drawn, "%s", d->job.id);
    v->drawn_count = d->epoch_count;
}

/* A column that no epoch has a number for does not show. */
static void show_epochs(lab_job_view *v, const lab_job_details *d) {
    int what;
    size_t i;
    for (what = EPOCH_VAL; what <= EPOCH_VAL_PSNR; what++) {
        for (i = 0; i < d->epoch_count && isnan(epoch_value(&d->epochs[i], what)); i++) {
        }
        lab_table_hide(&v->epoch_rows, what, i == d->epoch_count);
    }
    lab_table_hide(&v->epoch_rows, EPOCH_PER_FILE, !d->per_file || !d->validation_count);
    draw_epochs(v, d);
    lab_place(v->epochs.body, v->chart, v->epoch_rows.view, d->epoch_count > 1);
    lab_table_show(&v->epoch_rows, d->epoch_count);
}

/* ------------------------------------------------------------ what it says */

static void show_hero(lab_job_view *v, const lab_job_details *d) {
    const lab_job *j = &d->job;
    char created[48], started[60] = "", time[48], took[60] = "", text[700 + 5 * LAB_NAME_SIZE];
    lab_clear(v->hero.marks);
    lab_state_mark(v->hero.marks, lab_job_state(j), theme_of(v));
    lab_format_time(j->created, created, sizeof created);
    lab_format_time(j->started, time, sizeof time);
    if (j->started) snprintf(started, sizeof started, " · started %s", time);
    lab_format_duration(j->elapsed_s, time, sizeof time);
    if (j->finished && j->elapsed_s > 0) snprintf(took, sizeof took, " · took %s", time);
    snprintf(text, sizeof text, "%s · model %s · data %s · owner %s · project %s · created %s%s%s", j->type, j->model,
             j->dataset, j->owner, d->project, created, started, took);
    lab_str(v->hero.facts, "text", text);
}

/* The buttons that fit it now, in their order. */
static void place_actions(lab_job_view *v, const lab_job_details *d) {
    const lab_item_action *all = lab_item_actions(LAB_ITEMS_JOB);
    nodis_node *next = NULL;
    int i;
    for (i = LAB_ITEM_ACTIONS - 1; i >= 0; i--) {
        if (!v->actions[i]) continue;
        lab_place(v->hero.buttons, v->actions[i], next, d && lab_item_fits(&v->items, &all[i], 0));
        if (nodis_node_parent(v->actions[i])) next = v->actions[i];
    }
    lab_place(v->hero.buttons, v->monitor, next, d && d->job.stage && d->job.batch[0]);
}

/* why it does not run, or did not end well */
static void show_news(lab_job_view *v, const lab_job_details *d) {
    const nodis_theme *t = theme_of(v);
    char *text = NULL; /* (the server's words, whole) */
    if (d->failure) lab_say(&text, "%s", d->failure);
    else lab_say(&text, "It waits %s", lab_or_none(d->waits_for));
    lab_str(v->news, "text", text ? text : "Out of memory");
    free(text);
    lab_color(v->news, "color", d->failure ? t->danger_text : t->text_muted);
}

/* (a text that is the same stays as it is, with what is selected in it) */
static void show_text(lab_text_card *c, const char *text) {
    if (!text || (c->shown && !strcmp(c->shown, text))) return;
    free(c->shown);
    c->shown = malloc(strlen(text) + 1);
    if (c->shown) memcpy(c->shown, text, strlen(text) + 1);
    lab_check(nodis_textview_set_text(c->text, text));
}

static void show_output(lab_job_view *v, const lab_job_details *d) {
    char size[48], shown[48], text[200];
    size_t bytes = d->output ? strlen(d->output) : 0;
    show_text(&v->output, d->output);
    lab_format_bytes(d->output_size, size, sizeof size);
    lab_format_bytes((long long)bytes, shown, sizeof shown);
    if ((long long)bytes < d->output_size)
        snprintf(text, sizeof text, "The first %s of %s: save it to have all of it", shown, size);
    else snprintf(text, sizeof text, "All of it: %s", size);
    lab_str(v->output_about, "text", text);
}

static void show_facts(nodis_node *body, const lab_fact *all, size_t count, const nodis_theme *t) {
    size_t i;
    lab_clear(body);
    for (i = 0; i < count; i++) lab_line(body, all[i].name, all[i].value, t);
}

/* The parts that there is something in, in their order. */
static void place_parts(lab_job_view *v, const lab_job_details *d) {
    nodis_node *next = v->details.panel;
    lab_place(v->known, v->samples.card.panel, next, d->samples != NULL);
    if (d->samples) next = v->samples.card.panel;
    lab_place(v->known, v->ranking.panel, next, d->rank_count > 0);
    if (d->rank_count) next = v->ranking.panel;
    lab_place(v->known, v->output.card.panel, next, d->output != NULL);
    if (d->output) next = v->output.card.panel;
    lab_place(v->known, v->epochs.panel, next, d->epoch_count > 0);
    if (d->epoch_count) next = v->epochs.panel;
    lab_place(v->known, v->live.panel, next, d->live.id[0] != '\0');
    if (d->live.id[0]) next = v->live.panel;
    lab_place(v->known, v->news, next, d->failure || d->waits_for);
}

static void show_all(lab_job_view *v, const lab_job_details *d) {
    const nodis_theme *t = theme_of(v);
    char setup[48];
    show_hero(v, d);
    show_news(v, d);
    lab_clear(v->live.body);
    if (d->live.id[0]) lab_live_show(v->live.body, &d->live, t);
    show_epochs(v, d);
    show_output(v, d);
    show_text(&v->samples, d->samples);
    lab_table_show(&v->ranks, d->rank_count);
    show_facts(v->notes, d->notes, d->note_count, t);
    show_facts(v->details.body, d->facts, d->fact_count, t);
    if (d->job.setup_s > 0) {
        lab_format_duration(d->job.setup_s, setup, sizeof setup);
        lab_line(v->details.body, "Setup of model and data", setup, t);
    }
    place_parts(v, d);
}

/* --------------------------------------------------------------- building */

/* a card that is as high as what is in it: they are under each other */
static void build_card(lab_card *c, const char *title, const nodis_theme *t) {
    lab_card_build(c, title, t);
    lab_num(c->panel, "grow", 0);
}

static void build_text(lab_text_card *c, const char *title, const nodis_theme *t) {
    build_card(&c->card, title, t);
    c->text = lab_node(c->card.body, "textview");
    lab_num(c->text, "height", TEXT_HEIGHT);
    lab_check(nodis_node_set_bool(c->text, "follow", 0)); /* (it starts with the first lines) */
}

static void build_actions(lab_job_view *v) {
    const lab_item_action *all = lab_item_actions(LAB_ITEMS_JOB);
    int i;
    v->monitor = lab_node(v->hero.buttons, "button");
    lab_str(v->monitor, "text", "Open monitor");
    lab_on_click(v->monitor, on_monitor, v);
    lab_detach(v->monitor);
    for (i = 0; all[i].text; i++) {
        v->actions[i] = lab_item_button(v->hero.buttons, &all[i]);
        lab_on_click(v->actions[i], on_action, v);
        lab_detach(v->actions[i]);
    }
}

static void build_parts(lab_job_view *v, const nodis_theme *t) {
    v->known = lab_node(v->content, "known");
    lab_num(v->known, "gap", t->spacing[4]);
    lab_check(nodis_node_create(&v->news, "label"));
    lab_wrap(v->news);
    lab_live_build(&v->live, t);
    lab_num(v->live.panel, "grow", 0);
    build_card(&v->epochs, "Epochs", t);
    v->chart = lab_node(v->epochs.body, "chart");
    lab_num(v->chart, "height", CHART_HEIGHT);
    lab_str(v->chart, "x_label", "epoch");
    lab_str(v->chart, "legend", "top"); /* (above the plot: it covers nothing) */
    lab_check(nodis_node_set_bool(v->chart, "x_integer_ticks", 1));
    lab_check(nodis_chart_add_series(v->chart, "Loss", t->accent, &v->loss));
    lab_check(nodis_chart_add_series(v->chart, "Validation loss", t->warning, &v->val));
    lab_table_build(&v->epoch_rows, v->app->win, v->epochs.body, &epochs_kind, v);
    build_text(&v->output, "Output", t);
    lab_check(nodis_node_set_bool(v->output.text, "wrap", 0));
    lab_spacer(v->output.card.head);
    v->save = lab_quiet_button(v->output.card.head, "Save as…");
    lab_on_click(v->save, on_save, v);
    v->output_about = lab_muted(v->output.card.body, "", t);
    build_card(&v->ranking, "Output: how much the loss rises when these inputs are shuffled", t);
    lab_wrap(v->ranking.title);
    lab_num(v->ranking.title, "grow", 1);
    lab_table_build(&v->ranks, v->app->win, v->ranking.body, &ranks_kind, v);
    v->notes = lab_node(v->ranking.body, "notes");
    lab_num(v->notes, "gap", t->spacing[2]);
    lab_num(v->notes, "max_width", DETAILS_WIDTH);
    build_text(&v->samples, "Samples", t);
    build_card(&v->details, "Details", t);
    lab_num(v->details.body, "max_width", DETAILS_WIDTH);
    lab_attach(v->known, v->details.panel);
    lab_detach(v->known);
}

void lab_job_view_build(lab_job_view *v, struct lab_app *app, const nodis_theme *t) {
    (void)t;
    v->app = app; /* (its nodes are made when a job is opened, and freed when it is closed) */
}

static void build_nodes(lab_job_view *v, struct lab_app *app, const nodis_theme *t) {
    nodis_node *head;
    v->app = app;
    v->changer.app = app;
    v->changer.page = v;
    v->changer.about = v->id;
    v->changer.known = known_list;
    v->changer.allow = allow_changes;
    lab_check(nodis_node_create(&v->view, "job"));
    lab_num(v->view, "grow", 1);
    head = lab_page_head(v->view, t);
    v->way = lab_row(head, "way");
    lab_num(v->way, "gap", t->spacing[2]);
    lab_changer_build(&v->changer, head, OUTCOME_MIN_WIDTH, t);
    v->scroll = lab_node(v->view, "scroll");
    lab_num(v->scroll, "grow", 1);
    v->content = lab_page_content(v->scroll, t);
    lab_hero_build(&v->hero, v->content, TITLE_MIN_WIDTH, t);
    build_actions(v);
    build_parts(v, t);
    v->loading = lab_loading("Loading the job", t);
    lab_check(nodis_node_create(&v->aside, "aside"));
    lab_items_build(&v->items, LAB_ITEMS_JOB, &v->changer, v->aside);
    v->items.gone = on_gone;
}

void lab_job_view_free(lab_job_view *v) {
    struct lab_app *app = v->app;
    int i;
    if (!v->view) return;
    lab_held_set(&v->saving.path, NULL); /* (the last output's) */
    nodis_node_free(v->monitor);
    for (i = 0; i < LAB_ITEM_ACTIONS; i++) nodis_node_free(v->actions[i]);
    lab_table_free(&v->ranks);
    lab_table_free(&v->epoch_rows);
    nodis_node_free(v->chart);
    nodis_node_free(v->epochs.panel);
    lab_items_free(&v->items);
    nodis_node_free(v->aside);
    nodis_node_free(v->news);
    nodis_node_free(v->live.panel);
    nodis_node_free(v->output.card.panel);
    nodis_node_free(v->ranking.panel);
    nodis_node_free(v->samples.card.panel);
    nodis_node_free(v->known);
    nodis_node_free(v->loading);
    lab_changer_free(&v->changer);
    nodis_node_free(v->view);
    free(v->output.shown);
    free(v->samples.shown);
    memset(v, 0, sizeof *v); /* (no node: none is shown) */
    v->app = app;
}

/* ---------------------------------------------------------------- showing */

void lab_job_view_show(lab_job_view *v, const lab_status *s) {
    const lab_job_details *d = known(v);
    int is_told = s->job && !strcmp(s->job->job.id, v->id); /* (not while the page is not in front) */
    if (!v->view) return;
    lab_changer_show(&v->changer, s);
    if (!v->id[0]) { /* closed while a change went on: freed once that has ended */
        if (!v->changer.waiting) lab_job_view_free(v);
        return;
    }
    lab_table_hold(&v->ranks);
    lab_table_hold(&v->epoch_rows);
    if (s->connection != LAB_CONNECTION_CONNECTED || !v->id[0] || !is_told) return;
    if (d) show_all(v, d);
    place_actions(v, d);
    lab_detach(v->loading);
    lab_place(v->content, v->known, NULL, d != NULL);
    if (d && v->is_refused) lab_changer_say(&v->changer, "", theme_of(v)->text_muted);
    if (!d) lab_changer_say(&v->changer, lab_or_none(s->job->error), theme_of(v)->danger_text);
    v->is_refused = !d;
    lab_changer_allow(&v->changer);
}

void lab_job_view_open(lab_job_view *v, const char *id) {
    if (v->view) lab_num(v->scroll, "offset_y", 0);
    if (!strcmp(id, v->id)) return;
    if (!*id) { /* closed: what it had made is freed, but not while a change goes on (its end shows there) */
        v->id[0] = '\0';
        if (!v->changer.waiting) lab_job_view_free(v);
        lab_give_back_memory();
        return;
    }
    if (!v->view) build_nodes(v, v->app, theme_of(v));
    snprintf(v->id, sizeof v->id, "%s", id);
    lab_str(v->hero.title, "text", id);
    lab_str(v->hero.facts, "text", "");
    lab_clear(v->hero.marks);
    lab_clear(v->way);
    v->back = lab_step(v->way, lab_page_title(LAB_PAGE_JOBS), theme_of(v));
    lab_on_click(v->back, on_back, v);
    lab_label(v->way, id);
    lab_table_reset(&v->ranks);
    lab_table_reset(&v->epoch_rows);
    lab_detach(v->known);
    place_actions(v, NULL);
    lab_place(v->content, v->loading, NULL, id[0] != '\0');
    v->is_refused = 0;
    lab_changer_say(&v->changer, "", theme_of(v)->text_muted);
    lab_changer_allow(&v->changer);
}
