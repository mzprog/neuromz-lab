/* chore.c — uploads, imports and `pack`: each is the neuromz program's command, run by its command layer, which sends
 * what a server lacks (resuming what it holds of a file) and tells what came of it. */
#include "chore.h"

#include "layer.h"
#include "name.h"
#include "server.h"
#include "sources.h"

#include <SDL3/SDL.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* -------------------------------------------------------------- the order */

void lab_chore_free(lab_chore *x) {
    if (!x) return;
    lab_command_free(&x->files);
    free(x);
}

/* (a text of the copy, at *at: what follows it there) */
static const char *copy_text(char **at, const char *text) {
    char *place = *at;
    size_t n = strlen(text ? text : "") + 1;
    memcpy(place, text ? text : "", n);
    *at += n;
    return place;
}

lab_chore *lab_chore_copy(const lab_chore *x) {
    const size_t texts = strlen(x->name ? x->name : "") + strlen(x->path ? x->path : "") +
                         strlen(x->wide ? x->wide : "") + strlen(x->model ? x->model : "") + 4;
    lab_chore *copy = malloc(sizeof *x + texts); /* (the texts follow it) */
    char *at;
    if (!copy) return NULL;
    at = (char *)(copy + 1);
    *copy = *x;
    copy->name = copy_text(&at, x->name);
    copy->path = copy_text(&at, x->path);
    copy->wide = copy_text(&at, x->wide);
    copy->model = copy_text(&at, x->model);
    memset(&copy->files, 0, sizeof copy->files);
    lab_command_copy(&copy->files, &x->files, NULL, NULL);
    if (!copy->files.is_broken) return copy;
    lab_chore_free(copy);
    return NULL;
}

static int is_folder(const char *path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_DIRECTORY;
}

