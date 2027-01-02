/* site.c — the server itself, for the Server page: what `show server --full` and `show device --full` say of it, its
 * users (`user list`, or to one who is no admin their own account), the tokens (`token list`), and what one user stores
 * and may (`show storage --detail`, `settings show --user`), with the server's own settings. */
#include "server.h"

#include "../format.h"
#include "devices.h"

#include <neuromz.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAGE 1000

/* --------------------------------------------------------------- memory */

static void free_facts(lab_site_fact *all, size_t count) {
    size_t i;
    for (i = 0; all && i < count; i++) {
        free(all[i].name);
        free(all[i].value);
    }
    free(all);
}

static void free_users(lab_user *all, size_t count) {
    size_t i;
    for (i = 0; all && i < count; i++) free(all[i].projects);
    free(all);
}

void lab_site_free(lab_site *x) {
    if (!x) return;
    free(x->error);
    free(x->settings);
    free(x->system);
    free_facts(x->facts, x->fact_count);
    free_users(x->users, x->user_count);
    free(x->tokens);
    free(x->kept);
    free(x);
}

/* into arrays all 0: 0 = no memory (what is copied so far is in them) */
static int copy_facts(lab_site_fact *to, const lab_site_fact *from, size_t count) {
    size_t i;
    for (i = 0; i < count; i++) {
        to[i].card = from[i].card;
        if (!lab_copy_text(&to[i].name, from[i].name) || !lab_copy_text(&to[i].value, from[i].value)) return 0;
    }
    return 1;
}

static int copy_users(lab_user *to, const lab_user *from, size_t count) {
    size_t i;
    for (i = 0; i < count; i++) {
        to[i] = from[i];
        to[i].projects = NULL;
        if (!lab_copy_text(&to[i].projects, from[i].projects)) return 0;
    }
    return 1;
}

lab_site *lab_site_copy(const lab_site *x) {
    lab_site *c = lab_copy_of(x, sizeof *x);
    int texts;
    if (!c) return NULL;
    c->error = NULL;
    c->facts = calloc(x->fact_count + 1, sizeof *c->facts);
    c->users = calloc(x->user_count + 1, sizeof *c->users);
    c->tokens = lab_copy_of(x->tokens, x->token_count * sizeof *x->tokens);
    c->kept = lab_copy_of(x->kept, x->kept_count * sizeof *x->kept);
    c->settings = lab_copy_of(x->settings, x->setting_count * sizeof *x->settings);
    c->system = lab_copy_of(x->system, x->system_count * sizeof *x->system);
    if (!c->facts) c->fact_count = 0;
    if (!c->users) c->user_count = 0;
    texts = c->facts && copy_facts(c->facts, x->facts, x->fact_count);
    texts = c->users && copy_users(c->users, x->users, x->user_count) && texts;
    if (texts && c->tokens && c->kept && c->settings && c->system && lab_copy_text(&c->error, x->error)) return c;
    lab_site_free(c);
    return NULL;
}

/* ------------------------------------------------- what the server is */

/* one more line on a card, if it says something; without memory there is none */
static void add_fact(lab_site *x, const char *card, const char *name, const char *value) {
    lab_site_fact *more = value[0] ? realloc(x->facts, (x->fact_count + 1) * sizeof *more) : NULL, f = {card, NULL, NULL};
    if (!more) return;
    x->facts = more;
    if (!lab_copy_text(&f.name, name) || !lab_copy_text(&f.value, value)) {
        free(f.name);
        free(f.value);
        return;
    }
    more[x->fact_count++] = f;
}

/* the same, of printf's format */
#if defined(__GNUC__)
__attribute__((format(printf, 4, 5)))
#endif
static void say_fact(lab_site *x, const char *card, const char *name, const char *format, ...) {
    char *text = NULL;
    va_list args;
    int failed;
    va_start(args, format);
    failed = lab_vsay(&text, format, args);
    va_end(args);
    if (!failed) add_fact(x, card, name, text);
    free(text);
}

#define PROGRAM "This program"
#define COMPUTER "This computer"
#define SERVER "The server"
#define ACCOUNT "Your login"
#define LOGINS "Logins"
#define ABILITIES "What the server can do"
#define DEVICES "Devices"
#define MEMORY "Memory"
#define LIMITS "The server's limits"

