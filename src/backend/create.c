/* create.c — a new model, as the neuromz program's `new` makes it: on this computer by the NeuroMZ library, on a
 * server by its models.create, which uses the same library. */
#include "create.h"

#include "library.h"
#include "name.h"
#include "platform.h"
#include "upload.h"

#include <SDL3/SDL.h>
#include <neuromz.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* -------------------------------------------------------- on this computer */

/* Make the paths of the files that the command reads whole ones. */
static void resolve_paths(lab_command *c, const char *folder) {
    static const char *const options[] = {"--vocab", "--tokenizer"};
    char path[1100];
    size_t i, at;
    for (i = 0; i < sizeof options / sizeof options[0]; i++) {
        at = lab_command_find(c, options[i]) + 1;
        if (at >= c->count || !strcmp(c->args[at], "ascii")) continue;
        lab_platform_resolve(c->args[at], folder, path, sizeof path);
        lab_command_replace(c, at, path);
    }
}

static void on_line(const char *line, void *user) { lab_text_say(user, "%s\n", line); }

static int create_file(const lab_wish *w, int *part, lab_text *explained, char *err, size_t errn) {
    char path[1200];
    lab_command c = {0};
    nmz_net *net = NULL;
    nmz_model_env env = {0};
    int failed;
    env.print = on_line;
    env.user = explained;
    snprintf(path, sizeof path, "%s/%s.nmz", w->folder, w->name);
    if (!w->overwrite && SDL_GetPathInfo(path, NULL)) {
        *part = LAB_PART_NAME;
        snprintf(err, errn, "%s.nmz is there already", w->name);
        return -1;
    }
    lab_command_copy(&c, &w->command, NULL, NULL);
    resolve_paths(&c, w->folder);
    snprintf(err, errn, "Out of memory");
    lab_library_lock();
    failed = c.is_broken || nmz_model_new((int)c.count, c.args, &env, &net) != NMZ_OK;
    if (failed && !c.is_broken) snprintf(err, errn, "%s", nmz_last_error());
    if (!failed && nmz_net_save(net, path) != NMZ_OK) {
        snprintf(err, errn, "%s cannot be written: %s", path, nmz_last_error());
        failed = 1;
    }
    nmz_net_free(net);
    lab_library_unlock();
    lab_command_free(&c);
    return failed ? -1 : 0;
}

/* ------------------------------------------------- the text for a server */

static int is_csv(const char *path) {
    size_t n = strlen(path);
    return n > 4 && !SDL_strcasecmp(path + n - 4, ".csv");
}

/* The text of --vocab as the server's dataset: *name gets that one's. A file of this computer is uploaded, if the
 * server does not have it; else the text names a dataset. 0 = ok; -1 = *e says why not. */
static int bring_text(lab_upload *u, const char *text, char *name, size_t n, nmzp_error *e) {
    lab_server *v = u->v;
    char path[1100], why[200];
    SDL_PathInfo info;
    lab_platform_resolve(text, "", path, sizeof path);
    snprintf(name, n, "%s", text);
    if (!SDL_GetPathInfo(path, &info) || info.type != SDL_PATHTYPE_FILE) {
        lab_request r;
        if (lab_name_problem(text, why, sizeof why)) return lab_refuse(e, "There is no such file for the vocabulary");
        lab_request_begin(&r, "datasets.describe", v->project);
        nmzp_mw_kstr(&r.w, "name", text);
        if (!lab_request_send(v, &r, NULL, e)) return 0;
        return v->client.connected
                   ? lab_refuse(e, "There is no such file here, and no dataset of that name on the server")
                   : -1;
    }
    lab_upload_expect(u, path);
    return lab_upload_file(u, path, is_csv(text) ? "csv" : "text", NULL, name, n, e) ||
                   lab_upload_tell(u, LAB_SENT_ASKING, e)
               ? -1
               : 0;
}

/* ------------------------------------------------------------ on a server */

void lab_name_new_model(char *out, size_t n) {
    snprintf(out, n, "model-%06x", (unsigned)(nmz_random_seed() & 0xffffff));
}

static int request_model(lab_server *v, const lab_wish *w, const char *save, const char *name, const char *text,
                         lab_text *explained, nmzp_error *e) {
    lab_request r;
    const nmzp_val *lines;
    nmzp_val *a = NULL;
    size_t i, vocab = lab_command_find(&w->command, "--vocab") + 1;
    lab_request_begin(&r, "models.create", v->project);
    nmzp_mw_key(&r.w, "args");
    nmzp_mw_arr(&r.w);
    for (i = 0; i < w->command.count; i++) nmzp_mw_str(&r.w, i == vocab ? text : w->command.args[i]);
    nmzp_mw_end_arr(&r.w);
    nmzp_mw_kstr(&r.w, "name", name);
    if (w->overwrite) nmzp_mw_kbool(&r.w, "overwrite", 1);
    if (w->name[0]) nmzp_mw_kstr(&r.w, "save", "server"); /* a model with a name is the server's from the start */
    else if (save[0]) nmzp_mw_kstr(&r.w, "save", save);
    if (lab_request_send(v, &r, &a, e)) return -1;
    lines = nmzp_get(a, "explanation");
    for (i = 0; lines && i < lines->n; i++)
        on_line(nmzp_str(lines->items[i]) ? nmzp_str(lines->items[i]) : "", explained);
    nmzp_val_free(a);
    return 0;
}

static int create_there(const lab_config *c, lab_server *v, const lab_wish *w, lab_sent_fn fn, void *user,
                        char name[130], int *part, lab_text *explained, nmzp_error *e) {
    const lab_command *x = &w->command;
    size_t vocab = lab_command_find(x, "--vocab") + 1;
    char text[200] = "";
    if (lab_server_connect(v, e)) return -1;
    v->client.timeout_ms = LAB_WORK_ANSWER_MS;
    if (lab_command_find(x, "--diffusion") < x->count && lab_server_can(v, "diffusion", e)) return -1;
    if (vocab < x->count) snprintf(text, sizeof text, "%s", x->args[vocab]);
    if (vocab < x->count && strcmp(x->args[vocab], "ascii")) {
        lab_upload u;
        int failed;
        lab_upload_init(&u, v, c, fn, user);
        failed = bring_text(&u, x->args[vocab], text, sizeof text, e);
        lab_upload_free(&u);
        if (failed) *part = x->parts[vocab];
        if (failed) return -1;
    }
    if (w->name[0]) snprintf(name, 130, "%s", w->name);
    else lab_name_new_model(name, 130);
    if (!request_model(v, w, c->save, name, text, explained, e)) return 0;
    if (e->code == NMZP_E_CONFLICT) *part = LAB_PART_NAME;
    return -1;
}

int lab_create_run(const lab_config *c, const lab_wish *w, lab_sent_fn fn, void *user, char name[130], int *part,
                   lab_text *explained, char *err, size_t errn) {
    lab_server *v;
    nmzp_error e;
    int failed;
    *part = LAB_PART_NONE;
    snprintf(name, 130, "%s", w->name);
    if (w->is_local) return create_file(w, part, explained, err, errn);
    v = malloc(sizeof *v);
    if (!v) {
        snprintf(err, errn, "out of memory");
        return -1;
    }
    memset(&e, 0, sizeof e);
    lab_server_init(v, c);
    failed = create_there(c, v, w, fn, user, name, part, explained, &e);
    if (failed) lab_error_text(&e, err, errn);
    lab_server_close(v);
    free(v);
    return failed ? -1 : 0;
}
