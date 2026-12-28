/* plan.c — the monitor of a model's plan, as `jobs wait MODEL` of the neuromz program: every stage with its state, its
 * losses and its time, how far the one is that runs, and the time that is left for it and for all. It only looks: the
 * jobs do not know of it. */
#include "plan.h"

#include "app.h"
#include "backend/states.h"
#include "format.h"
#include "jobcells.h"
#include "backend/memory.h"
#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TITLE_MIN_WIDTH 240
#define OUTCOME_MIN_WIDTH 200
#define CHART_HEIGHT 220
#define STAGES_PAGE 100 /* so many show at once */

static const nodis_theme *theme_of(const lab_plan_view *v) { return nodis_window_theme(v->app->win); }

/* what the server told is about what is open */
static int is_told(const lab_plan_view *v, const lab_status *s) {
    const lab_jobs_wanted *w = &v->wanted;
    const lab_plan *p = s && s->connection == LAB_CONNECTION_CONNECTED ? s->plan : NULL;
    return p && w->model[0] && !strcmp(p->model, w->model) &&
           (!w->project[0] || !strcmp(p->project, w->project)) &&
           (!w->batch[0] || !strcmp(p->batch, w->batch));
}

/* what is known of the open plan; NULL: nothing yet, or the server does not show it */
static const lab_plan *known(const lab_plan_view *v) {
    const lab_status *s = v->app->status;
    if (!is_told(v, s)) return v->early;
    return !s->plan->error[0] ? s->plan : NULL;
}

/* (the view's own: it has only its stages) */
static void free_early(lab_plan_view *v) {
    if (v->early) free(v->early->stages);
    free(v->early);
    v->early = NULL;
}

static int by_stage(const void *pa, const void *pb) {
    const lab_stage *a = pa, *b = pb;
    return a->k < b->k ? -1 : a->k > b->k;
}

/* The stages that the window knows of already: the jobs of the list in the batch that is wanted, or in that of the job
 * it is opened from. NULL: none (or no memory). The server's plan takes its place once it is told. */
static lab_plan *early_plan(const lab_status *s, const lab_jobs_wanted *w, const char *job) {
    const lab_jobs *list = s ? s->jobs : NULL;
    const char *batch = w->batch;
    lab_plan *p;
    size_t i;
    if (!list || list->error[0]) return NULL;
    for (i = 0; !batch[0] && *job && i < list->count; i++)
        if (!strcmp(list->all[i].id, job)) batch = list->all[i].batch;
    if (!batch[0] && *job && s->job && !strcmp(s->job->job.id, job)) batch = s->job->job.batch;
    if (!batch[0] || (p = calloc(1, sizeof *p)) == NULL) return NULL;
    p->stages = malloc((list->count + 1) * sizeof *p->stages);
    if (!p->stages) {
        free(p);
        return NULL;
    }
    snprintf(p->model, sizeof p->model, "%s", w->model);
    snprintf(p->project, sizeof p->project, "%s", w->project[0] ? w->project : list->project);
    snprintf(p->batch, sizeof p->batch, "%s", batch);
    for (i = 0; i < list->count; i++) {
        const lab_job *j = &list->all[i];
        lab_stage *x;
        if (strcmp(j->batch, batch) || strcmp(j->model, w->model) || !j->stage) continue;
        x = &p->stages[p->count++];
        memset(x, 0, sizeof *x);
        x->job = *j;
        x->k = j->stage;
        p->total = j->stages;
    }
    if (!p->count) {
        free(p->stages);
        free(p);
        return NULL;
    }
    qsort(p->stages, p->count, sizeof *p->stages, by_stage);
    return p;
}

static void on_back(nodis_event *ev, void *user) {
    lab_plan_view *v = user;
    (void)ev;
    lab_jobs_page_close(&v->app->jobs, "");
}

static void on_to_job(nodis_event *ev, void *user) {
    lab_plan_view *v = user;
    (void)ev;
    lab_jobs_page_close_plan(&v->app->jobs);
}

/* ------------------------------------------------------------- the stages */

