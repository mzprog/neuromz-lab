/* server.c — a NeuroMZ server: what Lab asks with each check, and the answers into the status. */
#include "server.h"

#include "backend.h"
#include "layer.h"

#include <SDL3/SDL.h>

#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the layer's context on the profile, started without a command: `neuromz --quiet --profile P`, or with the values */
static int start(lab_server *v, const lab_config *c, int unsaved) {
    char host[300], *argv[12];
    int argc = 0, shell = 0;
    memset(v, 0, sizeof *v);
    if (!lab_copy_text(&v->project, lab_or_none(c->project))) return -1; /* (whole: the server says if it is too long) */
    v->reader = lab_reader_open(NULL);
    if (!v->reader) {
        lab_server_close(v);
        return -1;
    }
    argv[argc++] = (char *)"neuromz";
    argv[argc++] = (char *)"--quiet";
    if (unsaved) {
        snprintf(host, sizeof host, strchr(c->host, ':') ? "[%s]:%d" : "%s:%d", c->host, c->port);
        argv[argc++] = (char *)"--host";
        argv[argc++] = host;
        if (lab_or_none(c->user)[0]) {
            argv[argc++] = (char *)"--user";
            argv[argc++] = (char *)c->user;
        } else if (lab_or_none(c->token)[0]) {
            argv[argc++] = (char *)"--token";
            argv[argc++] = (char *)c->token;
        }
    } else {
        argv[argc++] = (char *)"--profile";
        argv[argc++] = (char *)lab_or_none(c->profile);
    }
    if (lab_or_none(c->project)[0]) {
        argv[argc++] = (char *)"--project";
        argv[argc++] = (char *)c->project;
    }
    argv[argc] = NULL;
    if (lab_or_none(c->password)[0]) nmzc_set_password(lab_reader_ctx(v->reader), c->password);
    if (nmzc_start(lab_reader_ctx(v->reader), argc, argv, &shell)) { /* (the configuration was read before: it is right) */
        lab_server_close(v);
        return -1;
    }
    return 0;
}

int lab_server_init(lab_server *v, const lab_config *c) { return start(v, c, 0); }
int lab_server_init_unsaved(lab_server *v, const lab_config *c) { return start(v, c, 1); }

void lab_server_renew(lab_server *v, const char *user, const char *password) {
    (void)user; /* (the profile's) */
    if (!v->reader) return;
    nmzc_set_password(lab_reader_ctx(v->reader), password);
    nmzc_disconnect(lab_reader_ctx(v->reader)); /* (the next request signs in with it) */
}

void lab_server_close(lab_server *v) {
    if (v->reader) nmzc_finish(lab_reader_ctx(v->reader), 0);
    lab_reader_close(v->reader);
    v->reader = NULL;
    free(v->project);
    v->project = NULL;
    lab_live_let_go(&v->live);
}

int lab_server_is_connected(const lab_server *v) {
    nmzc_link l;
    int connected;
    if (!v->reader) return 0;
    nmzc_link_get(lab_reader_ctx(v->reader), &l);
    connected = l.connected;
    nmzc_link_free(&l); /* (its texts: the caller's since round 5d) */
    return connected;
}

int lab_server_has(lab_server *v, const char *capability) {
    return v->reader && nmzc_has(lab_reader_ctx(v->reader), capability) == 1;
}

/* --------------------------------------------------------------- requests */

void lab_request_begin(lab_request *r, const char *op, const char *project) {
    nmzp_buf_init(&r->b);
    nmzp_mw_init(&r->w, &r->b);
    nmzp_mw_map(&r->w);
    nmzp_mw_kstr(&r->w, "op", op);
    if (project[0]) nmzp_mw_kstr(&r->w, "project", project);
}

/* "server HOST:PORT (profile P): cannot connect to HOST:PORT: why" as Lab says it: "cannot connect to HOST:PORT: why",
 * without the program's naming of the server before it (round 5c left the port out, too) */
