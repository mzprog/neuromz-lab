/* runthere.c — a run of a model by a server: the requests of the neuromz program's `generate`, `predict` and `test`. */
#include "look.h"
#include "sending.h"
#include "states.h"
#include "there.h"

#include <SDL3/SDL.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LOOK_MS 250          /* between two looks at a job */
#define START_MS 5000        /* a job that nothing holds up starts in this time */
#define MOST_ROWS 100000     /* in one request */
#define MOST_TARGETS 64      /* of a sample, that are told one by one */

static int sent(const lab_sent *s, void *user) {
    char phase[64];
    int percent = s->size > 0 ? (int)(100 * s->done / s->size) : 0;
    if (s->state == LAB_SENT_SENDING) snprintf(phase, sizeof phase, "sending the data %d%%", percent);
    else snprintf(phase, sizeof phase, "reading the data");
    return lab_run_tell(user, phase);
}

/* The data, sent if the server does not have it. */
int lab_call_bring(lab_calling *k, int validates) {
    const lab_order *o = &k->x->ask.o;
    if (lab_check_order(k->v, o, k->x->t, k->e)) return -1;
    if (!o->data.count) return 0;
    *k->x->part = k->x->ask.data_part;
    lab_expect_data(k->u, o->data.all[0], validates);
    if (lab_send_data(k->u, k->x->t, o->data.all[0], validates, k->data, sizeof k->data, k->e)) return -1;
    *k->x->part = LAB_PART_NONE;
    return 0;
}

void lab_call_begin(const lab_calling *k, lab_request *r, const char *op) {
    lab_request_begin(r, op, k->v->project);
    nmzp_mw_kstr(&r->w, "name", k->x->r->base.model);
}

/* What all requests end with. */
int lab_call_ask(const lab_calling *k, lab_request *r, nmzp_val **a) {
    k->v->client.timeout_ms = LAB_WORK_ANSWER_MS;
    return lab_request_send(k->v, r, a, k->e);
}

/* a list of texts from an answer, to free (only the list); NULL: they are not `count` */
static const char **texts_of(const nmzp_val *list, size_t count) {
    const char **all = list && list->type == NMZP_ARRAY && list->n == count && count
                           ? calloc(count, sizeof *all) : NULL;
    size_t i;
    for (i = 0; all && i < count; i++) all[i] = nmzp_str(list->items[i]) ? nmzp_str(list->items[i]) : "?";
    return all;
}

/* the numbers that are bytes in an answer, to free; NULL: there are fewer */
static float *floats_of(const nmzp_val *bytes, size_t count) {
    size_t n = 0;
    const unsigned char *p = nmzp_bin(bytes, &n);
    float *y = p && count && n >= 4 * count ? malloc(count * sizeof *y) : NULL;
    if (y) nmzp_f32_read(p, count, y);
    return y;
}

/* ------------------------------------------------------------- generate */

/* A file's bytes go into the request. */
static int put_image(const lab_calling *k, lab_request *r) {
    size_t n;
    void *bytes = SDL_LoadFile(k->x->ask.image, &n);
    if (!bytes)
        return lab_run_fail(k->x, lab_run_part(k->x, "--image"), "%s cannot be read: %s", k->x->ask.image,
                            SDL_GetError());
    nmzp_mw_kbin(&r->w, "image", bytes, n);
    SDL_free(bytes);
    if (k->x->ask.o.resize) nmzp_mw_kbool(&r->w, "resize", 1);
    return 0;
}

