/* server.c — a NeuroMZ server: what Lab asks with each check, and the answers into the status. */
#include "server.h"

#include "backend.h"
#include "layer.h"

#include <SDL3/SDL.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the layer's context on the profile, started without a command: `neuromz --quiet --profile P`, or with the values */
static int start(lab_server *v, const lab_config *c, int unsaved) {
    char host[300], *argv[12];
    int argc = 0, shell = 0;
    memset(v, 0, sizeof *v);
    snprintf(v->project, sizeof v->project, "%s", c->project);
    v->reader = lab_reader_open(NULL);
    if (!v->reader) return -1;
    argv[argc++] = (char *)"neuromz";
    argv[argc++] = (char *)"--quiet";
    if (unsaved) {
        snprintf(host, sizeof host, strchr(c->host, ':') ? "[%s]:%d" : "%s:%d", c->host, c->port);
        argv[argc++] = (char *)"--host";
        argv[argc++] = host;
        if (c->user[0]) {
            argv[argc++] = (char *)"--user";
            argv[argc++] = (char *)c->user;
        } else if (c->token[0]) {
            argv[argc++] = (char *)"--token";
            argv[argc++] = (char *)c->token;
        }
    } else {
        argv[argc++] = (char *)"--profile";
        argv[argc++] = (char *)c->profile;
    }
    if (c->project[0]) {
        argv[argc++] = (char *)"--project";
        argv[argc++] = (char *)c->project;
    }
    argv[argc] = NULL;
    if (c->password[0]) nmzc_set_password(lab_reader_ctx(v->reader), c->password);
    if (nmzc_start(lab_reader_ctx(v->reader), argc, argv, &shell)) { /* (the configuration was read before: it is right) */
        lab_reader_close(v->reader);
        v->reader = NULL;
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
}

int lab_server_is_connected(const lab_server *v) {
    nmzc_link l;
    if (!v->reader) return 0;
    nmzc_link_get(lab_reader_ctx(v->reader), &l);
    return l.connected;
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

/* "server HOST:PORT (profile P): cannot connect to HOST:PORT: why" as Lab says it: without the program's naming of the
 * server before it, nor the port (the user sets those in the settings) */
static void own_words(const lab_server *v, const char *said, char *out, size_t n) {
    nmzc_session s;
    char address[300], *at, *text;
    const char *from = said;
    size_t k, host;
    nmzc_session_get(lab_reader_ctx(v->reader), &s);
    if (!strncmp(said, "server ", 7)) { /* "server ADDRESS[ (profile P)][, user U][, project X]: " */
        const char *past = said + 7 + strcspn(said + 7, " :"), *end;
        if (*past == ':' && past[1] >= '0' && past[1] <= '9') past += 1 + strspn(past + 1, "0123456789"); /* (its port) */
        if (*past == ' ' && past[1] == '(' && strchr(past, ')')) past = strchr(past, ')') + 1;
        if ((end = strstr(past, ": ")) != NULL) from = end + 2;
    }
    snprintf(out, n, "%.*s", (int)(n - 1), from);
    k = (size_t)snprintf(address, sizeof address, "%s:%d", s.host ? s.host : "", s.port);
    host = s.host ? strlen(s.host) : 0;
    for (text = out; host && (at = strstr(text, address)) != NULL; text = at + host)
        memmove(at + host, at + k, strlen(at + k) + 1);
}

/* after a request (sent with a connection that was there, or not): why it failed, if it did */
static int ended(lab_server *v, int was_connected, int rc, nmzp_error *e) {
    nmzc_failure f;
    nmzc_link l;
    if (!rc) return 0;
    nmzc_failure_get(lab_reader_ctx(v->reader), &f);
    nmzc_link_get(lab_reader_ctx(v->reader), &l);
    memset(e, 0, sizeof *e);
    e->code = f.reached ? f.code : -1;
    snprintf(e->name, sizeof e->name, "%.*s", (int)sizeof e->name - 1, f.name);
    snprintf(e->job, sizeof e->job, "%.*s", (int)sizeof e->job - 1, f.job);
    e->retry_after_s = f.retry_after_s;
    if (f.reached) snprintf(e->message, sizeof e->message, "%s", f.server_message); /* (as the server wrote it) */
    else own_words(v, f.message, e->message, sizeof e->message);
    l.greeted = l.greeted && !was_connected; /* (one that was there greeted before, and is gone now) */
    v->answered = f.reached || l.greeted;
    v->needs_login = !f.reached && l.greeted && !l.auth[0];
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
    int rc = v->reader ? nmzc_plan(lab_reader_ctx(v->reader), project, model, batch_in, batch, n, jobs) : -1;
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

void lab_error_text(const nmzp_error *e, char *out, size_t n) {
    snprintf(out, n, "%s", e->message[0] ? e->message : "the server does not say why");
}

int lab_refuse(nmzp_error *e, const char *text) {
    memset(e, 0, sizeof *e);
    e->code = -1;
    snprintf(e->message, sizeof e->message, "%s", text);
    return -1;
}

int lab_no_memory(nmzp_error *e) { return lab_refuse(e, "out of memory"); }

int lab_note_refusal(const lab_server *v, const nmzp_error *e, char *error, size_t n) {
    if (!lab_server_is_connected(v)) return -1;
    lab_error_text(e, error, n);
    return 0;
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

void *lab_copy_of(const void *p, size_t bytes) {
    void *copy = malloc(bytes ? bytes : 1);
    if (copy && bytes) memcpy(copy, p, bytes);
    return copy;
}

int lab_copy_text(char **out, const char *text) {
    *out = text ? lab_copy_of(text, strlen(text) + 1) : NULL;
    return !text || *out;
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
    static const char *const names[] = {"quota_mb",   "max_concurrent_jobs", "max_queued_jobs",
                                        "max_epochs", "gpu_minutes_per_day", "max_keep_alive_minutes"};
    size_t i;
    s->limit_count = 0;
    for (i = 0; i < sizeof names / sizeof names[0]; i++) {
        long long value;
        if (!nmzp_get_int(nmzp_get(settings, names[i]), "value", &value) || value <= 0) continue;
        snprintf(s->limits[s->limit_count].name, sizeof s->limits[0].name, "%s", names[i]);
        s->limits[s->limit_count++].value = value;
    }
}

static void read_device(const nmzp_val *backend, lab_device *d) {
    memset(d, 0, sizeof *d);
    lab_get_text(backend, "name", d->name, sizeof d->name);
    lab_get_text(backend, "device", d->description, sizeof d->description);
    lab_get_text(backend, "reason", d->reason, sizeof d->reason);
    lab_get_text(backend, "compute_capability", d->compute_capability, sizeof d->compute_capability);
    nmzp_get_bool(backend, "available", &d->ready);
    if (nmzp_get_num(backend, "memory_total_mb", &d->total_mb) && !nmzp_get_num(backend, "memory_free_mb", &d->free_mb))
        d->free_mb = -1; /* the server gave the GPU back: asking would start it again */
}

static int read_capabilities(lab_server *v, lab_status *s, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    const nmzp_val *backends;
    size_t i;
    lab_request_begin(&r, "server.capabilities", "");
    if (lab_request_send(v, &r, &a, e)) return -1;
    backends = nmzp_get(a, "backends");
    s->device_count = 0;
    for (i = 0; backends && i < backends->n && i < LAB_MAX_DEVICES; i++)
        read_device(backends->items[i], &s->devices[s->device_count++]);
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
    return lab_server_check_jobs(v, s, e);
}
