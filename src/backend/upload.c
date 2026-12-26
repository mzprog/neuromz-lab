/* upload.c — files of this computer as datasets of a server. A dataset is named after its file and the start of its
 * SHA-256, so the same bytes are sent once. */
#include "upload.h"

#include "platform.h"
#include "sources.h"

#include <SDL3/SDL.h>
#include <neuromz.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PIECE (1 << 16)
#define TRIES 4
#define SHORT_PAUSE_MS 100
#define RATE_AFTER_MS 1000            /* until then the time that is left would be a guess */
#define IMAGES_AT_ONCE 1000           /* in one request, */
#define IMAGE_BYTES_AT_ONCE (32 << 20) /* and their bytes */

void lab_upload_init(lab_upload *u, lab_server *v, const lab_config *c, lab_sent_fn fn, void *user) {
    memset(u, 0, sizeof *u);
    u->v = v;
    u->fn = fn;
    u->user = user;
    u->compress = strcmp(c->compress, "no") != 0;
    u->level = c->compress_level[0] ? atoi(c->compress_level) : NMZP_ZSTD_LEVEL;
    u->sent.left_s = -1;
}

void lab_upload_free(lab_upload *u) {
    size_t i;
    for (i = 0; i < u->name_count; i++) free(u->names[i].file);
    free(u->names);
    u->names = NULL;
    u->name_count = 0;
}

static long long size_of(const char *path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) ? (long long)info.size : 0;
}

void lab_upload_expect(lab_upload *u, const char *path) {
    u->sent.count++;
    u->sent.size += size_of(path);
}

/* ------------------------------------------------------------ how far it is */

int lab_upload_tell(lab_upload *u, lab_sent_state state, nmzp_error *e) {
    lab_sent *s = &u->sent;
    s->state = state;
    s->left_s = -1;
    if (state == LAB_SENT_SENDING && u->moved && u->sending_ms >= RATE_AFTER_MS)
        s->left_s = (double)(s->size - s->done) * ((double)u->sending_ms / 1000.0) / (double)u->moved;
    if (!u->stopped) u->stopped = u->fn(s, u->user) != 0;
    return u->stopped && e ? lab_refuse(e, "Stopped") : u->stopped;
}

static void begin_file(lab_upload *u, const char *path) {
    snprintf(u->sent.file, sizeof u->sent.file, "%s", lab_source_file_name(path));
    u->sent.k++;
    if (u->sent.count < u->sent.k) u->sent.count = u->sent.k;
}

static void end_file(lab_upload *u, long long size) {
    u->before += size;
    u->sent.done = u->before;
    if (u->sent.size < u->before) u->sent.size = u->before;
}

/* ---------------------------------------------------------------- its name */

/* The SHA-256 of a file. 0 = ok; -1 = *e says why not. */
static int hash_of(lab_upload *u, const char *path, char hex[65], long long *size, nmzp_error *e) {
    unsigned char digest[32], *bytes = malloc(PIECE);
    SDL_IOStream *file = SDL_IOFromFile(path, "rb");
    nmzp_sha256 sum;
    size_t n;
    int works;
    *size = 0;
    nmzp_sha256_init(&sum);
    while (file && bytes && !u->stopped && (n = SDL_ReadIO(file, bytes, PIECE)) > 0) {
        nmzp_sha256_update(&sum, bytes, n);
        *size += (long long)n;
        lab_upload_tell(u, LAB_SENT_READING, NULL);
    }
    works = file && bytes && !u->stopped && SDL_GetIOStatus(file) == SDL_IO_STATUS_EOF;
    nmzp_sha256_final(&sum, digest);
    nmzp_hex(digest, sizeof digest, hex);
    if (file) SDL_CloseIO(file);
    free(bytes);
    if (works) return 0;
    if (u->stopped) return lab_refuse(e, "Stopped");
    snprintf(e->message, sizeof e->message, "%s cannot be read", path);
    e->code = 0;
    return -1;
}