static int put_settings(const lab_calling *k, lab_request *r) {
    const lab_ask *a = &k->x->ask;
    nmzp_mw *w = &r->w;
    int i;
    if (k->x->prime) nmzp_mw_kstr(w, "prime", k->x->prime);
    if (a->end) nmzp_mw_kstr(w, "end", a->end);
    if (a->length) nmzp_mw_kint(w, "length", a->length);
    if (a->temperature > 0) nmzp_mw_kfloat(w, "temperature", a->temperature);
    if (a->has_top_k) nmzp_mw_kint(w, "top_k", a->top_k);
    if (a->top_p > 0) nmzp_mw_kfloat(w, "top_p", a->top_p);
    if (a->repetition_penalty > 0) nmzp_mw_kfloat(w, "repetition_penalty", a->repetition_penalty);
    if (a->context) nmzp_mw_kint(w, "context", a->context);
    if (a->count) nmzp_mw_kint(w, "count", a->count);
    if (a->new_only) nmzp_mw_kbool(w, "new_only", 1);
    if (a->no_cache) nmzp_mw_kbool(w, "no_cache", 1);
    if (k->data[0]) nmzp_mw_kstr(w, "dataset", k->data);
    nmzp_mw_kint(w, "seed", (long long)k->x->seed);
    if (a->stop_count) {
        nmzp_mw_key(w, "stop");
        nmzp_mw_arr(w);
        for (i = 0; i < a->stop_count; i++) nmzp_mw_str(w, a->stops[i]);
        nmzp_mw_end_arr(w);
    }
    lab_put_device(w, k->v, k->c, &a->o);
    return a->image ? put_image(k, r) : 0;
}

/* a text that comes piece by piece */
typedef struct stream {
    lab_run *x;
    nmzp_val *head; /* there before the first piece */
    lab_text all;   /* of its own */
    int has_begun;
} stream;

/* what the text begins with */
static void begin_text(stream *s) {
    lab_run_window(s->x, lab_get_int(s->head, "window", 0));
    if (s->x->prime && !s->x->ask.continuation) lab_run_write(s->x, s->x->prime, strlen(s->x->prime));
    s->has_begun = 1;
}

/* The client looks at it only when it has to wait, which a server that is faster than this computer prevents. */
static int is_interrupted(const lab_run *x) { return x->stop && *x->stop; }

static int on_piece(void *user, const void *p, size_t n) {
    stream *s = user;
    if (!s->has_begun) begin_text(s);
    if (is_interrupted(s->x)) return 1;
    lab_text_add(&s->all, p, n);
    return lab_run_write(s->x, p, n);
}

/* 0 = ok; -1 = it failed; 1 = this model writes names: they come at once */
static int write_stream(const lab_calling *k) {
    stream s = {0};
    lab_request r;
    int failed, is_items;
    s.x = k->x;
    lab_call_begin(k, &r, "models.generate_stream");
    if (put_settings(k, &r)) {
        nmzp_buf_free(&r.b);
        return -1;
    }
    k->v->client.timeout_ms = LAB_WORK_ANSWER_MS;
    failed = lab_request_download(k->v, &r, &s.head, on_piece, &s, k->e);
    if (!failed && !s.has_begun) begin_text(&s);
    nmzp_val_free(s.head);
    is_items = failed && strstr(k->e->message, "not a model of items");
    if (!is_items) lab_run_wrote(k->x, lab_text_of(&s.all));
    lab_text_free(&s.all);
    if (is_items) return 1;
    if (s.has_begun) lab_run_write(k->x, "\n", 1);
    if (failed) return -1;
    return k->x->stopped ? 0 : lab_run_finish(k->x, 1, NULL, NULL);
}

static int take_items(lab_run *x, const nmzp_val *items) {
    size_t i, prime = x->ask.continuation && x->prime ? strlen(x->prime) : 0;
    int failed = 0;
    for (i = 0; items && i < items->n && !failed; i++) {
        const char *text = nmzp_get_str(items->items[i], "text");
        int is_known = 0;
        if (!text) text = "";
        nmzp_get_bool(items->items[i], "known", &is_known);
        if (!x->ask.out)
            lab_text_say(&x->text, "  %2d. %s%s\n", (int)i + 1, text, is_known ? "   (in the training data)" : "");
        lab_run_wrote_name(x, NULL, text, is_known);
        failed = lab_run_finish(x, (int)i + 1, NULL,
                                text + (prime && !strncmp(text, x->prime, prime) ? prime : 0));
    }
    return failed;
}