/* "2.2.0 (build ...)" */
static void add_version(lab_site *x, const char *name, const char *version, const char *build) {
    say_fact(x, SERVER, name, "%s%s%s%s", version ? version : "", build ? " (build " : "", build ? build : "",
             build ? ")" : "");
}

/* `version --full` */
static void read_program(lab_site *x) {
    add_fact(x, PROGRAM, "NeuroMZ Lab", LAB_VERSION);
    say_fact(x, PROGRAM, "Library", "%s (build %s)", NMZ_VERSION_STRING, nmz_build_id());
    say_fact(x, PROGRAM, "Protocol", "%s (build %s), speaks %s", NMZP_VERSION, nmzp_build_id(), NMZP_PROTOCOL);
}

static void add_device_fact(void *user, const char *name, const char *value) { add_fact(user, COMPUTER, name, value); }

lab_site *lab_site_here(const lab_config *c, const lab_status *s) {
    lab_site *x = calloc(1, sizeof *x);
    size_t i;
    if (!x) return NULL;
    read_program(x);
    add_fact(x, COMPUTER, "Default device", s->default_device);
    for (i = 0; i < s->device_count; i++) {
        const lab_device *d = &s->devices[i];
        if (!d->ready) say_fact(x, COMPUTER, d->name, "not usable: %s", d->reason);
        else if (d->total_mb > 0)
            say_fact(x, COMPUTER, d->name, "%s, compute capability %s, %.0f MiB, %.0f MiB free", d->description,
                     d->compute_capability, d->total_mb, d->free_mb);
        else add_fact(x, COMPUTER, d->name, d->description);
    }
    lab_devices_describe(c, add_device_fact, x);
    return x;
}

/* (round 5e: weights-only-versions) which saved versions keep the optimizer's state, and what the server deleted but
 * could not remove yet (another program holds those files open: it tries again at every sweep) */
static void read_kept(lab_site *x, const nmzp_val *storage) {
    const char *state = nmzp_get_str(storage, "version_optimizer_state");
    long long left = lab_get_int(storage, "left_bytes", 0);
    char bytes[32];
    if (state && !strcmp(state, "newest"))
        add_fact(x, SERVER, "Saved versions", "the newest keeps the optimizer's state, the older ones their weights only");
    else if (state && !strcmp(state, "every")) add_fact(x, SERVER, "Saved versions", "each keeps the optimizer's state");
    else if (state) add_fact(x, SERVER, "Saved versions", state);
    if (left <= 0) return;
    lab_format_bytes(left, bytes, sizeof bytes);
    say_fact(x, SERVER, "Not removed yet", "%s that the server deleted: another program holds the files open, and it tries "
                                           "again at every sweep", bytes);
}

static void read_info(lab_site *x, const nmzp_val *a) {
    const nmzp_val *user = nmzp_get(a, "user");
    const char *name = nmzp_get_str(a, "name"), *role = nmzp_get_str(user, "role"), *token, *auth;
    add_version(x, name ? name : "Version", nmzp_get_str(a, "version"), nmzp_get_str(a, "build"));
    add_version(x, "Library", nmzp_get_str(a, "library"), nmzp_get_str(a, "library_build"));
    add_version(x, "Protocol", nmzp_get_str(a, "protocol"), nmzp_get_str(a, "protocol_build"));
    token = nmzp_get_str(user, "token");
    add_fact(x, ACCOUNT, "User", lab_or_none(nmzp_get_str(user, "name")));
    auth = lab_or_none(nmzp_get_str(user, "auth"));
    add_fact(x, ACCOUNT, "Signed in with", !strcmp(auth, "hmac-sha256") ? "token" : auth);
    add_fact(x, ACCOUNT, "Token", token ? token : "");
    add_fact(x, ACCOUNT, "Default project", lab_or_none(nmzp_get_str(user, "project")));
    if (role && *role)
        say_fact(x, ACCOUNT, "Role", "%s in %s", role,
                 nmzp_get_str(user, "role_project") ? nmzp_get_str(user, "role_project") : "?");
    read_kept(x, nmzp_get(a, "storage"));
}

