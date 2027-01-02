/* record.c — all that is known of a run, as JSON. */
#include "record.h"

#include "json.h"
#include "platform.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COUNT(a) (sizeof(a) / sizeof(a)[0])
#define VALUE_DEPTH 2 /* a value of a run in the list of them */

struct lab_record {
    SDL_AtomicInt uses;
    lab_way way;
    char *model, *version; /* whole (round 5d: char[LAB_NAME_SIZE] each); "": none was chosen; NULL: no memory */
    char *input;   /* these are values in JSON, */
    char *options; /* and this one more of its keys, at its depth */
    char *messages;
    char *line, *error;
    lab_result result;
};

static char *copy_of(const char *text) {
    size_t n = strlen(text) + 1;
    char *copy = malloc(n);
    if (copy) memcpy(copy, text, n);
    return copy;
}

/* its text, to free; NULL: no memory */
static char *finish(lab_json *j) {
    if (!j->out.is_broken && j->out.s) return j->out.s;
    lab_text_free(&j->out);
    return NULL;
}

/* ------------------------------------------------------------- its options */

static int is_number_option(const char *key) {
    static const char *const all[] = {"--length", "--temperature", "--top-k",  "--top-p",  "--repetition-penalty",
                                      "--steps",  "--guidance",    "--seed",   "--count",  "--context",
                                      "--sample", "--limit",       "--noise",  "--batch",  "--window",
                                      "--stride", "--horizon",     "sample",   "--from",   "--chars",
                                      "--layer",  "--head",        "--unit",   "--pos",    "--repeats", "--k"};
    size_t i;
    for (i = 0; i < COUNT(all); i++)
        if (!strcmp(key, all[i])) return 1;
    return 0;
}

static int is_whole(const char *text) { return *text && strspn(text, "0123456789") == strlen(text); }

/* The argument at i is an option: whether its value follows it. (Several options of training may be of one part.) */
static int has_value(const lab_command *c, size_t i) {
    return i + 1 < c->count && c->parts[i + 1] == c->parts[i] && strncmp(c->args[i + 1], "--", 2);
}

/* So many arguments that belong to it are its values: of a target there are as many as the model answers. */
static size_t count_values(const lab_command *c, size_t i) {
    size_t n = 0;
    if (strcmp(c->args[i], "--target")) return (size_t)has_value(c, i);
    while (i + n + 1 < c->count && c->parts[i + n + 1] == c->parts[i]) n++;
    return n;
}

/* It is no option, but another model that is compared. (These come first.) */
static int is_model(const lab_command *c, size_t i) {
    return i < c->count && c->parts[i] >= LAB_PART_OPTION && c->args[i][0] != '-' && strcmp(c->args[i], "sample") &&
           (!i || is_model(c, i - 1));
}

/* the first option from i on; c->count: there is none */
static size_t next_option(const lab_command *c, size_t i) {
    while (i < c->count && (c->parts[i] == LAB_PART_GIVEN || is_model(c, i))) i++;
    return i;
}

static size_t after_option(const lab_command *c, size_t i) { return next_option(c, i + 1 + count_values(c, i)); }

static void write_value(lab_json *j, const lab_command *c, size_t i, int is_training) {
    size_t k, n = count_values(c, i);
    const int is_target = !strcmp(c->args[i], "--target");
    if (!n) lab_json_bool(j, 1);
    else if (is_target) {
        if (n > 1) lab_json_open(j, '[');
        for (k = 1; k <= n; k++) lab_json_number(j, c->args[i + k]);
        if (n > 1) lab_json_close(j, ']');
    } else if (is_training) lab_json_number(j, c->args[i + 1]);
    else if (is_number_option(c->args[i]) && (strcmp(c->args[i], "--context") || is_whole(c->args[i + 1])))
        lab_json_number(j, c->args[i + 1]); /* (round 6d: --context NAME is a collection) */
    else lab_json_string(j, c->args[i + 1]);
}

/* the option at i; when it is given several times, all its values in a list where the first one is */
static void write_option(lab_json *j, const lab_command *c, size_t i, int is_training) {
    size_t k, count = 0;
    for (k = next_option(c, 0); k < i; k = after_option(c, k))
        if (!strcmp(c->args[k], c->args[i])) return;
    for (k = i; k < c->count; k = after_option(c, k)) count += !strcmp(c->args[k], c->args[i]);
    lab_json_key(j, c->args[i] + strspn(c->args[i], "-"));
    if (count > 1) lab_json_open(j, '[');
    for (k = i; k < c->count; k = after_option(c, k))
        if (!strcmp(c->args[k], c->args[i])) write_value(j, c, k, is_training);
    if (count > 1) lab_json_close(j, ']');
}