static int take_texts(lab_run *x, const nmzp_val *texts) {
    size_t i, prime = x->prime ? strlen(x->prime) : 0, skip = x->ask.continuation ? prime : 0;
    int failed = 0;
    for (i = 0; texts && i < texts->n && !failed; i++) {
        const char *text = nmzp_str(texts->items[i]);
        const char *own;
        if (!text) text = "";
        own = prime && !strncmp(text, x->prime, prime) ? text + prime : text;
        if (texts->n > 1) lab_run_wrote_one(x, own, x->seed + (unsigned long long)i);
        else lab_run_wrote(x, own);
        if (strlen(text) >= skip) text += skip;
        if (!x->ask.out) {
            if (texts->n > 1) lab_text_say(&x->text, "--- seed %llu\n", x->seed + (unsigned long long)i);
            lab_run_write(x, text, strlen(text));
            lab_text_add(&x->text, "\n", 1);
        }
        failed = lab_run_finish(x, (int)i + 1, NULL, text);
    }
    return failed;
}

/* all of it in one answer */
static int write_whole(const lab_calling *k) {
    lab_request r;
    nmzp_val *a = NULL;
    const char *kind;
    int failed;
    lab_call_begin(k, &r, "models.generate");
    if (put_settings(k, &r)) {
        nmzp_buf_free(&r.b);
        return -1;
    }
    if (lab_call_ask(k, &r, &a)) return -1;
    kind = nmzp_get_str(a, "kind");
    lab_run_window(k->x, lab_get_int(a, "window", 0));
    failed = kind && !strcmp(kind, "items") ? take_items(k->x, nmzp_get(a, "items"))
                                            : take_texts(k->x, nmzp_get(a, "texts"));
    nmzp_val_free(a);
    return failed;
}

static int generate(lab_calling *k) {
    const lab_ask *a = &k->x->ask;
    int streams, status = 1;
    if (lab_server_can(k->v, "generate-settings", k->e)) return -1;
    if ((a->top_p > 0 || a->repetition_penalty > 0 || a->stop_count) && lab_server_can(k->v, "generate-2", k->e))
        return -1;
    if (a->image && lab_server_can(k->v, "image-text", k->e)) return -1;
    if (lab_call_bring(k, 0)) return -1;
    streams = nmzp_client_has(&k->v->client, "generate-stream") && a->count <= 1 && !a->out;
    lab_run_tell(k->x, "writing");
    k->v->client.interrupt = k->x->stop;
    if (streams) status = write_stream(k);
    if (status > 0) status = write_whole(k);
    k->v->client.interrupt = NULL;
    if (status && is_interrupted(k->x)) { /* it ended because it was told to */
        k->x->stopped = 1;
        status = 0;
    }
    return status;
}

/* the images' shape, "3x32x32" */
static void ask_shape(const lab_calling *k, char *out, size_t n) {
    lab_request r;
    nmzp_val *a = NULL;
    const nmzp_val *shape;
    long long c = 0, h = 0, w = 0;
    lab_call_begin(k, &r, "models.describe");
    if (!lab_call_ask(k, &r, &a)) {
        shape = nmzp_get(a, "image_output");
        nmzp_int(nmzp_at(shape, 0), &c);
        nmzp_int(nmzp_at(shape, 1), &h);
        nmzp_int(nmzp_at(shape, 2), &w);
    }
    nmzp_val_free(a);
    snprintf(out, n, "%lldx%lldx%lld", c, h, w);
}