static void own_words(const char *said, nmzp_error *e) {
    const char *from = said;
    if (!strncmp(said, "server ", 7)) { /* "server ADDRESS[ (profile P)][, user U][, project X]: " */
        const char *past = said + 7 + strcspn(said + 7, " :"), *end;
        if (*past == ':' && past[1] >= '0' && past[1] <= '9') past += 1 + strspn(past + 1, "0123456789"); /* (its port) */
        if (*past == ' ' && past[1] == '(' && strchr(past, ')')) past = strchr(past, ')') + 1;
        if ((end = strstr(past, ": ")) != NULL) from = end + 2;
    }
    nmzp_error_say(e, "%s", from);
}

/* after a request (sent with a connection that was there, or not): why it failed, if it did */
static int ended(lab_server *v, int was_connected, int rc, nmzp_error *e) {
    nmzc_failure f;
    nmzc_link l;
    if (!rc) return 0;
    nmzc_failure_get(lab_reader_ctx(v->reader), &f);
    nmzc_link_get(lab_reader_ctx(v->reader), &l);
    nmzp_error_clear(e);
    e->code = f.reached ? f.code : -1;
    snprintf(e->name, sizeof e->name, "%.*s", (int)sizeof e->name - 1, f.name); /* (a word of §11) */
    if (lab_or_none(f.job)[0]) lab_copy_text(&e->job_id, f.job); /* (whole; without memory, none) */
    e->retry_after_s = f.retry_after_s; /* (64 bits since round 5d) */
    if (f.reached) nmzp_error_say(e, "%s", lab_or_none(f.server_message)); /* (as the server wrote it) */
    else own_words(lab_or_none(f.message), e);
    l.greeted = l.greeted && !was_connected; /* (one that was there greeted before, and is gone now) */
    v->answered = f.reached || l.greeted;
    v->needs_login = !f.reached && l.greeted && !lab_or_none(l.auth)[0];
    nmzc_failure_free(&f); /* (the caller's since round 5d) */
    nmzc_link_free(&l);
    return -1;
}

int lab_request_send(lab_server *v, lab_request *r, nmzp_val **out, nmzp_error *e) {
    nmzp_val *answer = NULL;
    int rc;
    nmzp_mw_end_map(&r->w);
    int was = lab_server_is_connected(v);
    rc = v->reader ? nmzc_ask(lab_reader_ctx(v->reader), r->b.data, r->b.len, &answer) : -1;
    nmzp_buf_free(&r->b);
    if (!v->reader) return lab_no_memory(e);
    if (out) *out = answer;
    else nmzp_val_free(answer);
    return ended(v, was, rc, e);
}

int lab_server_plan_jobs(lab_server *v, const char *project, const char *model, const char *batch_in, char *batch,
                         size_t n, nmzp_val **jobs, nmzp_error *e) {
    int was = lab_server_is_connected(v);
    char *found = NULL; /* (the layer's, whole: a batch's id, "b" and a number) */
    int rc = v->reader ? nmzc_plan(lab_reader_ctx(v->reader), project, model, batch_in, &found, jobs) : -1;
    if (!rc && n) snprintf(batch, n, "%s", lab_or_none(found));
    free(found);
    if (!v->reader) return lab_no_memory(e);
    return ended(v, was, rc, e);
}

int lab_request_download(lab_server *v, lab_request *r, nmzp_val **head, nmzp_write_fn write, void *user,
                         nmzp_error *e) {
    int rc;
    nmzp_mw_end_map(&r->w);
    int was = lab_server_is_connected(v);
    rc = v->reader ? nmzc_ask_download(lab_reader_ctx(v->reader), r->b.data, r->b.len, head, write, user) : -1;
    nmzp_buf_free(&r->b);
    if (!v->reader) return lab_no_memory(e);
    return ended(v, was, rc, e);
}

