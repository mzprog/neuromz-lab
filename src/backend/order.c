/* order.c — the command of a training, read as the neuromz program reads it; and whether it goes with its model, which
 * the program tells only when it reads the data. */
#include "order.h"

#include "name.h"
#include "server.h"
#include "text.h"

#include <SDL3/SDL.h>

#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


/* ------------------------------------------------------------- the errors */

#if defined(__GNUC__)
__attribute__((format(printf, 3, 4)))
#endif
static int wrong(lab_startable *out, int part, const char *format, ...) {
    va_list args;
    out->part = part;
    va_start(args, format);
    lab_vsay(&out->error, format, args); /* (whole) */
    va_end(args);
    return -1;
}

/* What a check of the sources says, kept when it failed (failed: its -1; *why: its words, whole, which go: *why is NULL
 * after it). Returns failed. */
static int told(lab_startable *out, int failed, char **why) {
    if (failed) lab_say(&out->error, "%s", *why ? *why : "Out of memory");
    free(*why);
    *why = NULL;
    return failed;
}

/* the library's words, for one who sees the option that they are about: "--epochs needs a ..." without its name */
static int wrong_option(lab_startable *out, int part, const char *option) {
    const char *said = nmz_last_error();
    size_t n = strlen(option);
    if (!strncmp(said, option, n) && said[n]) said += n + strspn(said + n, ": ");
    wrong(out, part, "%s", said);
    if (out->error) out->error[0] = (char)SDL_toupper((unsigned char)out->error[0]);
    return -1;
}

/* ------------------------------------------------------------- the reading */

typedef struct reading {
    lab_order *o;
    const lab_training *t;
    lab_startable *out;
    int i; /* the argument that is read */
    const char *window_option; /* the first that needs a window, */
    int window_part;
    int val_rows_part, length_part, as_part, label_part;
    char *why; /* what the sources say is wrong: Lab's own words, and up to two paths of theirs; whole, and NULL again
                * once told() has it (round 5c: char[2400]) */
} reading;

static int part_of(const reading *r) { return r->t->command.parts[r->i]; }

/* the value of the option at i; NULL: there is none, and that is said */
static const char *value_of(reading *r) {
    if (r->i + 1 < (int)r->t->command.count) return r->t->command.args[++r->i];
    wrong(r->out, part_of(r), "It needs a value");
    return NULL;
}

static int read_whole(const char *text, int64_t least, int64_t most, int64_t *to) {
    char *end;
    long long n;
    errno = 0;
    n = strtoll(text, &end, 10);
    if (!*text || *end || errno == ERANGE || n < least || n > most) return -1;
    *to = n;
    return 0;
}

static int read_number(const char *text, double *to) {
    char *end;
    *to = strtod(text, &end);
    return !*text || *end || !(*to > -1e300 && *to < 1e300) ? -1 : 0;
}

/* an option whose value is any text */
static const char **text_option(reading *r, const char *a) {
    lab_order *o = r->o;
    const struct {
        const char *name, **to;
    } texts[] = {
        {"--inputs", &o->inputs},
        {"--targets", &o->targets},
        {"--scale-columns", &o->window.scale_columns},
        {"--scale-ref", &o->window.scale_ref},
        {"--series", &o->window.series},
        {"--scale-only", &o->window.scale_only},
        {"--window-rows", &o->window.rows},
        {"--val-window-rows", &o->val_rows},
        {"--normalize-from", &o->normalize_from},
        {"--sample", &o->sample},
        {"--as", &o->as},
        {"--label", &o->label},
        {"--keep-alive", &o->keep_alive},
        {"--queue-batch", &o->batch},
        {"-o", &o->output},
    };
    size_t i;
    for (i = 0; i < sizeof texts / sizeof texts[0]; i++)
        if (!strcmp(a, texts[i].name)) return texts[i].to;
    return NULL;
}

static int *flag(lab_order *o, const char *a) {
    if (!strcmp(a, "--resize")) return &o->resize;
    if (!strcmp(a, "--shuffle-files")) return &o->shuffle_files;
    if (!strcmp(a, "--stages")) return &o->stages;
    if (!strcmp(a, "--no-split")) return &o->no_split;
    return !strcmp(a, "--no-compress") ? &o->no_compress : NULL;
}

