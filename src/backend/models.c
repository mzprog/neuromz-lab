/* models.c — the models of a project on a server: the list, and all about one of them as the neuromz program's `show`
 * and `status` say it. */
#include "server.h"

#include "structure.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_timer.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    free(m->error);
    free(m->all);
    free(m);
}

lab_models *lab_models_copy(const lab_models *m) {
    lab_models *c = lab_copy_of(m, sizeof *m);
    if (!c) return NULL;
    c->all = lab_copy_of(m->all, m->count * sizeof *m->all);
    if (lab_copy_text(&c->error, m->error) && c->all) return c;
    lab_models_free(c);
    return NULL;
}

int lab_server_models(lab_server *v, const char *project, lab_models **out, nmzp_error *e) {
    lab_models *m = calloc(1, sizeof *m);
    *out = NULL;
    if (!m) return lab_no_memory(e);
    snprintf(m->project, sizeof m->project, "%s", project);
    if (lab_server_list(v, project, 1, &m->all, &m->count, e)) {
        m->count = 0;
        if (lab_note_refusal(v, e, &m->error)) {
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
    free(m->name);
    free(m->error);
    free(m->told);
    free(m->structure_path);
    free(m->structure);
    lab_facts_free(m->facts, m->fact_count);
    lab_layers_free(m->layers, m->layer_count);
    lab_facts_free(m->settings, m->setting_count);
    free(m->versions);
    lab_jobs_free_all(m->jobs, m->job_count);
    free(m);
}

lab_model *lab_model_copy(const lab_model *m) {
    lab_model *c = lab_copy_of(m, sizeof *m);
    int texts;
    if (!c) return NULL;
    c->facts = lab_facts_copy(m->facts, m->fact_count);
    c->layers = lab_layers_copy(m->layers, m->layer_count);
    c->settings = lab_facts_copy(m->settings, m->setting_count);
    if (!c->facts) c->fact_count = 0;
    if (!c->layers) c->layer_count = 0;
    if (!c->settings) c->setting_count = 0;
    c->versions = lab_copy_of(m->versions, m->version_count * sizeof *m->versions);
    c->jobs = lab_jobs_copy_all(m->jobs, m->job_count);
    if (!c->jobs) c->job_count = 0;
    c->structure = m->structure ? lab_copy_of(m->structure, m->structure_size) : NULL;
    texts = lab_copy_text(&c->name, m->name);
    texts = lab_copy_text(&c->error, m->error) && texts;
    texts = lab_copy_text(&c->told, m->told) && texts;
    texts = lab_copy_text(&c->structure_path, m->structure_path) && texts;
    if (texts && c->facts && c->layers && c->settings && c->versions && c->jobs && !c->structure == !m->structure)
        return c;
    lab_model_free(c);
    return NULL;
}

/* its structure alone, without its weights: a few MiB of a model of any size */
static int read_structure(lab_server *v, lab_model *m, nmzp_error *e) {
    lab_request r;
    nmzp_val *head = NULL;
    nmzp_buf data;
    char *why = NULL;
    int failed;
    if (lab_server_can(v, "model-structure", e)) return -1;
    lab_request_begin(&r, "models.download", v->project);
    nmzp_mw_kstr(&r.w, "name", m->name);
    nmzp_mw_kbool(&r.w, "parameters", 0);
    nmzp_buf_init(&data);
    failed = lab_request_download(v, &r, &head, nmzp_write_to_buf, &data, e);
    nmzp_val_free(head);
    if (!failed && lab_structure_read(data.data, data.len, m, &why)) failed = lab_refuse(e, lab_or_none(why));
    free(why);
    if (!failed && v->keep_structure) { /* (the model's for a dialog: it keeps it) */
        m->structure = data.data;
        m->structure_size = data.len;
        nmzp_buf_init(&data);
    }
    nmzp_buf_free(&data);
    return failed;
}

/* what `before` has of it; 0 = no memory */
static int take_structure(lab_model *m, const lab_model *before) {
    m->facts = lab_facts_copy(before->facts, before->fact_count);
    m->layers = lab_layers_copy(before->layers, before->layer_count);
    m->settings = lab_facts_copy(before->settings, before->setting_count);
    if (m->facts) m->fact_count = before->fact_count;
    if (m->layers) m->layer_count = before->layer_count;
    if (m->settings) m->setting_count = before->setting_count;
    if (!m->facts || !m->layers || !m->settings) return 0;
    m->traits = before->traits;
    return 1;
}

/* The settings can be changed without a new version of the model: this tells whether they were. (It does not tell those
 * of generation: when somebody else changes them, they are seen when the model is opened anew.) */
static int read_summary(lab_server *v, lab_model *m, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    int failed;
    lab_request_begin(&r, "models.describe", v->project);
    nmzp_mw_kstr(&r.w, "name", m->name);
    if (lab_request_send(v, &r, &a, e)) return -1;
    failed = lab_say(&m->told, "%s, %s, %s", lab_or_none(nmzp_get_str(a, "loss")),
                     lab_or_none(nmzp_get_str(a, "normalization")),
                     lab_or_none(nmzp_get_str(nmzp_get(a, "config"), "summary")));
    nmzp_val_free(a);
    return failed ? lab_no_memory(e) : 0;
}

/* Take the structure of `before`, if it has it, and read it if not. A server needs its whole file to say it: it is not
 * asked for with each check. */
static int find_structure(lab_server *v, lab_model *m, const lab_model *before, nmzp_error *e) {
    if (read_summary(v, m, e)) return -1;
    if (!before || before->error || !before->told || strcmp(before->name, m->name) || strcmp(before->told, m->told) ||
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

lab_model *lab_server_model_quick(const lab_models *all, const char *name) {
    lab_model *m = calloc(1, sizeof *m);
    size_t k;
    if (!m) return NULL;
    m->is_partial = 1;
    if (lab_say(&m->name, "%s", name) || !find_in_list(all, m) || !m->versions) {
        lab_model_free(m);
        return NULL;
    }
    m->facts = calloc(1, sizeof *m->facts); /* (none yet: as lab_model_copy copies them) */
    m->layers = calloc(1, sizeof *m->layers);
    m->settings = calloc(1, sizeof *m->settings);
    m->jobs = calloc(1, sizeof *m->jobs);
    for (k = 0; k < m->version_count; k++) m->versions[k].loss = m->versions[k].val = NAN;
    if (m->facts && m->layers && m->settings && m->jobs) return m;
    lab_model_free(m);
    return NULL;
}

/* what the job j ended with, if it made x */
static void take_loss(lab_stored *x, const lab_job *j) {
    if (strcmp(j->id, x->made_by)) return;
    x->loss = j->loss;
    x->val = j->val;
}

/* It is not among the project's jobs: it was looked for before, or is asked about alone. (One that the server has
 * forgotten is no failure: then the loss is not known.) */
static int find_loss(lab_server *v, lab_stored *x, const lab_model *before, nmzp_error *e) {
    nmzp_val *item;
    lab_job j;
    size_t i;
    for (i = 0; before && i < before->version_count; i++) {
        const lab_stored *was = &before->versions[i];
        if (strcmp(was->name, x->name) || strcmp(was->made_by, x->made_by)) continue;
        x->loss = was->loss;
        x->val = was->val;
        return 0;
    }
    if (lab_server_ask_job(v, x->made_by, 0, &item, e)) return lab_server_is_connected(v) ? 0 : -1;
    lab_read_job(item, &j);
    take_loss(x, &j);
    lab_job_let_go(&j);
    nmzp_val_free(item);
    return 0;
}

/* the jobs on it, and from them its losses and those of its versions */
static int read_jobs(lab_server *v, lab_model *m, const lab_model *before, nmzp_error *e) {
    size_t i, k, count;
    if (lab_server_list_jobs(v, v->project, &m->jobs, &count, e)) return -1;
    for (i = 0; i < count; i++) {
        const lab_job *j = &m->jobs[i];
        take_loss(&m->about, j);
        for (k = 0; k < m->version_count; k++) take_loss(&m->versions[k], j);
        if (!j->is_gone && !strcmp(j->model, m->name)) m->jobs[m->job_count++] = *j;
        else lab_job_let_go(&m->jobs[i]); /* (one that is not kept: what it holds) */
    }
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
    if (lab_say(&m->name, "%s", name)) { /* (whole: the server says what it does with a name that is too long) */
        lab_model_free(m);
        return lab_no_memory(e);
    }
    if (!find_in_list(all, m)) {
        /* Not among them: the server is asked, and says why in its own words (round 5d: Lab said it in its own, and a
         * name that it had cut could be another model's). It may have it now, after the list was read. */
        if (all->error) failed = lab_say(&m->error, "%s", all->error) ? lab_no_memory(e) : 0;
        else if (read_summary(v, m, e)) failed = lab_note_refusal(v, e, &m->error);
        else failed = lab_say(&m->error, "The project %s has no model named %s", all->project, name) ? lab_no_memory(e) : 0;
        if (failed) {
            lab_model_free(m);
            return -1;
        }
        *out = m;
        return 0;
    }
    if (!m->versions) failed = lab_no_memory(e);
    else failed = find_structure(v, m, before, e) || read_jobs(v, m, before, e);
    if (failed) failed = lab_note_refusal(v, e, &m->error);
    if (failed) lab_model_free(m);
    else *out = m;
    return failed ? -1 : 0;
}

/* --------------------------------------------------- a file of this computer */

/* where it is, after what it is; 0 = no memory */
static int add_path(lab_model *m, const char *path) { return !lab_fact_add(&m->facts, &m->fact_count, "File", "%s", path); }

lab_model *lab_model_of_file(const char *path, const char *name) {
    lab_model *m = calloc(1, sizeof *m);
    SDL_PathInfo info;
    size_t i;
    if (!m) return NULL;
    if (lab_say(&m->name, "%s", name)) { /* (whole) */
        lab_model_free(m);
        return NULL;
    }
    snprintf(m->about.name, sizeof m->about.name, "%s", name);
    m->about.loss = m->about.val = NAN;
    if (!SDL_GetPathInfo(path, &info)) { /* (the library's words, whole, as the program says them: round 5d) */
        if (!lab_structure_open_failure(path, &m->error)) return m;
        lab_model_free(m);
        return NULL;
    }
    if (lab_structure_read_file(path, m, &m->error)) {
        if (m->error) return m;
        lab_model_free(m);
        return NULL;
    }
    m->about.size = (long long)info.size;
    m->about.changed = (long long)(info.modify_time / SDL_NS_PER_SECOND);
    m->about.created = (long long)(info.create_time / SDL_NS_PER_SECOND);
    for (i = 0; i < m->layer_count; i++) m->about.params += m->layers[i].params;
    if (add_path(m, path)) return m;
    lab_model_free(m);
    return NULL;
}
