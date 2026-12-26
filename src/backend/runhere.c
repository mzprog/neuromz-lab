/* runhere.c — a run of a model on this computer, with the NeuroMZ library. */
#include "library.h"
#include "loader.h"
#include "look.h"
#include "platform.h"
#include "runner.h"
#include "trainer.h"

#include <neuromz_layer.h>

#include <SDL3/SDL.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MOST_CLASSES 20 /* of a table */
#define MOST_ROUND 1024 /* names that are made at once */
#define DEFAULT_ITEMS 10

static int library_failed(lab_run *x, int part) { return lab_run_fail(x, part, "%s", nmz_last_error()); }
static int no_memory(lab_run *x) { return lab_run_fail(x, LAB_PART_NONE, "Out of memory"); }

/* ------------------------------------------------------------- generate */

typedef struct streaming {
    lab_run *x;
    const char *prime; /* that is still to show, before the first piece */
} streaming;

/* before each position that is written: the others who need the library use it, too */
static int on_step(void *user) {
    lab_library_yield();
    return lab_run_tell(((streaming *)user)->x, NULL);
}

static int on_text(void *user, const char *text, size_t n) {
    streaming *s = user;
    if (s->prime) lab_run_write(s->x, s->prime, strlen(s->prime));
    s->prime = NULL;
    return lab_run_write(s->x, text, n);
}

/* what the model sees beside the text, to free */
static int read_image(lab_run *x, nmz_net *net, float **image) {
    int c, h, w;
    nmz_net_image_input(net, &c, &h, &w, NULL);
    *image = malloc((size_t)c * (size_t)h * (size_t)w * sizeof **image);
    if (!*image) return no_memory(x);
    return nmz_image_load(x->ask.image, c, h, w, x->ask.o.resize, *image) == NMZ_OK
               ? 0
               : library_failed(x, lab_run_part(x, "--image"));
}

/* one text, which shows as it comes */
static int write_one(lab_run *x, nmz_net *net, nmz_gen_opts *g, streaming *s) {
    const char *prime = s->prime;
    nmz_gen_session *session = NULL;
    char *out = NULL;
    int failed;
    g->seed = x->seed;
    if (!x->ask.out) g->on_text = on_text;
    if (nmz_gen_session_new(net, &session) != NMZ_OK || nmz_gen_session_generate(session, g, &out, NULL) != NMZ_OK) {
        failed = library_failed(x, LAB_PART_NONE);
    } else {
        if (!x->ask.out && s->prime) lab_run_write(x, s->prime, strlen(s->prime)); /* (nothing was written) */
        if (!x->ask.out) lab_run_write(x, "\n", 1);
        lab_run_wrote(x, out);
        failed = lab_run_finish(x, 1, prime, out);
    }
    nmz_gen_session_free(session);
    free(out);
    return failed;
}

/* several, all at once, each from a seed of its own */
static int write_several(lab_run *x, nmz_net *net, nmz_gen_opts *g) {
    const char *prime = x->ask.continuation ? NULL : x->prime;
    char **all = calloc((size_t)x->ask.count, sizeof *all), title[60];
    int i, failed = 0;
    if (!all) return no_memory(x);
    g->seed = x->seed;
    if (nmz_net_generate_batch(net, g, x->ask.count, all, NULL) != NMZ_OK) failed = library_failed(x, LAB_PART_NONE);
    for (i = 0; !failed && i < x->ask.count; i++) {
        if (!x->ask.out) {
            snprintf(title, sizeof title, "--- seed %llu\n", x->seed + (unsigned long long)i);
            lab_text_say(&x->text, "%s", title); /* (its line break is one, also with --escape) */
            if (prime) lab_run_write(x, prime, strlen(prime));
            lab_run_write(x, all[i], strlen(all[i]));
            lab_text_add(&x->text, "\n", 1);
        }
        lab_run_wrote_one(x, all[i], x->seed + (unsigned long long)i);
        failed = lab_run_finish(x, i + 1, prime, all[i]);
    }
    for (i = 0; i < x->ask.count; i++) free(all[i]);
    free(all);
    return failed;
}