/* the name that the neuromz program gives a file on the server: its own, and the start of its SHA-256 */
static void name_dataset(const char *path, const char *hex, char *out, size_t n) {
    char base[33];
    const char *from = lab_source_file_name(path);
    size_t i;
    for (i = 0; from[i] && i + 1 < sizeof base; i++)
        base[i] = strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", from[i]) ? from[i] : '-';
    base[i] = '\0';
    snprintf(out, n, "%s-%.10s", i && base[0] != '-' ? base : "data", hex);
}

/* (without memory for it, a message has the dataset's name) */
static void remember(lab_upload *u, const char *name, const char *file) {
    lab_sent_name *all = realloc(u->names, (u->name_count + 1) * sizeof *all);
    if (!all) return;
    u->names = all;
    all += u->name_count;
    snprintf(all->name, sizeof all->name, "%s", name);
    if (lab_copy_text(&all->file, file) && all->file) u->name_count++;
}

void lab_upload_name_files(const lab_upload *u, char *text, size_t n) {
    char out[1600];
    const char *at = text;
    size_t used = 0, i;
    while (*at && used + 1 < sizeof out) {
        const lab_sent_name *found = NULL;
        for (i = 0; i < u->name_count; i++)
            if (!strncmp(at, u->names[i].name, strlen(u->names[i].name))) found = &u->names[i];
        if (found) {
            snprintf(out + used, sizeof out - used, "%s", found->file);
            used += strlen(out + used);
            at += strlen(found->name);
        } else out[used++] = *at++;
    }
    out[used] = '\0';
    snprintf(text, n, "%s", out);
}

/* ------------------------------------------------------------- one that is there */

/* The server has these bytes as a dataset of this format; its name may be another one. 1 = yes; 0 = no; -1 = *e says
 * why that is not known. */
static int find_dataset(lab_server *v, const char *format, const char *labels, const char *hex, char *name, size_t n,
                        nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    const nmzp_val *items;
    char sha256[65], text[200], with[200];
    size_t i;
    int found;
    lab_request_begin(&r, "datasets.describe", v->project);
    nmzp_mw_kstr(&r.w, "name", name);
    if (lab_request_send(v, &r, &a, e)) {
        if (!v->client.connected) return -1;
    } else {
        lab_get_text(a, "sha256", sha256, sizeof sha256);
        nmzp_val_free(a);
        if (!strcmp(sha256, hex)) return 1;
    }
    if (!nmzp_client_has(&v->client, "storage")) return 0;
    lab_request_begin(&r, "datasets.list", v->project);
    nmzp_mw_kstr(&r.w, "sha256", hex);
    if (lab_request_send(v, &r, &a, e)) return v->client.connected ? 0 : -1;
    items = nmzp_get(a, "items");
    for (i = 0, found = 0; items && i < items->n && !found; i++) {
        lab_get_text(items->items[i], "format", text, sizeof text);
        lab_get_text(items->items[i], "labels", with, sizeof with);
        found = !strcmp(text, format) && !strcmp(with, labels ? labels : "");
        if (found) lab_get_text(items->items[i], "name", name, n);
    }
    nmzp_val_free(a);
    return found;
}

/* ---------------------------------------------------------------- sending */

typedef struct piece {
    lab_upload *u;
    SDL_IOStream *file;
    long long left;            /* a file that has grown is sent as it was */
    unsigned long long before; /* when the last one was read */
} piece;

/* When the user stops it, the connection goes, as when `neuromz` is interrupted: then the server keeps what it got.
 * (Else the protocol library tells the server that the upload is given up, and the server deletes all of it.) */
static long read_piece(void *user, void *out, size_t max) {
    piece *p = user;
    unsigned long long now = SDL_GetTicks();
    size_t n;
    p->u->sending_ms += now - p->before;
    p->before = now;
    if ((long long)max > p->left) max = (size_t)p->left;
    n = SDL_ReadIO(p->file, out, max);
    if (!n) return -1;
    p->left -= (long long)n;
    p->u->moved += (long long)n;
    p->u->sent.done += (long long)n;
    if (!lab_upload_tell(p->u, LAB_SENT_SENDING, NULL)) return (long)n;
    lab_server_close(p->u->v);
    return -1;
}

