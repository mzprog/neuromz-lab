/* trainer.c — a training on this computer, with the NeuroMZ library: what the neuromz program does with `-m FILE
 * -o FILE train ...`. */
#include "trainer.h"

#include "devices.h"
#include "library.h"
#include "order.h"
#include "platform.h"

#include <SDL3/SDL.h>
#include <neuromz.h>
#include <neuromz_layer.h>

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECKPOINT_MINUTES 30 /* unless it is said */
#define SAMPLE_LENGTH 200     /* characters */
#define MOST_OUTPUTS 64       /* whose accuracy is told one by one */
#define MOST_ROWS 256         /* for a look at the model's health */

typedef struct trainer {
    const lab_config *c;
    const lab_training *t;
    lab_order o;
    lab_trainer_fn fn;
    void *user;
    lab_local_run *run;
    int stopped;
    char *err;
    size_t errn;
    int *part;

    nmz_net *net;
    nmz_dataset **parts, *validation;
    char path[1100], output[1100], checkpoint[1200];
    int checkpoint_epochs, checkpoint_minutes, checkpoint_said;
    unsigned long long started, saved; /* when */
    int batches;                       /* of an epoch */
    int health_rows, health_every;     /* 0: no look at it */
    unsigned warned;
    double auc[MOST_OUTPUTS], accuracy[MOST_OUTPUTS]; /* of the epoch that is kept */
    int outputs;
} trainer;

/* ---------------------------------------------------------------- its words */

/* Add a line to what happened; the oldest ones go when there is no room. */
#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
static void note(trainer *x, const char *format, ...) {
    char line[1200], *log = x->run->log;
    size_t used = strlen(log), n;
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    n = strlen(line);
    while (used && used + n + 2 > sizeof x->run->log) {
        size_t first = strcspn(log, "\n");
        first += log[first] == '\n';
        memmove(log, log + first, used - first + 1);
        used -= first;
    }
    snprintf(log + used, sizeof x->run->log - used, "%s%s", used ? "\n" : "", line);
}

static int fail(trainer *x, int part, const char *why) {
    snprintf(x->err, x->errn, "%s", why);
    *x->part = part;
    return -1;
}

static int tell(trainer *x) {
    if (!x->stopped) x->stopped = x->fn(x->run, x->user) != 0;
    return x->stopped;
}

static int tell_phase(trainer *x, const char *phase) {
    snprintf(x->run->live.phase, sizeof x->run->live.phase, "%s", phase);
    return tell(x) ? fail(x, LAB_PART_NONE, "Stopped before it began: the model is as it was") : 0;
}

/* ----------------------------------------------------------------- the data */

/* The numbers of a sample are the model's. */
static int fits(trainer *x, const char *spec, int learns, nmz_dataset *d) {
    int in = nmz_net_input_size(x->net), out = nmz_net_target_size(x->net);
    if (nmz_dataset_match_classes(d, x->net, learns) != NMZ_OK) {
        snprintf(x->err, x->errn, "%s: %s", spec, nmz_last_error());
        return 0;
    }
    if (d->n_inputs == in && d->n_outputs == out) return 1;
    snprintf(x->err, x->errn, "%s has %d inputs and %d target values in a sample%s, but the model has %d inputs and "
                              "reads %d targets", spec, d->n_inputs, d->n_outputs,
             d->n_classes ? " (one for each class)" : "", in, out);
    return 0;
}

static nmz_status load_text(trainer *x, const char *spec, nmz_dataset **d) {
    const nmz_net *net = x->net;
    const nmz_vocab *v = nmz_net_vocab(net);
    nmz_text_opts to = nmz_text_defaults();
    to.bpe = nmz_net_tokenizer(net);
    to.vocab = v;
    to.items = v ? v->items : 0;
    to.seq_len = x->o.train.seq_len > 0 ? x->o.train.seq_len : 64;
    to.max_len = nmz_net_context_length(net) > 0 ? nmz_net_context_length(net) : 0;
    to.input_column = x->o.inputs;
    to.output_column = x->o.targets;
    nmz_net_image_input(net, &to.image[0], &to.image[1], &to.image[2], &to.image_steps);
    to.image_resize = x->o.resize;
    return lab_source_is_csv(spec) ? nmz_dataset_load_text_csv(d, spec, &to) : nmz_dataset_load_text(d, spec, &to);
}