/* the names that the model knows from its training */
typedef struct known {
    const nmz_net *net;
    char *lines; /* the file that has them, line after line; NULL: the model tells */
} known;

/* a line of the file is this one; blanks at its end do not count */
static int has_line(const char *lines, const char *item) {
    size_t length = strlen(item);
    const char *p = lines;
    if (!strncmp(p, "\xef\xbb\xbf", 3)) p += 3;
    while (*p) {
        size_t n = strcspn(p, "\n"), end = n;
        while (end && (p[end - 1] == ' ' || p[end - 1] == '\t' || p[end - 1] == '\r')) end--;
        if (end == length && !memcmp(p, item, length)) return 1;
        p += n + (p[n] == '\n');
    }
    return 0;
}

static int is_known(lab_run *x, const known *k, const char *out) {
    lab_text full = {0};
    int is;
    lab_text_say(&full, "%s%s", x->prime ? x->prime : "", out);
    is = k->lines ? has_line(k->lines, lab_text_of(&full)) : nmz_net_knows_item(k->net, lab_text_of(&full)) > 0;
    lab_text_free(&full);
    return is;
}

static int find_known(lab_run *x, const nmz_net *net, known *k) {
    const char *data = x->ask.o.data.count ? x->ask.o.data.all[0] : NULL;
    const char *own = nmz_net_knows_item(net, "") < 0 ? nmz_net_data_path(net) : NULL;
    k->net = net;
    k->lines = data ? SDL_LoadFile(data, NULL) : own ? SDL_LoadFile(own, NULL) : NULL;
    if (data && !k->lines)
        return lab_run_fail(x, lab_run_part(x, "--data"), "%s cannot be read: %s", data, SDL_GetError());
    if (!x->ask.new_only || k->lines || nmz_net_knows_item(net, "") >= 0) return 0;
    return lab_run_fail(x, lab_run_part(x, "--new-only"), "This model does not keep the names that it was trained on: "
                                                          "choose the file that has them");
}

/* names, each once: rounds of them, until there are enough. (The program does the same: the names are.) */
static int write_items(lab_run *x, nmz_net *net, nmz_gen_opts *g) {
    int count = x->ask.count ? x->ask.count : DEFAULT_ITEMS, made = 0, attempts = 0, failed, i;
    char **seen = calloc((size_t)count, sizeof *seen), **round = NULL;
    known k = {0};
    g->stop_at_end = 1;
    failed = seen ? find_known(x, net, &k) : no_memory(x);
    while (!failed && !x->stopped && made < count && attempts < 50 * count) {
        int rows = count - made < MOST_ROUND ? count - made : MOST_ROUND;
        if (rows > 50 * count - attempts) rows = 50 * count - attempts;
        round = calloc((size_t)rows, sizeof *round);
        g->seed = x->seed + (unsigned long long)attempts;
        if (!round) failed = no_memory(x);
        else if (nmz_net_generate_batch(net, g, rows, round, NULL) != NMZ_OK) failed = library_failed(x, LAB_PART_NONE);
        for (i = 0; !failed && !x->stopped && i < rows; i++) {
            char *one = round[i];
            size_t n = strlen(one);
            int is_there = 0, knows, j;
            if (made == count) break;
            attempts++;
            if (n && one[n - 1] == '\n') one[--n] = '\0';
            for (j = 0; j < made && !is_there; j++) is_there = !strcmp(seen[j], one);
            knows = n && is_known(x, &k, one);
            if (!n || is_there || (x->ask.new_only && knows)) continue;
            seen[made++] = one;
            round[i] = NULL;
            if (!x->ask.out) {
                char number[24];
                snprintf(number, sizeof number, "  %2d. ", made);
                lab_text_say(&x->text, "%s%s%s%s", number, x->prime ? x->prime : "", one,
                             knows ? "   (in the training data)" : "");
                lab_text_add(&x->text, "\n", 1);
            }
            lab_run_wrote_name(x, x->prime, one, knows);
            failed = lab_run_finish(x, made, x->ask.continuation ? NULL : x->prime, one);
        }
        for (i = 0; round && i < rows; i++) free(round[i]);
        free(round);
    }
    if (!failed && !x->stopped && made < count)
        lab_text_say(&x->notes, "Only %d different name%s after %d attempts\n", made, made == 1 ? "" : "s", attempts);
    for (i = 0; i < made; i++) free(seen[i]);
    free(seen);
    SDL_free(k.lines);
    return failed;
}