/* what the server holds on the GPU, as `show device --full` says it */
static void read_holding(lab_site *x, const char *device, const nmzp_val *h) {
    char *name = NULL, text[300], a[32], b[32] = "", c[32] = ""; /* (the text is Lab's words, and numbers) */
    double s;
    long long used = lab_get_int(h, "in_use", 0), chats = lab_get_int(h, "sessions", 0);
    const char *why = nmzp_get_str(h, "release_reason");
    int is_released = 0;
    if (!h || h->type != NMZP_MAP) return;
    nmzp_get_bool(h, "released", &is_released);
    if (lab_say(&name, "%s holds", device)) return;
    if (is_released) {
        if (nmzp_get_num(h, "released_s", &s) && s >= 0) lab_format_duration(s, b, sizeof b);
        snprintf(text, sizeof text, "nothing: released%s%s%s%s; the next GPU job starts it again",
                 why && strcmp(why, "request") ? " after it was idle" : "", b[0] ? ", " : "", b, b[0] ? " ago" : "");
    } else if (used || chats) {
        snprintf(text, sizeof text, "in use by %lld job%s or request%s and %lld chat%s", used, used == 1 ? "" : "s",
                 used == 1 ? "" : "s", chats, chats == 1 ? "" : "s");
    } else if (nmzp_get_num(h, "idle_s", &s)) {
        lab_format_duration(s, a, sizeof a);
        if (nmzp_get_num(h, "release_in_s", &s)) lab_format_duration(s, b, sizeof b);
        if (nmzp_get_num(h, "keep_alive_s", &s)) lab_format_duration(s, c, sizeof c);
        snprintf(text, sizeof text, "idle %s, %s%s%s%s", a, b[0] ? "released in " : "never released", b,
                 c[0] ? ", kept alive so long: " : "", c);
    } else {
        snprintf(text, sizeof text, "nothing yet: no GPU job since the start");
    }
    add_fact(x, DEVICES, name, text);
    free(name);
}

static void read_gpu(lab_site *x, const char *device, const nmzp_val *d) {
    char *name = NULL, left[48] = "free not asked: released";
    double total = 0, free_mb, used = 0, most = 0, states = 0;
    long long threads;
    const char *what = nmzp_get_str(d, "device"), *is = nmzp_get_str(d, "compute_capability"),
               *driver = nmzp_get_str(d, "gpu_driver"), *cudnn = nmzp_get_str(d, "cudnn"),
               *why = nmzp_get_str(d, "cudnn_reason");
    nmzp_get_num(d, "memory_total_mb", &total);
    nmzp_get_num(d, "memory_used_mb", &used);
    nmzp_get_num(d, "memory_limit_mb", &most);
    if (nmzp_get_num(d, "memory_free_mb", &free_mb)) snprintf(left, sizeof left, "%.0f free", free_mb);
    say_fact(x, DEVICES, device, "%s, compute capability %s, %.0f MiB (%s; jobs hold %.1f MiB, may hold %.0f)",
             what ? what : "?", is ? is : "?", total, left, used, most);
    if (nmzp_get_int(d, "thread_states", &threads) && !lab_say(&name, "%s states", device)) {
        nmzp_get_num(d, "thread_states_mb", &states);
        say_fact(x, DEVICES, name, "%lld, one for each thread (%lld held now), %.1f MiB", threads,
                 lab_get_int(d, "thread_states_busy", 0), states);
    }
    if (!driver || lab_say(&name, "%s driver", device)) {
        free(name);
        return;
    }
    if (cudnn)
        say_fact(x, DEVICES, name, "%s by default (cuDNN %s, %lld convolution calls so far)", driver, cudnn,
                 lab_get_int(d, "cudnn_convs", 0));
    else say_fact(x, DEVICES, name, "%s by default (cuDNN not available: %s)", driver, why ? why : "?");
    free(name);
}

static void read_devices(lab_site *x, const nmzp_val *a) {
    const nmzp_val *all = nmzp_get(a, "backends");
    size_t i;
    add_fact(x, DEVICES, "Default", lab_or_none(nmzp_get_str(a, "default_device")));
    for (i = 0; all && i < all->n; i++) {
        const nmzp_val *d = all->items[i];
        const char *name = nmzp_get_str(d, "name"), *kernels = nmzp_get_str(d, "cpu_kernels"),
                   *isa = nmzp_get_str(d, "cpu_isa"), *what = nmzp_get_str(d, "device"),
                   *why = nmzp_get_str(d, "reason");
        int is_ready = 0;
        double total;
        if (!name) continue;
        nmzp_get_bool(d, "available", &is_ready);
        if (is_ready && nmzp_get_num(d, "memory_total_mb", &total)) read_gpu(x, name, d);
        else if (!is_ready) say_fact(x, DEVICES, name, "not usable: %s", why ? why : "?");
        else say_fact(x, DEVICES, name, "%s%s%s%s%s%s", what ? what : "?", kernels ? ", CPU kernels " : "",
                      kernels ? kernels : "", kernels ? " (" : "", kernels ? isa ? isa : "?" : "", kernels ? ")" : "");
        read_holding(x, name, nmzp_get(d, "holding"));
    }
}