/* one of a few words */
static int read_word(reading *r, const char *v, const char *const *words, const char **to) {
    int i;
    char all[120] = "";
    for (i = 0; words[i]; i++) {
        if (!strcmp(v, words[i])) {
            *to = v;
            return 0;
        }
        SDL_strlcat(all, i ? words[i + 1] ? ", " : " or " : "", sizeof all);
        SDL_strlcat(all, words[i], sizeof all);
    }
    return wrong(r->out, part_of(r), "It is %s, not '%s'", all, v);
}

/* "minmax:-1,1" */
static int read_scale(reading *r, const char *v) {
    nmz_window_opts *w = &r->o->window;
    const char *colon = strchr(v, ':');
    char *kind = NULL, *end; /* (what was typed before the colon, whole: the library's message may name it) */
    int failed;
    if (lab_say(&kind, "%.*s", colon ? (int)(colon - v) : (int)strlen(v), v))
        return wrong(r->out, part_of(r), "Out of memory");
    failed = nmz_wscale_parse(kind, &w->scale) != NMZ_OK;
    free(kind);
    if (failed) return wrong_option(r->out, part_of(r), "--window-scale");
    if (!colon) return 0;
    w->has_range = 1;
    w->range_lo = strtod(colon + 1, &end);
    if (w->scale == NMZ_WSCALE_MINMAX && end != colon + 1 && *end == ',') {
        const char *second = end + 1;
        w->range_hi = strtod(second, &end);
        if (end != second && !*end && w->range_hi > w->range_lo) return 0;
    }
    return wrong(r->out, part_of(r), "A range is two numbers, the lower one first, for minmax: -1,1");
}

static int read_scale_targets(reading *r, const char *v) {
    static const char *const words[] = {"none", "same", "diff", NULL};
    nmz_window_opts *w = &r->o->window;
    const char *word;
    if (strchr(v, ',')) {
        w->target_modes = v;
        return 0;
    }
    if (read_word(r, v, words, &word)) return -1;
    w->scale_targets = !strcmp(word, "same") ? 1 : !strcmp(word, "diff") ? 2 : 0;
    return 0;
}

/* (any number, as the program reads it: a server says what it takes, and one before NeuroMZ 2.3 takes 0 to 100000,
 * which the command layer says before it sends it) */
static int read_checkpoint(reading *r, const char *v) {
    char *end;
    long long n;
    int is_right;
    errno = 0;
    n = strtoll(v, &end, 10);
    is_right = end != v && n >= 0 && errno != ERANGE;
    if (is_right && !*end) r->o->checkpoint_epochs = n;
    else if (is_right && (!strcmp(end, "m") || !strcmp(end, "min"))) r->o->checkpoint_minutes = n;
    else if (is_right && !strcmp(end, "h") && n <= INT64_MAX / 60) r->o->checkpoint_minutes = 60 * n;
    else return wrong(r->out, part_of(r), "A number of epochs (0: none), or a time: 30m, 2h (0m: none)");
    return 0;
}

static int read_seed(reading *r, const char *v) {
    char *end;
    r->o->seed = strtoull(v, &end, 10);
    r->o->has_seed = 1;
    /* (a server's is one that has a sign) */
    if (*v && strspn(v, "0123456789") == strlen(v) && r->o->seed <= (unsigned long long)INT64_MAX) return 0;
    return wrong(r->out, part_of(r), "It needs a whole number, 0 or more");
}

