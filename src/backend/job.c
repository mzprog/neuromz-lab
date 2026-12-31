/* job.c — all that a server tells about one job, as the neuromz program's `jobs show`, `jobs wait` and `jobs output`
 * print it. */
#include "backend.h"
#include "server.h"
#include "../format.h"

#include "states.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void lab_job_details_free(lab_job_details *d) {
    if (!d) return;
    free(d->error);
    free(d->waits_for);
    free(d->failure);
    lab_facts_free(d->facts, d->fact_count);
    lab_facts_free(d->notes, d->note_count);
    lab_ranks_free(d->ranks, d->rank_count);
    free(d->samples);
    free(d->output);
    free(d->epochs);
    free(d->per_file);
    lab_texts_free(d->validations, d->validation_count);
    lab_job_let_go(&d->job);
    lab_live_let_go(&d->live);
    free(d);
}

lab_job_details *lab_job_details_copy(const lab_job_details *d) {
    lab_job_details *c = lab_copy_of(d, sizeof *d);
    int texts;
    if (!c) return NULL;
    lab_job_hold(&c->job);
    lab_live_hold(&c->live);
    c->facts = lab_facts_copy(d->facts, d->fact_count);
    c->notes = lab_facts_copy(d->notes, d->note_count);
    c->ranks = lab_ranks_copy(d->ranks, d->rank_count);
    if (!c->facts) c->fact_count = 0;
    if (!c->notes) c->note_count = 0;
    if (!c->ranks) c->rank_count = 0;
    texts = lab_copy_text(&c->error, d->error);
    texts = lab_copy_text(&c->waits_for, d->waits_for) && texts;
    texts = lab_copy_text(&c->failure, d->failure) && texts;
    texts = lab_copy_text(&c->samples, d->samples) && texts;
    texts = lab_copy_text(&c->output, d->output) && texts;
    c->epochs = lab_copy_of(d->epochs, d->epoch_count * sizeof *d->epochs);
    c->per_file = d->per_file ? lab_copy_of(d->per_file, 2 * d->epoch_count * d->validation_count * sizeof *d->per_file)
                              : NULL;
    c->validations = lab_texts_copy(d->validations, d->validation_count);
    if (!c->validations) c->validation_count = 0;
    if (c->facts && c->notes && c->ranks && c->epochs && texts && !c->per_file == !d->per_file &&
        !c->validations == !d->validations)
        return c;
    lab_job_details_free(c);
    return NULL;
}

/* ------------------------------------------------------------- the facts */

/* the next of the facts, or of the notes; without memory for it the details are broken (read_item says so) */
#if defined(__GNUC__)
__attribute__((format(printf, 5, 6)))
#endif
static void add(lab_job_details *d, lab_fact **list, size_t *count, const char *name, const char *format, ...) {
    va_list args;
    va_start(args, format);
    if (lab_fact_vadd(list, count, name, format, args)) d->is_broken = 1;
    va_end(args);
}

#define FACT(name, ...) add(d, &d->facts, &d->fact_count, name, __VA_ARGS__)
#define NOTE(name, ...) add(d, &d->notes, &d->note_count, name, __VA_ARGS__)

static const char *plural(long long count) { return count == 1 ? "" : "s"; }

/* the texts of a list, or its numbers, with a comma between them: all of them */
static void join(const nmzp_val *list, lab_text *out) {
    size_t i;
    double number;
    for (i = 0; list && list->type == NMZP_ARRAY && i < list->n; i++) {
        const char *text = nmzp_str(list->items[i]), *comma = i ? ", " : "";
        if (text) lab_text_say(out, "%s%s", comma, text);
        else if (nmzp_num(list->items[i], &number)) lab_text_say(out, "%s%.4g", comma, number);
    }
}

static void add_number(lab_job_details *d, const nmzp_val *result, const char *key, const char *name, double times,
                       const char *format) {
    double number = lab_get_number(result, key);
    if (!isnan(number)) FACT(name, format, number * times);
}