/* Open a file of this size to send it from here on. 0 = ok; -1 = *e says why not. */
static int open_file(lab_upload *u, piece *p, const char *path, long long size, long long offset, nmzp_error *e) {
    memset(p, 0, sizeof *p);
    p->u = u;
    p->left = size - offset;
    p->before = SDL_GetTicks();
    p->file = SDL_IOFromFile(path, "rb");
    u->sent.done = u->before + offset;
    if (p->file && SDL_SeekIO(p->file, offset, SDL_IO_SEEK_SET) >= 0) return 0;
    if (p->file) SDL_CloseIO(p->file);
    return lab_refuse(e, "The file cannot be read");
}

typedef struct dataset {
    const char *path, *format, *labels, *name;
    char hex[65];
    long long size;
} dataset;

static int send_from(lab_upload *u, const dataset *d, long long offset, int resumes, nmzp_error *e) {
    lab_request r;
    piece p;
    int failed;
    if (open_file(u, &p, d->path, d->size, offset, e)) return -1;
    lab_request_begin(&r, "datasets.upload", u->v->project);
    nmzp_mw_kstr(&r.w, "name", d->name);
    nmzp_mw_kstr(&r.w, "format", d->format);
    if (d->labels) nmzp_mw_kstr(&r.w, "labels", d->labels);
    nmzp_mw_kbool(&r.w, "overwrite", 1);
    if (resumes) {
        nmzp_mw_kbool(&r.w, "resume", 1);
        nmzp_mw_kint(&r.w, "offset", offset);
    }
    nmzp_mw_kstr(&r.w, "sha256", d->hex);
    if (u->compress) nmzp_mw_kstr(&r.w, "encoding", "zstd");
    failed = lab_request_stream(u->v, &r, d->size, p.left, u->compress ? u->level : 0, read_piece, &p, e);
    SDL_CloseIO(p.file);
    return failed;
}

/* what the server kept of an upload that broke off */
static long long offset_of(lab_upload *u, const dataset *d) {
    lab_request r;
    nmzp_val *a;
    nmzp_error e;
    long long offset;
    lab_request_begin(&r, "datasets.upload_offset", u->v->project);
    nmzp_mw_kstr(&r.w, "name", d->name);
    nmzp_mw_kint(&r.w, "size", d->size);
    nmzp_mw_kstr(&r.w, "sha256", d->hex);
    if (lab_request_send(u->v, &r, &a, &e)) return 0;
    offset = lab_get_int(a, "offset", 0);
    nmzp_val_free(a);
    return offset < 0 || offset > d->size ? 0 : offset;
}

/* The server does not take the compressed stream: these bytes go as they are. */
static int is_about_compression(const nmzp_error *e) {
    return (!strcmp(e->name, "payload_too_large") && strstr(e->message, "window")) ||
           (!strcmp(e->name, "bad_request") && strstr(e->message, "uncompressed"));
}

/* wait before the next try; 1 = it shall stop */
static int pause_or_stop(lab_upload *u, int ms, nmzp_error *e) {
    for (; ms > 0; ms -= SHORT_PAUSE_MS) {
        if (lab_upload_tell(u, LAB_SENT_SENDING, e)) return 1;
        SDL_Delay(SHORT_PAUSE_MS);
    }
    return 0;
}

static const int pauses_ms[TRIES - 1] = {2000, 5000, 10000};

static int send_dataset(lab_upload *u, const dataset *d, nmzp_error *e) {
    int resumes = nmzp_client_has(&u->v->client, "upload-resume"), tries = 0, was_compressed = u->compress;
    u->compress = u->compress && nmzp_client_has(&u->v->client, "upload-zstd");
    for (;;) {
        int failed = send_from(u, d, resumes ? offset_of(u, d) : 0, resumes, e);
        if (failed && u->stopped) return lab_refuse(e, "Stopped");
        if (failed && u->compress && is_about_compression(e)) {
            u->compress = was_compressed = 0;
            continue;
        }
        if (!failed) u->compress = was_compressed;
        if (!failed || u->v->client.connected || e->code > 0 || !resumes || tries == TRIES - 1) return failed;
        if (pause_or_stop(u, pauses_ms[tries++], e)) return -1;
    }
}

