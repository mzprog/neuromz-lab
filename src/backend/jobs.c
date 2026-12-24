/* jobs.c — the user's jobs that run on a server, with the figures of the neuromz program's `jobs wait MODEL`: how far
 * a job is, its losses, the time left for it and for its plan. */
#include "server.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define MAX_RUNNING 50 /* as many as `jobs list` asks for */
#define MAX_JOBS 1000  /* the most that a server lists at once */

static double number_or(const nmzp_val *map, const char *key, double none) {
    double d;
    return nmzp_get_num(map, key, &d) ? d : none;
}

static long long int_or_0(const nmzp_val *map, const char *key) {
    long long i;
    return nmzp_get_int(map, key, &i) ? i : 0;
}

static int text_is(const nmzp_val *map, const char *key, const char *want) {
    const char *s = nmzp_get_str(map, key);
    return s && !strcmp(s, want);
}

static int ask_status(lab_server *v, const char *id, nmzp_val **out, nmzp_error *e) {
    lab_request r;
    lab_request_begin(&r, "jobs.status", v->project);
    nmzp_mw_kstr(&r.w, "id", id);
    return lab_request_send(v, &r, out, e);
}

/* ------------------------------------------------------------ its progress */

/* It is in this epoch, with this part of the epoch done. Neither goes back. */
static void move_to(lab_job *j, long long epoch, double part) {
    if (j->epochs > 0 && epoch > j->epochs) epoch = j->epochs;
    if (epoch > j->epoch) j->epoch = epoch;
    if (j->epochs > 0) {
        double done = ((double)(epoch - 1) + (part > 1 ? 1 : part)) / (double)j->epochs;
        if (done > j->done) j->done = done;
    }
}

/* "training 45%", or without a total only what it does */
static void set_phase(lab_job *j, const char *what, long long done, long long total) {
    if (total > 0) snprintf(j->phase, sizeof j->phase, "%s %d%%", what, (int)(100 * done / total));
    else snprintf(j->phase, sizeof j->phase, "%s", what);
}

static void read_training(lab_job *j, const nmzp_val *progress) {
    const char *phase = nmzp_get_str(progress, "phase");
    long long ended = int_or_0(progress, "epoch"), batch = int_or_0(progress, "batch"),
              batches = int_or_0(progress, "batches");
    int between = !phase && ended > 0 && (batch <= 0 || batch >= batches); /* (a server before 1.2 names no phase) */
    long long epoch = between ? ended : ended + 1;
    j->epochs = int_or_0(progress, "epochs");
    j->loss = number_or(progress, "loss", NAN);
    j->val = number_or(progress, "val_loss", NAN);
    if (epoch < j->epoch) return; /* an epoch that is over */
    if (between || (phase && strcmp(phase, "training"))) { /* its mini-batches are done */
        move_to(j, epoch, 1);
        set_phase(j, between ? "" : phase, int_or_0(progress, "phase_done"), int_or_0(progress, "phase_total"));
    } else {
        move_to(j, epoch, batches > 0 ? (double)batch / (double)batches : 0);
        set_phase(j, "training", batch, batches);
    }
}

/* a prediction or an importance job: how many rows or passes */
static void read_counting(lab_job *j, const nmzp_val *job) {
    const char *unit = nmzp_get_str(job, "unit");
    long long done = int_or_0(job, "done"), total = int_or_0(job, "total");
    char what[48];
    if (!unit) unit = "done";
    if (total > 0) snprintf(what, sizeof what, "%s %lld/%lld", unit, done, total);
    else snprintf(what, sizeof what, "%s %lld", unit, done);
    set_phase(j, what, done, total);
    j->done = total > 0 ? (double)done / (double)total : 0;
}

/* the time left at the pace so far, once a little is done; a plan's next stages take as long as those before */
static void read_time_left(lab_server *v, double elapsed) {
    lab_job *j = &v->job;
    double stage = v->stages_done ? v->stage_s / v->stages_done : j->done >= 0.01 ? elapsed / j->done : -1;
    int known = j->done >= 0.02 && j->done < 1 && elapsed >= 0.5;
    j->left_s = known ? elapsed * (1 - j->done) / j->done : -1;
    j->plan_left_s = known && j->stages && stage >= 0 ? j->left_s + stage * (double)(j->stages - j->stage) : -1;
}

