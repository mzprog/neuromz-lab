/* jobs.c — the jobs on a server: the lists of them; and of one that works how far it is, its losses, and the time left
 * for it and for its plan, as the neuromz program's `jobs wait` shows them. */
#include "server.h"

#include "states.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAGE 1000 /* the most that a server lists at once (PROTOCOL.md §7.5) */

static long long int_or_0(const nmzp_val *map, const char *key) { return lab_get_int(map, key, 0); }

static int text_is(const nmzp_val *map, const char *key, const char *want) {
    const char *s = nmzp_get_str(map, key);
    return s && !strcmp(s, want);
}

/* -------------------------------------------------------------- the lists */

/* a job that waits, and which one of the list it is */
typedef struct waiting {
    const nmzp_val *job;
    size_t i;
} waiting;

static int by_address(const void *pa, const void *pb) {
    const waiting *a = pa, *b = pb;
    return a->job < b->job ? -1 : a->job > b->job;
}

/* what `jobs queue` shows, in the layer's order (nmzc_queue_order): the place of each */
static int number_queue(lab_job *all, waiting *queue, size_t count) {
    const nmzp_val **order = malloc((count + 1) * sizeof *order);
    size_t k;
    if (!order) return -1;
    for (k = 0; k < count; k++) order[k] = queue[k].job;
    nmzc_queue_order((const struct nmzp_val **)order, count);
    qsort(queue, count, sizeof *queue, by_address);
    for (k = 0; k < count; k++) {
        waiting key, *at;
        key.job = order[k];
        at = bsearch(&key, queue, count, sizeof *queue, by_address);
        if (at) all[at->i].place = (long long)k + 1;
    }
    free((void *)order);
    return 0;
}

void lab_read_job(const nmzp_val *item, lab_job *j) {
    const nmzp_val *stage = nmzp_get(item, "stage"), *result = nmzp_get(item, "result");
    const nmzp_val *tags = nmzp_get(item, "tags");
    const char *version = nmzp_get_str(item, "version_saved");
    lab_text joined = {0};
    size_t i;
    memset(j, 0, sizeof *j);
    lab_get_text(item, "id", j->id, sizeof j->id);
    lab_get_text(item, "type", j->type, sizeof j->type);
    lab_get_text(item, "state", j->state, sizeof j->state);
    lab_get_text(item, "owner", j->owner, sizeof j->owner);
    lab_get_text(item, "model", j->model, sizeof j->model);
    lab_get_text(item, "dataset", j->dataset, sizeof j->dataset);
    lab_get_text(item, "batch", j->batch, sizeof j->batch);
    lab_get_text(item, "after", j->after, sizeof j->after);
    lab_get_text(item, "project", j->project, sizeof j->project);
    /* (round 6a) the version's whole name, MODEL@LABEL, as the server says it (a label alone after the model's name) */
    if (version && *version == '@') snprintf(j->version, sizeof j->version, "%s%s", j->model, version);
    else if (version) snprintf(j->version, sizeof j->version, "%s", version); /* (it fits: two names) */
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
    for (i = 0; tags && i < tags->n; i++) {
        const char *tag = nmzp_str(tags->items[i]);
        if (tag && *tag) lab_text_say(&joined, "%s%s", joined.n ? "," : "", tag);
    }
    j->tags = joined.is_broken ? "" : lab_hold(lab_text_of(&joined));
    lab_text_free(&joined);
}

void lab_job_hold(lab_job *j) { j->tags = lab_hold(j->tags); }

void lab_job_let_go(lab_job *j) {
    lab_let_go(j->tags);
    j->tags = NULL;
}

void lab_live_hold(lab_live *l) { l->phase = lab_hold(l->phase); }

void lab_live_let_go(lab_live *l) {
    lab_let_go(l->phase);
    l->phase = NULL;
}

void lab_live_set(lab_live *to, const lab_live *from) {
    const char *was = to->phase;
    *to = *from;
    lab_live_hold(to);
    lab_let_go(was);
}

lab_job *lab_jobs_copy_all(const lab_job *all, size_t count) {
    lab_job *c = lab_copy_of(all, count * sizeof *all);
    size_t i;
    for (i = 0; c && i < count; i++) lab_job_hold(&c[i]);
    return c;
}

