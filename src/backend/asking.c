/* asking.c — the command of a run, read as the neuromz program reads its `generate`, `chat`, `predict` and `test`. What
 * they have in common with `train`, the data and the device, order.c reads. */
#include "asking.h"

#include "text.h"

#include <SDL3/SDL.h>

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
    };
    return names[way];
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
    case LAB_WAY_SAMPLE: return reads_numbers && !t->draws_images;
    default: return 1;
    }
}

int lab_way_can_stop(lab_way way, int is_local, int writes_file) {
    if (way == LAB_WAY_WRITE) return 1;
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
    vsnprintf(out->error, sizeof out->error, format, args);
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
                 {"--detach", &a->detach},             {"--no-out-header", &a->no_out_header}};
    size_t i;
    for (i = 0; i < COUNT(flags); i++)
        if (!strcmp(key, flags[i].key)) return flags[i].to;
    return NULL;
}

static const char **text_of(lab_ask *a, const char *key) {
    const struct {
        const char *key, **to;
    } texts[] = {{"--file", &a->text_file}, {"--image", &a->image}, {"--out", &a->out},
                 {"--run", &a->run},        {"--rows", &a->rows},   {"--end", &a->end}};
    size_t i;
    for (i = 0; i < COUNT(texts); i++)
        if (!strcmp(key, texts[i].key)) return texts[i].to;
    return NULL;
}

/* 0 = read; -1 = it is wrong; 1 = it is none of these */
static int read_whole(reading *g, const char *key, const char *value, int part) {
    lab_ask *a = g->a;
    const int is_chat = g->r->way == LAB_WAY_CHAT, draws = g->r->way == LAB_WAY_DRAW;
    const struct {
        const char *key;
        int *to;
        long least, most;
        const char *rule;
    } all[] = {
        {"--length", &a->length, 1, is_chat ? 100000 : 1000000, "It needs a whole number, 1 or more"},
        {"--count", &a->count, 1, draws ? 1024 : 10000,
         draws ? "It needs a whole number, 1 to 1024" : "It needs a whole number, 1 to 10000"},
        {"--top-k", &a->top_k, 0, 1000000, "It needs a whole number, 0 or more"},
        {"--context", &a->context, 1, 100000, "It needs a whole number, 1 to 100000"},
        {"--steps", &a->steps, 1, 100000, "It needs a whole number, 1 or more"},
        {"--batch", &a->batch, 1, 1000000, "It needs a whole number of rows, 1 to 1000000"},
        {"--sample", &a->sample, 1, 1000000000L, "It needs the number of a row, 1 for the first one"},
    };
    size_t i;
    for (i = 0; i < COUNT(all); i++) {
        char *end;
        long n;
        if (strcmp(key, all[i].key)) continue;
        n = strtol(value, &end, 10);
        if (!*value || *end || n < all[i].least || n > all[i].most)
            return wrong(g->out, part, "%s, not '%s'", all[i].rule, value);
        *all[i].to = (int)n;
        a->has_top_k |= all[i].to == &a->top_k;
        return 0;
    }
    return 1;
}

static int read_number(const char *text, double *to) {
    char *end;
    *to = strtod(text, &end);
    return !*text || *end || !(*to > -1e300 && *to < 1e300) ? -1 : 0;
}

