/* models.c — the models of a project on a server: the list, and all about one of them as the neuromz program's `show`
 * and `status` say it. */
#include "server.h"

#include "structure.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_JOBS 1000 /* the most that a server lists at once; the program's `status` looks at as many */

/* --------------------------------------------------------------- the list */

/* how much of a name is the model's: all of it, or what is before "@LABEL" */
static size_t base_of(const char *name) { return strcspn(name, "@"); }

static int has_label(const char *name) { return name[base_of(name)] != '\0'; }

/* both are the same model, or versions of it */
static int same_model(const char *a, const char *b) {
    return base_of(a) == base_of(b) && !strncmp(a, b, base_of(a));
}

/* by the models' names; each before its versions */
static int by_model(const void *pa, const void *pb) {
    const char *a = ((const lab_stored *)pa)->name, *b = ((const lab_stored *)pb)->name;
    size_t na = base_of(a), nb = base_of(b);
    int order = strncmp(a, b, na < nb ? na : nb);
    if (order) return order;
    if (na != nb) return na < nb ? -1 : 1;
    return strcmp(a + na, b + nb);
}

/* (A version whose model is not in the list is there as a model.) */
void lab_sort_models(lab_stored *all, size_t count) {
    size_t i, of = 0;
    if (count) qsort(all, count, sizeof *all, by_model);
    for (i = 0; i < count; i++) {
        lab_stored *x = &all[i];
        x->is_version = i > 0 && has_label(x->name) && same_model(all[of].name, x->name) && !has_label(all[of].name);
        x->total = x->size;
        if (x->is_version) {
            all[of].versions++;
            all[of].total += x->size;
        } else {
            of = i;
        }
    }
}

void lab_models_free(lab_models *m) {
    if (!m) return;
    free(m->all);
    free(m);
}

lab_models *lab_models_copy(const lab_models *m) {
    lab_models *c = lab_copy_of(m, sizeof *m);
    if (!c) return NULL;
    c->all = lab_copy_of(m->all, m->count * sizeof *m->all);
    if (c->all) return c;
    free(c);
    return NULL;
}

/* Something has failed: 0 = the server is there, and `error` says what is wrong; -1 = the connection failed. */
static int note_refusal(const lab_server *v, const nmzp_error *e, char *error, size_t n) {
    if (!v->client.connected) return -1;
    lab_error_text(e, error, n);
    return 0;
}

int lab_server_models(lab_server *v, const char *project, lab_models **out, nmzp_error *e) {
    lab_models *m = calloc(1, sizeof *m);
    *out = NULL;
    if (!m) return lab_no_memory(e);
    snprintf(m->project, sizeof m->project, "%s", project);
    if (lab_server_list(v, project, 1, &m->all, &m->count, e)) {
        m->count = 0;
        if (note_refusal(v, e, m->error, sizeof m->error)) {
            lab_models_free(m);
            return -1;
        }
    }
    *out = m;
    return 0;
}

/* ------------------------------------------------------------- one of them */

void lab_model_free(lab_model *m) {
    if (!m) return;
    free(m->facts);
    free(m->layers);
    free(m->settings);
    free(m->versions);
    free(m->jobs);
    free(m);
}

lab_model *lab_model_copy(const lab_model *m) {
    lab_model *c = lab_copy_of(m, sizeof *m);
    if (!c) return NULL;
    c->facts = lab_copy_of(m->facts, m->fact_count * sizeof *m->facts);
    c->layers = lab_copy_of(m->layers, m->layer_count * sizeof *m->layers);
    c->settings = lab_copy_of(m->settings, m->setting_count * sizeof *m->settings);
    c->versions = lab_copy_of(m->versions, m->version_count * sizeof *m->versions);
    c->jobs = lab_copy_of(m->jobs, m->job_count * sizeof *m->jobs);
    if (c->facts && c->layers && c->settings && c->versions && c->jobs) return c;
    lab_model_free(c);
    return NULL;
}

