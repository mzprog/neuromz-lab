/* projectlist.c — the user's projects, a row for each. */
#include "projectlist.h"

#include "app.h"
#include "format.h"

#include <stdio.h>
#include <string.h>

static void on_project(nodis_event *ev, void *user) {
    lab_project_list *l = user;
    lab_app_open_project(l->app, lab_row_name(ev->current));
}

static int describe(void *user, size_t i, lab_row_text *out) {
    const lab_project_list *l = user;
    const lab_status *s = l->app->status;
    const lab_project *p = &s->projects[i];
    snprintf(out->name, sizeof out->name, "%s", p->name);
    if (!strcmp(p->name, s->role_project)) snprintf(out->mark, sizeof out->mark, "current");
    if (p->usage >= 0) lab_format_bytes(p->usage, out->value, sizeof out->value);
    return 1;
}

void lab_project_list_build(lab_project_list *l, struct lab_app *app, nodis_node *parent) {
    l->app = app;
    lab_rows_build(&l->rows, app->win, parent, describe, on_project, l);
}

void lab_project_list_show(lab_project_list *l, const lab_status *s) { lab_rows_show(&l->rows, s->project_count); }
