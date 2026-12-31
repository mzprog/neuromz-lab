/* plan.c — the plan of a model on a server, as the neuromz program's `jobs wait MODEL` finds and shows it: the jobs of
 * one batch, each a stage, with what they ended with, and how far the one is that works. */
#include "server.h"

#include "states.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (each stage's failure is its own: a stage that is copied has a copy of it) */

/* a copy of a stage into *to; 0 = no memory (then it has no failure) */
static int copy_stage(lab_stage *to, const lab_stage *from) {
    *to = *from;
    lab_job_hold(&to->job);
    to->failure = NULL;
    return lab_copy_text(&to->failure, from->failure);
}

/* the stages of a plan, as many as it has (only the changed ones of a change) */
static size_t stage_count(const lab_plan *p) { return p->is_change ? p->changed_count : p->count; }

void lab_plan_free(lab_plan *p) {
    size_t i;
    if (!p) return;
    for (i = 0; p->stages && i < stage_count(p); i++) {
        free(p->stages[i].failure);
        lab_job_let_go(&p->stages[i].job);
    }
    free(p->error);
    free(p->stages);
    free(p->changed);
    lab_live_let_go(&p->live);
    free(p);
}

lab_plan *lab_plan_copy(const lab_plan *p) {
    lab_plan *c = lab_copy_of(p, sizeof *p);
    size_t i, n = stage_count(p);
    int texts = 1;
    if (!c) return NULL;
    lab_live_hold(&c->live);
    c->error = NULL;
    c->stages = calloc(n + 1, sizeof *c->stages);
    c->changed = p->is_change ? lab_copy_of(p->changed, p->changed_count * sizeof *p->changed) : NULL;
    for (i = 0; c->stages && i < n; i++) texts = copy_stage(&c->stages[i], &p->stages[i]) && texts;
    texts = lab_copy_text(&c->error, p->error) && texts;
    if (texts && c->stages && (!p->is_change || c->changed)) return c;
    lab_plan_free(c);
    return NULL;
}

lab_plan *lab_plan_change(lab_plan *p) {
    lab_plan *c = lab_copy_of(p, sizeof *p);
    size_t i, n = 0;
    int texts = 1;
    if (!c) return NULL;
    lab_live_hold(&c->live);
    for (i = 0; i < p->count; i++) n += p->stages[i].is_changed != 0;
    c->error = NULL;
    c->stages = calloc(n + 1, sizeof *c->stages);
    c->changed = malloc((n + 1) * sizeof *c->changed);
    c->is_change = 1;
    c->changed_count = 0;
    if (!c->stages || !c->changed || !lab_copy_text(&c->error, p->error)) {
        lab_plan_free(c);
        return NULL;
    }
    for (i = 0; i < p->count; i++) {
        if (!p->stages[i].is_changed) continue;
        texts = copy_stage(&c->stages[c->changed_count], &p->stages[i]) && texts;
        c->changed[c->changed_count++] = i;
    }
    if (!texts) {
        lab_plan_free(c);
        return NULL;
    }
    for (i = 0; i < p->count; i++) p->stages[i].is_changed = 0;
    return c;
}

void lab_plan_settle(lab_plan *p) {
    size_t i;
    for (i = 0; i < p->count; i++) p->stages[i].is_changed = 0;
}

int lab_plan_apply(lab_plan *base, lab_plan *change) {
    lab_stage *stages = base->stages;
    size_t i, count = base->count;
    if (!change->is_change || change->serial != base->serial || change->count != count) return -1;
    for (i = 0; i < change->changed_count; i++) { /* (its stages are the base's now, with their failures) */
        lab_stage *x = &change->stages[i];
        if (change->changed[i] < count) {
            free(stages[change->changed[i]].failure);
            lab_job_let_go(&stages[change->changed[i]].job);
            stages[change->changed[i]] = *x;
        } else {
            free(x->failure);
            lab_job_let_go(&x->job);
        }
    }
    free(change->stages);
    free(change->changed);
    free(base->error);
    lab_live_let_go(&base->live); /* (base has the change's now) */
    *base = *change; /* (what is not a stage, as it is now) */
    base->stages = stages;
    base->count = count;
    base->changed = NULL;
    base->changed_count = 0;
    base->is_change = 0;
    free(change);
    return 0;
}

int lab_plan_join(lab_plan *older, lab_plan *newer) {
    size_t i, k, n = older->changed_count + newer->changed_count;
    lab_stage *stages;
    size_t *changed;
    if (!older->is_change || !newer->is_change) return -1;
    stages = realloc(newer->stages, (n + 1) * sizeof *stages);
    if (stages) newer->stages = stages;
    changed = realloc(newer->changed, (n + 1) * sizeof *changed);
    if (changed) newer->changed = changed;
    if (!stages || !changed || older->serial != newer->serial) return -1;
    for (i = 0; i < older->changed_count; i++) { /* those that the newer one has not changed again */
        for (k = 0; k < newer->changed_count && newer->changed[k] != older->changed[i]; k++) {
        }
        if (k < newer->changed_count) continue;
        if (!copy_stage(&newer->stages[newer->changed_count], &older->stages[i])) return -1;
        newer->changed[newer->changed_count++] = older->changed[i];
    }
    return 0;
}

