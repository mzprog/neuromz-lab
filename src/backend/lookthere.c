/* lookthere.c — what a server computes to look inside its models: the requests of the neuromz program's `trace`,
 * `step`, `gradcheck`, `compare` and `show`. While it works, others can use the library here. */
#include "library.h"
#include "look.h"
#include "sending.h"
#include "structure.h"

#include <neuromz_layer.h>
#include <nmzp_json.h>

#include <SDL3/SDL.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------ requests */

static int can(lab_calling *far, const char *capability) { return lab_server_can(far->v, capability, far->e); }

static int ask(lab_calling *far, lab_request *r, nmzp_val **a) {
    int failed;
    lab_library_unlock();
    failed = lab_call_ask(far, r, a);
    lab_library_lock();
    return failed;
}

/* *data gets the bytes that come, and *head (NULL: it is not wanted) what is said before them. */
static int fetch(lab_calling *far, lab_request *r, nmzp_val **head, nmzp_buf *data) {
    nmzp_val *first = NULL;
    int failed;
    lab_library_unlock();
    far->v->client.timeout_ms = LAB_WORK_ANSWER_MS;
    failed = lab_request_download(far->v, r, &first, nmzp_write_to_buf, data, far->e);
    lab_library_lock();
    if (head && !failed) *head = first;
    else nmzp_val_free(first);
    return failed;
}

static int bring(lab_calling *far, int validates) {
    int failed;
    lab_library_unlock();
    failed = lab_call_bring(far, validates);
    lab_library_lock();
    return failed;
}

static int unreadable(lab_calling *far) { return lab_refuse(far->e, "This Lab cannot read what the server answered"); }

static void put_device(lab_calling *far, lab_request *r) { lab_put_device(&r->w, far->v, far->c, &far->x->ask.o); }

static void put_waits(lab_calling *far, lab_request *r) {
    if (far->x->ask.o.keep_alive) nmzp_mw_kstr(&r->w, "keep_alive", far->x->ask.o.keep_alive);
}

int lab_far_open(lab_calling *far, const char *name, nmz_net **net) {
    lab_request r;
    nmzp_buf data;
    nmzp_val *head = NULL;
    char why[600];
    int failed;
    lab_run_tell(far->x, "reading the model");
    if (can(far, "model-structure")) return -1;
    lab_request_begin(&r, "models.download", far->v->project);
    nmzp_mw_kstr(&r.w, "name", name);
    nmzp_mw_kbool(&r.w, "parameters", 0);
    nmzp_buf_init(&data);
    failed = fetch(far, &r, &head, &data);
    if (!failed) far->version = lab_get_int(head, "version", 0);
    nmzp_val_free(head);
    if (!failed && lab_structure_open(data.data, data.len, net, why, sizeof why))
        failed = lab_run_fail(far->x, LAB_PART_MODEL, "This Lab cannot read the model: %s", why);
    nmzp_buf_free(&data);
    return failed;
}

int lab_far_models(lab_look *k, lab_stored **all, size_t *count) {
    int failed;
    lab_library_unlock();
    failed = lab_server_list(k->far->v, k->far->v->project, 1, all, count, k->far->e);
    lab_library_lock();
    return failed;
}

/* ------------------------------------------------- the view of a pass */

static void put_shape(nmzp_mw *w, const nmz_tensor *t) {
    int i;
    nmzp_mw_key(w, "shape");
    nmzp_mw_arr(w);
    for (i = 0; i < t->rank; i++) nmzp_mw_int(w, t->shape[i]);
    nmzp_mw_end_arr(w);
}

static void put_tensor(nmzp_mw *w, const char *key, const nmz_tensor *t) {
    nmzp_mw_key(w, key);
    nmzp_mw_map(w);
    put_shape(w, t);
    nmzp_mw_key(w, "data");
    nmzp_mw_f32(w, t->data, t->size);
    nmzp_mw_end_map(w);
}