/* pairs of images, or of a text and an image */
static nmz_status load_images(trainer *x, const char *spec, unsigned long long seed, nmz_dataset **d) {
    const nmz_layer *first = nmz_net_layer(x->net, 0);
    nmz_text_opts to = nmz_text_defaults();
    nmz_status s;
    int i;
    to.image_resize = x->o.resize;
    if (x->t->traits.is_diffusion) return nmz_dataset_load_diffusion(d, spec, x->net, &to, seed);
    for (i = 0; i < 3 && first->in_rank == 3; i++) to.image[i] = first->in_shape[i];
    to.input_column = x->o.inputs;
    s = nmz_dataset_load_images(d, spec, &to);
    return s == NMZ_OK && x->o.noise > 0 ? nmz_dataset_set_noise(*d, x->o.noise, seed) : s;
}

/* a set of images with labels that has a name, or files of its kind */
static nmz_status load_set(trainer *x, const char *spec, int validates, int limit, nmz_dataset **d) {
    char images[1024], labels[1024], paths[5][1024], why[64];
    const char *all[5];
    int i, count;
    (void)x;
    if (lab_source_kind_of(spec) == LAB_SOURCE_IDX) {
        lab_source_idx(spec, validates, images, labels, sizeof images, why, sizeof why); /* (it was checked) */
        return nmz_dataset_load_idx(d, images, labels, limit);
    }
    count = lab_source_cifar(spec, validates, paths, why, sizeof why);
    for (i = 0; i < count; i++) all[i] = paths[i];
    return nmz_dataset_load_cifar10(d, all, count, limit);
}

static nmz_status load_rows(trainer *x, const char *spec, int validates, nmz_dataset **d) {
    const lab_order *o = &x->o;
    int inputs = nmz_net_input_size(x->net), has_columns = o->inputs || o->targets || o->windowed;
    nmz_table_opts to = nmz_table_defaults();
    nmz_select select = nmz_select_defaults();
    nmz_window_opts w = o->window;
    nmz_table *table = NULL;
    nmz_status s;
    if (!has_columns && !lab_source_nmzd(spec)) {
        nmz_csv_opts csv = nmz_csv_defaults();
        csv.n_inputs = inputs;
        csv.header = o->header;
        return nmz_dataset_load_csv(d, spec, &csv);
    }
    s = nmz_table_load(&table, spec, &to);
    if (s != NMZ_OK) return s;
    select.inputs = o->inputs;
    select.targets = o->targets;
    select.header = o->header;
    select.name = spec;
    if (!o->inputs && !o->targets) select.n_inputs = inputs;
    w.lazy = 1; /* (a window is cut when its batch needs it) */
    if (validates && o->val_rows) w.rows = o->val_rows;
    s = o->windowed ? nmz_table_windows(table, &select, &w, d) : nmz_table_dataset(table, &select, d);
    nmz_table_free(table);
    return s;
}

/* what a file is read for */
typedef enum use {
    USE_TRAINING = 0,
    USE_VALIDATION,
    USE_NORMALIZATION
} use;

