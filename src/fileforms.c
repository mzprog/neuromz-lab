/* fileforms.c — the dialogs of `datasets upload`, `load FILE`, `import` and `pack` of the neuromz program. */
#include "fileforms.h"

#include "app.h"
#include "backend/name.h"
#include "backend/server.h"
#include "backend/text.h"
#include "ui.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BY_THE_FILE "By the file: CSV or .nmzd"

static int is_there(const char *path) { return SDL_GetPathInfo(path, NULL); }

/* a path as the user types it: a program's shell reads `~/` at its start */
static int is_file(const char *path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE;
}

/* -------------------------------------------------------------- all of them */

static void on_sending(const lab_sent *s, void *user) {
    const lab_form *f = user;
    const lab_fileform *x = f->user;
    lab_form_sending(user, s,
                     x->is_import ? "The server has the files, and imports the model…" : "The files are there…");
}

static void on_done(const char *error, const lab_chored *out, void *user) {
    lab_form *f = user;
    lab_fileform *x = f->user;
    const char *text = out->text ? out->text : "Done";
    char *all = NULL; /* (the server's words and the program's, whole: round 5c had 2400 bytes) */
    if (error) {
        lab_say(&all, "%s%s%s", error, out->text ? "\n" : "", out->text ? out->text : "");
        lab_form_end(f, all ? all : error);
        free(all);
        return;
    }
    lab_form_end(f, NULL);
    x->done(x->user, out, text);
}

static void start(lab_form *f, lab_chore *c) {
    lab_fileform *x = f->user;
    snprintf(c->project, sizeof c->project, "%s", x->project);
    free(x->written);
    x->written = NULL;
    if (!lab_copy_text(&x->written, c->path)) c->files.is_broken = 1;
    lab_backend_do_chore(x->app->backend, c, on_sending, on_done, f);
    lab_command_free(&c->files);
}

static void stop(lab_form *f) { lab_backend_stop_chore(f->app->backend); }

/* the file of the first field is there */
static int check_file(const lab_form *f, int may_be_folder, char **why) {
    const char *path = lab_form_value(f, 0);
    if (!*path) return -1;
    if (may_be_folder ? is_there(path) : is_file(path)) return 0;
    lab_say(why, "There is no such file");
    return -1;
}

/* ---------------------------------------------------------------- datasets */

enum { DATA_FORMAT = 0, DATA_IMAGES };

/* one that names a file, and no pattern or list */
static int is_plain(const char *text) { return *text && *text != '@' && !strpbrk(text, "*?["); }

static int check_datasets(lab_form *f, char **why) {
    lab_command all = {0};
    size_t i;
    int wrong = 0, first = -1;
    lab_sourcelist_read(&f->sources, &all);
    for (i = 0; i < all.count; i++) {
        if (!*all.args[i]) wrong = 1;
        else if (first < 0 && is_plain(all.args[i]) && !is_there(all.args[i])) first = (int)i;
    }
    lab_sourcelist_say(&f->sources, first, first < 0 ? "" : "There is no such file");
    wrong = wrong || first >= 0 || !all.count;
    lab_command_free(&all);
    (void)why;
    return wrong ? -1 : 0;
}

static void send_datasets(lab_form *f) {
    const char *format = lab_form_value(f, DATA_FORMAT);
    lab_chore c = {0};
    c.kind = LAB_CHORE_DATASETS;
    lab_sourcelist_read(&f->sources, &c.files);
    if (strcmp(format, BY_THE_FILE)) snprintf(c.format, sizeof c.format, "%s", format);
    c.with_images = lab_form_is_checked(f, DATA_IMAGES);
    start(f, &c);
}

static void fill_datasets(lab_form *f) {
    static const char *const formats[] = {BY_THE_FILE, "csv", "nmzd", "text", NULL};
    lab_form_say(f, "Each file becomes a dataset of the project, named after it. What the server has already is not "
                    "sent again.");
    lab_form_sources(f, "No files yet", "day1.csv, day*.csv, a folder, @LIST");
    lab_form_choice(f, formats);
    lab_form_checkbox(f, "Send the images that a CSV names, too");
}

/* ----------------------------------------------------------------- a model */

