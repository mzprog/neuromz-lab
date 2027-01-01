/* buildview.c — (round 6b) a text built one unit at a time, as `generate TEXT --top N` builds it: the command layer's
 * nmzc_steps_*, here or by the server (backend.h: lab_backend_build). What the layer or a server says is shown as it
 * wrote it.
 *
 * The text so far shows as the text itself, as the program prints it: a text reads as it is, and its line breaks break
 * its lines. The labels of the list show what each one adds, a space as ␣ and a line break as ⏎, as `tokenize` shows
 * them: so the user sees whether a candidate begins a new word. What the text ends with, which a text does not show when
 * it is a space, is said above it with the last unit's label. */
#include "buildview.h"

#include "app.h"
#include "backend/config.h"
#include "backend/rights.h"
#include "results.h"
#include "ui.h"

#include <SDL3/SDL.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PRIME_ROWS 3
#define COUNT_WIDTH 90
#define TEXT_HEIGHT 120   /* of the text so far: it scrolls in that */
#define NEXT_SEEN 10      /* the rows of the list shown at once: the rest scroll */

static const nodis_theme *theme_of(const lab_build_view *x) { return nodis_window_theme(x->app->win); }

static void say(lab_build_view *x, const char *text, int is_error) {
    const nodis_theme *t = theme_of(x);
    lab_changer_say(x->changer, text, is_error ? t->danger_text : t->text_muted);
}

static const char *unit_word(const lab_build_view *x, long long n) {
    return x->tokens ? n == 1 ? "token" : "tokens" : n == 1 ? "character" : "characters";
}

/* -------------------------------------------------------------- the rights */

int lab_build_may(const lab_status *s, const lab_model *m) {
    return m && !m->is_partial && m->traits.has_units && !m->traits.is_diffusion && !m->traits.reads_images &&
           (s->local || (s->can.predict_ids && lab_may_read(s->role)));
}

/* ---------------------------------------------------------------- the list */

static const char *label_at(const lab_build_view *x, size_t i) { return x->next[i].label; }

static const char *next_name(void *user, size_t i) {
    static char name[32];
    (void)user;
    snprintf(name, sizeof name, "%zu", i + 1);
    return name;
}

enum { NEXT_LABEL = 0, NEXT_P, NEXT_ID };

/* "1. ␣time": its number, as the program numbers it, and what it adds */
static void next_cell(void *user, size_t i, int what, char *out, size_t n) {
    const lab_build_view *x = user;
    switch (what) {
    case NEXT_LABEL: snprintf(out, n, "%zu. %s", i + 1, label_at(x, i)); break;
    case NEXT_P: snprintf(out, n, "%.2f%%", 100.0 * x->next[i].p); break;
    default: snprintf(out, n, "%d", x->next[i].id); break;
    }
}

static int next_number(void *user, size_t i, int what, long long *out) {
    const lab_build_view *x = user;
    if (what == NEXT_LABEL) *out = (long long)i;
    else if (what == NEXT_P) *out = (long long)(x->next[i].p * 1e15);
    else *out = x->next[i].id;
    return 1;
}

static void on_built(const char *error, const lab_built *b, void *user);

/* a click on one: it is added, and the next ones are listed */
static void choose(void *user, size_t i) {
    lab_build_view *x = user;
    char *text = NULL;
    if (!x->is_building || x->is_waiting || i >= x->next_count) return;
    x->is_waiting = 1;
    lab_say(&text, "Adding %s…", label_at(x, i));
    say(x, text ? text : "", 0);
    free(text);
    lab_backend_build_choose(x->app->backend, x->next[i].id);
}

static const lab_table_kind nexts_kind = {
    "candidate", "candidates",
    {{"Next", 160, 1, 0, 0, NEXT_LABEL}, {"Probability", 120, 0, 1, 0, NEXT_P}, {"Id", 100, 0, 1, 560, NEXT_ID}},
    3, 3, 0, NULL, -1, next_name, NULL, next_cell, next_number, NULL, NULL, choose, NULL, NULL, NULL, NULL, 0, NULL};

/* ---------------------------------------------------------------- showing */