static void put_view(nmzp_mw *w, const nmz_explain_opts *o, const nmz_explain_seq *seq) {
    nmzp_mw_key(w, "view");
    nmzp_mw_map(w);
    nmzp_mw_kbool(w, "ascii", o->ascii);
    nmzp_mw_kbool(w, "legend", o->legend);
    nmzp_mw_kbool(w, "full", o->full);
    nmzp_mw_kint(w, "max_rows", o->max_rows);
    nmzp_mw_kint(w, "max_terms", o->max_terms);
    if (o->at_set) {
        nmzp_mw_key(w, "at");
        nmzp_mw_arr(w);
        nmzp_mw_int(w, o->at_c);
        nmzp_mw_int(w, o->at_y);
        nmzp_mw_int(w, o->at_x);
        nmzp_mw_end_arr(w);
    }
    if (seq) {
        nmzp_mw_kint(w, "unit", seq->unit);
        nmzp_mw_kint(w, "layer", seq->layer);
        nmzp_mw_kint(w, "pos", seq->pos);
        nmzp_mw_kint(w, "head", seq->head);
        nmzp_mw_kint(w, "attn_n", seq->attn_n);
    }
    nmzp_mw_end_map(w);
}

/* the options of training, as they were typed */
static void put_training(lab_calling *far, nmzp_mw *w) {
    const lab_command *c = &far->x->ask.o.options;
    size_t i;
    nmzp_mw_key(w, "args");
    nmzp_mw_arr(w);
    for (i = 0; i < c->count; i++) nmzp_mw_str(w, c->args[i]);
    nmzp_mw_end_arr(w);
}

int lab_far_view(lab_look *k, const lab_sample *s, int is_step, double *loss, long *step, lab_text *lines) {
    lab_calling *far = k->far;
    lab_request r;
    nmzp_val *head = NULL;
    nmzp_buf data;
    int failed;
    if (can(far, "trace-views")) return -1;
    lab_call_begin(far, &r, is_step ? "models.step" : "models.trace");
    put_view(&r.w, &k->eo, s->ids ? &s->seq : NULL);
    put_tensor(&r.w, "x", &s->x);
    if (s->ids && !s->pixels) { /* (as numbers of units it is much shorter than as 0s and a 1) */
        nmzp_mw_key(&r.w, "t");
        nmzp_mw_map(&r.w);
        put_shape(&r.w, &s->x);
        nmzp_mw_key(&r.w, "ids");
        nmzp_mw_i32(&r.w, s->next, s->x.size);
        nmzp_mw_end_map(&r.w);
    } else put_tensor(&r.w, "t", &s->t);
    put_training(far, &r.w);
    put_device(far, &r);
    nmzp_buf_init(&data);
    failed = fetch(far, &r, &head, &data);
    if (!failed) {
        *loss = lab_get_number(head, "loss");
        *step = (long)lab_get_int(head, "step", 0);
        lab_text_add(lines, data.data ? (const char *)data.data : "", data.len);
    }
    nmzp_val_free(head);
    nmzp_buf_free(&data);
    return failed;
}

/* ------------------------------------------- a pass with all its values */

/* The sample as the server reads it: a text, a row of a dataset, or numbers. */
static int put_sample(lab_look *k, lab_request *r) {
    const lab_ask *a = &k->x->ask;
    const int count = nmz_net_target_size(k->net);
    int i, c, is_class = 0;
    if (nmz_net_is_sequence(k->net)) {
        nmzp_mw_kstr(&r->w, "text", k->x->prime);
        return 0;
    }
    if (a->sample) {
        nmzp_mw_kstr(&r->w, "dataset", k->far->data);
        nmzp_mw_kint(&r->w, "sample", a->sample - 1);
        return 0;
    }
    nmzp_mw_key(&r->w, "inputs");
    nmzp_mw_arr(&r->w);
    for (i = 0; i < a->input_count; i++) nmzp_mw_float(&r->w, (double)a->inputs[i]);
    nmzp_mw_end_arr(&r->w);
    nmzp_mw_key(&r->w, "target");
    nmzp_mw_arr(&r->w);
    for (c = 0; a->target_count == 1 && nmz_net_class_count(k->net) == count && c < count; c++)
        is_class |= !strcmp(a->targets[0], nmz_net_class_name(k->net, c));
    for (c = 0; is_class && c < count; c++) nmzp_mw_float(&r->w, !strcmp(a->targets[0], nmz_net_class_name(k->net, c)));
    for (i = 0; !is_class && i < a->target_count; i++) nmzp_mw_float(&r->w, SDL_strtod(a->targets[i], NULL));
    nmzp_mw_end_arr(&r->w);
    return 0;
}