static int generate(lab_run *x, nmz_net *net) {
    const lab_ask *a = &x->ask;
    const nmz_vocab *v = nmz_net_vocab(net);
    nmz_gen_opts g = nmz_net_gen_opts(net);
    streaming s;
    float *image = NULL;
    int failed;
    if (a->image && read_image(x, net, &image)) {
        free(image);
        return -1;
    }
    g.prime = x->prime;
    g.image = image;
    g.stops = a->stops;
    g.n_stops = a->stop_count;
    if (a->end) g.stop = *a->end ? a->end : NULL;
    if (a->length) g.length = a->length;
    if (a->temperature > 0) g.temperature = (float)a->temperature;
    if (a->has_top_k) g.top_k = a->top_k;
    if (a->top_p > 0) g.top_p = (float)a->top_p;
    if (a->repetition_penalty > 0) g.repetition_penalty = (float)a->repetition_penalty;
    if (a->context) g.context = a->context;
    g.no_cache = a->no_cache;
    lab_run_window(x, nmz_gen_window(net, &g));
    s.x = x;
    s.prime = a->continuation ? NULL : x->prime;
    g.on_step = on_step;
    g.user = &s;
    lab_run_tell(x, "writing");
    if (v && v->items) failed = write_items(x, net, &g);
    else failed = a->count > 1 ? write_several(x, net, &g) : write_one(x, net, &g, &s);
    free(image);
    return failed;
}

/* the i-th image, into a file of its own */
static int save_image(lab_run *x, const char *path, const float *y, const int shape[3], const char *more) {
    /* (the folders first; the library writes the file) */
    x->out->are_images = 1;
    if (lab_run_save(x, path, "", 0)) return -1;
    if (nmz_image_save(path, y, shape[0], shape[1], shape[2]) != NMZ_OK)
        return lab_run_fail(x, lab_run_part(x, "--out"), "%s cannot be written: %s", path, nmz_last_error());
    if (lab_run_keep_image(x)) return -1;
    lab_text_say(&x->notes, "Wrote %s (%dx%dx%d%s)\n", path, shape[0], shape[1], shape[2], more);
    return 0;
}

static int draw(lab_run *x, nmz_net *net) {
    const lab_ask *a = &x->ask;
    nmz_diffuse_opts o = nmz_diffuse_defaults();
    int shape[3], count = a->count ? a->count : 1, i, failed = 0;
    size_t size;
    float *y;
    char more[100], path[1024];
    nmz_net_image_output(net, &shape[0], &shape[1], &shape[2]);
    size = (size_t)shape[0] * (size_t)shape[1] * (size_t)shape[2];
    o.seed = x->seed;
    if (a->steps) o.steps = a->steps;
    if (a->has_guidance) o.guidance = a->guidance;
    y = malloc((size_t)count * size * sizeof *y);
    if (!y) return no_memory(x);
    lab_run_tell(x, "drawing");
    if (nmz_net_diffuse(net, x->prime ? x->prime : "", count, &o, y) != NMZ_OK)
        failed = library_failed(x, LAB_PART_NONE);
    snprintf(more, sizeof more, ", seed %llu, %d steps, guidance %g", x->seed, o.steps, o.guidance);
    for (i = 0; !failed && i < count; i++) {
        lab_run_path(x, a->out, i + 1, path, sizeof path);
        failed = save_image(x, path, y + (size_t)i * size, shape, more);
    }
    free(y);
    return failed;
}

