/* projects.c — the projects on a server: the list, and all about one of them. */
#include "server.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAGE 1000 /* the most that a server lists at once */

/* --------------------------------------------------------------- the list */

lab_project *lab_projects_copy_all(const lab_project *all, size_t count) {
    lab_project *c = lab_copy_of(all, count * sizeof *all);
    size_t i;
    for (i = 0; c && i < count; i++) c[i].description = lab_hold(all[i].description);
    return c;
}

void lab_projects_free_all(lab_project *all, size_t count) {
    size_t i;
    for (i = 0; all && i < count; i++) lab_let_go(all[i].description);
    free(all);
}

void lab_read_project_info(const nmzp_val *project, lab_usage *detail, const char **description, long long *last_used) {
    const nmzp_val *d = nmzp_get(project, "usage_detail");
    memset(detail, 0, sizeof *detail);
    if (d && d->type == NMZP_MAP) { /* (round 6a: project-info) "the rest" is the jobs', the uploads' and the imports' */
        detail->is_known = 1;
        detail->models = lab_get_int(d, "models", 0) + lab_get_int(d, "client_models", 0);
        detail->datasets = lab_get_int(d, "datasets", 0);
        detail->rest = lab_get_int(d, "jobs", 0) + lab_get_int(d, "uploads", 0) + lab_get_int(d, "imports", 0);
        detail->has_collections = nmzp_get(d, "collections") != NULL; /* (round 6d) */
        detail->collections = lab_get_int(d, "collections", 0);
    }
    lab_held_set(description, nmzp_get_str(project, "description"));
    *last_used = lab_get_int(project, "last_used", 0);
}

/* as the server has it: an admin is an owner of every project, another user has the role of a member, and a login that
 * may only read reads */
static void read_role(const nmzp_val *project, const lab_status *s, char *role, size_t n) {
    const nmzp_val *members = nmzp_get(project, "members");
    size_t i;
    role[0] = '\0';
    for (i = 0; members && i < members->n; i++) {
        const char *user = nmzp_get_str(members->items[i], "user");
        if (user && !strcmp(user, s->user)) lab_get_text(members->items[i], "role", role, n);
    }
    if (s->is_admin) snprintf(role, n, "owner");
    if (role[0] && strcmp(role, "reader") && !s->may_train) snprintf(role, n, "reader");
}

int lab_server_check_projects(lab_server *v, lab_status *s, nmzp_error *e) {
    char *cursor = NULL;
    lab_project *p = NULL;
    size_t count = 0;
    do { /* every page, each from the one before's "next" */
        lab_request r;
        nmzp_val *a;
        const nmzp_val *items;
        lab_project *more;
        size_t i, n;
        lab_request_begin(&r, "projects.list", "");
        nmzp_mw_kint(&r.w, "limit", PAGE);
        if (cursor) nmzp_mw_kstr(&r.w, "cursor", cursor);
        if (lab_request_send(v, &r, &a, e)) {
            free(p);
            free(cursor);
            return -1;
        }
        items = nmzp_get(a, "items");
        n = items ? items->n : 0;
        more = realloc(p, (count + n + 1) * sizeof *more);
        if (more) {
            p = more;
            memset(p + count, 0, (n + 1) * sizeof *p);
        }
        for (i = 0; more && i < n; i++, count++) {
            lab_get_text(items->items[i], "name", p[count].name, sizeof p[count].name);
            lab_get_text(items->items[i], "owner", p[count].owner, sizeof p[count].owner);
            nmzp_get_bool(items->items[i], "default", &p[count].is_default);
            read_role(items->items[i], s, p[count].role, sizeof p[count].role);
            p[count].usage = lab_get_int(items->items[i], "usage", -1);
            lab_read_project_info(items->items[i], &p[count].detail, &p[count].description, &p[count].last_used);
        }
        if (lab_take_text(a, "next", &cursor)) more = NULL;
        nmzp_val_free(a);
        if (!more) {
            lab_projects_free_all(p, count);
            free(cursor);
            return lab_no_memory(e);
        }
    } while (cursor && *cursor);
    free(cursor);
    lab_projects_free_all(s->projects, s->project_count);
    s->projects = p;
    s->project_count = count;
    return 0;
}

/* ------------------------------------------------------------- one of them */

void lab_details_free(lab_details *d) {
    size_t i;
    if (!d) return;
    lab_let_go(d->description);
    free(d->error);
    free(d->settings);
    free(d->members);
    free(d->models);
    for (i = 0; d->datasets && i < d->dataset_count; i++) free(d->datasets[i].path);
    free(d->datasets);
    lab_jobs_free_all(d->jobs, d->job_count);
    free(d);
}