void lab_jobs_free_all(lab_job *all, size_t count) {
    size_t i;
    for (i = 0; all && i < count; i++) lab_job_let_go(&all[i]);
    free(all);
}

static void begin_list(lab_request *r, const char *project) {
    lab_request_begin(r, "jobs.list", project ? project : "");
    if (!project) nmzp_mw_kbool(&r->w, "all_projects", 1);
}

int lab_server_list_jobs(lab_server *v, const char *project, lab_job **out, size_t *count, nmzp_error *e) {
    const char *cursor = NULL; /* (opaque, and as long as the server makes it: in the page that is kept) */
    waiting *queue = NULL;
    nmzp_val **pages = NULL; /* (kept until the queue is in order: its jobs are in them) */
    size_t waits = 0, page_count = 0, i;
    int failed = 0;
    *count = 0;
    do {
        lab_request r;
        nmzp_val *a, **kept;
        const nmzp_val *items;
        lab_job *more;
        waiting *longer;
        size_t n;
        begin_list(&r, project);
        nmzp_mw_kint(&r.w, "limit", PAGE);
        if (cursor) nmzp_mw_kstr(&r.w, "cursor", cursor);
        if (lab_request_send(v, &r, &a, e)) {
            failed = -1;
            break;
        }
        kept = realloc(pages, (page_count + 1) * sizeof *kept);
        if (!kept) {
            nmzp_val_free(a);
            failed = lab_no_memory(e);
            break;
        }
        pages = kept;
        pages[page_count++] = a;
        items = nmzp_get(a, "items");
        n = items ? items->n : 0;
        more = realloc(*out, (*count + n + 1) * sizeof *more);
        if (more) *out = more;
        longer = realloc(queue, (waits + n + 1) * sizeof *longer);
        if (longer) queue = longer;
        for (i = 0; more && longer && i < n; i++) {
            lab_read_job(items->items[i], &more[*count]);
            if (lab_job_waits(more[*count].state)) {
                queue[waits].job = items->items[i];
                queue[waits++].i = *count;
            }
            ++*count;
        }
        cursor = nmzp_get_str(a, "next");
        if (cursor && !*cursor) cursor = NULL;
        if (!more || !longer) failed = lab_no_memory(e);
    } while (!failed && cursor);
    if (!failed && number_queue(*out, queue, waits)) failed = lab_no_memory(e);
    for (i = 0; i < page_count; i++) nmzp_val_free(pages[i]);
    free(pages);
    free(queue);
    if (failed) { /* (none of them, with what they hold) */
        lab_jobs_free_all(*out, *count);
        *out = NULL;
        *count = 0;
    }
    return failed;
}

/* (a batch holds its label: each copy holds it again) */
static void batches_free_all(lab_batch *all, size_t count) {
    size_t i;
    for (i = 0; all && i < count; i++) lab_let_go(all[i].label);
    free(all);
}

static lab_batch *batches_copy_all(const lab_batch *all, size_t count) {
    lab_batch *c = lab_copy_of(all, count * sizeof *all);
    size_t i;
    for (i = 0; c && i < count; i++) c[i].label = lab_hold(all[i].label);
    return c;
}

void lab_jobs_free(lab_jobs *j) {
    if (!j) return;
    free(j->error);
    lab_jobs_free_all(j->all, j->count);
    batches_free_all(j->batches, j->batch_count);
    free(j);
}

lab_jobs *lab_jobs_copy(const lab_jobs *j) {
    lab_jobs *c = lab_copy_of(j, sizeof *j);
    if (!c) return NULL;
    c->error = NULL;
    c->all = lab_jobs_copy_all(j->all, j->count);
    if (!c->all) c->count = 0;
    c->batches = batches_copy_all(j->batches, j->batch_count);
    if (!c->batches) c->batch_count = 0;
    if (c->all && c->batches && lab_copy_text(&c->error, j->error)) return c;
    lab_jobs_free(c);
    return NULL;
}

