/* projects.c — the projects on a server: the list, all about one of them, and the changes that the neuromz program's
 * `project`, `grant` and `revoke` make. */
#include "server.h"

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
    free(d);
}

/* a copy of an array; NULL when there is no memory */
static void *copy_of(const void *p, size_t bytes) {
    void *copy = malloc(bytes ? bytes : 1);
    if (copy && bytes) memcpy(copy, p, bytes);
    return copy;
}

lab_details *lab_details_copy(const lab_details *d) {
    lab_details *c = copy_of(d, sizeof *d);
    if (!c) return NULL;
    c->members = copy_of(d->members, d->member_count * sizeof *d->members);
    c->models = copy_of(d->models, d->model_count * sizeof *d->models);
    c->datasets = copy_of(d->datasets, d->dataset_count * sizeof *d->datasets);
    if (c->members && c->models && c->datasets) return c;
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
    lab_get_text(item, "name", x->name, sizeof x->name);
    lab_get_text(item, "owner", x->owner, sizeof x->owner);
    lab_get_text(item, is_model ? "storage" : "format", x->kind, sizeof x->kind);
    lab_get_text(item, "job", x->made_by, sizeof x->made_by);
    lab_get_text(item, "path", x->path, sizeof x->path);
    x->size = lab_get_int(item, "size", 0);
    x->version = is_model ? lab_get_int(item, "version", 0) : 0;
    x->changed = lab_get_int(item, is_model ? "updated" : "created", 0);
    x->expires = lab_get_int(item, "expires", 0);
}

/* all the models, or the datasets, page after page */
static int list_stored(lab_server *v, const char *project, int is_model, lab_stored **out, size_t *count,
                       nmzp_error *e) {
    char cursor[200] = "";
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
    return 0;
}

static int read_jobs(lab_server *v, lab_details *d, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    const nmzp_val *items;
    size_t i;
    lab_request_begin(&r, "jobs.list", d->name);
    nmzp_mw_kint(&r.w, "limit", LAB_NEWEST_JOBS);
    if (lab_request_send(v, &r, &a, e)) return -1;
    d->job_count = lab_get_int(a, "total", 0);
    items = nmzp_get(a, "items");
    for (i = 0; items && i < items->n && i < LAB_NEWEST_JOBS; i++) {
        lab_project_job *j = &d->jobs[d->shown_jobs++];
        lab_get_text(items->items[i], "id", j->id, sizeof j->id);
        lab_get_text(items->items[i], "type", j->type, sizeof j->type);
        lab_get_text(items->items[i], "state", j->state, sizeof j->state);
        lab_get_text(items->items[i], "model", j->model, sizeof j->model);
        lab_get_text(items->items[i], "dataset", j->dataset, sizeof j->dataset);
    }
    nmzp_val_free(a);
    lab_request_begin(&r, "batches.list", d->name);
    nmzp_mw_kint(&r.w, "limit", 1);
    if (lab_request_send(v, &r, &a, e)) return -1;
    d->batch_count = lab_get_int(a, "total", 0);
    nmzp_val_free(a);
    return 0;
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
        long long number;
        snprintf(x->name, sizeof x->name, "%s", all->items[i]->key);
        if (nmzp_get_int(all->items[i], "value", &number)) snprintf(x->value, sizeof x->value, "%lld", number);
        else lab_get_text(all->items[i], "value", x->value, sizeof x->value);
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
             list_stored(v, name, 1, &d->models, &d->model_count, e) ||
             list_stored(v, name, 0, &d->datasets, &d->dataset_count, e) || read_jobs(v, d, e) ||
             read_settings(v, d, e);
    if (failed && e->code > 0 && v->client.connected) { /* the server is there, and says no */
        lab_error_text(e, d->error, sizeof d->error);
        failed = 0;
    }
    if (failed) lab_details_free(d);
    else *out = d;
    return failed ? -1 : 0;
}

/* -------------------------------------------------------------- the changes */

int lab_server_change(lab_server *v, const lab_change *c, nmzp_error *e) {
    static const char *const ops[LAB_CHANGE_COUNT] = {
        [LAB_CHANGE_CREATE] = "projects.create", [LAB_CHANGE_USE] = "projects.describe",
        [LAB_CHANGE_DELETE] = "projects.delete", [LAB_CHANGE_DELETE_ALL] = "projects.delete",
        [LAB_CHANGE_GRANT] = "projects.grant",   [LAB_CHANGE_REVOKE] = "projects.revoke",
    };
    if (c->name[0]) { /* (the user's default project is always there) */
        lab_request r;
        lab_request_begin(&r, ops[c->kind], "");
        nmzp_mw_kstr(&r.w, "name", c->name);
        if (c->user[0]) nmzp_mw_kstr(&r.w, "user", c->user);
        if (c->role[0]) nmzp_mw_kstr(&r.w, "role", c->role);
        if (c->kind == LAB_CHANGE_DELETE_ALL) nmzp_mw_kbool(&r.w, "force", 1);
        if (lab_request_send(v, &r, NULL, e)) return -1;
    }
    if (c->kind == LAB_CHANGE_USE) snprintf(v->project, sizeof v->project, "%s", c->name);
    return 0;
}