/* (round 6a: val-per-file) with several files to validate on, the loss and the accuracy on each at the epoch that the
 * model keeps, as `jobs show` says it: "validation NAME: loss X, accuracy Y%" */
static void add_per_file(lab_job_details *d, const nmzp_val *result) {
    const nmzp_val *losses = nmzp_get(result, "val_losses"), *accuracies = nmzp_get(result, "val_accuracies");
    size_t i;
    for (i = 0; i < d->validation_count && losses && losses->type == NMZP_ARRAY && i < losses->n; i++) {
        double loss = NAN, accuracy = NAN;
        char name[64 + LAB_NAME_SIZE];
        if (!nmzp_num(losses->items[i], &loss)) continue;
        if (accuracies && accuracies->type == NMZP_ARRAY && i < accuracies->n) nmzp_num(accuracies->items[i], &accuracy);
        snprintf(name, sizeof name, "Validation on %s", d->validations[i]);
        if (isnan(accuracy)) FACT(name, "loss %.6g", loss);
        else FACT(name, "loss %.6g, accuracy %.1f%%", loss, accuracy * 100);
    }
}

/* how a training ended, and with what */
static void add_training(lab_job_details *d, const nmzp_val *result) {
    long long epochs = lab_get_int(result, "epochs", 0), best = lab_get_int(result, "best_epoch", 0);
    long long batch = lab_get_int(result, "batch_size", 0), accumulate = lab_get_int(result, "accumulate", 1);
    double target = lab_get_number(result, "target_loss");
    int converged = 0, early = 0;
    char kept[80] = "", how[80];
    nmzp_get_bool(result, "converged", &converged);
    nmzp_get_bool(result, "early_stopped", &early);
    if (best > 0) snprintf(kept, sizeof kept, "; the model has the weights of epoch %lld, its best", best);
    if (!strcmp(d->job.state, "cancelled")) snprintf(how, sizeof how, "cancelled after");
    else if (converged) snprintf(how, sizeof how, "converged after");
    else if (early) snprintf(how, sizeof how, "no better any more: stopped after");
    else snprintf(how, sizeof how, "trained");
    FACT("Result", "%s %lld epoch%s%s", how, epochs, plural(epochs), kept);
    add_number(d, result, "loss", "Loss", 1, "%.6g");
    if (target > 0) FACT("Target loss", "%g%s", target, converged ? "" : " (not reached)");
    add_number(d, result, "val_loss", "Validation loss", 1, "%.6g");
    add_per_file(d, result);
    add_number(d, result, "accuracy", "Accuracy", 100, "%.1f%%");
    add_number(d, result, "val_accuracy", "Validation accuracy", 100, "%.1f%%");
    add_number(d, result, "psnr", "PSNR", 1, "%.2f dB");
    add_number(d, result, "val_psnr", "Validation PSNR", 1, "%.2f dB");
    if (batch > 0 && accumulate > 1)
        FACT("Batch", "%lld × %lld = %lld for an update", batch, accumulate, batch * accumulate);
}

static void add_prediction(lab_job_details *d, const nmzp_val *result) {
    long long rows = lab_get_int(result, "rows", 0);
    FACT("Result", "%lld row%s predicted", rows, plural(rows));
    add_number(d, result, "loss", "Loss", 1, "%.6g");
    add_number(d, result, "accuracy", "Accuracy", 100, "%.1f%%");
}

