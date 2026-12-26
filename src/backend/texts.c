/* texts.c — what the layers of a text model do with a text, as the neuromz program shows it: its gates, its attention,
 * and how far back the gradient of several models reaches. */
#include "look.h"

#include "platform.h"
#include "trainer.h"

#include <neuromz_layer.h>

#include <SDL3/SDL.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define GATE_CHARACTERS 20000 /* of a file, when it is not said how many; */
#define ATTENTION_CHARACTERS 4000
#define COMPARED_CHARACTERS 65
#define OWN_CHARACTERS 2000 /* and of the model's training data */

/* ------------------------------------------------------------ the text */

typedef struct source {
    char *text;       /* to free */
    size_t length;
    const char *file; /* that it is from; NULL: it was written */
} source;

/* the place of a character, by its number; the end: there are fewer */
static size_t place_of(const char *text, size_t n, long number) {
    size_t i;
    for (i = 0; i < n; i++)
        if (((unsigned char)text[i] & 0xC0) != 0x80 && number-- == 0) break;
    return i;
}

/* The text of the command, or a part of its file. own: of the model's training data, if there is neither. */
static int read_source(lab_look *k, long most, int own, source *s) {
    const lab_ask *a = &k->x->ask;
    const char *data = own ? nmz_net_data_path(k->net) : NULL;
    const int data_part = a->o.data.count ? a->data_part : LAB_PART_GIVEN;
    char path[1200], *all;
    size_t n = 0, from;
    long count = a->chars ? a->chars : most;
    if (k->x->prime && *k->x->prime) {
        s->text = SDL_strdup(k->x->prime);
        s->length = strlen(k->x->prime);
        return s->text ? 0 : lab_look_no_memory(k);
    }
    s->file = a->o.data.count ? a->o.data.all[0] : data;
    if (!s->file) return lab_run_fail(k->x, LAB_PART_GIVEN, "Write a text, or choose a file with one");
    lab_platform_resolve(s->file, "", path, sizeof path);
    all = SDL_LoadFile(path, &n);
    if (!all && !a->o.data.count)
        return lab_run_fail(k->x, LAB_PART_GIVEN, "The model was trained on %s, which is not there any more: write a "
                                                  "text, or choose a file with one", s->file);
    if (!all) return lab_run_fail(k->x, data_part, "%s cannot be read: %s", s->file, SDL_GetError());
    if (!a->o.data.count && !a->chars) count = OWN_CHARACTERS < most ? OWN_CHARACTERS : most;
    if (!a->o.data.count)
        lab_text_say(&k->x->text, "(no --text or --data: using %ld characters of the training data, %s)\n", count,
                     s->file);
    from = place_of(all, n, a->from);
    s->length = place_of(all + from, n - from, count);
    s->text = malloc(s->length + 1);
    if (s->text) memcpy(s->text, all + from, s->length);
    if (s->text) s->text[s->length] = '\0';
    SDL_free(all);
    if (!s->text) return lab_look_no_memory(k);
    return s->length ? 0
                     : lab_run_fail(k->x, lab_run_part(k->x, "--from"), "%s has fewer characters than that", s->file);
}

/* a server's model without a text: the server has its training data */
static int is_of_server(const lab_look *k) {
    return k->far && !(k->x->prime && *k->x->prime) && !k->x->ask.o.data.count;
}

static void say_dataset(lab_look *k, int units, const char *dataset) {
    lab_text_say(&k->x->text, "(no --text or --data: using %d %s of the training data, dataset %s on the server)\n",
                 units, nmz_net_unit_name(k->net, 1), dataset);
}

/* " of rain.txt" */
static void say_source(lab_look *k, const source *s, const char *dataset) {
    const char *name = s->file ? s->file : dataset;
    if (*name) lab_text_say(&k->x->text, " of %s", name);
}

/* ----------------------------------------------------------- the gates */

