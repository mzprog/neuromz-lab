/* asking.c — the command of a run, read as the neuromz program reads its `generate`, `chat`, `predict` and `test`, and
 * those that look inside a model: `trace`, `step`, `gradcheck`, `compare` and the views of `show`. What they have in
 * common with `train`, the data and the device, order.c reads. */
#include "asking.h"

#include "platform.h"
#include "text.h"

#include <SDL3/SDL.h>

#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COUNT(a) (sizeof(a) / sizeof(a)[0])
#define SMALL_FILE (4 << 20) /* the rows of a larger one are read only when the model runs */
#define SEPARATORS " \t\r\n,;"

/* --------------------------------------------------------------- the ways */

const char *lab_way_command(lab_way way) {
    static const char *const names[LAB_WAY_COUNT] = {
        [LAB_WAY_WRITE] = "generate",  [LAB_WAY_CHAT] = "chat",    [LAB_WAY_DRAW] = "generate",
        [LAB_WAY_IMAGE] = "generate",  [LAB_WAY_NUMBERS] = "predict", [LAB_WAY_ROWS] = "predict",
        [LAB_WAY_SAMPLE] = "predict",  [LAB_WAY_FILE] = "predict", [LAB_WAY_TEST] = "test",
        [LAB_WAY_IMPORTANCE] = "show importance", [LAB_WAY_TRACE] = "trace",   [LAB_WAY_STEP] = "step",
        [LAB_WAY_GRADCHECK] = "gradcheck",        [LAB_WAY_COMPARE] = "compare", [LAB_WAY_ROW] = "show",
        [LAB_WAY_WEIGHTS] = "show weights",       [LAB_WAY_FILTERS] = "show filters", [LAB_WAY_VOCAB] = "show vocab",
        [LAB_WAY_PARAMS] = "show params",         [LAB_WAY_GATES] = "show gates",
        [LAB_WAY_ATTENTION] = "show attention",
    };
    return names[way];
}

const char *lab_way_mode(lab_way way) { return way == LAB_WAY_ROW ? "show sample" : lab_way_command(way); }

int lab_way_looks(lab_way way) { return way >= LAB_WAY_IMPORTANCE; }

int lab_way_takes_sample(lab_way way) {
    return way == LAB_WAY_TRACE || way == LAB_WAY_STEP || way == LAB_WAY_GRADCHECK;
}

int lab_way_fits(lab_way way, const lab_traits *t) {
    int reads_numbers = !t->is_sequence && !t->is_diffusion;
    switch (way) {
    case LAB_WAY_WRITE: return t->writes_text && !t->draws_images;
    case LAB_WAY_CHAT: return t->can_chat && !t->draws_images;
    case LAB_WAY_DRAW: return t->is_diffusion;
    case LAB_WAY_IMAGE: return t->draws_images && !t->is_diffusion;
    case LAB_WAY_NUMBERS:
    case LAB_WAY_ROWS:
    case LAB_WAY_FILE: return reads_numbers;
    case LAB_WAY_SAMPLE:
    case LAB_WAY_ROW:
    case LAB_WAY_IMPORTANCE: return reads_numbers && !t->draws_images;
    case LAB_WAY_TRACE:
    case LAB_WAY_STEP:
    case LAB_WAY_GRADCHECK: return reads_numbers ? t->inputs > 0 : t->has_units && !t->is_diffusion;
    case LAB_WAY_COMPARE: return t->has_units && !t->is_diffusion && (t->has_attention || t->is_recurrent);
    case LAB_WAY_FILTERS: return t->has_filters;
    case LAB_WAY_VOCAB: return t->has_units;
    case LAB_WAY_GATES: return t->has_units && t->has_gates;
    case LAB_WAY_ATTENTION: return t->has_units && t->has_attention && !t->is_diffusion;
    default: return 1;
    }
}

int lab_way_can_stop(lab_way way, int is_local, int writes_file) {
    if (way == LAB_WAY_WRITE || way == LAB_WAY_IMPORTANCE) return 1;
    return !is_local && (way == LAB_WAY_FILE || (way == LAB_WAY_TEST && writes_file));
}

void lab_running_free(lab_running *r) { lab_training_free(&r->base); }

