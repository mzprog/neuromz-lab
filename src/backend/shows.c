/* shows.c — the parts of a model, as the neuromz program's `show` prints them: its weights, filters, vocabulary and
 * parameters, and one row of data as the model sees it. */
#include "look.h"

#include "loader.h"
#include "trainer.h"

#include <neuromz_layer.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define COLUMNS 12        /* of the weights, and of a window */
#define FILTERS_IN_ROW 8
#define SHOWN_FILTERS 4   /* with their values */
#define SHOWN_TOKENS 512
#define TOKEN_WIDTH 12
#define SHOWN_VALUES 32   /* of a row */
#define SHOWN_CLASSES 20

/* ------------------------------------------------------------- weights */

static void format_shape(const nmz_tensor *v, char *out, size_t n) {
    int d;
    size_t w = 0;
    out[0] = '\0';
    for (d = 0; d < v->rank && w < n; d++) w += (size_t)snprintf(out + w, n - w, "%s%d", d ? "x" : "", v->shape[d]);
}

/* every value, a line for each */
static int save_weights(lab_look *k) {
    char path[1024], shape[96];
    long long total = 0;
    int i, j;
    size_t at;
    FILE *f = lab_look_create(k, path, sizeof path);
    if (!f) return -1;
    fprintf(f, "layer,tensor,shape,index,value\n");
    for (i = 0; i < nmz_net_layer_count(k->net); i++) {
        nmz_layer *l = nmz_net_layer(k->net, i);
        for (j = 0; j < nmz_layer_param_count(l); j++) {
            const nmz_tensor *v = nmz_layer_param_value(l, j);
            format_shape(v, shape, sizeof shape);
            for (at = 0; at < v->size; at++)
                fprintf(f, "%d,%s,%s,%zu,%.9g\n", i, nmz_layer_param_name(l, j), shape, at, (double)v->data[at]);
            total += (long long)v->size;
        }
    }
    if (lab_look_finish(k, f, path)) return -1;
    if (k->x->ask.verbose)
        lab_text_say(&k->x->text, "Wrote %lld parameters to %s (layer,tensor,shape,index,value; %%.9g)\n", total,
                     k->x->ask.out);
    lab_look_say_file(k, "weights", path);
    return 0;
}

static void say_tensor(lab_look *k, const char *name, const nmz_tensor *v) {
    const int columns = k->x->ask.full ? 0 : COLUMNS;
    nmz_tensor flat = *v;
    if (v->rank <= 2) {
        nmz_explain_matrix(name, v, 0, columns, &k->eo, lab_look_line, k);
        return;
    }
    flat.rank = 2; /* a kernel for each filter and channel, one below the other */
    flat.shape[0] = v->shape[0] * v->shape[1] * v->shape[2];
    flat.shape[1] = v->shape[3];
    lab_text_say(&k->x->text, "  %s  (%d filters x %d channels, rows grouped by filter/channel, %d rows each)\n", name,
                 v->shape[0], v->shape[1], v->shape[2]);
    nmz_explain_matrix(NULL, &flat, 0, columns, &k->eo, lab_look_line, k);
}

int lab_look_weights(lab_look *k) {
    char name[64];
    int i, j;
    if (k->far && lab_far_values(k, NULL, 0, k->x->ask.out || k->x->ask.full ? 0 : COLUMNS)) return -1;
    if (k->x->ask.out) return save_weights(k);
    if (lab_look_describe(k)) return -1;
    for (i = 0; i < nmz_net_layer_count(k->net); i++) {
        nmz_layer *l = nmz_net_layer(k->net, i);
        for (j = 0; j < nmz_layer_param_count(l); j++) {
            snprintf(name, sizeof name, "[layer %d] %s", i, nmz_layer_param_name(l, j));
            say_tensor(k, name, nmz_layer_param_value(l, j));
        }
    }
    return 0;
}

/* ------------------------------------------------------------- filters */

/* one line of a filter's picture, on its own scale */
static void say_heat(lab_look *k, const float *kernel, int size, int width, int y) {
    double low = (double)kernel[0], high = low;
    int i;
    for (i = 1; i < size; i++) {
        low = fmin(low, (double)kernel[i]);
        high = fmax(high, (double)kernel[i]);
    }
    lab_text_say(&k->x->text, "|");
    for (i = 0; i < width; i++) {
        char c = nmz_explain_heat((double)kernel[y * width + i], low, high);
        lab_text_say(&k->x->text, "%c%c", c, c);
    }
    lab_text_say(&k->x->text, "|  ");
}