void lab_get_text(const nmzp_val *map, const char *key, char *out, size_t n) {
    const char *s = nmzp_get_str(map, key);
    snprintf(out, n, "%s", s ? s : "");
}

long long lab_get_int(const nmzp_val *map, const char *key, long long none) {
    long long i;
    return nmzp_get_int(map, key, &i) ? i : none;
}

double lab_get_number(const nmzp_val *map, const char *key) {
    double d;
    return nmzp_get_num(map, key, &d) ? d : NAN;
}

const char *const lab_limit_names[LAB_LIMIT_COUNT] = {"quota_mb",   "max_concurrent_jobs", "max_queued_jobs",
                                                      "max_epochs", "gpu_minutes_per_day", "max_keep_alive_minutes"};

int lab_error_copy(const nmzp_error *e, char **out) {
    return lab_say(out, "%s", nmzp_error_message(e)[0] ? nmzp_error_message(e) : "the server does not say why");
}

int lab_take_text(const nmzp_val *map, const char *key, char **out) {
    const char *s = nmzp_get_str(map, key);
    free(*out);
    *out = NULL;
    return s && *s && !lab_copy_text(out, s) ? -1 : 0;
}

int lab_refuse(nmzp_error *e, const char *text) {
    nmzp_error_clear(e);
    e->code = -1;
    nmzp_error_say(e, "%s", text);
    return -1;
}

int lab_no_memory(nmzp_error *e) { return lab_refuse(e, "out of memory"); }

int lab_note_refusal(const lab_server *v, const nmzp_error *e, char **error) {
    if (!lab_server_is_connected(v)) return -1;
    return lab_error_copy(e, error);
}

/* ------------------------------------------------------------ the facts */

int lab_fact_vadd(lab_fact **all, size_t *count, const char *name, const char *format, va_list args) {
    lab_fact *more = realloc(*all, (*count + 1) * sizeof *more), f = {NULL, NULL};
    if (!more) return -1;
    *all = more;
    if (!lab_copy_text(&f.name, name) || lab_vsay(&f.value, format, args)) {
        free(f.name);
        free(f.value);
        return -1;
    }
    more[(*count)++] = f;
    return 0;
}

int lab_fact_add(lab_fact **all, size_t *count, const char *name, const char *format, ...) {
    va_list args;
    int failed;
    va_start(args, format);
    failed = lab_fact_vadd(all, count, name, format, args);
    va_end(args);
    return failed;
}

void lab_facts_free(lab_fact *all, size_t count) {
    size_t i;
    for (i = 0; all && i < count; i++) {
        free(all[i].name);
        free(all[i].value);
    }
    free(all);
}

lab_fact *lab_facts_copy(const lab_fact *all, size_t count) {
    lab_fact *c = calloc(count + 1, sizeof *c);
    size_t i;
    for (i = 0; c && i < count; i++)
        if (!lab_copy_text(&c[i].name, all[i].name) || !lab_copy_text(&c[i].value, all[i].value)) {
            lab_facts_free(c, i + 1);
            return NULL;
        }
    return c;
}

void lab_devices_free(lab_device *all, size_t count) {
    size_t i;
    for (i = 0; all && i < count; i++) {
        free(all[i].description);
        free(all[i].reason);
    }
    free(all);
}

lab_device *lab_devices_copy(const lab_device *all, size_t count) {
    lab_device *c = calloc(count + 1, sizeof *c);
    size_t i;
    for (i = 0; c && i < count; i++) {
        c[i] = all[i];
        c[i].description = c[i].reason = NULL;
        if (!lab_copy_text(&c[i].description, all[i].description) || !lab_copy_text(&c[i].reason, all[i].reason)) {
            lab_devices_free(c, i + 1);
            return NULL;
        }
    }
    return c;
}

void lab_layers_free(lab_layer *all, size_t count) {
    size_t i;
    for (i = 0; all && i < count; i++) free(all[i].description);
    free(all);
}