/* the datasets that its jobs hold, and the models that it keeps loaded */
static void read_memory(lab_site *x, const nmzp_val *a) {
    const nmzp_val *held = nmzp_get(a, "datasets"), *cache = nmzp_get(a, "model_cache");
    char text[400], idle[80] = "never freed";
    double mb = 0, peak = 0, left = 0;
    long long n, most, minutes, hits, misses;
    if (held && held->type == NMZP_MAP) {
        nmzp_get_num(held, "mb", &mb);
        nmzp_get_num(held, "peak_mb", &peak);
        nmzp_get_num(held, "available_mb", &left);
        n = lab_get_int(held, "held", 0);
        snprintf(text, sizeof text, "%.1f MiB in %lld job%s or request%s (at most %.1f MiB so far)", mb, n,
                 n == 1 ? "" : "s", n == 1 ? "" : "s", peak);
        add_fact(x, MEMORY, "Datasets", text);
        snprintf(text, sizeof text, "%.1f MiB", left);
        add_fact(x, MEMORY, "Available for more", text);
    }
    if (!cache || cache->type != NMZP_MAP) return;
    mb = 0;
    nmzp_get_num(cache, "mb", &mb);
    n = lab_get_int(cache, "models", 0);
    most = lab_get_int(cache, "limit_mb", 0);
    minutes = lab_get_int(cache, "idle_minutes", 0);
    hits = lab_get_int(cache, "hits", 0);
    misses = lab_get_int(cache, "misses", 0);
    if (minutes > 0) snprintf(idle, sizeof idle, "freed after %lld unused minutes", minutes);
    if (most <= 0) snprintf(text, sizeof text, "off: every request reads its model's file");
    else
        snprintf(text, sizeof text, "%lld model%s (%lld in use), %.1f MiB of %lld MiB, %s; %lld hit%s, %lld miss%s", n,
                 n == 1 ? "" : "s", lab_get_int(cache, "in_use", 0), mb, most, idle, hits, hits == 1 ? "" : "s", misses,
                 misses == 1 ? "" : "es");
    add_fact(x, MEMORY, "Loaded models", text);
}

/* the texts of a list, with this between them, all of them */
static void join(const nmzp_val *list, const char *between, lab_text *out) {
    size_t i;
    for (i = 0; list && i < list->n; i++)
        lab_text_say(out, "%s%s", i ? between : "", nmzp_str(list->items[i]) ? nmzp_str(list->items[i]) : "?");
}

static void read_logins(lab_site *x, const nmzp_val *a) {
    const nmzp_val *login = nmzp_get(a, "authentication"), *limits = nmzp_get(a, "limits");
    char text[500];
    size_t i;
    if (login) {
        lab_text methods = {0};
        join(nmzp_get(login, "methods"), ", ", &methods);
        say_fact(x, LOGINS, "With", "%s (%s)", lab_or_none(nmzp_get_str(login, "mode")), lab_text_of(&methods));
        lab_text_free(&methods);
        snprintf(text, sizeof text, "%lld failures lock a name for %lld s", lab_get_int(login, "max_failures", 0),
                 lab_get_int(login, "lockout_s", 0));
        add_fact(x, LOGINS, "Failed ones", text);
        snprintf(text, sizeof text, "%lld PBKDF2 iterations", lab_get_int(login, "password_iterations", 0));
        add_fact(x, LOGINS, "Passwords", text);
    }
    for (i = 0; limits && i < limits->n; i++) {
        long long value;
        if (!nmzp_int(limits->items[i], &value)) continue;
        snprintf(text, sizeof text, "%lld", value);
        add_fact(x, LIMITS, limits->items[i]->key, text);
    }
}