/* the bytes as a text view shows them: a byte that is no whole character (a byte-level token can end within one), and
 * a NUL, as U+FFFD; to free (NULL: no memory) */
static char *shown_text(const lab_text *t) {
    char *copy = malloc(t->n + 1), *out;
    size_t i;
    if (!copy) return NULL;
    for (i = 0; i < t->n; i++) copy[i] = t->s[i] ? t->s[i] : '\x1a'; /* (a control character: made U+FFFD below) */
    copy[t->n] = '\0';
    out = lab_clean_text(copy);
    free(copy);
    if (out) { /* (SUB is no character of a text) */
        char *p;
        lab_text fixed = {0};
        for (p = out; *p; p++) {
            if (*p == '\x1a') lab_text_add(&fixed, "\xef\xbf\xbd", 3);
            else lab_text_add(&fixed, p, 1);
        }
        free(out);
        out = NULL;
        if (!fixed.is_broken) lab_copy_text(&out, lab_text_of(&fixed));
        lab_text_free(&fixed);
    }
    return out;
}

static void show_text(lab_build_view *x) {
    char *text = shown_text(&x->text), *title = NULL;
    lab_check(text ? nodis_textview_set_text(x->so_far, text) : NODIS_ERR_NOMEM);
    free(text);
    if (x->is_ended)
        lab_say(&title, "The text (%lld %s chosen):", x->chosen, unit_word(x, x->chosen));
    else if (!x->text.n)
        lab_say(&title, "The text so far: nothing yet");
    else if (x->chosen)
        lab_say(&title, "The text so far: %lld %s chosen, the last %s", x->chosen, unit_word(x, x->chosen),
                lab_text_of(&x->last));
    else
        lab_say(&title, "The text so far");
    lab_str(x->so_far_title, "text", title ? title : "Out of memory");
    free(title);
}

static void show_tools(lab_build_view *x) {
    nodis_node *body = x->body;
    int has_text = x->is_building || x->is_ended || x->text.n || x->chosen;
    lab_enable(x->end, x->is_building || (has_text && !x->is_ended));
    lab_place(body, x->so_far_title, x->nexts.view, has_text);
    lab_place(body, x->so_far, x->nexts.view, has_text);
    lab_place(body, x->copy, x->nexts.view, x->is_ended);
    lab_place(body, x->nexts.view, NULL, x->is_building);
}

static void show_list(lab_build_view *x) {
    char *text = NULL;
    if (x->is_building)
        lab_say(&text, "The %zu most likely next %s", x->next_count,
                x->tokens ? x->next_count == 1 ? "token" : "tokens" : x->next_count == 1 ? "character" : "characters");
    lab_str(x->summary, "text", text ? text : "");
    free(text);
    lab_table_reset(&x->nexts);
    lab_table_show(&x->nexts, x->is_building ? x->next_count : 0);
}

static void forget_list(lab_build_view *x) {
    free(x->next);
    x->next = NULL;
    x->next_count = 0;
    lab_text_free(&x->labels);
}

/* what came: its own copies */
static int take(lab_build_view *x, const lab_built *b) {
    size_t i, at = 0;
    forget_list(x);
    x->text.n = x->last.n = 0;
    lab_text_add(&x->text, b->text, b->size);
    lab_text_add(&x->last, b->last, strlen(b->last));
    for (i = 0; i < b->count; i++) lab_text_add(&x->labels, b->next[i].label, strlen(b->next[i].label) + 1);
    x->next = b->next ? lab_copy_of(b->next, (b->count ? b->count : 1) * sizeof *x->next) : calloc(1, sizeof *x->next);
    if (!x->next || x->labels.is_broken || x->text.is_broken || x->last.is_broken) {
        forget_list(x);
        return -1;
    }
    x->next_count = b->count;
    for (i = 0; i < b->count; i++) {
        x->next[i].label = x->labels.s + at;
        at += strlen(x->labels.s + at) + 1;
    }
    x->chosen = b->chosen;
    x->tokens = b->tokens;
    return 0;
}