/* a file whose dataset gets the name of another one: `as` */
static int bring(lab_upload *u, const char *path, const char *as, const char *format, const char *labels, char *name,
                 size_t n, nmzp_error *e) {
    dataset d = {0};
    int found;
    d.path = path;
    d.format = format;
    d.labels = labels;
    d.name = name;
    if (hash_of(u, path, d.hex, &d.size, e)) return -1;
    name_dataset(as, d.hex, name, n);
    found = find_dataset(u->v, format, labels, d.hex, name, n, e);
    if (found >= 0) remember(u, name, as);
    if (!found) found = send_dataset(u, &d, e) ? -1 : 1;
    if (found < 0) return -1;
    end_file(u, d.size);
    return 0;
}

int lab_upload_file(lab_upload *u, const char *path, const char *format, const char *labels, char *name, size_t n,
                    nmzp_error *e) {
    begin_file(u, path);
    return bring(u, path, path, format, labels, name, n, e);
}

/* ---------------------------------------------------------------- models */

/* The server has a model of this name (1; *same: it is just this file), or not (0); -1 = *e: that is not known. */
static int find_model(lab_server *v, const char *name, const char *hex, int *same, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    char sha256[65];
    lab_request_begin(&r, "models.describe", v->project);
    nmzp_mw_kstr(&r.w, "name", name);
    if (lab_request_send(v, &r, &a, e)) return v->client.connected ? 0 : -1;
    lab_get_text(a, "upload_sha256", sha256, sizeof sha256);
    nmzp_val_free(a);
    *same = !strcmp(sha256, hex);
    return 1;
}

int lab_upload_model(lab_upload *u, const char *path, const char *name, int overwrite, const char *save,
                     int *was_there, nmzp_error *e) {
    char hex[65], text[200];
    long long size;
    lab_request r;
    piece p;
    int found, failed;
    *was_there = 0;
    begin_file(u, path);
    if (hash_of(u, path, hex, &size, e) || lab_server_connect(u->v, e)) return -1;
    found = find_model(u->v, name, hex, was_there, e);
    if (found < 0) return -1;
    if (!found || !*was_there) {
        *was_there = 0;
        snprintf(text, sizeof text, "There is a model %s already", name);
        if (found && !overwrite) return lab_refuse(e, text);
        if (open_file(u, &p, path, size, 0, e)) return -1;
        lab_request_begin(&r, "models.upload", u->v->project);
        nmzp_mw_kstr(&r.w, "name", name);
        nmzp_mw_kstr(&r.w, "save", save[0] ? save : "server");
        nmzp_mw_kbool(&r.w, "overwrite", overwrite);
        failed = lab_request_stream(u->v, &r, size, size, 0, read_piece, &p, e);
        SDL_CloseIO(p.file);
        if (failed) return u->stopped ? lab_refuse(e, "Stopped") : -1;
    }
    end_file(u, size);
    return 0;
}

/* how much of it the server holds; -1 = *e says why that is not known */
static long long held_part(lab_upload *u, const char *name, const char *hex, long long size, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    long long offset;
    lab_request_begin(&r, "models.import_offset", u->v->project);
    nmzp_mw_kstr(&r.w, "name", name);
    nmzp_mw_kint(&r.w, "size", size);
    nmzp_mw_kstr(&r.w, "sha256", hex);
    if (lab_request_send(u->v, &r, &a, e)) return -1;
    offset = lab_get_int(a, "offset", 0);
    nmzp_val_free(a);
    return offset < 0 || offset > size ? 0 : offset;
}