static int begin_pass(lab_look *k, lab_request *r, const char *op, const char *capability) {
    lab_calling *far = k->far;
    if (capability && can(far, capability)) return -1;
    if (k->x->ask.sample && bring(far, 1)) return -1;
    lab_run_tell(k->x, "computing");
    lab_call_begin(far, r, op);
    return put_sample(k, r);
}

/* one value of an event; 0 = ok */
static int read_item(const nmzp_json *item, nmz_tensor *t) {
    const nmzp_json *shape = nmzp_json_get(item, "shape"), *data = nmzp_json_get(item, "data");
    int sizes[NMZ_MAX_RANK], i, rank = shape ? (int)shape->n : 0;
    size_t e;
    double d;
    if (rank < 1 || rank > NMZ_MAX_RANK || !data) return -1;
    for (i = 0; i < rank; i++) sizes[i] = nmzp_json_num(shape->items[i], &d) ? (int)d : 1;
    if (nmz_tensor_init(t, rank, sizes) != NMZ_OK || t->size != data->n) return -1;
    for (e = 0; e < data->n; e++) t->data[e] = nmzp_json_num(data->items[e], &d) ? (float)d : NAN;
    return 0;
}

static int whole_of(const nmzp_json *j, const char *key, int otherwise) {
    double d;
    return nmzp_json_get_num(j, key, &d) ? (int)d : otherwise;
}

static const char *text_of(const nmzp_json *j, const char *key) {
    const char *s = nmzp_json_get_str(j, key);
    return s ? s : "";
}

/* a line of the server's, an event as JSON, into the recorder: it copies it; 0 = ok */
static int read_event(nmz_trace_recorder *rec, const char *line, size_t n) {
    nmzp_json *j = nmzp_json_parse(line, n, 16, NULL, 0);
    const nmzp_json *scalars = nmzp_json_get(j, "scalars"), *items = nmzp_json_get(j, "items");
    nmz_tensor values[NMZ_TRACE_MAX_ITEMS];
    nmz_trace_event ev;
    size_t i;
    double d;
    int p, count = 0, failed = 0;
    if (!j) return -1;
    memset(&ev, 0, sizeof ev);
    memset(values, 0, sizeof values);
    for (p = 0; p <= NMZ_TRACE_UPDATE; p++)
        if (!strcmp(text_of(j, "phase"), nmz_trace_phase_name((nmz_trace_phase)p))) ev.phase = (nmz_trace_phase)p;
    ev.step = whole_of(j, "step", 0);
    ev.layer = whole_of(j, "layer", -1);
    ev.time_step = whole_of(j, "time_step", -1);
    ev.layer_type = text_of(j, "type");
    ev.detail = text_of(j, "detail");
    for (i = 0; scalars && i < scalars->n && ev.n_scalars < NMZ_TRACE_MAX_SCALARS; i++) {
        ev.scalars[ev.n_scalars].name = scalars->items[i]->key;
        ev.scalars[ev.n_scalars++].value = nmzp_json_num(scalars->items[i], &d) ? d : NAN;
    }
    for (i = 0; items && i < items->n && count < NMZ_TRACE_MAX_ITEMS && !failed; i++) {
        failed = read_item(items->items[i], &values[count]);
        ev.items[ev.n_items].name = items->items[i]->key;
        ev.items[ev.n_items++].t = &values[count++];
    }
    if (!failed) nmz_trace_recorder_fn(&ev, rec);
    for (p = 0; p < count; p++) nmz_tensor_free(&values[p]);
    nmzp_json_free(j);
    return failed;
}

static int read_events(lab_calling *far, const nmzp_buf *lines, nmz_trace_recorder *rec) {
    const char *at = (const char *)lines->data;
    size_t left = lines->len;
    while (at && left) {
        const char *end = memchr(at, '\n', left);
        size_t n = end ? (size_t)(end - at) : left;
        if (n && read_event(rec, at, n)) return unreadable(far);
        if (!end) break;
        left -= n + 1;
        at = end + 1;
    }
    return 0;
}