static void on_built(const char *error, const lab_built *b, void *user) {
    lab_build_view *x = user;
    x->is_waiting = 0;
    if (b->is_over) { /* (the text is built no further: it is begun again) */
        x->is_building = 0;
        forget_list(x);
    }
    if (error) {
        say(x, error, 1);
        show_tools(x);
        show_list(x);
        return;
    }
    if (take(x, b)) {
        x->is_building = 0;
        lab_backend_build_end(x->app->backend);
        say(x, "Out of memory", 1);
    } else {
        x->is_building = !b->is_over;
        say(x, "", 0);
    }
    show_text(x);
    show_tools(x);
    show_list(x);
}

/* the count of the candidates, as it is typed: a whole number, 1 or more; 0 = it is not one */
static long long read_count(const char *text) {
    char *end;
    long long count;
    if (!*text || strspn(text, "0123456789") != strlen(text)) return 0;
    errno = 0;
    count = strtoll(text, &end, 10);
    return errno || count < 1 ? 0 : count;
}

static long long count_of(lab_build_view *x) {
    const char *count = "";
    long long n;
    nodis_node_get_string(x->count, "value", &count);
    if ((n = read_count(count)) == 0) say(x, "How many candidates to list is a whole number, 1 or more", 1);
    return n;
}

static void on_start(nodis_event *ev, void *user) {
    lab_build_view *x = user;
    const lab_status *s = x->app->status;
    const char *typed = "";
    char *prime;
    lab_question q = {0};
    long long top;
    (void)ev;
    if (!x->model[0] || !s || (top = count_of(x)) == 0) return;
    nodis_node_get_string(x->prime, "value", &typed);
    if ((prime = lab_typed_text(typed, NULL)) == NULL) { /* (round 6c: as the program reads it: \n a line break) */
        say(x, "Out of memory", 1);
        return;
    }
    q.model = x->model;
    q.folder = lab_or_none(x->app->models.folder);
    q.is_local = s->local;
    x->begun_mark = x->mark;
    x->is_begun_marked = x->is_marked;
    x->is_building = x->is_ended = 0;
    x->is_waiting = 1;
    x->chosen = 0;
    x->text.n = x->last.n = 0;
    lab_text_add(&x->text, "", 0); /* (ended there) */
    lab_text_add(&x->last, "", 0);
    forget_list(x);
    show_tools(x);
    show_list(x);
    say(x, "Listing the most likely first units…", 0);
    lab_backend_build(x->app->backend, &q, prime, top, on_built, x); /* (a text begun before ends) */
    free(prime);
}

/* Enter in the count: while a text is built, the list again with so many */
static void on_count(nodis_event *ev, void *user) {
    lab_build_view *x = user;
    long long top;
    if (!x->is_building) {
        on_start(ev, user);
        return;
    }
    if (x->is_waiting || (top = count_of(x)) == 0) return;
    x->is_waiting = 1;
    say(x, "Listing them again…", 0);
    lab_backend_build_top(x->app->backend, top);
}

static void on_end(nodis_event *ev, void *user) {
    lab_build_view *x = user;
    (void)ev;
    lab_backend_build_end(x->app->backend);
    x->is_building = x->is_waiting = 0;
    x->is_ended = 1;
    forget_list(x);
    say(x, "", 0);
    show_text(x);
    show_tools(x);
    show_list(x);
}

static void on_copy(nodis_event *ev, void *user) {
    lab_build_view *x = user;
    char *text = shown_text(&x->text);
    (void)ev;
    if (!text) say(x, "Out of memory", 1);
    else if (SDL_SetClipboardText(text)) say(x, "The text is copied", 0);
    else say(x, LAB_NO_CLIPBOARD, 1);
    free(text);
}

/* --------------------------------------------------------------- building */