static void add_model(lab_job_details *d, const nmzp_val *item) {
    const nmzp_val *checkpoint = nmzp_get(item, "checkpoint");
    char text[300];
    lab_get_text(item, "output_model", text, sizeof text);
    if (text[0]) FACT("Trained model", "%s", text);
    lab_get_text(item, "version_saved", text, sizeof text);
    if (text[0]) FACT("Saved version", "%s", text);
    lab_get_text(item, "from_model", text, sizeof text);
    if (text[0]) FACT("Copied from", "%s", text);
    if (d->job.is_gone)
        FACT("Its model", "%s is deleted or replaced: it is not the model of that name now", d->job.model);
    lab_get_text(checkpoint, "model", text, sizeof text);
    if (text[0]) FACT("Checkpoint", "%s (epoch %lld)", text, lab_get_int(checkpoint, "epoch", 0));
}

static void add_plan(lab_job_details *d, const nmzp_val *item) {
    const nmzp_val *resumed = nmzp_get(item, "resumed");
    long long batch = lab_get_int(resumed, "batch", 0), times = lab_get_int(resumed, "times", 1);
    char after[60], how_often[60] = "";
    lab_text tags = {0};
    if (d->job.stage) FACT("Stage", "%lld of %lld of its plan", d->job.stage, d->job.stages);
    if (d->job.batch[0]) FACT("Batch of jobs", "%s", d->job.batch);
    join(nmzp_get(item, "tags"), &tags);
    if (tags.is_broken) d->is_broken = 1;
    if (tags.n) FACT("Tags", "%s", lab_text_of(&tags));
    lab_text_free(&tags);
    if (lab_get_int(resumed, "epoch", -1) < 0) return;
    if (batch > 0) snprintf(after, sizeof after, "after batch %lld", batch);
    else snprintf(after, sizeof after, "from its start");
    if (times > 1) snprintf(how_often, sizeof how_often, " (%lld times by now)", times);
    FACT("Resumed", "after a restart of the server, from its checkpoint: epoch %lld %s%s",
         lab_get_int(resumed, "epoch", 0), after, how_often);
}

/* (round 5e) the server's notes, as it wrote them: a training from a version that kept its weights only starts the
 * optimizer's state from zero; and the parts of a plan's dataset that its stage cuts (split-on-demand), as `jobs show`
 * of the neuromz program says them */
static void add_notes(lab_job_details *d, const nmzp_val *item) {
    const nmzp_val *notes = nmzp_get(item, "notes"), *parts = nmzp_get(item, "parts");
    int waits = !lab_job_has_ended(d->job.state);
    size_t i;
    for (i = 0; notes && notes->type == NMZP_ARRAY && i < notes->n; i++)
        if (nmzp_str(notes->items[i])) FACT("Note", "%s", nmzp_str(notes->items[i]));
    for (i = 0; parts && parts->type == NMZP_ARRAY && i < parts->n; i++) {
        const nmzp_val *p = parts->items[i];
        int on_disk = 0;
        char bytes[32];
        nmzp_get_bool(p, "on_disk", &on_disk);
        lab_format_bytes(lab_get_int(p, "bytes", 0), bytes, sizeof bytes);
        FACT("Part", "%s of %s: %s, %s", lab_or_none(nmzp_get_str(p, "name")), lab_or_none(nmzp_get_str(p, "dataset")),
             bytes, on_disk ? "cut (on the server's disk while its stage reads it)"
                    : waits ? "not on disk (cut when its stage starts)" : "not on disk (deleted when its stage ended)");
    }
}

static void add_facts(lab_job_details *d, const nmzp_val *item) {
    const nmzp_val *result = nmzp_get(item, "result");
    if (!nmzp_is_nil(result) && !strcmp(d->job.type, "train")) add_training(d, result);
    if (!nmzp_is_nil(result) && !strcmp(d->job.type, "predict")) add_prediction(d, result);
    add_model(d, item);
    add_notes(d, item);
    add_plan(d, item);
    FACT("Attempt", "%lld", lab_get_int(item, "attempt", 1));
}

/* ---------------------------------------------------- a ranking of inputs */

/* What the change of the loss says. With several repeats there is an interval: it is above 0 (then nothing needs to be
 * said), reaches 0, or is below it. With one there is only the change. */