static int load(trainer *x, const char *spec, int part, use why, nmz_dataset **d) {
    const lab_traits *t = &x->t->traits;
    unsigned long long seed = x->o.has_seed ? x->o.seed : 1;
    int limit = why == USE_TRAINING ? x->o.limit : 0;
    int is_set = lab_source_kind_of(spec) != LAB_SOURCE_FILE;
    char text[sizeof x->run->live.phase];
    nmz_status s;
    snprintf(text, sizeof text, "reading %.55s", lab_source_file_name(spec));
    if (tell_phase(x, text)) return -1;
    lab_library_yield();
    if (why == USE_VALIDATION) seed ^= 0x76616cULL; /* (another noise than the training's) */
    if (t->draws_images) s = load_images(x, spec, seed, d);
    else if (t->is_sequence) s = load_text(x, spec, d);
    else if (is_set) s = load_set(x, spec, why != USE_TRAINING, limit, d);
    else s = load_rows(x, spec, why == USE_VALIDATION, d);
    if (s != NMZ_OK) return fail(x, part, nmz_last_error());
    if ((*d)->invalid_utf8)
        note(x, "%s: %zu bytes that are no UTF-8 were read as U+FFFD", spec, (*d)->invalid_utf8);
    if (limit && !is_set) nmz_dataset_truncate(*d, limit);
    *x->part = part;
    return t->draws_images || t->is_sequence || fits(x, spec, why == USE_TRAINING, *d) ? 0 : -1;
}

static int load_validation(trainer *x) {
    const lab_sources *v = &x->o.validation;
    nmz_dataset *all[LAB_MOST_VALIDATIONS] = {0};
    size_t i;
    int failed = 0;
    for (i = 0; i < v->count && !failed; i++) failed = load(x, v->all[i], v->parts[i], USE_VALIDATION, &all[i]);
    if (!failed && v->count == 1) {
        x->validation = all[0];
        return 0;
    }
    if (!failed && v->count > 1 &&
        nmz_dataset_concat(&x->validation, (const nmz_dataset *const *)all, (int)v->count) != NMZ_OK)
        failed = fail(x, v->parts[0], nmz_last_error());
    for (i = 0; i < v->count; i++) nmz_dataset_free(all[i]);
    return failed;
}

static int fit_normalization(trainer *x) {
    nmz_dataset *d = NULL;
    int failed;
    if (!x->o.normalize_from) return 0;
    failed = load(x, x->o.normalize_from, x->o.normalize_part, USE_NORMALIZATION, &d);
    if (!failed && nmz_net_fit_normalization(x->net, d) != NMZ_OK)
        failed = fail(x, x->o.normalize_part, nmz_last_error());
    if (!failed) note(x, "The normalization of the inputs is fitted on %s: %d rows", x->o.normalize_from, d->n_samples);
    nmz_dataset_free(d);
    return failed;
}

/* how many rows or lines train, and how many validate */
static void count_rows(trainer *x) {
    const char *what = lab_source_is_csv(x->o.data.all[0]) ? "rows" : "lines";
    int total = 0, held = 0;
    size_t i;
    for (i = 0; i < x->o.data.count; i++) {
        total += x->parts[i]->n_samples;
        held += (int)((double)x->parts[i]->n_samples * x->o.train.val_fraction);
    }
    if (!x->parts[0]->items) return;
    if (x->validation) note(x, "%d %s train, and %d validate", total, what, x->validation->n_samples);
    else if (held) note(x, "%d %s train, and %d validate, taken at random", total - held, what, held);
    else note(x, "%d %s, all of them train", total, what);
}

static int load_all(trainer *x) {
    const lab_sources *d = &x->o.data;
    size_t i;
    x->parts = calloc(d->count, sizeof *x->parts);
    if (!x->parts) return fail(x, LAB_PART_NONE, "Out of memory");
    for (i = 0; i < d->count; i++)
        if (load(x, d->all[i], d->parts[i], USE_TRAINING, &x->parts[i])) return -1;
    if (load_validation(x) || fit_normalization(x)) return -1;
    *x->part = LAB_PART_NONE;
    count_rows(x);
    return 0;
}

/* --------------------------------------------------------------- the model */

