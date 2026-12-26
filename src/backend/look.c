/* look.c — what is inside a model, as the neuromz program shows it: which command it is, and the pass of one sample
 * with every value of it, a step of training, and the check of its gradients. */
#include "look.h"

#include "../format.h"
#include "library.h"
#include "loader.h"
#include "platform.h"
#include "trainer.h"

#include <neuromz_layer.h>

#include <SDL3/SDL.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define ROWS 12       /* of a table that is not shown in full; */
#define TEXT_ROWS 24  /* for a text, */
#define TERMS 6       /* and of a sum */
#define MOST_UNITS 10000
#define EPSILON 1e-3

/* ----------------------------------------------------------- for all of them */

int lab_look_failed(lab_look *k, int part) { return lab_run_fail(k->x, part, "%s", nmz_last_error()); }
int lab_look_no_memory(lab_look *k) { return lab_run_fail(k->x, LAB_PART_NONE, "Out of memory"); }

void lab_look_line(const char *line, void *look) { lab_text_say(&((lab_look *)look)->x->text, "%s\n", line); }

void lab_look_bar(lab_look *k, const char *sign, int count) {
    while (count-- > 0) lab_text_say(&k->x->text, "%s", sign);
}

const char *lab_look_sign(const lab_look *k, const char *utf8, const char *ascii) { return k->eo.ascii ? ascii : utf8; }

int lab_look_width(const char *text) {
    int n = 0;
    for (; *text; text++) n += ((unsigned char)*text & 0xC0) != 0x80;
    return n;
}

void lab_look_time(const lab_look *k, char *out, size_t n) {
    lab_format_duration((double)(SDL_GetTicks() - k->since) / 1000, out, n);
}

int *lab_look_encode(lab_look *k, const nmz_net *net, const char *text, size_t length, int *count, const char *name) {
    int *ids = NULL;
    uint32_t bad = 0;
    char letter[8] = "";
    if (nmz_net_encode(net, text, length, &ids, count, &bad) == NMZ_OK) return ids;
    if (bad > 0x20) nmz_utf8_encode(bad, letter);
    if (bad)
        lab_run_fail(k->x, LAB_PART_GIVEN, "'%s' (U+%04X) is not in the vocabulary of %s", letter, (unsigned)bad, name);
    else lab_look_failed(k, LAB_PART_GIVEN);
    return NULL;
}

static int find_layer(nmz_net *net, int number, int (*is_it)(const nmz_layer *l)) {
    int i;
    for (i = 0; i < nmz_net_layer_count(net); i++)
        if (is_it(nmz_net_layer(net, i)) && --number == 0) return i;
    return -1;
}

static int is_recurrent(const nmz_layer *l) { return nmz_layer_is_recurrent(l) != 0; }
static int is_attending(const nmz_layer *l) { return nmz_layer_has_attention(l) != 0; }
int lab_look_recurrent(nmz_net *net, int number) { return find_layer(net, number, is_recurrent); }
int lab_look_attending(nmz_net *net, int number) { return find_layer(net, number, is_attending); }

/* -------------------------------------------------------- the sample: numbers */

static void sample_free(lab_sample *s) {
    nmz_tensor_free(&s->x);
    nmz_tensor_free(&s->t);
    free(s->ids);
    free(s->next);
    free(s->image);
}

/* The class of this name, or as many numbers as the loss reads. */
static int read_target(lab_look *k, float *t, int count) {
    const lab_ask *a = &k->x->ask;
    const int part = lab_run_part(k->x, "--target"), classes = nmz_net_class_count(k->net);
    int i;
    for (i = 0; a->target_count == 1 && classes == count && count > 1 && i < classes; i++) {
        if (strcmp(a->targets[0], nmz_net_class_name(k->net, i))) continue;
        t[i] = 1;
        return 0;
    }
    if (a->target_count != count)
        return lab_run_fail(k->x, part, "It needs %d number%s%s", count, count == 1 ? "" : "s",
                            classes == count ? ", or the name of a class" : "");
    for (i = 0; i < count; i++) {
        char *end;
        double value = strtod(a->targets[i], &end);
        if (end == a->targets[i] || *end || !isfinite(value))
            return lab_run_fail(k->x, part, "'%s' is not a number", a->targets[i]);
        t[i] = (float)value;
    }
    return 0;
}