static int count_gates(lab_look *k, const source *s, nmz_gate_stats *stats, int *units) {
    int failed, *ids = lab_look_encode(k, k->net, s->text, s->length, units, "the model");
    if (!ids) return -1;
    failed = *units < 1 ? lab_run_fail(k->x, LAB_PART_GIVEN, "The text is empty") : 0;
    if (!failed && nmz_net_gate_stats(k->net, ids, *units, stats) != NMZ_OK) failed = lab_look_failed(k, LAB_PART_NONE);
    free(ids);
    return failed;
}

int lab_look_gates(lab_look *k) {
    source s = {0};
    nmz_gate_stats stats = {0};
    char dataset[80] = "", time[40];
    int units = 0, is_far = is_of_server(k), failed;
    lab_run_tell(k->x, "computing");
    failed = !is_far && read_source(k, GATE_CHARACTERS, !k->far, &s);
    if (!failed)
        failed = k->far ? lab_far_gates(k, s.text, &stats, &units, dataset, sizeof dataset)
                        : count_gates(k, &s, &stats, &units);
    if (!failed) {
        if (is_far) say_dataset(k, units, dataset);
        lab_look_time(k, time, sizeof time);
        lab_text_say(&k->x->text, "Gate activity over %d %s", units, nmz_net_unit_name(k->net, 1));
        say_source(k, &s, dataset);
        lab_text_say(&k->x->text, " (evaluation mode, state carried through the text, %s)\nA gate value is a fraction: "
                                  "0 = closed (blocks), 1 = open (passes everything).\n", time);
        if (nmz_explain_gates(&stats, k->net, &k->eo, lab_look_line, k) != NMZ_OK)
            failed = lab_look_failed(k, LAB_PART_NONE);
    }
    nmz_gate_stats_free(&stats);
    free(s.text);
    return failed ? -1 : 0;
}

/* ------------------------------------------------------- the attention */

static int count_attention(lab_look *k, const source *s, int layer, int head, nmz_attn_stats *stats, int **ids,
                           int *units) {
    *ids = lab_look_encode(k, k->net, s->text, s->length, units, "the model");
    if (!*ids) return -1;
    if (*units < 3)
        return lab_run_fail(k->x, LAB_PART_GIVEN, "The text needs at least 3 %s", nmz_net_unit_name(k->net, 1));
    return nmz_net_attention_stats(k->net, *ids, *units, layer, head - 1, stats) == NMZ_OK
               ? 0
               : lab_look_failed(k, LAB_PART_NONE);
}

int lab_look_attention(lab_look *k) {
    const lab_ask *a = &k->x->ask;
    const int number = a->layer ? a->layer : 1, head = a->head ? a->head : 1;
    const int layer = lab_look_attending(k->net, number);
    source s = {0};
    nmz_attn_stats stats = {0};
    char dataset[80] = "", time[40];
    int *ids = NULL, units = 0, is_far = is_of_server(k), windows, failed; /* ids: of the first window */
    if (layer < 0)
        return lab_run_fail(k->x, lab_run_part(k->x, "--layer"), "The model has fewer layers with attention");
    lab_run_tell(k->x, "computing");
    failed = !is_far && read_source(k, ATTENTION_CHARACTERS, !k->far, &s);
    if (!failed)
        failed = k->far ? lab_far_attention(k, s.text, &stats, &ids, &units, dataset, sizeof dataset)
                        : count_attention(k, &s, layer, head, &stats, &ids, &units);
    if (!failed && head > stats.heads)
        failed = lab_run_fail(k->x, lab_run_part(k->x, "--head"), "Layer %d has only %d head%s", number, stats.heads,
                              stats.heads == 1 ? "" : "s");
    if (!failed) {
        if (is_far) say_dataset(k, units, dataset);
        windows = stats.window > 0 ? (units + stats.window - 1) / stats.window : 1;
        lab_look_time(k, time, sizeof time);
        lab_text_say(&k->x->text, "Attention over %d %s", units, nmz_net_unit_name(k->net, 1));
        say_source(k, &s, dataset);
        lab_text_say(&k->x->text, " (%d window%s of up to %d positions, evaluation mode, %s)\n", windows,
                     windows == 1 ? "" : "s", stats.window, time);
        if (nmz_explain_attention(&stats, ids, number, head, k->net, &k->eo, lab_look_line, k) != NMZ_OK)
            failed = lab_look_failed(k, LAB_PART_NONE);
    }
    nmz_attn_stats_free(&stats);
    free(ids);
    free(s.text);
    return failed ? -1 : 0;
}