/* an option with a value of its own kind; 1: it is none of them */
static int read_own(reading *r, const char *a) {
    static const char *const groups[] = {"feature", "channel", NULL}, *const devices[] = {"auto", "cpu", "cuda", NULL};
    static const char *const drivers[] = {"native", "cudnn", NULL}, *const kernels[] = {"fast", "reference", NULL};
    lab_order *o = r->o;
    /* (rows are bounded only by their 64 bits, as the program reads them: a server that cannot read one past 2^31 - 1
     * says so when it is asked, PROTOCOL.md §4.5) */
    const struct {
        const char *name;
        int64_t *to;
        int64_t least, most;
        const char *rule;
    } wholes[] = {
        {"--window", &o->window.window, 1, INT64_MAX, "It needs a whole number of rows, 1 or more"},
        {"--stride", &o->window.stride, 1, INT64_MAX, "It needs a whole number of rows, 1 or more"},
        {"--horizon", &o->window.horizon, 0, INT64_MAX, "It needs a whole number of rows, 0 or more"},
        {"--limit", &o->limit, 1, INT64_MAX, "It needs a whole number of rows, 1 or more"},
        {"--sample-length", &o->sample_length, 1, INT64_MAX, "It needs a whole number of characters, 1 or more"},
        /* (an epoch is an int, as the program reads it: round 5c took at most 1000000) */
        {"--shuffle-files-from", &o->shuffle_files_from, 1, INT_MAX, "It needs an epoch, 1 or more"},
    };
    const struct {
        const char *name, *const *words, **to;
    } choices[] = {
        {"--normalize-groups", groups, &o->normalize_groups},
        {"--device", devices, &o->device},
        {"--gpu-driver", drivers, &o->gpu_driver},
        {"--cpu-kernels", kernels, &o->cpu_kernels},
    };
    const struct {
        const char *name;
        int (*read)(reading *r, const char *v);
    } others[] = {
        {"--window-scale", read_scale},
        {"--scale-targets", read_scale_targets},
        {"--checkpoint-every", read_checkpoint},
        {"--seed", read_seed},
    };
    const char *v;
    size_t i;
    for (i = 0; i < sizeof wholes / sizeof wholes[0]; i++) {
        if (strcmp(a, wholes[i].name)) continue;
        if ((v = value_of(r)) == NULL) return -1;
        return read_whole(v, wholes[i].least, wholes[i].most, wholes[i].to)
                   ? wrong(r->out, part_of(r), "%s, not '%s'", wholes[i].rule, v)
                   : 0;
    }
    for (i = 0; i < sizeof choices / sizeof choices[0]; i++)
        if (!strcmp(a, choices[i].name))
            return (v = value_of(r)) == NULL ? -1 : read_word(r, v, choices[i].words, choices[i].to);
    for (i = 0; i < sizeof others / sizeof others[0]; i++)
        if (!strcmp(a, others[i].name)) return (v = value_of(r)) == NULL ? -1 : others[i].read(r, v);
    if (strcmp(a, "--noise")) return 1;
    if ((v = value_of(r)) == NULL) return -1;
    /* (any sigma above 0: the library clips the noisy pixels; round 5c took 255 at most) */
    if (!read_number(v, &o->noise) && o->noise > 0) return 0;
    return wrong(r->out, part_of(r), "It needs the noise's sigma, above 0 on the pixels' scale of 0 to 255, as 25, "
                                     "not '%s'", v);
}

static void note_window(reading *r, const char *a) {
    static const char *const needing[] = {"--scale-columns", "--scale-ref", "--series", "--scale-only", "--window-rows",
                                          "--val-window-rows", "--stride", "--horizon", "--window-scale",
                                          "--scale-targets"};
    size_t i;
    if (!strcmp(a, "--window")) r->o->windowed = 1;
    if (!strcmp(a, "--val-window-rows")) r->val_rows_part = part_of(r);
    for (i = 0; i < sizeof needing / sizeof needing[0] && !r->window_option; i++) {
        if (strcmp(a, needing[i])) continue;
        r->window_option = needing[i];
        r->window_part = part_of(r);
    }
}

/* an option of training itself, for the library; 1: it is none */
static int read_training(reading *r, const char *a) {
    const lab_command *c = &r->t->command;
    int from = r->i, i, part = part_of(r);
    int found = nmz_train_option((int)c->count, c->args, &r->i, &r->o->train, &r->o->mask);
    if (!found) return 1;
    if (found < 0) return wrong_option(r->out, part, a);
    for (i = from; i <= r->i; i++) lab_command_add(&r->o->options, c->args[i], part);
    return 0;
}

static int read_option(reading *r, const char *a) {
    lab_order *o = r->o;
    const char **text = text_option(r, a);
    int *is_on = flag(o, a), done;
    note_window(r, a);
    if (!strcmp(a, "--normalize-from")) o->normalize_part = part_of(r);
    if (!strcmp(a, "--sample-length")) r->length_part = part_of(r);
    if (!strcmp(a, "--as")) r->as_part = part_of(r);
    if (!strcmp(a, "--label")) r->label_part = part_of(r);
    if (text) return (*text = value_of(r)) == NULL ? -1 : 0;
    if (is_on) {
        *is_on = 1;
        return 0;
    }
    if (!strcmp(a, "--header") || !strcmp(a, "--no-header")) {
        o->header = !strcmp(a, "--header");
        return 0;
    }
    if (!strcmp(a, "--detach")) return 0; /* (it is about the program's waiting) */
    /* (tags and validation files: as many as are given, of any length; a server before NeuroMZ 2.3 takes 4 tags of 24
     * characters and 64 files, which the command layer says before it sends them) */
    if (!strcmp(a, "--tag")) return value_of(r) ? 0 : -1;
    if (!strcmp(a, "--val-file")) {
        const char *v = value_of(r);
        if (!v) return -1;
        /* (a pattern or a folder is none here) */
        return told(r->out, lab_sources_name(&o->validation, v, part_of(r), &r->why), &r->why);
    }
    done = read_training(r, a);
    if (done > 0) done = read_own(r, a);
    return done > 0 ? wrong(r->out, part_of(r), "`train` has no option %s", a) : done;
}