static int draw_from_image(lab_run *x, nmz_net *net) {
    const nmz_layer *first = nmz_net_layer(net, 0);
    int in[3] = {1, 1, 1}, shape[3], i, failed;
    char path[1024];
    float *image, *y;
    for (i = 0; i < 3 && first->in_rank == 3; i++) in[i] = first->in_shape[i];
    nmz_net_image_output(net, &shape[0], &shape[1], &shape[2]);
    image = malloc((size_t)nmz_net_input_size(net) * sizeof *image);
    y = malloc((size_t)nmz_net_output_size(net) * sizeof *y);
    if (!image || !y) failed = no_memory(x);
    else if (nmz_image_load(x->ask.image, in[0], in[1], in[2], x->ask.o.resize, image) != NMZ_OK)
        failed = library_failed(x, lab_run_part(x, "--image"));
    else if (nmz_net_predict(net, image, y) != NMZ_OK) failed = library_failed(x, LAB_PART_NONE);
    else {
        lab_run_path(x, x->ask.out, 1, path, sizeof path);
        failed = save_image(x, path, y, shape, "");
    }
    free(image);
    free(y);
    return failed;
}

/* -------------------------------------------------------------- predict */

/* the names of the classes, to free; NULL: the outputs have none */
static const char **class_names(const nmz_net *net) {
    int count = nmz_net_class_count(net), i;
    const char **names = count > 0 && count == nmz_net_output_size(net) ? calloc((size_t)count, sizeof *names) : NULL;
    for (i = 0; names && i < count; i++) names[i] = nmz_net_class_name(net, i);
    return names;
}

/* the largest */
static int best_of(const float *y, int n) {
    int i, best = 0;
    for (i = 1; i < n; i++)
        if (y[i] > y[best]) best = i;
    return best;
}

/* Predict for rows of numbers. */
static int predict_rows(lab_run *x, nmz_net *net, const float *rows, int count, int is_one, const float *targets) {
    int outputs = nmz_net_output_size(net), i;
    const char **names = class_names(net);
    float *y = malloc((size_t)count * (size_t)outputs * sizeof *y);
    nmz_status s = !y ? NMZ_ERR_NOMEM
                      : is_one ? nmz_net_predict(net, rows, y) : nmz_net_predict_batch(net, rows, count, y);
    for (i = 0; s == NMZ_OK && i < count; i++)
        lab_run_outputs(x, y + (size_t)i * (size_t)outputs, outputs, names, is_one,
                        targets && names ? names[best_of(targets, outputs)] : NULL);
    free(y);
    free(names);
    if (!y) return no_memory(x);
    return s == NMZ_OK ? 0 : library_failed(x, LAB_PART_NONE);
}

static int load(lab_run *x, nmz_net *net, int limit, int inputs_only, nmz_dataset **d) {
    const lab_order *o = &x->ask.o;
    lab_loading how = {0};
    how.validates = 1;
    how.inputs_only = inputs_only;
    how.limit = limit;
    how.seed = o->has_seed ? o->seed : 1;
    *x->part = x->ask.data_part;
    lab_run_tell(x, "reading the data");
    if (lab_load(net, o, x->t, o->data.all[0], &how, d, x->err, x->errn)) return -1;
    *x->part = LAB_PART_NONE;
    lab_run_tell(x, "computing");
    return 0;
}

static int predict_sample(lab_run *x, nmz_net *net) {
    nmz_dataset *d = NULL;
    int at = x->ask.sample - 1, failed = load(x, net, x->ask.sample, 0, &d);
    float *row = failed ? NULL : malloc((size_t)d->n_inputs * sizeof *row);
    if (!failed && !row) failed = no_memory(x);
    else if (!failed && at >= d->n_samples)
        failed = lab_run_fail(x, lab_run_part(x, "--sample"), "The data has only %d rows", d->n_samples);
    else if (!failed && nmz_dataset_inputs(d, NULL, at, 1, row) != NMZ_OK) failed = library_failed(x, LAB_PART_NONE);
    if (!failed) {
        int has_targets = d->n_outputs == nmz_net_output_size(net);
        failed = predict_rows(x, net, row, 1, 1, has_targets ? d->y + (size_t)at * (size_t)d->n_outputs : NULL);
    }
    free(row);
    nmz_dataset_free(d);
    return failed;
}