static int load(lab_look *k, int most, nmz_dataset **d) {
    lab_run *x = k->x;
    lab_loading how = {0};
    how.validates = 1;
    how.limit = most;
    how.seed = 1;
    *x->part = x->ask.data_part;
    lab_run_tell(x, "reading the data");
    if (lab_load(k->net, &x->ask.o, x->t, x->ask.o.data.all[0], &how, d, x->err, x->errn)) return -1;
    if (x->ask.sample > (*d)->n_samples)
        return lab_run_fail(x, lab_run_part(x, "--sample"), "The data has only %d rows", (*d)->n_samples);
    *x->part = LAB_PART_NONE;
    return 0;
}

static int take_row(lab_look *k, lab_sample *s) {
    const lab_ask *a = &k->x->ask;
    nmz_dataset *d = NULL;
    int failed = load(k, a->sample, &d);
    size_t at = (size_t)(a->sample - 1);
    if (!failed && nmz_dataset_inputs(d, NULL, a->sample - 1, 1, s->x.data) != NMZ_OK)
        failed = lab_look_failed(k, LAB_PART_NONE);
    if (!failed && !a->target_count && (size_t)d->n_outputs == s->t.size)
        memcpy(s->t.data, d->y + at * s->t.size, s->t.size * sizeof *s->t.data);
    nmz_dataset_free(d);
    return failed;
}

static int read_place(lab_look *k) {
    const char *at = k->x->ask.at;
    int c, y, x;
    char more;
    if (!at) return 0;
    if (sscanf(at, "%d,%d,%d%c", &c, &y, &x, &more) != 3 || c < 1 || y < 1 || x < 1)
        return lab_run_fail(k->x, lab_run_part(k->x, "--at"),
                            "It needs channel, row and column, each from 1 on: 1,14,14");
    k->eo.at_set = 1;
    k->eo.at_c = c - 1;
    k->eo.at_y = y - 1;
    k->eo.at_x = x - 1;
    return 0;
}

static int read_numbers(lab_look *k, lab_sample *s) {
    const lab_ask *a = &k->x->ask;
    const nmz_layer *first = nmz_net_layer(k->net, 0);
    int shape[NMZ_MAX_RANK] = {1}, i;
    for (i = 0; i < first->in_rank; i++) shape[i + 1] = first->in_shape[i];
    if (nmz_tensor_init(&s->x, first->in_rank + 1, shape) != NMZ_OK) return lab_look_failed(k, LAB_PART_NONE);
    shape[1] = nmz_net_target_size(k->net);
    if (nmz_tensor_init(&s->t, 2, shape) != NMZ_OK) return lab_look_failed(k, LAB_PART_NONE);
    nmz_tensor_zero(&s->t);
    if (a->sample ? take_row(k, s) : 0) return -1;
    if (!a->sample) memcpy(s->x.data, a->inputs, s->x.size * sizeof *s->x.data);
    if (a->target_count && read_target(k, s->t.data, shape[1])) return -1;
    k->eo.max_rows = k->eo.full ? 0 : ROWS;
    return read_place(k);
}

/* ----------------------------------------------------------- the sample: text */

/* what the view follows */
static int read_followed(lab_look *k, lab_sample *s) {
    const lab_ask *a = &k->x->ask;
    lab_run *x = k->x;
    int attends = lab_look_attending(k->net, 1) >= 0;
    s->seq.unit = a->unit - 1;
    s->seq.layer = -1;
    s->seq.pos = a->pos;
    s->seq.head = a->head - 1;
    s->seq.attn_n = 1;
    if (a->layer && attends) {
        s->seq.attn_n = a->layer;
        if (lab_look_attending(k->net, a->layer) < 0)
            return lab_run_fail(x, lab_run_part(x, "--layer"), "The model has fewer layers with attention");
    } else if (a->layer && (s->seq.layer = lab_look_recurrent(k->net, a->layer)) < 0)
        return lab_run_fail(x, lab_run_part(x, "--layer"), "The model has fewer recurrent layers");
    return 0;
}

