/* results.c — what came of the runs of a model. A text, numbers, images and figures show as such; all of a text can be
 * selected and copied. */
#include "results.h"

#include "app.h"
#include "backend/backend.h"
#include "backend/config.h"
#include "format.h"
#include "ui.h"

#include <SDL3/SDL.h>

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MOST_IMAGES 60    /* of one run, that show */
#define MOST_FIGURES 40   /* the text has all */
#define SMALL_IMAGE 160   /* one with fewer pixels is shown so large, each pixel a square */
#define LARGE_IMAGE 320
#define LINE_HEIGHT 20    /* of a text */
#define LEAST_LINES 1
#define MOST_LINES 14
#define LINE_LENGTH 80    /* of one that has to wrap, about */
#define CELL 9            /* the least width of a column in the table of the classes: one widens to its longest name */

static const nodis_theme *theme_of(const lab_results *r) { return nodis_window_theme(r->app->win); }

char *lab_clean_text(const char *text) {
    size_t left = strlen(text);
    char *copy = malloc(3 * left + 1), *out = copy;
    const char *p = text;
    if (!copy) return NULL;
    while (left) {
        const char *before = p;
        Uint32 c = SDL_StepUTF8(&p, &left);
        if (c != SDL_INVALID_UNICODE_CODEPOINT || !strncmp(before, "\xef\xbf\xbd", 3)) {
            memcpy(out, before, (size_t)(p - before));
            out += p - before;
        } else {
            memcpy(out, "\xef\xbf\xbd", 3);
            out += 3;
        }
        if (!c) break;
    }
    *out = '\0';
    return copy;
}

/* ------------------------------------------------------------- one of them */

static void outcome_free(lab_outcome *o) {
    nodis_node_free(o->card.panel);
    lab_text_free(&o->written);
    lab_record_free(o->record);
    free(o->images);
    free(o->places);
    free(o);
}

/* Without any, their title goes, too. */
static void show_head(lab_results *r) {
    size_t i;
    int is_busy = 0;
    for (i = 0; i < r->count; i++) is_busy |= r->all[i]->busy != NULL;
    lab_place(r->view, r->head, r->list, r->count > 0);
    lab_enable(r->remove, r->count > (size_t)is_busy);
    lab_enable(r->copy, r->count > (size_t)is_busy && !r->is_exporting);
    lab_enable(r->save, r->count > (size_t)is_busy && !r->is_exporting);
}

static void take_out(lab_results *r, lab_outcome *o) {
    size_t i = 0;
    while (r->all[i] != o) i++;
    memmove(r->all + i, r->all + i + 1, (--r->count - i) * sizeof *r->all);
    outcome_free(o);
    show_head(r);
}

static void on_remove(nodis_event *ev, void *user) {
    lab_outcome *o = user;
    (void)ev;
    take_out(o->list, o);
}

static void on_clear(nodis_event *ev, void *user) {
    lab_results *r = user;
    size_t i;
    (void)ev;
    for (i = r->count; i-- > 0;)
        if (!r->all[i]->busy) take_out(r, r->all[i]);
}

/* ------------------------------------------------------- copy and export */

static void end_export(lab_results *r) {
    lab_export_free(r->export);
    r->export = NULL;
    r->is_exporting = 0;
    show_head(r);
}

static void on_exported(const char *error, const char *text, void *user) {
    lab_results *r = user;
    end_export(r);
    if (error) r->told(error, 1, r->user);
    else if (!r->is_copy) r->told(lab_or_none(r->saved), 0, r->user);
    else if (SDL_SetClipboardText(text)) r->told(lab_or_none(r->saved), 0, r->user);
    else r->told(LAB_NO_CLIPBOARD, 1, r->user);
}

/* It has its places: write it. */
static void write_export(lab_results *r) {
    lab_export *x = r->export;
    const char *what = x->count == 1 ? "The result is" : "The results are";
    if (!r->is_copy) lab_say(&r->saved, "%s in %s", what, lab_or_none(x->file));
    else if (x->folder && x->folder[0]) lab_say(&r->saved, "%s copied; the images are in %s", what, x->folder);
    else lab_say(&r->saved, "%s copied", what);
    r->export = NULL;
    lab_backend_export(r->app->backend, x, on_exported, r);
}

