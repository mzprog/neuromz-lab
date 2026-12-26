/* changes.c — what is changed on a server, as the neuromz program's commands do it (change.h): the same requests, with
 * the same arguments. The server decides whether the user may, and what it refuses. */
#include "server.h"

#include <SDL3/SDL_iostream.h>
#include <neuromz.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* a text that is a whole number, all of it */
static int is_whole(const char *text, long long *out) {
    char *end;
    *out = strtoll(text, &end, 10);
    return *text && !*end;
}

/* `settings set`: inherit, unlimited, a number, or a rule for a retention */
static void put_limit(nmzp_mw *w, const char *value) {
    long long number;
    if (!strcmp(value, "inherit")) nmzp_mw_knil(w, "value");
    else if (!strcmp(value, "unlimited")) nmzp_mw_kint(w, "value", 0);
    else if (is_whole(value, &number)) nmzp_mw_kint(w, "value", number);
    else nmzp_mw_kstr(w, "value", value);
}

/* \n and \\ as the characters they stand for */
static void unescape(const char *text, char *out, size_t n) {
    size_t used = 0;
    for (; *text && used + 1 < n; text++) {
        if (text[0] == '\\' && (text[1] == 'n' || text[1] == '\\')) out[used++] = *++text == 'n' ? '\n' : '\\';
        else out[used++] = *text;
    }
    out[used] = '\0';
}

/* `set`: one of the settings that are stored with a model. -1 = *e says what is wrong with the value. */
static int put_setting(lab_server *v, nmzp_mw *w, const char *name, const char *value, nmzp_error *e) {
    static const struct {
        const char *name, *key, *capability;
    } texts[] = {{"end", "end", "generate-settings"},
                 {"chat-user", "chat_user", "chat"},
                 {"chat-agent", "chat_agent", "chat"}};
    int none = !strcmp(value, "none");
    long long length = 0;
    double temperature = 0;
    char *end = NULL, text[1000];
    size_t i;
    for (i = 0; i < sizeof texts / sizeof texts[0]; i++) {
        if (strcmp(name, texts[i].name)) continue;
        if (lab_server_can(v, texts[i].capability, e)) return -1;
        unescape(value, text, sizeof text);
        nmzp_mw_kstr(w, texts[i].key, text);
        return 0;
    }
    if (!strcmp(name, "normalize")) {
        nmzp_mw_kstr(w, "normalize", value);
        return 0;
    }
    if (!strcmp(name, "length")) {
        if (!none && (!is_whole(value, &length) || length < 1 || length > 100000000))
            return lab_refuse(e, "The length is a number of characters or tokens, 1 or more, or none");
        nmzp_mw_kint(w, "length", length);
        return lab_server_can(v, "generate-settings", e);
    }
    if (!strcmp(name, "temperature")) {
        if (!none) temperature = strtod(value, &end);
        if (!none && (!*value || *end || !(temperature > 0) || temperature > 1000))
            return lab_refuse(e, "The temperature is a number above 0, or none");
        nmzp_mw_kfloat(w, "temperature", temperature);
        return lab_server_can(v, "generate-settings", e);
    }
    nmzp_mw_key(w, "settings");
    nmzp_mw_map(w);
    nmzp_mw_kstr(w, name, value);
    nmzp_mw_end_map(w);
    return lab_server_can(v, "training-settings", e);
}

