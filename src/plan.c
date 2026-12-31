/* plan.c — the monitor of a model's plan, as `jobs wait MODEL` of the neuromz program: every stage with its state, its
 * losses and its time, how far the one is that runs, and the time that is left for it and for all. It only looks: the
 * jobs do not know of it. */
#include "plan.h"

#include "app.h"
#include "backend/json.h"
#include "backend/jsonread.h"
#include "backend/rights.h"
#include "backend/states.h"
#include "format.h"
#include "jobcells.h"
#include "backend/memory.h"
#include "ui.h"

#include <SDL3/SDL.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TITLE_MIN_WIDTH 240
#define OUTCOME_MIN_WIDTH 200
#define CHART_HEIGHT 220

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
    return !s->plan->error ? s->plan : NULL;
}

/* (the view's own: it has only its stages, and their jobs hold their tags) */
static void free_early(lab_plan_view *v) {
    size_t i;
    for (i = 0; v->early && i < v->early->count; i++) lab_job_let_go(&v->early->stages[i].job);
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
    if (!list || list->error) return NULL;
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
        lab_job_hold(&x->job);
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

/* Without a list (from Home, say): the stage of the user's job that runs, and how far it is. */
static lab_plan *early_from_live(const lab_status *s, const lab_jobs_wanted *w, const char *job) {
    const lab_live *l = s ? &s->live : NULL;
    lab_plan *p;
    lab_job *j;
    if (!l || !l->id[0] || !l->stage || !l->batch[0] || strcmp(l->model, w->model)) return NULL;
    if ((w->batch[0] && strcmp(w->batch, l->batch)) || (*job && strcmp(job, l->id))) return NULL;
    if ((p = calloc(1, sizeof *p)) == NULL) return NULL;
    if ((p->stages = calloc(1, sizeof *p->stages)) == NULL) {
        free(p);
        return NULL;
    }
    snprintf(p->model, sizeof p->model, "%s", w->model);
    snprintf(p->project, sizeof p->project, "%s", w->project[0] ? w->project : s->role_project);
    snprintf(p->batch, sizeof p->batch, "%s", l->batch);
    p->total = l->stages;
    lab_live_set(&p->live, l); /* (it holds its phase: lab_plan_free lets go of it) */
    p->count = 1;
    p->stages[0].k = l->stage;
    j = &p->stages[0].job;
    snprintf(j->id, sizeof j->id, "%s", l->id);
    snprintf(j->state, sizeof j->state, "running");
    snprintf(j->owner, sizeof j->owner, "%s", s->user);
    snprintf(j->model, sizeof j->model, "%s", l->model);
    snprintf(j->batch, sizeof j->batch, "%s", l->batch);
    snprintf(j->project, sizeof j->project, "%s", p->project);
    j->stage = l->stage;
    j->stages = l->stages;
    j->done = l->done;
    j->loss = j->val = NAN;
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
        if (x->failure) snprintf(out, n, "%s: %s", lab_job_state(&x->job), x->failure);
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
    0, stage_state}; /* (in pages as the other tables) */

/* ------------------------------------------------------------ what it says */

/* (round 6a) its stages that wait, and are paused: by the user (batch pause, jobs pause) or by the server */
static size_t paused_of(const lab_plan *p) {
    size_t i, count = 0;
    for (i = 0; i < p->count; i++) count += lab_job_waits(p->stages[i].job.state) && p->stages[i].job.is_paused;
    return count;
}

static void show_hero(lab_plan_view *v, const lab_plan *p) {
    char text[400], paused[48] = "";
    size_t i, ended = 0;
    int works = p->live.id[0] != '\0';
    for (i = 0; i < p->count; i++) ended += lab_job_has_ended(p->stages[i].job.state) != 0;
    if (paused_of(p)) snprintf(paused, sizeof paused, " · %zu paused", paused_of(p));
    if (works && p->live.stage > 0 && ended < (size_t)p->live.stage - 1) ended = (size_t)p->live.stage - 1; /* (before) */
    lab_clear(v->hero.marks);
    if (p->count)
        lab_state_mark(v->hero.marks, works ? "running" : ended == p->count ? "ended" : "waiting", theme_of(v));
    if (!p->count) snprintf(text, sizeof text, "No job of this model is running or waiting, and it has had no plan");
    else if (p->batch[0])
        snprintf(text, sizeof text, "%lld stage%s · %zu ended%s · batch %s · project %s", p->total,
                 p->total == 1 ? "" : "s", ended, paused, p->batch, p->project);
    else
        snprintf(text, sizeof text, "%zu job%s, one after the other, and no plan · %zu ended · project %s", p->count,
                 p->count == 1 ? "" : "s", ended, p->project);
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

static void show_copying(lab_plan_view *v, const lab_plan *p);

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
    show_copying(v, p);
    lab_table_show(&v->stages, p->count);
}

/* ------------------------------------------------------- copy and export */

static void json_time(lab_json *j, const char *key, long long seconds) {
    lab_json_key(j, key);
    if (seconds > 0) lab_json_unsigned(j, (unsigned long long)seconds);
    else lab_json_null(j);
}

static void json_loss(lab_json *j, const char *key, double loss) {
    char text[40];
    lab_json_key(j, key);
    if (isnan(loss)) {
        lab_json_null(j);
        return;
    }
    snprintf(text, sizeof text, "%.9g", loss);
    lab_json_number(j, text);
}

/* The plan, with all its stages or (only not NULL) that one: what its table shows, as JSON. NULL: no memory. */
static char *plan_json(const lab_plan *p, const lab_stage *only) {
    lab_json j = {0};
    size_t i;
    lab_json_open(&j, '{');
    lab_json_key(&j, "project");
    lab_json_string(&j, p->project);
    lab_json_key(&j, "model");
    lab_json_string(&j, p->model);
    lab_json_key(&j, "batch");
    if (p->batch[0]) lab_json_string(&j, p->batch);
    else lab_json_null(&j);
    lab_json_key(&j, "stages");
    lab_json_unsigned(&j, (unsigned long long)(p->total > 0 ? p->total : 0));
    lab_json_key(&j, "jobs");
    lab_json_open(&j, '[');
    for (i = 0; i < p->count; i++) {
        const lab_stage *x = &p->stages[i];
        if (only && x != only) continue;
        lab_json_open(&j, '{');
        lab_json_key(&j, "stage");
        lab_json_unsigned(&j, (unsigned long long)(x->k > 0 ? x->k : 0));
        lab_json_key(&j, "job");
        lab_json_string(&j, x->job.id);
        lab_json_key(&j, "state");
        lab_json_string(&j, x->job.state);
        lab_json_key(&j, "version");
        if (x->job.version[0]) lab_json_string(&j, x->job.version);
        else lab_json_null(&j);
        json_loss(&j, "loss", loss_of(p, x));
        json_loss(&j, "val_loss", val_of(p, x));
        json_time(&j, "created", x->job.created);
        json_time(&j, "started", x->job.started);
        json_time(&j, "finished", x->job.finished);
        lab_json_key(&j, "failure");
        if (x->failure) lab_json_string(&j, x->failure);
        else lab_json_null(&j);
        lab_json_close(&j, '}');
    }
    lab_json_close(&j, ']');
    lab_json_close(&j, '}');
    lab_text_add(&j.out, "\n", 1);
    if (j.out.is_broken) lab_text_free(&j.out);
    return j.out.s;
}

static void note(lab_plan_view *v, const char *text, int is_wrong) {
    const nodis_theme *t = theme_of(v);
    lab_str(v->note, "text", text);
    lab_color(v->note, "color", is_wrong ? t->danger_text : t->text_muted);
}

/* (round 6a) the user's role in the plan's project */
static const char *role_in(const lab_status *s, const char *project) {
    size_t i;
    if (!strcmp(project, s->role_project)) return s->role;
    for (i = 0; i < s->project_count; i++)
        if (!strcmp(s->projects[i].name, project)) return s->projects[i].role;
    return "";
}

/* (round 6a) what of the plan's stages that wait the user may pause, or resume: a batch-pause server's */
static int may_hold(const lab_plan_view *v, const lab_plan *p, int paused) {
    const lab_status *s = v->app->status;
    size_t i;
    if (!s || !s->can.batch_pause || s->local || !p->batch[0]) return 0;
    for (i = 0; i < p->count; i++) {
        const lab_job *j = &p->stages[i].job;
        if (lab_job_waits(j->state) && !j->is_paused == !paused && lab_may_steer(s, role_in(s, p->project), j->owner))
            return 1;
    }
    return 0;
}

/* the buttons, as it is now */
static void show_copying(lab_plan_view *v, const lab_plan *p) {
    int may = p && p->count && !v->is_exporting;
    const lab_status *s = v->app->status;
    int measures = p && p->count && s && s->can.job_metrics && !s->local; /* (round 6a) */
    lab_place(v->hero.buttons, v->pause, v->copy_all, p && may_hold(v, p, 0));
    lab_place(v->hero.buttons, v->resume, v->copy_all, p && may_hold(v, p, 1));
    lab_enable(v->pause, !v->is_holding);
    lab_enable(v->resume, !v->is_holding);
    lab_place(v->hero.buttons, v->copy_all, v->save, p && p->count);
    lab_place(v->hero.buttons, v->save, NULL, p && p->count);
    lab_place(v->hero.buttons, v->metrics, NULL, measures);
    lab_enable(v->metrics, !v->is_measuring);
    lab_place(v->hero.buttons, v->note, v->copy_all, p && p->count);
    lab_place(v->live.head, v->copy, NULL, p && p->live.id[0]);
    lab_enable(v->copy_all, may);
    lab_enable(v->save, may);
    lab_enable(v->copy, may);
}

static void end_export(lab_plan_view *v) {
    lab_export_free(v->export);
    v->export = NULL;
    v->is_exporting = 0;
    if (v->view) show_copying(v, known(v) ? known(v) : v->early);
}

/* how it went: in the plan it is of while that is open; a failure, when it is not, in a message of its own */
static void tell_export(lab_plan_view *v, const char *text, int is_wrong) {
    if (v->view && !strcmp(v->wanted.model, v->exported)) note(v, text, is_wrong);
    else if (is_wrong && *text)
        lab_check(nodis_window_alert(v->app->win, v->is_copy ? "The plan is not copied" : "The plan is not exported",
                                     text, "Close", NULL, NULL));
}

static void on_exported(const char *error, const char *text, void *user) {
    lab_plan_view *v = user;
    if (error) tell_export(v, error, 1);
    else if (v->is_copy && !SDL_SetClipboardText(text)) tell_export(v, LAB_NO_CLIPBOARD, 1);
    else tell_export(v, lab_or_none(v->saved), 0);
    end_export(v);
}

/* It has its place: write it. */
static void write_export(lab_plan_view *v) {
    lab_export *x = v->export;
    v->export = NULL;
    tell_export(v, v->is_copy ? "Copying…" : "Exporting…", 0);
    lab_backend_export(v->app->backend, x, on_exported, v);
}

static void on_file(nodis_window *win, nodis_status status, const char *const *paths, size_t count, void *user) {
    lab_plan_view *v = user;
    size_t n;
    (void)win;
    if (!v->export) return; /* (the window is closing) */
    if (status != NODIS_OK || !count) {
        tell_export(v, status != NODIS_OK ? lab_no_file_dialog() : "", status != NODIS_OK);
        end_export(v);
        return;
    }
    n = strlen(paths[0]);
    if (lab_say(&v->export->file, "%s%s", paths[0], n > 5 && !SDL_strcasecmp(paths[0] + n - 5, ".json") ? "" : ".json") ||
        lab_say(&v->saved, "The plan is in %s", v->export->file)) { /* (whole) */
        tell_export(v, "Out of memory", 1);
        end_export(v);
        return;
    }
    write_export(v);
}

/* All its stages, or only this one: to the clipboard, or into a file that the user chooses. */
static void start_export(lab_plan_view *v, const lab_stage *only, int is_copy) {
    static const nodis_file_filter filter = {"JSON", "json"};
    const lab_plan *p = known(v) ? known(v) : v->early;
    char name[LAB_NAME_SIZE + 16]; /* plan-MODEL.json */
    lab_export *x;
    if (v->is_exporting || !p || !p->count) return;
    x = calloc(1, sizeof *x);
    if (x) x->text = plan_json(p, only);
    if (!x || !x->text) {
        free(x);
        note(v, "Out of memory", 1);
        return;
    }
    v->export = x;
    v->is_copy = is_copy;
    v->is_exporting = 1;
    snprintf(v->exported, sizeof v->exported, "%s", v->wanted.model);
    show_copying(v, p);
    if (is_copy) {
        if (only) lab_say(&v->saved, "Stage %lld is copied", only->k);
        else lab_say(&v->saved, "The plan is copied");
        write_export(v);
        return;
    }
    note(v, "Choosing a file…", 0);
    snprintf(name, sizeof name, "plan-%s.json", p->model[0] ? p->model : v->wanted.model);
    lab_check(nodis_window_save_file(v->app->win, &filter, 1, name, on_file, v));
}

static void on_copy(nodis_event *ev, void *user) {
    lab_plan_view *v = user;
    const lab_plan *p = known(v) ? known(v) : v->early;
    size_t i;
    (void)ev;
    for (i = 0; p && i < p->count; i++)
        if (is_live(p, &p->stages[i])) start_export(v, &p->stages[i], 1);
}

static void on_copy_all(nodis_event *ev, void *user) {
    (void)ev;
    start_export(user, NULL, 1);
}

static void on_save(nodis_event *ev, void *user) {
    (void)ev;
    start_export(user, NULL, 0);
}

/* ------------------------------------------------- (round 6a) pause, resume */

static void on_held(const char *error, void *user) {
    lab_plan_view *v = user;
    int paused = v->is_holding == 1;
    v->is_holding = 0;
    if (!v->view) return;
    if (error) note(v, error, 1);
    else if (paused) note(v, "The plan is paused: the stage that runs ends, and the next ones wait until it is resumed", 0);
    else note(v, "The plan goes on", 0);
    show_copying(v, known(v));
}

static void hold(lab_plan_view *v, int pause) {
    const lab_plan *p = known(v);
    lab_change c = {LAB_CHANGE_PAUSE_BATCH, NULL, "", "", 0, 0, NULL};
    if (!p || !p->batch[0] || v->is_holding) return;
    c.kind = pause ? LAB_CHANGE_PAUSE_BATCH : LAB_CHANGE_RESUME_BATCH;
    c.name = p->batch;
    v->is_holding = pause ? 1 : 2;
    note(v, pause ? "Pausing…" : "Resuming…", 0);
    show_copying(v, p);
    lab_backend_change(v->app->backend, &c, on_held, v);
}

static void on_pause(nodis_event *ev, void *user) {
    (void)ev;
    hold(user, 1);
}

static void on_resume(nodis_event *ev, void *user) {
    (void)ev;
    hold(user, 0);
}

/* --------------------------------------------- (round 6a) the stages' metrics */

static void on_measured(const char *error, const json *step, const char *out, void *user) {
    lab_plan_view *v = user;
    char *text = NULL;
    (void)out;
    v->is_measuring = 0;
    if (!error)
        lab_say(&text, "Every epoch of %s stage%s, %s row%s, is in %s", json_text(json_get(step, "stages")),
                strcmp(json_text(json_get(step, "stages")), "1") ? "s" : "", json_text(json_get(step, "rows")),
                strcmp(json_text(json_get(step, "rows")), "1") ? "s" : "", lab_or_none(v->metrics_file));
    if (v->view && !strcmp(v->wanted.model, v->exported)) {
        note(v, error ? error : text ? text : "Out of memory", error != NULL);
        show_copying(v, known(v));
    } else if (error) {
        lab_check(nodis_window_alert(v->app->win, "The metrics are not exported", error, "Close", NULL, NULL));
    }
    free(text);
}

static void on_metrics_file(nodis_window *win, nodis_status status, const char *const *paths, size_t count,
                            void *user) {
    lab_plan_view *v = user;
    const lab_plan *p = known(v);
    const char *words[6] = {"status", NULL, "--export", NULL, "--format", NULL};
    lab_question q = {0};
    size_t n;
    int is_json;
    (void)win;
    if (!v->is_measuring) return; /* (another plan is open now) */
    if (!v->view || !p || status != NODIS_OK || !count) {
        v->is_measuring = 0;
        if (v->view) note(v, status != NODIS_OK ? lab_no_file_dialog() : "", status != NODIS_OK);
        if (v->view) show_copying(v, p);
        return;
    }
    n = strlen(paths[0]);
    is_json = n > 5 && !SDL_strcasecmp(paths[0] + n - 5, ".json");
    free(v->metrics_file);
    v->metrics_file = NULL;
    if (lab_say(&v->metrics_file, "%s%s", paths[0],
                is_json || (n > 4 && !SDL_strcasecmp(paths[0] + n - 4, ".csv")) ? "" : ".csv")) {
        v->is_measuring = 0;
        note(v, "Out of memory", 1);
        return;
    }
    words[1] = p->model;
    words[3] = v->metrics_file;
    words[5] = is_json ? "json" : "csv";
    q.words = words;
    q.count = 6;
    q.project = p->project;
    snprintf(v->exported, sizeof v->exported, "%s", v->wanted.model);
    note(v, "Exporting the metrics…", 0);
    lab_backend_ask(v->app->backend, &q, on_measured, v);
}

static void on_metrics(nodis_event *ev, void *user) {
    static const nodis_file_filter filters[] = {{"CSV", "csv"}, {"JSON", "json"}};
    lab_plan_view *v = user;
    const lab_plan *p = known(v);
    char name[LAB_NAME_SIZE + 24]; /* metrics-MODEL.csv */
    (void)ev;
    if (!p || v->is_measuring) return;
    v->is_measuring = 1;
    show_copying(v, p);
    note(v, "Choosing a file…", 0);
    snprintf(name, sizeof name, "metrics-%s.csv", p->model[0] ? p->model : v->wanted.model);
    lab_check(nodis_window_save_file(v->app->win, filters, 2, name, on_metrics_file, v));
}

/* --------------------------------------------------------------- building */

static void build_chart(lab_plan_view *v, const nodis_theme *t) {
    lab_card_build(&v->losses, "The loss that each stage ended with", t);
    lab_num(v->losses.panel, "grow", 0);
    v->chart = lab_node(v->losses.body, "chart");
    lab_num(v->chart, "height", CHART_HEIGHT);
    lab_str(v->chart, "x_label", "stage");
    lab_str(v->chart, "legend", "top"); /* (above the plot: it covers nothing) */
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
    v->note = lab_wrap(lab_muted(v->hero.buttons, "", t));
    v->copy_all = lab_quiet_button(v->hero.buttons, "Copy all");
    lab_str(v->copy_all, "tooltip", "Copy the plan and all its stages as JSON");
    lab_on_click(v->copy_all, on_copy_all, v);
    v->save = lab_quiet_button(v->hero.buttons, "Export");
    lab_str(v->save, "tooltip", "Save the plan and all its stages as a JSON file");
    lab_on_click(v->save, on_save, v);
    v->metrics = lab_quiet_button(v->hero.buttons, "Export metrics…"); /* (round 6a) */
    lab_str(v->metrics, "tooltip", "Save every epoch of each stage, its losses and accuracies, as CSV or JSON");
    lab_on_click(v->metrics, on_metrics, v);
    v->pause = lab_quiet_button(v->hero.buttons, "Pause after this stage");
    lab_str(v->pause, "tooltip", "The stage that runs ends; the next ones wait until the plan is resumed");
    lab_on_click(v->pause, on_pause, v);
    v->resume = lab_quiet_button(v->hero.buttons, "Resume");
    lab_str(v->resume, "tooltip", "The stages that wait go on");
    lab_on_click(v->resume, on_resume, v);
    lab_card_build(&v->told, "What the server has queued", t);
    lab_num(v->told.panel, "grow", 0);
    v->told_text = lab_paragraph(v->told.body, "", t->text);
    v->known = lab_node(v->content, "known");
    lab_num(v->known, "gap", t->spacing[4]);
    lab_live_build(&v->live, t);
    lab_num(v->live.panel, "grow", 0);
    lab_spacer(v->live.head);
    v->copy = lab_quiet_button(v->live.head, "Copy");
    lab_str(v->copy, "tooltip", "Copy this stage as JSON");
    lab_on_click(v->copy, on_copy, v);
    build_chart(v, t);
    lab_table_build(&v->stages, app->win, v->known, &stages_kind, v);
    lab_detach(v->known);
    v->loading = lab_loading("Loading the plan", t);
}

void lab_plan_view_free(lab_plan_view *v) {
    struct lab_app *app = v->app;
    lab_jobs_wanted wanted = v->wanted;
    free_early(v);
    lab_export_free(v->export); /* (the window is closing: a file was being chosen, what comes of that is dropped) */
    free(v->saved);
    v->saved = NULL;
    if (!nodis_node_parent(v->note)) nodis_node_free(v->note);
    if (!nodis_node_parent(v->copy_all)) nodis_node_free(v->copy_all);
    if (!nodis_node_parent(v->save)) nodis_node_free(v->save);
    if (!nodis_node_parent(v->metrics)) nodis_node_free(v->metrics);
    if (!nodis_node_parent(v->pause)) nodis_node_free(v->pause);
    if (!nodis_node_parent(v->resume)) nodis_node_free(v->resume);
    free(v->metrics_file);
    if (!nodis_node_parent(v->copy)) nodis_node_free(v->copy);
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
    say(v, p ? "" : lab_or_none(s->plan->error), theme_of(v)->danger_text);
    lab_place(v->content, v->known, NULL, p && p->count);
}

/* "Jobs › Plan of xor", or from a job "Jobs › j1460 › Plan of xor" */
static void show_way(lab_plan_view *v, const char *job) {
    char text[160 + LAB_NAME_SIZE];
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
    lab_plan_view kept = *v; /* (what is copied or exported goes on) */
    if (v->is_measuring) lab_backend_forget_questions(v->app->backend, v); /* (round 6a: the file is written still) */
    v->export = NULL;
    v->saved = NULL;
    lab_plan_view_free(v); /* (another one is built anew, with nothing else of the one before) */
    v->export = kept.export;
    v->is_exporting = kept.is_exporting;
    v->is_copy = kept.is_copy;
    v->saved = kept.saved;
    memcpy(v->exported, kept.exported, sizeof v->exported);
    v->wanted = w ? *w : nothing;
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
    if (w && !v->early) v->early = early_from_live(v->app->status, &v->wanted, job);
    if (v->early) { /* at once, and the rest as it comes */
        lab_detach(v->loading);
        show_all(v, v->early);
        lab_place(v->content, v->known, NULL, 1);
    }
}