/* --------------------------------------------------- what goes together */

/* Several labels go with several stages. Each is a name, of any length (a server before NeuroMZ 2.3 takes 24
 * characters, which the command layer says before it sends it). */
static int check_labels(reading *r) {
    const char *p = r->o->label;
    char *one, *why = NULL; /* (whole) */
    if (!p) return 0;
    if (strchr(p, ',') && !r->o->stages)
        return wrong(r->out, r->label_part, "Several labels, one for each stage, need a stage for each file");
    for (;;) {
        size_t n = strcspn(p, ",");
        int failed;
        if ((one = lab_copy_of(p, n + 1)) == NULL) return wrong(r->out, r->label_part, "Out of memory");
        one[n] = '\0';
        failed = lab_name_problem(one, &why);
        free(one);
        if (failed) {
            wrong(r->out, r->label_part, "%s", why ? why : "Out of memory");
            free(why);
            return -1;
        }
        if (!p[n]) return 0;
        p += n + 1;
    }
}

static int check_server(reading *r) {
    const lab_order *o = r->o;
    char *why = NULL; /* (whole) */
    if (!o->as && strchr(lab_or_none(r->t->model), '@'))
        return wrong(r->out, LAB_PART_MODEL,
                     "A saved version stays as it is: name the copy of it that is trained instead");
    if (o->as && lab_name_problem(o->as, &why)) {
        wrong(r->out, r->as_part, "%s", why ? why : "Out of memory");
        free(why);
        return -1;
    }
    if (o->as && !strcmp(o->as, lab_or_none(r->t->model)))
        return wrong(r->out, r->as_part, "The copy needs another name than the model that it is of");
    return check_labels(r);
}

static int check_together(reading *r) {
    const lab_order *o = r->o;
    if (r->window_option && !o->windowed)
        return wrong(r->out, r->window_part, "It is about windows of rows, which need a size");
    if (o->val_rows && !o->validation.count)
        return wrong(r->out, r->val_rows_part, "It is about the validation file, and there is none");
    if (o->sample_length && !o->sample)
        return wrong(r->out, r->length_part, "It goes with a text to continue, and there is none");
    return r->t->is_local || r->t->use ? 0 : check_server(r);
}

/* ------------------------------------------------ the data and the model */

static int option_part(const reading *r, const char *option) {
    size_t at = lab_command_find(&r->t->command, option);
    return at < r->t->command.count ? r->t->command.parts[at] : LAB_PART_DATA;
}

/* An option that this kind of model does not take. */
static int refuse_options(reading *r, const char *const *options, const char *why) {
    for (; *options; options++)
        if (lab_command_find(&r->t->command, *options) < r->t->command.count)
            return wrong(r->out, option_part(r, *options), "%s", why);
    return 0;
}