lab_running *lab_running_copy(const lab_running *r) {
    lab_running *c = malloc(sizeof *c);
    lab_training *base = lab_training_copy(&r->base);
    if (c && base) {
        *c = *r;
        c->base = *base;
    } else {
        if (base) lab_training_free(base);
        free(c);
        c = NULL;
    }
    free(base);
    return c;
}

/* ------------------------------------------------------------ the reading */

typedef struct reading {
    lab_ask *a;
    const lab_running *r;
    lab_startable *out;
    const char *text; /* what stands alone */
} reading;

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

/* the part that an option comes from, or would */
static int part_of(const reading *g, const char *option) {
    const lab_command *c = &g->r->base.command;
    size_t at = lab_command_find(c, option);
    if (at < c->count) return c->parts[at];
    snprintf(g->out->missing, sizeof g->out->missing, "%s", option);
    return LAB_PART_MISSING;
}

/* an option without a value */
static int *flag_of(lab_ask *a, const char *key) {
    const struct {
        const char *key;
        int *to;
    } flags[] = {{"--new-only", &a->new_only},         {"--no-cache", &a->no_cache},
                 {"--continuation", &a->continuation}, {"--escape", &a->escape},
                 {"--detach", &a->detach},             {"--no-out-header", &a->no_out_header},
                 {"--full", &a->full},                 {"--explain", &a->explain},
                 {"--ascii", &a->ascii},               {"--verbose", &a->verbose},
                 {"--no-weights", &a->no_weights}};
    size_t i;
    for (i = 0; i < COUNT(flags); i++)
        if (!strcmp(key, flags[i].key)) return flags[i].to;
    return NULL;
}

static const char **text_of(lab_ask *a, const char *key) {
    const struct {
        const char *key, **to;
    } texts[] = {{"--file", &a->text_file}, {"--image", &a->image}, {"--out", &a->out},
                 {"--run", &a->run},        {"--rows", &a->rows},   {"--end", &a->end},
                 {"--groups", &a->groups},  {"--at", &a->at},      {"--text", &a->text}};
    size_t i;
    for (i = 0; i < COUNT(texts); i++)
        if (!strcmp(key, texts[i].key)) return texts[i].to;
    return NULL;
}

/* 0 = read; -1 = it is wrong; 1 = it is none of these. Each is bounded only by its 64 bits here: what the program, the
 * library or a server takes it says itself when it is asked, as it wrote it (a size of data past 2^31 - 1 to a server
 * before NeuroMZ 2.3, PROTOCOL.md §4.5; the count of the images that a model draws, a layer that the model has, a
 * test's rows at once to a server before 2.3, ...). (Round 5c: Lab had its own bounds on --count, --top-k, --steps, --batch,
 * --layer, --head and --repeats.) */
static int read_whole(reading *g, const char *key, const char *value, int part) {
    lab_ask *a = g->a;
    const int ranks = g->r->way == LAB_WAY_IMPORTANCE;
    const struct {
        const char *key;
        int64_t *to;
        int64_t least, most;
        const char *rule;
    } all[] = {
        {"--length", &a->length, 1, INT64_MAX, "It needs a whole number, 1 or more"},
        {"--count", &a->count, 1, INT64_MAX, "It needs a whole number, 1 or more"},
        {"--top-k", &a->top_k, 0, INT64_MAX, "It needs a whole number, 0 or more"},
        {"--context", &a->context, 1, INT64_MAX, "It needs a whole number, 1 or more, or a collection's name"},
        {"--k", &a->k, 1, INT64_MAX, "It needs a whole number of items, 1 or more"},
        {"--steps", &a->steps, 1, INT64_MAX, "It needs a whole number, 1 or more"},
        {"--batch", &a->batch, 1, INT64_MAX, "It needs a whole number of rows, 1 or more"},
        {"--sample", ranks ? &a->drawn : &a->sample, ranks ? 2 : 1, INT64_MAX,
         ranks ? "It needs a whole number of rows, 2 or more" : "It needs the number of a row, 1 for the first one"},
        {"sample", &a->sample, 1, INT64_MAX, "It needs the number of a row, 1 for the first one"},
        {"--layer", &a->layer, 1, INT64_MAX, "It needs the number of a layer, 1 for the first one"},
        {"--head", &a->head, 1, INT64_MAX, "It needs the number of a head, 1 for the first one"},
        {"--unit", &a->unit, 1, INT_MAX, "It needs the number of a unit, 1 for the first one"}, /* (the program's) */
        {"--pos", &a->pos, 0, INT64_MAX, "It needs a position, 0 for the first one"},
        {"--from", &a->from, 0, INT64_MAX, "It needs a whole number of characters, 0 or more"},
        {"--chars", &a->chars, 2, INT64_MAX, "It needs a whole number of characters, 2 or more"},
        {"--repeats", &a->repeats, 1, INT64_MAX, "It needs a whole number, 1 or more"},
    };
    size_t i;
    for (i = 0; i < COUNT(all); i++) {
        char *end;
        long long n;
        if (strcmp(key, all[i].key)) continue;
        errno = 0;
        n = strtoll(value, &end, 10);
        if (!*value || *end || errno == ERANGE || n < all[i].least || n > all[i].most)
            return wrong(g->out, part, "%s, not '%s'", all[i].rule, value);
        *all[i].to = n;
        a->has_top_k |= all[i].to == &a->top_k;
        return 0;
    }
    return 1;
}

