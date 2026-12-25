/* jobs.c — the jobs on a server: the lists of them; and of one that works how far it is, its losses, and the time left
 * for it and for its plan, as the neuromz program's `jobs wait` shows them. */
#include "server.h"

#include "states.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_RUNNING 50 /* as many as `jobs list` asks for */
#define PAGE 1000      /* the most that a server lists at once */

static long long int_or_0(const nmzp_val *map, const char *key) { return lab_get_int(map, key, 0); }

static int text_is(const nmzp_val *map, const char *key, const char *want) {
    const char *s = nmzp_get_str(map, key);
    return s && !strcmp(s, want);
}

/* -------------------------------------------------------------- the lists */

/* a job that waits: when it is its turn, and which one of the list it is */
typedef struct waiting {
    double order;
    size_t i;
} waiting;

static int in_turn(const void *pa, const void *pb) {
    const waiting *a = pa, *b = pb;
    return a->order < b->order ? -1 : a->order > b->order;
}

/* what `jobs queue` shows: the least order starts first */
static void number_queue(lab_job *all, waiting *queue, size_t count) {
    size_t k;
    qsort(queue, count, sizeof *queue, in_turn);
    for (k = 0; k < count; k++) all[queue[k].i].place = (long long)k + 1;
}

void lab_read_job(const nmzp_val *item, lab_job *j) {
    const nmzp_val *stage = nmzp_get(item, "stage"), *result = nmzp_get(item, "result");
    char version[200];
    memset(j, 0, sizeof *j);
    lab_get_text(item, "id", j->id, sizeof j->id);
    lab_get_text(item, "type", j->type, sizeof j->type);
    lab_get_text(item, "state", j->state, sizeof j->state);
    lab_get_text(item, "owner", j->owner, sizeof j->owner);
    lab_get_text(item, "model", j->model, sizeof j->model);
    lab_get_text(item, "dataset", j->dataset, sizeof j->dataset);
    lab_get_text(item, "batch", j->batch, sizeof j->batch);
    lab_get_text(item, "after", j->after, sizeof j->after);
    lab_get_text(item, "version_saved", version, sizeof version);
    snprintf(j->version, sizeof j->version, "%.79s", version + strcspn(version, "@"));
    j->created = int_or_0(item, "created");
    j->started = int_or_0(item, "started");
    j->finished = int_or_0(item, "finished");
    j->stage = int_or_0(stage, "k");
    j->stages = int_or_0(stage, "n");
    if (int_or_0(item, "total") > 0) j->done = (double)int_or_0(item, "done") / (double)int_or_0(item, "total");
    nmzp_get_num(nmzp_get(item, "progress"), "elapsed_s", &j->elapsed_s);
    nmzp_get_num(item, "setup_s", &j->setup_s);
    j->loss = lab_get_number(result, "loss");
    j->val = lab_get_number(result, "val_loss");
    nmzp_get_bool(item, "paused", &j->is_paused);
    nmzp_get_bool(item, "model_gone", &j->is_gone);
    j->is_waiting = nmzp_get_str(item, "waiting") != NULL;
}

int lab_server_list_jobs(lab_server *v, const char *project, lab_job **out, size_t *count, nmzp_error *e) {
    char cursor[200] = "";
    waiting *queue = NULL;
    size_t waits = 0;
    *count = 0;
    do {
        lab_request r;
        nmzp_val *a;
        const nmzp_val *items;
        lab_job *more;
        waiting *longer;
        size_t i, n;
        lab_request_begin(&r, "jobs.list", project);
        nmzp_mw_kint(&r.w, "limit", PAGE);
        if (cursor[0]) nmzp_mw_kstr(&r.w, "cursor", cursor);
        if (lab_request_send(v, &r, &a, e)) {
            free(queue);
            return -1;
        }
        items = nmzp_get(a, "items");
        n = items ? items->n : 0;
        more = realloc(*out, (*count + n + 1) * sizeof *more);
        if (more) *out = more;
        longer = realloc(queue, (waits + n + 1) * sizeof *longer);
        if (longer) queue = longer;
        for (i = 0; more && longer && i < n; i++) {
            lab_read_job(items->items[i], &more[*count]);
            if (lab_job_waits(more[*count].state)) {
                queue[waits].order = lab_get_number(items->items[i], "order");
                queue[waits++].i = *count;
            }
            ++*count;
        }
        lab_get_text(a, "next", cursor, sizeof cursor);
        nmzp_val_free(a);
        if (!more || !longer) {
            free(queue);
            return lab_no_memory(e);
        }
    } while (cursor[0]);
    number_queue(*out, queue, waits);
    free(queue);
    return 0;
}

void lab_jobs_free(lab_jobs *j) {
    if (!j) return;
    free(j->all);
    free(j);
}

