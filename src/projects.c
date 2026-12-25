/* projects.c — the Projects page. It shows one of these:
 *
 *   the list    every project that the user can see, as `neuromz project list`
 *   a project   all about the one that was chosen in the list, or on Home (project.c)
 *   a message   for this computer, which has no projects, and while there is no connection */
#include "projects.h"

#include "app.h"
#include "backend/rights.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

static void say(lab_projects *p, const char *text, nodis_color color) {
    lab_str(p->notice, "text", text);
    lab_color(p->notice, "color", color);
    lab_place(p->content, p->notice, p->panel, text[0] != '\0');
}

/* -------------------------------------------------------- what is clicked */

static void on_new_project(nodis_event *ev, void *user) {
    lab_projects *p = user;
    (void)ev;
    lab_new_project_open(p->app);
}

static void on_default_used(const char *error, void *user) {
    lab_projects *p = user;
    const nodis_theme *t = nodis_window_theme(p->app->win);
    lab_enable(p->use_default, 1);
    say(p, error ? error : "Your default project is the current one now", error ? t->danger : t->success);
}

static void on_use_default(nodis_event *ev, void *user) {
    static const lab_change change = {LAB_CHANGE_USE, "", "", "", 0, 0, NULL};
    lab_projects *p = user;
    (void)ev;
    lab_enable(p->use_default, 0);
    lab_backend_change(p->app->backend, &change, on_default_used, p);
}

/* --------------------------------------------------------------- building */

static void build_list(lab_projects *p, const nodis_theme *t) {
    nodis_node *header;
    lab_check(nodis_node_create(&p->list_view, "scroll"));
    lab_num(p->list_view, "grow", 1);
    p->content = lab_node(p->list_view, "content");
    lab_num(p->content, "padding", t->spacing[5]);
    lab_num(p->content, "gap", t->spacing[4]);

    header = lab_row(p->content, "header"); /* the buttons go under the title when there is no room beside it */
    lab_check(nodis_node_set_bool(header, "flex_wrap", 1));
    lab_num(header, "gap", t->spacing[2]);
    lab_heading(header, lab_page_title(LAB_PAGE_PROJECTS), t->font_title);
    p->buttons = lab_row(header, "buttons");
    lab_num(p->buttons, "grow", 1);
    lab_num(p->buttons, "gap", t->spacing[2]);
    lab_spacer(p->buttons);
    lab_check(nodis_node_create(&p->new_project, "button"));
    lab_str(p->new_project, "text", "+ New project");
    lab_on_click(p->new_project, on_new_project, p);
    lab_check(nodis_node_create(&p->use_default, "button"));
    lab_str(p->use_default, "text", "Use my default project");
    lab_color(p->use_default, "background", t->surface_alt);
    lab_color(p->use_default, "color", t->text);
    lab_on_click(p->use_default, on_use_default, p);

    p->panel = lab_node(p->content, "panel");
    lab_project_list_build(&p->list, p->app, p->panel);
    p->missing = lab_paragraph(p->content, "", t->warning);
    lab_detach(p->missing);
    p->notice = lab_paragraph(p->content, "", t->text_muted);
    lab_detach(p->notice);
}

void lab_projects_build(lab_projects *p, struct lab_app *app, nodis_node *page, const nodis_theme *t) {
    p->app = app;
    p->page = page;
    build_list(p, t);
    lab_blank_build(&p->message, app, t, "This computer has no projects",
                      "Projects are on a server. To see them, switch to a profile that has one.",
                      "The projects come with its answer.");
    lab_project_view_build(&p->one, app, t);
}

void lab_projects_free(lab_projects *p) {
    nodis_node_free(p->notice);
    nodis_node_free(p->missing);
    nodis_node_free(p->use_default);
    nodis_node_free(p->new_project);
    nodis_node_free(p->list_view);
    lab_blank_free(&p->message);
    lab_project_view_free(&p->one);
}

/* ---------------------------------------------------------------- showing */

static void show_list(lab_projects *p, const lab_status *s) {
    const lab_project *current = NULL, *own = NULL;
    char text[200];
    size_t i;
    for (i = 0; i < s->project_count; i++) {
        if (!strcmp(s->projects[i].name, s->role_project)) current = &s->projects[i];
        if (s->projects[i].is_default) own = &s->projects[i];
    }
    lab_project_list_show(&p->list, s);
    lab_place(p->buttons, p->new_project, NULL, lab_may_create_project(s));
    lab_place(p->buttons, p->use_default, p->new_project, own && own != current);
    snprintf(text, sizeof text, "The current project, %s, does not exist, or this login cannot see it. Use "
                                "another one.", s->role_project);
    lab_str(p->missing, "text", text);
    lab_place(p->content, p->missing, p->panel, !current);
}

static nodis_node *view_for(const lab_projects *p, const lab_status *s) {
    if (lab_blank_is_needed(s)) return p->message.view;
    return p->one.name[0] ? p->one.view : p->list_view;
}

/* Put the view that is right now in the page. */
static void choose_view(lab_projects *p, const lab_status *s) {
    nodis_node *view = view_for(p, s);
    if (nodis_node_parent(view)) return;
    lab_detach(p->list_view);
    lab_detach(p->one.view);
    lab_detach(p->message.view);
    lab_clear(p->page); /* the title it had before */
    lab_num(p->page, "padding", 0); /* (the views have their own) */
    lab_attach(p->page, view);
}

static void open_or_close(lab_projects *p, const char *name) {
    lab_project_view_open(&p->one, name);
    lab_backend_open_project(p->app->backend, name);
}

void lab_projects_show(lab_projects *p, const lab_status *s) {
    if (strcmp(p->profile, s->profile)) { /* another one's projects */
        snprintf(p->profile, sizeof p->profile, "%s", s->profile);
        open_or_close(p, "");
        say(p, "", nodis_window_theme(p->app->win)->text_muted);
    }
    lab_rows_hold(&p->list.rows);
    if (lab_blank_is_needed(s)) lab_blank_show(&p->message, s);
    else show_list(p, s);
    if (s->connection == LAB_CONNECTION_CONNECTING) lab_enable(p->use_default, 1);
    lab_project_view_show(&p->one, s);
    choose_view(p, s);
}

void lab_projects_open(lab_projects *p, const char *name) {
    say(p, "", nodis_window_theme(p->app->win)->text_muted);
    open_or_close(p, name);
    lab_projects_show(p, p->app->status);
    nodis_node_focus(p->one.back); /* (the row that had it is gone; an open dialog keeps it) */
}

void lab_projects_leave(lab_projects *p) {
    if (!p->one.name[0]) return;
    say(p, "", nodis_window_theme(p->app->win)->text_muted);
    open_or_close(p, "");
    choose_view(p, p->app->status);
}

void lab_projects_close(lab_projects *p, const char *notice) {
    char name[sizeof p->one.name];
    snprintf(name, sizeof name, "%s", p->one.name);
    say(p, notice, nodis_window_theme(p->app->win)->success);
    open_or_close(p, "");
    choose_view(p, p->app->status);
    lab_rows_focus(&p->list.rows, name);
}