static const struct {
    const char *text, *meaning;
} verdicts[] = {
    {"", NULL},
    {"no measurable effect", "the interval reaches 0"},
    {"below zero", "shuffling it lowered the loss: the whole interval is under 0"},
    {"no effect", "shuffling it once did not change the loss"},
    {"lowered the loss", "when it was shuffled once: only two repeats or more give an interval"},
    {"not a number", "the loss was none"},
};

static size_t judge(double delta, double ci, double base) {
    if (isnan(delta)) return 5;
    if (!isnan(ci)) return delta - ci > 0 ? 0 : delta + ci < 0 ? 2 : 1;
    if (fabs(delta) <= 1e-12 * (1 + fabs(base))) return 3;
    return delta > 0 ? 0 : 4;
}

static int by_delta(const void *pa, const void *pb) {
    const lab_rank *a = pa, *b = pb;
    double x = isnan(a->delta) ? -HUGE_VAL : a->delta, y = isnan(b->delta) ? -HUGE_VAL : b->delta;
    return (x < y) - (x > y);
}

/* the groups that are measured, and what is known besides */
static int read_ranking(lab_job_details *d, const nmzp_val *from) {
    const nmzp_val *groups = nmzp_get(from, "groups"), *base = nmzp_get(from, "target_base");
    int is_met[sizeof verdicts / sizeof verdicts[0]] = {0}, has_targets = base && base->n > 1;
    size_t count = groups && groups->type == NMZP_ARRAY ? groups->n : 0, i;
    double loss = lab_get_number(from, "base_loss"), scales = lab_get_number(from, "scale_ratio");
    long long repeats = lab_get_int(from, "repeats", 0), total = lab_get_int(from, "groups_total", (long long)count);
    lab_text text = {0};
    d->ranks = calloc(count + 1, sizeof *d->ranks);
    if (!d->ranks) return -1;
    d->rank_count = count;
    for (i = 0; i < count; i++) {
        lab_rank *x = &d->ranks[i];
        size_t verdict;
        if (!lab_copy_text(&x->name, lab_or_none(nmzp_get_str(groups->items[i], "name")))) {
            lab_text_free(&text);
            return -1;
        }
        x->inputs = lab_get_int(groups->items[i], "inputs", 0);
        x->delta = lab_get_number(groups->items[i], "delta");
        x->ci95 = lab_get_number(groups->items[i], "ci95");
        x->weight = lab_get_number(groups->items[i], "weight_rms");
        verdict = judge(x->delta, x->ci95, isnan(loss) ? 0 : loss);
        x->verdict = verdicts[verdict].text;
        is_met[verdict] = 1;
        if (has_targets) join(nmzp_get(groups->items[i], "targets"), &text);
        if (text.is_broken || !lab_copy_text(&x->targets, lab_text_of(&text))) {
            lab_text_free(&text);
            return -1;
        }
        text.n = 0;
    }
    lab_text_free(&text);
    qsort(d->ranks, count, sizeof *d->ranks, by_delta);
    if (nmzp_is_nil(from)) return 0;
    NOTE("Groups", total > (long long)count ? "%lld of %lld measured" : "%lld", (long long)count, total);
    if (lab_get_int(from, "samples", 0)) NOTE("Samples", "%lld", lab_get_int(from, "samples", 0));
    if (repeats) NOTE("Shuffled", "%lld time%s each", repeats, plural(repeats));
    if (!isnan(loss)) NOTE("Loss, nothing shuffled", "%.6g", loss);
    join(base, &text);
    if (has_targets) NOTE("The same by target", "%s", lab_text_of(&text));
    if (text.is_broken) d->is_broken = 1;
    lab_text_free(&text);
    join(nmzp_get(from, "seeds"), &text);
    if (text.n) NOTE("Seeds", "%s", lab_text_of(&text));
    if (text.is_broken) d->is_broken = 1;
    lab_text_free(&text);
    if (scales > 10)
        NOTE("Scales", "those of the inputs differ %.0f times: go by the change of the loss, not by the weights",
             scales);
    for (i = 1; i < sizeof verdicts / sizeof verdicts[0]; i++)
        if (is_met[i]) NOTE(verdicts[i].text, "%s", verdicts[i].meaning);
    return 0;
}

