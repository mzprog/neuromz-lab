/* plan.c — the plan of a model on a server, as the neuromz program's `jobs wait MODEL` finds and shows it: the jobs of
 * one batch, each a stage, with what they ended with, and how far the one is that works. */
#include "server.h"

#include "states.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void lab_plan_free(lab_plan *p) {
    if (!p) return;
    free(p->stages);
    free(p);
}

lab_plan *lab_plan_copy(const lab_plan *p) {
    lab_plan *c = lab_copy_of(p, sizeof *p);
    if (!c) return NULL;
    c->stages = lab_copy_of(p->stages, p->count * sizeof *p->stages);
    if (c->stages) return c;
    free(c);
    return NULL;
}

/* ---------------------------------------------------------- which jobs */

static int is_on(const lab_job *j, const char *model) { return !j->is_gone && !strcmp(j->model, model); }

/* The batch of the model's oldest job that has not ended, or else of its newest plan. "": that job is in no plan, or
 * there is none of both. */
static void choose_batch(lab_plan *p, const lab_job *all, size_t count) {
    const lab_job *first = NULL;
    size_t i;
    for (i = count; i-- > 0 && !first;) /* the oldest first */
        if (is_on(&all[i], p->model) && !lab_job_has_ended(all[i].state)) first = &all[i];
    for (i = 0; i < count && !first; i++)
        if (is_on(&all[i], p->model) && all[i].stage) first = &all[i];
    if (first && first->stage) snprintf(p->batch, sizeof p->batch, "%s", first->batch);
}

/* It was among them at the last look: then it stays, also when it has ended. */
static int was_there(const lab_plan *before, const char *id) {
    size_t i;
    for (i = 0; before && i < before->count; i++)
        if (!strcmp(before->stages[i].job.id, id)) return 1;
    return 0;
}

static int belongs(const lab_plan *p, const lab_plan *before, const lab_job *j) {
    if (!is_on(j, p->model)) return 0;
    if (p->batch[0]) return j->stage && !strcmp(j->batch, p->batch);
    return !lab_job_has_ended(j->state) || was_there(before, j->id);
}

static int in_order(const void *pa, const void *pb) {
    const lab_stage *a = pa, *b = pb;
    return a->k < b->k ? -1 : a->k > b->k;
}

static int take_stages(lab_plan *p, const lab_plan *before, const lab_job *all, size_t count) {
    size_t i;
    p->stages = calloc(count + 1, sizeof *p->stages);
    if (!p->stages) return -1;
    for (i = count; i-- > 0;) {
        lab_stage *x = &p->stages[p->count];
        if (!belongs(p, before, &all[i])) continue;
        x->job = all[i];
        x->k = p->batch[0] ? x->job.stage : (long long)++p->total;
        if (p->batch[0]) p->total = x->job.stages;
        p->count++;
    }
    qsort(p->stages, p->count, sizeof *p->stages, in_order);
    return 0;
}

/* --------------------------------------------------------- the one that works */

/* the first that has not ended; the count: all have */
static size_t current(const lab_plan *p) {
    size_t i = 0;
    while (i < p->count && lab_job_has_ended(p->stages[i].job.state)) i++;
    return i;
}

static void read_failure(const nmzp_val *item, lab_stage *x) {
    nmzp_error e;
    memset(&e, 0, sizeof e);
    lab_get_text(nmzp_get(item, "error"), "message", e.message, sizeof e.message);
    if (e.message[0]) lab_error_text(&e, x->failure, sizeof x->failure);
}

/* Ask about the i-th one: how far it is, or why it failed. A job of no plan counts in turn, as if it were a stage. */
static int look_at(lab_server *v, lab_plan *p, size_t i, nmzp_error *e) {
    lab_stage *x = &p->stages[i];
    lab_pace pace = {0};
    nmzp_val *item;
    size_t k;
    if (lab_server_ask_job(v, x->job.id, 0, &item, e)) return -1;
    lab_read_job(item, &x->job);
    read_failure(item, x);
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
    if (before) p->live = before->live;
    for (i = 0; i < p->count; i++) {
        lab_stage *x = &p->stages[i];
        for (k = 0; before && k < before->count; k++)
            if (!strcmp(before->stages[k].job.id, x->job.id) && !strcmp(before->stages[k].job.state, x->job.state))
                memcpy(x->failure, before->stages[k].failure, sizeof x->failure);
        if ((i == at || (!strcmp(x->job.state, "failed") && !x->failure[0])) && look_at(v, p, i, e)) return -1;
    }
    if (at == p->count) p->live.id[0] = '\0';
    return 0;
}

/* ------------------------------------------------------------------ all of it */

/* it is still about what is wanted */
static int is_same(const lab_plan *before, const lab_jobs_wanted *w, const char *project) {
    return before && before->count && !strcmp(before->model, w->model) && !strcmp(before->project, project) &&
           (!w->batch[0] || !strcmp(before->batch, w->batch));
}

int lab_server_plan(lab_server *v, const lab_jobs_wanted *w, const lab_plan *before, lab_plan **out, nmzp_error *e) {
    lab_plan *p = calloc(1, sizeof *p);
    lab_job *all = NULL;
    size_t count = 0;
    int failed;
    *out = NULL;
    if (!p) return lab_no_memory(e);
    snprintf(p->model, sizeof p->model, "%s", w->model);
    snprintf(p->project, sizeof p->project, "%s", w->project);
    if (!is_same(before, w, p->project)) before = NULL;
    snprintf(p->batch, sizeof p->batch, "%s", before ? before->batch : w->batch);
    failed = lab_server_list_jobs(v, p->project, &all, &count, e);
    if (!failed && !before && !p->batch[0]) choose_batch(p, all, count);
    if (!failed && take_stages(p, before, all, count)) failed = lab_no_memory(e);
    if (!failed) failed = look_at_all(v, p, before, e);
    free(all);
    if (failed) failed = lab_note_refusal(v, e, p->error, sizeof p->error);
    if (failed) lab_plan_free(p);
    else *out = p;
    return failed ? -1 : 0;
}

int lab_server_follow_plan(lab_server *v, lab_plan **plan, nmzp_error *e) {
    lab_jobs_wanted w = {0};
    size_t at = current(*plan);
    lab_plan *now;
    int failed;
    if (at == (*plan)->count) return 0;
    failed = look_at(v, *plan, at, e);
    if (failed && !v->client.connected) return -1;
    if (!failed && !lab_job_has_ended((*plan)->stages[at].job.state)) return 0;
    snprintf(w.model, sizeof w.model, "%s", (*plan)->model);
    snprintf(w.project, sizeof w.project, "%s", (*plan)->project);
    snprintf(w.batch, sizeof w.batch, "%s", (*plan)->batch);
    if (lab_server_plan(v, &w, *plan, &now, e)) return -1;
    lab_plan_free(*plan);
    *plan = now;
    return 0;
}
