/* submit.c — a training that a server does: the files that it needs, and then the request of the neuromz program. */
#include "submit.h"

#include "order.h"
#include "server.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct names {
    char (*all)[200]; /* of the datasets: the data, the validation, and what the normalization is fitted on */
    size_t count;
} names;

typedef struct submission {
    lab_server *v;
    const lab_config *c;
    const lab_training *t;
    const lab_order *o;
    lab_upload *u;
    names data;
    int cuts; /* the server cuts data that is too large for one job */
} submission;

/* --------------------------------------------------- what the server can */

static int is_curriculum(const lab_order *o) { return o->shuffle_files_from > 0; }

static int is_new_window(const lab_order *o) {
    return o->windowed && (o->window.has_range || o->window.scale_only || o->window.target_modes || o->window.rows);
}

/* An older server does not know all of this. 0 = this one does. */
static int check_server(const submission *s, nmzp_error *e) {
    const lab_order *o = s->o;
    const struct {
        int needed;
        const char *capability;
    } needs[] = {
        {o->checkpoint_epochs >= 0, "job-metrics"},
        {o->checkpoint_minutes >= 0, "checkpoint-minutes"},
        {o->as != NULL, "train-updates"},
        {o->label != NULL, "model-versions"},
        {o->stages, "train-plans"},
        {o->sample != NULL, "train-sample"},
        {o->data.count > 1 || o->shuffle_files || o->normalize_from || o->normalize_groups, "train-datasets"},
        {is_curriculum(o), "train-curriculum"},
        {o->validation.count > 1, "train-validations"},
        {o->inputs || o->targets, "data-columns"},
        {o->windowed, "data-windows"},
        {is_new_window(o), "data-windows-2"},
        {o->val_rows != NULL, "val-window-rows"},
        {o->resize, "image-text"},
        {o->noise > 0, "image-output"},
        {s->t->traits.is_diffusion, "diffusion"},
        {o->batch != NULL, "batches"},
        {o->tag_count > 0, "job-tags"},
    };
    size_t i;
    for (i = 0; i < sizeof needs / sizeof needs[0]; i++)
        if (needs[i].needed && lab_server_can(s->v, needs[i].capability, e)) return -1;
    return 0;
}

/* --------------------------------------------------------------- the data */

/* What the program sends for one: a file, two of them, or a name that the server knows. */
static int bring(submission *s, const char *spec, char *name, size_t n, nmzp_error *e) {
    const lab_traits *t = &s->t->traits;
    int is_csv = lab_source_is_csv(spec), version;
    if (lab_source_kind_of(spec) == LAB_SOURCE_IDX) {
        char images[1024], labels[1024], with[200];
        if (lab_source_idx(spec, 0, images, labels, sizeof images, e->message, sizeof e->message)) {
            e->code = 0;
            return -1;
        }
        return lab_upload_file(s->u, labels, "idx-labels", NULL, with, sizeof with, e) ||
                       lab_upload_file(s->u, images, "idx-images", with, name, n, e)
                   ? -1
                   : 0;
    }
    if (!lab_source_is_file(spec)) {
        lab_request r;
        nmzp_val *a;
        lab_request_begin(&r, "datasets.describe", s->v->project);
        nmzp_mw_kstr(&r.w, "name", spec);
        snprintf(name, n, "%s", spec);
        if (!lab_request_send(s->v, &r, &a, e)) {
            nmzp_val_free(a);
            return 0;
        }
        return s->v->client.connected
                   ? lab_refuse(e, "There is no such file here, and no dataset of that name on the server")
                   : -1;
    }
    if (t->reads_images && is_csv) return lab_upload_images(s->u, spec, name, n, e);
    version = lab_source_nmzd(spec);
    if (version > 1 && lab_server_can(s->v, "nmzd-f64", e)) return -1;
    return lab_upload_file(s->u, spec, t->is_sequence && !is_csv ? "text" : version ? "nmzd" : "csv", NULL, name, n, e);
}