/* The step of training that a pass is shown with has options of the library's, which are not known here. */
static int is_of_training(const lab_running *r, const char *key) {
    static const char *const others[] = {"--out", "-o", "--data", "--at", "--image", "--device", "--gpu-driver",
                                         "--cpu-kernels"};
    size_t i;
    for (i = 0; i < COUNT(others); i++)
        if (!strcmp(key, others[i])) return 0;
    return lab_way_takes_sample(r->way);
}

/* The seed has a place of its own, and what is compared a name that the program has none for. */
static char *read_options(const lab_running *r) {
    const lab_command *c = &r->base.command;
    lab_json j;
    size_t i;
    lab_json_begin_value(&j, VALUE_DEPTH);
    j.is_value = 0;
    j.has_one = 1; /* (the ones before it) */
    lab_text_add(&j.out, "", 0);
    if (r->way == LAB_WAY_COMPARE && is_model(c, 0)) {
        lab_json_key(&j, "models");
        lab_json_open(&j, '[');
        for (i = 0; is_model(c, i); i++) lab_json_string(&j, c->args[i]);
        lab_json_close(&j, ']');
    }
    for (i = next_option(c, 0); i < c->count; i = after_option(c, i))
        if (strcmp(c->args[i], "--seed")) write_option(&j, c, i, is_of_training(r, c->args[i]));
    return finish(&j);
}

/* --------------------------------------------------------------- its input */

static const char *value_of(const lab_command *c, const char *option) {
    size_t at = lab_command_find(c, option);
    return at < c->count && has_value(c, at) ? c->args[at + 1] : NULL;
}

/* the text, without its escapes */
static void write_text(lab_json *j, const char *text) {
    char *own = copy_of(text);
    if (own) {
        lab_text_unescape(own);
        lab_json_string(j, own);
    } else j->out.is_broken = 1;
    free(own);
}

static char *read_input(const lab_running *r) {
    const lab_command *c = &r->base.command;
    const char *given = NULL, *file = NULL;
    const int has_numbers = r->way == LAB_WAY_NUMBERS || lab_way_takes_sample(r->way);
    int is_list = 0;
    lab_json j;
    size_t i;
    lab_json_begin_value(&j, VALUE_DEPTH);
    for (i = 0; i < c->count; i++) {
        if (c->parts[i] != LAB_PART_GIVEN) continue;
        given = c->args[i];
        if (!has_numbers || r->base.traits.is_sequence) continue;
        if (!is_list) lab_json_open(&j, '[');
        is_list = 1;
        lab_json_number(&j, given);
    }
    if (r->way == LAB_WAY_IMAGE) file = value_of(c, "--image");
    if (r->way == LAB_WAY_ROWS) file = value_of(c, "--rows");
    if (r->way == LAB_WAY_SAMPLE || r->way == LAB_WAY_FILE) file = value_of(c, "--data");
    if (lab_way_looks(r->way) && !given) file = value_of(c, "--data");
    if (r->way == LAB_WAY_TEST) file = given;
    if (is_list) lab_json_close(&j, ']');
    else if (r->way == LAB_WAY_WRITE || r->way == LAB_WAY_DRAW || (lab_way_looks(r->way) && given))
        write_text(&j, given ? given : "");
    else if (file) lab_json_string(&j, file);
    else lab_json_null(&j);
    return finish(&j);
}

/* -------------------------------------------------------------- the record */

lab_record *lab_record_new(const lab_running *r, const char *line) {
    lab_record *k = calloc(1, sizeof *k);
    char *label;
    if (!k) return NULL;
    SDL_SetAtomicInt(&k->uses, 1);
    k->way = r->way;
    k->model = copy_of(lab_or_none(r->base.model));
    label = k->model && !r->base.is_local ? strchr(k->model, '@') : NULL;
    if (label) *label++ = '\0';
    k->version = copy_of(label ? label : "");
    k->line = copy_of(line);
    k->input = read_input(r);
    k->options = read_options(r);
    if (k->model && k->version && k->line && k->input && k->options) return k;
    lab_record_free(k);
    return NULL;
}

lab_record *lab_record_share(lab_record *k) {
    SDL_AddAtomicInt(&k->uses, 1);
    return k;
}

void lab_record_free(lab_record *k) {
    if (!k || !SDL_AtomicDecRef(&k->uses)) return;
    lab_result_clear(&k->result);
    free(k->input);
    free(k->options);
    free(k->messages);
    free(k->line);
    free(k->model);
    free(k->version);
    free(k->error);
    free(k);
}

void lab_record_hear(lab_record *k, const char *said, const char *messages) {
    free(k->input);
    free(k->messages);
    k->input = copy_of(said);
    k->messages = copy_of(messages);
}

void lab_record_end(lab_record *k, const char *error, lab_result *r) {
    k->result = *r;
    memset(r, 0, sizeof *r);
    k->error = error ? copy_of(error) : NULL;
}