static int check_kind(reading *r) {
    static const char *const columns[] = {"--inputs", "--targets", "--window", NULL};
    static const char *const noise[] = {"--noise", NULL};
    static const char *const targets[] = {"--targets", NULL}, *const resize[] = {"--resize", NULL};
    static const char *const window[] = {"--window", NULL}, *const normalize[] = {"--normalize-from", NULL};
    static const char *const sample[] = {"--sample", NULL}, *const groups[] = {"--normalize-groups", NULL};
    const lab_traits *t = &r->t->traits;
    const lab_order *o = r->o;
    if (!t->writes_text && refuse_options(r, sample, "Only a model that writes text can continue one")) return -1;
    if (!t->has_normalization &&
        (refuse_options(r, normalize, "This model does not normalize its inputs") ||
         (r->t->is_local && refuse_options(r, groups, "This model does not normalize its inputs"))))
        return -1;
    if (t->is_diffusion)
        return refuse_options(r, noise, "This model draws its own noise: a seed picks it") ||
                       refuse_options(r, columns, "This model reads the text and image columns of a CSV")
                   ? -1
                   : 0;
    if (t->draws_images) {
        if (refuse_options(r, targets, "This model's targets are its images")) return -1;
        if (o->noise > 0 && !t->can_denoise)
            return wrong(r->out, option_part(r, "--noise"), "It needs a model whose image has the shape of its input");
        return o->noise > 0 || r->t->use == LAB_USE_PREDICT
                   ? 0
                   : wrong(r->out, LAB_PART_NOISE, "This model %s on noisy copies of its images: give the noise's "
                                                   "sigma, as 25", r->t->use ? "is tested" : "trains");
    }
    if (refuse_options(r, noise, "It is for a model that makes an image")) return -1;
    if (!t->reads_images && refuse_options(r, resize, "It is for a model that reads images")) return -1;
    if (t->is_sequence)
        return refuse_options(r, window, "Windows are for series of numbers, not for the rows of a text model");
    if (o->windowed && !o->inputs && !o->targets)
        return wrong(r->out, option_part(r, "--window"),
                     "Windows need the columns: the inputs of each row, and the targets");
    return 0;
}

/* A file goes with the model, as far as its name says. */
static int check_file(reading *r, const char *path, int part) {
    const lab_traits *t = &r->t->traits;
    const lab_order *o = r->o;
    int is_csv = lab_source_is_csv(path);
    if (lab_source_kind_of(path) != LAB_SOURCE_FILE) {
        if (t->is_sequence || t->is_diffusion || t->draws_images)
            return wrong(r->out, part, "This model does not read a set of images with labels: %s", path);
        return !o->inputs && !o->targets && !o->windowed
                   ? 0
                   : wrong(r->out, part, "Columns and windows are for CSV and .nmzd files, not for %s", path);
    }
    if ((t->is_diffusion || t->draws_images || t->reads_images) && !is_csv)
        return wrong(r->out, part, "This model reads a CSV that names its images: %s is not a .csv", path);
    if (t->is_sequence && !is_csv && (o->inputs || o->targets))
        return wrong(r->out, part, "Only a CSV has columns: %s is a text", path);
    return 0;
}

static int is_known_dataset(const lab_training *t, const char *name) {
    return !t->knows_datasets || lab_command_find(&t->datasets, name) < t->datasets.count;
}

/* It is there: a file, or what a name stands for. */
static int check_source(reading *r, const char *spec, int part, int validates) {
    char *images, *why = NULL;
    lab_startable *out = r->out;
    lab_source_kind kind = lab_source_kind_of(spec);
    SDL_PathInfo info;
    if (r->t->use) validates = 1;            /* ("mnist" is its test set) */
    else if (!r->t->is_local) validates = 0; /* (there it is the training set wherever it is named) */
    if (kind == LAB_SOURCE_CIFAR && r->t->is_local) {
        if (!lab_source_cifar(spec, validates, &r->why)) {
            told(out, -1, &r->why);
            out->part = part;
            return -1;
        }
        out->files++;
        return check_file(r, spec, part);
    }
    if (kind == LAB_SOURCE_IDX) {
        if (lab_source_idx(spec, validates, &images, &r->why)) {
            told(out, -1, &r->why);
            out->part = part;
            return -1;
        }
        if (SDL_GetPathInfo(images, &info)) out->bytes += (long long)info.size;
        free(images);
        out->files++;
        return check_file(r, spec, part);
    }
    if (lab_source_is_file(spec)) {
        if (SDL_GetPathInfo(spec, &info)) out->bytes += (long long)info.size;
        out->files++;
        return check_file(r, spec, part);
    }
    out->datasets++;
    if (r->t->is_local || lab_name_problem(spec, &why)) {
        free(why); /* (Lab's words about a name: the file's are said) */
        return wrong(out, part, "There is no file %s", spec);
    }
    if (is_known_dataset(r->t, spec)) return 0;
    return wrong(out, part, "There is no such file here, and no dataset of that name on the server: %s", spec);
}