int lab_upload_part(lab_upload *u, const char *path, const char *name, char hex[65], long long *size, nmzp_error *e) {
    int tries = 0;
    begin_file(u, path);
    if (hash_of(u, path, hex, size, e)) return -1;
    for (;;) {
        long long offset = held_part(u, name, hex, *size, e);
        int failed = offset < 0;
        lab_request r;
        piece p;
        if (!failed && offset < *size) {
            if (open_file(u, &p, path, *size, offset, e)) return -1;
            lab_request_begin(&r, "models.import_upload", u->v->project);
            nmzp_mw_kstr(&r.w, "name", name);
            nmzp_mw_kstr(&r.w, "sha256", hex);
            nmzp_mw_kint(&r.w, "offset", offset);
            failed = lab_request_stream(u->v, &r, *size, *size - offset, 0, read_piece, &p, e);
            SDL_CloseIO(p.file);
        }
        if (failed && u->stopped) return lab_refuse(e, "Stopped");
        if (!failed) end_file(u, *size);
        if (!failed || u->v->client.connected || e->code > 0 || tries == TRIES - 1) return failed ? -1 : 0;
        if (pause_or_stop(u, pauses_ms[tries++], e)) return -1;
    }
}

/* ------------------------------------------------------------ images */

typedef struct image {
    char hex[65];
    char *path;
    long long size;
} image;

static int by_hash(const void *a, const void *b) { return strcmp(((const image *)a)->hex, ((const image *)b)->hex); }

static void begin_images(lab_server *v, lab_request *r, const char *op, const image *all, size_t count) {
    size_t i;
    lab_request_begin(r, op, v->project);
    nmzp_mw_key(&r->w, "hashes");
    nmzp_mw_arr(&r->w);
    for (i = 0; i < count; i++) nmzp_mw_str(&r->w, all[i].hex);
    nmzp_mw_end_arr(&r->w);
}

/* Send these, one after the other in one request. */
static int send_images(lab_upload *u, const image *all, size_t count, nmzp_error *e) {
    lab_request r;
    nmzp_buf data;
    size_t i;
    int failed = 0;
    nmzp_buf_init(&data);
    for (i = 0; i < count && !failed; i++) {
        size_t size = 0;
        void *bytes = SDL_LoadFile(all[i].path, &size);
        failed = !bytes || (long long)size != all[i].size || nmzp_buf_add(&data, bytes, size);
        SDL_free(bytes);
        if (failed) snprintf(e->message, sizeof e->message, "%s has changed while it was sent", all[i].path);
    }
    if (failed) e->code = 0;
    if (!failed) {
        begin_images(u->v, &r, "images.upload", all, count);
        nmzp_mw_key(&r.w, "sizes");
        nmzp_mw_arr(&r.w);
        for (i = 0; i < count; i++) nmzp_mw_int(&r.w, all[i].size);
        nmzp_mw_end_arr(&r.w);
        failed = lab_request_upload(u->v, &r, data.data, data.len, e);
        u->sent.done = u->before += (long long)data.len;
        if (!failed) failed = lab_upload_tell(u, LAB_SENT_SENDING, e);
    }
    nmzp_buf_free(&data);
    return failed ? -1 : 0;
}

/* Of these images keep at the start those that the server does not have. Returns how many; -1 = *e says why not. */
static long keep_missing(lab_upload *u, image *all, size_t count, nmzp_error *e) {
    lab_request r;
    nmzp_val *a;
    const nmzp_val *missing;
    size_t i, k;
    long kept = 0;
    begin_images(u->v, &r, "images.missing", all, count);
    if (lab_request_send(u->v, &r, &a, e)) return -1;
    missing = nmzp_get(a, "missing");
    for (i = 0; i < count; i++) {
        for (k = 0; missing && k < missing->n; k++)
            if (nmzp_str(missing->items[k]) && !strcmp(nmzp_str(missing->items[k]), all[i].hex)) break;
        if (missing && k < missing->n) all[kept++] = all[i];
    }
    nmzp_val_free(a);
    return kept;
}