/* a number that is finite (one past a double's range is not) */
static int read_number(const char *text, double *to) {
    char *end;
    *to = strtod(text, &end);
    return !*text || *end || !isfinite(*to) ? -1 : 0;
}

/* (the library's ranges, round 5d: a temperature has no top, nor have a repetition penalty and the guidance, which
 * were 1000, 100 and 100) */
static int read_fraction(reading *g, const char *key, const char *value, int part) {
    lab_ask *a = g->a;
    const struct {
        const char *key;
        double *to, least, most;
        int above; /* more than least, and not least */
        const char *rule;
    } all[] = {
        {"--temperature", &a->temperature, 0, HUGE_VAL, 1, "It needs a number above 0"},
        {"--top-p", &a->top_p, 0, 1, 0, "It needs a number from 0 to 1 (0 or 1: off)"},
        {"--repetition-penalty", &a->repetition_penalty, 1, HUGE_VAL, 0, "It needs a number, 1 or more (1: off)"},
        {"--guidance", &a->guidance, 0, HUGE_VAL, 0, "It needs a number, 0 or more (1: none)"},
    };
    size_t i;
    for (i = 0; i < COUNT(all); i++) {
        if (strcmp(key, all[i].key)) continue;
        if (read_number(value, all[i].to) || *all[i].to < all[i].least || *all[i].to > all[i].most ||
            (all[i].above && *all[i].to == all[i].least))
            return wrong(g->out, part, "%s, not '%s'", all[i].rule, value);
        a->has_guidance |= all[i].to == &a->guidance;
        return 0;
    }
    return 1;
}

/* the data of the command: its source */
static void take_data(reading *g, const char *value, int part) {
    g->a->data_part = part;
    lab_command_add(&g->a->rest.command, value, 0);
}

/* The model of a comparison, or the values of a target, which are as many as come from its field. 1 = it is neither. */
static int read_many(reading *g, size_t i, size_t *used) {
    lab_ask *a = g->a;
    const lab_command *c = &a->own;
    size_t end = i + 1;
    if (g->r->way == LAB_WAY_COMPARE && strncmp(c->args[i], "--", 2))
        return 0; /* (any number of them: round 5c compared 6 at most) */
    if (strcmp(c->args[i], "--target")) return 1;
    while (end < c->count && c->parts[end] == c->parts[i]) end++;
    a->targets = c->args + i + 1;
    a->target_count = (int)(end - i - 1);
    *used = end - i;
    return 0;
}

/* Read the option at i; *used: how many arguments it has. */
static int read_option(reading *g, size_t i, size_t *used) {
    lab_ask *a = g->a;
    const lab_command *c = &a->own;
    const char *key = c->args[i], *value = i + 1 < c->count ? c->args[i + 1] : NULL, **text = text_of(a, key);
    int part = c->parts[i], *flag = flag_of(a, key), read;
    *used = 1;
    if ((read = read_many(g, i, used)) <= 0) return read;
    if (flag) {
        *flag = 1;
        return 0;
    }
    /* (several options of training may come from one field) */
    if (value && c->parts[i + 1] == part &&
        !(lab_way_takes_sample(g->r->way) && part != LAB_PART_GIVEN && !strncmp(value, "--", 2)))
        *used = 2;
    if (*used == 2) {
        if (!strcmp(key, "--data")) take_data(g, value, part);
        else if (!strcmp(key, "--stop")) return 0; /* (any number of them, of any length: round 5c took 16) */
        else if (text) *text = value;
        else if (!strcmp(key, "--context") && strspn(value, "0123456789") != strlen(value))
            a->collection = value; /* (round 6d: a collection, whose items come before the text) */
        else if (lab_way_takes_sample(g->r->way) && !strcmp(key, "--batch")) { /* (of the training that it steps) */
            lab_command_add(&a->rest.command, key, part);
            lab_command_add(&a->rest.command, value, part);
        } else if ((read = read_whole(g, key, value, part)) <= 0) return read;
        else if ((read = read_fraction(g, key, value, part)) <= 0) return read;
        else {
            lab_command_add(&a->rest.command, key, part);
            lab_command_add(&a->rest.command, value, part);
        }
        return 0;
    }
    lab_command_add(&a->rest.command, key, part);
    return 0;
}