static void read_batch(const nmzp_val *item, lab_batch *b) {
    memset(b, 0, sizeof *b);
    lab_get_text(item, "id", b->id, sizeof b->id);
    lab_get_text(item, "state", b->state, sizeof b->state);
    lab_get_text(item, "owner", b->owner, sizeof b->owner);
    b->label = lab_hold(nmzp_get_str(item, "label")); /* (whole) */
    b->created = int_or_0(item, "created");
    b->jobs = int_or_0(item, "jobs");
    b->finished = int_or_0(item, "jobs_finished");
    b->expected = int_or_0(item, "expected");
    b->held = int_or_0(nmzp_get(item, "counts"), "held");
    b->paused = int_or_0(item, "paused");
    b->done = int_or_0(item, "done");
    b->total = int_or_0(item, "total");
    b->is_open = int_or_0(item, "total_unknown") > 0;
}

/* all the batches of the project; none for a server that has no batches */
static int list_batches(lab_server *v, lab_jobs *j, nmzp_error *e) {
    char *cursor = NULL;
    lab_batch *all = NULL;
    size_t count = 0;
    if (!lab_server_has(v, "batches")) return 0;
    do {
        lab_request r;
        nmzp_val *a;
        const nmzp_val *items;
        lab_batch *more;
        size_t i, n;
        lab_request_begin(&r, "batches.list", j->project);
        nmzp_mw_kint(&r.w, "limit", PAGE);
        if (cursor) nmzp_mw_kstr(&r.w, "cursor", cursor);
        if (lab_request_send(v, &r, &a, e)) {
            batches_free_all(all, count);
            free(cursor);
            return -1;
        }
        items = nmzp_get(a, "items");
        n = items ? items->n : 0;
        more = realloc(all, (count + n + 1) * sizeof *more);
        if (more) all = more;
        for (i = 0; more && i < n; i++) read_batch(items->items[i], &all[count++]);
        if (lab_take_text(a, "next", &cursor)) more = NULL;
        nmzp_val_free(a);
        if (!more) {
            batches_free_all(all, count);
            free(cursor);
            return lab_no_memory(e);
        }
    } while (cursor && *cursor);
    free(cursor);
    batches_free_all(j->batches, j->batch_count);
    j->batches = all;
    j->batch_count = count;
    return 0;
}

/* The user's role in the project of each job, which each project is asked for once. */
static int read_roles(lab_server *v, lab_jobs *j, nmzp_error *e) {
    size_t i, k;
    for (i = 0; i < j->count; i++) {
        for (k = 0; k < i && strcmp(j->all[k].project, j->all[i].project); k++) {
        }
        if (k < i) memcpy(j->all[i].role, j->all[k].role, sizeof j->all[i].role);
        else if (lab_server_role(v, j->all[i].project, j->all[i].role, sizeof j->all[i].role, e)) return -1;
    }
    return 0;
}

int lab_server_jobs(lab_server *v, const char *project, int is_everywhere, lab_jobs **out, nmzp_error *e) {
    lab_jobs *j = calloc(1, sizeof *j);
    *out = NULL;
    if (!j) return lab_no_memory(e);
    snprintf(j->project, sizeof j->project, "%s", project);
    j->is_everywhere = is_everywhere;
    if (lab_server_list_jobs(v, is_everywhere ? NULL : project, &j->all, &j->count, e) || list_batches(v, j, e) ||
        (is_everywhere && read_roles(v, j, e))) {
        lab_jobs_free_all(j->all, j->count); /* (with what they hold) */
        batches_free_all(j->batches, j->batch_count);
        j->all = NULL;
        j->batches = NULL;
        j->count = j->batch_count = 0;
        if (lab_note_refusal(v, e, &j->error)) {
            lab_jobs_free(j);
            return -1;
        }
    }
    *out = j;
    return 0;
}