/* how a kind is asked for: these have a name each */
static const struct {
    const char *op;
    const char *other, *value, *flag; /* the arguments that those fields are; NULL: it has none, or not so simply */
    const char *capability;           /* what the server must be able to do; NULL: all can */
    int in_project;                   /* its name is one in a project */
} asks[LAB_CHANGE_COUNT] = {
    [LAB_CHANGE_CREATE] = {"projects.create", NULL, "owner", NULL, NULL, 0},
    [LAB_CHANGE_USE] = {"projects.describe", NULL, NULL, NULL, NULL, 0},
    [LAB_CHANGE_DELETE] = {"projects.delete", NULL, NULL, "force", NULL, 0},
    [LAB_CHANGE_GRANT] = {"projects.grant", "user", "role", NULL, NULL, 0},
    [LAB_CHANGE_REVOKE] = {"projects.revoke", "user", NULL, NULL, NULL, 0},
    [LAB_CHANGE_LIMIT] = {"settings.set", "key", NULL, NULL, NULL, 0},
    [LAB_CHANGE_LOAD] = {"models.describe", NULL, NULL, NULL, NULL, 1},
    [LAB_CHANGE_COPY] = {"models.copy", "new_name", NULL, "overwrite", "model-copy", 1},
    [LAB_CHANGE_RENAME] = {"models.rename", "new_name", NULL, NULL, "model-rename", 1},
    [LAB_CHANGE_GROW] = {"models.grow", "new_name", NULL, NULL, "model-grow", 1},
    [LAB_CHANGE_REINIT] = {"models.reinit", NULL, NULL, NULL, "model-ops", 1},
    [LAB_CHANGE_SET] = {"models.set", NULL, NULL, NULL, "model-ops", 1},
    [LAB_CHANGE_DELETE_MODEL] = {"models.delete", NULL, NULL, NULL, NULL, 1},
    [LAB_CHANGE_DELETE_LATEST] = {"models.delete", NULL, NULL, "latest", "model-delete", 1},
    [LAB_CHANGE_DELETE_DATASET] = {"datasets.delete", NULL, NULL, NULL, NULL, 1},
    [LAB_CHANGE_DERIVE] = {"datasets.derive", NULL, NULL, NULL, "datasets-derive", 1},
    [LAB_CHANGE_CANCEL] = {"jobs.cancel", NULL, NULL, NULL, NULL, 0},
    [LAB_CHANGE_RETRY] = {"jobs.retry", NULL, NULL, NULL, NULL, 0},
    [LAB_CHANGE_DELETE_JOB] = {"jobs.delete", NULL, NULL, NULL, "jobs-delete", 0},
    [LAB_CHANGE_PAUSE] = {"jobs.pause", NULL, NULL, NULL, "job-queue", 0},
    [LAB_CHANGE_RESUME] = {"jobs.resume", NULL, NULL, NULL, "job-queue", 0},
    [LAB_CHANGE_MOVE] = {"jobs.move", "before", NULL, NULL, "job-queue", 0},
    [LAB_CHANGE_PRUNE] = {"jobs.prune", "model", "state", "dry_run", "jobs-prune", 0},
    [LAB_CHANGE_CREATE_BATCH] = {"batches.create", NULL, NULL, NULL, "batches", 1},
    [LAB_CHANGE_CANCEL_BATCH] = {"batches.cancel", NULL, NULL, NULL, "batches", 0},
    [LAB_CHANGE_DELETE_BATCH] = {"batches.delete", NULL, NULL, NULL, "jobs-delete", 0},
    [LAB_CHANGE_CREATE_USER] = {"users.create", NULL, NULL, "admin", NULL, 0},
    [LAB_CHANGE_PASSWORD] = {"users.passwd", NULL, NULL, NULL, NULL, 0},
    [LAB_CHANGE_DELETE_USER] = {"users.delete", NULL, NULL, NULL, NULL, 0},
    [LAB_CHANGE_USER_LIMIT] = {"settings.set", "key", NULL, NULL, NULL, 0},
    [LAB_CHANGE_CREATE_TOKEN] = {"tokens.create", "user", "scope", NULL, NULL, 0},
    [LAB_CHANGE_DELETE_TOKEN] = {"tokens.delete", NULL, NULL, NULL, NULL, 0},
    [LAB_CHANGE_RELEASE] = {"server.release", NULL, NULL, NULL, "gpu-release", 0},
};

/* the arguments of c, after its name */
static int put_arguments(lab_server *v, nmzp_mw *w, const lab_change *c, nmzp_error *e) {
    if (asks[c->kind].other && c->other[0]) nmzp_mw_kstr(w, asks[c->kind].other, c->other);
    if (asks[c->kind].value && c->value[0]) nmzp_mw_kstr(w, asks[c->kind].value, c->value);
    if (asks[c->kind].flag && c->flag) nmzp_mw_kbool(w, asks[c->kind].flag, 1);
    if (asks[c->kind].in_project && asks[c->kind].other && c->other[0])
        nmzp_mw_kstr(w, "save", "server"); /* (a model that the user names is the server's) */
    if (c->kind == LAB_CHANGE_MOVE && !c->other[0]) nmzp_mw_kbool(w, "first", 1);
    if (c->kind == LAB_CHANGE_LIMIT || c->kind == LAB_CHANGE_USER_LIMIT) put_limit(w, c->value);
    if (c->kind == LAB_CHANGE_GROW) nmzp_mw_kint(w, "add", c->number);
    if (c->kind == LAB_CHANGE_REINIT)
        nmzp_mw_kint(w, "seed", c->number >= 0 ? c->number : (long long)nmz_random_seed());
    return c->kind == LAB_CHANGE_SET ? put_setting(v, w, c->other, c->value, e) : 0;
}