static int read_facts(lab_server *v, lab_site *x, nmzp_error *e) {
    lab_text abilities = {0};
    lab_request r;
    nmzp_val *a;
    lab_request_begin(&r, "server.info", v->project);
    if (lab_request_send(v, &r, &a, e)) return -1;
    read_info(x, a);
    nmzp_val_free(a);
    lab_request_begin(&r, "server.capabilities", "");
    if (lab_request_send(v, &r, &a, e)) return -1;
    read_logins(x, a);
    read_devices(x, a);
    read_memory(x, a);
    read_program(x);
    join(nmzp_get(a, "capabilities"), ", ", &abilities);
    add_fact(x, ABILITIES, "", lab_text_of(&abilities));
    lab_text_free(&abilities);
    nmzp_val_free(a);
    return 0;
}

/* ------------------------------------------------------- users and tokens */

/* 0 = ok; -1 = no memory */
static int read_user(const nmzp_val *item, lab_user *u) {
    const nmzp_val *all = nmzp_get(item, "projects");
    lab_text projects = {0};
    size_t i;
    memset(u, 0, sizeof *u);
    lab_get_text(item, "name", u->name, sizeof u->name);
    lab_get_text(item, "default_project", u->project, sizeof u->project);
    nmzp_get_bool(item, "admin", &u->is_admin);
    nmzp_get_bool(item, "password", &u->has_password);
    u->created = lab_get_int(item, "created", 0);
    u->tokens = lab_get_int(item, "tokens", 0);
    for (i = 0; all && i < all->n; i++)
        lab_text_say(&projects, "%s%s (%s)", i ? ", " : "", lab_or_none(nmzp_get_str(all->items[i], "name")),
                     lab_or_none(nmzp_get_str(all->items[i], "role")));
    if (!projects.is_broken && lab_copy_text(&u->projects, lab_text_of(&projects))) {
        lab_text_free(&projects);
        return 0;
    }
    lab_text_free(&projects);
    return -1;
}

/* room for `more` others at the end of an array */
static int make_room(void **all, size_t count, size_t more, size_t size, nmzp_error *e) {
    void *p = realloc(*all, (count + more + 1) * size);
    if (!p) return lab_no_memory(e);
    *all = p;
    return 0;
}

static int read_users(lab_server *v, lab_site *x, int is_admin, nmzp_error *e) {
    char *cursor = NULL;
    do {
        lab_request r;
        nmzp_val *a;
        const nmzp_val *items;
        size_t i, n;
        int failed;
        lab_request_begin(&r, is_admin ? "users.list" : "users.describe", "");
        if (is_admin) nmzp_mw_kint(&r.w, "limit", PAGE);
        if (cursor) nmzp_mw_kstr(&r.w, "cursor", cursor);
        if (lab_request_send(v, &r, &a, e)) {
            free(cursor);
            return -1;
        }
        items = nmzp_get(a, "items");
        n = !is_admin ? 1 : items ? items->n : 0;
        failed = make_room((void **)&x->users, x->user_count, n, sizeof *x->users, e);
        for (i = 0; !failed && i < n; i++)
            if (read_user(is_admin ? items->items[i] : a, &x->users[x->user_count++])) failed = lab_no_memory(e);
        if (!failed && is_admin && lab_take_text(a, "next", &cursor)) failed = lab_no_memory(e);
        nmzp_val_free(a);
        if (failed) {
            free(cursor);
            return -1;
        }
    } while (cursor && *cursor);
    free(cursor);
    return 0;
}

static int read_tokens(lab_server *v, lab_site *x, int is_admin, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    const nmzp_val *items;
    size_t i, n;
    int failed;
    lab_request_begin(&r, "tokens.list", "");
    if (is_admin) nmzp_mw_kbool(&r.w, "all", 1);
    if (lab_request_send(v, &r, &a, e)) return -1;
    items = nmzp_get(a, "items");
    n = items ? items->n : 0;
    failed = make_room((void **)&x->tokens, 0, n, sizeof *x->tokens, e);
    for (i = 0; !failed && i < n; i++) {
        lab_token *t = &x->tokens[x->token_count++];
        const nmzp_val *item = items->items[i];
        memset(t, 0, sizeof *t);
        lab_get_text(item, "user", t->user, sizeof t->user);
        lab_get_text(item, "name", t->name, sizeof t->name);
        lab_get_text(item, "scope", t->scope, sizeof t->scope);
        lab_get_text(item, "key_id", t->key, sizeof t->key);
        snprintf(t->id, sizeof t->id, "%s/%s", t->user, t->name);
        t->created = lab_get_int(item, "created", 0);
        t->expires = lab_get_int(item, "expires", 0);
        t->used = lab_get_int(item, "last_used", 0);
    }
    nmzp_val_free(a);
    return failed;
}

