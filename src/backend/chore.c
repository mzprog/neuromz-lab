/* chore.c — uploads, imports and `pack`, as the neuromz program does them: what a server gets goes over a connection
 * of its own; what is done here is done by the NeuroMZ library. */
#include "chore.h"

#include "create.h"
#include "library.h"
#include "name.h"
#include "sources.h"
#include "upload.h"

#include <SDL3/SDL.h>
#include <neuromz.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MOST_FILES 16 /* of an import, as the protocol has it */

/* -------------------------------------------------------------- the order */

void lab_chore_free(lab_chore *x) {
    if (!x) return;
    lab_command_free(&x->files);
    free(x);
}

lab_chore *lab_chore_copy(const lab_chore *x) {
    lab_chore *copy = lab_copy_of(x, sizeof *x);
    if (!copy) return NULL;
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
    char base[1200], ignored[200];
    char *end = base + snprintf(base, sizeof base, "%.1100s", path), *dot;
    const char *from;
    size_t i;
    while (end > base + 1 && (end[-1] == '/' || end[-1] == '\\')) *--end = '\0';
    from = lab_source_file_name(base);
    dot = is_import && !is_folder(path) ? strrchr(from, '.') : strstr(from, ".nmz");
    if (dot) *dot = '\0';
    for (i = 0; from[i] && i < 64 && i + 1 < n; i++)
        out[i] = strchr(kept, from[i]) && (from[i] != '.' || i) ? from[i] : '-';
    while (i && out[i - 1] == '.') i--;
    out[i] = '\0';
    if (lab_name_problem(out, ignored, sizeof ignored)) *out = '\0';
}

/* ----------------------------------------------------------- what to tell */

#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
static void tell(lab_chored *out, const char *format, ...) {
    char line[2600], *all;
    size_t used = out->text ? strlen(out->text) : 0, more;
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    more = strlen(line);
    all = realloc(out->text, used + more + 2);
    if (!all) return; /* (then it stays untold) */
    if (used) all[used++] = '\n';
    memcpy(all + used, line, more + 1);
    out->text = all;
}

/* as the program writes a count */
static const char *count_text(long long count, char *out, size_t n) {
    if (count < 10000) snprintf(out, n, "%lld", count);
    else if (count < 1000000) snprintf(out, n, "%.1fK", (double)count / 1e3);
    else if (count < 1000000000) snprintf(out, n, "%.1fM", (double)count / 1e6);
    else snprintf(out, n, "%.2fB", (double)count / 1e9);
    return out;
}

static void tell_import(lab_chored *out, const char *path, const char *name, long long params, long long context,
                        const char *dequantised) {
    char count[32];
    tell(out, "Imported %s as %s: %s parameters, context %lld tokens", path, name,
         count_text(params, count, sizeof count), context);
    if (dequantised[0]) tell(out, "Weights dequantised to float32 from %s", dequantised);
}

/* ------------------------------------------------------------ on a server */

typedef struct work {
    lab_server *v;
    lab_upload *u;
    const lab_config *c;
    const lab_chore *x;
    lab_chored *out;
    char name[80];   /* of the model */
    lab_chored good; /* of files that are sent, those that are there, */
    int count;       /* so many */
} work;

static int send_dataset(work *w, const char *path, nmzp_error *e) {
    const char *format = w->x->format;
    char name[200];
    int version = lab_source_nmzd(path), failed;
    if (!lab_source_is_file(path)) return lab_refuse(e, "There is no such file");
    if (!format[0] && !version && w->x->with_images && lab_source_is_csv(path))
        failed = lab_upload_images(w->u, path, name, sizeof name, e);
    else {
        if (!format[0]) format = version ? "nmzd" : "csv";
        if (!strcmp(format, "nmzd") && version > 1 && lab_server_can(w->v, "nmzd-f64", e)) return -1;
        failed = lab_upload_file(w->u, path, format, NULL, name, sizeof name, e);
    }
    if (failed) return -1;
    snprintf(w->out->name, sizeof w->out->name, "%s", name);
    tell(&w->good, "%s is the dataset %s", lab_source_file_name(path), name);
    w->count++;
    return 0;
}

/* Each is tried, whatever becomes of the others, while there is a connection. */
static int send_datasets(work *w, nmzp_error *e) {
    lab_sources all = {0};
    char why[1100] = "";
    size_t i, failed = 0;
    int is_broken = 0;
    for (i = 0; i < w->x->files.count && !is_broken; i++)
        is_broken = lab_sources_add(&all, w->x->files.args[i], (int)i, why, sizeof why);
    if (is_broken || !all.count) {
        lab_sources_free(&all);
        return lab_refuse(e, is_broken ? why : "There is no such file");
    }
    for (i = 0; i < all.count; i++) lab_upload_expect(w->u, all.all[i]);
    for (i = 0; i < all.count && !w->u->stopped; i++) {
        if (!send_dataset(w, all.all[i], e)) continue;
        failed++;
        if (w->u->stopped) break;
        lab_error_text(e, why, sizeof why);
        if (all.count > 1) tell(w->out, "%s: %s", lab_source_file_name(all.all[i]), why);
        if (e->code <= 0 && !w->v->client.connected) break;
    }
    if (failed && all.count > 1 && !w->u->stopped) {
        snprintf(why, sizeof why, "%d of %d files are uploaded", w->count, (int)all.count);
        lab_refuse(e, why);
    }
    if (failed) free(w->good.text); /* (what went wrong is told) */
    else w->out->text = w->good.text;
    lab_sources_free(&all);
    return failed ? -1 : 0;
}