/* the argument that says what the change is about */
static const char *name_key(lab_change_kind kind) {
    if (kind == LAB_CHANGE_LIMIT) return "project";
    if (kind == LAB_CHANGE_USER_LIMIT) return "user";
    return kind >= LAB_CHANGE_CANCEL && kind <= LAB_CHANGE_DELETE_BATCH ? "id" : "name";
}

static int request_change(lab_server *v, const lab_change *c, nmzp_error *e) {
    lab_request r;
    const char *project = !asks[c->kind].in_project ? "" : c->project[0] ? c->project : v->project;
    lab_request_begin(&r, asks[c->kind].op, project);
    nmzp_mw_kstr(&r.w, name_key(c->kind), c->name);
    if (put_arguments(v, &r.w, c, e)) {
        nmzp_buf_free(&r.b);
        return -1;
    }
    return lab_request_send(v, &r, NULL, e);
}

/* `datasets derive`: the columns are in a file of this computer. */
static int derive(lab_server *v, const lab_change *c, nmzp_error *e) {
    lab_request r;
    size_t size;
    void *data = SDL_LoadFile(c->value, &size);
    int failed;
    if (!data) return lab_refuse(e, "The file with the columns cannot be read");
    lab_request_begin(&r, asks[c->kind].op, c->project[0] ? c->project : v->project);
    nmzp_mw_kstr(&r.w, "name", c->other);
    nmzp_mw_kstr(&r.w, "from", c->name);
    failed = lab_request_upload(v, &r, data, size, e);
    SDL_free(data);
    return failed;
}

/* `jobs prune`: what it did is kept for the status. */
static int prune(lab_server *v, const lab_change *c, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    const nmzp_val *deleted, *batches;
    int is_all = !strcmp(c->project, LAB_ALL_PROJECTS);
    if (is_all) lab_request_begin(&r, asks[c->kind].op, "");
    else lab_request_begin(&r, asks[c->kind].op, c->project[0] ? c->project : v->project);
    if (is_all) nmzp_mw_kbool(&r.w, "all_projects", 1);
    if (c->name[0]) nmzp_mw_kstr(&r.w, "tag", c->name);
    if (c->number > 0) nmzp_mw_kint(&r.w, "older_than", c->number);
    if (put_arguments(v, &r.w, c, e) || lab_request_send(v, &r, &a, e)) return -1;
    deleted = nmzp_get(a, "deleted");
    batches = nmzp_get(a, "batches");
    v->pruned.jobs = deleted ? deleted->n : 0;
    v->pruned.batches = batches ? batches->n : 0;
    v->pruned.followed = lab_get_int(a, "followed", 0);
    nmzp_val_free(a);
    return 0;
}

/* `batch create`: the server names it, and that is kept for the status. */
static int create_batch(lab_server *v, const lab_change *c, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    if (c->number > 0 && lab_server_can(v, "hold-limits", e)) return -1;
    lab_request_begin(&r, asks[c->kind].op, c->project[0] ? c->project : v->project);
    if (c->name[0]) nmzp_mw_kstr(&r.w, "label", c->name);
    if (c->number > 0) nmzp_mw_kint(&r.w, "jobs", c->number);
    if (lab_request_send(v, &r, &a, e)) return -1;
    lab_get_text(nmzp_get(a, "batch"), "id", v->made, sizeof v->made);
    nmzp_val_free(a);
    return 0;
}

/* the rounds of PBKDF2 that the server wants for a new password */
static int ask_iterations(lab_server *v, long long *out, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    lab_request_begin(&r, "server.capabilities", "");
    if (lab_request_send(v, &r, &a, e)) return -1;
    *out = lab_get_int(nmzp_get(a, "authentication"), "password_iterations", 600000);
    if (*out < (long long)NMZP_PW_MIN_ITERATIONS) *out = NMZP_PW_MIN_ITERATIONS;
    nmzp_val_free(a);
    return 0;
}

/* `user create` and `user passwd`: the password stays here, and what the server checks it with is sent. */
static int change_user(lab_server *v, const lab_change *c, nmzp_error *e) {
    lab_request r;
    unsigned char salt[16];
    nmzp_pw_key k;
    long long iterations = 0;
    if (c->value[0] && ask_iterations(v, &iterations, e)) return -1;
    if (c->value[0] && nmzp_random(salt, sizeof salt))
        return lab_refuse(e, "The random generator of the system failed");
    lab_request_begin(&r, asks[c->kind].op, "");
    if (c->name[0]) nmzp_mw_kstr(&r.w, "name", c->name);
    if (put_arguments(v, &r.w, c, e)) return -1;
    if (c->value[0]) {
        nmzp_pw_keys(c->value, strlen(c->value), salt, sizeof salt, (unsigned long)iterations, &k);
        nmzp_mw_kbin(&r.w, "salt", salt, sizeof salt);
        nmzp_mw_kint(&r.w, "iterations", iterations);
        nmzp_mw_kbin(&r.w, "stored_key", k.stored_key, sizeof k.stored_key);
        nmzp_mw_kbin(&r.w, "server_key", k.server_key, sizeof k.server_key);
        memset(&k, 0, sizeof k);
    }
    return lab_request_send(v, &r, NULL, e);
}