enum { STAGE_NUMBER = 0, STAGE_JOB, STAGE_VERSION, STAGE_STATE, STAGE_LOSS, STAGE_VAL, STAGE_TIME };

static const char *stage_name(void *user, size_t i) { return known(user)->stages[i].job.id; }

static int is_live(const lab_plan *p, const lab_stage *x) { return !strcmp(p->live.id, x->job.id); }

/* that it ended with, or has now */
static double loss_of(const lab_plan *p, const lab_stage *x) { return is_live(p, x) ? p->live.loss : x->job.loss; }
static double val_of(const lab_plan *p, const lab_stage *x) { return is_live(p, x) ? p->live.val : x->job.val; }

static void stage_cell(void *user, size_t i, int what, char *out, size_t n) {
    const lab_plan *p = known(user);
    const lab_stage *x = &p->stages[i];
    switch (what) {
    case STAGE_NUMBER: snprintf(out, n, "%lld/%lld", x->k, p->total); break;
    case STAGE_JOB: snprintf(out, n, "%s", x->job.id); break;
    case STAGE_VERSION: snprintf(out, n, "%s", x->job.version); break;
    case STAGE_STATE:
        lab_job_cell(&x->job, LAB_JOB_STATE, out, n);
        if (x->failure[0]) snprintf(out, n, "%s: %.200s", lab_job_state(&x->job), x->failure);
        break;
    case STAGE_LOSS: lab_format_loss(loss_of(p, x), out, n); break;
    case STAGE_VAL: lab_format_loss(val_of(p, x), out, n); break;
    default:
        lab_job_cell(&x->job, strcmp(x->job.state, "succeeded") ? LAB_JOB_PROGRESS : LAB_JOB_DURATION, out, n);
        break;
    }
}

static int stage_number(void *user, size_t i, int what, long long *out) {
    const lab_plan *p = known(user);
    const lab_stage *x = &p->stages[i];
    switch (what) {
    case STAGE_NUMBER: *out = x->k; return 1;
    case STAGE_LOSS: *out = lab_loss_place(loss_of(p, x)); return 1;
    case STAGE_VAL: *out = lab_loss_place(val_of(p, x)); return 1;
    case STAGE_TIME: return lab_job_number(&x->job, LAB_JOB_DURATION, out);
    default: return 0;
    }
}

static const char *stage_state(void *user, size_t i, int what) {
    return what == STAGE_STATE ? lab_job_state(&known(user)->stages[i].job) : NULL;
}

static void open_stage(void *user, size_t i) {
    const lab_plan_view *v = user;
    lab_app_open_job(v->app, known(v)->stages[i].job.id);
}

static const lab_table_kind stages_kind = {
    "stage", "stages",
    {{"Stage", 80, 0, 0, 0, STAGE_NUMBER},
     {"Job", 64, 0, 0, 430, STAGE_JOB},
     {"Saved version", 130, 0, 0, 800, STAGE_VERSION},
     {"State", 110, 1, 0, 0, STAGE_STATE},
     {"Loss", 110, 0, 1, 540, STAGE_LOSS},
     {"Validation loss", 130, 0, 1, 670, STAGE_VAL},
     {"Time", 170, 0, 0, 0, STAGE_TIME}},
    7, 0, 0, NULL, -1, stage_name, NULL, stage_cell, stage_number, NULL, NULL, open_stage, NULL, NULL, NULL, NULL,
    STAGES_PAGE, stage_state};

/* ------------------------------------------------------------ what it says */

static void show_hero(lab_plan_view *v, const lab_plan *p) {
    char text[400];
    size_t i, ended = 0;
    int works = p->live.id[0] != '\0';
    for (i = 0; i < p->count; i++) ended += lab_job_has_ended(p->stages[i].job.state) != 0;
    lab_clear(v->hero.marks);
    if (p->count)
        lab_state_mark(v->hero.marks, works ? "running" : ended == p->count ? "ended" : "waiting", theme_of(v));
    if (!p->count) snprintf(text, sizeof text, "No job of this model is running or waiting, and it has had no plan");
    else if (p->batch[0])
        snprintf(text, sizeof text, "%lld stage%s · %d ended · batch %s · project %s", p->total,
                 p->total == 1 ? "" : "s", (int)ended, p->batch, p->project);
    else
        snprintf(text, sizeof text, "%d job%s, one after the other, and no plan · %d ended · project %s", (int)p->count,
                 p->count == 1 ? "" : "s", (int)ended, p->project);
    lab_str(v->hero.facts, "text", text);
}