/* the name of a column of predictions */
static void name_column(const nmz_net *net, int k, char *out, size_t n) {
    int outputs = nmz_net_output_size(net);
    int half = nmz_net_loss_kind(net) == NMZ_LOSS_GAUSSIAN_NLL ? outputs / 2 : 0;
    if (k >= outputs) snprintf(out, n, "target%d", k - outputs);
    else if (nmz_net_class_count(net) == outputs) snprintf(out, n, "p_%s", nmz_net_class_name(net, k));
    else if (half) snprintf(out, n, "%s%d", k < half ? "mean" : "sd", k % half);
    else snprintf(out, n, "out%d", k);
}

/* the predictions as a table in the binary format */
static int save_table(lab_run *x, const nmz_net *net, const char *path, const float *all, int rows, int columns) {
    char (*names)[96] = calloc((size_t)columns, sizeof *names);
    const char **list = calloc((size_t)columns, sizeof *list);
    nmz_table *table = NULL;
    int k, failed = !names || !list ? no_memory(x) : 0;
    for (k = 0; !failed && k < columns; k++) {
        name_column(net, k, names[k], sizeof names[k]);
        list[k] = names[k];
    }
    if (!failed && lab_run_save(x, path, "", 0)) failed = -1;
    if (!failed && (nmz_table_create(&table, rows, columns, all, list) != NMZ_OK ||
                    nmz_table_save_nmzd(table, 1, path) != NMZ_OK))
        failed = library_failed(x, lab_run_part(x, "--out"));
    nmz_table_free(table);
    free(names);
    free(list);
    return failed;
}

/* the same as lines of text; *head: so long is the one with the names of the columns */
static void write_table(const nmz_net *net, const float *all, int rows, int columns, lab_text *t, size_t *head) {
    char name[96];
    int r, k;
    for (k = 0; k < columns; k++) {
        name_column(net, k, name, sizeof name);
        lab_text_say(t, "%s%s", name, k + 1 < columns ? "," : "\n");
    }
    *head = t->n;
    for (r = 0; r < rows; r++)
        for (k = 0; k < columns; k++)
            lab_text_say(t, "%.9g%s", (double)all[(size_t)r * (size_t)columns + (size_t)k],
                         k + 1 < columns ? "," : "\n");
}

/* The predictions for all of the data, and with_targets what they should be, into the file or the result. */
static int put_predictions(lab_run *x, nmz_net *net, const nmz_dataset *d, int with_targets) {
    int outputs = nmz_net_output_size(net), targets = with_targets ? d->n_outputs : 0, columns = outputs + targets;
    int r, failed = 0;
    size_t rows = (size_t)d->n_samples, name_length = x->ask.out ? strlen(x->ask.out) : 0, head = 0;
    float *y = malloc(rows * (size_t)outputs * sizeof *y + 1), *all = malloc(rows * (size_t)columns * sizeof *all + 1);
    lab_text t = {0};
    char path[1024] = "";
    if (!y || !all) failed = no_memory(x);
    else if (nmz_net_predict_dataset(net, d, y, NULL, NULL, NULL) != NMZ_OK) failed = library_failed(x, LAB_PART_NONE);
    for (r = 0; !failed && r < d->n_samples; r++) {
        memcpy(all + (size_t)r * (size_t)columns, y + (size_t)r * (size_t)outputs, (size_t)outputs * sizeof *all);
        if (targets)
            memcpy(all + (size_t)r * (size_t)columns + outputs, d->y + (size_t)r * (size_t)targets,
                   (size_t)targets * sizeof *all);
    }
    if (x->ask.out) lab_platform_resolve(x->ask.out, "", path, sizeof path);
    if (!failed) write_table(net, all, d->n_samples, columns, &t, &head);
    if (t.is_broken) failed = no_memory(x);
    if (!failed && name_length > 5 && !strcmp(x->ask.out + name_length - 5, ".nmzd")) {
        failed = save_table(x, net, path, all, d->n_samples, columns);
    } else if (!failed) {
        size_t from = x->ask.no_out_header ? head : 0;
        if (x->ask.out) failed = lab_run_save(x, path, lab_text_of(&t) + from, t.n - from);
        else lab_text_add(&x->text, lab_text_of(&t) + from, t.n - from);
    }
    if (!failed && !with_targets && (x->ask.out || x->ask.no_out_header)) { /* (else the text has it) */
        x->out->table = t.s;
        memset(&t, 0, sizeof t);
    }
    if (!failed && x->ask.out)
        lab_text_say(&x->notes, "Wrote the predictions for %d row%s to %s\n", d->n_samples,
                     d->n_samples == 1 ? "" : "s", path);
    lab_text_free(&t);
    free(y);
    free(all);
    return failed;
}