/* ------------------------------------------------- a comparison of models */

typedef struct compared {
    const char *name;
    int part; /* of the form, that it is from */
    nmz_net *net;
    nmz_survival sv;
    double loss; /* of the last prediction */
    char about[96];
} compared;

/* how much is left at each step, on one way back through one model */
typedef struct series {
    const double *v;
    char label[24];
    int is_product; /* of gates: from 1 down; else a gradient, that is seen against the last step's */
} series;

typedef struct comparison {
    lab_look *k;
    compared all[LAB_MOST_MODELS];
    series ways[3 * LAB_MOST_MODELS];
    int count, way_count, steps, transformers;
    int *ids; /* the text, in the units of the first one */
    source s;
} comparison;

static const char *file_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

static int is_transformer(const compared *m) { return !strcmp(m->sv.kind, "gpt"); }

static int open_model(const comparison *c, compared *m) {
    lab_look *k = c->k;
    char path[1200];
    if (k->far) {
        if (lab_far_open(k->far, m->name, &m->net)) return -1;
    } else {
        if (m == c->all) lab_trainer_find(k->x->r->base.folder, m->name, path, sizeof path);
        else lab_platform_resolve(m->name, "", path, sizeof path);
        if (nmz_net_load(&m->net, path) != NMZ_OK) return lab_look_failed(k, m->part);
    }
    if (nmz_net_is_sequence(m->net) && nmz_net_unit_count(m->net)) return 0;
    return lab_run_fail(k->x, m->part, "%s is not a text model", file_name(m->name));
}

/* All of them read the text in the same units. */
static int check_units(const comparison *c, const compared *m, int count) {
    const compared *first = &c->all[0];
    const char *unit = nmz_net_unit_name(m->net, 1), *first_unit = nmz_net_unit_name(first->net, 1);
    if (count < 3) return lab_run_fail(c->k->x, LAB_PART_GIVEN, "The text needs at least 3 %s", unit);
    if (m == first || (count - 1 == c->steps && !strcmp(unit, first_unit))) return 0;
    return lab_run_fail(c->k->x, m->part,
                        "%s reads the text as %d %s, %s as %d %s: they cannot be compared", file_name(first->name),
                        c->steps + 1, first_unit, file_name(m->name), count, unit);
}

static void describe(compared *m) {
    const size_t weights = nmz_net_param_count(m->net);
    int blocks = 0;
    if (is_transformer(m)) {
        while (lab_look_attending(m->net, blocks + 1) >= 0) blocks++;
        snprintf(m->about, sizeof m->about, "transformer, %d block%s, %zu parameters", blocks, blocks == 1 ? "" : "s",
                 weights);
    } else {
        nmz_layer *l = nmz_net_layer(m->net, m->sv.layer);
        snprintf(m->about, sizeof m->about, "%s %d%s, %zu parameters", nmz_layer_type(l), nmz_layer_output_size(l),
                 lab_look_recurrent(m->net, 2) >= 0 ? " (stacked)" : "", weights);
    }
}

static int follow_back(comparison *c, compared *m) {
    lab_look *k = c->k;
    const int layer = k->x->ask.layer ? k->x->ask.layer : 1;
    int count, failed, *ids;
    if (open_model(c, m)) return -1;
    ids = lab_look_encode(k, m->net, c->s.text, c->s.length, &count, file_name(m->name));
    if (!ids) return -1;
    failed = check_units(c, m, count);
    if (!failed && !c->ids) {
        c->ids = ids;
        c->steps = count - 1;
    }
    if (!failed && k->far) failed = lab_far_survival(k, m->name, ids, c->steps, &m->sv, &m->loss);
    else if (!failed && nmz_net_survival(m->net, ids, c->steps, layer, &m->sv, &m->loss) != NMZ_OK)
        failed = lab_look_failed(k, lab_run_part(k->x, "--layer"));
    if (c->ids != ids) free(ids);
    if (!failed) describe(m);
    return failed ? -1 : 0;
}

