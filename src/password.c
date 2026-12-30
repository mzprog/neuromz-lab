/* password.c — the dialog that asks for a password. It stays open until the server took the password: only then it is
 * saved, if the user wants that. */
#include "password.h"

#include "app.h"
#include "backend/text.h"
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>

#define WIDTH 380

static void close_dialog(lab_password *p) {
    nodis_node *dialog = p->dialog;
    p->dialog = NULL;
    lab_check(nodis_window_close_modal(p->app->win, dialog));
}

static void set_waiting(lab_password *p, int waiting) {
    p->waiting = waiting;
    lab_str(p->connect, "text", waiting ? "Connecting…" : "Connect");
    lab_enable(p->connect, !waiting);
    lab_enable(p->cancel, !waiting);
}

static void on_connect(nodis_event *ev, void *user) {
    lab_password *p = user;
    const char *password = "";
    (void)ev;
    nodis_node_get_string(p->input, "value", &password);
    if (p->waiting || !*password) return;
    lab_str(p->error, "text", "");
    set_waiting(p, 1);
    lab_backend_give_password(p->app->backend, password);
}

static void on_cancel(nodis_event *ev, void *user) {
    (void)ev;
    close_dialog(user);
}

/* Escape, or a press beside the dialog */
static void on_close(nodis_event *ev, void *user) {
    lab_password *p = user;
    if (p->waiting) nodis_event_stop(ev);
    else p->dialog = NULL;
}

static void open_dialog(lab_password *p, const lab_status *s) {
    const nodis_theme *t = nodis_window_theme(p->app->win);
    nodis_node *buttons;
    char *text = NULL; /* (whole: a profile's name has any length) */
    p->dialog = lab_dialog("Password", WIDTH, t);
    lab_check(nodis_node_add_handler(p->dialog, NODIS_EVENT_TYPE_CLOSE, on_close, p));
    lab_say(&text, "The password of %s on %s, profile %s", s->user, s->host, lab_or_none(s->profile));
    lab_paragraph(p->dialog, lab_or_none(text), t->text_muted);
    free(text);
    p->input = lab_node(p->dialog, "input");
    lab_check(nodis_node_set_bool(p->input, "password", 1));
    lab_check(nodis_node_add_handler(p->input, NODIS_EVENT_TYPE_SUBMIT, on_connect, p));
    p->save = lab_node(p->dialog, "checkbox");
    lab_str(p->save, "text", "Save password");
    lab_str(p->save, "tooltip", "In client.conf, as readable text");
    p->error = lab_paragraph(p->dialog, "", t->danger_text);
    buttons = lab_row(p->dialog, "buttons");
    lab_num(buttons, "gap", t->spacing[2]);
    lab_spacer(buttons);
    p->cancel = lab_quiet_button(buttons, "Cancel");
    lab_on_click(p->cancel, on_cancel, p);
    p->connect = lab_node(buttons, "button");
    lab_on_click(p->connect, on_connect, p);
    set_waiting(p, 0);
    lab_check(nodis_window_open_modal(p->app->win, p->dialog));
    lab_focus(p->input);
}

static void on_saved(const char *error, void *user) {
    lab_password *p = user;
    char *text = NULL; /* (the layer's words whole: round 5c had 1300 bytes) */
    p->is_saving = 0;
    set_waiting(p, 0);
    if (!error) {
        close_dialog(p);
        return;
    }
    lab_say(&text, "It connected, but the password is not saved: %s", error);
    lab_str(p->error, "text", text ? text : error);
    free(text);
}

/* the server took it */
static void finish(lab_password *p) {
    nodis_node_get_bool(p->save, "checked", &p->is_saving);
    if (p->is_saving) lab_backend_save_password(p->app->backend, on_saved, p);
    else close_dialog(p);
}

void lab_password_show(lab_password *p, struct lab_app *app, const lab_status *s) {
    p->app = app;
    if (!p->dialog) {
        if (s->ask_password) open_dialog(p, s);
    } else if (p->waiting && !p->is_saving && s->connection != LAB_CONNECTION_CONNECTING) {
        if (s->connection == LAB_CONNECTION_CONNECTED) {
            finish(p);
            return;
        }
        set_waiting(p, 0);
        lab_str(p->error, "text", lab_or_none(s->error));
    }
}