static int prepare_pass(lab_look *k, int is_step, lab_request *r) {
    if (begin_pass(k, r, is_step ? "models.step" : "models.trace", is_step ? "model-ops" : NULL)) return -1;
    if (is_step) {
        put_training(k->far, &r->w);
        if (k->x->ask.out || k->x->ask.verbose || k->x->ask.full) nmzp_mw_kbool(&r->w, "trace", 1);
    }
    put_device(k->far, r);
    return 0;
}

int lab_far_pass(lab_look *k, int is_step, nmz_trace_recorder *rec, double *loss, double *after, long *step) {
    lab_request r;
    nmzp_val *head = NULL;
    nmzp_buf lines;
    int is_cut = 0, failed;
    if (prepare_pass(k, is_step, &r)) return -1;
    nmzp_buf_init(&lines);
    failed = fetch(k->far, &r, &head, &lines) || read_events(k->far, &lines, rec) ? -1 : 0;
    if (!failed) {
        *loss = lab_get_number(head, "loss");
        *after = lab_get_number(head, "loss_after");
        *step = (long)lab_get_int(head, "step", 0);
        nmzp_get_bool(head, "truncated", &is_cut);
        if (is_cut) lab_text_say(&k->x->notes, "(the server cut the trace at its [trace] max_events)\n");
    }
    nmzp_val_free(head);
    nmzp_buf_free(&lines);
    return failed;
}

int lab_far_gradcheck(lab_look *k, nmz_gradcheck_result *result) {
    lab_request r;
    nmzp_val *a = NULL;
    const nmzp_val *worst;
    if (begin_pass(k, &r, "models.gradcheck", "model-ops")) return -1;
    put_device(k->far, &r);
    if (ask(k->far, &r, &a)) return -1;
    worst = nmzp_get(a, "worst");
    result->checked = (size_t)lab_get_int(a, "checked", 0);
    result->failures = (size_t)lab_get_int(a, "failures", 0);
    result->kinks = (size_t)lab_get_int(a, "kinks", 0);
    result->max_abs_err = lab_get_number(a, "max_abs_error");
    result->worst_layer = (int)lab_get_int(worst, "layer", 0);
    result->worst_index = (size_t)lab_get_int(worst, "index", 0);
    result->worst_analytic = lab_get_number(worst, "analytic");
    result->worst_numeric = lab_get_number(worst, "numeric");
    lab_get_text(worst, "param", result->worst_param, sizeof result->worst_param);
    nmzp_val_free(a);
    return 0;
}

/* ------------------------------------------------------ the model's values */

int lab_far_predict(lab_look *k, const float *x, int inputs, float *y, int outputs) {
    lab_calling *far = k->far;
    lab_request r;
    nmzp_val *a = NULL;
    const unsigned char *bytes;
    size_t n = 0;
    int is_whole;
    lab_run_tell(k->x, "computing");
    lab_call_begin(far, &r, "models.predict");
    put_waits(far, &r);
    nmzp_mw_key(&r.w, "inputs");
    nmzp_mw_f32(&r.w, x, (size_t)inputs);
    put_device(far, &r);
    if (ask(far, &r, &a)) return -1;
    bytes = nmzp_bin(nmzp_get(a, "outputs"), &n);
    is_whole = bytes && n >= (size_t)outputs * 4;
    if (is_whole) nmzp_f32_read(bytes, (size_t)outputs, y);
    nmzp_val_free(a);
    return is_whole ? 0 : unreadable(far);
}

static uint32_t le32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* One tensor of the answer into the net: which one, its shape, the columns that are there, and those of each row; the
 * others stay 0. Returns the bytes that it takes; 0 = it does not fit. */