/* ------------------------------------------------------- what goes together */

static int is_file(const char *path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE;
}

static int check_there(reading *g, const char *option, const char *path) {
    return !path || is_file(path) ? 0 : wrong(g->out, part_of(g, option), "There is no file %s", path);
}

/* The program would take it for one of its own options. */
static int looks_like_option(const char *text) {
    static const char *const shorts[] = {"-m", "-o", "-h"};
    size_t i;
    for (i = 0; i < COUNT(shorts); i++)
        if (!strcmp(text, shorts[i])) return 1;
    return !strncmp(text, "--", 2);
}

/* the text that the model goes on with, or draws */
static int check_text(reading *g) {
    lab_ask *a = g->a;
    if (g->text) a->text = g->text;
    if (a->text && a->text_file)
        return wrong(g->out, part_of(g, "--file"), "The text is given above already: it is one or the other");
    if (a->text && looks_like_option(a->text))
        return wrong(g->out, LAB_PART_GIVEN,
                     g->r->way == LAB_WAY_DRAW ? "A text cannot start with --: the program would read an option"
                                               : "A text cannot start with --: put it into a file, and choose that");
    return check_there(g, "--file", a->text_file);
}

/* where the results go */
static int check_out(reading *g, const char *example) {
    const lab_ask *a = g->a;
    if (a->out && a->count > 1 && !strstr(a->out, "{n}"))
        return wrong(g->out, part_of(g, "--out"),
                     "Each of several results has its own file: put {n}, its number, into the name, as %s", example);
    if (a->run && strstr(a->run, "{out}") && !a->out)
        return wrong(g->out, part_of(g, "--run"), "{out} is the file that a result is written to: name one");
    return 0;
}

static int check_writing(reading *g) {
    const lab_ask *a = g->a;
    const lab_traits *t = &g->r->base.traits;
    if (check_text(g) || check_out(g, "out-{n}.txt") || check_there(g, "--image", a->image)) return -1;
    if (a->image && !t->reads_images) return wrong(g->out, part_of(g, "--image"), "This model reads no image");
    if (a->o.resize && !a->image)
        return wrong(g->out, part_of(g, "--resize"), "It is about the image, and there is none");
    if (a->new_only && (t->has_tokens || !t->writes_items))
        return wrong(g->out, part_of(g, "--new-only"), "It is for models that write names, one in each line");
    if (!a->length && !t->length)
        return wrong(g->out, part_of(g, "--length"), "This model keeps no length: say how long the text shall be");
    if (a->k && !a->collection)
        return wrong(g->out, part_of(g, "--k"), "It is how many items of a collection: give the collection's name as "
                                                "what it sees at once");
    return 0;
}

static int check_drawing(reading *g) {
    if (check_text(g)) return -1;
    if (!g->a->out) return wrong(g->out, part_of(g, "--out"), "Name the file that the image is written to");
    return check_out(g, "image-{n}.png");
}

static int check_image(reading *g) {
    if (!g->a->image) return wrong(g->out, part_of(g, "--image"), "Choose the image that the model reads");
    if (check_there(g, "--image", g->a->image)) return -1;
    return g->a->out ? 0 : wrong(g->out, part_of(g, "--out"), "Name the file that the image is written to");
}