static void refuse_export(lab_results *r, nodis_status status) {
    end_export(r);
    if (status != NODIS_OK) r->told(lab_no_file_dialog(), 1, r->user);
}

static void on_folder(nodis_window *win, nodis_status status, const char *const *paths, size_t count, void *user) {
    lab_results *r = user;
    (void)win;
    if (status != NODIS_OK || !count) {
        refuse_export(r, status);
        return;
    }
    if (lab_say(&r->export->folder, "%s", paths[0])) { /* (whole) */
        end_export(r);
        r->told("Out of memory", 1, r->user);
        return;
    }
    write_export(r);
}

/* the folder of a file; it is "/" for one that is right under that. 0 = ok; -1 = no memory */
static int folder_of(const char *path, char **out) {
    const char *slash = strrchr(path, '/');
#if defined(_WIN32)
    const char *other = strrchr(path, '\\');
    if (other && (!slash || other > slash)) slash = other;
#endif
    return lab_say(out, "%.*s", slash ? (int)(slash - path) + (slash == path) : 1, slash ? path : ".");
}

static void on_file(nodis_window *win, nodis_status status, const char *const *paths, size_t count, void *user) {
    lab_results *r = user;
    lab_export *x = r->export;
    size_t n;
    (void)win;
    if (status != NODIS_OK || !count) {
        refuse_export(r, status);
        return;
    }
    n = strlen(paths[0]);
    if (lab_say(&x->file, "%s%s", paths[0], n > 5 && !SDL_strcasecmp(paths[0] + n - 5, ".json") ? "" : ".json") ||
        folder_of(x->file, &x->folder)) { /* (whole) */
        end_export(r);
        r->told("Out of memory", 1, r->user);
        return;
    }
    write_export(r);
}

/* All that are over, or only this one. The images need a folder, which the user chooses. */
static void start_export(lab_results *r, lab_outcome *only, int is_copy) {
    static const nodis_file_filter filter = {"JSON", "json"};
    lab_export *x;
    size_t i;
    int has_images = 0;
    if (r->is_exporting) return;
    x = calloc(1, sizeof *x);
    if (x) x->all = calloc(r->count, sizeof *x->all);
    if (!x || !x->all) {
        free(x);
        r->told("Out of memory", 1, r->user);
        return;
    }
    for (i = 0; i < r->count; i++) {
        if (r->all[i]->busy || (only && r->all[i] != only)) continue;
        x->all[x->count++] = lab_record_share(r->all[i]->record);
        has_images |= lab_record_has_images(r->all[i]->record);
    }
    r->export = x;
    r->is_copy = is_copy;
    r->is_exporting = 1;
    show_head(r);
    if (!is_copy) lab_check(nodis_window_save_file(r->app->win, &filter, 1, "results.json", on_file, r));
    else if (has_images) lab_check(nodis_window_open_folder(r->app->win, NULL, on_folder, r));
    else write_export(r);
}

static void on_copy(nodis_event *ev, void *user) {
    lab_outcome *o = user;
    (void)ev;
    start_export(o->list, o, 1);
}

static void on_copy_all(nodis_event *ev, void *user) {
    (void)ev;
    start_export(user, NULL, 1);
}

static void on_save(nodis_event *ev, void *user) {
    (void)ev;
    start_export(user, NULL, 0);
}

/* ----------------------------------------------------------------- a text */

/* so high that a text fits, or scrolls */
static void fit_height(nodis_node *view, const lab_text *text) {
    const char *p = lab_text_of(text);
    size_t lines = text->n < MOST_LINES * LINE_LENGTH ? 0 : MOST_LINES; /* (so much is as many lines at least) */
    while (*p && lines < MOST_LINES) {
        size_t n = strcspn(p, "\n");
        lines += 1 + n / LINE_LENGTH;
        p += n + (p[n] == '\n');
    }
    if (lines < LEAST_LINES) lines = LEAST_LINES;
    if (lines > MOST_LINES) lines = MOST_LINES;
    lab_num(view, "height", (double)lines * LINE_HEIGHT + 18);
}

