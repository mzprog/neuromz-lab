/* form.c — a dialog that asks for a few things and then does something with them. */
#include "form.h"

#include "app.h"
#include "card.h"
#include "format.h"
#include "ui.h"

#include <SDL3/SDL_filesystem.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WIDTH 380

const char *lab_form_value(const lab_form *f, size_t i) {
    const char *value = "";
    nodis_node_get_string(f->fields[i], "value", &value);
    return value;
}

int lab_form_is_checked(const lab_form *f, size_t i) {
    int checked = 0;
    nodis_node_get_bool(f->fields[i], "checked", &checked);
    return checked;
}

int lab_form_check_path(const lab_form *f, size_t replace, char **why) {
    const char *path = lab_form_value(f, 0);
    SDL_PathInfo info;
    if (!*path) return -1;
    if (!SDL_GetPathInfo(path, &info)) return 0;
    if (info.type != SDL_PATHTYPE_FILE) lab_say(why, "This is a folder: add the name of a file");
    else if (!lab_form_is_checked(f, replace)) lab_say(why, "This file is there already");
    else return 0;
    return -1;
}

/* ---------------------------------------------------------------- states */

static void note(lab_form *f, const char *text, nodis_color color) {
    lab_str(f->note, "text", text);
    lab_color(f->note, "color", color);
}

static void set_waiting(lab_form *f, int waiting) {
    size_t i;
    if (!waiting) lab_place(f->dialog, f->bar, f->note, 0);
    if (f->has_sources) lab_sourcelist_enable(&f->sources, !waiting);
    f->is_waiting = waiting;
    lab_str(f->send, "text", waiting ? f->kind->sending : f->kind->send);
    lab_enable(f->send, !waiting && f->is_right);
    lab_enable(f->cancel, !waiting || f->kind->stop);
    if (f->other) lab_enable(f->other, !waiting);
    for (i = 0; i < f->count; i++) {
        lab_enable(f->fields[i], !waiting);
        if (f->browse[i]) lab_enable(f->browse[i], !waiting);
        if (f->folders[i]) lab_enable(f->folders[i], !waiting);
    }
}

void lab_form_check(lab_form *f) {
    char *why = NULL; /* (whole: round 5c had 300 bytes, which cut a path or a name in it) */
    free(f->hint);
    f->hint = NULL;
    f->is_right = !f->kind->check(f, &why);
    if (why && *why) note(f, why, nodis_window_theme(f->app->win)->danger_text);
    else note(f, f->hint ? f->hint : "", nodis_window_theme(f->app->win)->text_muted);
    free(why);
    set_waiting(f, f->is_waiting);
}

static void check(lab_form *f) { lab_form_check(f); }

/* before the dialog goes */
static void forget(lab_form *f) {
    if (f->has_sources) lab_sourcelist_free(&f->sources);
    if (!nodis_node_parent(f->bar)) nodis_node_free(f->bar);
    f->has_sources = 0;
    f->bar = NULL;
    f->dialog = NULL;
}

void lab_form_free(lab_form *f) {
    if (f->dialog) forget(f);
    free(f->hint);
    f->hint = NULL;
}

static void close_dialog(lab_form *f) {
    nodis_node *dialog = f->dialog;
    forget(f);
    lab_check(nodis_window_close_modal(f->app->win, dialog));
}

void lab_form_progress(lab_form *f, const char *text) {
    note(f, text, nodis_window_theme(f->app->win)->text_muted);
}

void lab_form_download(long long done, long long size, void *f) {
    char text[120], of[48], all[48];
    lab_format_bytes(done, of, sizeof of);
    lab_format_bytes(size, all, sizeof all);
    if (size > 0) snprintf(text, sizeof text, "%d%% · %s of %s", (int)(100 * done / size), of, all);
    else snprintf(text, sizeof text, "Preparing the download…");
    lab_form_progress(f, text);
}