/* "0.5, -1.2" */
static int check_numbers(reading *g) {
    lab_ask *a = g->a;
    const char *p = g->text ? g->text : "";
    int64_t most = g->r->base.traits.inputs, count = 0;
    a->inputs = calloc((size_t)(most > 0 ? most : 1), sizeof *a->inputs);
    if (!a->inputs) return wrong(g->out, LAB_PART_NONE, "Out of memory");
    while (*(p += strspn(p, SEPARATORS))) {
        size_t n = strcspn(p, SEPARATORS);
        char *one = malloc(n + 1); /* (the whole word: a part of it may be another number) */
        double value;
        int is_number;
        if (!one) return wrong(g->out, LAB_PART_NONE, "Out of memory");
        memcpy(one, p, n);
        one[n] = '\0';
        is_number = !read_number(one, &value);
        if (!is_number) wrong(g->out, LAB_PART_GIVEN, "'%s' is not a number", one);
        free(one);
        if (!is_number) return -1;
        if (count < most) a->inputs[count] = (float)value;
        count++;
        p += n;
    }
    a->input_count = count;
    if (count == most) return 0;
    if (!count) return wrong(g->out, LAB_PART_GIVEN, "Write the %" PRId64 " number%s that the model reads", most,
                             most == 1 ? "" : "s");
    return wrong(g->out, LAB_PART_GIVEN, "The model reads %" PRId64 " number%s, and %s %" PRId64, most,
                 most == 1 ? "" : "s", count == 1 ? "this is" : "these are", count);
}

static int check_rows(reading *g) {
    const char *path = g->a->rows;
    int part = part_of(g, "--rows"), failed;
    int64_t rows;
    SDL_PathInfo info;
    char *why = NULL; /* (whole: round 5c had 1200 bytes, with the path in it) */
    float *x;
    if (!path) return wrong(g->out, part, "Choose the file with the rows");
    if (check_there(g, "--rows", path)) return -1;
    if (!SDL_GetPathInfo(path, &info) || info.size > SMALL_FILE) return 0;
    failed = lab_read_rows(path, g->r->base.traits.inputs, &x, &rows, &why);
    if (!failed) free(x);
    if (failed) wrong(g->out, part, "%s", why ? why : "Out of memory");
    free(why);
    return failed ? -1 : 0;
}

/* The data is read as `test` or `predict` does. */
static int check_data(reading *g) {
    const lab_running *r = g->r;
    const lab_ask *a = g->a;
    const char *spec = a->o.data.count ? a->o.data.all[0] : NULL;
    int is_here = spec && (lab_source_is_file(spec) || lab_source_kind_of(spec) == LAB_SOURCE_IDX);
    if (r->way == LAB_WAY_SAMPLE && !a->sample)
        return wrong(g->out, part_of(g, "--sample"), "Say which row it is: 1 is the first one");
    if (r->base.is_local || !is_here) return 0;
    if (!r->may_upload)
        return wrong(g->out, a->data_part, "Your role in this project only reads, so no file can be sent: choose a "
                                           "dataset that is on the server");
    if (r->way == LAB_WAY_FILE && r->base.traits.draws_images)
        return wrong(g->out, a->data_part, "The images of a file are not sent for this: choose a dataset that is on "
                                           "the server");
    return 0;
}

/* ---- the commands that look inside a model */

/* numbers, or one of the classes */
static int check_target(reading *g) {
    const lab_ask *a = g->a;
    double value;
    int i;
    if (a->target_count == 1 && g->r->base.traits.names_classes) return 0; /* (the names are the library's) */
    for (i = 0; i < a->target_count; i++)
        if (read_number(a->targets[i], &value))
            return wrong(g->out, part_of(g, "--target"), "'%s' is not a number", a->targets[i]);
    return 0;
}

static int check_at(reading *g) {
    const char *at = g->a->at;
    long long c, y, x; /* (as the program reads them) */
    char more;
    if (!at || (sscanf(at, "%lld,%lld,%lld%c", &c, &y, &x, &more) == 3 && c > 0 && y > 0 && x > 0)) return 0;
    return wrong(g->out, part_of(g, "--at"), "It needs three numbers from 1 on: channel, row and column, as 1,14,14");
}

