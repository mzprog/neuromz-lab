/* newproject.c — the dialog that creates a project: it asks for the name, and the server says whether it will do. */
#include "newproject.h"

#include "app.h"
#include "ui.h"

#include <SDL3/SDL_keycode.h>

#define WIDTH 380
#define ERROR_COLUMNS 52

static void close_dialog(lab_new_project *p) {
    nodis_node *dialog = p->dialog;
    p->dialog = NULL;
    lab_check(nodis_window_close_modal(p->app->win, dialog));
}

static void set_waiting(lab_new_project *p, int waiting) {
    p->waiting = waiting;
    lab_str(p->create, "text", waiting ? "Creating…" : "Create");
    lab_enable(p->create, !waiting);
    lab_enable(p->cancel, !waiting);
}

static void on_done(const char *error, void *user) {
    lab_new_project *p = user;
    set_waiting(p, 0);
    if (!error) {
        close_dialog(p);
        return;
    }
    lab_clear(p->error);
    lab_paragraph(p->error, error, ERROR_COLUMNS, nodis_window_theme(p->app->win)->danger);
}

static void on_create(nodis_event *ev, void *user) {
    lab_new_project *p = user;
    const char *name = "";
    (void)ev;
    if (p->waiting) return; /* (Enter again) */
    nodis_node_get_string(p->name, "value", &name);
    lab_clear(p->error);
    set_waiting(p, 1);
    lab_backend_create_project(p->app->backend, name, on_done, p);
}

static void on_cancel(nodis_event *ev, void *user) {
    (void)ev;
    close_dialog(user);
}

/* Nodis would close the dialog without a word (NODIS-NOTES.md) */
static void on_key(nodis_event *ev, void *user) {
    lab_new_project *p = user;
    if (ev->key != SDLK_ESCAPE) return;
    nodis_event_stop(ev);
    if (!p->waiting) close_dialog(p);
}

void lab_new_project_open(lab_new_project *p, struct lab_app *app) {
    const nodis_theme *t = nodis_window_theme(app->win);
    nodis_node *title, *buttons;
    p->app = app;
    lab_check(nodis_node_create(&p->dialog, "panel"));
    lab_num(p->dialog, "width", WIDTH);
    lab_num(p->dialog, "gap", t->spacing[3]);
    lab_num(p->dialog, "shadow", 3);
    title = lab_label(p->dialog, "New project");
    lab_num(title, "font_size", t->font_large);
    lab_str(title, "font_weight", "semibold");
    p->name = lab_node(p->dialog, "input");
    lab_str(p->name, "placeholder", "Name");
    lab_check(nodis_node_add_handler(p->name, NODIS_EVENT_TYPE_SUBMIT, on_create, p));
    p->error = lab_node(p->dialog, "error");
    buttons = lab_row(p->dialog, "buttons");
    lab_num(buttons, "gap", t->spacing[2]);
    lab_spacer(buttons);
    p->cancel = lab_quiet_button(buttons, "Cancel", t);
    lab_on_click(p->cancel, on_cancel, p);
    p->create = lab_node(buttons, "button");
    lab_on_click(p->create, on_create, p);
    set_waiting(p, 0);
    lab_check(nodis_window_open_modal(app->win, p->dialog));
    /* on what is around the dialog: keys go there when nothing in it has the focus */
    lab_check(nodis_node_add_handler(nodis_node_parent(p->dialog), NODIS_EVENT_TYPE_KEY_DOWN, on_key, p));
}