static void say_filters(lab_look *k, int layer, const nmz_tensor *w) {
    const int count = w->shape[0], channels = w->shape[1], high = w->shape[2], wide = w->shape[3];
    const size_t step = (size_t)channels * (size_t)high * (size_t)wide; /* from one filter to the next */
    lab_text *t = &k->x->text;
    int first, f, y;
    lab_text_say(t, "[layer %d] conv2d: %d filters of %dx%d over %d channel(s)   (each filter scaled to its own "
                    "min..max: ' ' lowest, '@' highest)\n", layer, count, high, wide, channels);
    if (channels > 1)
        lab_text_say(t, "  input channel 1 of %d (each filter has one %dx%d kernel per input channel)\n", channels,
                     high, wide);
    for (first = 0; first < count; first += FILTERS_IN_ROW) {
        int end = first + FILTERS_IN_ROW < count ? first + FILTERS_IN_ROW : count;
        lab_text_say(t, "  ");
        for (f = first; f < end; f++) lab_text_say(t, " f%-*d", wide * 2 + 3, f + 1);
        lab_text_say(t, "\n");
        for (y = 0; y < high; y++) {
            lab_text_say(t, "  ");
            for (f = first; f < end; f++) say_heat(k, w->data + (size_t)f * step, high * wide, wide, y);
            lab_text_say(t, "\n");
        }
    }
    for (f = 0; f < count && f < SHOWN_FILTERS; f++) {
        const float *kernel = w->data + (size_t)f * step;
        lab_text_say(t, "  filter %d, channel 1, row by row:", f + 1);
        for (y = 0; y < high * wide; y++)
            lab_text_say(t, "%s%6.3f%s", y % wide ? " " : "  [", (double)kernel[y], y % wide == wide - 1 ? "]" : "");
        lab_text_say(t, "\n");
    }
    if (count > SHOWN_FILTERS) lab_text_say(t, "  (use `show weights` for every value)\n");
}

int lab_look_filters(lab_look *k) {
    const int n = nmz_net_layer_count(k->net);
    int i, count = 0, failed, *all = calloc((size_t)n + 1, sizeof *all);
    if (!all) return lab_look_no_memory(k);
    for (i = 0; i < n; i++)
        if (!strcmp(nmz_layer_type(nmz_net_layer(k->net, i)), "conv2d")) all[count++] = i;
    failed = k->far && count && lab_far_values(k, all, count, 0);
    for (i = 0; !failed && i < count; i++)
        say_filters(k, all[i], nmz_layer_param_value(nmz_net_layer(k->net, all[i]), 0));
    free(all);
    return failed ? -1 : 0;
}

/* --------------------------------------------------------- the vocabulary */

/* a token in its column: a long one is cut */
static void say_token(lab_look *k, int id) {
    char label[176];
    int width, i, count = 0;
    nmz_net_unit_label(k->net, id, k->eo.ascii, label, 160);
    width = lab_look_width(label);
    if (width > TOKEN_WIDTH) {
        for (i = 0; label[i]; i++)
            if (((unsigned char)label[i] & 0xC0) != 0x80 && ++count == TOKEN_WIDTH) break;
        snprintf(label + i, sizeof label - (size_t)i, "%s", lab_look_sign(k, "…", "~"));
        width = TOKEN_WIDTH;
    }
    lab_text_say(&k->x->text, "  %6d %s%*s", id, label, TOKEN_WIDTH - width, "");
}

