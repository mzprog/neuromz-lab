/* projects.c — the Projects page. It shows one of these:
 *
 *   the list    every project that the user can see, as `neuromz project list`
 *   a project   all about the one that was chosen in the list, or on Home (project.c)
 *   a message   for this computer, which has no projects, and while there is no connection */
#include "projects.h"

#include "app.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

#define MESSAGE_WIDTH 640

/* n is before `next`, beside it, or nowhere */
static void place(nodis_node *n, nodis_node *next, int shown) {
    if (!shown) lab_detach(n);
    else if (!nodis_node_parent(n)) lab_check(nodis_node_insert_before(nodis_node_parent(next), n, next));
}

static void say(lab_projects *p, const char *text, nodis_color color) {
    lab_str(p->notice, "text", text);
    lab_color(p->notice, "color", color);
    place(p->notice, p->panel, text[0] != '\0');
}

/* -------------------------------------------------------- what is clicked */

static void on_new_project(nodis_event *ev, void *user) {
    lab_projects *p = user;
    (void)ev;
    lab_new_project_open(&p->app->new_project, p->app);
}

static void on_default_used(const char *error, void *user) {
    lab_projects *p = user;
    const nodis_theme *t = nodis_window_theme(p->app->win);
    lab_enable(p->use_default, 1);
    say(p, error ? error : "Your default project is the current one now", error ? t->danger : t->success);
}

static void on_use_default(nodis_event *ev, void *user) {
    lab_projects *p = user;
    (void)ev;
    lab_enable(p->use_default, 0);
    lab_backend_use_project(p->app->backend, "", on_default_used, p);
}

static void on_switch_profile(nodis_event *ev, void *user) {
    lab_projects *p = user;
    (void)ev;
    lab_topbar_open_menu(p->app);
}

static void on_retry(nodis_event *ev, void *user) {
    lab_projects *p = user;
    (void)ev;
    lab_backend_refresh(p->app->backend);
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
    p->new_project = lab_node(p->buttons, "button");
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

static void build_message(lab_projects *p, const nodis_theme *t) {
    nodis_node *middle, *panel;
    lab_check(nodis_node_create(&p->message, "scroll")); /* (an error may be long, and the window low) */
    lab_num(p->message, "grow", 1);
    lab_num(p->message, "padding", t->spacing[5]);
    lab_str(p->message, "align", "center");
    lab_spacer(p->message);
    middle = lab_node(p->message, "middle");
    lab_num(middle, "max_width", MESSAGE_WIDTH);
    lab_num(middle, "gap", t->spacing[4]);
    panel = lab_node(middle, "panel");
    lab_num(panel, "gap", t->spacing[1]);
    p->title = lab_wrap(lab_heading(panel, "", t->font_large));
    p->text = lab_paragraph(panel, "", t->text);
    p->message_buttons = lab_row(middle, "buttons");
    lab_num(p->message_buttons, "gap", t->spacing[2]);
    lab_spacer(p->message_buttons);
    p->switch_profile = lab_quiet_button(p->message_buttons, "Switch profile", t);
    lab_on_click(p->switch_profile, on_switch_profile, p);
    p->retry = lab_node(p->message_buttons, "button");
    lab_str(p->retry, "text", "Retry now");
    lab_on_click(p->retry, on_retry, p);
    lab_spacer(p->message);
}

void lab_projects_build(lab_projects *p, struct lab_app *app, nodis_node *page, const nodis_theme *t) {
    p->app = app;
    p->page = page;
    build_list(p, t);
    build_message(p, t);
    lab_project_view_build(&p->one, app, t);
}

void lab_projects_free(lab_projects *p) {
    nodis_node_free(p->notice);
    nodis_node_free(p->missing);
    nodis_node_free(p->use_default);
    nodis_node_free(p->retry);
    nodis_node_free(p->list_view);
    nodis_node_free(p->message);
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
    place(p->use_default, p->new_project, own && own != current);
    snprintf(text, sizeof text, "The current project, %s, does not exist, or this login cannot see it. Use "
                                "another one.", s->role_project);
    lab_str(p->missing, "text", text);
    place(p->missing, p->panel, !current);
}

static void show_message(lab_projects *p, const lab_status *s) {
    char title[400];
    int lost = s->connection == LAB_CONNECTION_NONE;
    if (lost) lab_connection_problem(s, title, sizeof title);
    else if (s->local) snprintf(title, sizeof title, "This computer has no projects");
    else snprintf(title, sizeof title, "Connecting to %s", s->host);
    lab_str(p->title, "text", title);
    lab_str(p->text, "text", lost ? s->error : s->local ? "Projects are on a server. To see them, switch to a profile "
                                                          "that has one." : "The projects come with its answer.");
    if (!lost) lab_detach(p->retry);
    else if (!nodis_node_parent(p->retry)) lab_attach(p->message_buttons, p->retry);
}

static nodis_node *view_for(const lab_projects *p, const lab_status *s) {
    if (s->local || s->connection != LAB_CONNECTION_CONNECTED) return p->message;
    return p->one.name[0] ? p->one.view : p->list_view;
}

/* Put the view that is right now in the page. */
static void choose_view(lab_projects *p, const lab_status *s) {
    nodis_node *view = view_for(p, s);
    if (nodis_node_parent(view)) return;
    lab_detach(p->list_view);
    lab_detach(p->one.view);
    lab_detach(p->message);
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
    if (s->connection == LAB_CONNECTION_CONNECTED && !s->local) show_list(p, s);
    else show_message(p, s);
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

void lab_projects_close(lab_projects *p, const char *notice) {
    char name[sizeof p->one.name];
    snprintf(name, sizeof name, "%s", p->one.name);
    say(p, notice, nodis_window_theme(p->app->win)->success);
    open_or_close(p, "");
    choose_view(p, p->app->status);
    lab_project_list_focus(&p->list, name);
}