/* ---- its figures */

static double left_at(const comparison *c, const series *s, int step) {
    const double last = s->v[c->steps - 1];
    if (s->is_product) return s->v[step];
    return last > 0 ? s->v[step] / last : 0;
}

/* The gradient by h of each; an LSTM's also by c, and the product of its gates, as of a GRU. */
static void find_ways(comparison *c) {
    int i;
    for (i = 0; i < c->count; i++) {
        const compared *m = &c->all[i];
        const int is_lstm = m->sv.c != NULL;
        series *s = &c->ways[c->way_count++];
        char label[sizeof s->label];
        s->v = m->sv.h;
        if (is_transformer(m)) snprintf(label, sizeof label, "%c gpt x", 'A' + i);
        else snprintf(label, sizeof label, "%c %s h", 'A' + i, m->sv.kind);
        memcpy(s->label, label, sizeof label);
        c->transformers += is_transformer(m);
        if (is_lstm) {
            s = &c->ways[c->way_count++];
            s->v = m->sv.c;
            snprintf(s->label, sizeof s->label, "%c lstm c", 'A' + i);
        }
        if (m->sv.gate_prod) {
            s = &c->ways[c->way_count++];
            s->v = m->sv.gate_prod;
            s->is_product = 1;
            snprintf(s->label, sizeof s->label, "%c %s", 'A' + i,
                     is_lstm ? lab_look_sign(c->k, "Π f", "prod f") : lab_look_sign(c->k, "Π z", "prod z"));
        }
    }
}

static void say_padded(lab_text *t, const char *s, int width, int is_right) {
    int more = width - lab_look_width(s);
    if (more < 0) more = 0;
    if (is_right) lab_text_say(t, "%*s%s", more, "", s);
    else lab_text_say(t, "%s%*s", s, more, "");
}

/* a unit of the text in its column: a long one is cut */
static void say_unit(const comparison *c, int id, int width) {
    char label[160];
    int i, count = 0;
    nmz_net_unit_label(c->all[0].net, id, c->k->eo.ascii, label, sizeof label);
    if (lab_look_width(label) <= width) {
        say_padded(&c->k->x->text, label, width, 0);
        return;
    }
    for (i = 0; label[i]; i++)
        if (((unsigned char)label[i] & 0xC0) != 0x80 && ++count == width) break;
    label[i] = '\0';
    lab_text_say(&c->k->x->text, "%s%s", label, lab_look_sign(c->k, "…", "~"));
}

static void say_models(const comparison *c) {
    const long layer = c->k->x->ask.layer ? c->k->x->ask.layer : 1;
    const char *unit = nmz_net_unit_name(c->all[0].net, 0);
    lab_text *t = &c->k->x->text;
    int i;
    lab_text_say(t, "GRADIENT SURVIVAL   how much of the LAST %s's loss gradient reaches each earlier step\n\n", unit);
    lab_text_say(t, "text (%d steps; the models predict the last %s from all before it):\n  ", c->steps, unit);
    lab_text_add(t, c->s.text, c->s.length);
    if (c->transformers == c->count) lab_text_say(t, "\n\nmodels (the input of the first block of each):\n");
    else
        lab_text_say(t, "\n\nmodels (recurrent layer %ld of each%s):\n", layer,
                     c->transformers ? "; a Transformer at the input of its first block" : "");
    for (i = 0; i < c->count; i++)
        lab_text_say(t, "  %c  %-20s %-36s loss of the last prediction %.3f\n", 'A' + i, file_name(c->all[i].name),
                     c->all[i].about, c->all[i].loss);
}

