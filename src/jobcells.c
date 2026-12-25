/* jobcells.c — what is said about a job, as the neuromz program's `jobs list` and `jobs wait` say it. */
#include "jobcells.h"

#include "backend/states.h"
#include "card.h"
#include "format.h"
#include "ui.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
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
    switch (column) {
    case LAB_JOB_ID: snprintf(out, n, "%s", j->id); break;
    case LAB_JOB_MODEL: snprintf(out, n, "%s", j->model); break;
    case LAB_JOB_TYPE: snprintf(out, n, "%s", j->type); break;
    case LAB_JOB_STATE: snprintf(out, n, "%s", j->is_paused ? "paused" : j->state); break;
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

void lab_live_show(nodis_node *body, const lab_live *j, const nodis_theme *t) {
    nodis_node *n;
    char text[256];
    if (j->stage)
        snprintf(text, sizeof text, "plan of %lld stages · stage %lld/%lld%s%s", j->stages, j->stage, j->stages,
                 j->phase[0] ? " · " : "", j->phase);
    else snprintf(text, sizeof text, "%s", j->phase);
    lab_paragraph(body, text, t->text_muted);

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
    add_number(n, "Loss", 5, j->loss, t);
    add_number(n, "Validation loss", 5, j->val, t);
    add_number(n, "Last val", 6, j->last_val, t);
    add_duration(n, j->stage ? "Stage left" : "Time left", j->left_s, t);
    add_duration(n, j->stage ? "Plan left" : "All jobs left", j->plan_left_s, t);
}