static int send_model(work *w, nmzp_error *e) {
    const char *path = w->x->files.args[0], *file = lab_source_file_name(path);
    int was_there;
    lab_upload_expect(w->u, path);
    if (lab_upload_model(w->u, path, w->name, w->x->overwrite, w->c->save, &was_there, e)) return -1;
    snprintf(w->out->name, sizeof w->out->name, "%s", w->name);
    if (was_there) tell(w->out, "%s is on the server already, as the model %s", file, w->name);
    else tell(w->out, "%s is uploaded as the model %s", file, w->name);
    return 0;
}

typedef struct parts {
    nmz_import_file *all;
    int count;
    char at[400]; /* what to import below their folder */
    char hex[MOST_FILES][65];
    long long size[MOST_FILES];
} parts;

static int request_import(work *w, const parts *p, nmzp_val **answer, nmzp_error *e) {
    lab_request r;
    int i;
    lab_request_begin(&r, "models.import", w->v->project);
    nmzp_mw_kstr(&r.w, "name", w->name);
    nmzp_mw_kstr(&r.w, "import", p->at);
    if (w->x->overwrite) nmzp_mw_kbool(&r.w, "overwrite", 1);
    if (w->c->save[0]) nmzp_mw_kstr(&r.w, "save", w->c->save);
    nmzp_mw_key(&r.w, "files");
    nmzp_mw_arr(&r.w);
    for (i = 0; i < p->count; i++) {
        nmzp_mw_map(&r.w);
        nmzp_mw_kstr(&r.w, "path", p->all[i].rel);
        nmzp_mw_kstr(&r.w, "sha256", p->hex[i]);
        nmzp_mw_kint(&r.w, "size", p->size[i]);
        nmzp_mw_end_map(&r.w);
    }
    nmzp_mw_end_arr(&r.w);
    w->v->client.timeout_ms = LAB_WORK_ANSWER_MS;
    return lab_request_send(w->v, &r, answer, e);
}

/* A name in use is said before anything is sent. 0 = it is free. */
static int check_name(work *w, nmzp_error *e) {
    lab_request r;
    char text[200];
    if (w->x->overwrite) return 0;
    lab_request_begin(&r, "models.describe", w->v->project);
    nmzp_mw_kstr(&r.w, "name", w->name);
    snprintf(text, sizeof text, "There is a model %s already", w->name);
    if (!lab_request_send(w->v, &r, NULL, e)) return lab_refuse(e, text);
    return w->v->client.connected ? 0 : -1;
}

static int import_there(work *w, nmzp_error *e) {
    const char *path = w->x->files.args[0];
    parts p = {0};
    nmzp_val *a;
    char dequantised[200];
    int i, failed;
    if (lab_server_can(w->v, "model-import", e)) return -1;
    lab_library_lock();
    failed = nmz_import_files(path, &p.all, &p.count, p.at, sizeof p.at) != NMZ_OK;
    if (failed) lab_refuse(e, nmz_last_error());
    lab_library_unlock();
    if (!failed && p.count > MOST_FILES) failed = lab_refuse(e, "It has more than 16 files");
    if (!failed) failed = check_name(w, e);
    for (i = 0; i < p.count && !failed; i++) lab_upload_expect(w->u, p.all[i].path);
    for (i = 0; i < p.count && !failed; i++)
        failed = lab_upload_part(w->u, p.all[i].path, w->name, p.hex[i], &p.size[i], e);
    if (!failed) failed = lab_upload_tell(w->u, LAB_SENT_ASKING, e) || request_import(w, &p, &a, e);
    free(p.all);
    if (failed) return -1;
    lab_get_text(a, "dequantised", dequantised, sizeof dequantised);
    snprintf(w->out->name, sizeof w->out->name, "%s", w->name);
    tell_import(w->out, path, w->name, lab_get_int(a, "params", 0), lab_get_int(a, "context", 0), dequantised);
    nmzp_val_free(a);
    return 0;
}