/* the losses that the stages ended with; returns how many */
static size_t draw_losses(lab_plan_view *v, const lab_plan *p) {
    double *points = malloc(3 * (p->count + 1) * sizeof *points), *loss = points + p->count, *val = loss + p->count;
    size_t i, n = 0;
    if (!points) return 0;
    for (i = 0; i < p->count; i++) {
        const lab_job *j = &p->stages[i].job;
        if (isnan(j->loss)) continue;
        points[n] = (double)p->stages[i].k;
        loss[n] = j->loss;
        val[n++] = j->val;
    }
    lab_check(nodis_chart_clear_series(v->chart, v->loss));
    lab_check(nodis_chart_clear_series(v->chart, v->val));
    lab_check(nodis_chart_append(v->chart, v->loss, points, loss, n));
    lab_check(nodis_chart_append(v->chart, v->val, points, val, n));
    free(points);
    return n;
}

static void show_all(lab_plan_view *v, const lab_plan *p) {
    const nodis_theme *t = theme_of(v);
    char title[80];
    show_hero(v, p);
    lab_clear(v->live.body);
    if (p->live.id[0]) {
        snprintf(title, sizeof title, "Running now: %s", p->live.id);
        lab_str(v->live.title, "text", title);
        lab_live_show(v->live.body, &p->live, t);
    }
    lab_place(v->known, v->losses.panel, v->stages.view, draw_losses(v, p) > 1);
    lab_place(v->known, v->live.panel, nodis_node_parent(v->losses.panel) ? v->losses.panel : v->stages.view,
              p->live.id[0] != '\0');
    lab_table_show(&v->stages, p->count);
}

/* --------------------------------------------------------------- building */

static void build_chart(lab_plan_view *v, const nodis_theme *t) {
    lab_card_build(&v->losses, "The loss that each stage ended with", t);
    lab_num(v->losses.panel, "grow", 0);
    v->chart = lab_node(v->losses.body, "chart");
    lab_num(v->chart, "height", CHART_HEIGHT);
    lab_str(v->chart, "x_label", "stage");
    lab_check(nodis_node_set_bool(v->chart, "x_integer_ticks", 1)); /* 1, 2, 3 */
    lab_check(nodis_chart_add_series(v->chart, "Loss", t->accent, &v->loss));
    lab_check(nodis_chart_add_series(v->chart, "Validation loss", t->warning, &v->val));
}

void lab_plan_view_build(lab_plan_view *v, struct lab_app *app, const nodis_theme *t) {
    (void)t;
    v->app = app; /* (its nodes are made when a plan is opened, and freed when it is left) */
}

static void build_nodes(lab_plan_view *v, struct lab_app *app, const nodis_theme *t) {
    nodis_node *head;
    lab_check(nodis_node_create(&v->view, "plan"));
    lab_num(v->view, "grow", 1);
    head = lab_page_head(v->view, t);
    v->way = lab_row(head, "way");
    lab_check(nodis_node_set_bool(v->way, "flex_wrap", 1)); /* (names can be long) */
    lab_num(v->way, "gap", t->spacing[2]);
    v->outcome = lab_paragraph(head, "", t->text_muted);
    lab_num(v->outcome, "grow", 1);
    v->scroll = lab_node(v->view, "scroll");
    lab_num(v->scroll, "grow", 1);
    v->content = lab_page_content(v->scroll, t);
    lab_hero_build(&v->hero, v->content, TITLE_MIN_WIDTH, t);
    lab_card_build(&v->told, "What the server has queued", t);
    lab_num(v->told.panel, "grow", 0);
    v->told_text = lab_paragraph(v->told.body, "", t->text);
    v->known = lab_node(v->content, "known");
    lab_num(v->known, "gap", t->spacing[4]);
    lab_live_build(&v->live, t);
    lab_num(v->live.panel, "grow", 0);
    build_chart(v, t);
    lab_table_build(&v->stages, app->win, v->known, &stages_kind, v);
    lab_detach(v->known);
    v->loading = lab_loading("Loading the plan", t);
}