enum { MODEL_FILE = 0, MODEL_REPLACE };

static int check_model(lab_form *f, char **why) {
    char name[LAB_NAME_SIZE];
    if (check_file(f, 0, why)) return -1;
    lab_chore_model_name(lab_form_value(f, MODEL_FILE), 0, name, sizeof name);
    if (*name) lab_say(&f->hint, "It becomes the model %s", name);
    else lab_say(&f->hint, "Its name is none for a model: it gets one, as model-1a2b3c");
    return 0;
}

static void send_model(lab_form *f) {
    lab_chore c = {0};
    c.kind = LAB_CHORE_MODEL;
    lab_command_add(&c.files, lab_form_value(f, MODEL_FILE), 0);
    c.overwrite = lab_form_is_checked(f, MODEL_REPLACE);
    start(f, &c);
}

static void fill_model(lab_form *f) {
    lab_form_say(f, "Sends a model file to the server, as the model that is named after it.");
    lab_form_file(f, "File, as xor.nmz", "", LAB_FORM_READS);
    lab_form_checkbox(f, "Replace the model of this name if it is there");
}

/* --------------------------------------------------------------- an import */

enum { IMPORT_FROM = 0, IMPORT_NAME, IMPORT_REPLACE };

static int check_import(lab_form *f, char **why) {
    const char *name = lab_form_value(f, IMPORT_NAME);
    char own[LAB_NAME_SIZE];
    if (*name && lab_name_problem(name, why)) return -1;
    if (check_file(f, 1, why)) return -1;
    lab_chore_model_name(lab_form_value(f, IMPORT_FROM), 1, own, sizeof own);
    if (!*name && *own) lab_say(&f->hint, "It becomes the model %s", own);
    return 0;
}

static void import_there(lab_form *f) {
    lab_chore c = {0};
    c.kind = LAB_CHORE_IMPORT;
    lab_command_add(&c.files, lab_form_value(f, IMPORT_FROM), 0);
    c.name = lab_form_value(f, IMPORT_NAME);
    c.overwrite = lab_form_is_checked(f, IMPORT_REPLACE);
    start(f, &c);
}

#define IMPORT_TEXT "A model made elsewhere: the folder of its checkpoint, or its file with the weights " \
                    "(.safetensors, .gguf, .bin, .onnx) with config.json beside it."

static void fill_import(lab_form *f) {
    lab_form_say(f, IMPORT_TEXT);
    lab_form_file(f, "File or folder", "", LAB_FORM_READS_ANY);
    lab_form_input(f, "Name (after the file, when it is empty)", "");
    lab_form_checkbox(f, "Replace the model of this name if it is there");
}

/* ------------------------------------------------------ files written here */

/* The file in the second field, or when it is empty the one beside the first: with another ending. Whole, to free;
 * NULL: there is no memory for it. */
static char *target_of(const lab_form *f, const char *ending) {
    char *path = NULL, *out = NULL;
    size_t end;
    const char *dot, *name;
    if (*lab_form_value(f, 1)) return lab_say(&out, "%s", lab_form_value(f, 1)) ? NULL : out;
    if (lab_say(&path, "%s", lab_form_value(f, 0))) return NULL;
    end = strlen(path);
    while (end > 1 && (path[end - 1] == '/' || path[end - 1] == '\\')) path[--end] = '\0';
    name = strrchr(path, '/') ? strrchr(path, '/') : path;
    dot = is_file(path) ? strrchr(name, '.') : NULL;
    if (dot) end = (size_t)(dot - path);
    path[end] = '\0';
    if (lab_say(&out, "%s%s", path, ending)) out = NULL;
    free(path);
    return out;
}

static int check_target(lab_form *f, const char *ending, size_t replace, char **why) {
    char *path = target_of(f, ending);
    SDL_PathInfo info;
    if (!path) {
        lab_say(why, "Out of memory");
        return -1;
    }
    if (SDL_GetPathInfo(path, &info)) {
        if (info.type != SDL_PATHTYPE_FILE) lab_say(why, "%s is a folder", path);
        else if (!lab_form_is_checked(f, replace)) lab_say(why, "%s is there already", path);
    }
    if (!lab_or_none(*why)[0]) lab_say(&f->hint, "It is written to %s", path);
    free(path);
    return lab_or_none(*why)[0] ? -1 : 0;
}