/* ---------------------------------------------------------- which jobs */

/* It was among them at the last look: the stage it was. */
static const lab_stage *was_there(const lab_plan *before, const char *id) {
    size_t i;
    for (i = 0; before && i < before->count; i++)
        if (!strcmp(before->stages[i].job.id, id)) return &before->stages[i];
    return NULL;
}

static int in_order(const void *pa, const void *pb) {
    const lab_stage *a = pa, *b = pb;
    return a->k < b->k ? -1 : a->k > b->k;
}

/* The jobs that the layer took for the plan (nmzc_plan, as `jobs wait MODEL` takes them), as stages. A model's jobs of
 * no plan are those that have not ended; those of the last look stay, also when they have ended. */
static int take_stages(lab_plan *p, const lab_plan *before, const nmzp_val *jobs) {
    size_t i, n = jobs ? jobs->n : 0, more = 0;
    for (i = 0; !p->batch[0] && before && i < before->count; i++) more++;
    p->stages = calloc(n + more + 1, sizeof *p->stages);
    if (!p->stages) return -1;
    for (i = 0; i < n; i++) {
        lab_stage *x = &p->stages[p->count++];
        lab_read_job(jobs->items[i], &x->job);
        x->k = p->batch[0] ? x->job.stage : 0;
        if (p->batch[0]) p->total = x->job.stages;
    }
    for (i = 0; !p->batch[0] && before && i < before->count; i++) {
        size_t k;
        for (k = 0; k < n && strcmp(p->stages[k].job.id, before->stages[i].job.id); k++) {
        }
        if (k == n && !copy_stage(&p->stages[p->count++], &before->stages[i])) /* (it has ended since: look_at_all asks) */
            return -1;
    }
    if (!p->batch[0]) { /* in turn: the oldest first, as if each were a stage */
        for (i = 0; i < p->count; i++) {
            const lab_stage *was = was_there(before, p->stages[i].job.id);
            p->stages[i].k = was ? was->k : 0;
        }
        for (i = 0; i < p->count; i++)
            if (!p->stages[i].k) p->stages[i].k = (long long)(p->count + i + 1); /* (after those of before) */
        qsort(p->stages, p->count, sizeof *p->stages, in_order);
        for (i = 0; i < p->count; i++) p->stages[i].k = (long long)i + 1;
        p->total = (long long)p->count;
    }
    return 0;
}

/* --------------------------------------------------------- the one that works */

/* the first that has not ended; the count: all have */
static size_t current(const lab_plan *p) {
    size_t i = 0;
    while (i < p->count && lab_job_has_ended(p->stages[i].job.state)) i++;
    return i;
}

/* 0 = ok; -1 = no memory */
static int read_failure(const nmzp_val *item, lab_stage *x) {
    nmzp_error e = {0};
    const char *said = nmzp_get_str(nmzp_get(item, "error"), "message");
    int failed;
    if (!said || !*said) return 0;
    nmzp_error_say(&e, "%s", said);
    failed = lab_error_copy(&e, &x->failure); /* (whole, as the server wrote it) */
    nmzp_error_clear(&e);
    return failed;
}

/* Ask about the i-th one: how far it is, or why it failed. A job of no plan counts in turn, as if it were a stage. */
static int look_at(lab_server *v, lab_plan *p, size_t i, nmzp_error *e) {
    lab_stage *x = &p->stages[i];
    lab_pace pace = {0};
    nmzp_val *item;
    size_t k;
    if (lab_server_ask_job(v, x->job.id, 0, &item, e)) return -1;
    lab_job_let_go(&x->job); /* (what it held before) */
    lab_read_job(item, &x->job);
    if (read_failure(item, x)) {
        nmzp_val_free(item);
        return lab_no_memory(e);
    }
    x->is_changed = 1;
    for (k = 0; k < p->count; k++) {
        if (strcmp(p->stages[k].job.state, "succeeded")) continue;
        pace.s += p->stages[k].job.elapsed_s;
        pace.stages++;
    }
    if (lab_job_works(x->job.state)) {
        lab_read_live(item, NULL, &p->live);
        p->live.stage = x->k;
        p->live.stages = p->total;
        lab_read_live(item, &pace, &p->live);
        if (!p->batch[0]) p->live.stage = 0; /* (it is none) */
        else if (i) p->live.last_val = p->stages[i - 1].job.val;
        if (p->total == 1) p->live.plan_left_s = -1;
    } else if (i == current(p)) {
        p->live.id[0] = '\0';
    }
    nmzp_val_free(item);
    return 0;
}