lab_jobs *lab_jobs_copy(const lab_jobs *j) {
    lab_jobs *c = lab_copy_of(j, sizeof *j);
    if (!c) return NULL;
    c->all = lab_copy_of(j->all, j->count * sizeof *j->all);
    if (c->all) return c;
    free(c);
    return NULL;
}

int lab_server_jobs(lab_server *v, const char *project, lab_jobs **out, nmzp_error *e) {
    lab_jobs *j = calloc(1, sizeof *j);
    *out = NULL;
    if (!j) return lab_no_memory(e);
    snprintf(j->project, sizeof j->project, "%s", project);
    if (lab_server_list_jobs(v, project, &j->all, &j->count, e)) {
        j->count = 0;
        if (lab_note_refusal(v, e, j->error, sizeof j->error)) {
            lab_jobs_free(j);
            return -1;
        }
    }
    *out = j;
    return 0;
}

int lab_server_ask_job(lab_server *v, const char *id, nmzp_val **out, nmzp_error *e) {
    lab_request r;
    lab_request_begin(&r, "jobs.status", ""); /* (an id is one of the whole server) */
    nmzp_mw_kstr(&r.w, "id", id);
    return lab_request_send(v, &r, out, e);
}

/* ------------------------------------------------------------ its progress */

/* It is in this epoch, with this part of the epoch done. Neither goes back. */
static void move_to(lab_live *j, long long epoch, double part) {
    if (j->epochs > 0 && epoch > j->epochs) epoch = j->epochs;
    if (epoch > j->epoch) j->epoch = epoch;
    if (j->epochs > 0) {
        double done = ((double)(epoch - 1) + (part > 1 ? 1 : part)) / (double)j->epochs;
        if (done > j->done) j->done = done;
    }
}

/* "training 45%", or without a total only what it does */
static void set_phase(lab_live *j, const char *what, long long done, long long total) {
    if (total > 0) snprintf(j->phase, sizeof j->phase, "%s %d%%", what, (int)(100 * done / total));
    else snprintf(j->phase, sizeof j->phase, "%s", what);
}