static void say_tokens(lab_look *k, const nmz_bpe *b) {
    const int n = nmz_bpe_size(b), special = nmz_bpe_special_count(b);
    const int shown = k->x->ask.full || n < SHOWN_TOKENS ? n : SHOWN_TOKENS;
    lab_text *t = &k->x->text;
    char label[160];
    int i;
    lab_text_say(t, "Vocabulary: %d tokens (byte-level BPE: %d merges, %d special token%s); a token shows its text, "
                    "%s = a space, \\xNN a byte that is no whole character\n", n, nmz_bpe_merge_count(b), special,
                 special == 1 ? "" : "s", lab_look_sign(k, "␣", "_"));
    if (special) lab_text_say(t, "  special:");
    for (i = 0; i < special; i++)
        lab_text_say(t, " %d %s", nmz_bpe_special_id(b, i),
                     nmz_net_unit_label(k->net, nmz_bpe_special_id(b, i), k->eo.ascii, label, sizeof label));
    if (special) lab_text_say(t, "\n");
    for (i = 0; i < shown; i++) {
        say_token(k, i);
        if (i % 4 == 3 || i == shown - 1) lab_text_say(t, "\n");
    }
    if (shown < n) lab_text_say(t, "  %s %d more tokens (--full lists all)\n", lab_look_sign(k, "…", "..."), n - shown);
}

static void say_characters(lab_look *k, const nmz_vocab *v) {
    lab_text *t = &k->x->text;
    unsigned long long total = 0, most = 1;
    char label[160];
    int i;
    for (i = 0; i < v->size; i++) {
        total += v->counts[i];
        if (v->counts[i] > most) most = v->counts[i];
    }
    lab_text_say(t, "Vocabulary: %d characters (Unicode code points), %llu occurrences in the training text%s\n",
                 v->size, total, v->items ? "; ⏎ = end of an item" : "");
    if (v->normalize)
        lab_text_say(t, "Text normalization: %s%s%s (applied to every text the model reads)\n",
                     v->normalize & NMZ_TEXT_STRIP_DIACRITICS ? "tashkeel and tatweel removed" : "",
                     v->normalize == NMZ_TEXT_NORMALIZE_ALL ? ", " : "",
                     v->normalize & NMZ_TEXT_UNIFY_ALEF ? "alef forms written as bare alef" : "");
    lab_text_say(t, "  %4s  %-6s  %-8s %10s  %6s\n", "id", "char", "code", "count", "share");
    for (i = 0; i < v->size; i++) {
        int width;
        nmz_net_unit_label(k->net, i, k->eo.ascii, label, sizeof label);
        width = lab_look_width(label);
        lab_text_say(t, "  %4d  %s%*s  U+%04X   %10llu  %5.1f%%  ", i, label, width < 6 ? 6 - width : 0, "",
                     (unsigned)v->codepoints[i], (unsigned long long)v->counts[i],
                     total ? 100.0 * (double)v->counts[i] / (double)total : 0.0);
        lab_look_bar(k, "#", (int)(30.0 * (double)v->counts[i] / (double)most + 0.5));
        lab_text_say(t, "\n");
    }
}

int lab_look_vocab(lab_look *k) {
    const nmz_vocab *v = nmz_net_vocab(k->net);
    if (v) say_characters(k, v);
    else if (nmz_net_tokenizer(k->net)) say_tokens(k, nmz_net_tokenizer(k->net));
    else return lab_run_fail(k->x, LAB_PART_MODEL, "This model has no vocabulary: it is not a text model");
    return 0;
}

/* --------------------------------------------------------- the parameters */

enum { EMBEDDING, POSITIONS, ATTENTION, FEED_FORWARD, NORMS, OUTPUT, RECURRENT, CONVOLUTION, OTHER, COMPONENTS };

static int component_of(const nmz_layer *l, const char *name) {
    const char *t = nmz_layer_type(l);
    if (!strcmp(t, "embedding")) return EMBEDDING;
    if (!strcmp(t, "posenc")) return POSITIONS;
    if (!strcmp(t, "layernorm") || !strncmp(name, "ln", 2)) return NORMS;
    if (!strcmp(t, "attention") || !strncmp(name, "attn.", 5)) return ATTENTION;
    if (!strcmp(t, "ffn") || !strncmp(name, "ffn.", 4)) return FEED_FORWARD;
    if (!strcmp(t, "dense") || !strcmp(t, "tied_output")) return OUTPUT;
    if (nmz_layer_is_recurrent(l)) return RECURRENT;
    return !strcmp(t, "conv2d") ? CONVOLUTION : OTHER;
}

static double share_of(size_t part, size_t all) { return (double)part / (double)(all ? all : 1); }