static void expect(lab_upload *u, const char *spec) {
    char images[1024], labels[1024], ignored[64];
    if (lab_source_kind_of(spec) == LAB_SOURCE_IDX) {
        if (lab_source_idx(spec, 0, images, labels, sizeof images, ignored, sizeof ignored)) return;
        lab_upload_expect(u, labels);
        lab_upload_expect(u, images);
    } else if (lab_source_is_file(spec)) lab_upload_expect(u, spec);
}

/* the i-th of all that the training reads; NULL: that were all */
static const char *source_at(const lab_order *o, size_t i, int *part) {
    if (i < o->data.count) {
        *part = o->data.parts[i];
        return o->data.all[i];
    }
    i -= o->data.count;
    if (i < o->validation.count) {
        *part = o->validation.parts[i];
        return o->validation.all[i];
    }
    *part = o->normalize_part;
    return i == o->validation.count ? o->normalize_from : NULL;
}

static int bring_all(submission *s, int *part, nmzp_error *e) {
    const char *spec;
    size_t i;
    s->data.all = calloc(s->o->data.count + s->o->validation.count + 1, sizeof *s->data.all);
    if (!s->data.all) return lab_no_memory(e);
    for (i = 0; (spec = source_at(s->o, i, part)) != NULL; i++) expect(s->u, spec);
    for (i = 0; (spec = source_at(s->o, i, part)) != NULL; i++) {
        if (bring(s, spec, s->data.all[i], sizeof *s->data.all, e)) return -1;
        s->data.count++;
    }
    *part = LAB_PART_NONE;
    return 0;
}

/* ------------------------------------------------------------ the request */

static void put_texts(nmzp_mw *w, const char *key, char (*all)[200], size_t count) {
    size_t i;
    nmzp_mw_key(w, key);
    nmzp_mw_arr(w);
    for (i = 0; i < count; i++) nmzp_mw_str(w, all[i]);
    nmzp_mw_end_arr(w);
}

static void put_labels(nmzp_mw *w, const char *label) {
    char one[64];
    if (!strchr(label, ',')) {
        nmzp_mw_kstr(w, "as", label);
        return;
    }
    nmzp_mw_key(w, "labels");
    nmzp_mw_arr(w);
    for (;;) {
        size_t n = strcspn(label, ",");
        snprintf(one, sizeof one, "%.*s", (int)n, label);
        nmzp_mw_str(w, one);
        if (!label[n]) break;
        label += n + 1;
    }
    nmzp_mw_end_arr(w);
}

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

static void put_selection(nmzp_mw *w, const lab_order *o, int is_diffusion) {
    if (o->inputs) nmzp_mw_kstr(w, "inputs", o->inputs);
    if (o->targets) nmzp_mw_kstr(w, "targets", o->targets);
    if (o->resize) nmzp_mw_kbool(w, "resize", 1);
    if (o->noise > 0) nmzp_mw_kfloat(w, "noise", o->noise);
    if (o->noise > 0 || is_diffusion) nmzp_mw_kint(w, "noise_seed", o->has_seed ? (long long)o->seed : 1);
    if (o->windowed) put_window(w, o);
}

/* the options of the program that are not its `train`'s alone */
static void put_extras(nmzp_mw *w, const submission *s) {
    const lab_order *o = s->o;
    const char *driver = o->gpu_driver ? o->gpu_driver : s->c->gpu_driver;
    int i;
    if (o->device) nmzp_mw_kstr(w, "device", o->device);
    if (s->c->save[0]) nmzp_mw_kstr(w, "save", s->c->save);
    if (o->limit > 0) nmzp_mw_kint(w, "limit", o->limit);
    if (o->header >= 0) nmzp_mw_kbool(w, "header", o->header);
    if (driver[0] && nmzp_client_has(&s->v->client, "gpu-driver")) nmzp_mw_kstr(w, "gpu_driver", driver);
    if (o->batch) nmzp_mw_kstr(w, "batch", o->batch);
    if (!o->tag_count) return;
    nmzp_mw_key(w, "tags");
    nmzp_mw_arr(w);
    for (i = 0; i < o->tag_count; i++) nmzp_mw_str(w, o->tags[i]);
    nmzp_mw_end_arr(w);
}

