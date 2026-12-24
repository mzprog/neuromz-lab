/* server.c — a NeuroMZ server: the requests that Lab sends, and their answers into the status. */
#include "server.h"

#include "backend.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_PROJECTS 1000 /* the most that a server lists at once */

void lab_server_init(lab_server *v, const lab_config *c) {
    memset(v, 0, sizeof *v);
    nmzp_client_init(&v->client, c->host, c->port, c->token);
    if (c->user[0]) nmzp_client_login(&v->client, c->user, c->password);
    snprintf(v->client.name, sizeof v->client.name, "neuromz-lab");
    snprintf(v->client.version, sizeof v->client.version, "%s", LAB_VERSION);
    v->client.timeout_ms = v->client.connect_timeout_ms = LAB_TIMEOUT_S * 1000;
    snprintf(v->project, sizeof v->project, "%s", c->project);
}

void lab_server_close(lab_server *v) { nmzp_client_close(&v->client); }

/* --------------------------------------------------------------- requests */

void lab_request_begin(lab_request *r, const char *op, const char *project) {
    nmzp_buf_init(&r->b);
    nmzp_mw_init(&r->w, &r->b);
    nmzp_mw_map(&r->w);
    nmzp_mw_kstr(&r->w, "op", op);
    if (project[0]) nmzp_mw_kstr(&r->w, "project", project);
}

/* "host:6769 closed the connection" without the port, which Lab shows only where the user sets it */
static void hide_port(const nmzp_client *c, char *text) {
    char address[sizeof c->host + 16], *at;
    size_t n = (size_t)snprintf(address, sizeof address, "%s:%d", c->host, c->port), host = strlen(c->host);
    for (; (at = strstr(text, address)) != NULL; text = at + host) memmove(at + host, at + n, strlen(at + n) + 1);
}

int lab_request_send(lab_server *v, lab_request *r, nmzp_val **out, nmzp_error *e) {
    int failed, connected = v->client.connected;
    if (!connected) v->client.server[0] = v->client.auth_used[0] = '\0'; /* its greeting and the login say them anew */
    nmzp_mw_end_map(&r->w);
    failed = nmzp_call(&v->client, &r->b, out, e);
    nmzp_buf_free(&r->b);
    if (failed) {
        int greeted = !connected && v->client.server[0];
        v->answered = e->code > 0 || greeted; /* (a server's errors have a code) */
        v->needs_login = e->code <= 0 && greeted && !v->client.auth_used[0];
        hide_port(&v->client, e->message);
    }
    return failed ? -1 : 0;
}

void lab_get_text(const nmzp_val *map, const char *key, char *out, size_t n) {
    const char *s = nmzp_get_str(map, key);
    snprintf(out, n, "%s", s ? s : "");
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
    s->uptime_s = s->storage_used = 0;
    nmzp_get_int(a, "uptime_s", &s->uptime_s);
    nmzp_get_int(user, "usage", &s->storage_used);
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

static int read_projects(lab_server *v, lab_status *s, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    const nmzp_val *items;
    size_t i, n;
    lab_project *p;
    lab_request_begin(&r, "projects.list", "");
    nmzp_mw_kint(&r.w, "limit", MAX_PROJECTS);
    if (lab_request_send(v, &r, &a, e)) return -1;
    items = nmzp_get(a, "items");
    n = items ? items->n : 0;
    p = calloc(n ? n : 1, sizeof *p);
    for (i = 0; p && i < n; i++) {
        lab_get_text(items->items[i], "name", p[i].name, sizeof p[i].name);
        lab_get_text(items->items[i], "owner", p[i].owner, sizeof p[i].owner);
        nmzp_get_bool(items->items[i], "default", &p[i].is_default);
        p[i].usage = -1;
        nmzp_get_int(items->items[i], "usage", &p[i].usage);
    }
    nmzp_val_free(a);
    if (!p) {
        memset(e, 0, sizeof *e);
        e->code = -1;
        snprintf(e->message, sizeof e->message, "out of memory");
        return -1;
    }
    free(s->projects);
    s->projects = p;
    s->project_count = n;
    return 0;
}

/* The user's own quota: the limits in force have only the project's. */
static int read_quota(lab_server *v, lab_status *s, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    s->quota_mb = -1;
    if (!nmzp_client_has(&v->client, "storage")) return 0;
    lab_request_begin(&r, "storage.usage", v->project);
    if (lab_request_send(v, &r, &a, e)) return -1;
    nmzp_get_int(a, "quota_mb", &s->quota_mb);
    nmzp_val_free(a);
    return 0;
}

int lab_server_check(lab_server *v, lab_status *s, nmzp_error *e) {
    if (lab_server_hello(v, s, e) || read_quota(v, s, e) || read_capabilities(v, s, e) ||
        read_projects(v, s, e))
        return -1;
    return lab_server_check_jobs(v, s, e);
}

int lab_server_create_project(lab_server *v, const char *name, nmzp_error *e) {
    lab_request r;
    lab_request_begin(&r, "projects.create", "");
    nmzp_mw_kstr(&r.w, "name", name);
    return lab_request_send(v, &r, NULL, e);
}
