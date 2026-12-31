/* jobcells.c — what is said about a job, as the neuromz program's `jobs list` and `jobs wait` say it. */
#include "jobcells.h"

#include "backend/text.h"

#include "backend/states.h"
#include "format.h"
#include "ui.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------- in a table */

/* how far a job is, in a few words */
static void format_progress(const lab_job *j, char *out, size_t n) {
    char time[48];
    if (!strcmp(j->state, "preparing")) {
        lab_format_duration(j->setup_s, time, sizeof time);
        snprintf(out, n, "preparing %s", time);
    } else if (lab_job_works(j->state)) {
        lab_format_duration(j->done > 0 ? j->elapsed_s * (1 - j->done) / j->done : 0, time, sizeof time);
        if (j->done > 0) snprintf(out, n, "%d%%, %s left", (int)(100 * j->done), time);
        else snprintf(out, n, "starting");
    } else if (lab_job_waits(j->state)) {
        if (j->is_paused) snprintf(out, n, "paused");
        else if (j->after[0]) snprintf(out, n, "after %s", j->after);
        else snprintf(out, n, "%s", j->is_waiting ? "waiting" : "next");
    } else if (!strcmp(j->state, "succeeded")) {
        lab_format_duration(j->elapsed_s, time, sizeof time);
        snprintf(out, n, "done in %s", time);
    } else if (j->done > 0) {
        snprintf(out, n, "stopped at %d%%", (int)(100 * j->done));
    }
}

void lab_job_cell(const lab_job *j, int column, char *out, size_t n) {
    size_t used = 0;
    const char *from;
    switch (column) {
    case LAB_JOB_ID: snprintf(out, n, "%s", j->id); break;
    case LAB_JOB_MODEL: snprintf(out, n, "%s", j->model); break;
    case LAB_JOB_TYPE: snprintf(out, n, "%s", j->type); break;
    case LAB_JOB_STATE: snprintf(out, n, "%s", lab_job_state(j)); break;
    case LAB_JOB_STAGE:
        if (j->stage) snprintf(out, n, "%lld/%lld", j->stage, j->stages);
        break;
    case LAB_JOB_DATASET: snprintf(out, n, "%s", j->dataset); break;
    case LAB_JOB_PROGRESS: format_progress(j, out, n); break;
    case LAB_JOB_HOW_FAR:
        if (strcmp(j->state, "succeeded")) format_progress(j, out, n);
        else snprintf(out, n, "done");
        break;
    case LAB_JOB_STARTED:
        if (j->started) lab_format_time(j->started, out, n);
        break;
    case LAB_JOB_DURATION:
        if (j->elapsed_s > 0) lab_format_duration(j->elapsed_s, out, n);
        break;
    case LAB_JOB_OWNER: snprintf(out, n, "%s", j->owner); break;
    case LAB_JOB_PLACE:
        if (j->place) snprintf(out, n, "%lld", j->place);
        break;
    case LAB_JOB_VERSION: snprintf(out, n, "%s", j->version); break;
    case LAB_JOB_PROJECT: snprintf(out, n, "%s", j->project); break;
    case LAB_JOB_TAGS: /* "a, b, c"; cut as snprintf cuts when it does not fit (the table asks again with more room) */
        for (from = j->tags ? j->tags : ""; *from && used + 1 < n; from++) {
            out[used++] = *from;
            if (*from == ',' && used + 1 < n) out[used++] = ' ';
        }
        if (n) out[used] = '\0';
        break;
    default: lab_format_time(j->created, out, n); break;
    }
}

int lab_job_number(const lab_job *j, int column, long long *out) {
    switch (column) {
    case LAB_JOB_STAGE: *out = j->stage; return 1;
    case LAB_JOB_PROGRESS:
    case LAB_JOB_HOW_FAR: *out = (long long)(1e6 * j->done); return 1;
    case LAB_JOB_STARTED: *out = j->started; return 1;
    case LAB_JOB_DURATION: *out = (long long)(1000 * j->elapsed_s); return 1;
    case LAB_JOB_PLACE: *out = j->place ? j->place : INT64_MAX; return 1; /* (those that wait come first) */
    case LAB_JOB_CREATED: *out = j->created; return 1;
    default: return 0;
    }
}

void lab_batch_jobs(const lab_batch *b, char *out, size_t n) {
    char finished[32], jobs[32], held[32], expected[32];
    size_t used;
    lab_format_count(b->finished, finished, sizeof finished);
    lab_format_count(b->jobs, jobs, sizeof jobs);
    lab_format_count(b->held, held, sizeof held);
    lab_format_count(b->expected - b->jobs, expected, sizeof expected);
    if (b->jobs) used = (size_t)snprintf(out, n, "%s of %s finished", finished, jobs);
    else used = (size_t)snprintf(out, n, "none yet");
    if (b->held && used < n) used += (size_t)snprintf(out + used, n - used, ", %s held", held);
    if (b->paused && used < n) { /* (round 6a, batch-pause) */
        char paused[32];
        lab_format_count(b->paused, paused, sizeof paused);
        used += (size_t)snprintf(out + used, n - used, ", %s paused", paused);
    }
    if (b->expected > b->jobs && used < n) snprintf(out + used, n - used, ", %s to come", expected);
}