static int make_steps(lab_look *k, lab_sample *s, int steps) {
    s->steps = steps;
    s->ids = calloc((size_t)steps + 1, sizeof *s->ids);
    s->next = calloc((size_t)steps + 1, sizeof *s->next);
    return s->ids && s->next ? 0 : lab_look_no_memory(k);
}

static int take_text(lab_look *k, lab_sample *s) {
    int count, i, failed, *all = lab_look_encode(k, k->net, k->x->prime, strlen(k->x->prime), &count, "the model");
    if (!all) return -1;
    if (count < 2 || count > MOST_UNITS)
        failed = lab_run_fail(k->x, LAB_PART_GIVEN,
                              "The text has %d %s, and needs %s %s: the model predicts each next one", count,
                              nmz_net_unit_name(k->net, count != 1), count < 2 ? "at least 2" : "at most 10000",
                              nmz_net_unit_name(k->net, 1));
    else failed = make_steps(k, s, count - 1);
    for (i = 0; !failed && i < s->steps; i++) {
        s->ids[i] = all[i];
        s->next[i] = all[i + 1];
    }
    free(all);
    return failed;
}

/* a row of a text: before it the values of its image */
static int take_text_row(lab_look *k, lab_sample *s) {
    nmz_dataset *d = NULL;
    const size_t at = (size_t)(k->x->ask.sample - 1);
    int i, failed = load(k, k->x->ask.sample, &d) || make_steps(k, s, d->time_steps - s->patches) ? -1 : 0;
    if (!failed) {
        const float *x = d->x + at * (size_t)d->n_inputs, *y = d->y + at * (size_t)d->time_steps;
        if (s->pixels) memcpy(s->image, x, (size_t)s->pixels * sizeof *s->image);
        for (i = 0; i < s->steps; i++) {
            s->ids[i] = (int)x[s->pixels + i];
            s->next[i] = (int)y[s->patches + i];
        }
    }
    nmz_dataset_free(d);
    return failed;
}

static int read_picture(lab_look *k, lab_sample *s) {
    const char *file = k->x->ask.image;
    int c, h, w;
    if (!nmz_net_image_input(k->net, &c, &h, &w, &s->patches)) return 0;
    s->pixels = c * h * w;
    s->image = calloc((size_t)s->pixels, sizeof *s->image);
    if (!s->image) return lab_look_no_memory(k);
    return !file || nmz_image_load(file, c, h, w, 0, s->image) == NMZ_OK
               ? 0
               : lab_look_failed(k, lab_run_part(k->x, "--image"));
}

/* the units as numbers, and what follows each: as 1 among 0s, or for a server as they are */
static int make_tensors(lab_look *k, lab_sample *s) {
    int units = nmz_net_output_size(k->net), i;
    int in[2] = {1, s->pixels + s->steps}, out[3] = {1, s->patches + s->steps, units};
    int has_targets = !k->far || s->pixels;
    if (nmz_tensor_init(&s->x, 2, in) != NMZ_OK || (has_targets && nmz_tensor_init(&s->t, 3, out) != NMZ_OK))
        return lab_look_failed(k, LAB_PART_NONE);
    if (has_targets) nmz_tensor_zero(&s->t);
    if (s->pixels) memcpy(s->x.data, s->image, (size_t)s->pixels * sizeof *s->image);
    for (i = 0; i < s->steps; i++) {
        s->x.data[s->pixels + i] = (float)s->ids[i];
        if (has_targets) s->t.data[(size_t)(s->patches + i) * (size_t)units + (size_t)s->next[i]] = 1;
    }
    return 0;
}