static void say_meaning(const comparison *c) {
    lab_text *t = &c->k->x->text;
    const char *product = lab_look_sign(c->k, "Π", "prod");
    lab_text_say(t, "\n|dL/dh| (and |dL/dc|) k steps back, relative to the last step: 1 = all of it, 0.01 = 1%%.\n");
    if (c->k->eo.legend && c->transformers)
        lab_text_say(t, "gpt x: for a Transformer, |dL/dx_t| at the input of its first block (embedding + position\n"
                        "vector): there is no chain of steps, attention reaches every earlier position directly.\n");
    if (c->k->eo.legend)
        lab_text_say(t, "%s f / %s z: the mean product of the forget / update gates over those k steps - what the\n"
                        "cell-state (LSTM) or direct (GRU) path alone would pass back.\n", product, product);
    lab_text_say(t, "\n");
}

static void say_steps(const comparison *c) {
    const int full = c->k->x->ask.full, is_long = c->steps > 100, every = is_long ? 16 : 8;
    const int width = nmz_net_vocab(c->all[0].net) ? 5 : 10; /* of a character, or a token */
    lab_text *t = &c->k->x->text;
    int back, i;
    lab_text_say(t, "  %4s  %-*s", "back", width, width == 5 ? "char" : "token");
    for (i = 0; i < c->way_count; i++) {
        lab_text_say(t, " ");
        say_padded(t, c->ways[i].label, 10, 1);
    }
    lab_text_say(t, "\n");
    for (back = 0; back < c->steps; back++) {
        const int step = c->steps - 1 - back;
        if (!full && back > 12 && step && back % every) continue;
        lab_text_say(t, "  %4d  ", back);
        say_unit(c, c->ids[step], width);
        for (i = 0; i < c->way_count; i++) {
            double left = left_at(c, &c->ways[i], step);
            char number[24];
            snprintf(number, sizeof number, left >= 0.01 || !(fabs(left) > 0) ? "%.3f" : "%.1e", left);
            lab_text_say(t, " %10s", number);
        }
        lab_text_say(t, "\n");
    }
    if (!full && c->steps > 14) lab_text_say(t, "  (every %dth step after 12; --full prints all)\n", every);
}

