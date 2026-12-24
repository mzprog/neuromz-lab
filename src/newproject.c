/* newproject.c — the dialog that creates a project: it asks for the name, and the server says whether it will do. */
#include "newproject.h"

#include "app.h"
#include "ui.h"

#define WIDTH 380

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
    lab_str(p->error, "text", error);
}

static void on_create(nodis_event *ev, void *user) {
    lab_new_project *p = user;
    const char *name = "";
    (void)ev;
    if (p->waiting) return; /* (Enter again) */
    nodis_node_get_string(p->name, "value", &name);
    lab_str(p->error, "text", "");
    set_waiting(p, 1);
    lab_backend_create_project(p->app->backend, name, on_done, p);
}

static void on_cancel(nodis_event *ev, void *user) {
    (void)ev;
    close_dialog(user);
}

/* Escape, or a press beside the dialog */
static void on_close(nodis_event *ev, void *user) {
    lab_new_project *p = user;
    if (p->waiting) nodis_event_stop(ev);
    else p->dialog = NULL;
}

void lab_new_project_open(lab_new_project *p, struct lab_app *app) {
    const nodis_theme *t = nodis_window_theme(app->win);
    nodis_node *buttons;
    p->app = app;
    p->dialog = lab_dialog("New project", WIDTH, t);
    lab_check(nodis_node_add_handler(p->dialog, NODIS_EVENT_TYPE_CLOSE, on_close, p));
    p->name = lab_node(p->dialog, "input");
    lab_str(p->name, "placeholder", "Name");
    lab_check(nodis_node_add_handler(p->name, NODIS_EVENT_TYPE_SUBMIT, on_create, p));
    p->error = lab_paragraph(p->dialog, "", t->danger);
    buttons = lab_row(p->dialog, "buttons");
    lab_num(buttons, "gap", t->spacing[2]);
    lab_spacer(buttons);
    p->cancel = lab_quiet_button(buttons, "Cancel", t);
    lab_on_click(p->cancel, on_cancel, p);
    p->create = lab_node(buttons, "button");
    lab_on_click(p->create, on_create, p);
    set_waiting(p, 0);
    lab_check(nodis_window_open_modal(app->win, p->dialog));
}