lab_layer *lab_layers_copy(const lab_layer *all, size_t count) {
    lab_layer *c = calloc(count + 1, sizeof *c);
    size_t i;
    for (i = 0; c && i < count; i++) {
        c[i].params = all[i].params;
        if (!lab_copy_text(&c[i].description, all[i].description)) {
            lab_layers_free(c, i + 1);
            return NULL;
        }
    }
    return c;
}

void lab_ranks_free(lab_rank *all, size_t count) {
    size_t i;
    for (i = 0; all && i < count; i++) {
        free(all[i].name);
        free(all[i].targets);
    }
    free(all);
}

lab_rank *lab_ranks_copy(const lab_rank *all, size_t count) {
    lab_rank *c = calloc(count + 1, sizeof *c);
    size_t i;
    for (i = 0; c && i < count; i++) {
        c[i] = all[i];
        c[i].name = c[i].targets = NULL;
        if (!lab_copy_text(&c[i].name, all[i].name) || !lab_copy_text(&c[i].targets, all[i].targets)) {
            lab_ranks_free(c, i + 1);
            return NULL;
        }
    }
    return c;
}

int lab_server_connect(lab_server *v, nmzp_error *e) {
    lab_request r;
    if (lab_server_is_connected(v)) return 0;
    lab_request_begin(&r, "server.info", "");
    return lab_request_send(v, &r, NULL, e);
}

int lab_server_can(lab_server *v, const char *capability, nmzp_error *e) {
    if (lab_server_connect(v, e)) return -1;
    return lab_server_has(v, capability) ? 0 : lab_refuse(e, "The server is too old for this: it needs a "
                                                                       "newer neuromz-server");
}


/* a list of texts has this one */
static int lists(const nmzp_val *list, const char *want) {
    size_t i;
    for (i = 0; list && i < list->n; i++)
        if (nmzp_str(list->items[i]) && !strcmp(nmzp_str(list->items[i]), want)) return 1;
    return 0;
}

int lab_server_hello(lab_server *v, lab_status *s, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    const nmzp_val *user;
    lab_request_begin(&r, "server.info", v->project);
    if (lab_request_send(v, &r, &a, e)) return -1;
    user = nmzp_get(a, "user");
    lab_get_text(a, "name", s->server, sizeof s->server);
    lab_get_text(a, "version", s->version, sizeof s->version);
    lab_get_text(user, "name", s->user, sizeof s->user);
    lab_get_text(user, "role", s->role, sizeof s->role);
    lab_get_text(user, "role_project", s->role_project, sizeof s->role_project);
    lab_get_text(user, "auth", s->signed_in, sizeof s->signed_in);
    if (!strcmp(s->signed_in, "hmac-sha256")) snprintf(s->signed_in, sizeof s->signed_in, "token"); /* (its proof) */
    s->is_admin = 0;
    nmzp_get_bool(user, "admin", &s->is_admin);
    s->may_train = lists(nmzp_get(user, "permissions"), "train");
    s->has_users = strcmp(nmzp_get_str(a, "mode") ? nmzp_get_str(a, "mode") : "", "tokens") != 0;
    s->uptime_s = s->storage_used = 0;
    nmzp_get_int(a, "uptime_s", &s->uptime_s);
    nmzp_get_int(user, "usage", &s->storage_used);
    nmzp_val_free(a);
    return 0;
}

int lab_server_role(lab_server *v, const char *project, char *role, size_t n, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    lab_request_begin(&r, "server.info", project);
    if (lab_request_send(v, &r, &a, e)) return -1;
    lab_get_text(nmzp_get(a, "user"), "role", role, n);
    nmzp_val_free(a);
    return 0;
}