enum { HERE_FROM = 0, HERE_TO, HERE_REPLACE };

static int check_import_here(lab_form *f, char **why) {
    return check_file(f, 1, why) || check_target(f, ".nmz", HERE_REPLACE, why) ? -1 : 0;
}

static void import_here(lab_form *f) {
    lab_chore c = {0};
    c.kind = LAB_CHORE_IMPORT;
    c.is_local = 1;
    lab_command_add(&c.files, lab_form_value(f, HERE_FROM), 0);
    c.path = target_of(f, ".nmz");
    if (!c.path) c.files.is_broken = 1;
    c.overwrite = lab_form_is_checked(f, HERE_REPLACE);
    start(f, &c);
    free((void *)c.path);
}

static void fill_import_here(lab_form *f) {
    lab_form_say(f, IMPORT_TEXT);
    lab_form_file(f, "File or folder", "", LAB_FORM_READS_ANY);
    lab_form_file(f, "Save to (or else beside it)", "", LAB_FORM_SAVES);
    lab_form_checkbox(f, "Replace the file if it is there");
}

enum { PACK_FROM = 0, PACK_TO, PACK_HEADER, PACK_DELIMITER, PACK_WIDE, PACK_REPLACE };

#define HEADER_AUTO "First line: as it looks"
#define HEADER_YES "First line: the names of the columns"
#define HEADER_NO "First line: a row"

static int check_pack(lab_form *f, char **why) {
    const char *delimiter = lab_form_value(f, PACK_DELIMITER);
    if (strlen(delimiter) > 1 && strcmp(delimiter, "\\t")) {
        lab_say(why, "The delimiter is one character, or \\t");
        return -1;
    }
    return check_file(f, 0, why) || check_target(f, ".nmzd", PACK_REPLACE, why) ? -1 : 0;
}

static void pack(lab_form *f) {
    const char *header = lab_form_value(f, PACK_HEADER);
    lab_chore c = {0};
    c.kind = LAB_CHORE_PACK;
    lab_command_add(&c.files, lab_form_value(f, PACK_FROM), 0);
    c.path = target_of(f, ".nmzd");
    if (!c.path) c.files.is_broken = 1;
    c.header = !strcmp(header, HEADER_YES) ? 1 : !strcmp(header, HEADER_NO) ? 0 : -1;
    snprintf(c.delimiter, sizeof c.delimiter, "%s", lab_form_value(f, PACK_DELIMITER));
    c.wide = lab_form_value(f, PACK_WIDE);
    c.overwrite = lab_form_is_checked(f, PACK_REPLACE);
    start(f, &c);
    free((void *)c.path);
}

static void fill_pack(lab_form *f) {
    static const char *const headers[] = {HEADER_AUTO, HEADER_YES, HEADER_NO, NULL};
    lab_form_say(f, "A .nmzd holds the numbers of a CSV in binary: it is read faster, and is smaller than long "
                    "decimals.");
    lab_form_file(f, "CSV file", "", LAB_FORM_READS);
    lab_form_file(f, "Save to (or else beside it)", "", LAB_FORM_SAVES);
    lab_form_choice(f, headers);
    lab_form_input(f, "Delimiter (as it looks, when it is empty)", "");
    lab_form_input(f, "Columns to keep as float64: names, auto, digits", "");
    lab_form_checkbox(f, "Replace the file if it is there");
}

/* --------------------------------------------- (round 6d) a collection's files */

enum { COLLECT_CHUNK = 0, COLLECT_OVERLAP };

/* a count of tokens as it is typed: "" the settings', else a whole number (-1: it is not one) */
static long long tokens_of(const char *text) {
    char *end;
    long long n;
    if (!*text) return 0;
    if (strspn(text, "0123456789") != strlen(text)) return -1;
    n = SDL_strtoll(text, &end, 10);
    return n < 1 ? -1 : n;
}

static int check_collect(lab_form *f, char **why) {
    if (check_datasets(f, why)) return -1;
    if (tokens_of(lab_form_value(f, COLLECT_CHUNK)) < 0 || tokens_of(lab_form_value(f, COLLECT_OVERLAP)) < 0) {
        lab_say(why, "The length of a chunk and the overlap are whole numbers of tokens, 1 or more");
        return -1;
    }
    return 0;
}