/* where the program writes it while it trains: beside the file that it goes to */
static void name_checkpoint(trainer *x) {
    size_t n = strlen(x->output);
    if (n > 4 && !strcmp(x->output + n - 4, ".nmz")) n -= 4;
    snprintf(x->checkpoint, sizeof x->checkpoint, "%.*s.checkpoint.nmz", (int)n, x->output);
}

/* whole or not at all; 0 = ok */
static int save(trainer *x, const char *path, char *why, size_t n) {
    char beside[1300];
    snprintf(beside, sizeof beside, "%s.tmp", path);
    if (nmz_net_save(x->net, beside) != NMZ_OK) snprintf(why, n, "%s", nmz_last_error());
    else if (!SDL_RenamePath(beside, path)) snprintf(why, n, "%s", SDL_GetError());
    else return 0;
    SDL_RemovePath(beside);
    return -1;
}

static void save_checkpoint(trainer *x, int epoch, int batch) {
    char why[400];
    x->saved = SDL_GetTicks();
    if (save(x, x->checkpoint, why, sizeof why)) {
        note(x, "The checkpoint %s is not written: %s. The training goes on", x->checkpoint, why);
    } else if (!x->checkpoint_said++) {
        note(x, "Checkpoint %s: the model at batch %d of %d in epoch %d. It is written again and again", x->checkpoint,
             batch, x->batches, epoch);
    }
}

static int checkpoint_is_due(const trainer *x) {
    return x->checkpoint_minutes && SDL_GetTicks() - x->saved >= (unsigned long long)x->checkpoint_minutes * 60000;
}

/* the model remembers the texts that it saw, for a generation of new ones only */
static char *key_of(char *line, unsigned normalize) {
    size_t n = strlen(line), count = 0, i, used = 0;
    uint32_t *all = NULL;
    char *out;
    while (n && strchr(" \t\r", line[n - 1])) line[--n] = '\0';
    if (!normalize) return SDL_strdup(line);
    if (nmz_utf8_decode(line, n, &all, &count, NULL) != NMZ_OK) return NULL;
    count = nmz_text_normalize(all, count, normalize);
    out = SDL_malloc(4 * count + 1);
    for (i = 0; out && i < count; i++) {
        char one[5];
        int length = nmz_utf8_encode(all[i], one);
        memcpy(out + used, one, (size_t)length);
        used += (size_t)length;
    }
    if (out) out[used] = '\0';
    free(all);
    return out;
}

/* the lines of a file as such keys; *count: how many. NULL: there is no memory, or no such file */
static char **read_items(const char *path, unsigned normalize, int *count) {
    char *text = SDL_LoadFile(path, NULL), *line = text, *next, **all = NULL;
    size_t lines = 1, i;
    for (i = 0; text && text[i]; i++) lines += text[i] == '\n';
    if (text) all = calloc(lines, sizeof *all);
    if (all && !strncmp(line, "\xef\xbb\xbf", 3)) line += 3;
    for (*count = 0; all && line; line = next) {
        char *key;
        next = strchr(line, '\n');
        if (next) *next++ = '\0';
        key = key_of(line, normalize);
        if (key && *key) all[(*count)++] = key;
        else SDL_free(key);
    }
    SDL_free(text);
    return all;
}

/* The model remembers where its data came from. */
static void remember_source(trainer *x) {
    const nmz_vocab *v = nmz_net_vocab(x->net);
    const char *spec = x->o.data.all[0];
    char path[1100], *folder = SDL_GetCurrentDirectory(), **items = NULL;
    int count = 0;
    if (v && x->t->traits.is_sequence && lab_source_is_file(spec)) {
        lab_platform_resolve(spec, folder ? folder : "", path, sizeof path);
        if (v->items) items = read_items(spec, v->normalize, &count);
        if (nmz_net_set_data_source(x->net, path, (const char *const *)items, count) != NMZ_OK)
            note(x, "The model could not remember where its data came from: %s", nmz_last_error());
    }
    while (count) SDL_free(items[--count]);
    free(items);
    SDL_free(folder);
}