void lab_form_sending(lab_form *f, const lab_sent *s, const char *asking) {
    char text[500];
    int is_asked = s->state == LAB_SENT_ASKING;
    lab_format_sent(s, text, sizeof text);
    lab_place(f->dialog, f->bar, f->note, 1);
    if (s->state == LAB_SENT_WORKING) /* (round 6d) the work on them, after they were sent */
        lab_num(f->bar, "value", s->fraction >= 0 ? s->fraction : 0);
    else lab_num(f->bar, "value", is_asked || !s->size ? 1 : (double)s->done / (double)s->size);
    lab_form_progress(f, is_asked ? asking : text);
}

void lab_form_end(lab_form *f, const char *error) {
    set_waiting(f, 0);
    if (error) note(f, error, nodis_window_theme(f->app->win)->danger_text);
    else close_dialog(f);
}

/* -------------------------------------------------------- what is clicked */

static void on_change(nodis_event *ev, void *user) {
    (void)ev;
    check(user);
}

static void on_send(nodis_event *ev, void *user) {
    lab_form *f = user;
    (void)ev;
    if (f->is_waiting || !f->is_right) return; /* (Enter) */
    note(f, "", nodis_window_theme(f->app->win)->danger_text);
    set_waiting(f, 1);
    f->kind->submit(f);
}

static void stop(lab_form *f) {
    if (f->is_waiting) f->kind->stop(f);
    f->is_waiting = 0;
}

static void on_other(nodis_event *ev, void *user) {
    lab_form *f = user;
    (void)ev;
    if (f->is_waiting) return;
    f->other_fn(f);
    if (f->dialog) close_dialog(f);
}

static void on_cancel(nodis_event *ev, void *user) {
    (void)ev;
    stop(user);
    close_dialog(user);
}

/* Escape, or a press beside the dialog: not by accident while something is done */
static void on_close(nodis_event *ev, void *user) {
    lab_form *f = user;
    if (f->is_waiting) nodis_event_stop(ev);
    else forget(f);
}

static void on_file(nodis_window *win, nodis_status status, const char *const *paths, size_t count, void *user) {
    lab_form *f = user;
    (void)win;
    if (!f->dialog || f->browsed >= f->count || !f->browse[f->browsed] || f->is_waiting) return; /* (it was closed) */
    if (status != NODIS_OK) note(f, lab_no_file_dialog(), nodis_window_theme(f->app->win)->danger_text);
    if (!count) return;
    lab_str(f->fields[f->browsed], "value", paths[0]);
    check(f);
}

static size_t field_of(const lab_form *f, nodis_node *const *buttons, const nodis_node *button) {
    size_t i = 0;
    while (i < f->count && buttons[i] != button) i++;
    return i;
}

static void on_browse(nodis_event *ev, void *user) {
    lab_form *f = user;
    size_t i = f->browsed = field_of(f, f->browse, ev->current);
    if (i == f->count) return;
    if (f->reads[i]) lab_check(nodis_window_open_file(f->app->win, NULL, 0, NULL, 0, on_file, f));
    else lab_check(nodis_window_save_file(f->app->win, NULL, 0, lab_form_value(f, i), on_file, f));
}

static void on_folder(nodis_event *ev, void *user) {
    lab_form *f = user;
    f->browsed = field_of(f, f->folders, ev->current);
    lab_check(nodis_window_open_folder(f->app->win, NULL, on_file, f));
}

static void on_sources(void *user) { check(user); }

/* --------------------------------------------------------------- building */

void lab_form_begin(lab_form *f, struct lab_app *app, const lab_form_kind *kind, void *user) {
    const nodis_theme *t = nodis_window_theme(app->win);
    f->app = app;
    f->kind = kind;
    f->user = user;
    f->count = 0;
    memset(f->browse, 0, sizeof f->browse);
    memset(f->folders, 0, sizeof f->folders);
    f->has_sources = 0;
    free(f->hint);
    f->hint = NULL;
    f->is_waiting = 0;
    f->cancel_text = "Cancel";
    f->other = NULL;
    f->other_text = NULL;
    f->other_fn = NULL;
    f->dialog = lab_dialog(kind->title, WIDTH, t);
    lab_check(nodis_node_add_handler(f->dialog, NODIS_EVENT_TYPE_CLOSE, on_close, f));
}