/* a line of blocks, on a scale of logarithms */
static void say_curve(const comparison *c, const series *s, double least) {
    static const char *const blocks[] = {"▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};
    static const char *const plain[] = {" ", ".", ":", "-", "=", "+", "*", "#"};
    int back;
    for (back = 0; back < c->steps; back++) {
        double left = left_at(c, s, c->steps - 1 - back), high = left > 0 ? 1.0 - log10(left) / log10(least) : 0;
        int i = high * 8 > 7 ? 7 : (int)(high * 8);
        if (!(high > 0)) lab_text_say(&c->k->x->text, " ");
        else lab_text_say(&c->k->x->text, "%s", lab_look_sign(c->k, blocks[i], plain[i]));
    }
}

static void say_curves(const comparison *c) {
    const double least = 1e-6;
    lab_text *t = &c->k->x->text;
    int i;
    lab_text_say(t, "\nthe same on a log scale, one column per step back (0 at the left; '%s' = 1, empty = below "
                    "%.0e):\n", lab_look_sign(c->k, "█", "#"), least);
    for (i = 0; i < c->way_count; i++) {
        lab_text_say(t, "  ");
        say_padded(t, c->ways[i].label, 10, 0);
        lab_text_say(t, " ");
        say_curve(c, &c->ways[i], least);
        lab_text_say(t, "\n");
    }
}

/* one line of the summary; from: the step back that the second factor begins at */
static void say_summary(const comparison *c, const series *s, int from) {
    const int last = c->steps - 1;
    lab_text *t = &c->k->x->text;
    double left, each = nmz_survival_rate(s->v, c->steps, &left), far = NAN;
    double at_from = left_at(c, s, last - from), at_end = left_at(c, s, 0);
    char each_text[24], far_text[24], ten[24], end[24], lost[24];
    int back;
    if (s->is_product) {
        each = c->steps > 1 && s->v[0] > 0 ? pow(s->v[0], 1.0 / last) : NAN;
        left = s->v[0];
    }
    if (at_from > 0 && at_end > 0 && last > from) far = pow(at_end / at_from, 1.0 / (last - from));
    for (back = 1; back < c->steps && !(left_at(c, s, last - back) < 0.01); back++) {}
    snprintf(each_text, sizeof each_text, "x%.3f", each);
    snprintf(far_text, sizeof far_text, "x%.3f", far);
    snprintf(ten, sizeof ten, "%.2g", c->steps > 10 ? left_at(c, s, last - 10) : (double)NAN);
    snprintf(end, sizeof end, "%.2g", left);
    if (back == c->steps) snprintf(lost, sizeof lost, "never (>%d)", last);
    else snprintf(lost, sizeof lost, "%d steps", back);
    lab_text_say(t, "  ");
    say_padded(t, s->label, 10, 0);
    lab_text_say(t, " %12s %13s %13s %13s %13s\n", each_text, far_text, ten, end, lost);
}

static void say_kept(const comparison *c) {
    int i;
    for (i = 0; i < c->count; i++) {
        const nmz_survival *sv = &c->all[i].sv;
        if (!sv->n_keep) continue;
        lab_text_say(&c->k->x->text,
                     "  %c: %d of %d %ss keep at least half along the %s path over all %d steps (%s >= 0.5)\n", 'A' + i,
                     sv->n_keep[0], sv->units, sv->c ? "cell" : "unit", sv->c ? "cell-state" : "direct", c->steps - 1,
                     sv->c ? lab_look_sign(c->k, "Π f", "prod f") : lab_look_sign(c->k, "Π z", "prod z"));
    }
}

static void say_last(const comparison *c) {
    lab_text *t = &c->k->x->text;
    const int from = c->steps - 1 > 32 ? 16 : (c->steps - 1) / 2;
    int i;
    lab_text_say(t, "\nsummary\n  %-10s %12s %13s %13s %13s %13s\n", "", "x per step", "x/step k>=", "left at",
                 "left at", "< 1% after");
    lab_text_say(t, "  %-10s %12s %13d %13s %13s %13s\n", "", "(all)", from, "k=10", "k=end", "");
    for (i = 0; i < c->way_count; i++) say_summary(c, &c->ways[i], from);
    say_kept(c);
    if (!c->k->eo.legend) return;
    lab_text_say(t,
                 "\n  (\"x per step\": the geometric mean of the per-step factor, over all steps and from the\n"
                 "  k in the header on; \"left at k\": the relative size k steps back. A vanilla RNN multiplies the\n"
                 "  gradient by W_hh%s and tanh' at every step, so it shrinks geometrically; an LSTM's cell state "
                 "only\n  multiplies it by f, and a GRU's direct path by z: units whose gate stays near 1 carry it far "
                 "back.)\n", lab_look_sign(c->k, "ᵀ", "^T"));
    if (c->transformers)
        lab_text_say(t,
                     "  (A Transformer has no per-step factor: the last position's query reaches position t in one\n"
                     "  attention step, so what arrives at t is set by how strongly the layers attend there, not by\n"
                     "  the distance. The \"x per step\" columns are only a summary of that profile.)\n");
}

int lab_look_compare(lab_look *k) {
    const lab_ask *a = &k->x->ask;
    comparison c;
    char phase[200];
    int i, failed;
    memset(&c, 0, sizeof c);
    c.k = k;
    failed = read_source(k, COMPARED_CHARACTERS, 0, &c.s);
    for (i = 0; !failed && i < a->model_count; i++) {
        c.all[i].name = a->models[i];
        c.all[i].part = a->model_parts[i];
        snprintf(phase, sizeof phase, "computing %s", file_name(a->models[i]));
        lab_run_tell(k->x, phase);
        failed = follow_back(&c, &c.all[i]);
        c.count = i + 1;
    }
    if (!failed) {
        find_ways(&c);
        say_models(&c);
        say_meaning(&c);
        say_steps(&c);
        say_curves(&c);
        say_last(&c);
    }
    for (i = 0; i < c.count; i++) {
        nmz_survival_free(&c.all[i].sv);
        nmz_net_free(c.all[i].net);
    }
    free(c.ids);
    free(c.s.text);
    return failed ? -1 : 0;
}