static void on_collecting(const lab_sent *s, void *user) {
    lab_form_sending(user, s, "The files are there: the server cuts them into chunks…");
}

static void collect(lab_form *f) {
    lab_fileform *x = f->user;
    lab_chore c = {0};
    c.kind = LAB_CHORE_COLLECT;
    lab_sourcelist_read(&f->sources, &c.files);
    c.name = lab_or_none(x->collection);
    c.is_local = x->is_local;
    c.model = x->model;
    c.chunk = tokens_of(lab_form_value(f, COLLECT_CHUNK));
    c.overlap = tokens_of(lab_form_value(f, COLLECT_OVERLAP));
    snprintf(c.project, sizeof c.project, "%s", x->project);
    free(x->written);
    x->written = NULL;
    lab_backend_do_chore(x->app->backend, &c, on_collecting, on_done, f);
    lab_command_free(&c.files);
}

void lab_fileform_collect(lab_fileform *x, const char *word, const char *name, int is_local, const char *model) {
    static const lab_form_kind kind = {"Add files", "Add", "Adding…", check_collect, collect, stop};
    lab_form *f = &x->app->form;
    char *text = NULL;
    free(x->collection);
    free(x->collection_name);
    free(x->model);
    x->collection = x->collection_name = x->model = NULL;
    lab_copy_text(&x->collection, word);
    lab_copy_text(&x->collection_name, name);
    if (model) lab_copy_text(&x->model, model);
    x->is_local = is_local;
    x->is_import = 0;
    lab_form_begin(f, x->app, &kind, x);
    lab_say(&text, "Each file (a text, UTF-8) is cut into chunks, which end at a sentence or a line where they can; "
                   "each becomes an item of %s, with the file and the place it came from.%s", name,
            is_local ? "" : " The server does that in a job of its own: it goes on when this dialog is closed.");
    lab_form_say(f, lab_or_none(text));
    free(text);
    lab_form_sources(f, "No files yet", "notes.txt, docs/*.md, a folder, @LIST");
    lab_form_say(f, is_local ? "The tokens in a chunk, and those that two chunks share (none: client.conf's "
                               "collections.chunk_tokens and collections.chunk_overlap):"
                             : "The tokens in a chunk, and those that two chunks share (none: the server's settings "
                               "collections.chunk_tokens and collections.chunk_overlap):");
    lab_form_input(f, "Tokens in a chunk", "");
    lab_form_input(f, "Tokens two chunks share", "");
    lab_form_show(f);
}

/* ------------------------------------------------------------- opening one */

void lab_fileform_free(lab_fileform *x) {
    free(x->written);
    free(x->collection);
    free(x->collection_name);
    free(x->model);
    x->written = x->collection = x->collection_name = x->model = NULL;
}

void lab_fileform_open(lab_fileform *x, lab_fileform_kind kind) {
    static const struct {
        lab_form_kind kind;
        void (*fill)(lab_form *f);
    } forms[LAB_FILEFORM_COUNT] = {
        [LAB_FILEFORM_DATASETS] = {{"Upload datasets", "Upload", "Uploading…", check_datasets, send_datasets, stop},
                                   fill_datasets},
        [LAB_FILEFORM_MODEL] = {{"Upload a model", "Upload", "Uploading…", check_model, send_model, stop}, fill_model},
        [LAB_FILEFORM_IMPORT] = {{"Import a model", "Import", "Importing…", check_import, import_there, stop},
                                 fill_import},
        [LAB_FILEFORM_IMPORT_HERE] = {{"Import a model", "Import", "Importing…", check_import_here, import_here, NULL},
                                      fill_import_here},
        [LAB_FILEFORM_PACK] = {{"Convert a CSV to .nmzd", "Convert", "Converting…", check_pack, pack, NULL}, fill_pack},
    };
    lab_form *f = &x->app->form;
    x->is_import = kind == LAB_FILEFORM_IMPORT;
    lab_form_begin(f, x->app, &forms[kind].kind, x);
    forms[kind].fill(f);
    lab_form_show(f);
}