void lab_build_build(lab_build_view *x, struct lab_app *app, lab_changer *changer, nodis_node *tab,
                     const nodis_theme *t) {
    nodis_node *body, *row, *count;
    memset(x, 0, sizeof *x);
    x->app = app;
    x->changer = changer;
    body = x->body = lab_node(tab, "build");
    lab_num(body, "gap", t->spacing[3]);
    lab_paragraph(body, "Build a text one unit at a time: the model lists its most likely next units, each with its "
                        "probability, and a click on one adds it to the text.", t->text_muted);
    x->prime = lab_node(body, "textarea");
    lab_check(nodis_node_set_int(x->prime, "rows", PRIME_ROWS));
    lab_str(x->prime, "placeholder", "A text to begin with (none: the model begins a text); \\n is a line break");
    row = lab_row(body, "line");
    lab_num(row, "gap", t->spacing[3]);
    count = lab_row(row, "count");
    lab_num(count, "gap", t->spacing[2]);
    lab_label(count, "Most likely");
    x->count = lab_node(count, "input");
    lab_num(x->count, "width", COUNT_WIDTH);
    {
        char top[32];
        snprintf(top, sizeof top, "%lld", lab_config_lab_number("build_top", LAB_BUILD_TOP));
        lab_str(x->count, "value", top);
    }
    lab_str(x->count, "tooltip", "How many are listed each time; Enter lists them again");
    lab_check(nodis_node_add_handler(x->count, NODIS_EVENT_TYPE_SUBMIT, on_count, x));
    x->start = lab_node(row, "button");
    lab_str(x->start, "text", "Start");
    lab_str(x->start, "tooltip", "Begin the text anew");
    lab_on_click(x->start, on_start, x);
    x->end = lab_quiet_button(row, "End");
    lab_str(x->end, "tooltip", "The whole text, to copy");
    lab_on_click(x->end, on_end, x);
    lab_enable(x->end, 0);
    x->summary = lab_muted(row, "", t);
    x->so_far_title = lab_wrap(lab_label(body, ""));
    x->so_far = lab_node(body, "textview");
    lab_num(x->so_far, "height", TEXT_HEIGHT);
    lab_check(nodis_node_set_bool(x->so_far, "follow", 1));
    x->copy = lab_quiet_button(body, "Copy the text");
    lab_on_click(x->copy, on_copy, x);
    lab_table_build(&x->nexts, app->win, body, &nexts_kind, x);
    lab_table_rows_seen(&x->nexts, NEXT_SEEN);
    show_tools(x);
}

void lab_build_free(lab_build_view *x) {
    nodis_node *view = x->nexts.view;
    lab_table_free(&x->nexts); /* (its parts; the list itself is the page's while it shows, else freed here) */
    if (view && !nodis_node_parent(view)) nodis_node_free(view);
    if (!nodis_node_parent(x->so_far_title)) nodis_node_free(x->so_far_title);
    if (!nodis_node_parent(x->so_far)) nodis_node_free(x->so_far);
    if (!nodis_node_parent(x->copy)) nodis_node_free(x->copy);
    forget_list(x);
    lab_text_free(&x->text);
    lab_text_free(&x->last);
}

void lab_build_open(lab_build_view *x, const char *model) {
    if (!strcmp(model, x->model)) return;
    if (x->app->backend) lab_backend_build_end(x->app->backend); /* (what comes for the one before is not shown) */
    snprintf(x->model, sizeof x->model, "%s", model);
    x->is_building = x->is_waiting = x->is_ended = 0;
    x->chosen = 0;
    x->mark = x->begun_mark = 0;
    x->is_marked = x->is_begun_marked = 0;
    x->text.n = x->last.n = 0;
    lab_text_add(&x->text, "", 0); /* (ended there) */
    lab_text_add(&x->last, "", 0);
    forget_list(x);
    lab_str(x->prime, "value", "");
    show_tools(x);
    show_list(x);
}

void lab_build_know(lab_build_view *x, const lab_model *m) {
    const lab_status *s = x->app->status;
    if (!m || m->is_partial || !s) return;
    x->mark = s->local ? m->about.changed : m->about.version;
    x->is_marked = 1;
    if (!x->is_building) return;
    if (!x->is_begun_marked) { /* (the text began before a status told it: from now on) */
        x->begun_mark = x->mark;
        x->is_begun_marked = 1;
        return;
    }
    if (x->mark == x->begun_mark) return;
    x->begun_mark = x->mark; /* (told once) */
    lab_backend_build_changed(x->app->backend);
}

void lab_build_show(lab_build_view *x) {
    show_tools(x);
    lab_table_show(&x->nexts, x->is_building ? x->next_count : 0);
}
