/* changer.c — one change at a time on the server, and what became of it. */
#include "changer.h"

#include "app.h"
#include "backend/text.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

#define SPINNER_SIZE 16 /* beside a line of text */

void lab_changer_build(lab_changer *c, nodis_node *head, double min_width, const nodis_theme *t) {
    c->busy = lab_node(head, "spinner");
    lab_num(c->busy, "size", SPINNER_SIZE);
    lab_detach(c->busy);
    c->outcome = lab_paragraph(head, "", t->text_muted);
    lab_num(c->outcome, "grow", 1);
    lab_num(c->outcome, "min_width", min_width);
}

void lab_changer_free(lab_changer *c) {
    nodis_node_free(c->busy);
    lab_held_set(&c->changed, NULL);
}

static void set_waiting(lab_changer *c, int waiting) {
    if (c->waiting && !waiting) lab_statusbar_work_ended(&c->app->statusbar);
    c->waiting = waiting;
    lab_place(nodis_node_parent(c->outcome), c->busy, c->outcome, waiting);
}

void lab_changer_say(lab_changer *c, const char *text, nodis_color color) {
    lab_str(c->outcome, "text", text);
    lab_color(c->outcome, "color", color);
}

void lab_changer_allow(lab_changer *c) { c->allow(c->page, !c->waiting && c->known(c->page)); }

static void on_answer(nodis_window *win, nodis_dialog_result result, void *user) {
    lab_changer *c = user;
    void (*agreed)(void *) = c->agreed;
    (void)win;
    c->agreed = NULL;
    if (result == NODIS_DIALOG_RESULT_OK && !c->waiting && c->known(c->page)) agreed(c->user);
}

void lab_changer_ask(lab_changer *c, const char *title, const char *text, const char *yes, const char *no,
                     unsigned flags, void (*agreed)(void *user), void *user) {
    c->agreed = agreed;
    c->user = user;
    lab_check(nodis_window_confirm(c->app->win, title, text, yes, no, flags, on_answer, c));
}

void lab_changer_start(lab_changer *c, const char *what, const lab_change *all, size_t count, lab_done_fn fn,
                       void *user) {
    if (!c->waiting) lab_statusbar_work(&c->app->statusbar, what); /* (seen wherever the page is scrolled to) */
    set_waiting(c, 1);
    lab_held_set(&c->changed, c->about ? c->about : "");
    lab_changer_allow(c);
    lab_changer_say(c, what, nodis_window_theme(c->app->win)->text_muted);
    lab_backend_change_all(c->app->backend, all, count, fn, user);
}

int lab_changer_end(lab_changer *c, const char *error, const char *what) {
    const nodis_theme *t = nodis_window_theme(c->app->win);
    int is_there = !c->waiting || !strcmp(c->changed ? c->changed : "", c->about ? c->about : "");
    set_waiting(c, 0);
    lab_changer_allow(c);
    if (is_there) lab_changer_say(c, error ? error : what, error ? t->danger_text : t->success_text);
    else if (c->known(c->page)) lab_changer_say(c, "", t->text_muted);
    return is_there;
}

void lab_changer_show(lab_changer *c, const lab_status *s) {
    if (s->connection == LAB_CONNECTION_CONNECTING) set_waiting(c, 0);
}