/* ------------------------------------------------------ how a state looks */

#define DOT_SIZE 6

const char *lab_job_state(const lab_job *j) { return j->is_paused ? "paused" : j->state; }

int lab_state_runs(const char *state) { return !strcmp(state, "running"); }

/* `part` of the way from a to b */
static nodis_color mix(nodis_color a, nodis_color b, double part) {
    nodis_color c = a;
    c.r = (unsigned char)(a.r + (b.r - a.r) * part);
    c.g = (unsigned char)(a.g + (b.g - a.g) * part);
    c.b = (unsigned char)(a.b + (b.b - a.b) * part);
    return c;
}

nodis_color lab_state_color(const char *state, const nodis_theme *t) {
    const nodis_color dark = mix(t->surface, t->text_muted, 0.6);
    const struct {
        const char *state;
        nodis_color color;
    } all[] = {
        {"running", t->accent},   {"preparing", t->accent},    {"paused", t->warning_text}, {"queued", t->text_muted},
        {"held", t->text_muted},  {"waiting", t->text_muted},  {"cancelled", dark},
        {"cancelling", dark},     {"failed", t->danger_text},  {"interrupted", t->danger_text},
    };
    size_t i;
    for (i = 0; i < sizeof all / sizeof all[0]; i++)
        if (!strcmp(all[i].state, state)) return all[i].color;
    return t->text;
}

nodis_node *lab_state_dot(nodis_node *parent, const nodis_theme *t) {
    nodis_node *n = lab_row(parent, "state");
    lab_num(n, "width", LAB_STATE_DOT);
    lab_color(lab_dot(n, DOT_SIZE), "background", t->accent);
    return n;
}

void lab_state_mark(nodis_node *parent, const char *state, const nodis_theme *t) {
    if (lab_state_runs(state)) lab_num(lab_state_dot(parent, t), "width", DOT_SIZE); /* (a gap follows) */
    lab_color(lab_mark(parent, state, t), "color", lab_state_color(state, t));
}

void lab_live_build(lab_card *c, const nodis_theme *t) {
    lab_card_build(c, "Running now", t);
    lab_state_dot(c->head, t);
    lab_attach(c->head, c->title); /* (after the dot) */
    lab_color(c->title, "color", lab_state_color("running", t));
}

/* -------------------------------------------------------- one that works */

/* (nothing for a figure that is not known yet) */
static void add_number(nodis_node *parent, const char *name, int digits, double value, const nodis_theme *t) {
    char text[48];
    if (isnan(value)) return;
    snprintf(text, sizeof text, "%.*g", digits, value);
    lab_figure(parent, name, text, t);
}

static void add_duration(nodis_node *parent, const char *name, double seconds, const nodis_theme *t) {
    char text[48];
    if (seconds < 0) return;
    lab_format_duration(seconds, text, sizeof text);
    lab_figure(parent, name, text, t);
}

/* (round 6a) the loss that runs; while a validation pass runs it is the last of training, in another colour, and its
 * tooltip says why */
static void add_loss(nodis_node *parent, const lab_live *j, const nodis_theme *t) {
    char text[48];
    nodis_node *n, *value;
    if (!j->is_validating) {
        add_number(parent, "Loss", 5, j->loss, t);
        return;
    }
    if (isnan(j->loss)) return;
    snprintf(text, sizeof text, "%.5g", j->loss);
    n = lab_node(parent, "figure");
    lab_num(n, "gap", t->spacing[0]);
    lab_muted(n, "Loss", t);
    value = lab_label(n, text);
    lab_color(value, "color", t->warning_text);
    lab_str(n, "tooltip", LAB_VALIDATING);
    lab_str(value, "tooltip", LAB_VALIDATING);
}

void lab_live_show(nodis_node *body, const lab_live *j, const nodis_theme *t) {
    nodis_node *n;
    char text[256], *said = NULL; /* (the phase whole: round 5c had 256 bytes for it) */
    const char *phase = lab_or_none(j->phase);
    if (j->stage)
        lab_say(&said, "plan of %lld stages · stage %lld/%lld%s%s", j->stages, j->stage, j->stages, phase[0] ? " · " : "",
                phase);
    lab_paragraph(body, j->stage ? said ? said : "Out of memory" : phase, t->text_muted);
    free(said);

    n = lab_row(body, "line");
    lab_num(n, "gap", t->spacing[3]);
    lab_num(lab_bar(n, j->done), "grow", 1);
    snprintf(text, sizeof text, "%d%%", (int)(100 * j->done));
    lab_label(n, text);
    if (j->epochs) {
        snprintf(text, sizeof text, "epoch %lld/%lld", j->epoch, j->epochs);
        lab_muted(n, text, t);
    }

    n = lab_row(body, "figures");
    lab_check(nodis_node_set_bool(n, "flex_wrap", 1));
    lab_num(n, "gap", t->spacing[6]);
    /* (as many digits as `jobs wait` prints) */
    add_loss(n, j, t);
    add_number(n, "Validation loss", 5, j->val, t);
    add_number(n, "Last val", 6, j->last_val, t);
    add_duration(n, j->stage ? "Stage left" : "Time left", j->left_s, t);
    add_duration(n, j->stage ? "Plan left" : "All jobs left", j->plan_left_s, t);
}