static int request(const submission *s, nmzp_val **answer, nmzp_error *e) {
    const lab_order *o = s->o;
    size_t i, n = o->data.count, checks = o->validation.count;
    lab_request r;
    lab_request_begin(&r, "jobs.train", s->v->project);
    nmzp_mw_key(&r.w, "args");
    nmzp_mw_arr(&r.w);
    for (i = 0; i < o->options.count; i++) nmzp_mw_str(&r.w, o->options.args[i]);
    nmzp_mw_end_arr(&r.w);
    if (o->checkpoint_epochs >= 0) nmzp_mw_kint(&r.w, "checkpoint_every", o->checkpoint_epochs);
    if (o->checkpoint_minutes >= 0) nmzp_mw_kint(&r.w, "checkpoint_minutes", o->checkpoint_minutes);
    if (o->as) nmzp_mw_kstr(&r.w, "output_model", o->as);
    if (o->label) put_labels(&r.w, o->label);
    if (o->stages || s->cuts) {
        nmzp_mw_kbool(&r.w, "stages", o->stages);
        nmzp_mw_kbool(&r.w, "split", s->cuts);
    }
    if (o->sample) nmzp_mw_kstr(&r.w, "sample", o->sample);
    if (o->sample_length) nmzp_mw_kint(&r.w, "sample_length", o->sample_length);
    nmzp_mw_kstr(&r.w, "model", s->t->model);
    if (n == 1) nmzp_mw_kstr(&r.w, "dataset", s->data.all[0]);
    else put_texts(&r.w, "datasets", s->data.all, n);
    if (o->shuffle_files) nmzp_mw_kbool(&r.w, "shuffle_files", 1);
    if (o->shuffle_files_from) nmzp_mw_kint(&r.w, "shuffle_files_from", o->shuffle_files_from);
    if (o->has_seed) nmzp_mw_kint(&r.w, "seed", (long long)o->seed);
    if (o->normalize_from) nmzp_mw_kstr(&r.w, "normalize_from", s->data.all[n + checks]);
    if (o->normalize_groups) nmzp_mw_kstr(&r.w, "normalize_groups", o->normalize_groups);
    put_selection(&r.w, o, s->t->traits.is_diffusion);
    if (o->keep_alive) nmzp_mw_kstr(&r.w, "keep_alive", o->keep_alive);
    if (checks == 1) nmzp_mw_kstr(&r.w, "validation", s->data.all[n]);
    if (checks > 1) put_texts(&r.w, "validations", s->data.all + n, checks);
    put_extras(&r.w, s);
    return lab_request_send(s->v, &r, answer, e);
}

/* ------------------------------------------------------------ the refusal */