int lab_record_has_images(const lab_record *k) { return k->result.are_images && k->result.file_count > 0; }

/* -------------------------------------------------------------- its output */

/* a cell of a table that ends at a comma or with its line; *p goes behind it. To free. */
static char *read_cell(const char **p) {
    lab_text cell = {0};
    int is_quoted = **p == '"';
    lab_text_add(&cell, "", 0);
    if (is_quoted) ++*p;
    while (**p) {
        if (is_quoted && **p == '"') {
            if ((*p)[1] != '"') {
                is_quoted = 0;
                ++*p;
                continue;
            }
            ++*p;
        } else if (!is_quoted && strchr(",\r\n", **p)) break;
        lab_text_add(&cell, (*p)++, 1);
    }
    if (**p == ',') ++*p;
    return cell.s;
}

/* a line of cells, to free; *count: how many */
static char **read_line(const char **p, size_t *count) {
    char **all = NULL;
    *count = 0;
    while (**p && !strchr("\r\n", **p)) {
        char **more = realloc(all, (*count + 1) * sizeof *more), *cell = more ? read_cell(p) : NULL;
        if (more) all = more;
        if (!cell) break;
        all[(*count)++] = cell;
    }
    *p += strspn(*p, "\r\n");
    return all;
}

static void line_free(char **all, size_t count) {
    while (count) free(all[--count]);
    free(all);
}

/* the rows of a table, each with the names of its columns */
static void write_table(lab_json *j, const char *table) {
    const char *p = table;
    size_t columns, i;
    char **names = read_line(&p, &columns);
    lab_json_open(j, '[');
    while (*p && columns) {
        lab_json_open(j, '{');
        for (i = 0; i < columns; i++) {
            char *cell = read_cell(&p);
            lab_json_key(j, names[i]);
            lab_json_number(j, cell ? cell : "");
            free(cell);
        }
        p += strspn(p, "\r\n");
        lab_json_close(j, '}');
    }
    lab_json_close(j, ']');
    line_free(names, columns);
}

/* its name, whole, or its number in *number */
static const char *name_class(const lab_result *r, int k, char number[24]) {
    if (r->class_names) return r->class_names[k].name;
    snprintf(number, 24, "%d", k + 1);
    return number;
}

/* how often a class was taken for which: a row for each class */
static void write_classes(lab_json *j, const lab_result *r) {
    char number[24], count[24];
    int row, column;
    lab_json_key(j, "Classes");
    lab_json_open(j, '[');
    for (row = 0; row < r->classes; row++) {
        lab_json_open(j, '{');
        lab_json_key(j, "Class");
        lab_json_string(j, name_class(r, row, number));
        for (column = 0; column < r->classes; column++) {
            snprintf(count, sizeof count, "%lld", r->confusion[row * r->classes + column]);
            lab_json_key(j, name_class(r, column, number));
            lab_json_number(j, count);
        }
        lab_json_close(j, '}');
    }
    lab_json_close(j, ']');
}

/* the figures of a test, as the one row that they are */
static void write_figures(lab_json *j, const lab_result *r) {
    size_t i;
    lab_json_open(j, '[');
    lab_json_open(j, '{');
    for (i = 0; i < r->number_count; i++) {
        lab_json_key(j, r->numbers[i].name);
        lab_json_number(j, r->numbers[i].value);
    }
    if (r->confusion) write_classes(j, r);
    lab_json_close(j, '}');
    lab_json_close(j, ']');
}

static void write_output(lab_json *j, const lab_record *k, char *const *images) {
    const lab_result *r = &k->result;
    const char *table = r->table ? r->table : k->way == LAB_WAY_FILE ? r->text : NULL;
    size_t i;
    if (k->messages) lab_json_raw(j, k->messages);
    else if (images) {
        lab_json_open(j, '[');
        for (i = 0; i < r->file_count; i++) lab_json_string(j, images[i]);
        lab_json_close(j, ']');
    } else if (r->output) lab_json_raw(j, r->output);
    else if (table && *table) write_table(j, table);
    else if (r->number_count) write_figures(j, r);
    else if (r->text) lab_json_string(j, r->text);
    else lab_json_null(j);
}

static void write_record(lab_json *j, const lab_record *k, char *const *images) {
    const lab_result *r = &k->result;
    lab_json_open(j, '{');
    lab_json_key(j, "model");
    lab_json_string(j, k->model);
    lab_json_key(j, "version");
    if (k->version[0]) lab_json_string(j, k->version);
    else lab_json_null(j);
    lab_json_key(j, "mode");
    lab_json_string(j, lab_way_mode(k->way));
    lab_json_key(j, "input");
    if (r->given) lab_json_string(j, r->given);
    else lab_json_raw(j, k->input ? k->input : "null");
    if (*k->options) lab_text_add(&j->out, k->options, strlen(k->options));
    lab_json_key(j, "seed");
    lab_json_unsigned(j, r->seed);
    lab_json_key(j, "command");
    lab_json_string(j, k->line);
    lab_json_key(j, "output");
    write_output(j, k, images);
    if (r->is_stopped) {
        lab_json_key(j, "stopped");
        lab_json_bool(j, 1);
    }
    if (k->error) {
        lab_json_key(j, "error");
        lab_json_string(j, k->error);
    }
    lab_json_close(j, '}');
}