/* the settings that bound what the user does, of those the server lists; 0 is no limit */
static void read_limits(const nmzp_val *settings, lab_status *s) {
    size_t i;
    s->limit_count = 0;
    for (i = 0; i < LAB_LIMIT_COUNT; i++) {
        long long value;
        if (!nmzp_get_int(nmzp_get(settings, lab_limit_names[i]), "value", &value) || value <= 0) continue;
        snprintf(s->limits[s->limit_count].name, sizeof s->limits[0].name, "%s", lab_limit_names[i]);
        s->limits[s->limit_count++].value = value;
    }
}

/* 0 = ok; -1 = no memory */
static int read_device(const nmzp_val *backend, lab_device *d) {
    memset(d, 0, sizeof *d);
    lab_get_text(backend, "name", d->name, sizeof d->name);
    if (!lab_copy_text(&d->description, lab_or_none(nmzp_get_str(backend, "device"))) ||
        !lab_copy_text(&d->reason, lab_or_none(nmzp_get_str(backend, "reason"))))
        return -1;
    lab_get_text(backend, "compute_capability", d->compute_capability, sizeof d->compute_capability);
    nmzp_get_bool(backend, "available", &d->ready);
    if (nmzp_get_num(backend, "memory_total_mb", &d->total_mb) && !nmzp_get_num(backend, "memory_free_mb", &d->free_mb))
        d->free_mb = -1; /* the server gave the GPU back: asking would start it again */
    return 0;
}

static int read_capabilities(lab_server *v, lab_status *s, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    const nmzp_val *backends;
    lab_device *all;
    size_t i, n;
    lab_request_begin(&r, "server.capabilities", "");
    if (lab_request_send(v, &r, &a, e)) return -1;
    backends = nmzp_get(a, "backends");
    n = backends ? backends->n : 0;
    if ((all = calloc(n + 1, sizeof *all)) == NULL) {
        nmzp_val_free(a);
        return lab_no_memory(e);
    }
    for (i = 0; i < n; i++)
        if (read_device(backends->items[i], &all[i])) {
            lab_devices_free(all, i + 1);
            nmzp_val_free(a);
            return lab_no_memory(e);
        }
    lab_devices_free(s->devices, s->device_count);
    s->devices = all;
    s->device_count = n;
    lab_get_text(a, "default_device", s->default_device, sizeof s->default_device);
    read_limits(nmzp_get(nmzp_get(a, "settings"), "values"), s);
    nmzp_val_free(a);
    return 0;
}

/* The user's own quota: the limits in force have only the project's. */
static int read_quota(lab_server *v, lab_status *s, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    s->quota_mb = -1;
    if (!lab_server_has(v, "storage")) return 0;
    lab_request_begin(&r, "storage.usage", v->project);
    if (lab_request_send(v, &r, &a, e)) return -1;
    nmzp_get_int(a, "quota_mb", &s->quota_mb);
    nmzp_val_free(a);
    return 0;
}

int lab_server_check(lab_server *v, lab_status *s, nmzp_error *e) {
    if (lab_server_hello(v, s, e) || read_quota(v, s, e) || read_capabilities(v, s, e) ||
        lab_server_check_projects(v, s, e))
        return -1;
    s->can_delete_data = lab_server_has(v, "datasets-delete-many");
    s->can.tokenize = lab_server_has(v, "tokenize"); /* (round 6a) */
    s->can.vocab_review = lab_server_has(v, "vocab-review");
    s->can.model_summary = lab_server_has(v, "model-summary");
    s->can.batch_pause = lab_server_has(v, "batch-pause");
    s->can.job_metrics = lab_server_has(v, "job-metrics");
    s->can.project_info = lab_server_has(v, "project-info");
    s->can.val_per_file = lab_server_has(v, "val-per-file");
    s->can.count_options = lab_server_has(v, "count-options");
    s->can.predict_ids = lab_server_has(v, "predict-ids"); /* (round 6b) */
    s->can.explore = lab_server_has(v, "explore"); /* (round 6c) */
    s->can.collections = lab_server_has(v, "collections"); /* (round 6d) */
    return lab_server_check_jobs(v, s, e);
}