void lab_plan_view_free(lab_plan_view *v) {
    struct lab_app *app = v->app;
    lab_jobs_wanted wanted = v->wanted;
    free_early(v);
    lab_table_free(&v->stages);
    nodis_node_free(v->told.panel);
    nodis_node_free(v->live.panel);
    nodis_node_free(v->losses.panel);
    nodis_node_free(v->known);
    nodis_node_free(v->loading);
    nodis_node_free(v->view);
    memset(v, 0, sizeof *v); /* (no node: none is shown) */
    v->app = app;
    v->wanted = wanted;
}

/* ---------------------------------------------------------------- showing */

static void say(lab_plan_view *v, const char *text, nodis_color color) {
    lab_str(v->outcome, "text", text);
    lab_color(v->outcome, "color", color);
    lab_num(v->outcome, "min_width", *text ? OUTCOME_MIN_WIDTH : 0); /* (none: no line of its own) */
}

void lab_plan_view_show(lab_plan_view *v, const lab_status *s) {
    const lab_plan *p;
    if (!v->view) return; /* (none is open) */
    p = known(v);
    lab_table_hold(&v->stages);
    if (!is_told(v, s)) {
        if (v->early) show_all(v, v->early); /* (what the window knew stays, until the server tells) */
        return;
    }
    free_early(v); /* (the server's now) */
    lab_detach(v->loading);
    if (p) show_all(v, p);
    say(v, p ? "" : s->plan->error, theme_of(v)->danger_text);
    lab_place(v->content, v->known, NULL, p && p->count);
}

/* "Jobs › Plan of xor", or from a job "Jobs › j1460 › Plan of xor" */
static void show_way(lab_plan_view *v, const char *job) {
    char text[160];
    snprintf(text, sizeof text, "Plan of %s", v->wanted.model);
    lab_clear(v->way);
    v->back = lab_step(v->way, lab_page_title(LAB_PAGE_JOBS), theme_of(v));
    lab_on_click(v->back, on_back, v);
    v->to_job = *job ? lab_step(v->way, job, theme_of(v)) : NULL;
    if (v->to_job) lab_on_click(v->to_job, on_to_job, v);
    lab_wrap(lab_label(v->way, text));
}

void lab_plan_view_tell(lab_plan_view *v, const char *text) {
    if (!v->view) return;
    lab_str(v->told_text, "text", text);
    lab_place(v->content, v->told.panel, nodis_node_parent(v->known) ? v->known : v->loading, *text != '\0');
}

void lab_plan_view_open(lab_plan_view *v, const lab_jobs_wanted *w, const char *job) {
    static const lab_jobs_wanted nothing;
    int was_open = v->view != NULL;
    v->wanted = w ? *w : nothing;
    lab_plan_view_free(v); /* (another one is built anew, with nothing of the one before) */
    if (!w || !w->model[0]) {
        if (was_open) lab_give_back_memory(); /* (the monitor is left) */
        return;
    }
    build_nodes(v, v->app, theme_of(v));
    show_way(v, job);
    lab_str(v->hero.title, "text", v->wanted.model);
    lab_str(v->hero.facts, "text", "");
    lab_clear(v->hero.marks);
    lab_table_reset(&v->stages);
    lab_detach(v->told.panel);
    lab_detach(v->known);
    lab_place(v->content, v->loading, NULL, v->wanted.model[0] != '\0');
    say(v, "", theme_of(v)->text_muted);
    free_early(v);
    v->early = w ? early_plan(v->app->status, &v->wanted, job) : NULL;
    if (v->early) { /* at once, and the rest as it comes */
        lab_detach(v->loading);
        show_all(v, v->early);
        lab_place(v->content, v->known, NULL, 1);
    }
}