static int save_image(const lab_calling *k, const nmzp_val *image, int n, const char *shape, const char *more) {
    char path[1024];
    size_t size = 0;
    const unsigned char *bytes = nmzp_bin(image, &size);
    if (!bytes) return lab_refuse(k->e, "The server sent no image");
    lab_run_path(k->x, k->x->ask.out, n, path, sizeof path);
    k->x->out->are_images = 1;
    if (lab_run_save(k->x, path, bytes, size)) return -1;
    lab_text_say(&k->x->notes, "Wrote %s (%s%s)\n", path, shape, more);
    return 0;
}

static int draw(lab_calling *k) {
    const lab_ask *a = &k->x->ask;
    const nmz_diffuse_opts usual = nmz_diffuse_defaults();
    int steps = a->steps ? a->steps : usual.steps, count = a->count ? a->count : 1, i, failed;
    double guidance = a->has_guidance ? a->guidance : usual.guidance;
    char shape[80], more[100];
    lab_request r;
    nmzp_val *answer = NULL;
    const nmzp_val *images;
    if (lab_server_can(k->v, "diffusion", k->e)) return -1;
    ask_shape(k, shape, sizeof shape);
    lab_run_tell(k->x, "drawing");
    lab_call_begin(k, &r, "models.generate");
    if (k->x->prime) nmzp_mw_kstr(&r.w, "prime", k->x->prime);
    nmzp_mw_kint(&r.w, "steps", steps);
    nmzp_mw_kfloat(&r.w, "guidance", guidance);
    nmzp_mw_kint(&r.w, "seed", (long long)k->x->seed);
    nmzp_mw_kint(&r.w, "count", count);
    lab_put_device(&r.w, k->v, k->c, &a->o);
    if (lab_call_ask(k, &r, &answer)) return -1;
    images = nmzp_get(answer, "images");
    snprintf(more, sizeof more, ", seed %llu, %d steps, guidance %g", k->x->seed, steps, guidance);
    failed = images && images->type == NMZP_ARRAY && images->n == (size_t)count
                 ? 0 : lab_refuse(k->e, "The server sent no images");
    for (i = 0; i < count && !failed; i++) failed = save_image(k, images->items[i], i + 1, shape, more);
    nmzp_val_free(answer);
    return failed;
}

static int draw_from_image(lab_calling *k) {
    lab_request r;
    nmzp_val *a = NULL;
    char shape[80];
    int failed;
    if (lab_server_can(k->v, "image-output", k->e)) return -1;
    ask_shape(k, shape, sizeof shape);
    lab_run_tell(k->x, "computing");
    lab_call_begin(k, &r, "models.generate");
    if (put_image(k, &r)) {
        nmzp_buf_free(&r.b);
        return -1;
    }
    lab_put_device(&r.w, k->v, k->c, &k->x->ask.o);
    if (lab_call_ask(k, &r, &a)) return -1;
    failed = save_image(k, nmzp_get(a, "image"), 1, shape, "");
    nmzp_val_free(a);
    return failed;
}

/* -------------------------------------------------------------- predict */

static void begin_predict(const lab_calling *k, lab_request *r) {
    lab_call_begin(k, r, "models.predict");
    if (k->x->ask.o.keep_alive) nmzp_mw_kstr(&r->w, "keep_alive", k->x->ask.o.keep_alive);
}

/* Show the outputs of an answer: of `rows` samples, or of the one that was asked for. */
static int take_outputs(const lab_calling *k, const nmzp_val *a, int rows, int is_one) {
    long long width = 0;
    const char **names;
    float *y, *targets = NULL;
    const char *true_name = NULL;
    int i, best = 0;
    nmzp_int(nmzp_at(nmzp_get(a, "shape"), 1), &width);
    if (width < 1) width = k->x->t->outputs;
    y = floats_of(nmzp_get(a, "outputs"), (size_t)rows * (size_t)width);
    if (!y) return lab_refuse(k->e, "The server's answer has fewer outputs than the model");
    names = texts_of(nmzp_get(a, "classes"), (size_t)width);
    if (is_one) targets = floats_of(nmzp_get(a, "targets"), (size_t)width);
    for (i = 1; targets && i < width; i++)
        if (targets[i] > targets[best]) best = i;
    if (targets && names) true_name = names[best];
    for (i = 0; i < rows; i++)
        lab_run_outputs(k->x, y + (size_t)i * (size_t)width, (int)width, names, is_one, true_name);
    free(targets);
    free(names);
    free(y);
    return 0;
}