static int predict_file(lab_run *x, nmz_net *net) {
    nmz_dataset *d = NULL;
    int failed = load(x, net, x->ask.o.limit, 1, &d) || put_predictions(x, net, d, 0);
    nmz_dataset_free(d);
    return failed ? -1 : 0;
}

/* ----------------------------------------------------------------- test */

/* how often each class was taken for which */
static int count_classes(lab_run *x, nmz_net *net, const nmz_dataset *d) {
    int classes = nmz_net_output_size(net), r, failed;
    const char **names = class_names(net);
    float *row = malloc((size_t)d->n_inputs * sizeof *row + 1), *y = malloc((size_t)classes * sizeof *y);
    failed = !row || !y ? no_memory(x) : lab_run_confusion(x, classes, names);
    for (r = 0; !failed && r < d->n_samples; r++) {
        if (nmz_dataset_inputs(d, NULL, r, 1, row) != NMZ_OK || nmz_net_predict(net, row, y) != NMZ_OK)
            failed = library_failed(x, LAB_PART_NONE);
        else x->out->confusion[best_of(d->y + (size_t)r * (size_t)classes, classes) * classes + best_of(y, classes)]++;
    }
    free(names);
    free(row);
    free(y);
    return failed;
}

/* each part of a loss that has several */
static int test_heads(lab_run *x, nmz_net *net, const nmz_dataset *d) {
    double loss, accuracy, losses[NMZ_MAX_LOSS_HEADS], accuracies[NMZ_MAX_LOSS_HEADS], each[64];
    int count = nmz_net_loss_head_count(net), i, outputs;
    if (nmz_net_evaluate_batch(net, d, x->ask.batch, &loss, &accuracy, losses, accuracies) != NMZ_OK)
        return library_failed(x, LAB_PART_NONE);
    for (i = 0; i < count; i++) {
        nmz_loss_head h;
        char name[80], right[40] = "";
        nmz_net_loss_head(net, i, &h);
        snprintf(name, sizeof name, "Outputs %d-%d (%s, weight %g)", h.first, h.first + h.count - 1,
                 nmz_head_kind_name(h.kind), (double)h.weight);
        if (!isnan(accuracies[i])) snprintf(right, sizeof right, ", accuracy %.1f%%", 100 * accuracies[i]);
        lab_run_number(x, name, "loss %.6g%s", losses[i], right);
    }
    outputs = nmz_net_output_accuracy(net, d, each, 64);
    lab_run_output_accuracy(x, each, outputs < 64 ? outputs : 64);
    return 0;
}

/* a model that makes an image */
static int test_images(lab_run *x, nmz_net *net, const nmz_dataset *d) {
    double loss, psnr, before;
    lab_run_number(x, "Images", "%d", d->n_samples);
    if (x->t->is_diffusion) {
        if (nmz_net_evaluate_batch(net, d, x->ask.batch, &loss, &psnr, NULL, NULL) != NMZ_OK)
            return library_failed(x, LAB_PART_NONE);
        lab_run_number(x, "Error of the noise (mse)", "%.6g", loss);
        return 0;
    }
    if (nmz_net_evaluate_image(net, d, x->ask.batch, &loss, &psnr, &before) != NMZ_OK)
        return library_failed(x, LAB_PART_NONE);
    lab_run_number(x, "Error (L1)", "%.6g", loss);
    lab_run_number(x, "PSNR", "%.2f dB", psnr);
    lab_run_number(x, "PSNR of the noisy images", "%.2f dB", before);
    return 0;
}