static int read_fraction(reading *g, const char *key, const char *value, int part) {
    lab_ask *a = g->a;
    const struct {
        const char *key;
        double *to, least, most;
        const char *rule;
    } all[] = {
        {"--temperature", &a->temperature, 1e-30, 1e30, "It needs a number above 0"},
        {"--top-p", &a->top_p, 0, 1, "It needs a number from 0 to 1 (0 or 1: off)"},
        {"--repetition-penalty", &a->repetition_penalty, 1, 100, "It needs a number from 1 to 100 (1: off)"},
        {"--guidance", &a->guidance, 0, 100, "It needs a number from 0 to 100 (1: none)"},
    };
    size_t i;
    for (i = 0; i < COUNT(all); i++) {
        if (strcmp(key, all[i].key)) continue;
        if (read_number(value, all[i].to) || *all[i].to < all[i].least || *all[i].to > all[i].most)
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

static int read_stop(reading *g, const char *value, int part) {
    lab_ask *a = g->a;
    if (a->stop_count == LAB_MOST_STOPS) return wrong(g->out, part, "At most 16 texts can end it");
    a->stops[a->stop_count++] = value;
    return 0;
}

/* Read the option at i; *used: how many arguments it has. */
static int read_option(reading *g, size_t i, size_t *used) {
    lab_ask *a = g->a;
    const lab_command *c = &a->own;
    const char *key = c->args[i], *value = i + 1 < c->count ? c->args[i + 1] : NULL, **text = text_of(a, key);
    int part = c->parts[i], *flag = flag_of(a, key), read;
    *used = 1;
    if (flag) {
        *flag = 1;
        return 0;
    }
    if (value && c->parts[i + 1] == part) *used = 2;
    if (*used == 2) {
        if (!strcmp(key, "--data")) take_data(g, value, part);
        else if (!strcmp(key, "--stop")) return read_stop(g, value, part);
        else if (text) *text = value;
        else if ((read = read_whole(g, key, value, part)) <= 0) return read;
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
    a->text = g->text;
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
    int most = g->r->base.traits.inputs, count = 0;
    a->inputs = calloc((size_t)(most > 0 ? most : 1), sizeof *a->inputs);
    if (!a->inputs) return wrong(g->out, LAB_PART_NONE, "Out of memory");
    while (*(p += strspn(p, SEPARATORS))) {
        char one[64];
        size_t n = strcspn(p, SEPARATORS);
        double value;
        snprintf(one, sizeof one, "%.*s", (int)(n < sizeof one ? n : sizeof one - 1), p);
        if (read_number(one, &value)) return wrong(g->out, LAB_PART_GIVEN, "'%s' is not a number", one);
        if (count < most) a->inputs[count] = (float)value;
        count++;
        p += n;
    }
    a->input_count = count;
    if (count == most) return 0;
    if (!count) return wrong(g->out, LAB_PART_GIVEN, "Write the %d number%s that the model reads", most,
                             most == 1 ? "" : "s");
    return wrong(g->out, LAB_PART_GIVEN, "The model reads %d number%s, and %s %d", most, most == 1 ? "" : "s",
                 count == 1 ? "this is" : "these are", count);
}

static int check_rows(reading *g) {
    const char *path = g->a->rows;
    int part = part_of(g, "--rows"), rows, failed;
    SDL_PathInfo info;
    char why[1200];
    float *x;
    if (!path) return wrong(g->out, part, "Choose the file with the rows");
    if (check_there(g, "--rows", path)) return -1;
    if (!SDL_GetPathInfo(path, &info) || info.size > SMALL_FILE) return 0;
    failed = lab_read_rows(path, g->r->base.traits.inputs, &x, &rows, why, sizeof why);
    if (!failed) free(x);
    return failed ? wrong(g->out, part, "%s", why) : 0;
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

static int check(reading *g) {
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
    if (way == LAB_WAY_TEST) return LAB_USE_TEST;
    return way == LAB_WAY_FILE || way == LAB_WAY_SAMPLE ? LAB_USE_PREDICT : LAB_USE_OTHER;
}

/* The command with its texts as they are meant. */
static void read_texts(lab_command *c, lab_way way) {
    size_t i;
    for (i = 0; i < c->count; i++) {
        int is_text = c->parts[i] == LAB_PART_GIVEN && (way == LAB_WAY_WRITE || way == LAB_WAY_DRAW);
        int is_value = i && (!strcmp(c->args[i - 1], "--stop") || !strcmp(c->args[i - 1], "--end"));
        if (is_text || (is_value && c->parts[i] == c->parts[i - 1])) lab_text_unescape(c->args[i]);
    }
}

/* What the data and the device are chosen with is read by the rules of order.c. */
static int read_rest(reading *g) {
    lab_ask *a = g->a;
    if (a->rest.command.is_broken || a->own.is_broken) return wrong(g->out, LAB_PART_NONE, "Out of memory");
    if (g->r->way == LAB_WAY_SAMPLE && !a->data_part) take_data(g, "mnist:test", part_of(g, "--sample"));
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
        if (a->own.parts[i] != LAB_PART_GIVEN) {
            if (read_option(&g, i, &used)) return -1;
        } else if (r->way == LAB_WAY_TEST) {
            take_data(&g, a->own.args[i], LAB_PART_GIVEN);
        } else {
            g.text = a->own.args[i];
        }
    }
    if (r->way == LAB_WAY_NUMBERS && join_numbers(&g)) return -1;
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
static int read_row(char *line, int inputs, float *x, const char *where, char *why, size_t n) {
    char *p = line, *end;
    int k = 0;
    while (*(p += strspn(p, " \t\r,;"))) {
        double value = strtod(p, &end);
        if (end == p || k == inputs) {
            snprintf(why, n, "%s: the model reads %d number%s, and this line has %s", where, inputs,
                     inputs == 1 ? "" : "s", end == p ? "something else in it" : "more");
            return -1;
        }
        x[k++] = (float)value;
        p = end;
    }
    if (k == inputs) return 0;
    snprintf(why, n, "%s: the model reads %d number%s, and this line has %d", where, inputs, inputs == 1 ? "" : "s", k);
    return -1;
}

int lab_read_rows(const char *path, int inputs, float **x, int *rows, char *why, size_t n) {
    char *text = SDL_LoadFile(path, NULL), *line, *next;
    size_t room = 0;
    int number = 0, failed = 0;
    *x = NULL;
    *rows = 0;
    if (!text) {
        snprintf(why, n, "%s cannot be read: %s", path, SDL_GetError());
        return -1;
    }
    for (line = text; line && !failed; line = next) {
        char where[1100];
        size_t length = strcspn(line, "\n");
        next = line[length] ? line + length + 1 : NULL;
        line[length] = '\0';
        number++;
        if (!line[strspn(line, " \t\r")]) continue;
        if ((size_t)*rows == room) {
            float *more;
            room = room ? 2 * room : 256;
            more = realloc(*x, room * (size_t)inputs * sizeof **x);
            if (!more) {
                snprintf(why, n, "Out of memory");
                failed = -1;
                break;
            }
            *x = more;
        }
        snprintf(where, sizeof where, "%s, line %d", lab_source_file_name(path), number);
        failed = read_row(line, inputs, *x + (size_t)*rows * (size_t)inputs, where, why, n);
        if (!failed) ++*rows;
    }
    SDL_free(text);
    if (!failed && !*rows) {
        snprintf(why, n, "There are no rows in %s", lab_source_file_name(path));
        failed = -1;
    }
    if (failed) free(*x);
    if (failed) *x = NULL;
    return failed;
}