int lab_server_ask_job(lab_server *v, const char *id, int with_history, nmzp_val **out, nmzp_error *e) {
    lab_request r;
    if (with_history && lab_server_connect(v, e)) return -1;
    lab_request_begin(&r, "jobs.status", ""); /* (an id is one of the whole server) */
    nmzp_mw_kstr(&r.w, "id", id);
    if (with_history && lab_server_has(v, "job-metrics")) nmzp_mw_kbool(&r.w, "history", 1);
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
    char *phase = NULL; /* (whole: the server's word) */
    if (total > 0) lab_say(&phase, "%s %d%%", what, (int)(100 * done / total));
    lab_held_set(&j->phase, total > 0 ? lab_or_none(phase) : what);
    free(phase);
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
    j->is_validating = phase && !strncmp(phase, "validating", 10); /* (round 6a; job-phases) */
    if (epoch < j->epoch) return; /* an epoch that is over */
    if (between || (phase && strcmp(phase, "training"))) { /* its mini-batches are done */
        move_to(j, epoch, 1);
        set_phase(j, between ? "" : phase, int_or_0(progress, "phase_done"), int_or_0(progress, "phase_total"));
    } else {
        move_to(j, epoch, batches > 0 ? (double)batch / (double)batches : 0);
        set_phase(j, "training", batch, batches);
    }
}

/* a prediction or an importance job: how many rows or passes; (round 6d) a collect job: bytes of its file, and its
 * chunks cut and its items added */
static void read_counting(lab_live *j, const nmzp_val *job) {
    const char *unit = nmzp_get_str(job, "unit");
    long long done = int_or_0(job, "done"), total = int_or_0(job, "total");
    char what[160];
    int used;
    if (!unit) unit = "done";
    if (total > 0) used = snprintf(what, sizeof what, "%s %lld/%lld", unit, done, total);
    else used = snprintf(what, sizeof what, "%s %lld", unit, done);
    if (nmzp_get(job, "chunks") && used > 0 && (size_t)used < sizeof what) { /* (the part done before them) */
        long long chunks = int_or_0(job, "chunks");
        if (total > 0) used += snprintf(what + used, sizeof what - (size_t)used, " %d%%", (int)(100 * done / total));
        if ((size_t)used < sizeof what)
            snprintf(what + used, sizeof what - (size_t)used, ", %lld chunk%s cut, %lld added", chunks,
                     chunks == 1 ? "" : "s", int_or_0(job, "added"));
        lab_held_set(&j->phase, what);
    } else {
        set_phase(j, what, done, total);
    }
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
    lab_live_let_go(j);
    memset(j, 0, sizeof *j);
    lab_get_text(job, "id", j->id, sizeof j->id);
    lab_get_text(job, "model", j->model, sizeof j->model);
    lab_get_text(job, "batch", j->batch, sizeof j->batch);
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
    if (nmzp_is_nil(progress)) lab_held_set(&live->phase, "preparing");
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
    lab_jobs_free_all(all, count);
    return failed;
}

/* the user's jobs that run: how many, and the first of them into *first and *batch (its plan's, or "") */
static int find_running(lab_server *v, lab_status *s, lab_live *first, char *batch, size_t batchn, nmzp_error *e) {
    char *cursor = NULL;
    size_t running = 0;
    memset(first, 0, sizeof *first);
    do { /* every page of them: the newest first, and the last one stays */
        lab_request r;
        nmzp_val *a;
        const nmzp_val *items;
        size_t i;
        lab_request_begin(&r, "jobs.list", v->project);
        nmzp_mw_kstr(&r.w, "state", "running");
        nmzp_mw_kint(&r.w, "limit", PAGE);
        if (cursor) nmzp_mw_kstr(&r.w, "cursor", cursor);
        if (lab_request_send(v, &r, &a, e)) {
            free(cursor);
            return -1;
        }
        items = nmzp_get(a, "items");
        for (i = 0; items && i < items->n; i++) {
            const nmzp_val *job = items->items[i];
            if (!text_is(job, "owner", s->user)) continue; /* (another member's of the project) */
            running++;
            begin(first, job);
            lab_get_text(job, "batch", batch, batchn);
        }
        if (lab_take_text(a, "next", &cursor)) {
            nmzp_val_free(a);
            return lab_no_memory(e);
        }
        nmzp_val_free(a);
    } while (cursor && *cursor);
    free(cursor);
    s->running = running;
    return 0;
}