/* The text, the numbers or the row that goes through it. */
static int check_sample(reading *g) {
    lab_ask *a = g->a;
    const lab_running *r = g->r;
    const lab_traits *t = &r->base.traits;
    /* (the server makes a view of a sample that is read here; what else it does, it does with its own data) */
    int is_view = !a->out && (r->way == LAB_WAY_TRACE || (r->way == LAB_WAY_STEP && (a->verbose || a->full)));
    int has_given = t->is_sequence ? a->text && *a->text : g->text && g->text[strspn(g->text, SEPARATORS)];
    int is_there = !r->base.is_local, sample_part = part_of(g, "--sample");
    if (r->way == LAB_WAY_STEP && is_there && strchr(lab_or_none(r->base.model), '@'))
        return wrong(g->out, LAB_PART_MODEL, "A saved version stays as it is: choose the model itself");
    if (r->way == LAB_WAY_STEP && is_there && !r->may_upload)
        return wrong(g->out, LAB_PART_MODEL, "Your role in this project only reads, so the model cannot be changed");
    if (has_given && a->sample)
        return wrong(g->out, sample_part, "The sample is given above already: it is one or the other");
    if (!has_given && !a->sample)
        return t->is_sequence ? wrong(g->out, LAB_PART_GIVEN, "Write a text of two characters or more%s",
                                      is_there && !is_view ? "" : ", or choose a row of data")
                              : wrong(g->out, LAB_PART_GIVEN, "Write the %" PRId64 " number%s that the model reads, or "
                                                              "choose a row of data", t->inputs, t->inputs == 1 ? "" : "s");
    if (t->is_sequence && is_there && !is_view && a->sample)
        return wrong(g->out, sample_part, "The server takes a text for this, not a row of data");
    if (t->is_sequence && a->sample && !a->o.data.count)
        return wrong(g->out, part_of(g, "--data"), "Choose the data that the row is of");
    if (t->is_sequence && t->reads_images && has_given && !a->image)
        return wrong(g->out, part_of(g, "--image"), "The text is about an image: choose it");
    if (check_there(g, "--image", a->image)) return -1;
    if (!t->is_sequence && has_given && check_numbers(g)) return -1;
    if (check_target(g) || check_at(g)) return -1;
    if (!t->is_sequence && !a->sample && !a->target_count)
        return wrong(g->out, part_of(g, "--target"), "Say what the model shall answer: the loss is measured by that");
    if (is_there && is_view && a->sample && a->o.data.count && !lab_source_is_file(a->o.data.all[0]) &&
        lab_source_kind_of(a->o.data.all[0]) == LAB_SOURCE_FILE)
        return wrong(g->out, a->data_part, "The row is read on this computer: choose a file");
    return is_there && !is_view && a->sample ? check_data(g) : 0;
}

/* the text that goes through a text model: one that is written, or a part of a file */
static int check_long_text(reading *g) {
    lab_ask *a = g->a;
    if (check_text(g)) return -1;
    if (a->text && *a->text && a->o.data.count)
        return wrong(g->out, a->data_part, "The text is given above already: it is one or the other");
    if (g->r->way == LAB_WAY_COMPARE && !(a->text && *a->text) && !a->o.data.count)
        return wrong(g->out, LAB_PART_GIVEN, "Write a text that all of them read, or choose a file with one");
    if (a->o.data.count && !lab_source_is_file(a->o.data.all[0]))
        return wrong(g->out, a->data_part, "The text is read on this computer: choose a file");
    return 0;
}

static int check_file_name(reading *g, const char *ending, const char *why) {
    const char *out = g->a->out;
    size_t n = out ? strlen(out) : 0, m = strlen(ending);
    return !out || (n > m && !SDL_strcasecmp(out + n - m, ending)) ? 0 : wrong(g->out, part_of(g, "--out"), "%s", why);
}

static int check_look(reading *g) {
    switch (g->r->way) {
    case LAB_WAY_TRACE:
    case LAB_WAY_STEP:
    case LAB_WAY_GRADCHECK: return (g->r->base.traits.is_sequence && check_text(g)) || check_sample(g) ? -1 : 0;
    case LAB_WAY_COMPARE:
    case LAB_WAY_GATES:
    case LAB_WAY_ATTENTION: return check_long_text(g);
    case LAB_WAY_IMPORTANCE:
        return g->a->groups && g->a->groups[0] == '@' && !is_file(g->a->groups + 1)
                   ? wrong(g->out, part_of(g, "--groups"), "There is no file %s", g->a->groups + 1)
                   : check_data(g);
    case LAB_WAY_ROW:
        if (!g->a->sample) return wrong(g->out, part_of(g, "sample"), "Say which row it is: 1 is the first one");
        return lab_source_is_file(g->a->o.data.all[0]) || lab_source_kind_of(g->a->o.data.all[0]) != LAB_SOURCE_FILE
                   ? 0
                   : wrong(g->out, g->a->data_part, "The row is read on this computer: choose a file");
    case LAB_WAY_WEIGHTS: return check_file_name(g, ".csv", "The weights are written as a CSV: weights.csv");
    default: return 0;
    }
}