static int check_sources(reading *r) {
    lab_order *o = r->o;
    size_t i;
    static const char *const needed[] = {"Choose the data that the model trains on",
                                         "Choose the data that the model is tested on",
                                         "Choose the data that the model predicts for"};
    if (!o->data.count && r->t->use == LAB_USE_OTHER) return 0;
    if (!o->data.count) return wrong(r->out, LAB_PART_DATA, "%s", needed[r->t->use]);
    for (i = 0; i < o->data.count; i++)
        if (check_source(r, o->data.all[i], o->data.parts[i], 0)) return -1;
    for (i = 0; i < o->validation.count; i++)
        if (check_source(r, o->validation.all[i], o->validation.parts[i], 1)) return -1;
    if (o->normalize_from && check_source(r, o->normalize_from, o->normalize_part, 1)) return -1;
    r->out->validations = (int)o->validation.count;
    return 0;
}

/* ------------------------------------------------------------- all of it */

void lab_order_free(lab_order *o) {
    lab_sources_free(&o->data);
    lab_sources_free(&o->validation);
    lab_command_free(&o->options);
    nmz_train_opts_free(&o->train); /* (the steps of --lr-steps, which the library read into it) */
}

int lab_order_read(lab_order *o, const lab_training *t, const nmz_train_opts *train, lab_startable *out) {
    reading r = {0};
    const lab_command *c = &t->command;
    memset(o, 0, sizeof *o);
    memset(out, 0, sizeof *out);
    out->part = LAB_PART_NONE;
    if (train && nmz_train_opts_copy(&o->train, train) != NMZ_OK) /* (its own steps) */
        return wrong(out, LAB_PART_NONE, "Out of memory");
    o->window = nmz_window_defaults();
    o->header = -1;
    o->checkpoint_epochs = o->checkpoint_minutes = -1;
    r.o = o;
    r.t = t;
    r.out = out;
    if (!lab_or_none(t->model)[0]) return wrong(out, LAB_PART_MODEL, "Choose the model to %s", t->use ? "run" : "train");
    for (; r.i < (int)c->count; r.i++) {
        const char *a = c->args[r.i];
        int part = c->parts[r.i];
        int failed;
        if (part >= LAB_PART_VALIDATION) failed = read_option(&r, a);
        else if (t->use) failed = told(out, lab_sources_name(&o->data, a, part, &r.why), &r.why);
        else failed = told(out, lab_sources_add(&o->data, a, part, &r.why), &r.why);
        if (failed && out->part == LAB_PART_NONE) out->part = part;
        if (failed) return -1;
    }
    if (o->options.is_broken) return wrong(out, LAB_PART_NONE, "Out of memory");
    if (!t->knows_model) return wrong(out, LAB_PART_MODEL, "This model is not known yet");
    if (check_together(&r) || (t->use != LAB_USE_OTHER && check_kind(&r)) || check_sources(&r)) return -1;
    out->is_valid = 1;
    return 0;
}

void lab_training_check(const lab_training *t, lab_startable *out) {
    lab_order *o = malloc(sizeof *o);
    if (o) {
        lab_order_read(o, t, NULL, out);
        lab_order_free(o);
    } else {
        memset(out, 0, sizeof *out);
        wrong(out, LAB_PART_NONE, "Out of memory");
    }
    free(o);
}

void lab_startable_free(lab_startable *s) {
    free(s->error);
    s->error = NULL;
}

int lab_startable_copy(lab_startable *out, const lab_startable *in) {
    char *error = NULL;
    if (!lab_copy_text(&error, in->error)) return -1;
    free(out->error);
    *out = *in;
    out->error = error;
    return 0;
}

void lab_training_free(lab_training *t) {
    lab_command_free(&t->command);
    lab_command_free(&t->datasets);
    lab_let_go(t->folder);
    lab_let_go(t->model);
    t->folder = t->model = NULL;
}

lab_training *lab_training_copy(const lab_training *t) {
    lab_training *c = malloc(sizeof *c);
    if (!c) return NULL;
    *c = *t;
    c->folder = lab_hold(t->folder);
    c->model = lab_hold(t->model);
    memset(&c->command, 0, sizeof c->command);
    memset(&c->datasets, 0, sizeof c->datasets);
    lab_command_copy(&c->command, &t->command, NULL, NULL);
    lab_command_copy(&c->datasets, &t->datasets, NULL, NULL);
    if (!c->command.is_broken && !c->datasets.is_broken) return c;
    lab_training_free(c);
    free(c);
    return NULL;
}