/* (in the colour of the view's text) */
static void append(nodis_node *view, const char *text) {
    static const nodis_color its_own = {0};
    lab_check(nodis_textview_append(view, text, its_own));
}

void lab_write_piece(nodis_node *view, const lab_text *all, const char *piece) {
    append(view, piece);
    fit_height(view, all);
}

/* (Whether a byte is none of a character is sure only now: then the text is written again without it.) */
void lab_end_writing(nodis_node *view, const lab_text *all) {
    char *clean = lab_clean_text(lab_text_of(all));
    if (!clean) lab_check(NODIS_ERR_NOMEM);
    else if (strcmp(clean, lab_text_of(all))) lab_check(nodis_textview_set_text(view, clean));
    if (all->n && all->s[all->n - 1] != '\n') append(view, "\n");
    free(clean);
}

/* what the model writes goes on so */
static void write_on(lab_outcome *o, const char *piece) {
    if (!o->text) o->text = lab_node(o->card.body, "textview");
    lab_text_add(&o->written, piece, strlen(piece));
    lab_write_piece(o->text, &o->written, piece);
}

/* All that it has written is there. The last pieces may not have come before; and what a server writes in the end is
 * all of its text, which can be another one than its pieces. */
static void end_text(lab_outcome *o, const char *text) {
    size_t n = o->written.n;
    if (n && strncmp(text, lab_text_of(&o->written), n)) {
        lab_text_free(&o->written);
        lab_check(nodis_textview_clear(o->text));
        n = 0;
    }
    if (!o->text) { /* (it comes all at once: it shows from its start) */
        o->text = lab_node(o->card.body, "textview");
        lab_check(nodis_node_set_bool(o->text, "follow", 0));
    }
    if (text[n]) write_on(o, text + n);
}

lab_outcome *lab_results_begin(lab_results *r, const char *title, const char *command, lab_record *record) {
    const nodis_theme *t = theme_of(r);
    lab_outcome *o = calloc(1, sizeof *o), **all = realloc(r->all, (r->count + 1) * sizeof *all);
    if (all) r->all = all;
    if (!o || !all || !record) {
        lab_record_free(record);
        free(o);
        return NULL;
    }
    memmove(all + 1, all, r->count++ * sizeof *all);
    all[0] = o;
    o->list = r;
    o->record = record;
    o->since = SDL_GetTicks();
    lab_card_build(&o->card, title, t);
    lab_num(o->card.panel, "grow", 0);
    lab_num(o->card.head, "gap", t->spacing[2]);
    lab_num(lab_wrap(o->card.title), "grow", 1);
    lab_num(o->card.title, "min_width", 0);
    o->time = lab_muted(o->card.head, "", t);
    lab_wrap(lab_muted(o->card.body, command, t));
    o->busy = lab_node(o->card.body, "spinner");
    lab_str(o->busy, "text", "Starting");
    lab_place(r->list, o->card.panel, nodis_node_first_child(r->list), 1);
    if ((long long)r->count > lab_config_lab_number("most_results", LAB_MOST_RESULTS) && !r->all[r->count - 1]->busy)
        take_out(r, r->all[r->count - 1]);
    show_head(r);
    return o;
}

/* "writing" with a capital */
static void show_phase(lab_outcome *o, const char *phase) {
    char *text = NULL; /* (whole: round 5c had 120 bytes, which cut the layer's words) */
    if (lab_say(&text, "%s", phase) || !*text) {
        free(text);
        return;
    }
    if (*text >= 'a' && *text <= 'z') *text = (char)(*text - 'a' + 'A');
    lab_str(o->busy, "text", text);
    free(text);
}

void lab_outcome_go_on(lab_outcome *o, const char *phase, const char *more) {
    show_phase(o, phase);
    if (*more) write_on(o, more);
}

/* -------------------------------------------------------------- its images */

/* the size of a PNG; 0: it is none */
static int read_size(const char *path, int *width, int *height) {
    unsigned char b[24];
    SDL_IOStream *file = SDL_IOFromFile(path, "rb");
    size_t n = file ? SDL_ReadIO(file, b, sizeof b) : 0;
    if (file) SDL_CloseIO(file);
    if (n < sizeof b || memcmp(b + 1, "PNG", 3)) return 0;
    if (b[16] || b[20]) return 0; /* (the library reads none so large) */
    *width = b[17] << 16 | b[18] << 8 | b[19];
    *height = b[21] << 16 | b[22] << 8 | b[23];
    return *width > 0 && *height > 0;
}