/* ------------------------------------------------- what a user stores and may */

static int by_size(const void *a, const void *b) {
    long long x = ((const lab_kept *)a)->size, y = ((const lab_kept *)b)->size;
    return x < y ? 1 : x > y ? -1 : 0;
}

static int read_storage(lab_server *v, lab_site *x, const char *user, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    const nmzp_val *items;
    lab_storage *s = &x->storage;
    size_t i, n;
    int failed;
    if (!lab_server_has(v, "storage")) return 0;
    lab_request_begin(&r, "storage.usage", "");
    if (user[0]) nmzp_mw_kstr(&r.w, "user", user);
    nmzp_mw_kbool(&r.w, "detail", 1);
    if (lab_request_send(v, &r, &a, e)) return -1;
    s->is_known = 1;
    s->used = lab_get_int(a, "used", 0);
    s->quota_mb = lab_get_int(a, "quota_mb", 0);
    s->disk_free = lab_get_int(a, "disk_free", -1);
    s->models = lab_get_int(a, "models", 0);
    s->client_models = lab_get_int(a, "client_models", 0);
    s->datasets = lab_get_int(a, "datasets", 0);
    s->jobs = lab_get_int(a, "jobs", 0);
    s->uploads = lab_get_int(a, "uploads", 0);
    s->imports = lab_get_int(a, "imports", 0);
    s->has_collections = nmzp_get(a, "collections") != NULL; /* (round 6d) */
    s->collections = lab_get_int(a, "collections", 0);
    items = nmzp_get(a, "items");
    n = items ? items->n : 0;
    failed = make_room((void **)&x->kept, 0, n, sizeof *x->kept, e);
    for (i = 0; !failed && i < n; i++) {
        lab_kept *k = &x->kept[x->kept_count++];
        memset(k, 0, sizeof *k);
        lab_get_text(items->items[i], "kind", k->kind, sizeof k->kind);
        lab_get_text(items->items[i], "project", k->project, sizeof k->project);
        lab_get_text(items->items[i], "name", k->name, sizeof k->name);
        snprintf(k->id, sizeof k->id, "%s %s/%s", k->kind, k->project, k->name);
        k->size = lab_get_int(items->items[i], "size", 0);
    }
    if (!failed) qsort(x->kept, x->kept_count, sizeof *x->kept, by_size);
    nmzp_val_free(a);
    return failed;
}

/* `settings show --user U`, or (user NULL) `--system` */
static int read_level(lab_server *v, const char *user, lab_setting **out, size_t *count, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    lab_request_begin(&r, "settings.show", "");
    if (user) nmzp_mw_kstr(&r.w, "user", user);
    else nmzp_mw_kbool(&r.w, "system", 1);
    if (lab_request_send(v, &r, &a, e)) return -1;
    if (lab_read_settings(nmzp_get(a, "settings"), out, count)) {
        nmzp_val_free(a);
        return lab_no_memory(e);
    }
    nmzp_val_free(a);
    return 0;
}

int lab_server_site(lab_server *v, const lab_status *s, const char *user, lab_site **out, nmzp_error *e) {
    lab_site *x = calloc(1, sizeof *x);
    int failed;
    *out = NULL;
    if (!x) return lab_no_memory(e);
    snprintf(x->user, sizeof x->user, "%s", user[0] ? user : s->user);
    x->can_release = lab_server_has(v, "gpu-release");
    failed = read_facts(v, x, e) ||
             (s->has_users && (read_users(v, x, s->is_admin, e) || read_tokens(v, x, s->is_admin, e))) ||
             read_level(v, NULL, &x->system, &x->system_count, e) || read_storage(v, x, user, e) ||
             (s->has_users && read_level(v, x->user, &x->settings, &x->setting_count, e));
    if (failed) failed = lab_note_refusal(v, e, &x->error);
    if (failed) lab_site_free(x);
    else *out = x;
    return failed;
}