lab_details *lab_details_copy(const lab_details *d) {
    lab_details *c = lab_copy_of(d, sizeof *d);
    size_t i;
    int texts = 1;
    if (!c) return NULL;
    c->error = NULL;
    c->description = lab_hold(d->description);
    c->settings = lab_copy_of(d->settings, d->setting_count * sizeof *d->settings);
    c->members = lab_copy_of(d->members, d->member_count * sizeof *d->members);
    c->models = lab_copy_of(d->models, d->model_count * sizeof *d->models);
    c->datasets = lab_copy_of(d->datasets, d->dataset_count * sizeof *d->datasets);
    c->jobs = lab_jobs_copy_all(d->jobs, d->job_count);
    if (!c->jobs) c->job_count = 0;
    for (i = 0; c->datasets && i < d->dataset_count; i++) c->datasets[i].path = NULL;
    for (i = 0; c->datasets && i < d->dataset_count && texts; i++)
        texts = lab_copy_text(&c->datasets[i].path, d->datasets[i].path);
    if (c->settings && c->members && c->models && c->datasets && c->jobs && texts && lab_copy_text(&c->error, d->error))
        return c;
    lab_details_free(c);
    return NULL;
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
    lab_read_project_info(a, &d->detail, &d->description, &d->last_used);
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

/* 0 = ok; -1 = no memory */
static int read_stored(const nmzp_val *item, int is_model, lab_stored *x) {
    memset(x, 0, sizeof *x);
    lab_get_text(item, "name", x->name, sizeof x->name);
    lab_get_text(item, "owner", x->owner, sizeof x->owner);
    lab_get_text(item, is_model ? "storage" : "format", x->kind, sizeof x->kind);
    lab_get_text(item, "job", x->made_by, sizeof x->made_by);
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
    nmzp_get_bool(item, "weights_only", &x->is_weights_only); /* (round 5e: weights-only-versions) */
    x->parts = lab_get_int(nmzp_get(item, "parts"), "count", 0); /* (a dataset split the old way: its parts on disk) */
    x->parts_size = lab_get_int(nmzp_get(item, "parts"), "size", 0);
    if (is_model) lab_get_text(item, "kind", x->model_kind, sizeof x->model_kind); /* (round 6a: model-summary) */
    x->context = is_model ? lab_get_int(item, "context", 0) : 0;
    x->loss = x->val = NAN;
    return is_model ? 0 : lab_take_text(item, "path", &x->path); /* (a dataset's alone: it is whole) */
}

int lab_server_list(lab_server *v, const char *project, int is_model, lab_stored **out, size_t *count, nmzp_error *e) {
    char *cursor = NULL;
    *count = 0;
    do {
        lab_request r;
        nmzp_val *a;
        const nmzp_val *items;
        lab_stored *more;
        size_t i, n;
        lab_request_begin(&r, is_model ? "models.list" : "datasets.list", project);
        nmzp_mw_kint(&r.w, "limit", PAGE);
        if (cursor) nmzp_mw_kstr(&r.w, "cursor", cursor);
        if (lab_request_send(v, &r, &a, e)) {
            free(cursor);
            return -1;
        }
        items = nmzp_get(a, "items");
        n = items ? items->n : 0;
        more = realloc(*out, (*count + n + 1) * sizeof *more);
        if (more) *out = more;
        for (i = 0; more && i < n; i++)
            if (read_stored(items->items[i], is_model, &more[(*count)++])) more = NULL;
        if (lab_take_text(a, "next", &cursor)) more = NULL;
        nmzp_val_free(a);
        if (!more) {
            free(cursor);
            return lab_no_memory(e);
        }
    } while (cursor && *cursor);
    free(cursor);
    if (is_model) lab_sort_models(*out, *count);
    return 0;
}

/* a number or a text at key, as a text; "" for neither */
static void read_value(const nmzp_val *map, const char *key, char *out, size_t n) {
    long long number;
    if (nmzp_get_int(map, key, &number)) snprintf(out, n, "%lld", number);
    else lab_get_text(map, key, out, n);
}

int lab_read_settings(const nmzp_val *all, lab_setting **out, size_t *count) {
    size_t i, n = all ? all->n : 0;
    lab_setting *read = calloc(n + 1, sizeof *read);
    if (!read) return -1;
    for (i = 0; i < n; i++) {
        lab_setting *x = &read[i];
        snprintf(x->name, sizeof x->name, "%s", all->items[i]->key);
        read_value(all->items[i], "value", x->value, sizeof x->value);
        read_value(all->items[i], "set", x->own, sizeof x->own);
        lab_get_text(all->items[i], "source", x->source, sizeof x->source);
    }
    free(*out);
    *out = read;
    *count = n;
    return 0;
}

static int read_settings(lab_server *v, lab_details *d, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    lab_request_begin(&r, "settings.show", d->name);
    if (lab_request_send(v, &r, &a, e)) return -1;
    if (lab_read_settings(nmzp_get(a, "settings"), &d->settings, &d->setting_count)) {
        nmzp_val_free(a);
        return lab_no_memory(e);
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
    failed = read_project(v, d, e) || lab_server_role(v, name, d->role, sizeof d->role, e) ||
             lab_server_list(v, name, 1, &d->models, &d->model_count, e) ||
             lab_server_list(v, name, 0, &d->datasets, &d->dataset_count, e) ||
             lab_server_list_jobs(v, name, &d->jobs, &d->job_count, e) || read_settings(v, d, e);
    if (failed && e->code > 0 && lab_server_is_connected(v)) { /* the server is there, and says no */
        failed = lab_error_copy(e, &d->error) ? lab_no_memory(e) : 0;
    }
    if (failed) lab_details_free(d);
    else *out = d;
    return failed ? -1 : 0;
}