/* `token create`: it is made here, and only its SHA-256 is sent. */
static int create_token(lab_server *v, const lab_change *c, nmzp_error *e) {
    lab_request r;
    unsigned char random[24], key[32];
    char hex[49], token[sizeof v->secret];
    int failed;
    if (nmzp_random(random, sizeof random)) return lab_refuse(e, "The random generator of the system failed");
    nmzp_hex(random, sizeof random, hex);
    snprintf(token, sizeof token, "nmz_%s", hex);
    nmzp_auth_key(token, strlen(token), key);
    lab_request_begin(&r, asks[c->kind].op, "");
    nmzp_mw_kstr(&r.w, "name", c->name);
    nmzp_mw_kbin(&r.w, "key", key, sizeof key);
    if (c->number > 0) nmzp_mw_kint(&r.w, "expires_hours", c->number);
    failed = put_arguments(v, &r.w, c, e) || lab_request_send(v, &r, NULL, e);
    if (!failed) memcpy(v->secret, token, sizeof token);
    memset(token, 0, sizeof token);
    return failed ? -1 : 0;
}

static int delete_token(lab_server *v, const lab_change *c, nmzp_error *e) {
    lab_request r;
    const char *name = strchr(c->name, '/');
    char user[65];
    if (!name) return lab_refuse(e, "A token has a user");
    snprintf(user, sizeof user, "%.*s", (int)(name - c->name), c->name);
    lab_request_begin(&r, asks[c->kind].op, "");
    nmzp_mw_kstr(&r.w, "name", name + 1);
    nmzp_mw_kstr(&r.w, "user", user);
    return lab_request_send(v, &r, NULL, e);
}

static int release(lab_server *v, const lab_change *c, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    lab_request_begin(&r, asks[c->kind].op, "");
    if (lab_request_send(v, &r, &a, e)) return -1;
    memset(&v->released, 0, sizeof v->released);
    nmzp_get_num(a, "freed_mb", &v->released.freed_mb);
    nmzp_get_num(a, "held_mb", &v->released.held_mb);
    nmzp_get_bool(a, "context_released", &v->released.has_ended);
    nmzp_val_free(a);
    return 0;
}

/* The job was cancelled before, as by the cancelling of one that it waited for: that is what is wanted. */
static int is_cancelled(lab_server *v, const char *id) {
    nmzp_val *a;
    nmzp_error ignored;
    char state[24];
    if (lab_server_ask_job(v, id, 0, &a, &ignored)) return 0;
    lab_get_text(a, "state", state, sizeof state);
    nmzp_val_free(a);
    return !strcmp(state, "cancelled");
}

int lab_server_change(lab_server *v, const lab_change *c, nmzp_error *e) {
    int failed = 0;
    if (asks[c->kind].capability && lab_server_can(v, asks[c->kind].capability, e)) return -1;
    if (c->kind == LAB_CHANGE_DERIVE) failed = derive(v, c, e);
    else if (c->kind == LAB_CHANGE_PRUNE) failed = prune(v, c, e);
    else if (c->kind == LAB_CHANGE_CREATE_BATCH) failed = create_batch(v, c, e);
    else if (c->kind == LAB_CHANGE_CREATE_USER || c->kind == LAB_CHANGE_PASSWORD) failed = change_user(v, c, e);
    else if (c->kind == LAB_CHANGE_CREATE_TOKEN) failed = create_token(v, c, e);
    else if (c->kind == LAB_CHANGE_DELETE_TOKEN) failed = delete_token(v, c, e);
    else if (c->kind == LAB_CHANGE_RELEASE) failed = release(v, c, e);
    else if (c->name[0]) failed = request_change(v, c, e); /* (the user's default project is always there) */
    if (failed && c->kind == LAB_CHANGE_CANCEL && e->code == NMZP_E_CONFLICT) failed = !is_cancelled(v, c->name);
    if (failed) return -1;
    if (c->kind == LAB_CHANGE_USE) snprintf(v->project, sizeof v->project, "%s", c->name);
    return 0;
}