static int predict_one(lab_calling *k) {
    const lab_ask *a = &k->x->ask;
    lab_request r;
    nmzp_val *answer = NULL;
    int i, failed;
    if (k->x->r->way == LAB_WAY_SAMPLE && lab_call_bring(k, 1)) return -1;
    lab_run_tell(k->x, "computing");
    begin_predict(k, &r);
    if (k->x->r->way == LAB_WAY_SAMPLE) {
        nmzp_mw_kstr(&r.w, "dataset", k->data);
        nmzp_mw_kint(&r.w, "sample", a->sample - 1); /* (a server counts from 0) */
    } else {
        nmzp_mw_key(&r.w, "inputs");
        nmzp_mw_arr(&r.w);
        for (i = 0; i < a->input_count; i++) nmzp_mw_float(&r.w, (double)a->inputs[i]);
        nmzp_mw_end_arr(&r.w);
    }
    lab_put_device(&r.w, k->v, k->c, &a->o);
    failed = lab_call_ask(k, &r, &answer) || take_outputs(k, answer, 1, 1);
    nmzp_val_free(answer);
    return failed ? -1 : 0;
}

/* how many rows go into one request, and their outputs into its answer; 0: not one */
static int rows_at_once(const nmzp_client *c, long long inputs, long long outputs) {
    long long in = ((long long)c->max_frame - 4096) / (4 * inputs);
    long long out = ((long long)c->max_frame_out - 4096 - 16 * outputs) / (4 * outputs + 12);
    long long n = in < out ? in : out;
    if (n > MOST_ROWS) n = MOST_ROWS;
    return n < 1 ? c->max_message > 0 : (int)n;
}

static int predict_rows(lab_calling *k) {
    int inputs = k->x->t->inputs, outputs = k->x->t->outputs, rows, at, some, failed = 0;
    float *all;
    if (lab_read_rows(k->x->ask.rows, inputs, &all, &rows, k->x->err, k->x->errn)) {
        *k->x->part = lab_run_part(k->x, "--rows");
        return -1;
    }
    some = rows_at_once(&k->v->client, inputs, outputs);
    if (!some) failed = lab_refuse(k->e, "One row is too large for a request: use a data file instead");
    for (at = 0; at < rows && !failed; at += some) {
        int n = rows - at < some ? rows - at : some;
        lab_request r;
        nmzp_val *a = NULL;
        lab_run_tell(k->x, "computing");
        begin_predict(k, &r);
        nmzp_mw_key(&r.w, "inputs");
        nmzp_mw_f32(&r.w, all + (size_t)at * (size_t)inputs, (size_t)n * (size_t)inputs);
        lab_put_device(&r.w, k->v, k->c, &k->x->ask.o);
        failed = lab_call_ask(k, &r, &a) || take_outputs(k, a, n, 0) ? -1 : 0;
        nmzp_val_free(a);
    }
    free(all);
    return failed;
}

/* ---------------------------------------------- the rows of a job */