static void load_images(lab_outcome *o) {
    size_t i;
    for (i = 0; i < o->image_count; i++) lab_check(nodis_image_load(o->places[i], o->images[i].path, NULL, NULL));
    o->image_count = 0;
}

/* A place for each, which gets its image once the page shows. */
static void add_images(lab_outcome *o, const lab_result *x) {
    const nodis_theme *t = theme_of(o->list);
    size_t i, count = x->file_count < MOST_IMAGES ? x->file_count : MOST_IMAGES;
    nodis_node *row = lab_node(o->card.body, "images");
    lab_str(row, "direction", "row");
    lab_check(nodis_node_set_bool(row, "flex_wrap", 1));
    lab_num(row, "gap", t->spacing[3]);
    o->images = calloc(count, sizeof *o->images);
    o->places = calloc(count, sizeof *o->places);
    if (!o->images || !o->places) return;
    for (i = 0; i < count; i++) {
        nodis_node *n = o->places[i] = lab_node(row, "image");
        int width = SMALL_IMAGE, height = SMALL_IMAGE, longest;
        double scale = 1;
        o->images[i] = x->files[i];
        read_size(x->files[i].path, &width, &height);
        longest = width > height ? width : height;
        if (longest < SMALL_IMAGE) scale = (double)(SMALL_IMAGE / longest);
        if (longest > LARGE_IMAGE) scale = (double)LARGE_IMAGE / longest;
        lab_num(n, "width", width * scale);
        lab_num(n, "height", height * scale);
        lab_check(nodis_node_set_bool(n, "smoothing", scale < 1));
        lab_str(n, "tooltip", x->files[i].path);
    }
    o->image_count = count;
    if (x->file_count > count) lab_muted(o->card.body, "The other images are only in their files", t);
}

/* ------------------------------------------------------------- its figures */

static void add_numbers(lab_outcome *o, const lab_result *x) {
    const nodis_theme *t = theme_of(o->list);
    nodis_node *row = lab_node(o->card.body, "figures");
    size_t i;
    lab_str(row, "direction", "row");
    lab_check(nodis_node_set_bool(row, "flex_wrap", 1));
    lab_num(row, "gap", t->spacing[5]);
    for (i = 0; i < x->number_count && i < MOST_FIGURES; i++)
        lab_figure(row, x->numbers[i].name, x->numbers[i].value, t);
}

/* a class in a column of the table: its name, whole, or its number in *number */
static const char *class_of(const lab_result *x, int k, char number[24]) {
    if (x->class_names) return x->class_names[k].name;
    snprintf(number, 24, "%d", k + 1);
    return number;
}

/* the table of the classes, as a text of columns */
static void add_confusion(lab_outcome *o, const lab_result *x) {
    const nodis_theme *t = theme_of(o->list);
    lab_text table = {0};
    nodis_node *view;
    char number[24];
    int r, c, width = CELL;
    for (c = 0; c < x->classes; c++) { /* (every name whole: the columns are as wide as the longest) */
        size_t n = strlen(class_of(x, c, number));
        if (n > (size_t)width && n < (size_t)INT_MAX) width = (int)n; /* (printf's width is an int: it was 100000) */
    }
    lab_muted(o->card.body, "How often a class (rows) was taken for a class (columns)", t);
    lab_text_say(&table, "%*s", width, "");
    for (c = 0; c < x->classes; c++) lab_text_say(&table, " %*s", width, class_of(x, c, number));
    for (r = 0; r < x->classes; r++) {
        lab_text_say(&table, "\n%-*s", width, class_of(x, r, number));
        for (c = 0; c < x->classes; c++) lab_text_say(&table, " %*lld", width, x->confusion[r * x->classes + c]);
    }
    view = lab_node(o->card.body, "textview");
    lab_check(nodis_node_set_bool(view, "wrap", 0));
    lab_check(nodis_node_set_bool(view, "follow", 0));
    lab_check(nodis_textview_set_text(view, lab_text_of(&table)));
    lab_num(view, "height", (double)((x->classes < MOST_LINES ? x->classes : MOST_LINES) + 1) * LINE_HEIGHT + 26);
    lab_text_free(&table);
}