/* the part of the form that a refusal is about, as far as its words tell */
static int find_part(const submission *s, const nmzp_error *e) {
    static const char *const words[][2] = {
        {"max_epochs", "--epochs"},   {"epochs", "--epochs"},          {"label", "--label"},
        {"version", "--label"},       {"keep_alive", "--keep-alive"},  {"tag", "--tag"},
        {"batch ", "--queue-batch"},  {"cuda", "--device"},            {"device", "--device"},
        {"noise", "--noise"},         {"window", "--window"},          {"inputs", "--inputs"},
        {"targets", "--targets"},     {"normalization", "--normalize-from"}, {"gpu_driver", "--gpu-driver"},
        {"sample", "--sample"},       {"curriculum", "--shuffle-files-from"},
    };
    const lab_command *c = &s->t->command;
    size_t i, at = lab_command_find(c, "--as");
    int part;
    if (e->code <= 0) return LAB_PART_NONE;
    if (e->code == NMZP_E_CONFLICT && at < c->count) return c->parts[at];
    for (i = 0; i < c->count; i++)
        if (!strncmp(c->args[i], "--", 2) && strstr(e->message, c->args[i])) return c->parts[i];
    for (i = 0; i < s->data.count; i++)
        if (strstr(e->message, s->data.all[i])) return source_at(s->o, i, &part) ? part : LAB_PART_NONE;
    for (i = 0; i < sizeof words / sizeof words[0]; i++) {
        at = lab_command_find(c, words[i][1]);
        if (at < c->count && strstr(e->message, words[i][0])) return c->parts[at];
    }
    return LAB_PART_NONE;
}

/* ---------------------------------------------------------------- the plan */

#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
static void say(lab_started *out, const char *format, ...) {
    size_t used = strlen(out->plan);
    va_list args;
    va_start(args, format);
    vsnprintf(out->plan + used, sizeof out->plan - used, format, args);
    va_end(args);
}

static const char *text_or(const nmzp_val *v, const char *key, const char *other) {
    const char *text = nmzp_get_str(v, key);
    return text ? text : other;
}

/* "50 MB", as the program writes a size */
static void size_text(long long bytes, char *out, size_t n) {
    static const char *const units[] = {"B", "KB", "MB", "GB"};
    double value = (double)bytes;
    int unit = 0;
    for (; value >= 1024 && unit < 3; unit++) value /= 1024;
    snprintf(out, n, "%.*f %s", unit == 3 || (unit && value < 10) ? 1 : 0, value, units[unit]);
}

/* how one of the datasets is cut */
static void say_parts(const submission *s, const nmzp_val *plan, const nmzp_val *d, lab_started *out) {
    long long bytes = lab_get_int(d, "bytes", 0), rows = lab_get_int(d, "rows", 0), parts = lab_get_int(d, "parts", 1);
    long long most = lab_get_int(plan, "split_rows", 0);
    char name[400], all[32], each[32];
    if (parts < 2) return;
    snprintf(name, sizeof name, "%s", text_or(d, "dataset", "?"));
    lab_upload_name_files(s->u, name, sizeof name);
    size_text(bytes, all, sizeof all);
    size_text(bytes / parts, each, sizeof each);
    say(out, "split: %s (%s", name, all);
    if (rows > 0) say(out, ", %lld rows", rows);
    say(out, ") into %lld parts of about %s (the server's limits: %lld MiB", parts, each,
        lab_get_int(plan, "split_mb", 0));
    if (rows > 0 && most > 0) say(out, ", %lld rows", most);
    say(out, " a stage)\n");
}

/* The plan in the words of the program; but a dataset that was a file here is called as that. */
static void say_plan(const submission *s, const nmzp_val *plan, long long epochs, lab_started *out) {
    const nmzp_val *items = nmzp_get(plan, "items"), *datasets = nmzp_get(plan, "datasets");
    const lab_sources *checks = &s->o->validation;
    size_t i, at = lab_command_find(&s->o->options, "--epochs");
    if (at + 1 < s->o->options.count) epochs = atoll(s->o->options.args[at + 1]);
    say(out, "%d stages on model %s", out->jobs, out->model);
    if (items && items->n)
        say(out, " (versions %s ... %s)", text_or(items->items[0], "label", "?"),
            text_or(items->items[items->n - 1], "label", "?"));
    if (epochs > 0) say(out, ", %lld epoch%s each", epochs, epochs == 1 ? "" : "s");
    say(out, ", each from the one before; one learning-rate schedule over all of them\n");
    for (i = 0; datasets && i < datasets->n; i++) say_parts(s, plan, datasets->items[i], out);
    if (datasets && datasets->n > 1) say(out, "data: %d datasets in this order\n", (int)datasets->n);
    if (checks->count == 1) say(out, "validation: %s, the same for every stage\n", checks->all[0]);
    if (checks->count > 1)
        say(out, "validation: %d files (%s ...), the same for every stage\n", (int)checks->count, checks->all[0]);
    say(out, "jobs %s ... %s, batch %s", out->first, out->last, out->batch);
}