/* ------------------------------------------------------- while it trains */

static void show_progress(trainer *x, int epoch, double part_of_epoch, const char *phase) {
    lab_live *l = &x->run->live;
    double seconds = (double)(SDL_GetTicks() - x->started) / 1000;
    l->epoch = epoch;
    l->done = l->epochs ? ((double)epoch - 1 + part_of_epoch) / (double)l->epochs : 0;
    l->left_s = l->done > 0 && seconds > 1 ? seconds * (1 - l->done) / l->done : -1;
    snprintf(l->phase, sizeof l->phase, "%s", phase);
}

static int on_batch(const nmz_batch_info *b, void *user) {
    trainer *x = user;
    char phase[64];
    x->batches = b->n_batches;
    snprintf(phase, sizeof phase, "training: batch %d of %d", b->batch, b->n_batches);
    show_progress(x, b->epoch, (double)b->batch / b->n_batches, phase);
    if (!x->stopped && checkpoint_is_due(x) && b->batch < b->n_batches) save_checkpoint(x, b->epoch, b->batch);
    lab_library_yield();
    return tell(x);
}

static int on_phase(const nmz_phase_info *p, void *user) {
    trainer *x = user;
    char phase[64];
    snprintf(phase, sizeof phase, "%s %d%%", p->phase == NMZ_PHASE_VALIDATING ? "validating" : "evaluating",
             p->total ? (int)(100.0 * (double)p->done / (double)p->total) : 0);
    show_progress(x, p->epoch, 1, phase);
    lab_library_yield();
    return tell(x);
}

/* The signs of a model that does not learn, each said once. */
static void look_at_health(trainer *x, int epoch) {
    nmz_health h;
    if (!x->health_rows || (epoch != 1 && epoch % x->health_every)) return;
    if (nmz_net_health(x->net, x->parts[0], x->health_rows, &h) != NMZ_OK) return;
    if (!(x->warned & 1) && h.dead_units >= 2 && h.dead_units * 2 >= h.relu_units) {
        note(x, "%d of %d relu units give 0 for every sample (from layer %d on, epoch %d): a lower learning rate, or "
                "leaky_relu, keeps them alive", h.dead_units, h.relu_units, h.dead_layer + 1, epoch);
        x->warned |= 1;
    }
    if (!(x->warned & 2) && epoch >= 2 && h.outputs > 0 && h.const_outputs == h.outputs) {
        note(x, "The output is the same for every sample (epoch %d): a lower learning rate helps, or inputs on a "
                "smaller scale", epoch);
        x->warned |= 2;
    }
    if (!(x->warned & 4) && h.max_preact > 1e3) {
        note(x, "A unit gets as much as %.3g (layer %d, epoch %d): normalize the inputs, or lower the learning rate",
             h.max_preact, h.preact_layer + 1, epoch);
        x->warned |= 4;
    }
}

static void keep_outputs(trainer *x, const nmz_epoch_info *e) {
    int i;
    if (!e->val_auc || !e->improved) return;
    x->outputs = e->n_val_auc < MOST_OUTPUTS ? e->n_val_auc : MOST_OUTPUTS;
    for (i = 0; i < x->outputs; i++) {
        x->auc[i] = e->val_auc[i];
        x->accuracy[i] = e->val_output_accuracy ? e->val_output_accuracy[i] : NAN;
    }
}

static void write_sample(trainer *x, int epoch) {
    nmz_gen_opts g = nmz_net_gen_opts(x->net);
    char *text = NULL;
    g.prime = x->o.sample;
    g.length = x->o.sample_length ? x->o.sample_length : SAMPLE_LENGTH;
    g.seed = 1; /* (the same draw after each) */
    if (nmz_net_generate(x->net, &g, &text, NULL) == NMZ_OK) note(x, "After epoch %d: %s%s", epoch, g.prime, text);
    else note(x, "No text after epoch %d: %s", epoch, nmz_last_error());
    free(text);
}