/* Ask how the job is. It can also be told why it failed. */
static int look(const lab_calling *k, nmzp_val **job, char *state, size_t n) {
    lab_live live = {0};
    char phase[100];
    if (lab_server_ask_job(k->v, k->x->out->job, 0, job, k->e)) return -1;
    lab_get_text(*job, "state", state, n);
    lab_read_live(*job, NULL, &live);
    if (lab_job_waits(state)) snprintf(phase, sizeof phase, "Job %s waits for its turn", k->x->out->job);
    else snprintf(phase, sizeof phase, "%s", live.phase[0] ? live.phase : "computing");
    lab_run_tell(k->x, phase);
    if (!lab_job_has_ended(state) || !strcmp(state, "succeeded")) return 0;
    lab_get_text(nmzp_get(*job, "error"), "message", k->e->message, sizeof k->e->message);
    if (!k->e->message[0]) snprintf(k->e->message, sizeof k->e->message, "Job %s was %s", k->x->out->job, state);
    k->e->code = NMZP_E_CONFLICT;
    return -1;
}

/* Until the job ends, or the user does not wait for it any more. With --detach only until it starts. */
int lab_call_follow(const lab_calling *k, nmzp_val **job) {
    unsigned long long since = SDL_GetTicks();
    char state[24];
    for (;;) {
        int starts;
        if (look(k, job, state, sizeof state)) return -1;
        if (lab_job_has_ended(state)) return 0;
        starts = !strcmp(state, "preparing") ||
                 (!strcmp(state, "queued") && !nmzp_get_str(*job, "waiting") && SDL_GetTicks() - since < START_MS);
        if (k->x->stopped || (k->x->ask.detach && !starts)) {
            lab_text_say(&k->x->notes, "Job %s goes on, on the server: its page has the %s when it is done\n",
                         k->x->out->job, k->x->r->way == LAB_WAY_IMPORTANCE ? "ranking" : "rows");
            return 1;
        }
        nmzp_val_free(*job);
        *job = NULL;
        SDL_Delay(LOOK_MS);
    }
}

/* Its rows, into the file or the result. */
static int fetch_rows(const lab_calling *k) {
    lab_run *x = k->x;
    lab_request r;
    nmzp_val *head = NULL;
    nmzp_buf rows;
    char path[1024];
    int failed;
    nmzp_buf_init(&rows);
    lab_run_tell(x, "fetching the rows");
    lab_request_begin(&r, "jobs.output", "");
    nmzp_mw_kstr(&r.w, "id", x->out->job);
    failed = lab_request_download(k->v, &r, &head, nmzp_write_to_buf, &rows, k->e);
    if (!failed && x->ask.out) {
        lab_run_path(x, x->ask.out, 1, path, sizeof path);
        failed = lab_run_save(x, path, rows.len ? (const void *)rows.data : "", rows.len);
        if (!failed) lab_text_say(&x->notes, "Wrote the predictions to %s\n", path);
        if (!failed && x->r->way == LAB_WAY_FILE) {
            lab_text table = {0};
            lab_text_add(&table, (const char *)rows.data, rows.len);
            x->out->table = table.s;
        }
    } else if (!failed) lab_text_add(&x->text, (const char *)rows.data, rows.len);
    nmzp_val_free(head);
    nmzp_buf_free(&rows);
    return failed;
}

/* The predictions for all of the data as a job, and what its result says (*result, to free; NULL: it goes on). */
static int run_job(lab_calling *k, int with_targets, nmzp_val **result) {
    const lab_order *o = &k->x->ask.o;
    lab_request r;
    nmzp_val *a = NULL;
    int status;
    *result = NULL;
    if (lab_server_can(k->v, "predict-jobs", k->e) || lab_call_bring(k, 1)) return -1;
    lab_request_begin(&r, "jobs.predict", k->v->project);
    nmzp_mw_kstr(&r.w, "model", k->x->r->base.model);
    nmzp_mw_kstr(&r.w, "dataset", k->data);
    if (with_targets) nmzp_mw_kbool(&r.w, "with_targets", 1);
    if (o->limit > 0) nmzp_mw_kint(&r.w, "limit", o->limit);
    if (o->header >= 0) nmzp_mw_kbool(&r.w, "header", o->header);
    lab_put_selection(&r.w, o, k->x->t->is_diffusion);
    lab_put_device(&r.w, k->v, k->c, o);
    if (o->keep_alive) nmzp_mw_kstr(&r.w, "keep_alive", o->keep_alive);
    lab_put_queue(&r.w, o);
    if (lab_call_ask(k, &r, &a)) return -1;
    lab_get_text(a, "id", k->x->out->job, sizeof k->x->out->job);
    nmzp_val_free(a);
    a = NULL;
    status = lab_call_follow(k, &a);
    if (!status) status = fetch_rows(k);
    if (status) nmzp_val_free(a);
    else *result = a;
    return status < 0 ? -1 : 0;
}