/* ------------------------------------------------------------------ its end */

static void on_job(nodis_event *ev, void *user) {
    lab_outcome *o = user;
    (void)ev;
    lab_app_open_job(o->list->app, o->job);
}

/* lines of notes, without the last line break */
static void add_notes(lab_outcome *o, const char *notes) {
    char *clean = lab_clean_text(notes);
    size_t n = clean ? strlen(clean) : 0;
    if (n && clean[n - 1] == '\n') clean[n - 1] = '\0';
    if (n) lab_paragraph(o->card.body, clean, theme_of(o->list)->text_muted);
    free(clean);
}

void lab_outcome_end(lab_outcome *o, const char *error, lab_result *x) {
    const nodis_theme *t = theme_of(o->list);
    char time[40], text[80];
    nodis_node *n;
    nodis_node_free(o->busy);
    o->busy = NULL;
    lab_format_duration((double)(SDL_GetTicks() - o->since) / 1000, time, sizeof time);
    snprintf(text, sizeof text, "%s%s", x->is_stopped ? "Stopped after " : "", time);
    lab_str(o->time, "text", text);
    if (x->file_count && x->are_images) add_images(o, x);
    if (x->number_count) add_numbers(o, x);
    if (x->confusion) add_confusion(o, x);
    if (x->text && *x->text) end_text(o, x->text);
    if (o->text) lab_end_writing(o->text, &o->written);
    if (x->notes) add_notes(o, x->notes);
    if (error) lab_paragraph(o->card.body, error, t->danger_text);
    snprintf(o->job, sizeof o->job, "%s", x->job);
    if (o->job[0]) lab_on_click(lab_quiet_button(o->card.head, "Open job"), on_job, o);
    n = lab_quiet_button(o->card.head, "Copy");
    lab_str(n, "tooltip", "Copy this result as JSON");
    lab_on_click(n, on_copy, o);
    n = lab_quiet_button(o->card.head, "Remove");
    lab_on_click(n, on_remove, o);
    if (o->list->app->pages.current == LAB_PAGE_RUN) load_images(o);
    lab_record_end(o->record, error, x);
    show_head(o->list);
}

/* ----------------------------------------------------------------- the list */

void lab_results_open(lab_results *r) {
    size_t i;
    for (i = 0; i < r->count; i++) load_images(r->all[i]);
}

void lab_results_build(lab_results *r, struct lab_app *app, const nodis_theme *t) {
    r->app = app;
    lab_check(nodis_node_create(&r->view, "results"));
    lab_num(r->view, "gap", t->spacing[3]);
    r->head = lab_row(r->view, "head");
    lab_num(lab_heading(r->head, "Results", t->font_large), "grow", 1);
    lab_num(r->head, "gap", t->spacing[2]);
    r->copy = lab_quiet_button(r->head, "Copy all");
    lab_str(r->copy, "tooltip", "Copy all results as JSON, the newest first");
    lab_on_click(r->copy, on_copy_all, r);
    r->save = lab_quiet_button(r->head, "Export");
    lab_str(r->save, "tooltip", "Save all results as a JSON file");
    lab_on_click(r->save, on_save, r);
    r->remove = lab_quiet_button(r->head, "Remove all");
    lab_on_click(r->remove, on_clear, r);
    r->list = lab_node(r->view, "runs");
    lab_num(r->list, "gap", t->spacing[4]);
    lab_detach(r->head);
}

void lab_results_free(lab_results *r) {
    size_t i;
    for (i = 0; i < r->count; i++) {
        lab_text_free(&r->all[i]->written);
        lab_record_free(r->all[i]->record);
        free(r->all[i]->images);
        free(r->all[i]->places);
        free(r->all[i]);
    }
    lab_export_free(r->export);
    free(r->saved);
    r->saved = NULL;
    if (r->head && !nodis_node_parent(r->head)) nodis_node_free(r->head);
    free(r->all);
}