static int on_epoch(const nmz_epoch_info *e, void *user) {
    trainer *x = user;
    x->run->live.loss = e->loss;
    x->run->live.val = e->val_loss;
    show_progress(x, e->epoch, 1, "training");
    look_at_health(x, e->epoch);
    keep_outputs(x, e);
    if (!x->stopped && ((x->checkpoint_epochs && e->epoch % x->checkpoint_epochs == 0) || checkpoint_is_due(x)))
        save_checkpoint(x, e->epoch, x->batches);
    if (!x->stopped && x->o.sample) write_sample(x, e->epoch);
    lab_library_yield();
    return tell(x);
}

/* ------------------------------------------------------------- how it ended */

/* "  1 0.912  2 0.874", if at least `least` of them are known */
static void note_outputs(trainer *x, const char *what, const double *all, int n, int least) {
    char line[1000] = "";
    size_t used = 0;
    int i, shown = 0;
    for (i = 0; i < n && used + 40 < sizeof line; i++) {
        if (isnan(all[i])) continue;
        used += (size_t)snprintf(line + used, sizeof line - used, "  %d %.3f", i + 1, all[i]);
        shown++;
    }
    if (shown >= least) note(x, "%s%s", what, line);
}

static void write_duration(double seconds, char *out, size_t n) {
    if (seconds < 60) snprintf(out, n, "%.1f s", seconds);
    else if (seconds < 3600) snprintf(out, n, "%d min %d s", (int)seconds / 60, (int)seconds % 60);
    else snprintf(out, n, "%d h %d min", (int)seconds / 3600, (int)seconds / 60 % 60);
}

/* the sentence that the program ends with */
static void write_outcome(trainer *x, const nmz_train_result *r) {
    char *out = x->run->outcome, time[40];
    size_t n = sizeof x->run->outcome, used;
    const char *how = r->converged ? "Converged after" : r->early_stopped ? "Early stop after" : "Trained";
    used = (size_t)snprintf(out, n, "%s %d epoch%s", how, r->epochs, r->epochs == 1 ? "" : "s");
    if (r->best_epoch > 0) used += (size_t)snprintf(out + used, n - used, " (kept epoch %d)", r->best_epoch);
    used += (size_t)snprintf(out + used, n - used, ": loss %.6g", r->loss);
    if (r->converged) used += (size_t)snprintf(out + used, n - used, " <= %g", x->o.train.target_loss);
    else if (x->o.train.target_loss > 0 && !r->early_stopped && !r->best_epoch)
        used += (size_t)snprintf(out + used, n - used, " (target %g not reached)", x->o.train.target_loss);
    if (r->n_val > 0) used += (size_t)snprintf(out + used, n - used, ", val %.6g", r->val_loss);
    if (!isnan(r->psnr)) used += (size_t)snprintf(out + used, n - used, ", PSNR %.2f dB", r->psnr);
    if (r->n_val > 0 && !isnan(r->val_psnr))
        used += (size_t)snprintf(out + used, n - used, ", val PSNR %.2f dB", r->val_psnr);
    if (r->n_val > 0 && !isnan(r->val_accuracy))
        used += (size_t)snprintf(out + used, n - used, ", val accuracy %.1f%%", 100 * r->val_accuracy);
    else if (!isnan(r->accuracy))
        used += (size_t)snprintf(out + used, n - used, ", accuracy %.1f%%", 100 * r->accuracy);
    write_duration((double)(SDL_GetTicks() - x->started) / 1000, time, sizeof time);
    snprintf(out + used, n - used, ", %s. Saved to %s", time, x->output);
}