static void say_components(lab_look *k, const size_t *sums, size_t total) {
    static const char *const names[COMPONENTS] = {"embedding", "positions", "attention", "feed-forward", "layernorm",
                                                  "output",    "recurrent", "convolution", "other"};
    int c;
    lab_text_say(&k->x->text, "\n  by component:\n");
    for (c = 0; c < COMPONENTS; c++) {
        double share = share_of(sums[c], total);
        if (!sums[c]) continue;
        lab_text_say(&k->x->text, "  %-13s %10zu %6.1f%%  ", names[c], sums[c], 100.0 * share);
        lab_look_bar(k, lab_look_sign(k, "█", "#"), (int)(40.0 * share + 0.5));
        lab_text_say(&k->x->text, "\n");
    }
}

int lab_look_params(lab_look *k) {
    const size_t total = nmz_net_param_count(k->net);
    const int decays_all = nmz_net_train_config(k->net)->decay_all, context = nmz_net_context_length(k->net);
    lab_text *t = &k->x->text;
    size_t sums[COMPONENTS] = {0};
    char path[1200], shape[96];
    int i, j, tied = -1;
    if (k->far) snprintf(path, sizeof path, "the network");
    else lab_trainer_find(k->x->r->base.folder, k->x->r->base.model, path, sizeof path);
    lab_text_say(t, "Parameters of %s: %zu in total\n\n", path, total);
    lab_text_say(t, "  %-5s %-12s %-12s %-14s %10s %7s  %s\n", "layer", "type", "name", "shape", "count", "share",
                 "AdamW decay");
    for (i = 0; i < nmz_net_layer_count(k->net); i++) {
        nmz_layer *l = nmz_net_layer(k->net, i);
        if (!strcmp(nmz_layer_type(l), "tied_output")) tied = i;
        for (j = 0; j < nmz_layer_param_count(l); j++) {
            const nmz_tensor *v = nmz_layer_param_value(l, j);
            const char *name = nmz_layer_param_name(l, j);
            format_shape(v, shape, sizeof shape);
            sums[component_of(l, name)] += v->size;
            lab_text_say(t, "  %-5d %-12s %-12s %-14s %10zu %6.1f%%  %s\n", i, nmz_layer_type(l), name, shape, v->size,
                         100.0 * share_of(v->size, total), nmz_layer_param_decays(l, j, decays_all) ? "yes" : "no");
        }
    }
    say_components(k, sums, total);
    if (tied >= 0 && k->eo.legend) {
        const nmz_tensor *e = nmz_layer_param_value(nmz_net_layer(k->net, 0), 0);
        lab_text_say(t, "\n  The output (layer %d) reuses the embedding matrix: its %d x %d weights are counted once, "
                        "under\n  embedding; without tying the output would add another %zu.\n",
                     tied, e->shape[0], e->shape[1], e->size);
    }
    if (context > 0)
        lab_text_say(t, "  Context window: %d positions. \"AdamW decay\" = whether weight decay applies (%s).\n",
                     context, decays_all ? "--decay-all: every parameter" : "weight matrices only");
    return 0;
}

/* ------------------------------------------------------- one row of data */

/* a row as it is read, and as the model's normalization makes it */
typedef struct row {
    nmz_dataset *d;
    float *x, *raw, *normalized; /* raw NULL: the window is not scaled */
    int number;                  /* 1: the first one */
    int is_normalized;
} row;

static int normalize(const nmz_net *net, const float *x, int n, float *out) {
    int fitted = 0, groups = 0, i;
    const float *offset = NULL, *scale = NULL;
    if (nmz_net_normalization(net, &fitted, &groups, &offset, &scale) == NMZ_NORM_NONE || !fitted || groups < 1 ||
        !offset || !scale)
        return 0;
    for (i = 0; i < n; i++) { /* a group for each value, or for each feature: the last dimension */
        int g = groups == n ? i : i % groups;
        out[i] = (x[i] - offset[g]) * scale[g];
    }
    return 1;
}

static int load(lab_look *k, const lab_order *o, nmz_dataset **d) {
    lab_run *x = k->x;
    lab_loading how = {0};
    how.validates = 1;
    how.seed = 1;
    how.inputs_only = how.wants_names = o->inputs || o->targets || o->windowed;
    how.limit = how.inputs_only ? 0 : x->ask.sample;
    *x->part = x->ask.data_part;
    if (lab_load(k->net, o, x->t, o->data.all[0], &how, d, x->err, x->errn)) return -1;
    if (x->ask.sample > (*d)->n_samples)
        return lab_run_fail(x, lab_run_part(x, "sample"), "The data has only %d row%s", (*d)->n_samples,
                            (*d)->n_samples == 1 ? "" : "s");
    *x->part = LAB_PART_NONE;
    return 0;
}