/* ------------------------------------------------- what a job has written */

/* every sample that it kept, each after its epoch */
static int read_samples(lab_job_details *d, const nmzp_val *sample) {
    const nmzp_val *texts = nmzp_get(sample, "texts");
    const char *prime = nmzp_get_str(sample, "prime"), *text;
    size_t i, room = 1, used = 0;
    if (!texts || texts->type != NMZP_ARRAY || !texts->n) return 0;
    if (!prime) prime = "";
    for (i = 0; i < texts->n; i++) {
        text = nmzp_get_str(texts->items[i], "text");
        room += strlen(prime) + (text ? strlen(text) : 0) + 60;
    }
    d->samples = malloc(room);
    if (!d->samples) return -1;
    for (i = 0; i < texts->n; i++) {
        text = nmzp_get_str(texts->items[i], "text");
        used += (size_t)snprintf(d->samples + used, room - used, "%sAfter epoch %lld:\n%s%s", i ? "\n\n" : "",
                                 lab_get_int(texts->items[i], "epoch", 0), prime, text ? text : "");
    }
    return 0;
}

typedef struct output_start {
    char *text;
    size_t length, most; /* so many bytes of the rows are shown (client.conf's job_output_bytes): all can be saved */
    nmzp_val *head; /* the answer's: how many bytes there are (it is gone after a download that was stopped) */
    long long size;
} output_start;

/* not 0: that is enough */
static int keep_start(void *user, const void *p, size_t n) {
    output_start *o = user;
    size_t left = o->most - o->length;
    o->size = lab_get_int(o->head, "size", 0);
    memcpy(o->text + o->length, p, n < left ? n : left);
    o->length += n < left ? n : left;
    return n > left;
}

/* the first rows of a prediction, whole ones */
static int read_output(lab_server *v, lab_job_details *d, nmzp_error *e) {
    lab_request r;
    output_start o = {NULL, 0, 0, NULL, 0};
    int failed;
    o.most = (size_t)lab_config_lab_number("job_output_bytes", LAB_JOB_OUTPUT_BYTES);
    if ((o.text = malloc(o.most + 1)) == NULL) return lab_no_memory(e);
    lab_request_begin(&r, "jobs.output", "");
    nmzp_mw_kstr(&r.w, "id", d->job.id);
    failed = lab_request_download(v, &r, &o.head, keep_start, &o, e);
    d->output_size = o.size;
    nmzp_val_free(o.head);
    if (failed && o.length < o.most) {
        free(o.text);
        return -1;
    }
    if (failed) {
        nmzp_error_clear(e);
        while (o.length && o.text[o.length - 1] != '\n') o.length--;
    }
    o.text[o.length] = '\0';
    d->output = o.text;
    return 0;
}

/* The rows never change: they are read once. */
static int find_output(lab_server *v, lab_job_details *d, const lab_job_details *before, nmzp_error *e) {
    if (strcmp(d->job.type, "predict") || strcmp(d->job.state, "succeeded")) return 0;
    if (!before || !before->output || before->job.finished != d->job.finished) return read_output(v, d, e);
    d->output_size = before->output_size;
    return lab_copy_text(&d->output, before->output) ? 0 : lab_no_memory(e);
}

/* ------------------------------------------------------------ its epochs */

#define LEAST_PAUSE_MS 1000 /* between two askings for them, */
#define PAUSE_TIMES 20      /* which also is so many times what the last one took: there may be many */

/* the k-th number of an array, or NAN */
static double number_at(const nmzp_val *list, size_t k) {
    double number = NAN;
    if (list && list->type == NMZP_ARRAY && k < list->n && !nmzp_num(list->items[k], &number)) number = NAN;
    return number;
}