static int check(reading *g) {
    if (lab_way_looks(g->r->way)) return check_look(g);
    switch (g->r->way) {
    case LAB_WAY_WRITE: return check_writing(g) || check_data(g) ? -1 : 0;
    case LAB_WAY_CHAT:
        return g->a->length || g->r->base.traits.length
                   ? 0
                   : wrong(g->out, part_of(g, "--length"),
                           "This model keeps no length: say how long an answer can be");
    case LAB_WAY_DRAW: return check_drawing(g);
    case LAB_WAY_IMAGE: return check_image(g);
    case LAB_WAY_NUMBERS: return check_numbers(g);
    case LAB_WAY_ROWS: return check_rows(g);
    default: return check_data(g);
    }
}

/* ------------------------------------------------------------- all of it */

static lab_use use_of(lab_way way) {
    if (way == LAB_WAY_TEST || way == LAB_WAY_IMPORTANCE) return LAB_USE_TEST;
    return way == LAB_WAY_FILE || way == LAB_WAY_SAMPLE || way == LAB_WAY_ROW ? LAB_USE_PREDICT : LAB_USE_OTHER;
}

/* The command with its texts as they are meant. */
static void read_texts(lab_command *c, lab_way way) {
    size_t i;
    for (i = 0; i < c->count; i++) {
        int is_text = c->parts[i] == LAB_PART_GIVEN && (way == LAB_WAY_WRITE || way == LAB_WAY_DRAW);
        int is_value = i && (!strcmp(c->args[i - 1], "--stop") || !strcmp(c->args[i - 1], "--end") ||
                             !strcmp(c->args[i - 1], "--text"));
        if (is_text || (is_value && c->parts[i] == c->parts[i - 1])) lab_text_unescape(c->args[i]);
    }
}

/* What the data and the device are chosen with is read by the rules of order.c. */
static int read_rest(reading *g) {
    lab_ask *a = g->a;
    if (a->rest.command.is_broken || a->own.is_broken) return wrong(g->out, LAB_PART_NONE, "Out of memory");
    if (!a->data_part && (g->r->way == LAB_WAY_SAMPLE || g->r->way == LAB_WAY_ROW ||
                          (a->sample && lab_way_takes_sample(g->r->way) && !g->r->base.traits.is_sequence)))
        take_data(g, "mnist:test", part_of(g, g->r->way == LAB_WAY_ROW ? "sample" : "--sample"));
    if (!lab_order_read(&a->o, &a->rest, NULL, g->out)) return 0;
    if (g->out->part == 0) g->out->part = a->data_part;
    if (g->out->part == LAB_PART_DATA) g->out->part = g->r->way == LAB_WAY_TEST ? LAB_PART_GIVEN : part_of(g, "--data");
    if (g->out->part == LAB_PART_NOISE) g->out->part = part_of(g, "--noise");
    return -1;
}

/* The numbers are many arguments: they are read together, as one text. */
static int join_numbers(reading *g) {
    lab_command *c = &g->a->own;
    lab_text all = {0};
    size_t i;
    for (i = 0; i < c->count; i++)
        if (c->parts[i] == LAB_PART_GIVEN) lab_text_say(&all, "%s ", c->args[i]);
    lab_command_add(c, lab_text_of(&all), LAB_PART_NONE);
    c->is_broken |= all.is_broken;
    lab_text_free(&all);
    g->text = c->args[c->count - 1];
    return c->is_broken ? wrong(g->out, LAB_PART_NONE, "Out of memory") : 0;
}