static int predict_file(lab_calling *k) {
    nmzp_val *job;
    int failed = run_job(k, 0, &job);
    nmzp_val_free(job);
    return failed;
}

/* ----------------------------------------------------------------- test */

static int test_with_rows(lab_calling *k) {
    nmzp_val *job;
    const nmzp_val *result;
    int failed = run_job(k, 1, &job);
    if (job) {
        result = nmzp_get(job, "result");
        lab_run_number(k->x, "Samples", "%lld", lab_get_int(result, "rows", 0));
        lab_run_number(k->x, "Loss", "%.6g", lab_get_number(result, "loss"));
        lab_run_accuracy(k->x, lab_get_number(result, "accuracy"));
    }
    nmzp_val_free(job);
    return failed;
}

static int take_confusion(lab_run *x, const nmzp_val *rows, const nmzp_val *classes) {
    size_t n = rows->n, r, c;
    const char **names = texts_of(classes, n);
    int failed = lab_run_confusion(x, (int)n, names);
    free(names);
    for (r = 0; !failed && r < n; r++)
        for (c = 0; c < n; c++) nmzp_int(nmzp_at(nmzp_at(rows, r), c), &x->out->confusion[r * n + c]);
    return failed;
}

static int take_figures(lab_run *x, const nmzp_val *a) {
    const nmzp_val *each = nmzp_get(a, "output_accuracy"), *confusion = nmzp_get(a, "confusion");
    double loss = lab_get_number(a, "loss"), accuracy = lab_get_number(a, "accuracy"), all[MOST_TARGETS];
    long long samples = lab_get_int(a, "samples", 0);
    size_t i;
    if (x->t->draws_images) {
        lab_run_number(x, "Images", "%lld", samples);
        lab_run_number(x, x->t->is_diffusion ? "Error of the noise (mse)" : "Error (L1)", "%.6g", loss);
        if (x->t->is_diffusion) return 0;
        lab_run_number(x, "PSNR", "%.2f dB", lab_get_number(a, "psnr"));
        lab_run_number(x, "PSNR of the noisy images", "%.2f dB", lab_get_number(a, "input_psnr"));
        return 0;
    }
    lab_run_number(x, "Samples", "%lld", samples);
    lab_run_number(x, "Loss", "%.6g", loss);
    if (!isnan(lab_get_number(a, "perplexity")))
        lab_run_number(x, "Perplexity", "%.3f", lab_get_number(a, "perplexity"));
    lab_run_accuracy(x, accuracy);
    for (i = 0; each && each->type == NMZP_ARRAY && i < each->n && i < MOST_TARGETS; i++)
        if (!nmzp_num(each->items[i], &all[i])) all[i] = NAN;
    lab_run_output_accuracy(x, all, (int)i);
    return confusion && confusion->type == NMZP_ARRAY && confusion->n > 1 && isfinite(accuracy)
               ? take_confusion(x, confusion, nmzp_get(a, "classes"))
               : 0;
}