static void write_stop(trainer *x, long steps) {
    char *out = x->run->outcome;
    size_t n = sizeof x->run->outcome;
    if (x->batches && steps > 0)
        snprintf(out, n, "Stopped after batch %ld of %d in epoch %ld: the model as it was then is saved to %s",
                 (steps - 1) % x->batches + 1, x->batches, (steps - 1) / x->batches + 1, x->output);
    else snprintf(out, n, "Stopped before the first batch: the model is saved to %s", x->output);
}

static int finish(trainer *x, const nmz_train_result *r, long steps) {
    double accuracy[MOST_OUTPUTS];
    char why[600], text[800];
    int n;
    remember_source(x);
    snprintf(x->run->live.phase, sizeof x->run->live.phase, "saving");
    x->fn(x->run, x->user);
    if (save(x, x->output, why, sizeof why)) {
        snprintf(text, sizeof text, "The trained model cannot be saved to %.150s: %.600s", x->output, why);
        return fail(x, LAB_PART_NONE, text);
    }
    if (x->stopped && r->stopped) {
        write_stop(x, steps);
        return 0;
    }
    if (r->norm_fit_rows > 0 && r->norm_fit_rows < 1000)
        note(x, "The normalization is fitted on %d rows only: another file can be named for it", r->norm_fit_rows);
    n = x->o.data.count == 1 ? nmz_net_output_accuracy(x->net, x->parts[0], accuracy, MOST_OUTPUTS) : 0;
    note_outputs(x, "Accuracy of each output, training:", accuracy, n < MOST_OUTPUTS ? n : MOST_OUTPUTS, 2);
    note_outputs(x, "Accuracy of each output, validation:", x->accuracy, x->outputs, 2);
    note_outputs(x, "AUC of each output, validation:", x->auc, x->outputs, 1);
    write_outcome(x, r);
    return 0;
}

/* -------------------------------------------------------------- all of it */

static void prepare(trainer *x, nmz_train_opts *o, nmz_parts_opts *parts) {
    const lab_order *a = &x->o;
    *o = a->train;
    o->on_epoch = on_epoch;
    o->on_batch = on_batch;
    o->on_phase = on_phase;
    o->user = x;
    o->output_metrics = 1;
    memset(parts, 0, sizeof *parts);
    parts->shuffle_parts = a->shuffle_files || a->shuffle_files_from;
    parts->shuffle_from = a->shuffle_files_from;
    parts->seed = a->has_seed ? a->seed : 1;
    x->checkpoint_epochs = a->checkpoint_epochs > 0 ? (int)a->checkpoint_epochs : 0;
    x->checkpoint_minutes = a->checkpoint_minutes >= 0 ? (int)a->checkpoint_minutes : CHECKPOINT_MINUTES;
    name_checkpoint(x);
    if (a->data.count == 1 && !x->parts[0]->time_steps && !x->t->traits.is_sequence) {
        x->health_rows = o->batch_size > 0 && o->batch_size < MOST_ROWS ? o->batch_size : MOST_ROWS;
        x->health_every = o->max_epochs >= 10 ? o->max_epochs / 10 : 1;
    }
    x->run->live.epochs = o->max_epochs;
    x->started = x->saved = SDL_GetTicks();
}

static int train(trainer *x) {
    nmz_train_opts o;
    nmz_parts_opts parts;
    nmz_train_result r;
    const nmz_dataset *const *all = (const nmz_dataset *const *)x->parts;
    long before = nmz_net_step(x->net);
    nmz_status s;
    memset(&r, 0, sizeof r);
    prepare(x, &o, &parts);
    if (x->o.data.count == 1 && !parts.shuffle_parts) s = nmz_net_train_val(x->net, all[0], x->validation, &o, &r);
    else s = nmz_net_train_parts(x->net, all, (int)x->o.data.count, x->validation, &o, &parts, &r);
    if (s != NMZ_OK) return fail(x, LAB_PART_NONE, nmz_last_error());
    return finish(x, &r, nmz_net_step(x->net) - before);
}