static int read_text(lab_look *k, lab_sample *s) {
    int context = nmz_net_context_length(k->net);
    lab_run *x = k->x;
    if (read_followed(k, s) || read_picture(k, s) || (x->ask.sample ? take_text_row(k, s) : take_text(k, s))) return -1;
    if (s->seq.pos >= s->steps)
        return lab_run_fail(x, lab_run_part(x, "--pos"), "The text has the positions 0 to %d", s->steps - 1);
    if (context > 0 && s->steps > context)
        return lab_run_fail(x, LAB_PART_GIVEN, "The text has %d positions, but the model sees only %d %s at once",
                            s->steps, context, nmz_net_unit_name(k->net, 1));
    k->eo.max_rows = k->eo.full ? 0 : TEXT_ROWS;
    k->eo.at_set = x->ask.unit > 0;
    return make_tensors(k, s);
}

/* The options of training that the step is made with: the model's, and what the command changes. */
static int read_training(lab_look *k, lab_sample *s) {
    const lab_command *c = &k->x->ask.o.options;
    unsigned mask = 0;
    int i;
    s->train = *nmz_net_train_config(k->net);
    for (i = 0; i < (int)c->count; i++)
        if (nmz_train_option((int)c->count, c->args, &i, &s->train, &mask) < 1)
            return lab_look_failed(k, c->parts[i < (int)c->count ? i : 0]);
    k->x->ask.o.train = s->train; /* (how long a row of a text is) */
    return 0;
}

static int read_sample(lab_look *k, lab_sample *s) {
    k->eo.max_terms = k->eo.full ? 0 : TERMS;
    if (read_training(k, s)) return -1;
    return nmz_net_is_sequence(k->net) ? read_text(k, s) : read_numbers(k, s);
}

/* ------------------------------------------------------- the file of a pass */

static void put_number(FILE *f, double v) {
    if (isfinite(v)) fprintf(f, "%.9g", v);
    else fputs("null", f);
}

static void put_numbers(FILE *f, const float *all, size_t n) {
    size_t i;
    fputc('[', f);
    for (i = 0; i < n; i++) {
        if (i) fputs(", ", f);
        put_number(f, (double)all[i]);
    }
    fputc(']', f);
}

static void put_text(FILE *f, const char *text) {
    const unsigned char *p = (const unsigned char *)text;
    fputc('"', f);
    for (; *p; p++) {
        if (*p == '"' || *p == '\\') fprintf(f, "\\%c", *p);
        else if (*p == '\n') fputs("\\n", f);
        else if (*p == '\t') fputs("\\t", f);
        else if (*p == '\r') fputs("\\r", f);
        else if (*p < 0x20) fprintf(f, "\\u%04x", *p);
        else fputc(*p, f);
    }
    fputc('"', f);
}

/* It is one of the weights, a gradient of one, or what a step adds to it (all but the change itself). */
static int is_weight(nmz_net *net, const nmz_trace_event *ev, const char *item) {
    const nmz_layer *l;
    int i;
    if (ev->phase == NMZ_TRACE_UPDATE) return strcmp(item, "delta") != 0;
    if (ev->layer < 0 || ev->layer >= nmz_net_layer_count(net)) return 0;
    l = nmz_net_layer(net, ev->layer);
    if (!strncmp(item, "dL/d", 4)) item += 4;
    for (i = 0; i < nmz_layer_param_count(l); i++)
        if (!strcmp(nmz_layer_param_name(l, i), item)) return 1;
    return 0;
}

static nmz_status put_event(const lab_look *k, const nmz_trace_event *ev, FILE *f) {
    nmz_trace_event some = *ev;
    int i;
    if (!k->x->ask.no_weights) return nmz_trace_event_write_json_obj(ev, f);
    for (some.n_items = i = 0; i < ev->n_items; i++)
        if (!is_weight(k->net, ev, ev->items[i].name)) some.items[some.n_items++] = ev->items[i];
    return nmz_trace_event_write_json_obj(&some, f);
}