/* its structure alone, without its weights: a few MiB of a model of any size */
static int read_structure(lab_server *v, lab_model *m, nmzp_error *e) {
    lab_request r;
    nmzp_val *head = NULL;
    nmzp_buf data;
    char why[600];
    int failed;
    if (lab_server_can(v, "model-structure", e)) return -1;
    lab_request_begin(&r, "models.download", v->project);
    nmzp_mw_kstr(&r.w, "name", m->name);
    nmzp_mw_kbool(&r.w, "parameters", 0);
    nmzp_buf_init(&data);
    failed = lab_request_download(v, &r, &head, nmzp_write_to_buf, &data, e);
    nmzp_val_free(head);
    if (!failed && lab_structure_read(data.data, data.len, m, why, sizeof why)) failed = lab_refuse(e, why);
    nmzp_buf_free(&data);
    return failed;
}

/* what `before` has of it; 0 = no memory */
static int take_structure(lab_model *m, const lab_model *before) {
    m->facts = lab_copy_of(before->facts, before->fact_count * sizeof *before->facts);
    m->layers = lab_copy_of(before->layers, before->layer_count * sizeof *before->layers);
    m->settings = lab_copy_of(before->settings, before->setting_count * sizeof *before->settings);
    if (!m->facts || !m->layers || !m->settings) return 0;
    m->fact_count = before->fact_count;
    m->layer_count = before->layer_count;
    m->setting_count = before->setting_count;
    return 1;
}

/* The settings can be changed without a new version of the model: this tells whether they were. (It does not tell those
 * of generation: when somebody else changes them, they are seen when the model is opened anew.) */
static int read_summary(lab_server *v, lab_model *m, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    char loss[40], norm[40], config[600];
    lab_request_begin(&r, "models.describe", v->project);
    nmzp_mw_kstr(&r.w, "name", m->name);
    if (lab_request_send(v, &r, &a, e)) return -1;
    lab_get_text(a, "loss", loss, sizeof loss);
    lab_get_text(a, "normalization", norm, sizeof norm);
    lab_get_text(nmzp_get(a, "config"), "summary", config, sizeof config);
    snprintf(m->told, sizeof m->told, "%s, %s, %s", loss, norm, config);
    nmzp_val_free(a);
    return 0;
}

/* Take the structure of `before`, if it has it, and read it if not. A server needs its whole file to say it: it is not
 * asked for with each check. */
static int find_structure(lab_server *v, lab_model *m, const lab_model *before, nmzp_error *e) {
    if (read_summary(v, m, e)) return -1;
    if (!before || before->error[0] || strcmp(before->name, m->name) || strcmp(before->told, m->told) ||
        before->about.version != m->about.version || before->about.changed != m->about.changed ||
        before->about.size != m->about.size)
        return read_structure(v, m, e);
    return take_structure(m, before) ? 0 : lab_no_memory(e);
}

/* the newest first */
static int by_age(const void *pa, const void *pb) {
    const lab_stored *a = pa, *b = pb;
    if (a->changed != b->changed) return a->changed < b->changed ? 1 : -1;
    return strcmp(b->name, a->name);
}

/* the model itself, and its versions, from the list */
static int find_in_list(const lab_models *all, lab_model *m) {
    size_t i, k;
    for (i = 0; i < all->count && strcmp(all->all[i].name, m->name); i++) {
    }
    if (i == all->count) return 0;
    m->about = all->all[i];
    m->version_count = m->about.versions;
    m->versions = calloc(m->version_count + 1, sizeof *m->versions);
    for (k = 0; m->versions && k < m->version_count; k++) m->versions[k] = all->all[i + 1 + k];
    if (m->versions) qsort(m->versions, m->version_count, sizeof *m->versions, by_age);
    return 1;
}

static double number_at(const nmzp_val *map, const char *key) {
    double d;
    return nmzp_get_num(map, key, &d) ? d : NAN;
}

/* what the job j ended with, if it made x */
static void take_loss(lab_stored *x, const nmzp_val *j) {
    const char *id = nmzp_get_str(j, "id");
    if (!id || strcmp(id, x->made_by)) return;
    x->loss = number_at(nmzp_get(j, "result"), "loss");
    x->val = number_at(nmzp_get(j, "result"), "val_loss");
}

/* It is not among the newest jobs: it was looked for before, or is asked about alone. (One that the server has
 * forgotten is no failure: then the loss is not known.) */