/* the device and how it computes, for this thread; "": as the profile says */
static int choose_device(trainer *x) {
    const char *device = x->o.device ? x->o.device : "auto";
    const char *kernels = x->o.cpu_kernels ? x->o.cpu_kernels : x->c->cpu_kernels;
    const char *driver = x->o.gpu_driver ? x->o.gpu_driver : x->c->gpu_driver;
    nmz_cpu_kernels k = NMZ_CPU_FAST;
    nmz_gpu_driver d = NMZ_GPU_NATIVE;
    size_t at = lab_command_find(&x->t->command, "--device");
    lab_devices_prepare(x->c);
    if (kernels[0]) nmz_cpu_kernels_parse(kernels, &k);
    if (driver[0]) nmz_gpu_driver_parse(driver, &d);
    if (nmz_cpu_kernels_set_thread((int)k) == NMZ_OK && nmz_gpu_driver_set_thread((int)d) == NMZ_OK &&
        nmz_backend_select_thread(device) == NMZ_OK)
        return 0;
    return fail(x, at < x->t->command.count ? x->t->command.parts[at] : LAB_PART_NONE, nmz_last_error());
}

static int is_file(const char *path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE;
}

void lab_trainer_find(const char *folder, const char *model, char *out, size_t n) {
    char exact[1200];
    snprintf(exact, sizeof exact, "%s/%s", folder, model);
    snprintf(out, n, "%s/%s.nmz", folder, model);
    if (!is_file(out) && is_file(exact)) snprintf(out, n, "%s", exact);
}

static int run(trainer *x) {
    lab_startable checked;
    lab_trainer_find(x->t->folder, x->t->model, x->path, sizeof x->path);
    if (tell_phase(x, "reading the model")) return -1;
    if (nmz_net_load(&x->net, x->path) != NMZ_OK) return fail(x, LAB_PART_MODEL, nmz_last_error());
    if (lab_order_read(&x->o, x->t, nmz_net_train_config(x->net), &checked))
        return fail(x, checked.part, checked.error);
    lab_platform_resolve(x->o.output ? x->o.output : x->path, x->t->folder, x->output, sizeof x->output);
    if (x->o.normalize_groups &&
        nmz_net_set_normalization_groups(x->net, !strcmp(x->o.normalize_groups, "feature")
                                                     ? NMZ_NORM_GROUPS_FEATURE
                                                     : NMZ_NORM_GROUPS_CHANNEL) != NMZ_OK)
        return fail(x, LAB_PART_NONE, nmz_last_error());
    return choose_device(x) || load_all(x) || train(x) ? -1 : 0;
}

int lab_trainer_run(const lab_config *c, const lab_training *t, lab_trainer_fn fn, void *user, lab_local_run *result,
                    int *part, char *err, size_t errn) {
    trainer *x = calloc(1, sizeof *x);
    size_t i;
    int failed;
    memset(result, 0, sizeof *result);
    result->live.loss = result->live.val = result->live.last_val = NAN;
    result->live.left_s = result->live.plan_left_s = -1;
    snprintf(result->live.model, sizeof result->live.model, "%.120s", t->model);
    *part = LAB_PART_NONE;
    if (!x) {
        snprintf(err, errn, "Out of memory");
        return -1;
    }
    x->c = c;
    x->t = t;
    x->fn = fn;
    x->user = user;
    x->run = result;
    x->err = err;
    x->errn = errn;
    x->part = part;
    lab_library_lock();
    failed = run(x);
    for (i = 0; x->parts && i < x->o.data.count; i++) nmz_dataset_free(x->parts[i]);
    nmz_dataset_free(x->validation);
    nmz_net_free(x->net);
    nmz_backend_select_thread(NULL);
    lab_library_unlock();
    free(x->parts);
    lab_order_free(&x->o);
    free(x);
    return failed;
}