/* the events of one phase; a loss that is alone is no list */
static void put_phase(const lab_look *k, const nmz_trace_recorder *rec, nmz_trace_phase phase, const char *key,
                      FILE *f) {
    size_t i, n = nmz_trace_recorder_count(rec), count = 0, done = 0;
    int is_alone;
    for (i = 0; i < n; i++) count += nmz_trace_recorder_get(rec, i)->phase == phase;
    if (!count) return;
    is_alone = phase == NMZ_TRACE_LOSS && count == 1;
    fprintf(f, ",\n\"%s\": %s", key, is_alone ? "" : "[");
    for (i = 0; i < n; i++) {
        const nmz_trace_event *ev = nmz_trace_recorder_get(rec, i);
        if (ev->phase != phase) continue;
        if (done++) fputs(",\n ", f);
        if (put_event(k, ev, f) != NMZ_OK) break;
    }
    if (!is_alone) fputc(']', f);
}

/* what went in: a text, its units when it is of a row, or numbers; by a server only what the command itself has */
static void put_input(const lab_look *k, const lab_sample *s, FILE *f) {
    const lab_ask *a = &k->x->ask;
    size_t i;
    if (s->ids && k->x->prime) put_text(f, k->x->prime);
    else if (s->ids) {
        fputc('[', f);
        for (i = 0; i < (size_t)s->steps; i++) fprintf(f, "%s%d", i ? ", " : "", s->ids[i]);
        fputc(']', f);
    } else put_numbers(f, s->x.data, k->far && a->sample ? 0 : s->x.size);
    fputs(", \"target\": ", f);
    if (k->far && (s->ids || a->sample)) fputs("[]", f);
    else if (s->ids) {
        fputc('[', f);
        for (i = 0; i < (size_t)s->steps; i++) fprintf(f, "%s%d", i ? ", " : "", s->next[i]);
        fputc(']', f);
    } else put_numbers(f, s->t.data, s->t.size);
}

/* as the program rounds it */
static void format_size(long long n, char *out, size_t size) {
    double b = (double)n;
    if (n < 1024) snprintf(out, size, "%lld B", n);
    else if (n < 1024 * 1024) snprintf(out, size, n < 10 * 1024 ? "%.1f KB" : "%.0f KB", b / 1024);
    else if (n < 1024LL * 1024 * 1024) snprintf(out, size, n < 10LL * 1024 * 1024 ? "%.1f MB" : "%.0f MB", b / 1048576);
    else snprintf(out, size, "%.1f GB", b / 1073741824);
}

FILE *lab_look_create(lab_look *k, char *path, size_t n) {
    FILE *f;
    lab_platform_resolve(k->x->ask.out, "", path, n);
    if (lab_run_save(k->x, path, "", 0)) return NULL; /* (its folders, too) */
    f = lab_platform_open(path, "wb");
    if (!f) lab_run_fail(k->x, lab_run_part(k->x, "--out"), "%s cannot be written", path);
    return f;
}

int lab_look_finish(lab_look *k, FILE *f, const char *path) {
    int is_bad = ferror(f);
    if (fclose(f) || is_bad) return lab_run_fail(k->x, lab_run_part(k->x, "--out"), "%s cannot be written", path);
    return 0;
}

void lab_look_say_file(lab_look *k, const char *what, const char *path) {
    char size[32];
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(path, &info)) return;
    format_size((long long)info.size, size, sizeof size);
    lab_text_say(&k->x->text, "%s -> %s (%s)\n", what, k->x->ask.out, size);
}

int lab_look_save_trace(lab_look *k, const lab_sample *s, const nmz_trace_recorder *rec, const char *what) {
    static const struct {
        nmz_trace_phase phase;
        const char *key;
    } phases[] = {{NMZ_TRACE_FORWARD, "forward"}, {NMZ_TRACE_LOSS, "loss"}, {NMZ_TRACE_BACKWARD, "backward"},
                  {NMZ_TRACE_UPDATE, "update"}};
    char path[1024], model[1200];
    FILE *f = lab_look_create(k, path, sizeof path);
    size_t i;
    if (!f) return -1;
    if (k->far) snprintf(model, sizeof model, "%s", k->x->r->base.model);
    else lab_trainer_find(k->x->r->base.folder, k->x->r->base.model, model, sizeof model);
    fputs("{\"model\": ", f);
    put_text(f, model);
    fputs(", \"input\": ", f);
    put_input(k, s, f);
    for (i = 0; i < sizeof phases / sizeof phases[0]; i++) put_phase(k, rec, phases[i].phase, phases[i].key, f);
    fputs("}\n", f);
    if (lab_look_finish(k, f, path)) return -1;
    if (!k->x->ask.verbose) lab_look_say_file(k, what, path);
    return 0;
}