static void read_training(lab_live *j, const nmzp_val *progress) {
    const char *phase = nmzp_get_str(progress, "phase");
    long long ended = int_or_0(progress, "epoch"), batch = int_or_0(progress, "batch"),
              batches = int_or_0(progress, "batches");
    int between = !phase && ended > 0 && (batch <= 0 || batch >= batches); /* (a server before 1.2 names no phase) */
    long long epoch = between ? ended : ended + 1;
    j->epochs = int_or_0(progress, "epochs");
    j->loss = lab_get_number(progress, "loss");
    j->val = lab_get_number(progress, "val_loss");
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
static void read_counting(lab_live *j, const nmzp_val *job) {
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
static void read_time_left(lab_live *j, double elapsed, const lab_pace *pace) {
    double stage = pace && pace->stages ? pace->s / pace->stages : j->done >= 0.01 ? elapsed / j->done : -1;
    int known = j->done >= 0.02 && j->done < 1 && elapsed >= 0.5;
    j->left_s = known ? elapsed * (1 - j->done) / j->done : -1;
    j->plan_left_s = known && pace && j->stages && stage >= 0
                         ? j->left_s + stage * (double)(j->stages - j->stage) : -1;
}

/* It is about this job, of which nothing is known yet. */
static void begin(lab_live *j, const nmzp_val *job) {
    const nmzp_val *stage = nmzp_get(job, "stage");
    memset(j, 0, sizeof *j);
    lab_get_text(job, "id", j->id, sizeof j->id);
    lab_get_text(job, "model", j->model, sizeof j->model);
    j->attempt = int_or_0(job, "attempt");
    j->stage = int_or_0(stage, "k");
    j->stages = int_or_0(stage, "n");
    j->loss = j->val = j->last_val = NAN;
    j->left_s = j->plan_left_s = -1;
}

void lab_read_live(const nmzp_val *job, const lab_pace *pace, lab_live *live) {
    const nmzp_val *progress = nmzp_get(job, "progress");
    double elapsed = lab_get_number(progress, "elapsed_s");
    if (!text_is(job, "id", live->id) || int_or_0(job, "attempt") != live->attempt) begin(live, job);
    if (nmzp_is_nil(progress)) snprintf(live->phase, sizeof live->phase, "preparing");
    else if (nmzp_get_str(job, "type") && !text_is(job, "type", "train")) read_counting(live, job);
    else read_training(live, progress);
    read_time_left(live, isnan(elapsed) ? 0 : elapsed, pace);
}

/* -------------------------------------------------- the user's that runs */

/* the stages of its plan that ended before it: their times, and the last one's validation loss */
static int read_stages(lab_server *v, const char *batch, nmzp_error *e) {
    lab_job *all = NULL;
    size_t count, i;
    long long last = 0;
    int failed = lab_server_list_jobs(v, v->project, &all, &count, e);
    for (i = 0; !failed && i < count; i++) {
        const lab_job *j = &all[i];
        if (strcmp(j->batch, batch) || strcmp(j->model, v->live.model) || !j->stage || j->stage >= v->live.stage)
            continue;
        if (j->stage > last) v->live.last_val = j->val;
        if (j->stage > last) last = j->stage;
        if (strcmp(j->state, "succeeded")) continue;
        v->pace.s += j->elapsed_s;
        v->pace.stages++;
    }
    free(all);
    return failed;
}

/* the user's jobs that run: how many, and the first of them into *first and *batch (its plan's, or "") */
static int find_running(lab_server *v, lab_status *s, lab_live *first, char *batch, size_t batchn, nmzp_error *e) {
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
        const nmzp_val *job = items->items[i];
        if (!text_is(job, "owner", s->user)) continue; /* (another member's of the project) */
        s->running++;
        begin(first, job);
        lab_get_text(job, "batch", batch, batchn);
    }
    nmzp_val_free(a);
    return 0;
}

static int look(lab_server *v, lab_status *s, nmzp_error *e) {
    nmzp_val *a;
    lab_live first;
    char batch[64] = "";
    if (find_running(v, s, &first, batch, sizeof batch, e)) return -1;
    if (strcmp(first.id, v->live.id)) { /* another than at the last look */
        v->live = first;
        memset(&v->pace, 0, sizeof v->pace);
        if (first.stage && read_stages(v, batch, e)) return -1;
    }
    if (!s->running) return 0;
    if (lab_server_ask_job(v, v->live.id, &a, e)) return -1;
    lab_read_live(a, &v->pace, &v->live);
    nmzp_val_free(a);
    return 0;
}

int lab_server_check_jobs(lab_server *v, lab_status *s, nmzp_error *e) {
    int failed = look(v, s, e);
    if (failed) v->live.id[0] = '\0'; /* read it all again */
    if (failed && e->code == NMZP_E_NOT_FOUND) { /* it was deleted between two of the requests */
        s->running = 0;
        failed = 0;
    }
    s->live = v->live;
    return failed;
}

/* ------------------------------------------------------ on the Jobs page */

static lab_job *find_job(const lab_jobs *all, const char *id) {
    size_t i;
    for (i = 0; i < all->count; i++)
        if (!strcmp(all->all[i].id, id)) return &all->all[i];
    return NULL;
}

/* Those that run, into the list. *is_whole: the same ones ran before, and none is between two states. */
static int follow_running(lab_server *v, lab_jobs *all, int *is_whole, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    const nmzp_val *items;
    size_t i, ran = 0, run = 0;
    *is_whole = 1;
    lab_request_begin(&r, "jobs.list", all->project);
    nmzp_mw_kstr(&r.w, "state", "running");
    nmzp_mw_kint(&r.w, "limit", PAGE);
    if (lab_request_send(v, &r, &a, e)) return -1;
    items = nmzp_get(a, "items");
    for (i = 0; i < all->count; i++) {
        int runs = !strcmp(all->all[i].state, "running");
        ran += runs != 0;
        if (!runs && lab_job_works(all->all[i].state)) *is_whole = 0;
    }
    for (i = 0; items && i < items->n; i++) {
        const char *id = nmzp_get_str(items->items[i], "id");
        lab_job *j = id ? find_job(all, id) : NULL;
        if (!j || strcmp(j->state, "running")) *is_whole = 0;
        else lab_read_job(items->items[i], j);
        run++;
    }
    if (run != ran) *is_whole = 0;
    nmzp_val_free(a);
    return 0;
}

static int follow_list(lab_server *v, lab_jobs **all, nmzp_error *e) {
    lab_jobs *now;
    int is_whole;
    if (follow_running(v, *all, &is_whole, e)) return v->client.connected ? 0 : -1;
    if (is_whole) return 0;
    if (lab_server_jobs(v, (*all)->project, &now, e)) return -1;
    lab_jobs_free(*all);
    *all = now;
    return 0;
}

int lab_jobs_are_busy(const lab_status *s) {
    size_t i;
    if (s->job) return !s->job->error[0] && !lab_job_has_ended(s->job->job.state);
    if (s->plan) {
        for (i = 0; i < s->plan->count; i++)
            if (!lab_job_has_ended(s->plan->stages[i].job.state)) return 1;
        return 0;
    }
    for (i = 0; s->jobs && i < s->jobs->count; i++)
        if (!lab_job_has_ended(s->jobs->all[i].state)) return 1;
    return 0;
}

int lab_server_follow_jobs(lab_server *v, lab_status *s, nmzp_error *e) {
    if (s->job) return s->job->error[0] ? 0 : lab_server_follow_job(v, &s->job, e);
    if (s->plan) return s->plan->error[0] ? 0 : lab_server_follow_plan(v, &s->plan, e);
    return s->jobs && !s->jobs->error[0] ? follow_list(v, &s->jobs, e) : 0;
}