static int test_rows(lab_run *x, nmz_net *net, const nmz_dataset *d) {
    nmz_loss kind = nmz_net_loss_kind(net);
    int outputs = nmz_net_output_size(net);
    int is_forecast = kind == NMZ_LOSS_HUBER || kind == NMZ_LOSS_GAUSSIAN_NLL;
    double loss, accuracy;
    if (nmz_net_evaluate_batch(net, d, x->ask.batch, &loss, &accuracy, NULL, NULL) != NMZ_OK)
        return library_failed(x, LAB_PART_NONE);
    lab_run_number(x, "Samples", "%d", d->n_samples);
    lab_run_number(x, "Loss", "%.6g", loss);
    if (kind == NMZ_LOSS_CROSS_ENTROPY && d->time_steps) lab_run_number(x, "Perplexity", "%.3f", exp(loss));
    lab_run_accuracy(x, accuracy);
    if (kind == NMZ_LOSS_HEADS) return test_heads(x, net, d);
    return !is_forecast && outputs > 1 && outputs <= MOST_CLASSES && isfinite(accuracy) && d->n_outputs == outputs
               ? count_classes(x, net, d)
               : 0;
}

static int test(lab_run *x, nmz_net *net) {
    nmz_dataset *d = NULL;
    int failed = load(x, net, x->ask.o.limit, 0, &d);
    if (!failed) failed = x->t->draws_images ? test_images(x, net, d) : test_rows(x, net, d);
    if (!failed && x->ask.out) failed = put_predictions(x, net, d, 1);
    nmz_dataset_free(d);
    return failed;
}

/* ------------------------------------------------------------- all of it */

static int run(lab_run *x, nmz_net *net) {
    float *rows = NULL;
    int count, failed;
    switch (x->r->way) {
    case LAB_WAY_WRITE: return generate(x, net);
    case LAB_WAY_DRAW: return draw(x, net);
    case LAB_WAY_IMAGE: return draw_from_image(x, net);
    case LAB_WAY_NUMBERS: return predict_rows(x, net, x->ask.inputs, 1, 1, NULL);
    case LAB_WAY_SAMPLE: return predict_sample(x, net);
    case LAB_WAY_FILE: return predict_file(x, net);
    case LAB_WAY_TEST: return test(x, net);
    case LAB_WAY_ROWS: break;
    default: return lab_look_here(x, net);
    }
    if (lab_read_rows(x->ask.rows, x->t->inputs, &rows, &count, x->err, x->errn)) {
        *x->part = lab_run_part(x, "--rows");
        return -1;
    }
    failed = predict_rows(x, net, rows, count, 0, NULL);
    free(rows);
    return failed;
}

int lab_run_here(lab_run *x) {
    const lab_training *b = &x->r->base;
    const lab_order *o = &x->ask.o;
    char path[1200];
    nmz_net *net = NULL;
    int failed;
    lab_run_tell(x, "reading the model");
    lab_trainer_find(b->folder, b->model, path, sizeof path);
    lab_library_lock();
    if (nmz_net_load(&net, path) != NMZ_OK) failed = library_failed(x, LAB_PART_MODEL);
    else if (lab_choose_device(x->c, o->device, o->gpu_driver, o->cpu_kernels))
        failed = library_failed(x, lab_run_part(x, "--device"));
    else {
        /* (the program computes what it explains with the reference kernels, whichever are chosen) */
        if (lab_way_takes_sample(x->r->way) || x->r->way == LAB_WAY_COMPARE)
            nmz_cpu_kernels_set_thread(NMZ_CPU_REFERENCE);
        failed = run(x, net);
    }
    nmz_net_free(net);
    nmz_backend_select_thread(NULL);
    lab_library_unlock();
    return failed;
}