/* --------------------------------------------------------------- the pass */

static void say_rule(lab_look *k) {
    lab_look_bar(k, lab_look_sign(k, "─", "-"), 72);
    lab_text_say(&k->x->text, "\n");
}

static void say_head(lab_look *k, const lab_sample *s, int is_step) {
    lab_text *t = &k->x->text;
    const char *what = is_step ? "STEP" : "TRACE", *more = s->steps == 1 ? "" : "s";
    if (!s->ids) {
        lab_text_say(t, "%s for one sample: every value of the forward and backward pass\n", what);
        if (k->x->ask.sample) lab_text_say(t, "(sample %d of %s)\n", k->x->ask.sample, k->x->ask.o.data.all[0]);
    } else if (s->pixels)
        lab_text_say(t, "%s of one image and its text (%d position%s after the image's): every value of the forward "
                        "and backward pass\n", what, s->steps, more);
    else if (lab_look_attending(k->net, 1) >= 0)
        lab_text_say(t, "%s of one sequence (%d position%s) through a Transformer: attention step by step\n", what,
                     s->steps, more);
    else
        lab_text_say(t, "%s of one sequence (%d step%s): every value of the forward and backward pass, unrolled "
                        "through time\n", what, s->steps, more);
}

static void say_end(lab_look *k, const lab_sample *s, int is_step, long step, double loss) {
    lab_text *t = &k->x->text;
    if (is_step) lab_text_say(t, "Weights updated (step %ld). Loss before: %.6g\n", step, loss);
    else if (s->ids)
        lab_text_say(t, "Loss %.6g (perplexity %.3f). Nothing changed; `step` applies the update.\n", loss, exp(loss));
    else lab_text_say(t, "Loss %.6g. Nothing changed; `step` applies the update.\n", loss);
}

static void say_step(lab_look *k, long step, double loss, double after) {
    char time[40];
    lab_look_time(k, time, sizeof time);
    lab_text_say(&k->x->text, "step %ld done in %s, loss %.4g -> %.4g\n", step, time, loss, after);
}

/* The model with the step goes into the file that was asked for. */
static int save_model(lab_look *k) {
    const char *output = k->x->ask.o.output;
    char path[1024];
    if (!output) return 0;
    lab_platform_resolve(output, "", path, sizeof path);
    if (nmz_net_save_ex(k->net, path, 0) != NMZ_OK) return lab_look_failed(k, lab_run_part(k->x, "-o"));
    lab_text_say(&k->x->text, "Saved to %s\n", output);
    return 0;
}

static int pass_here(lab_look *k, lab_sample *s, int is_step, int shows) {
    const lab_ask *a = &k->x->ask;
    nmz_trace_pass p;
    nmz_explain_seq *seq = s->ids ? &s->seq : NULL;
    unsigned what = (a->out ? NMZ_PASS_RECORD : 0u) | (shows && seq ? NMZ_PASS_VIEWS : 0u);
    double after = 0;
    int failed = 0;
    nmz_status status;
    memset(&p, 0, sizeof p);
    if (shows && !a->out) status = nmz_net_trace_view(k->net, &s->x, &s->t, &s->train, is_step, &k->eo, seq, &p);
    else status = nmz_net_trace_pass(k->net, &s->x, &s->t, &s->train, is_step, what, seq ? s->seq.layer : -1, &p);
    if (status == NMZ_OK && shows) {
        s->seq.sv = p.sv.T ? &p.sv : NULL;
        s->seq.grad_e = p.grad_e;
        say_head(k, s, is_step);
        status = nmz_explain_trace(p.rec, k->net, &k->eo, is_step, seq, lab_look_line, k);
    }
    if (status != NMZ_OK) failed = lab_look_failed(k, LAB_PART_NONE);
    if (!failed && shows) {
        lab_text_say(&k->x->text, "\n");
        say_rule(k);
    }
    if (!failed && a->out) failed = lab_look_save_trace(k, s, p.rec, is_step ? "step" : "trace");
    if (!failed && shows) say_end(k, s, is_step, nmz_net_step(k->net), p.loss);
    if (!failed && is_step && !shows) {
        if (nmz_net_forward_mode(k->net, &s->x, 0, NULL) != NMZ_OK ||
            nmz_net_compute_loss(k->net, &s->t, &after) != NMZ_OK)
            failed = lab_look_failed(k, LAB_PART_NONE);
        else say_step(k, nmz_net_step(k->net), p.loss, after);
    }
    nmz_trace_pass_free(&p);
    return failed || (is_step && save_model(k)) ? -1 : 0;
}