/* Those that failed, and the one that works. What was known of these at the last look stays. */
static int look_at_all(lab_server *v, lab_plan *p, const lab_plan *before, nmzp_error *e) {
    size_t i, k, at = current(p);
    if (before) lab_live_set(&p->live, &before->live);
    for (i = 0; i < p->count; i++) {
        lab_stage *x = &p->stages[i];
        for (k = 0; before && k < before->count; k++)
            if (!strcmp(before->stages[k].job.id, x->job.id) && !strcmp(before->stages[k].job.state, x->job.state) &&
                (free(x->failure), !lab_copy_text(&x->failure, before->stages[k].failure)))
                return lab_no_memory(e);
        if ((i == at || (!strcmp(x->job.state, "failed") && !x->failure)) && look_at(v, p, i, e)) return -1;
        if (!p->batch[0] && i != at && !lab_job_has_ended(x->job.state) && look_at(v, p, i, e)) return -1;
    }
    if (at == p->count) p->live.id[0] = '\0';
    return 0;
}

/* ------------------------------------------------------------------ all of it */

/* The same plan, read again, with the same stages: it stays the one that the window has, and only the stages that
 * differ are new to it. */
static void keep_what_is_known(lab_plan *p, const lab_plan *before) {
    size_t i;
    if (!before || before->count != p->count || strcmp(before->batch, p->batch)) return;
    for (i = 0; i < p->count; i++)
        if (strcmp(before->stages[i].job.id, p->stages[i].job.id)) return;
    p->serial = before->serial;
    for (i = 0; i < p->count; i++) {
        const lab_stage *was = &before->stages[i];
        lab_stage *x = &p->stages[i];
        x->is_changed = memcmp(&x->job, &was->job, sizeof x->job) || x->k != was->k ||
                        strcmp(lab_or_none(x->failure), lab_or_none(was->failure));
    }
}

/* it is still about what is wanted */
static int is_same(const lab_plan *before, const lab_jobs_wanted *w, const char *project) {
    return before && before->count && !strcmp(before->model, w->model) && !strcmp(before->project, project) &&
           (!w->batch[0] || !strcmp(before->batch, w->batch));
}

int lab_server_plan(lab_server *v, const lab_jobs_wanted *w, const lab_plan *before, lab_plan **out, nmzp_error *e) {
    lab_plan *p = calloc(1, sizeof *p);
    nmzp_val *jobs = NULL;
    int failed;
    *out = NULL;
    static SDL_AtomicInt serials;
    if (!p) return lab_no_memory(e);
    p->serial = (unsigned long long)SDL_AddAtomicInt(&serials, 1) + 1;
    snprintf(p->model, sizeof p->model, "%s", w->model);
    snprintf(p->project, sizeof p->project, "%s", w->project);
    if (!is_same(before, w, p->project)) before = NULL;
    failed = lab_server_plan_jobs(v, p->project[0] ? p->project : v->project, p->model, before ? before->batch : w->batch,
                                  p->batch, sizeof p->batch, &jobs, e);
    if (!failed && take_stages(p, before, jobs)) failed = lab_no_memory(e);
    nmzp_val_free(jobs);
    if (!failed) failed = look_at_all(v, p, before, e);
    if (!failed) keep_what_is_known(p, before);
    if (failed) failed = lab_note_refusal(v, e, &p->error);
    if (failed) lab_plan_free(p);
    else *out = p;
    return failed ? -1 : 0;
}

int lab_server_follow_plan(lab_server *v, lab_plan **plan, nmzp_error *e) {
    lab_jobs_wanted w = {0};
    size_t at = current(*plan), next;
    lab_plan *now;
    int failed;
    if ((*plan)->is_stale) goto again; /* (round 6a: after a pause or resume, all of it) */
    if (at == (*plan)->count) return 0;
    failed = look_at(v, *plan, at, e);
    if (failed && !lab_server_is_connected(v)) return -1;
    if (!failed && !lab_job_has_ended((*plan)->stages[at].job.state)) return 0;
    /* It has ended: the next stage that is known is asked about, and only it. Only a plan that has more stages than
     * those (or a model's jobs of no plan, which more may join), or one whose stage did not succeed (the server ends
     * the others then), is read again. */
    while (!failed && !strcmp((*plan)->stages[at].job.state, "succeeded") && (next = current(*plan)) < (*plan)->count) {
        at = next;
        failed = look_at(v, *plan, at, e);
        if (!failed && !lab_job_has_ended((*plan)->stages[at].job.state)) return 0;
    }
    if (failed && !lab_server_is_connected(v)) return -1;
    if (!failed && (*plan)->batch[0] && (long long)(*plan)->count >= (*plan)->total &&
        current(*plan) == (*plan)->count && !strcmp((*plan)->stages[at].job.state, "succeeded")) {
        (*plan)->live.id[0] = '\0'; /* (all have ended, as they should: none works, as a read of all of it says) */
        return 0;
    }
again:
    snprintf(w.model, sizeof w.model, "%s", (*plan)->model);
    snprintf(w.project, sizeof w.project, "%s", (*plan)->project);
    snprintf(w.batch, sizeof w.batch, "%s", (*plan)->batch);
    if (lab_server_plan(v, &w, *plan, &now, e)) return -1;
    lab_plan_free(*plan);
    *plan = now;
    return 0;
}