/* the same window, as it is in the file */
static int load_raw(lab_look *k, row *w) {
    lab_order o = k->x->ask.o;
    nmz_dataset *d = NULL;
    int failed;
    if (!o.windowed || (o.window.scale == NMZ_WSCALE_NONE && !o.window.scale_only)) return 0;
    o.window.scale = NMZ_WSCALE_NONE;
    o.window.scale_only = o.window.scale_columns = o.window.scale_ref = o.window.target_modes = NULL;
    o.window.has_range = o.window.scale_targets = 0;
    failed = load(k, &o, &d);
    if (!failed && !(w->raw = calloc((size_t)d->n_inputs + 1, sizeof *w->raw))) failed = lab_look_no_memory(k);
    if (!failed && nmz_dataset_inputs(d, NULL, w->number - 1, 1, w->raw) != NMZ_OK)
        failed = lab_look_failed(k, LAB_PART_NONE);
    nmz_dataset_free(d);
    return failed;
}

static int read_row(lab_look *k, row *w) {
    size_t n;
    if (load(k, &k->x->ask.o, &w->d) || load_raw(k, w)) return -1;
    n = (size_t)w->d->n_inputs + 1;
    w->x = calloc(n, sizeof *w->x);
    w->normalized = calloc(n, sizeof *w->normalized);
    if (!w->x || !w->normalized) return lab_look_no_memory(k);
    if (nmz_dataset_inputs(w->d, NULL, w->number - 1, 1, w->x) != NMZ_OK) return lab_look_failed(k, LAB_PART_NONE);
    w->is_normalized = w->d->sample_rank != 3 && normalize(k->net, w->x, w->d->n_inputs, w->normalized);
    return 0;
}

static void say_values(lab_look *k, const char *title, const float *x, int n) {
    int i;
    lab_text_say(&k->x->text, "  %s:", title);
    for (i = 0; i < n && i < SHOWN_VALUES; i++) lab_text_say(&k->x->text, " %g", (double)x[i]);
    lab_text_say(&k->x->text, n > SHOWN_VALUES ? " ...\n" : "\n");
}

/* a window: a line for each of its rows */
static void say_window(lab_look *k, const char *title, const float *x, const nmz_dataset *d) {
    const int rows = d->sample_shape[0], features = d->sample_shape[1], shown = features < COLUMNS ? features : COLUMNS;
    const char *end = features > shown ? " ...\n" : "\n";
    lab_text *t = &k->x->text;
    int r, f;
    lab_text_say(t, "  %s:\n  %5s", title, "row");
    for (f = 0; f < shown; f++)
        lab_text_say(t, " %12.12s",
                     d->input_names && f < d->n_input_names && d->input_names[f] ? d->input_names[f] : "");
    lab_text_say(t, "%s", end);
    for (r = 0; r < rows; r++) {
        if (r == 20 && rows > 40) { /* the first and the last ones */
            lab_text_say(t, "  %5s (%d more rows; --json has them all)\n", "...", rows - 40);
            r = rows - 20;
        }
        lab_text_say(t, "  %5d", r + 1);
        for (f = 0; f < shown; f++) lab_text_say(t, " %12.6g", (double)x[(size_t)r * (size_t)features + (size_t)f]);
        lab_text_say(t, "%s", end);
    }
}

/* one of the set's images, in characters */
static void say_picture(lab_look *k, const float *x, int high, int wide) {
    lab_text *t = &k->x->text;
    int r, c;
    lab_text_say(t, "  +");
    lab_look_bar(k, "--", wide);
    lab_text_say(t, "+\n");
    for (r = 0; r < high; r++) {
        lab_text_say(t, "  |");
        for (c = 0; c < wide; c++) {
            char heat = nmz_explain_heat((double)x[r * wide + c], 0.0, 255.0);
            lab_text_say(t, "%c%c", heat, heat);
        }
        lab_text_say(t, "|\n");
    }
    lab_text_say(t, "  +");
    lab_look_bar(k, "--", wide);
    lab_text_say(t, "+\n");
}