static void read_progress(lab_server *v, const nmzp_val *job) {
    const nmzp_val *progress = nmzp_get(job, "progress");
    if (nmzp_is_nil(progress)) snprintf(v->job.phase, sizeof v->job.phase, "preparing");
    else if (nmzp_get_str(job, "type") && !text_is(job, "type", "train")) read_counting(&v->job, job);
    else read_training(&v->job, progress);
    read_time_left(v, number_or(progress, "elapsed_s", 0));
}

/* ---------------------------------------------------------------- its plan */

/* the stages of its plan that ended before it: their times, and the last one's validation loss */
static int read_plan(lab_server *v, const char *batch, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    const nmzp_val *items;
    char last[sizeof v->job.id] = "";
    long long last_stage = 0;
    size_t i;
    lab_request_begin(&r, "jobs.list", v->project);
    nmzp_mw_kint(&r.w, "limit", MAX_JOBS);
    if (lab_request_send(v, &r, &a, e)) return -1;
    items = nmzp_get(a, "items");
    for (i = 0; items && i < items->n; i++) {
        const nmzp_val *job = items->items[i];
        long long stage = int_or_0(nmzp_get(job, "stage"), "k");
        double elapsed;
        if (!text_is(job, "batch", batch) || !text_is(job, "model", v->job.model) || !stage || stage >= v->job.stage)
            continue;
        if (stage > last_stage) {
            last_stage = stage;
            lab_get_text(job, "id", last, sizeof last);
        }
        if (text_is(job, "state", "succeeded") && nmzp_get_num(nmzp_get(job, "progress"), "elapsed_s", &elapsed)) {
            v->stage_s += elapsed;
            v->stages_done++;
        }
    }
    nmzp_val_free(a);
    if (!last[0]) return 0;
    if (ask_status(v, last, &a, e)) return -1;
    v->job.last_val = number_or(nmzp_get(a, "result"), "val_loss", NAN);
    nmzp_val_free(a);
    return 0;
}

/* --------------------------------------------------------------- the look */

/* the user's jobs that run: how many, and the first of them into *first and *batch (its plan's, or "") */
static int find_running(lab_server *v, lab_status *s, lab_job *first, char *batch, size_t batchn, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    const nmzp_val *items;
    size_t i;
    memset(first, 0, sizeof *first);
    lab_request_begin(&r, "jobs.list", v->project);
    nmzp_mw_kstr(&r.w, "state", "running");
    nmzp_mw_kint(&r.w, "limit", MAX_RUNNING);
    if (lab_request_send(v, &r, &a, e)) return -1;
    items = nmzp_get(a, "items");
    s->running = 0;
    for (i = 0; items && i < items->n; i++) { /* the newest first: the last one stays */
        const nmzp_val *job = items->items[i], *stage = nmzp_get(job, "stage");
        if (!text_is(job, "owner", s->user)) continue; /* (another member's of the project) */
        s->running++;
        lab_get_text(job, "id", first->id, sizeof first->id);
        lab_get_text(job, "model", first->model, sizeof first->model);
        first->stage = int_or_0(stage, "k");
        first->stages = int_or_0(stage, "n");
        lab_get_text(job, "batch", batch, batchn);
    }
    first->loss = first->val = first->last_val = NAN;
    nmzp_val_free(a);
    return 0;
}

static int look(lab_server *v, lab_status *s, nmzp_error *e) {
    nmzp_val *a;
    lab_job first;
    char batch[64] = "";
    if (find_running(v, s, &first, batch, sizeof batch, e)) return -1;
    if (strcmp(first.id, v->job.id)) { /* another than at the last look */
        v->job = first;
        v->stage_s = 0;
        v->stages_done = 0;
        if (first.stage && read_plan(v, batch, e)) return -1;
    }
    if (!s->running) return 0;
    if (ask_status(v, v->job.id, &a, e)) return -1;
    read_progress(v, a);
    nmzp_val_free(a);
    return 0;
}

int lab_server_check_jobs(lab_server *v, lab_status *s, nmzp_error *e) {
    int failed = look(v, s, e);
    if (failed) v->job.id[0] = '\0'; /* read it all again */
    if (failed && e->code == NMZP_E_NOT_FOUND) { /* it was deleted between two of the requests */
        s->running = 0;
        failed = 0;
    }
    s->job = v->job;
    return failed;
}
