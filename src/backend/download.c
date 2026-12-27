/* download.c — a server's model, or the output of a job, into a file of this computer: the neuromz program's `save`
 * and `jobs output --out`, run by its command layer (into PATH.part, checked, then PATH is replaced; what a download
 * that broke off or was stopped wrote stays there, and the next one goes on from it). */
#include "download.h"

#include "layer.h"

#include <stdio.h>
#include <string.h>

typedef struct running {
    lab_download_fn fn;
    void *user;
    int stopped;
} running;

static void on_bytes(const nmzc_progress *p, void *user) {
    running *r = user;
    if (p->what == NMZC_PROGRESS_BYTES && p->transfer == NMZC_TRANSFER_RECEIVING)
        r->stopped |= r->fn(p->done, p->size, r->user) != 0;
}

static int is_stopped(void *user) { return ((running *)user)->stopped; }

int lab_download_run(const lab_config *c, const lab_download *d, lab_download_fn fn, void *user, char *err,
                     size_t errn) {
    lab_login l = {c->profile, c->password, NULL};
    const char *words[6];
    running r = {fn, user, 0};
    lab_layer_calls calls = {0};
    lab_layer_ran ran;
    int n = 0, failed;
    calls.user = &r;
    calls.progress = on_bytes;
    calls.stop = is_stopped;
    if (d->is_output) {
        words[n++] = "jobs", words[n++] = "output", words[n++] = d->name, words[n++] = "--out", words[n++] = d->path;
        failed = lab_layer_run_words(&l, "", "", n, words, &calls, &ran);
    } else {
        words[n++] = "save", words[n++] = d->path;
        if (d->without_optimizer) words[n++] = "--no-optimizer";
        failed = lab_layer_run_words(&l, c->project, d->name, n, words, &calls, &ran);
    }
    if (failed) snprintf(err, errn, "%s", ran.error);
    lab_layer_ran_free(&ran);
    return failed ? -1 : 0;
}