int lab_ask_read(lab_ask *a, const lab_running *r, lab_startable *out) {
    reading g = {0};
    size_t i, used = 1;
    memset(a, 0, sizeof *a);
    memset(out, 0, sizeof *out);
    out->part = LAB_PART_NONE;
    a->pos = -1;
    g.a = a;
    g.r = r;
    g.out = out;
    lab_command_copy(&a->own, &r->base.command, NULL, NULL);
    read_texts(&a->own, r->way);
    a->rest = r->base; /* (all but the command is only looked at) */
    memset(&a->rest.command, 0, sizeof a->rest.command);
    a->rest.use = use_of(r->way);
    for (i = 0; i < a->own.count; i += used) {
        used = 1;
        if (a->own.parts[i] != LAB_PART_GIVEN ||
            (lab_way_looks(r->way) && !strcmp(a->own.args[i], "--text") && i + 1 < a->own.count)) {
            if (read_option(&g, i, &used)) return -1;
        } else if (r->way == LAB_WAY_TEST) {
            take_data(&g, a->own.args[i], LAB_PART_GIVEN);
        } else {
            g.text = a->own.args[i];
        }
    }
    if ((r->way == LAB_WAY_NUMBERS || (lab_way_takes_sample(r->way) && !r->base.traits.is_sequence)) &&
        join_numbers(&g))
        return -1;
    if (read_rest(&g)) return -1;
    out->is_valid = !check(&g);
    return out->is_valid ? 0 : -1;
}

void lab_ask_free(lab_ask *a) {
    lab_order_free(&a->o);
    lab_command_free(&a->own);
    lab_command_free(&a->rest.command);
    free(a->inputs);
}

void lab_running_check(const lab_running *r, lab_startable *out) {
    lab_ask *a = malloc(sizeof *a);
    if (a) {
        lab_ask_read(a, r, out);
        lab_ask_free(a);
    } else {
        memset(out, 0, sizeof *out);
        wrong(out, LAB_PART_NONE, "Out of memory");
    }
    free(a);
}

/* ------------------------------------------------------- rows of numbers */

/* the numbers of a line into x; 0 = ok */
static int read_row(char *line, int64_t inputs, float *x, const char *where, char **why) {
    char *p = line, *end;
    int64_t k = 0;
    while (*(p += strspn(p, " \t\r,;"))) {
        double value = strtod(p, &end);
        if (end == p || k == inputs) {
            lab_say(why, "%s: the model reads %" PRId64 " number%s, and this line has %s", where, inputs,
                     inputs == 1 ? "" : "s", end == p ? "something else in it" : "more");
            return -1;
        }
        x[k++] = (float)value;
        p = end;
    }
    if (k == inputs) return 0;
    lab_say(why, "%s: the model reads %" PRId64 " number%s, and this line has %" PRId64, where, inputs,
             inputs == 1 ? "" : "s", k);
    return -1;
}

int lab_read_rows(const char *path, int64_t inputs, float **x, int64_t *rows, char **why) {
    char *text, *line, *next;
    size_t room = 0;
    int64_t number = 0;
    int failed = 0;
    *x = NULL;
    *rows = 0;
    lab_platform_clear_why();
    text = SDL_LoadFile(path, NULL);
    if (!text) {
        lab_say(why, "%s cannot be read: %s", path, lab_platform_why());
        return -1;
    }
    for (line = text; line && !failed; line = next) {
        char *where = NULL; /* (whole) */
        size_t length = strcspn(line, "\n");
        next = line[length] ? line + length + 1 : NULL;
        line[length] = '\0';
        number++;
        if (!line[strspn(line, " \t\r")]) continue;
        if ((size_t)*rows == room) {
            float *more;
            room = room ? 2 * room : 256;
            more = room <= SIZE_MAX / sizeof **x / (size_t)(inputs > 0 ? inputs : 1) /* (else no memory holds them) */
                       ? realloc(*x, room * (size_t)(inputs > 0 ? inputs : 1) * sizeof **x)
                       : NULL;
            if (!more) {
                lab_say(why, "Out of memory");
                failed = -1;
                break;
            }
            *x = more;
        }
        failed = lab_say(&where, "%s, line %" PRId64, lab_source_file_name(path), number)
                     ? (lab_say(why, "Out of memory"), -1)
                     : read_row(line, inputs, *x + (size_t)*rows * (size_t)inputs, where, why);
        free(where);
        if (!failed) ++*rows;
    }
    SDL_free(text);
    if (!failed && !*rows) {
        lab_say(why, "There are no rows in %s", lab_source_file_name(path));
        failed = -1;
    }
    if (failed) free(*x);
    if (failed) *x = NULL;
    return failed;
}
