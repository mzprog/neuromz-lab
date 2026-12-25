/* create.c — a new model, as the neuromz program's `new` makes it: on this computer by the NeuroMZ library, on a
 * server by its models.create, which uses the same library. */
#include "create.h"

#include "library.h"
#include "name.h"
#include "platform.h"
#include "server.h"

#include <SDL3/SDL.h>
#include <neuromz.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ANSWER_MS 600000 /* a server may train a tokenizer first: as long as the neuromz program waits */
#define PIECE (1 << 16)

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

static int create_file(const lab_wish *w, int *part, char *err, size_t errn) {
    char path[1200];
    lab_command c = {0};
    nmz_net *net = NULL;
    int failed;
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
    failed = c.is_broken || nmz_model_new((int)c.count, c.args, NULL, &net) != NMZ_OK;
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

typedef struct sending {
    SDL_IOStream *file;
    long long done, size;
    int stopped;
    lab_create_fn fn;
    void *user;
} sending;

static long read_piece(void *user, void *out, size_t max) {
    sending *s = user;
    size_t n = SDL_ReadIO(s->file, out, max);
    if (!n && SDL_GetIOStatus(s->file) != SDL_IO_STATUS_EOF) return -1;
    s->done += (long long)n;
    s->stopped = s->fn(s->done, s->size, s->user);
    return s->stopped ? -1 : (long)n;
}

/* The SHA-256 of a file. 0 = ok */
static int hash_of(const char *path, char hex[65], long long *size) {
    unsigned char digest[32], *bytes = malloc(PIECE);
    SDL_IOStream *file = SDL_IOFromFile(path, "rb");
    nmzp_sha256 sum;
    size_t n;
    int works;
    *size = 0;
    nmzp_sha256_init(&sum);
    while (file && bytes && (n = SDL_ReadIO(file, bytes, PIECE)) > 0) {
        nmzp_sha256_update(&sum, bytes, n);
        *size += (long long)n;
    }
    works = file && bytes && SDL_GetIOStatus(file) == SDL_IO_STATUS_EOF;
    nmzp_sha256_final(&sum, digest);
    nmzp_hex(digest, sizeof digest, hex);
    if (file) SDL_CloseIO(file);
    free(bytes);
    return works ? 0 : -1;
}

/* the name that the neuromz program gives a file on the server: its own, and the start of its SHA-256 */
static void name_dataset(const char *path, const char *hex, char *out, size_t n) {
    char base[33];
    const char *from = path;
    size_t i;
    for (i = 0; path[i]; i++)
        if (path[i] == '/' || path[i] == '\\') from = path + i + 1;
    for (i = 0; from[i] && i + 1 < sizeof base; i++)
        base[i] = strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", from[i]) ? from[i] : '-';
    base[i] = '\0';
    snprintf(out, n, "%s-%.10s", i && base[0] != '-' ? base : "data", hex);
}

/* The server has these bytes as a dataset of this format; its name may be another one. 1 = yes; 0 = no; -1 = *e says
 * why that is not known. */
static int find_dataset(lab_server *v, const char *format, const char *hex, char *name, size_t n, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    const nmzp_val *items;
    char sha256[65], text[200];
    size_t i;
    int found;
    lab_request_begin(&r, "datasets.describe", v->project);
    nmzp_mw_kstr(&r.w, "name", name);
    if (lab_request_send(v, &r, &a, e)) return v->client.connected ? 0 : -1;
    lab_get_text(a, "sha256", sha256, sizeof sha256);
    nmzp_val_free(a);
    if (!strcmp(sha256, hex)) return 1;
    if (!nmzp_client_has(&v->client, "storage")) return 0;
    lab_request_begin(&r, "datasets.list", v->project);
    nmzp_mw_kstr(&r.w, "sha256", hex);
    if (lab_request_send(v, &r, &a, e)) return v->client.connected ? 0 : -1;
    items = nmzp_get(a, "items");
    for (i = 0, found = 0; items && i < items->n && !found; i++) {
        lab_get_text(items->items[i], "format", text, sizeof text);
        found = !strcmp(text, format);
        if (found) lab_get_text(items->items[i], "name", name, n);
    }
    nmzp_val_free(a);
    return found;
}

static int send_dataset(lab_server *v, const char *path, const char *format, const char *hex, const char *name,
                        sending *s, nmzp_error *e) {
    lab_request r;
    int failed;
    s->file = SDL_IOFromFile(path, "rb");
    if (!s->file) return lab_refuse(e, "The file for the vocabulary cannot be read");
    lab_request_begin(&r, "datasets.upload", v->project);
    nmzp_mw_kstr(&r.w, "name", name);
    nmzp_mw_kstr(&r.w, "format", format);
    nmzp_mw_kbool(&r.w, "overwrite", 1);
    nmzp_mw_kstr(&r.w, "sha256", hex);
    failed = lab_request_stream(v, &r, s->size, read_piece, s, e);
    SDL_CloseIO(s->file);
    s->fn(0, 0, s->user);
    return failed;
}

static int is_csv(const char *path) {
    size_t n = strlen(path);
    return n > 4 && !SDL_strcasecmp(path + n - 4, ".csv");
}

/* The text of --vocab as the server's dataset: *name gets that one's. A file of this computer is uploaded, if the
 * server does not have it; else the text names a dataset. 0 = ok; -1 = *e says why not. */
static int bring_text(lab_server *v, const char *text, sending *s, char *name, size_t n, nmzp_error *e) {
    char path[1100], hex[65], why[200];
    const char *format = is_csv(text) ? "csv" : "text";
    SDL_PathInfo info;
    int found;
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
    if (hash_of(path, hex, &s->size)) return lab_refuse(e, "The file for the vocabulary cannot be read");
    name_dataset(path, hex, name, n);
    found = find_dataset(v, format, hex, name, n, e);
    if (found) return found < 0 ? -1 : 0;
    return send_dataset(v, path, format, hex, name, s, e);
}

/* ------------------------------------------------------------ on a server */

/* a name that nobody has taken, as the neuromz program gives one */
static void name_model(char *out, size_t n) {
    snprintf(out, n, "model-%06x", (unsigned)(nmz_random_seed() & 0xffffff));
}

static int request_model(lab_server *v, const lab_wish *w, const char *save, const char *name, const char *text,
                         nmzp_error *e) {
    lab_request r;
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
    return lab_request_send(v, &r, NULL, e);
}

static int create_there(const lab_config *c, lab_server *v, const lab_wish *w, sending *s, char name[130], int *part,
                        nmzp_error *e) {
    const lab_command *x = &w->command;
    size_t vocab = lab_command_find(x, "--vocab") + 1;
    char text[200] = "";
    if (lab_server_connect(v, e)) return -1;
    v->client.timeout_ms = ANSWER_MS;
    if (lab_command_find(x, "--diffusion") < x->count && lab_server_can(v, "diffusion", e)) return -1;
    if (vocab < x->count) snprintf(text, sizeof text, "%s", x->args[vocab]);
    if (vocab < x->count && strcmp(x->args[vocab], "ascii") &&
        bring_text(v, x->args[vocab], s, text, sizeof text, e)) {
        *part = x->parts[vocab];
        return -1;
    }
    if (w->name[0]) snprintf(name, 130, "%s", w->name);
    else name_model(name, 130);
    if (!request_model(v, w, c->save, name, text, e)) return 0;
    if (e->code == NMZP_E_CONFLICT) *part = LAB_PART_NAME;
    return -1;
}

int lab_create_run(const lab_config *c, const lab_wish *w, lab_create_fn fn, void *user, char name[130], int *part,
                   char *err, size_t errn) {
    sending s = {0};
    lab_server *v;
    nmzp_error e;
    int failed;
    *part = LAB_PART_NONE;
    snprintf(name, 130, "%s", w->name);
    if (w->is_local) return create_file(w, part, err, errn);
    v = malloc(sizeof *v);
    if (!v) {
        snprintf(err, errn, "out of memory");
        return -1;
    }
    memset(&e, 0, sizeof e);
    s.fn = fn;
    s.user = user;
    lab_server_init(v, c);
    failed = create_there(c, v, w, &s, name, part, &e);
    if (failed) lab_error_text(&e, err, errn);
    lab_server_close(v);
    free(v);
    return failed ? -1 : 0;
}