/* The server writes the view of it. */
static int view_there(lab_look *k, lab_sample *s, int is_step) {
    lab_text lines = {0};
    double loss = 0;
    long step = 0;
    int failed = lab_far_view(k, s, is_step, &loss, &step, &lines);
    if (!failed) {
        say_head(k, s, is_step);
        lab_text_add(&k->x->text, lab_text_of(&lines), lines.n);
        k->x->text.is_broken |= lines.is_broken;
        lab_text_say(&k->x->text, "\n");
        say_rule(k);
        say_end(k, s, is_step, step, loss);
    }
    lab_text_free(&lines);
    return failed;
}

/* What the program itself writes of a pass whose values the server sends: the file, and the view of those events. */
static int pass_there(lab_look *k, int is_step, int shows) {
    const char *what = is_step ? "step" : "trace";
    nmz_trace_recorder *rec = NULL;
    lab_sample s;
    double loss = 0, after = 0;
    long step = 0;
    int failed;
    memset(&s, 0, sizeof s);
    s.x = s.t = (nmz_tensor)NMZ_TENSOR_EMPTY;
    failed = !nmz_net_is_sequence(k->net) && !k->x->ask.sample && read_numbers(k, &s);
    if (nmz_net_is_sequence(k->net)) failed = make_steps(k, &s, 0); /* (it is a text) */
    if (!failed && nmz_trace_recorder_create(&rec) != NMZ_OK) failed = lab_look_failed(k, LAB_PART_NONE);
    if (!failed) failed = lab_far_pass(k, is_step, rec, &loss, &after, &step);
    if (!failed && k->x->ask.out) failed = lab_look_save_trace(k, &s, rec, what);
    if (!failed && shows) {
        k->eo.max_rows = k->eo.full ? 0 : ROWS;
        k->eo.max_terms = k->eo.full ? 0 : TERMS;
        k->eo.at_set = 0;
        lab_text_say(&k->x->text, "%s %s: every value of the forward and backward pass\n", is_step ? "STEP" : "TRACE",
                     s.ids ? "of one sequence" : "for one sample");
        nmz_explain_trace(rec, k->net, &k->eo, is_step, NULL, lab_look_line, k);
        if (is_step) say_end(k, &s, 1, step, loss);
    } else if (!failed && is_step) say_step(k, step, loss, after);
    nmz_trace_recorder_free(rec);
    sample_free(&s);
    return failed ? -1 : 0;
}

/* ------------------------------------------------- the check of its gradients */

static void say_check(lab_look *k, const nmz_gradcheck_result *r) {
    lab_text *t = &k->x->text;
    lab_text_say(t, "Numerical gradient check: %zu gradients compared with (L(w+e) - L(w-e)) / 2e, e = 0.001\n",
                 r->checked);
    lab_text_say(t, "  max |backprop - numeric| = %.3g\n", r->max_abs_err);
    lab_text_say(t, "  largest mismatch: %s of %s %d, index %zu: backprop %.6g vs numeric %.6g\n", r->worst_param,
                 r->worst_layer < 0 ? "input" : "layer", r->worst_layer < 0 ? 0 : r->worst_layer, r->worst_index,
                 r->worst_analytic, r->worst_numeric);
    if (r->kinks)
        lab_text_say(t, "  skipped %zu check(s) at kinks (a relu, a max-pool or an l1 residual switching within "
                        "+-e)%s\n", r->kinks,
                     k->eo.legend && !k->far ? ": there (L(w+e) - L(w-e)) / 2e is not a derivative" : "");
    if (r->failures) lab_text_say(t, "FAIL: %zu gradient(s) differ\n", r->failures);
    else lab_text_say(t, "PASS: backpropagation agrees with the numerical derivative\n");
}

