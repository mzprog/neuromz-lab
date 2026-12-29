/* blank.c — what a page shows instead of a server's things. */
#include "blank.h"

#include "app.h"
#include "ui.h"

#include <stdio.h>

#define WIDTH 640

static void on_switch_profile(nodis_event *ev, void *user) {
    lab_blank *m = user;
    (void)ev;
    lab_topbar_open_menu(m->app);
}

static void on_retry(nodis_event *ev, void *user) {
    lab_blank *m = user;
    (void)ev;
    lab_backend_refresh(m->app->backend);
}

void lab_blank_build(lab_blank *m, struct lab_app *app, const nodis_theme *t, const char *local_title,
                       const char *local_text, const char *coming) {
    nodis_node *middle, *panel;
    m->app = app;
    m->local_title = local_title;
    m->local_text = local_text;
    lab_check(nodis_node_create(&m->view, "scroll")); /* (an error may be long, and the window low) */
    lab_num(m->view, "grow", 1);
    lab_num(m->view, "padding", t->spacing[5]);
    lab_str(m->view, "align", "center");
    lab_spacer(m->view);
    middle = lab_node(m->view, "middle");
    lab_num(middle, "max_width", WIDTH);
    lab_num(middle, "gap", t->spacing[4]);
    panel = lab_node(middle, "panel");
    lab_num(panel, "gap", t->spacing[1]);
    m->title = lab_wrap(lab_heading(panel, "", t->font_large));
    m->text = lab_paragraph(panel, "", t->text);
    m->waits = lab_node(panel, "spinner");
    lab_str(m->waits, "text", coming);
    m->buttons = lab_row(middle, "buttons");
    lab_num(m->buttons, "gap", t->spacing[2]);
    lab_spacer(m->buttons);
    m->switch_profile = lab_quiet_button(m->buttons, "Switch profile");
    lab_on_click(m->switch_profile, on_switch_profile, m);
    m->retry = lab_node(m->buttons, "button");
    lab_str(m->retry, "text", "Retry now");
    lab_on_click(m->retry, on_retry, m);
    lab_spacer(m->view);
}

void lab_blank_free(lab_blank *m) {
    nodis_node_free(m->retry);
    nodis_node_free(m->text);
    nodis_node_free(m->waits);
    nodis_node_free(m->view);
}

int lab_blank_is_needed(const lab_status *s) { return s->local || s->connection != LAB_CONNECTION_CONNECTED; }

void lab_blank_show(lab_blank *m, const lab_status *s) {
    char title[400];
    int lost = s->connection == LAB_CONNECTION_NONE;
    if (lost) lab_connection_problem(s, title, sizeof title);
    else if (s->local) snprintf(title, sizeof title, "%s", m->local_title);
    else snprintf(title, sizeof title, "Connecting to %s", s->host);
    lab_str(m->title, "text", title);
    lab_str(m->text, "text", lost ? lab_or_none(s->error) : m->local_text);
    lab_place(nodis_node_parent(m->title), m->text, NULL, lost || s->local);
    lab_place(nodis_node_parent(m->title), m->waits, NULL, !lost && !s->local);
    lab_place(m->buttons, m->retry, NULL, lost);
}