static int test(lab_calling *k) {
    const lab_ask *a = &k->x->ask;
    lab_request r;
    nmzp_val *answer = NULL;
    int failed;
    if (a->batch && lab_server_can(k->v, "test-batch", k->e)) return -1;
    if (a->out || a->detach) return test_with_rows(k);
    if (lab_call_bring(k, 1)) return -1;
    lab_run_tell(k->x, "computing");
    lab_call_begin(k, &r, "models.test");
    lab_put_selection(&r.w, &a->o, k->x->t->is_diffusion);
    if (a->o.keep_alive) nmzp_mw_kstr(&r.w, "keep_alive", a->o.keep_alive);
    nmzp_mw_kstr(&r.w, "dataset", k->data);
    if (a->o.limit > 0) nmzp_mw_kint(&r.w, "limit", a->o.limit);
    if (a->batch) nmzp_mw_kint(&r.w, "batch", a->batch);
    if (a->o.header >= 0) nmzp_mw_kbool(&r.w, "header", a->o.header);
    lab_put_device(&r.w, k->v, k->c, &a->o);
    if (lab_call_ask(k, &r, &answer)) return -1;
    failed = take_figures(k->x, answer);
    nmzp_val_free(answer);
    return failed;
}

/* ------------------------------------------------------------- all of it */

static int run(lab_calling *k) {
    lab_run_tell(k->x, "connecting");
    if (lab_server_connect(k->v, k->e)) return -1;
    switch (k->x->r->way) {
    case LAB_WAY_WRITE: return generate(k);
    case LAB_WAY_DRAW: return draw(k);
    case LAB_WAY_IMAGE: return draw_from_image(k);
    case LAB_WAY_NUMBERS:
    case LAB_WAY_SAMPLE: return predict_one(k);
    case LAB_WAY_ROWS: return predict_rows(k);
    case LAB_WAY_FILE: return predict_file(k);
    case LAB_WAY_TEST: return test(k);
    default: return lab_look_there(k);
    }
}

/* the part of the form that a refusal is about, as far as its words tell */
static int find_part(const lab_run *x, const nmzp_error *e) {
    static const char *const words[][2] = {
        {"keep_alive", "--keep-alive"}, {"tag", "--tag"},         {"batch ", "--queue-batch"}, {"cuda", "--device"},
        {"device", "--device"},         {"noise", "--noise"},     {"window", "--window"},      {"inputs", "--inputs"},
        {"targets", "--targets"},       {"gpu_driver", "--gpu-driver"}, {"sample", "--sample"}, {"image", "--image"},
        {"context", "--context"},       {"length", "--length"},   {"new_only", "--new-only"},  {"steps", "--steps"},
    };
    size_t i;
    if (e->code <= 0) return LAB_PART_NONE;
    for (i = 0; i < sizeof words / sizeof words[0]; i++)
        if (strstr(e->message, words[i][0]) && lab_run_part(x, words[i][1]) != LAB_PART_NONE)
            return lab_run_part(x, words[i][1]);
    return LAB_PART_NONE;
}

int lab_run_there(lab_run *x) {
    lab_server *v = malloc(sizeof *v);
    lab_config with = *x->c; /* what the run itself says goes before the profile */
    lab_upload u;
    nmzp_error e;
    lab_calling k = {0};
    int failed;
    memset(&e, 0, sizeof e);
    if (!v) return lab_run_fail(x, LAB_PART_NONE, "Out of memory");
    if (x->ask.o.no_compress) snprintf(with.compress, sizeof with.compress, "no");
    lab_server_init(v, &with);
    lab_upload_init(&u, v, &with, sent, x);
    k.x = x;
    k.v = v;
    k.c = &with;
    k.u = &u;
    k.e = &e;
    failed = run(&k);
    if (failed && e.message[0]) { /* (else err has it already) */
        lab_error_text(&e, x->err, x->errn);
        if (*x->part == LAB_PART_NONE) *x->part = find_part(x, &e);
    }
    if (failed && x->stopped) failed = 0; /* (the files were not all sent) */
    lab_upload_free(&u);
    lab_server_close(v);
    free(v);
    return failed ? -1 : 0;
}