static int look(lab_server *v, lab_status *s, nmzp_error *e) {
    nmzp_val *a;
    lab_live first = {0};
    char batch[64] = "";
    if (find_running(v, s, &first, batch, sizeof batch, e)) return -1;
    if (strcmp(first.id, v->live.id)) { /* another than at the last look */
        lab_live_set(&v->live, &first); /* (first holds no phase: begin() gave it none) */
        memset(&v->pace, 0, sizeof v->pace);
        if (first.stage && read_stages(v, batch, e)) return -1;
    }
    if (!s->running) return 0;
    if (lab_server_ask_job(v, v->live.id, 0, &a, e)) return -1;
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
    lab_live_set(&s->live, &v->live);
    return failed;
}

/* ------------------------------------------------------ on the Jobs page */

static lab_job *find_job(const lab_jobs *all, const char *id) {
    size_t i;
    for (i = 0; i < all->count; i++)
        if (!strcmp(all->all[i].id, id)) return &all->all[i];
    return NULL;
}

/* (what is not the job's own stays) */
static void read_again(const nmzp_val *item, lab_job *j) {
    char role[sizeof j->role];
    memcpy(role, j->role, sizeof role);
    lab_job_let_go(j); /* (what it held before) */
    lab_read_job(item, j);
    memcpy(j->role, role, sizeof role);
}

static int has_open_batch(const lab_jobs *all) {
    size_t i;
    for (i = 0; i < all->batch_count; i++)
        if (all->batches[i].finished < all->batches[i].jobs) return 1;
    return 0;
}

/* Those that run, into the list. *is_whole: the same ones ran before, and none is between two states. */
static int follow_running(lab_server *v, lab_jobs *all, int *is_whole, nmzp_error *e) {
    char *cursor = NULL;
    size_t i, ran = 0, run = 0;
    *is_whole = 1;
    for (i = 0; i < all->count; i++) {
        int runs = !strcmp(all->all[i].state, "running");
        ran += runs != 0;
        if (!runs && lab_job_works(all->all[i].state)) *is_whole = 0;
    }
    do { /* every page of them */
        lab_request r;
        nmzp_val *a;
        const nmzp_val *items;
        begin_list(&r, all->is_everywhere ? NULL : all->project);
        nmzp_mw_kstr(&r.w, "state", "running");
        nmzp_mw_kint(&r.w, "limit", PAGE);
        if (cursor) nmzp_mw_kstr(&r.w, "cursor", cursor);
        if (lab_request_send(v, &r, &a, e)) {
            free(cursor);
            return -1;
        }
        items = nmzp_get(a, "items");
        for (i = 0; items && i < items->n; i++) {
            const char *id = nmzp_get_str(items->items[i], "id");
            lab_job *j = id ? find_job(all, id) : NULL;
            if (!j || strcmp(j->state, "running")) *is_whole = 0;
            else read_again(items->items[i], j);
            run++;
        }
        if (lab_take_text(a, "next", &cursor)) {
            nmzp_val_free(a);
            return lab_no_memory(e);
        }
        nmzp_val_free(a);
    } while (cursor && *cursor);
    free(cursor);
    if (run != ran) *is_whole = 0;
    return 0;
}

static int follow_list(lab_server *v, lab_jobs **all, nmzp_error *e) {
    lab_jobs *now;
    int is_whole;
    if (follow_running(v, *all, &is_whole, e)) return lab_server_is_connected(v) ? 0 : -1;
    if (is_whole) return has_open_batch(*all) && list_batches(v, *all, e) && !lab_server_is_connected(v) ? -1 : 0;
    if (lab_server_jobs(v, (*all)->project, (*all)->is_everywhere, &now, e)) return -1;
    lab_jobs_free(*all);
    *all = now;
    return 0;
}

int lab_jobs_are_busy(const lab_status *s) {
    size_t i;
    if (s->job) return !s->job->error && !lab_job_has_ended(s->job->job.state);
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
    if (s->job) return s->job->error ? 0 : lab_server_follow_job(v, &s->job, e);
    if (s->plan) return s->plan->error ? 0 : lab_server_follow_plan(v, &s->plan, e);
    return s->jobs && !s->jobs->error ? follow_list(v, &s->jobs, e) : 0;
}
