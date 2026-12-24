/* server.c — a NeuroMZ server: the requests that Lab sends, and their answers into the status. */
#include "server.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TIMEOUT_MS 10000 /* to connect, and for each answer */
#define MAX_PROJECTS 1000 /* the most that a server lists at once */

int lab_server_init(lab_server *v, const lab_config *c, const volatile sig_atomic_t *stop, char *err, size_t errn) {
    memset(v, 0, sizeof *v);
    nmzp_client_init(&v->client, c->host, c->port, c->token);
    if (c->user[0]) {
        char password[sizeof v->client.password];
        if (lab_config_password(c, password, sizeof password, err, errn)) return -1;
        nmzp_client_login(&v->client, c->user, password);
    }
    snprintf(v->client.name, sizeof v->client.name, "neuromz-lab");
    snprintf(v->client.version, sizeof v->client.version, "%s", LAB_VERSION);
    v->client.timeout_ms = v->client.connect_timeout_ms = TIMEOUT_MS;
    v->client.interrupt = stop;
    snprintf(v->project, sizeof v->project, "%s", c->project);
    return 0;
}

void lab_server_close(lab_server *v) { nmzp_client_close(&v->client); }

/* --------------------------------------------------------------- requests */

/* Send a request, with the project when it is not "" and the limit when it is not 0. 0 = *out is the answer, to
 * free; else *e says why there is none. */
static int ask(lab_server *v, const char *op, const char *project, long long limit, nmzp_val **out, nmzp_error *e) {
    nmzp_buf b;
    nmzp_mw w;
    int r;
    nmzp_buf_init(&b);
    nmzp_mw_init(&w, &b);
    nmzp_mw_map(&w);
    nmzp_mw_kstr(&w, "op", op);
    if (project[0]) nmzp_mw_kstr(&w, "project", project);
    if (limit) nmzp_mw_kint(&w, "limit", limit);
    nmzp_mw_end_map(&w);
    r = nmzp_call(&v->client, &b, out, e);
    nmzp_buf_free(&b);
    return r;
}

/* the string at key, or "" */
static void get_text(const nmzp_val *map, const char *key, char *out, size_t n) {
    const char *s = nmzp_get_str(map, key);
    snprintf(out, n, "%s", s ? s : "");
}

static int read_info(lab_server *v, lab_status *s, nmzp_error *e) {
    nmzp_val *a;
    const nmzp_val *user;
    if (ask(v, "server.info", v->project, 0, &a, e)) return -1;
    user = nmzp_get(a, "user");
    get_text(a, "name", s->server, sizeof s->server);
    get_text(a, "version", s->version, sizeof s->version);
    get_text(user, "name", s->user, sizeof s->user);
    get_text(user, "role", s->role, sizeof s->role);
    get_text(user, "role_project", s->role_project, sizeof s->role_project);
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
    get_text(backend, "name", d->name, sizeof d->name);
    get_text(backend, "device", d->description, sizeof d->description);
    get_text(backend, "reason", d->reason, sizeof d->reason);
    get_text(backend, "compute_capability", d->compute_capability, sizeof d->compute_capability);
    nmzp_get_bool(backend, "available", &d->ready);
    if (nmzp_get_num(backend, "memory_total_mb", &d->total_mb) && !nmzp_get_num(backend, "memory_free_mb", &d->free_mb))
        d->free_mb = -1; /* the server gave the GPU back: asking would start it again */
}

static int read_capabilities(lab_server *v, lab_status *s, nmzp_error *e) {
    nmzp_val *a;
    const nmzp_val *backends;
    size_t i;
    if (ask(v, "server.capabilities", "", 0, &a, e)) return -1;
    backends = nmzp_get(a, "backends");
    s->device_count = 0;
    for (i = 0; backends && i < backends->n && i < LAB_MAX_DEVICES; i++)
        read_device(backends->items[i], &s->devices[s->device_count++]);
    get_text(a, "default_device", s->default_device, sizeof s->default_device);
    read_limits(nmzp_get(nmzp_get(a, "settings"), "values"), s);
    nmzp_val_free(a);
    return 0;
}

static int read_projects(lab_server *v, lab_status *s, nmzp_error *e) {
    nmzp_val *a;
    const nmzp_val *items;
    size_t i, n;
    lab_project *p;
    if (ask(v, "projects.list", "", MAX_PROJECTS, &a, e)) return -1;
    items = nmzp_get(a, "items");
    n = items ? items->n : 0;
    p = calloc(n ? n : 1, sizeof *p);
    for (i = 0; p && i < n; i++) {
        get_text(items->items[i], "name", p[i].name, sizeof p[i].name);
        get_text(items->items[i], "owner", p[i].owner, sizeof p[i].owner);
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

int lab_server_check(lab_server *v, lab_status *s, nmzp_error *e) {
    if (ask(v, "health", "", 0, NULL, e)) { /* (it connects again when the connection is gone) */
        v->known = 0;
        return -1;
    }
    if (v->known && !strcmp(v->session, v->client.session)) return 0;
    snprintf(v->session, sizeof v->session, "%s", v->client.session);
    v->known = !read_info(v, s, e) && !read_capabilities(v, s, e) && !read_projects(v, s, e);
    return v->known ? 0 : -1;
}