static size_t read_values(nmz_net *net, const unsigned char *p, size_t n) {
    uint32_t layer, param, rank, kept, d;
    nmz_tensor *t;
    size_t columns, rows, r, head;
    if (n < 16) return 0;
    layer = le32(p);
    param = le32(p + 4);
    rank = le32(p + 8);
    head = 16 + 4 * (size_t)rank;
    if (rank < 1 || rank > NMZ_MAX_RANK || head > n || layer >= (uint32_t)nmz_net_layer_count(net) ||
        param >= (uint32_t)nmz_layer_param_count(nmz_net_layer(net, (int)layer)))
        return 0;
    t = nmz_layer_param_value(nmz_net_layer(net, (int)layer), (int)param);
    if (t->rank != (int)rank) return 0;
    for (d = 0; d < rank; d++)
        if ((int)le32(p + 12 + 4 * d) != t->shape[d]) return 0;
    kept = le32(p + head - 4);
    columns = (size_t)t->shape[rank - 1];
    rows = columns ? t->size / columns : 0;
    if (kept > columns || (n - head) / 4 < rows * kept) return 0;
    if (nmz_tensor_reshape(t, t->rank, t->shape) != NMZ_OK) return 0; /* (it has room for its values from now on) */
    memset(t->data, 0, t->size * sizeof *t->data);
    for (r = 0; kept && r < rows; r++) nmzp_f32_read(p + head + r * kept * 4, kept, t->data + r * columns);
    return head + rows * kept * 4;
}

int lab_far_values(lab_look *k, const int *layers, int count, int columns) {
    lab_calling *far = k->far;
    lab_request r;
    nmzp_buf data;
    size_t at = 0, more = 1;
    int i, failed;
    lab_run_tell(k->x, "fetching the values");
    lab_call_begin(far, &r, "models.parameters");
    if (layers) {
        nmzp_mw_key(&r.w, "layers");
        nmzp_mw_arr(&r.w);
        for (i = 0; i < count; i++) nmzp_mw_int(&r.w, layers[i]);
        nmzp_mw_end_arr(&r.w);
    }
    if (columns) nmzp_mw_kint(&r.w, "max_columns", columns);
    nmzp_buf_init(&data);
    failed = fetch(far, &r, NULL, &data);
    while (!failed && more && at < data.len)
        at += more = read_values(k->net, (const unsigned char *)data.data + at, data.len - at);
    if (!failed && at != data.len) failed = unreadable(far);
    nmzp_buf_free(&data);
    return failed;
}

/* ------------------------------------------------ what its layers do */

/* so many numbers of a list, to free; NULL: it is not that */
static double *numbers_of(const nmzp_val *list, size_t n) {
    double *all = list && list->type == NMZP_ARRAY && list->n == n ? calloc(n + 1, sizeof *all) : NULL;
    size_t i;
    for (i = 0; all && i < n; i++) nmzp_num(list->items[i], &all[i]);
    return all;
}

/* what both have: the text, or which part of the training data */
static int inspect(lab_look *k, const char *op, const char *text, nmzp_val **a, int *units, char *dataset, size_t n) {
    const lab_ask *o = &k->x->ask;
    lab_request r;
    if (can(k->far, "model-inspect")) return -1;
    lab_call_begin(k->far, &r, op);
    put_waits(k->far, &r);
    if (text) nmzp_mw_kstr(&r.w, "text", text);
    if (!text && o->from) nmzp_mw_kint(&r.w, "from", o->from);
    if (!text && o->chars) nmzp_mw_kint(&r.w, "chars", o->chars);
    if (k->x->r->way == LAB_WAY_ATTENTION) {
        nmzp_mw_kint(&r.w, "layer", o->layer ? o->layer : 1);
        nmzp_mw_kint(&r.w, "head", o->head ? o->head : 1);
    }
    put_device(k->far, &r);
    if (ask(k->far, &r, a)) return -1;
    *units = (int)lab_get_int(*a, "characters", lab_get_int(*a, "tokens", 0));
    lab_get_text(*a, "dataset", dataset, n);
    return 0;
}

static int read_gates(const nmzp_val *from, nmz_gate_layer *to) {
    const nmzp_val *counts = nmzp_get(from, "hist");
    long long v;
    size_t g, b;
    nmzp_get_bool(from, "lstm", &to->lstm);
    to->layer = (int)lab_get_int(from, "layer", 0);
    to->units = (int)lab_get_int(from, "units", 0);
    to->steps = (long)lab_get_int(from, "steps", 0);
    if (to->units < 1 || !(to->unit_sum = numbers_of(nmzp_get(from, "sums"), 4 * (size_t)to->units))) return -1;
    if (!counts || counts->type != NMZP_ARRAY || counts->n != 4) return -1;
    for (g = 0; g < 4; g++)
        for (b = 0; b < 4; b++) to->hist[g][b] = nmzp_int(nmzp_at(counts->items[g], b), &v) ? (long)v : 0;
    return 0;
}