/* all that the server lacks; `all` is sorted, each of them there once */
static int bring_images(lab_upload *u, image *all, size_t count, nmzp_error *e) {
    size_t from, i, n;
    for (from = 0; from < count; from += IMAGES_AT_ONCE) {
        size_t some = count - from < IMAGES_AT_ONCE ? count - from : IMAGES_AT_ONCE;
        long missing = keep_missing(u, all + from, some, e);
        if (missing < 0) return -1;
        for (i = 0; i < (size_t)missing; i++) u->sent.size += all[from + i].size;
        for (i = 0; i < (size_t)missing; i += n) {
            long long bytes = all[from + i].size;
            for (n = 1; i + n < (size_t)missing && bytes + all[from + i + n].size <= IMAGE_BYTES_AT_ONCE; n++)
                bytes += all[from + i + n].size;
            if (send_images(u, all + from + i, n, e)) return -1;
        }
    }
    return 0;
}

/* the image of a row of the CSV */
static int read_image(lab_upload *u, const char *csv, size_t row, const char *value, image *x, nmzp_error *e) {
    char path[1100];
    size_t size = 0;
    void *bytes = NULL;
    if (nmz_image_path(csv, value, path, sizeof path) != NMZ_OK) {
        snprintf(e->message, sizeof e->message, "%s, row %d: %s", csv, (int)row + 1, nmz_last_error());
    } else if ((bytes = SDL_LoadFile(path, &size)) == NULL) {
        snprintf(e->message, sizeof e->message, "%.400s, row %d: the image %.400s cannot be read", csv,
                 (int)row + 1, path);
    } else {
        nmzp_sha256_hex(bytes, size, x->hex);
        x->size = (long long)size;
        SDL_free(bytes);
        if (!lab_copy_text(&x->path, path)) return lab_no_memory(e);
        return lab_upload_tell(u, LAB_SENT_READING, e) ? -1 : 0;
    }
    e->code = 0;
    return -1;
}

/* the CSV with the images named by their SHA-256, as a temporary file */
static int name_images(const char *csv, const image *all, size_t count, char *path, size_t n, nmzp_error *e) {
    char (*names)[72] = calloc(count + 1, sizeof *names), *text = NULL;
    const char **values = calloc(count + 1, sizeof *values);
    size_t i, size;
    int failed = !names || !values;
    for (i = 0; !failed && i < count; i++) {
        snprintf(names[i], sizeof names[i], "sha256:%s", all[i].hex);
        values[i] = names[i];
    }
    if (failed) lab_no_memory(e);
    else if (nmz_csv_replace_column(csv, "image", values, &text, &size) != NMZ_OK)
        failed = lab_refuse(e, nmz_last_error());
    else if (lab_platform_temporary_file(text, size, path, n))
        failed = lab_refuse(e, "A temporary file is needed for the CSV, and cannot be written");
    free(text);
    free(values);
    free(names);
    return failed ? -1 : 0;
}

int lab_upload_images(lab_upload *u, const char *path, char *name, size_t n, nmzp_error *e) {
    char **values = NULL, named[1100];
    image *all, *once;
    size_t count = 0, i, unique = 0;
    int failed;
    begin_file(u, path);
    if (lab_server_can(u->v, "image-text", e)) return -1;
    if (nmz_csv_column(path, "image", &values, &count) != NMZ_OK) return lab_refuse(e, nmz_last_error());
    all = calloc(count + 1, sizeof *all);
    once = calloc(count + 1, sizeof *once);
    failed = !all || !once ? lab_no_memory(e) : 0;
    for (i = 0; !failed && i < count; i++) failed = read_image(u, path, i, values[i], &all[i], e);
    if (!failed) {
        memcpy(once, all, count * sizeof *all);
        qsort(once, count, sizeof *once, by_hash);
        for (i = 0; i < count; i++)
            if (!unique || strcmp(once[unique - 1].hex, once[i].hex)) once[unique++] = once[i];
        failed = bring_images(u, once, unique, e) || name_images(path, all, count, named, sizeof named, e);
        if (!failed) {
            failed = bring(u, named, path, "csv", NULL, name, n, e);
            SDL_RemovePath(named);
        }
    }
    for (i = 0; all && i < count; i++) free(all[i].path);
    free(all);
    free(once);
    nmz_strings_free(values, count);
    return failed ? -1 : 0;
}
