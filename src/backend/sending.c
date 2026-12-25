/* sending.c — what a request has of the data: its files, sent before it, and which part of them is read and how. */
#include "sending.h"

#include <stdio.h>
#include <string.h>

int lab_check_order(lab_server *v, const lab_order *o, const lab_traits *t, nmzp_error *e) {
    const nmz_window_opts *w = &o->window;
    const struct {
        int needed;
        const char *capability;
    } needs[] = {
        {o->inputs || o->targets, "data-columns"},
        {o->windowed, "data-windows"},
        {o->windowed && (w->has_range || w->scale_only || w->target_modes || w->rows), "data-windows-2"},
        {o->val_rows != NULL, "val-window-rows"},
        {o->resize, "image-text"},
        {o->noise > 0, "image-output"},
        {t->is_diffusion, "diffusion"},
        {o->batch != NULL, "batches"},
        {o->tag_count > 0, "job-tags"},
    };
    size_t i;
    for (i = 0; i < sizeof needs / sizeof needs[0]; i++)
        if (needs[i].needed && lab_server_can(v, needs[i].capability, e)) return -1;
    return 0;
}

/* -------------------------------------------------------------- the files */

/* What the program sends for one: a file, two of them, or a name that the server knows. */
int lab_send_data(lab_upload *u, const lab_traits *t, const char *spec, int validates, char *name, size_t n,
                  nmzp_error *e) {
    lab_server *v = u->v;
    int is_csv = lab_source_is_csv(spec), version;
    if (lab_source_kind_of(spec) == LAB_SOURCE_IDX) {
        char images[1024], labels[1024], with[200];
        if (lab_source_idx(spec, validates, images, labels, sizeof images, e->message, sizeof e->message)) {
            e->code = 0;
            return -1;
        }
        return lab_upload_file(u, labels, "idx-labels", NULL, with, sizeof with, e) ||
                       lab_upload_file(u, images, "idx-images", with, name, n, e)
                   ? -1
                   : 0;
    }
    if (!lab_source_is_file(spec)) {
        lab_request r;
        nmzp_val *a;
        lab_request_begin(&r, "datasets.describe", v->project);
        nmzp_mw_kstr(&r.w, "name", spec);
        snprintf(name, n, "%s", spec);
        if (!lab_request_send(v, &r, &a, e)) {
            nmzp_val_free(a);
            return 0;
        }
        return v->client.connected
                   ? lab_refuse(e, "There is no such file here, and no dataset of that name on the server")
                   : -1;
    }
    if (t->reads_images && is_csv) return lab_upload_images(u, spec, name, n, e);
    version = lab_source_nmzd(spec);
    if (version > 1 && lab_server_can(v, "nmzd-f64", e)) return -1;
    return lab_upload_file(u, spec, t->is_sequence && !is_csv ? "text" : version ? "nmzd" : "csv", NULL, name, n, e);
}

void lab_expect_data(lab_upload *u, const char *spec, int validates) {
    char images[1024], labels[1024], ignored[64];
    if (lab_source_kind_of(spec) == LAB_SOURCE_IDX) {
        if (lab_source_idx(spec, validates, images, labels, sizeof images, ignored, sizeof ignored)) return;
        lab_upload_expect(u, labels);
        lab_upload_expect(u, images);
    } else if (lab_source_is_file(spec)) lab_upload_expect(u, spec);
}

/* ------------------------------------------------------------ the request */

static void put_window(nmzp_mw *w, const lab_order *o) {
    static const char *const modes[] = {"none", "same", "diff"};
    const nmz_window_opts *x = &o->window;
    nmzp_mw_key(w, "window");
    nmzp_mw_map(w);
    nmzp_mw_kint(w, "size", x->window);
    nmzp_mw_kint(w, "stride", x->stride);
    nmzp_mw_kint(w, "horizon", x->horizon);
    nmzp_mw_kstr(w, "scale", nmz_wscale_name(x->scale));
    if (x->scale_columns) nmzp_mw_kstr(w, "scale_columns", x->scale_columns);
    if (x->scale_ref) nmzp_mw_kstr(w, "scale_ref", x->scale_ref);
    nmzp_mw_kstr(w, "scale_targets", x->target_modes ? x->target_modes : modes[x->scale_targets]);
    if (x->series) nmzp_mw_kstr(w, "series", x->series);
    if (x->has_range) {
        nmzp_mw_key(w, "scale_range");
        nmzp_mw_arr(w);
        nmzp_mw_float(w, x->range_lo);
        nmzp_mw_float(w, x->range_hi);
        nmzp_mw_end_arr(w);
    }
    if (x->scale_only) nmzp_mw_kstr(w, "scale_only", x->scale_only);
    if (x->rows) nmzp_mw_kstr(w, "rows", x->rows);
    if (o->val_rows) nmzp_mw_kstr(w, "val_rows", o->val_rows);
    nmzp_mw_end_map(w);
}

void lab_put_selection(nmzp_mw *w, const lab_order *o, int is_diffusion) {
    if (o->inputs) nmzp_mw_kstr(w, "inputs", o->inputs);
    if (o->targets) nmzp_mw_kstr(w, "targets", o->targets);
    if (o->resize) nmzp_mw_kbool(w, "resize", 1);
    if (o->noise > 0) nmzp_mw_kfloat(w, "noise", o->noise);
    if (o->noise > 0 || is_diffusion) nmzp_mw_kint(w, "noise_seed", o->has_seed ? (long long)o->seed : 1);
    if (o->windowed) put_window(w, o);
}

void lab_put_driver(nmzp_mw *w, const lab_server *v, const lab_config *c, const lab_order *o) {
    const char *driver = o->gpu_driver ? o->gpu_driver : c->gpu_driver;
    if (driver[0] && nmzp_client_has(&v->client, "gpu-driver")) nmzp_mw_kstr(w, "gpu_driver", driver);
}

void lab_put_device(nmzp_mw *w, const lab_server *v, const lab_config *c, const lab_order *o) {
    if (o->device) nmzp_mw_kstr(w, "device", o->device);
    lab_put_driver(w, v, c, o);
}

void lab_put_queue(nmzp_mw *w, const lab_order *o) {
    int i;
    if (o->batch) nmzp_mw_kstr(w, "batch", o->batch);
    if (!o->tag_count) return;
    nmzp_mw_key(w, "tags");
    nmzp_mw_arr(w);
    for (i = 0; i < o->tag_count; i++) nmzp_mw_str(w, o->tags[i]);
    nmzp_mw_end_arr(w);
}