int lab_far_gates(lab_look *k, const char *text, nmz_gate_stats *out, int *units, char *dataset, size_t n) {
    nmzp_val *a = NULL;
    const nmzp_val *layers;
    size_t i;
    int is_bad;
    if (inspect(k, "models.gates", text, &a, units, dataset, n)) return -1;
    layers = nmzp_get(a, "layers");
    is_bad = !layers || layers->type != NMZP_ARRAY || !(out->layers = calloc(layers->n + 1, sizeof *out->layers));
    for (i = 0; !is_bad && i < layers->n; i++) is_bad = read_gates(layers->items[i], &out->layers[out->n++]);
    nmzp_val_free(a);
    return is_bad ? unreadable(k->far) : 0;
}

static int read_attention(const nmzp_val *from, nmz_attn_layer *to) {
    size_t kinds;
    to->layer = (int)lab_get_int(from, "layer", 0);
    to->heads = (int)lab_get_int(from, "heads", 0);
    to->queries = (long)lab_get_int(from, "queries", 0);
    if (to->heads < 1) return -1;
    kinds = (size_t)to->heads * NMZ_ATTN_PATTERNS;
    to->mass = numbers_of(nmzp_get(from, "mass"), kinds);
    to->base = numbers_of(nmzp_get(from, "base"), kinds);
    to->entropy = numbers_of(nmzp_get(from, "entropy"), (size_t)to->heads);
    to->top = numbers_of(nmzp_get(from, "top"), (size_t)to->heads);
    return to->mass && to->base && to->entropy && to->top ? 0 : -1;
}

/* the first window: its units, and the weights of the head */
static int read_window(const nmzp_val *a, nmz_attn_stats *out, int **ids) {
    const nmzp_val *list = nmzp_get(a, "ids");
    const unsigned char *bytes;
    size_t i, n = list && list->type == NMZP_ARRAY ? list->n : 0, size = 0;
    long long v;
    out->window = (int)lab_get_int(a, "window", 0);
    out->heads = (int)lab_get_int(a, "heads", 0);
    out->T = (int)n;
    if (!n || !(*ids = calloc(n, sizeof **ids))) return -1;
    for (i = 0; i < n; i++) (*ids)[i] = nmzp_int(list->items[i], &v) ? (int)v : 0;
    bytes = nmzp_bin(nmzp_get(a, "weights"), &size);
    if (!bytes) return 0; /* (there is no such head) */
    if (size != n * n * 4 || !(out->weights = malloc(n * n * sizeof *out->weights))) return -1;
    nmzp_f32_read(bytes, n * n, out->weights);
    return 0;
}

int lab_far_attention(lab_look *k, const char *text, nmz_attn_stats *out, int **ids, int *units, char *dataset,
                      size_t n) {
    nmzp_val *a = NULL;
    const nmzp_val *layers;
    size_t i;
    int is_bad;
    if (inspect(k, "models.attention", text, &a, units, dataset, n)) return -1;
    layers = nmzp_get(a, "layers");
    is_bad = read_window(a, out, ids) || !layers || layers->type != NMZP_ARRAY ||
             !(out->layers = calloc(layers->n + 1, sizeof *out->layers));
    for (i = 0; !is_bad && i < layers->n; i++) is_bad = read_attention(layers->items[i], &out->layers[out->n++]);
    nmzp_val_free(a);
    return is_bad ? unreadable(k->far) : 0;
}

/* a number for each step, to free; NULL: there are none (*is_bad: there is something else) */
static double *steps_of(const nmzp_val *a, const char *key, int steps, int *is_bad) {
    const nmzp_val *v = nmzp_get(a, key);
    size_t n = 0;
    const unsigned char *bytes = nmzp_bin(v, &n);
    double *all;
    if (!v || nmzp_is_nil(v)) return NULL;
    all = bytes && n == (size_t)steps * 8 ? malloc(n) : NULL;
    if (all) nmzp_f64_read(bytes, (size_t)steps, all);
    else *is_bad = 1;
    return all;
}