static int read_epochs(lab_job_details *d, const nmzp_val *all) {
    size_t i, f, n = all && all->type == NMZP_ARRAY ? all->n : 0;
    d->epochs = calloc(n ? n : 1, sizeof *d->epochs);
    if (!d->epochs) return -1;
    d->epoch_count = n;
    free(d->per_file);
    d->per_file = NULL;
    if (d->validation_count && (d->per_file = malloc(2 * (n ? n : 1) * d->validation_count * sizeof *d->per_file)) == NULL)
        return -1;
    for (i = 0; d->per_file && i < n; i++)
        for (f = 0; f < d->validation_count; f++) {
            d->per_file[2 * (i * d->validation_count + f)] = number_at(nmzp_get(all->items[i], "val_losses"), f);
            d->per_file[2 * (i * d->validation_count + f) + 1] =
                number_at(nmzp_get(all->items[i], "val_accuracies"), f);
        }
    for (i = 0; i < n; i++) {
        const nmzp_val *item = all->items[i];
        lab_epoch *x = &d->epochs[i];
        x->epoch = lab_get_int(item, "epoch", 0);
        x->loss = lab_get_number(item, "loss");
        x->accuracy = lab_get_number(item, "accuracy");
        x->val = lab_get_number(item, "val_loss");
        x->val_accuracy = lab_get_number(item, "val_accuracy");
        x->psnr = lab_get_number(item, "psnr");
        x->val_psnr = lab_get_number(item, "val_psnr");
        x->rate = lab_get_number(item, "learning_rate");
        x->elapsed_s = lab_get_number(item, "elapsed_s");
        nmzp_get_bool(item, "improved", &x->is_better);
    }
    return 0;
}

/* They are read when there are more, but not too often while the job works; else they are those of before. `item` has
 * them when nothing was known before. */
static int find_epochs(lab_server *v, lab_job_details *d, const nmzp_val *item, const lab_job_details *before,
                       nmzp_error *e) {
    unsigned long long start = lab_clock();
    nmzp_val *a;
    int failed;
    d->ended = lab_get_int(nmzp_get(item, "progress"), "epoch", 0);
    if (!before) return read_epochs(d, nmzp_get(item, "history")) ? lab_no_memory(e) : 0;
    d->epochs_next = before->epochs_next;
    if (!strcmp(d->job.type, "train") && (d->ended != before->ended || strcmp(d->job.state, before->job.state)) &&
        (lab_job_has_ended(d->job.state) || start >= before->epochs_next)) {
        if (lab_server_ask_job(v, d->job.id, 1, &a, e)) return -1;
        failed = read_epochs(d, nmzp_get(a, "history"));
        nmzp_val_free(a);
        d->epochs_next = lab_clock() + LEAST_PAUSE_MS + PAUSE_TIMES * (lab_clock() - start);
        return failed ? lab_no_memory(e) : 0;
    }
    d->ended = before->ended; /* (the new ones are still to be read) */
    d->epoch_count = before->epoch_count;
    d->epochs = lab_copy_of(before->epochs, before->epoch_count * sizeof *before->epochs);
    if (before->per_file && before->validation_count == d->validation_count)
        d->per_file = lab_copy_of(before->per_file, 2 * before->epoch_count * d->validation_count * sizeof *d->per_file);
    else if (d->validation_count && (d->per_file = malloc(2 * (d->epoch_count + 1) * d->validation_count *
                                                          sizeof *d->per_file)) != NULL) {
        size_t k;
        for (k = 0; k < 2 * d->epoch_count * d->validation_count; k++) d->per_file[k] = NAN;
    }
    return d->epochs && !d->validation_count == !d->per_file ? 0 : lab_no_memory(e);
}

/* ------------------------------------------------------------------ all of it */