int lab_look_pass(lab_look *k) {
    const lab_ask *a = &k->x->ask;
    const lab_way way = k->x->r->way;
    int is_step = way == LAB_WAY_STEP, is_check = way == LAB_WAY_GRADCHECK, failed;
    int shows = is_step ? a->verbose || a->full : !a->out || a->verbose;
    nmz_gradcheck_result result;
    lab_sample s;
    lab_run_tell(k->x, "computing");
    memset(&result, 0, sizeof result);
    if (k->far && is_check) {
        failed = lab_far_gradcheck(k, &result);
        if (!failed) say_check(k, &result);
        return failed;
    }
    if (k->far && (a->out || !shows)) return pass_there(k, is_step, shows);
    memset(&s, 0, sizeof s);
    s.x = s.t = (nmz_tensor)NMZ_TENSOR_EMPTY;
    failed = read_sample(k, &s);
    if (!failed && is_check) {
        if (nmz_net_gradcheck_mode(k->net, &s.x, &s.t, EPSILON, 0, 0, 0, &result) != NMZ_OK)
            failed = lab_look_failed(k, LAB_PART_NONE);
        else say_check(k, &result);
    } else if (!failed) failed = k->far ? view_there(k, &s, is_step) : pass_here(k, &s, is_step, shows);
    sample_free(&s);
    return failed ? -1 : 0;
}

/* ------------------------------------------------------------- all of it */

static int look(lab_look *k) {
    const lab_ask *a = &k->x->ask;
    lab_text said = {0};
    int failed;
    k->since = SDL_GetTicks();
    k->eo = nmz_explain_defaults();
    k->eo.ascii = a->ascii;
    k->eo.legend = a->explain;
    k->eo.full = a->full;
    if (a->full) k->eo.max_rows = k->eo.max_terms = 0;
    switch (k->x->r->way) {
    case LAB_WAY_IMPORTANCE: failed = lab_look_importance(k); break;
    case LAB_WAY_COMPARE: failed = lab_look_compare(k); break;
    case LAB_WAY_ROW: failed = lab_look_row(k); break;
    case LAB_WAY_WEIGHTS: failed = lab_look_weights(k); break;
    case LAB_WAY_FILTERS: failed = lab_look_filters(k); break;
    case LAB_WAY_VOCAB: failed = lab_look_vocab(k); break;
    case LAB_WAY_PARAMS: failed = lab_look_params(k); break;
    case LAB_WAY_GATES: failed = lab_look_gates(k); break;
    case LAB_WAY_ATTENTION: failed = lab_look_attention(k); break;
    default: failed = lab_look_pass(k); break;
    }
    if (!failed && k->x->text.n) {
        lab_text_add(&said, k->x->text.s, k->x->text.n - (k->x->text.s[k->x->text.n - 1] == '\n'));
        lab_run_wrote(k->x, lab_text_of(&said));
        k->x->text.is_broken |= said.is_broken;
        lab_text_free(&said);
    }
    return failed ? -1 : 0;
}

int lab_look_here(lab_run *x, nmz_net *net) {
    lab_look k = {0};
    k.x = x;
    k.net = net;
    return look(&k);
}

/* (The library reads the model's structure, writes the views and reads the data. While the server works, it is free:
 * lookthere.c.) */
int lab_look_there(lab_calling *far) {
    lab_look k = {0};
    int failed;
    k.x = far->x;
    k.far = far;
    lab_library_lock();
    failed = (k.x->r->way != LAB_WAY_IMPORTANCE && lab_far_open(far, k.x->r->base.model, &k.net)) || look(&k) ? -1 : 0;
    nmz_net_free(k.net);
    lab_library_unlock();
    return failed;
}