int lab_far_survival(lab_look *k, const char *model, const int *ids, int steps, nmz_survival *out, double *loss) {
    lab_request r;
    nmzp_val *a = NULL;
    const unsigned char *kept;
    size_t n = 0;
    int is_bad = 0;
    if (can(k->far, "trace-views")) return -1;
    lab_request_begin(&r, "models.survival", k->far->v->project);
    nmzp_mw_kstr(&r.w, "name", model);
    nmzp_mw_key(&r.w, "ids");
    nmzp_mw_i32(&r.w, ids, (size_t)steps + 1);
    nmzp_mw_kint(&r.w, "layer", k->x->ask.layer ? k->x->ask.layer : 1);
    put_device(k->far, &r);
    if (ask(k->far, &r, &a)) return -1;
    out->T = (int)lab_get_int(a, "steps", 0);
    out->layer = (int)lab_get_int(a, "layer", 0);
    out->units = (int)lab_get_int(a, "units", 0);
    *loss = lab_get_number(a, "loss");
    lab_get_text(a, "kind", out->kind, sizeof out->kind);
    out->h = steps_of(a, "h", steps, &is_bad);
    out->c = steps_of(a, "c", steps, &is_bad);
    out->gate_prod = steps_of(a, "gate_prod", steps, &is_bad);
    out->x = steps_of(a, "x", steps, &is_bad);
    kept = nmzp_bin(nmzp_get(a, "n_keep"), &n);
    if (kept && n == (size_t)steps * 4 && (out->n_keep = malloc(n))) nmzp_i32_read(kept, (size_t)steps, out->n_keep);
    is_bad |= out->T != steps || !out->h || out->layer < 0 ||
              (strcmp(out->kind, "gpt") && out->layer >= nmz_net_layer_count(k->net) &&
               !strcmp(model, k->x->r->base.model));
    nmzp_val_free(a);
    return is_bad ? unreadable(k->far) : 0;
}

/* --------------------------------------------------------- the importance */

void lab_importance_clear(nmz_importance *imp) {
    int i;
    for (i = 0; imp->names && i < imp->n_groups; i++) SDL_free(imp->names[i]);
    free(imp->names);
    free(imp->size);
    free(imp->delta);
    free(imp->ci);
    free(imp->weight);
    free(imp->seeds);
    free(imp->repeat_delta);
    free(imp->target_base);
    free(imp->target_delta);
    free(imp->target_ci);
    memset(imp, 0, sizeof *imp);
}

/* a group's value for each target into its place */
static void read_each(const nmzp_val *list, double *to, size_t n) {
    size_t i;
    for (i = 0; i < n; i++)
        if (!list || list->type != NMZP_ARRAY || i >= list->n || !nmzp_num(list->items[i], &to[i])) to[i] = NAN;
}

/* what every group has besides, in newer servers */
static int read_details(const nmzp_val *result, const nmzp_val *groups, nmz_importance *imp) {
    const nmzp_val *seeds = nmzp_get(result, "seeds"), *base = nmzp_get(result, "target_base");
    const size_t n = groups->n, targets = base && base->type == NMZP_ARRAY ? base->n : 0;
    size_t i;
    long long v;
    if (seeds && seeds->type == NMZP_ARRAY && seeds->n && (int)seeds->n == imp->repeats) {
        imp->seeds = calloc(seeds->n, sizeof *imp->seeds);
        for (i = 0; imp->seeds && i < seeds->n; i++) imp->seeds[i] = nmzp_int(seeds->items[i], &v) ? (uint64_t)v : 0;
        if (!imp->seeds) return -1;
    }
    if (!targets) return 0;
    imp->target_base = calloc(targets, sizeof *imp->target_base);
    imp->target_delta = calloc(n * targets, sizeof *imp->target_delta);
    if (nmzp_get(groups->items[0], "targets_ci95")) imp->target_ci = calloc(n * targets, sizeof *imp->target_ci);
    if (!imp->target_base || !imp->target_delta) return -1;
    imp->n_targets = (int)targets;
    read_each(base, imp->target_base, targets);
    for (i = 0; i < n; i++) {
        read_each(nmzp_get(groups->items[i], "targets"), imp->target_delta + i * targets, targets);
        if (imp->target_ci)
            read_each(nmzp_get(groups->items[i], "targets_ci95"), imp->target_ci + i * targets, targets);
    }
    return 0;
}