static int find_loss(lab_server *v, lab_stored *x, const lab_model *before, nmzp_error *e) {
    lab_request r;
    nmzp_val *j = NULL;
    size_t i;
    for (i = 0; before && i < before->version_count; i++) {
        const lab_stored *was = &before->versions[i];
        if (strcmp(was->name, x->name) || strcmp(was->made_by, x->made_by)) continue;
        x->loss = was->loss;
        x->val = was->val;
        return 0;
    }
    lab_request_begin(&r, "jobs.status", "");
    nmzp_mw_kstr(&r.w, "id", x->made_by);
    if (lab_request_send(v, &r, &j, e)) return v->client.connected ? 0 : -1;
    take_loss(x, j);
    nmzp_val_free(j);
    return 0;
}

static void read_job(const nmzp_val *j, lab_model_job *x) {
    const nmzp_val *stage = nmzp_get(j, "stage");
    char version[200];
    lab_get_text(j, "id", x->id, sizeof x->id);
    lab_get_text(j, "type", x->type, sizeof x->type);
    lab_get_text(j, "state", x->state, sizeof x->state);
    lab_get_text(j, "dataset", x->dataset, sizeof x->dataset);
    x->created = lab_get_int(j, "created", 0);
    lab_get_text(j, "version_saved", version, sizeof version);
    snprintf(x->version, sizeof x->version, "%.79s", version + base_of(version));
    if (lab_get_int(stage, "k", 0))
        snprintf(x->stage, sizeof x->stage, "%lld/%lld", lab_get_int(stage, "k", 0), lab_get_int(stage, "n", 0));
    if (lab_get_int(j, "total", 0) > 0)
        x->done = (double)lab_get_int(j, "done", 0) / (double)lab_get_int(j, "total", 0);
    nmzp_get_num(nmzp_get(j, "progress"), "elapsed_s", &x->elapsed_s);
    nmzp_get_bool(j, "paused", &x->is_paused);
    lab_get_text(j, "after", x->after, sizeof x->after);
}

/* the jobs on it, and from them its losses and those of its versions */
static int read_jobs(lab_server *v, lab_model *m, const lab_model *before, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    const nmzp_val *items;
    size_t i, k;
    lab_request_begin(&r, "jobs.list", v->project);
    nmzp_mw_kint(&r.w, "limit", MAX_JOBS);
    if (lab_request_send(v, &r, &a, e)) return -1;
    items = nmzp_get(a, "items");
    m->jobs = calloc((items ? items->n : 0) + 1, sizeof *m->jobs);
    for (i = 0; items && m->jobs && i < items->n; i++) { /* the newest first */
        const nmzp_val *j = items->items[i];
        const char *on = nmzp_get_str(j, "model");
        int gone = 0; /* the job was on another model of this name */
        nmzp_get_bool(j, "model_gone", &gone);
        if (!gone && on && !strcmp(on, m->name)) read_job(j, &m->jobs[m->job_count++]);
        take_loss(&m->about, j);
        for (k = 0; k < m->version_count; k++) take_loss(&m->versions[k], j);
    }
    nmzp_val_free(a);
    if (!m->jobs) return lab_no_memory(e);
    if (m->about.made_by[0] && isnan(m->about.loss) && find_loss(v, &m->about, NULL, e)) return -1;
    for (k = 0; k < m->version_count; k++)
        if (m->versions[k].made_by[0] && isnan(m->versions[k].loss) && find_loss(v, &m->versions[k], before, e))
            return -1;
    return 0;
}

int lab_server_model(lab_server *v, const lab_models *all, const char *name, const lab_model *before, lab_model **out,
                     nmzp_error *e) {
    lab_model *m = calloc(1, sizeof *m);
    int failed;
    *out = NULL;
    if (!m) return lab_no_memory(e);
    snprintf(m->name, sizeof m->name, "%s", name);
    if (!find_in_list(all, m)) {
        if (all->error[0]) snprintf(m->error, sizeof m->error, "%s", all->error);
        else snprintf(m->error, sizeof m->error, "The project %s has no model named %s", all->project, name);
        *out = m;
        return 0;
    }
    if (!m->versions) failed = lab_no_memory(e);
    else failed = find_structure(v, m, before, e) || read_jobs(v, m, before, e);
    if (failed) failed = note_refusal(v, e, m->error, sizeof m->error);
    if (failed) lab_model_free(m);
    else *out = m;
    return failed ? -1 : 0;
}
