/* projects.c — the projects on a server: the list, and all about one of them. */
#include "server.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAGE 1000 /* the most that a server lists at once */

/* --------------------------------------------------------------- the list */

int lab_server_check_projects(lab_server *v, lab_status *s, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    const nmzp_val *items;
    size_t i, n;
    lab_project *p;
    lab_request_begin(&r, "projects.list", "");
    nmzp_mw_kint(&r.w, "limit", PAGE);
    if (lab_request_send(v, &r, &a, e)) return -1;
    items = nmzp_get(a, "items");
    n = items ? items->n : 0;
    p = calloc(n ? n : 1, sizeof *p);
    for (i = 0; p && i < n; i++) {
        lab_get_text(items->items[i], "name", p[i].name, sizeof p[i].name);
        lab_get_text(items->items[i], "owner", p[i].owner, sizeof p[i].owner);
        nmzp_get_bool(items->items[i], "default", &p[i].is_default);
        p[i].usage = lab_get_int(items->items[i], "usage", -1);
    }
    nmzp_val_free(a);
    if (!p) return lab_no_memory(e);
    free(s->projects);
    s->projects = p;
    s->project_count = n;
    return 0;
}

/* ------------------------------------------------------------- one of them */

void lab_details_free(lab_details *d) {
    if (!d) return;
    free(d->members);
    free(d->models);
    free(d->datasets);
    free(d->jobs);
    free(d);
}

lab_details *lab_details_copy(const lab_details *d) {
    lab_details *c = lab_copy_of(d, sizeof *d);
    if (!c) return NULL;
    c->members = lab_copy_of(d->members, d->member_count * sizeof *d->members);
    c->models = lab_copy_of(d->models, d->model_count * sizeof *d->models);
    c->datasets = lab_copy_of(d->datasets, d->dataset_count * sizeof *d->datasets);
    c->jobs = lab_copy_of(d->jobs, d->job_count * sizeof *d->jobs);
    if (c->members && c->models && c->datasets && c->jobs) return c;
    lab_details_free(c);
    return NULL;
}

static int read_role(lab_server *v, lab_details *d, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    lab_request_begin(&r, "server.info", d->name);
    if (lab_request_send(v, &r, &a, e)) return -1;
    lab_get_text(nmzp_get(a, "user"), "role", d->role, sizeof d->role);
    nmzp_val_free(a);
    return 0;
}

static int read_project(lab_server *v, lab_details *d, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    const nmzp_val *members;
    size_t i;
    lab_request_begin(&r, "projects.describe", "");
    nmzp_mw_kstr(&r.w, "name", d->name);
    if (lab_request_send(v, &r, &a, e)) return -1;
    lab_get_text(a, "owner", d->owner, sizeof d->owner);
    nmzp_get_bool(a, "default", &d->is_default);
    d->created = lab_get_int(a, "created", 0);
    d->usage = lab_get_int(a, "usage", -1);
    members = nmzp_get(a, "members");
    d->members = calloc(members && members->n ? members->n : 1, sizeof *d->members);
    for (i = 0; d->members && members && i < members->n; i++) {
        lab_get_text(members->items[i], "user", d->members[i].user, sizeof d->members[i].user);
        lab_get_text(members->items[i], "role", d->members[i].role, sizeof d->members[i].role);
        d->member_count++;
    }
    nmzp_val_free(a);
    return d->members ? 0 : lab_no_memory(e);
}

static void read_stored(const nmzp_val *item, int is_model, lab_stored *x) {
    memset(x, 0, sizeof *x);
    lab_get_text(item, "name", x->name, sizeof x->name);
    lab_get_text(item, "owner", x->owner, sizeof x->owner);
    lab_get_text(item, is_model ? "storage" : "format", x->kind, sizeof x->kind);
    lab_get_text(item, "job", x->made_by, sizeof x->made_by);
    lab_get_text(item, "path", x->path, sizeof x->path);
    x->size = lab_get_int(item, "size", 0);
    x->version = is_model ? lab_get_int(item, "version", 0) : 0;
    x->created = lab_get_int(item, "created", 0);
    x->changed = lab_get_int(item, is_model ? "updated" : "created", 0);
    x->expires = lab_get_int(item, "expires", 0);
    x->params = lab_get_int(item, "params", 0);
    nmzp_get_bool(item, "deleted_when_downloaded", &x->goes_when_loaded);
    nmzp_get_bool(item, "deleted_after_training", &x->goes_when_used);
    lab_get_text(item, "sha256", x->sha256, sizeof x->sha256);
    lab_get_text(item, "labels", x->labels, sizeof x->labels);
    x->loss = x->val = NAN;
}