/* the job, or the plan with its jobs */
static void read_answer(const submission *s, const nmzp_val *a, long long epochs, lab_started *out) {
    const nmzp_val *plan = nmzp_get(a, "plan"), *jobs = nmzp_get(a, "jobs");
    const char *copy = s->o->as;
    snprintf(out->model, sizeof out->model, "%s", copy ? copy : s->t->model);
    out->jobs = plan && jobs ? (int)jobs->n : 1;
    if (plan && jobs && jobs->n) {
        lab_get_text(jobs->items[0], "id", out->first, sizeof out->first);
        lab_get_text(jobs->items[jobs->n - 1], "id", out->last, sizeof out->last);
        lab_get_text(plan, "batch", out->batch, sizeof out->batch);
    } else {
        lab_get_text(a, "id", out->first, sizeof out->first);
        lab_get_text(a, "id", out->last, sizeof out->last);
    }
    if (out->jobs > 1) say_plan(s, plan, epochs, out);
    else if (copy) say(out, "Model %s: a copy of %s, trained by job %s", copy, s->t->model, out->first);
    else say(out, "Job %s trains %s", out->first, out->model);
}

/* --------------------------------------------------------------- all of it */

static int submit(submission *s, long long epochs, lab_started *out, int *part, nmzp_error *e) {
    nmzp_val *a;
    if (lab_server_connect(s->v, e) || check_server(s, e)) return -1;
    s->cuts = nmzp_client_has(&s->v->client, "train-plans") && !s->o->no_split && !s->o->limit;
    if (bring_all(s, part, e)) return -1;
    if (lab_upload_tell(s->u, LAB_SENT_ASKING, e)) return -1;
    s->v->client.timeout_ms = LAB_WORK_ANSWER_MS;
    if (request(s, &a, e)) {
        *part = find_part(s, e);
        return -1;
    }
    read_answer(s, a, epochs, out);
    nmzp_val_free(a);
    return 0;
}

int lab_submit_run(const lab_config *c, const lab_training *t, long long epochs, lab_sent_fn fn, void *user,
                   lab_started *out, int *part, char *err, size_t errn) {
    lab_order *o = malloc(sizeof *o);
    lab_server *v = malloc(sizeof *v);
    lab_startable checked;
    lab_config with = *c; /* what the training itself says goes before the profile */
    lab_upload u;
    submission s = {0};
    nmzp_error e;
    int failed = -1;
    memset(out, 0, sizeof *out);
    memset(&e, 0, sizeof e);
    *part = LAB_PART_NONE;
    if (!o || !v) {
        snprintf(err, errn, "Out of memory");
    } else if (lab_order_read(o, t, NULL, &checked)) {
        snprintf(err, errn, "%s", checked.error);
        *part = checked.part;
        lab_order_free(o);
    } else {
        if (o->no_compress) snprintf(with.compress, sizeof with.compress, "no");
        lab_server_init(v, &with);
        lab_upload_init(&u, v, &with, fn, user);
        s.v = v;
        s.c = &with;
        s.t = t;
        s.o = o;
        s.u = &u;
        failed = submit(&s, epochs, out, part, &e);
        if (failed) lab_error_text(&e, err, errn);
        if (failed) lab_upload_name_files(&u, err, errn);
        lab_upload_free(&u);
        lab_server_close(v);
        free(s.data.all);
        lab_order_free(o);
    }
    free(v);
    free(o);
    return failed ? -1 : 0;
}