static int read_ranking(lab_calling *far, const nmzp_val *result, nmz_importance *imp) {
    const nmzp_val *groups = nmzp_get(result, "groups");
    const size_t n = groups && groups->type == NMZP_ARRAY ? groups->n : 0;
    size_t i;
    if (!n) return unreadable(far);
    imp->names = calloc(n, sizeof *imp->names);
    imp->size = calloc(n, sizeof *imp->size);
    imp->delta = calloc(n, sizeof *imp->delta);
    imp->ci = calloc(n, sizeof *imp->ci);
    imp->weight = calloc(n, sizeof *imp->weight);
    if (!imp->names || !imp->size || !imp->delta || !imp->ci || !imp->weight) return lab_no_memory(far->e);
    imp->n_groups = (int)n;
    imp->samples = (int)lab_get_int(result, "samples", 0);
    imp->repeats = (int)lab_get_int(result, "repeats", 0);
    imp->base_loss = lab_get_number(result, "base_loss");
    imp->scale_ratio = lab_get_number(result, "scale_ratio");
    for (i = 0; i < n; i++) {
        const nmzp_val *g = groups->items[i];
        const char *name = nmzp_get_str(g, "name");
        imp->names[i] = SDL_strdup(name ? name : "?");
        imp->size[i] = (int)lab_get_int(g, "inputs", 0);
        imp->delta[i] = lab_get_number(g, "delta");
        imp->ci[i] = lab_get_number(g, "ci95");
        imp->weight[i] = lab_get_number(g, "weight_rms");
        if (!imp->names[i]) return lab_no_memory(far->e);
    }
    return read_details(result, groups, imp) ? lab_no_memory(far->e) : 0;
}

static int start_importance(lab_calling *far, const char *groups) {
    lab_run *x = far->x;
    const lab_ask *a = &x->ask;
    lab_request r;
    nmzp_val *answer = NULL;
    lab_request_begin(&r, "jobs.importance", far->v->project);
    nmzp_mw_kstr(&r.w, "model", x->r->base.model);
    nmzp_mw_kstr(&r.w, "dataset", far->data);
    if (groups) nmzp_mw_kstr(&r.w, "groups", groups);
    if (a->repeats) nmzp_mw_kint(&r.w, "repeats", a->repeats);
    if (a->o.has_seed) nmzp_mw_kint(&r.w, "seed", (long long)a->o.seed);
    if (a->o.limit > 0) nmzp_mw_kint(&r.w, "limit", a->o.limit);
    if (a->drawn) nmzp_mw_kint(&r.w, "sample", a->drawn);
    if (a->o.header >= 0) nmzp_mw_kbool(&r.w, "header", a->o.header);
    lab_put_selection(&r.w, &a->o, 0);
    put_device(far, &r);
    put_waits(far, &r);
    lab_put_queue(&r.w, &a->o);
    if (lab_call_ask(far, &r, &answer)) return -1;
    lab_get_text(answer, "id", x->out->job, sizeof x->out->job);
    nmzp_val_free(answer);
    return 0;
}

int lab_far_importance(lab_look *k, const char *groups, nmz_importance *out, int *is_there) {
    lab_calling *far = k->far;
    nmzp_val *job = NULL;
    int status;
    if (can(far, "importance-jobs") || (k->x->ask.drawn && can(far, "importance-partial"))) return -1;
    lab_library_unlock(); /* (the job may take long) */
    status = lab_call_bring(far, 1) || start_importance(far, groups) ? -1 : lab_call_follow(far, &job);
    lab_library_lock();
    if (!status) {
        *is_there = 1;
        status = read_ranking(far, nmzp_get(job, "result"), out);
    }
    nmzp_val_free(job);
    return status < 0 ? -1 : 0;
}