int lab_server_list(lab_server *v, const char *project, int is_model, lab_stored **out, size_t *count, nmzp_error *e) {
    char cursor[200] = "";
    *count = 0;
    do {
        lab_request r;
        nmzp_val *a;
        const nmzp_val *items;
        lab_stored *more;
        size_t i, n;
        lab_request_begin(&r, is_model ? "models.list" : "datasets.list", project);
        nmzp_mw_kint(&r.w, "limit", PAGE);
        if (cursor[0]) nmzp_mw_kstr(&r.w, "cursor", cursor);
        if (lab_request_send(v, &r, &a, e)) return -1;
        items = nmzp_get(a, "items");
        n = items ? items->n : 0;
        more = realloc(*out, (*count + n + 1) * sizeof *more);
        if (more) *out = more;
        for (i = 0; more && i < n; i++) read_stored(items->items[i], is_model, &more[(*count)++]);
        lab_get_text(a, "next", cursor, sizeof cursor);
        nmzp_val_free(a);
        if (!more) return lab_no_memory(e);
    } while (cursor[0]);
    if (is_model) lab_sort_models(*out, *count);
    return 0;
}

static void read_job(const nmzp_val *item, lab_project_job *j) {
    memset(j, 0, sizeof *j);
    lab_get_text(item, "id", j->id, sizeof j->id);
    lab_get_text(item, "type", j->type, sizeof j->type);
    lab_get_text(item, "state", j->state, sizeof j->state);
    lab_get_text(item, "owner", j->owner, sizeof j->owner);
    lab_get_text(item, "model", j->model, sizeof j->model);
    lab_get_text(item, "dataset", j->dataset, sizeof j->dataset);
    nmzp_get_bool(item, "paused", &j->is_paused);
    j->created = lab_get_int(item, "created", 0);
}

static int read_jobs(lab_server *v, lab_details *d, nmzp_error *e) {
    char cursor[200] = "";
    do {
        lab_request r;
        nmzp_val *a;
        const nmzp_val *items;
        lab_project_job *more;
        size_t i, n;
        lab_request_begin(&r, "jobs.list", d->name);
        nmzp_mw_kint(&r.w, "limit", PAGE);
        if (cursor[0]) nmzp_mw_kstr(&r.w, "cursor", cursor);
        if (lab_request_send(v, &r, &a, e)) return -1;
        items = nmzp_get(a, "items");
        n = items ? items->n : 0;
        more = realloc(d->jobs, (d->job_count + n + 1) * sizeof *more);
        if (more) d->jobs = more;
        for (i = 0; more && i < n; i++) read_job(items->items[i], &more[d->job_count++]);
        lab_get_text(a, "next", cursor, sizeof cursor);
        nmzp_val_free(a);
        if (!more) return lab_no_memory(e);
    } while (cursor[0]);
    return 0;
}

/* a number or a text at key, as a text; "" for neither */
static void read_value(const nmzp_val *map, const char *key, char *out, size_t n) {
    long long number;
    if (nmzp_get_int(map, key, &number)) snprintf(out, n, "%lld", number);
    else lab_get_text(map, key, out, n);
}

static int read_settings(lab_server *v, lab_details *d, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    const nmzp_val *all;
    size_t i;
    lab_request_begin(&r, "settings.show", d->name);
    if (lab_request_send(v, &r, &a, e)) return -1;
    all = nmzp_get(a, "settings");
    for (i = 0; all && i < all->n && i < LAB_MAX_SETTINGS; i++) {
        lab_setting *x = &d->settings[d->setting_count++];
        snprintf(x->name, sizeof x->name, "%s", all->items[i]->key);
        read_value(all->items[i], "value", x->value, sizeof x->value);
        read_value(all->items[i], "set", x->own, sizeof x->own);
        lab_get_text(all->items[i], "source", x->source, sizeof x->source);
    }
    nmzp_val_free(a);
    return 0;
}

int lab_server_details(lab_server *v, const char *name, lab_details **out, nmzp_error *e) {
    lab_details *d = calloc(1, sizeof *d);
    int failed;
    *out = NULL;
    if (!d) return lab_no_memory(e);
    snprintf(d->name, sizeof d->name, "%s", name);
    failed = read_project(v, d, e) || read_role(v, d, e) ||
             lab_server_list(v, name, 1, &d->models, &d->model_count, e) ||
             lab_server_list(v, name, 0, &d->datasets, &d->dataset_count, e) || read_jobs(v, d, e) ||
             read_settings(v, d, e);
    if (failed && e->code > 0 && v->client.connected) { /* the server is there, and says no */
        lab_error_text(e, d->error, sizeof d->error);
        failed = 0;
    }
    if (failed) lab_details_free(d);
    else *out = d;
    return failed ? -1 : 0;
}