/* -------------------------------------------------------------- its images */

/* 1 = the file has these bytes, 0 = it is another one, -1 = there is none */
static int is_same(const char *path, const lab_written *image) {
    SDL_PathInfo info;
    size_t n = 0;
    void *bytes;
    int same;
    if (!SDL_GetPathInfo(path, &info)) return -1;
    if (info.type != SDL_PATHTYPE_FILE || info.size != image->size) return 0;
    bytes = SDL_LoadFile(path, &n);
    same = bytes && n == image->size && !memcmp(bytes, image->bytes, n);
    SDL_free(bytes);
    return same;
}

/* Write it into the folder, under its own name, or with a number behind that when another file has it. Returns its
 * path, to free; NULL = err says why not. */
static char *save_image(const lab_written *image, const char *folder, char **err) {
    const char *name = strrchr(image->path, '/'), *ending;
    size_t length = strlen(folder), room;
    int number;
    char *path;
#if defined(_WIN32)
    const char *other = strrchr(image->path, '\\');
    if (other && (!name || other > name)) name = other;
#endif
    name = name ? name + 1 : image->path;
    ending = strrchr(name, '.');
    if (!ending) ending = name + strlen(name);
    room = length + strlen(name) + 24;
    path = malloc(room);
    if (!path) {
        lab_say(err, "Out of memory");
        return NULL;
    }
    if (length && strchr("/\\", folder[length - 1])) length--;
    for (number = 1; number > 0; number++) { /* (until a name is free, or a file cannot be written) */
        char more[16] = "";
        int is_there;
        if (number > 1) snprintf(more, sizeof more, "-%d", number);
        snprintf(path, room, "%.*s/%.*s%s%s", (int)length, folder, (int)(ending - name), name, more, ending);
        lab_platform_clear_why();
        is_there = is_same(path, image);
        if (is_there > 0 || (is_there < 0 && SDL_SaveFile(path, image->bytes, image->size))) return path;
        if (is_there < 0) break;
    }
    lab_say(err, "%s cannot be written: %s", path, lab_platform_why());
    free(path);
    return NULL;
}

static void images_free(char **all, size_t count) {
    size_t i;
    for (i = 0; all && i < count; i++) free(all[i]);
    free(all);
}

/* their paths then, to free */
static char **save_images(const lab_record *k, const char *folder, char **err) {
    size_t i, count = k->result.file_count;
    char **all = calloc(count, sizeof *all);
    if (!all) lab_say(err, "Out of memory");
    for (i = 0; all && i < count; i++) {
        all[i] = save_image(&k->result.files[i], folder, err);
        if (all[i]) continue;
        images_free(all, count);
        return NULL;
    }
    return all;
}

/* ------------------------------------------------------------- all of them */

int lab_export_run(const lab_export *x, char **text, char **err) {
    lab_json j = {0};
    size_t i;
    int failed = 0;
    *text = NULL;
    if (x->text) lab_text_add(&j.out, x->text, strlen(x->text));
    else lab_json_open(&j, '[');
    for (i = 0; i < x->count && !failed && !x->text; i++) {
        const lab_record *k = x->all[i];
        char **images = NULL;
        if (lab_record_has_images(k)) {
            images = save_images(k, lab_or_none(x->folder), err);
            failed = !images;
        }
        if (!failed) write_record(&j, k, images);
        images_free(images, k->result.file_count);
    }
    if (!x->text) lab_json_close(&j, ']');
    if (!failed && j.out.is_broken) {
        lab_say(err, "Out of memory");
        failed = 1;
    }
    if (!failed && x->file && x->file[0]) {
        lab_text_add(&j.out, "\n", 1);
        lab_platform_clear_why();
        failed = !SDL_SaveFile(x->file, j.out.s, j.out.n);
        if (failed) lab_say(err, "%s cannot be written: %s", x->file, lab_platform_why());
    }
    if (failed) lab_text_free(&j.out);
    *text = j.out.s;
    return failed ? -1 : 0;
}

void lab_export_free(lab_export *x) {
    size_t i;
    if (!x) return;
    for (i = 0; i < x->count; i++) lab_record_free(x->all[i]);
    free(x->all);
    free(x->text);
    free(x->folder);
    free(x->file);
    free(x);
}
