/* download.c — a server's model, or the output of a job, into a file of this computer, as the neuromz program's
 * `save` and `jobs output --out` do it. */
#include "download.h"

#include "server.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TRIES 4          /* when the connection breaks */
#define PAUSE_MS 2000    /* before the second try; then longer */
#define SHORT_PAUSE_MS 50 /* it looks as often whether it shall stop */

typedef struct running {
    const lab_download *d;
    char part[1100];
    SDL_IOStream *file;  /* the part */
    nmzp_val *head;      /* the answer's: the file's size and SHA-256 */
    long long have;      /* how much of it is there */
    lab_download_fn fn;
    void *user;
    int stopped, disk_failed;
} running;

static long long size_at_head(const running *r) { return lab_get_int(r->head, "size", 0); }

static int write_part(void *user, const void *p, size_t n) {
    running *r = user;
    r->disk_failed = SDL_WriteIO(r->file, p, n) != n;
    r->have += (long long)n;
    r->stopped = r->fn(r->have, size_at_head(r), r->user) != 0;
    return r->disk_failed || r->stopped;
}

static long long size_of(const char *path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE ? (long long)info.size : 0;
}

/* the SHA-256 of a file; "" when it cannot be read */
static void hash_file(const char *path, char hex[65]) {
    static const size_t piece = 1 << 16;
    unsigned char digest[32], *bytes = malloc(piece);
    SDL_IOStream *file = SDL_IOFromFile(path, "rb");
    nmzp_sha256 sum;
    size_t n;
    hex[0] = '\0';
    nmzp_sha256_init(&sum);
    while (file && bytes && (n = SDL_ReadIO(file, bytes, piece)) > 0) nmzp_sha256_update(&sum, bytes, n);
    if (file && bytes && SDL_GetIOStatus(file) == SDL_IO_STATUS_EOF) {
        nmzp_sha256_final(&sum, digest);
        nmzp_hex(digest, sizeof digest, hex);
    }
    if (file) SDL_CloseIO(file);
    free(bytes);
}

/* the part is the file that the server described */
static int is_whole(const running *r) {
    char hex[65];
    const char *want = nmzp_get_str(r->head, "sha256");
    if (size_of(r->part) != size_at_head(r)) return 0;
    hash_file(r->part, hex);
    return want && !strcmp(hex, want);
}

/* ask for what the part does not have yet; 0 = all came */
static int fetch(lab_server *v, running *r, nmzp_error *e) {
    lab_request q;
    int failed;
    r->have = nmzp_client_has(&v->client, "download-resume") ? size_of(r->part) : 0;
    r->file = SDL_IOFromFile(r->part, r->have ? "ab" : "wb");
    if (!r->file) {
        r->disk_failed = 1;
        return -1;
    }
    nmzp_val_free(r->head);
    r->head = NULL;
    lab_request_begin(&q, r->d->is_output ? "jobs.output" : "models.download", r->d->is_output ? "" : v->project);
    nmzp_mw_kstr(&q.w, r->d->is_output ? "id" : "name", r->d->name);
    if (r->d->without_optimizer) nmzp_mw_kbool(&q.w, "optimizer", 0);
    if (r->have) nmzp_mw_kint(&q.w, "offset", r->have);
    failed = lab_request_download(v, &q, &r->head, write_part, r, e);
    if (!SDL_CloseIO(r->file)) r->disk_failed = 1;
    return failed || r->disk_failed ? -1 : 0;
}

/* wait before the next try; 1 = it shall stop */
static int pause_or_stop(running *r, int ms) {
    for (; ms > 0 && !r->stopped; ms -= SHORT_PAUSE_MS) {
        SDL_Delay(SHORT_PAUSE_MS);
        r->stopped = r->fn(r->have, size_at_head(r), r->user) != 0;
    }
    return r->stopped;
}

/* a part that is longer than the file: it is of another file */
static int is_wrong_offset(const running *r, const nmzp_error *e) {
    return r->have && e->code == NMZP_E_BAD_REQUEST && strstr(e->message, "offset");
}

/* Get all of it into the part. 0 = ok; -1 = err says why not. */
static int fetch_all(lab_server *v, running *r, char *err, size_t errn) {
    int tries = 1, again = 0; /* again: from the start, once, after a part of another file */
    nmzp_error e;
    if (lab_server_connect(v, &e)) {
        lab_error_text(&e, err, errn);
        return -1;
    }
    for (;;) {
        int failed = fetch(v, r, &e);
        if (!failed && is_whole(r)) return 0;
        if (r->stopped) snprintf(err, errn, "Stopped");
        else if (r->disk_failed) snprintf(err, errn, "%s cannot be written", r->part);
        else if (failed) lab_error_text(&e, err, errn);
        else snprintf(err, errn, "What came is not the file that the server described: download it again");
        if (r->stopped || r->disk_failed) return -1;
        if (!failed || is_wrong_offset(r, &e)) {
            if (again++) return -1;
            SDL_RemovePath(r->part);
        } else if (v->client.connected || e.code > 0 || tries++ == TRIES || pause_or_stop(r, PAUSE_MS * (tries - 1))) {
            return -1;
        }
    }
}

int lab_download_run(const lab_config *c, const lab_download *d, lab_download_fn fn, void *user, char *err,
                     size_t errn) {
    lab_server *v = malloc(sizeof *v);
    running r = {0};
    int failed;
    if (!v) {
        snprintf(err, errn, "out of memory");
        return -1;
    }
    r.d = d;
    r.fn = fn;
    r.user = user;
    snprintf(r.part, sizeof r.part, "%s.part", d->path);
    lab_server_init(v, c);
    failed = fetch_all(v, &r, err, errn);
    lab_server_close(v);
    nmzp_val_free(r.head);
    free(v);
    if (!failed && !SDL_RenamePath(r.part, d->path)) {
        snprintf(err, errn, "%s cannot be written", d->path);
        failed = 1;
    }
    return failed ? -1 : 0;
}