void lab_chore_model_name(const char *path, int is_import, char *out, size_t n) {
    static const char kept[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.";
    char *base = NULL, *end, *dot;
    const char *from;
    size_t i;
    *out = '\0';
    if (!lab_copy_text(&base, path) || !base) return; /* (whole: a path has any length) */
    end = base + strlen(base);
    while (end > base + 1 && (end[-1] == '/' || end[-1] == '\\')) *--end = '\0';
    from = lab_source_file_name(base);
    dot = is_import && !is_folder(path) ? strrchr(from, '.') : strstr(from, ".nmz");
    if (dot) *dot = '\0';
    for (i = 0; from[i] && i + 1 < n; i++) /* (a name has any length: one that a server cannot keep, it refuses) */
        out[i] = strchr(kept, from[i]) && (from[i] != '.' || i) ? from[i] : '-';
    if (from[i]) i = 0; /* (it does not fit: none, rather than another) */
    while (i && out[i - 1] == '.') i--;
    out[i] = '\0';
    free(base);
    if (lab_name_problem(out, NULL)) *out = '\0';
}

/* ----------------------------------------------------------- what to tell */

#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
static void tell(lab_chored *out, const char *format, ...) {
    char *line = NULL, *all;
    size_t used = out->text ? strlen(out->text) : 0, more;
    va_list args;
    int failed;
    va_start(args, format);
    failed = lab_vsay(&line, format, args); /* (whole: it may be what the command wrote) */
    va_end(args);
    if (failed) return; /* (then it stays untold) */
    more = strlen(line);
    all = realloc(out->text, used + more + 2);
    if (all) {
        if (used) all[used++] = '\n';
        memcpy(all + used, line, more + 1);
        out->text = all;
    }
    free(line);
}

/* what the command wrote, as it wrote it: with the server it names, and where that is ("Imported ... on server
 * HOST:PORT: ..."; round 5c left " on server HOST:PORT" out), without a "=> " line (Lab runs it --quiet) */
static void tell_output(lab_chored *out, const lab_layer_ran *r) {
    char *text = lab_copy_of(lab_text_of(&r->out), r->out.n + 1), *line, *next;
    for (line = text; line && *line; line = next) {
        next = line + strcspn(line, "\n");
        if (*next) *next++ = '\0';
        if (strncmp(line, "=> ", 3)) tell(out, "%s", line);
    }
    free(text);
}

/* the reason of the k-th file that was refused: the program's k-th "error: " line, as it says it after "error: ",
 * with the server it names ("server HOST:PORT: ..."; round 5c left that out) */
static void refusal(const lab_layer_ran *r, size_t k, lab_text *out) {
    const char *at = lab_text_of(&r->err), *line;
    for (line = at; *line; line += strcspn(line, "\n"), line += *line == '\n') {
        const char *why = line + 7;
        size_t len = strcspn(line, "\n");
        if (strncmp(line, "error: ", 7) || k--) continue;
        lab_text_add(out, why, (size_t)(line + len - why)); /* (whole, as the server wrote it) */
        return;
    }
}

/* each file that was sent, as Lab says it: "day1.csv is the dataset day1-csv-..."; when one was refused, why each was
 * and how many are there, in err (0: all are) */
static int tell_datasets(const lab_layer_ran *r, lab_chored *out, char **err) {
    const json *all = json_get(r->step, "datasets");
    lab_chored good = {0}, bad = {0};
    size_t i, sent = 0, refused = 0;
    for (i = 0; all && i < all->count; i++) {
        const json *one = all->items[i], *ok = json_get(one, "ok");
        const char *file = lab_source_file_name(json_text(json_get(one, "file")));
        if (ok && ok->kind == 't') {
            snprintf(out->name, sizeof out->name, "%s", json_text(json_get(one, "name")));
            tell(&good, "%s is the dataset %s", file, out->name);
            sent++;
        } else {
            lab_text why = {0};
            refusal(r, refused++, &why);
            tell(&bad, "%s: %s", file, why.n ? lab_text_of(&why) : lab_text_of(&r->error));
            lab_text_free(&why);
        }
    }
    if (!refused) {
        out->text = good.text;
        return 0;
    }
    free(good.text); /* (what went wrong is told) */
    if (all->count > 1) {
        out->text = bad.text;
        lab_say(err, "%d of %d files are uploaded", (int)sent, (int)all->count);
    } else {
        free(bad.text);
        lab_say(err, "%s", lab_text_of(&r->error));
    }
    return -1;
}

/* (round 6d) each file that a collection got, as Lab says it: "notes.txt: 120 items (ids 1 to 120)"; when one was
 * refused, why, in err (0: none was) */
static int tell_collected(const lab_layer_ran *r, lab_chored *out, char **err) {
    const json *all = json_get(r->step, "files");
    size_t i, refused = 0;
    out->added = strtoll(json_text(json_get(r->step, "added")), NULL, 10);
    for (i = 0; all && i < all->count; i++) {
        const json *one = all->items[i], *ok = json_get(one, "ok");
        const char *file = lab_source_file_name(json_text(json_get(one, "file")));
        long long items = strtoll(json_text(json_get(one, "items")), NULL, 10);
        if (ok && ok->kind == 't' && items > 0)
            tell(out, "%s: %lld item%s (ids %s to %s)", file, items, items == 1 ? "" : "s",
                 json_text(json_get(one, "first_id")), json_text(json_get(one, "last_id")));
        else if (ok && ok->kind == 't') tell(out, "%s: no items (it has no text)", file);
        else {
            lab_text why = {0};
            refusal(r, refused++, &why);
            tell(out, "%s: %s", file, why.n ? lab_text_of(&why) : lab_text_of(&r->error));
            lab_text_free(&why);
        }
    }
    if (!refused) return 0;
    if (all->count > 1) {
        lab_say(err, "%d of %d files are added", (int)(all->count - refused), (int)all->count);
        return -1;
    }
    free(out->text); /* (the one file's line says only why: that is the error) */
    out->text = NULL;
    {
        lab_text why = {0};
        refusal(r, 0, &why);
        lab_say(err, "%s", why.n ? lab_text_of(&why) : lab_text_of(&r->error));
        lab_text_free(&why);
    }
    return -1;
}

/* ----------------------------------------------------------- the commands */

#define OWN_WORDS 12 /* the most that a chore has besides its files: "pack FILE --out PATH --header ..." is 10 */

typedef struct words {
    const char **at; /* room for the files (twice: `--file FILE` for a collection's) and OWN_WORDS more */
    int n;
    char numbers[2][32]; /* (for those that are numbers) */
    int numbered;
} words;

static void add(words *w, const char *word) { w->at[w->n++] = word; }

static const char *number_word(words *w, long long n) {
    char *at = w->numbers[w->numbered++ % 2];
    snprintf(at, sizeof w->numbers[0], "%lld", n);
    return at;
}

/* (a file in the way is refused before the work: the command would take its place) */
static int is_in_the_way(const lab_chore *x, char **err) {
    if (x->overwrite || !SDL_GetPathInfo(x->path, NULL)) return 0;
    lab_say(err, "%s is there already", x->path);
    return 1;
}

/* how much of a file is read at a time for its hash */
#define HASH_PIECE (1 << 16)

/* the SHA-256 of a file, read a piece at a time (a model can be big); "" when it cannot be read */
static void hash_of(const char *path, char out[65]) {
    static const char hex[] = "0123456789abcdef";
    SDL_IOStream *in = SDL_IOFromFile(path, "rb");
    unsigned char *piece = in ? malloc(HASH_PIECE) : NULL, sum[32];
    nmzp_sha256 s;
    size_t n;
    int i;
    *out = '\0';
    if (piece) {
        nmzp_sha256_init(&s);
        while ((n = SDL_ReadIO(in, piece, HASH_PIECE)) > 0) nmzp_sha256_update(&s, piece, n);
        if (SDL_GetIOStatus(in) == SDL_IO_STATUS_EOF) {
            nmzp_sha256_final(&s, sum);
            for (i = 0; i < 32; i++) out[2 * i] = hex[sum[i] >> 4], out[2 * i + 1] = hex[sum[i] & 15];
            out[64] = '\0';
        }
    }
    free(piece);
    if (in) SDL_CloseIO(in);
}

/* `load FILE` replaces a model of that name: unless that is wanted, it is refused when there is one, but not when it
 * holds this file already (the program keeps it as it is) */
static int is_taken(const lab_login *l, const char *project, const char *name, const char *path, char **err) {
    static const char *const list[] = {"models", "list"};
    lab_layer_ran r;
    const json *all;
    char hash[65] = "";
    size_t i;
    int taken = 0;
    if (lab_layer_run_words(l, project, "", 2, list, NULL, &r)) {
        lab_say(err, "%s", lab_text_of(&r.error));
        lab_layer_ran_free(&r);
        return 1;
    }
    all = json_get(r.step, "models");
    for (i = 0; all && i < all->count && !taken; i++) {
        const json *one = all->items[i];
        if (strcmp(json_text(json_get(one, "name")), name)) continue;
        if (!hash[0]) hash_of(path, hash);
        taken = !hash[0] || strcmp(json_text(json_get(one, "upload_sha256")), hash) != 0;
        if (!taken) break; /* (the same file) */
    }
    lab_layer_ran_free(&r);
    if (taken) lab_say(err, "There is a model %s already", name);
    return taken;
}

static int words_for(const lab_chore *x, words *w, char **err) {
    size_t i;
    switch (x->kind) {
    case LAB_CHORE_DATASETS:
        add(w, "datasets"), add(w, "upload");
        for (i = 0; i < x->files.count; i++) add(w, x->files.args[i]); /* (every one) */
        if (x->format[0]) add(w, "--format"), add(w, x->format);
        if (x->with_images) add(w, "--images");
        return 0;
    case LAB_CHORE_MODEL: add(w, "load"), add(w, x->files.args[0]); return 0;
    case LAB_CHORE_IMPORT:
        if (x->is_local && is_in_the_way(x, err)) return -1;
        add(w, "import"), add(w, x->files.args[0]);
        if (!x->is_local && x->name[0]) add(w, "--name"), add(w, x->name);
        if (!x->is_local && x->overwrite) add(w, "--overwrite");
        return 0;
    case LAB_CHORE_COLLECT:
        add(w, "collections"), add(w, "add"), add(w, x->name);
        for (i = 0; i < x->files.count; i++) add(w, "--file"), add(w, x->files.args[i]);
        if (x->chunk > 0) add(w, "--chunk"), add(w, number_word(w, x->chunk));
        if (x->overlap > 0) add(w, "--overlap"), add(w, number_word(w, x->overlap));
        return 0;
    case LAB_CHORE_PACK:
        if (is_in_the_way(x, err)) return -1;
        add(w, "pack"), add(w, x->files.args[0]), add(w, "--out"), add(w, x->path);
        if (x->header >= 0) add(w, x->header ? "--header" : "--no-header");
        if (x->delimiter[0]) add(w, "--delimiter"), add(w, x->delimiter);
        if (x->wide[0]) add(w, "--f64-columns"), add(w, x->wide);
        return 0;
    }
    return 0;
}

int lab_chore_run(const lab_config *c, const lab_chore *x, const lab_layer_calls *calls, lab_chored *out, char **err) {
    lab_login l = {c->profile, c->password, NULL};
    const char *project = x->project[0] ? x->project : c->project;
    lab_layer_ran r;
    words w = {0};
    char name[LAB_NAME_SIZE] = "";
    int failed;
    memset(out, 0, sizeof *out);
    if (!x->files.count) {
        lab_say(err, "There is no file");
        return -1;
    }
    w.at = calloc(2 * x->files.count + OWN_WORDS, sizeof *w.at);
    if (!w.at) {
        lab_say(err, "Out of memory");
        return -1;
    }
    if (words_for(x, &w, err)) {
        free(w.at);
        return -1;
    }
    if (x->kind == LAB_CHORE_MODEL || (x->kind == LAB_CHORE_IMPORT && !x->is_local)) { /* (Lab says so itself) */
        const char *named = x->kind == LAB_CHORE_IMPORT && x->name[0] ? x->name : name; /* (whole) */
        if (named == name) lab_chore_model_name(x->files.args[0], x->kind == LAB_CHORE_IMPORT, name, sizeof name);
        if (!x->overwrite && named[0] && is_taken(&l, project, named, x->files.args[0], err)) {
            free(w.at);
            return -1;
        }
    }
    if (x->kind == LAB_CHORE_PACK || (x->kind == LAB_CHORE_IMPORT && x->is_local))
        failed = lab_layer_run_saving(&l, "", "", x->kind == LAB_CHORE_IMPORT ? x->path : NULL, w.n, w.at, calls, &r);
    else if (x->kind == LAB_CHORE_COLLECT && x->is_local)
        failed = lab_layer_run_saving(&l, "", x->model, NULL, w.n, w.at, calls, &r);
    else failed = lab_layer_run_words(&l, project, "", w.n, w.at, calls, &r);
    free(w.at);
    if (x->kind == LAB_CHORE_COLLECT && json_get(r.step, "files")) {
        const int refused = tell_collected(&r, out, err);
        if (failed && !refused) lab_say(err, "%s", lab_text_of(&r.error));
        failed = failed || refused;
        lab_layer_ran_free(&r);
        return failed ? -1 : 0;
    }
    if (x->kind == LAB_CHORE_DATASETS && json_get(r.step, "datasets")) {
        const int refused = tell_datasets(&r, out, err);
        if (failed && !refused) lab_say(err, "%s", lab_text_of(&r.error)); /* (before a file was tried) */
        failed = failed || refused;
        lab_layer_ran_free(&r);
        return failed ? -1 : 0;
    }
    if (x->kind != LAB_CHORE_PACK) {
        snprintf(out->name, sizeof out->name, "%s", lab_layer_text(&r, "name"));
    }
    if (x->kind == LAB_CHORE_MODEL && !failed) {
        const json *sent = json_get(r.step, "uploaded");
        const char *file = lab_source_file_name(x->files.args[0]);
        if (sent && sent->kind == 'f') tell(out, "%s is on the server already, as the model %s", file, out->name);
        else tell(out, "%s is uploaded as the model %s", file, out->name);
    } else {
        tell_output(out, &r);
    }
    if (failed) lab_say(err, "%s", lab_text_of(&r.error));
    lab_layer_ran_free(&r);
    return failed ? -1 : 0;
}