static int run_there(const lab_config *c, const lab_chore *x, lab_sent_fn fn, void *user, lab_chored *out, char *err,
                     size_t errn) {
    lab_server *v = malloc(sizeof *v);
    lab_upload u;
    nmzp_error e;
    work w = {0};
    int failed;
    if (!v) {
        snprintf(err, errn, "Out of memory");
        return -1;
    }
    memset(&e, 0, sizeof e);
    lab_server_init(v, c);
    lab_upload_init(&u, v, c, fn, user);
    w.v = v;
    w.u = &u;
    w.c = c;
    w.x = x;
    w.out = out;
    snprintf(w.name, sizeof w.name, "%s", x->name);
    if (!w.name[0] && x->files.count)
        lab_chore_model_name(x->files.args[0], x->kind == LAB_CHORE_IMPORT, w.name, sizeof w.name);
    if (!w.name[0]) lab_name_new_model(w.name, sizeof w.name);
    failed = lab_server_connect(v, &e);
    if (!failed && x->kind == LAB_CHORE_DATASETS) failed = send_datasets(&w, &e);
    else if (!failed) failed = x->kind == LAB_CHORE_MODEL ? send_model(&w, &e) : import_there(&w, &e);
    if (failed) lab_error_text(&e, err, errn);
    lab_upload_free(&u);
    lab_server_close(v);
    free(v);
    return failed ? -1 : 0;
}

/* -------------------------------------------------------- on this computer */

static long long size_of(const char *path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) ? (long long)info.size : 0;
}

/* (a file in the way is refused before the work) */
static int is_in_the_way(const lab_chore *x, char *err, size_t errn) {
    if (x->overwrite || !SDL_GetPathInfo(x->path, NULL)) return 0;
    snprintf(err, errn, "%s is there already", x->path);
    return 1;
}

static int import_here(const lab_chore *x, lab_chored *out, char *err, size_t errn) {
    const char *path = x->files.args[0];
    nmz_import_report report = {0};
    nmz_net *net = NULL;
    int failed;
    if (is_in_the_way(x, err, errn)) return -1;
    lab_library_lock();
    failed = nmz_import_ex(&net, path, NULL, NULL, &report) != NMZ_OK || nmz_net_save(net, x->path) != NMZ_OK;
    if (failed) snprintf(err, errn, "%s", nmz_last_error());
    else
        tell_import(out, path, x->path, (long long)nmz_net_param_count(net), nmz_net_context_length(net),
                    report.dequantised);
    nmz_net_free(net);
    lab_library_unlock();
    return failed ? -1 : 0;
}

static void tell_packed(lab_chored *out, const lab_chore *x, const nmz_table *t) {
    const char *path = x->files.args[0];
    long long from = size_of(path), to = size_of(x->path);
    char names[1200] = "";
    size_t used = 0;
    int c, wide = 0;
    for (c = 0; c < nmz_table_cols(t); c++) {
        if (!nmz_table_col_f64(t, c)) continue;
        if (used < sizeof names) used += (size_t)snprintf(names + used, sizeof names - used, "%s%s", wide ? ", " : "",
                                                          nmz_table_col_name(t, c));
        wide++;
    }
    tell(out, "Packed %s into %s: %d rows x %d columns, %lld -> %lld bytes (%.0f%%)", path, x->path,
         nmz_table_rows(t), nmz_table_cols(t), from, to, from > 0 ? 100.0 * (double)to / (double)from : 0.0);
    if (wide) tell(out, "Columns with 64 bits, which NeuroMZ before 2.0.0 refuses: %s", names);
}

static int pack(const lab_chore *x, lab_chored *out, char *err, size_t errn) {
    nmz_table_opts o = nmz_table_defaults();
    nmz_table *t = NULL;
    int failed;
    if (is_in_the_way(x, err, errn)) return -1;
    if (x->delimiter[0]) o.delimiter = strcmp(x->delimiter, "\\t") ? x->delimiter[0] : '\t';
    lab_library_lock();
    failed = nmz_table_load(&t, x->files.args[0], &o) != NMZ_OK ||
             nmz_table_save_nmzd_f64(t, x->header, x->wide[0] ? x->wide : NULL, x->path) != NMZ_OK;
    nmz_table_free(t);
    t = NULL;
    failed = failed || nmz_table_load(&t, x->path, NULL) != NMZ_OK;
    if (failed) snprintf(err, errn, "%s", nmz_last_error());
    else tell_packed(out, x, t);
    nmz_table_free(t);
    lab_library_unlock();
    return failed ? -1 : 0;
}

int lab_chore_run(const lab_config *c, const lab_chore *x, lab_sent_fn fn, void *user, lab_chored *out, char *err,
                  size_t errn) {
    memset(out, 0, sizeof *out);
    if (!x->files.count) {
        snprintf(err, errn, "There is no file");
        return -1;
    }
    if (x->kind == LAB_CHORE_PACK) return pack(x, out, err, errn);
    if (x->kind == LAB_CHORE_IMPORT && x->is_local) return import_here(x, out, err, errn);
    return run_there(c, x, fn, user, out, err, errn);
}