/* (round 6a) the datasets it validates on, when they are several; -1: no memory */
static int read_validations(lab_job_details *d, const nmzp_val *all) {
    size_t i, n = all && all->type == NMZP_ARRAY && all->n > 1 ? all->n : 0;
    if (!n) return 0;
    if ((d->validations = calloc(n, sizeof *d->validations)) == NULL) return -1;
    d->validation_count = n;
    for (i = 0; i < n; i++)
        if (!lab_copy_text(&d->validations[i], nmzp_str(all->items[i]) ? nmzp_str(all->items[i]) : "")) return -1;
    return 0;
}

static int read_item(lab_job_details *d, const nmzp_val *item, const lab_job_details *before) {
    nmzp_error failure = {0};
    int is_ranking;
    const char *said = nmzp_get_str(nmzp_get(item, "error"), "message");
    lab_read_job(item, &d->job);
    lab_get_text(item, "project", d->project, sizeof d->project);
    if (read_validations(d, nmzp_get(item, "validations"))) return -1;
    if (d->job.is_paused && lab_say(&d->waits_for, "until it is resumed")) return -1;
    if (!d->job.is_paused && lab_take_text(item, "waiting", &d->waits_for)) return -1;
    if (said && *said) { /* (whole, as the server wrote it) */
        nmzp_error_say(&failure, "%s", said);
        if (lab_error_copy(&failure, &d->failure)) d->is_broken = 1;
    }
    nmzp_error_clear(&failure);
    if (before) lab_live_set(&d->live, &before->live);
    if (lab_job_works(d->job.state)) {
        lab_read_live(item, NULL, &d->live);
    } else {
        lab_live_let_go(&d->live);
        memset(&d->live, 0, sizeof d->live);
    }
    add_facts(d, item);
    if (d->is_broken) return -1;
    is_ranking = !strcmp(d->job.type, "importance");
    return read_ranking(d, !is_ranking ? NULL
                           : nmzp_is_nil(nmzp_get(item, "result")) ? nmzp_get(item, "partial")
                                                                   : nmzp_get(item, "result")) ||
           d->is_broken || read_samples(d, nmzp_get(item, "sample"));
}

/* with_role: the user's role in the job's project is asked for, too, and not only what it was */
static int read_details(lab_server *v, const char *id, const lab_job_details *before, int with_role,
                        lab_job_details **out, nmzp_error *e) {
    lab_job_details *d = calloc(1, sizeof *d);
    nmzp_val *item = NULL;
    int failed;
    *out = NULL;
    if (!d) return lab_no_memory(e);
    if (before && strcmp(before->job.id, id)) before = NULL;
    failed = lab_server_ask_job(v, id, !before, &item, e);
    if (!failed && read_item(d, item, before)) failed = lab_no_memory(e);
    if (!failed) failed = find_epochs(v, d, item, before, e);
    nmzp_val_free(item);
    if (!failed && before) snprintf(d->role, sizeof d->role, "%s", before->role);
    if (!failed && with_role) failed = lab_server_role(v, d->project, d->role, sizeof d->role, e);
    if (!failed) failed = find_output(v, d, before, e);
    if (failed) failed = lab_note_refusal(v, e, &d->error);
    snprintf(d->job.id, sizeof d->job.id, "%s", id);
    if (failed) lab_job_details_free(d);
    else *out = d;
    return failed ? -1 : 0;
}

int lab_server_job(lab_server *v, const char *id, const lab_job_details *before, lab_job_details **out, nmzp_error *e) {
    return read_details(v, id, before, 1, out, e);
}

int lab_server_follow_job(lab_server *v, lab_job_details **job, nmzp_error *e) {
    lab_job_details *now;
    if (lab_job_has_ended((*job)->job.state)) return 0;
    if (read_details(v, (*job)->job.id, *job, 0, &now, e)) return -1;
    lab_job_details_free(*job);
    *job = now;
    return 0;
}
