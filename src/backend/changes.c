/* changes.c — what is changed on a server, as the neuromz program's commands do it (change.h): the same requests, with
 * the same arguments. The server decides whether the user may, and what it refuses. */
#include "server.h"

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
    int is_model;                     /* it is about one in the project in use */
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
};

/* the arguments of c, after its name */
static int put_arguments(lab_server *v, nmzp_mw *w, const lab_change *c, nmzp_error *e) {
    if (asks[c->kind].other && c->other[0]) nmzp_mw_kstr(w, asks[c->kind].other, c->other);
    if (asks[c->kind].value && c->value[0]) nmzp_mw_kstr(w, asks[c->kind].value, c->value);
    if (asks[c->kind].flag && c->flag) nmzp_mw_kbool(w, asks[c->kind].flag, 1);
    if (asks[c->kind].is_model && asks[c->kind].other && c->other[0])
        nmzp_mw_kstr(w, "save", "server"); /* (a model that the user names is the server's) */
    if (c->kind == LAB_CHANGE_LIMIT) put_limit(w, c->value);
    if (c->kind == LAB_CHANGE_GROW) nmzp_mw_kint(w, "add", c->number);
    if (c->kind == LAB_CHANGE_REINIT)
        nmzp_mw_kint(w, "seed", c->number >= 0 ? c->number : (long long)nmz_random_seed());
    return c->kind == LAB_CHANGE_SET ? put_setting(v, w, c->other, c->value, e) : 0;
}

int lab_server_change(lab_server *v, const lab_change *c, nmzp_error *e) {
    if (asks[c->kind].capability && lab_server_can(v, asks[c->kind].capability, e)) return -1;
    if (c->name[0]) { /* (the user's default project is always there) */
        lab_request r;
        lab_request_begin(&r, asks[c->kind].op, asks[c->kind].is_model ? v->project : "");
        nmzp_mw_kstr(&r.w, c->kind == LAB_CHANGE_LIMIT ? "project" : "name", c->name);
        if (put_arguments(v, &r.w, c, e)) {
            nmzp_buf_free(&r.b);
            return -1;
        }
        if (lab_request_send(v, &r, NULL, e)) return -1;
    }
    if (c->kind == LAB_CHANGE_USE) snprintf(v->project, sizeof v->project, "%s", c->name);
    return 0;
}