static int best_of(const float *y, int n) {
    int i, best = 0;
    for (i = 1; i < n; i++)
        if (y[i] > y[best]) best = i;
    return best;
}

static void say_row(lab_look *k, const row *w) {
    const nmz_dataset *d = w->d;
    lab_text *t = &k->x->text;
    int fitted = 0;
    lab_text_say(t, "Sample %d of %s", w->number, k->x->ask.o.data.all[0]);
    if (d->n_classes)
        lab_text_say(t, ", label %s", d->class_names[best_of(d->y + (size_t)(w->number - 1) * (size_t)d->n_outputs,
                                                             d->n_outputs)]);
    lab_text_say(t, "\n");
    if (d->sample_rank == 3) {
        say_picture(k, w->x, d->sample_shape[1], d->sample_shape[2]);
        return;
    }
    if (d->sample_rank == 2) {
        if (w->raw) say_window(k, "raw (the file's rows)", w->raw, d);
        say_window(k, w->raw ? "scaled (the window's scaling)" : "inputs", w->x, d);
        if (w->is_normalized)
            say_window(k, "normalized (the model's input normalization: what the first layer reads)", w->normalized, d);
    } else {
        say_values(k, "inputs", w->x, d->n_inputs);
        if (w->is_normalized) say_values(k, "normalized", w->normalized, d->n_inputs);
    }
    if (!w->is_normalized && nmz_net_normalization(k->net, &fitted, NULL, NULL, NULL) == NMZ_NORM_NONE)
        lab_text_say(t, "  (the model normalizes nothing: its first layer reads these values)\n");
}

/* Its outputs are classes: by the loss, or when all targets of the data are 0 or 1. */
static int has_classes(const nmz_net *net, const nmz_dataset *d) {
    size_t i, n = (size_t)d->n_samples * (size_t)d->n_outputs;
    if (nmz_net_loss_kind(net) == NMZ_LOSS_CROSS_ENTROPY) return 1;
    if (!d->y) return 0;
    for (i = 0; i < n; i++)
        if (d->y[i] < 0.0f || d->y[i] > 1.0f || (d->y[i] > 0.0f && d->y[i] < 1.0f)) return 0;
    return 1;
}

static void say_answer(lab_look *k, const row *w, const float *y, int n) {
    const nmz_dataset *d = w->d;
    const int has_names = nmz_net_class_count(k->net) == n, best = best_of(y, n);
    lab_text *t = &k->x->text;
    int i;
    if (!has_classes(k->net, d)) {
        say_values(k, "outputs", y, n);
        if (d->y && d->n_outputs == n) say_values(k, "targets", d->y + (size_t)(w->number - 1) * (size_t)n, n);
        return;
    }
    lab_text_say(t, "  prediction: %s (%.1f%%)\n", has_names ? nmz_net_class_name(k->net, best) : "",
                 100.0 * (double)y[best]);
    for (i = 0; i < n && n <= SHOWN_CLASSES; i++) {
        lab_text_say(t, "  %6s %6.2f%% ", has_names ? nmz_net_class_name(k->net, i) : "", 100.0 * (double)y[i]);
        lab_look_bar(k, "#", (int)((double)(y[i] * 40) + 0.5));
        lab_text_say(t, "%s\n", i == best ? "  <" : "");
    }
}

int lab_look_row(lab_look *k) {
    const int n = nmz_net_output_size(k->net);
    float *y = calloc((size_t)n + 1, sizeof *y);
    row w = {0};
    int failed;
    w.number = k->x->ask.sample;
    lab_run_tell(k->x, "reading the data");
    failed = y ? read_row(k, &w) : lab_look_no_memory(k);
    if (!failed && k->far) failed = lab_far_predict(k, w.x, w.d->n_inputs, y, n);
    else if (!failed && nmz_net_predict(k->net, w.x, y) != NMZ_OK) failed = lab_look_failed(k, LAB_PART_NONE);
    if (!failed) {
        say_row(k, &w);
        say_answer(k, &w, y, n);
    }
    nmz_dataset_free(w.d);
    free(w.x);
    free(w.raw);
    free(w.normalized);
    free(y);
    return failed ? -1 : 0;
}
