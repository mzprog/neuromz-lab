/* changer.c — one change at a time on the server, and what became of it. */
#include "changer.h"

#include "app.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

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
                     void (*agreed)(void *user), void *user) {
    c->agreed = agreed;
    c->user = user;
    lab_check(nodis_window_confirm(c->app->win, title, text, yes, no, on_answer, c));
}

void lab_changer_start(lab_changer *c, const char *what, const lab_change *all, size_t count, lab_done_fn fn,
                       void *user) {
    c->waiting = 1;
    snprintf(c->changed, sizeof c->changed, "%s", c->about);
    lab_changer_allow(c);
    lab_changer_say(c, what, nodis_window_theme(c->app->win)->text_muted);
    lab_backend_change_all(c->app->backend, all, count, fn, user);
}

int lab_changer_end(lab_changer *c, const char *error, const char *what) {
    const nodis_theme *t = nodis_window_theme(c->app->win);
    int is_there = !c->waiting || !strcmp(c->changed, c->about);
    c->waiting = 0;
    lab_changer_allow(c);
    if (is_there) lab_changer_say(c, error ? error : what, error ? t->danger : t->success);
    else if (c->known(c->page)) lab_changer_say(c, "", t->text_muted);
    return is_there;
}

void lab_changer_show(lab_changer *c, const lab_status *s) {
    if (s->connection == LAB_CONNECTION_CONNECTING) c->waiting = 0;
}