void lab_form_say(lab_form *f, const char *text) {
    lab_paragraph(f->dialog, text, nodis_window_theme(f->app->win)->text_muted);
}

static nodis_node *add_input(lab_form *f, nodis_node *parent, const char *hint, const char *value) {
    nodis_node *n = f->fields[f->count++] = lab_node(parent, "input");
    lab_str(n, "placeholder", hint);
    lab_str(n, "value", value);
    lab_check(nodis_node_add_handler(n, NODIS_EVENT_TYPE_CHANGE, on_change, f));
    lab_check(nodis_node_add_handler(n, NODIS_EVENT_TYPE_SUBMIT, on_send, f));
    return n;
}

void lab_form_input(lab_form *f, const char *hint, const char *value) { add_input(f, f->dialog, hint, value); }

void lab_form_file(lab_form *f, const char *hint, const char *value, int reads) {
    const nodis_theme *t = nodis_window_theme(f->app->win);
    nodis_node *row = lab_row(f->dialog, "file"), *n = add_input(f, row, hint, value);
    lab_num(row, "gap", t->spacing[2]);
    lab_num(n, "grow", 1);
    f->reads[f->count - 1] = reads;
    f->browse[f->count - 1] = lab_quiet_button(row, reads == LAB_FORM_READS_ANY ? "File…" : "Browse…");
    lab_on_click(f->browse[f->count - 1], on_browse, f);
    if (reads != LAB_FORM_READS_ANY) return;
    f->folders[f->count - 1] = lab_quiet_button(row, "Folder…");
    lab_on_click(f->folders[f->count - 1], on_folder, f);
}

void lab_form_sources(lab_form *f, const char *nothing, const char *hint) {
    lab_sourcelist_build(&f->sources, f->dialog, f->app->win, nothing, hint, SIZE_MAX, on_sources, f);
    f->has_sources = 1;
}

void lab_form_checkbox(lab_form *f, const char *text) {
    nodis_node *n = f->fields[f->count++] = lab_node(f->dialog, "checkbox");
    lab_str(n, "text", text);
    lab_check(nodis_node_add_handler(n, NODIS_EVENT_TYPE_CHANGE, on_change, f));
}

void lab_form_choice(lab_form *f, const char *const *choices) {
    nodis_node *n = f->fields[f->count++] = lab_node(f->dialog, "dropdown");
    size_t i;
    for (i = 0; choices[i]; i++) lab_str(lab_node(n, "option"), "text", choices[i]);
    lab_str(n, "value", choices[0]);
    lab_check(nodis_node_add_handler(n, NODIS_EVENT_TYPE_CHANGE, on_change, f));
}

void lab_form_show(lab_form *f) {
    const nodis_theme *t = nodis_window_theme(f->app->win);
    nodis_node *buttons;
    f->bar = lab_bar(f->dialog, 0);
    lab_detach(f->bar);
    f->note = lab_paragraph(f->dialog, "", t->danger_text);
    buttons = lab_row(f->dialog, "buttons");
    lab_num(buttons, "gap", t->spacing[2]);
    lab_spacer(buttons);
    if (f->other_text) {
        f->other = lab_quiet_button(buttons, f->other_text);
        lab_on_click(f->other, on_other, f);
    }
    f->cancel = lab_quiet_button(buttons, f->cancel_text);
    lab_on_click(f->cancel, on_cancel, f);
    f->send = lab_node(buttons, "button");
    lab_on_click(f->send, on_send, f);
    check(f);
    lab_check(nodis_window_open_modal(f->app->win, f->dialog));
    lab_focus(f->has_sources ? f->sources.add_files : f->count ? f->fields[0] : f->send);
}

void lab_form_buttons(lab_form *f, const char *cancel, const char *other, void (*fn)(lab_form *f)) {
    f->cancel_text = cancel;
    f->other_text = other;
    f->other_fn = fn;
}
