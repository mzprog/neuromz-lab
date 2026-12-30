/* projects.c — the Projects page. It shows one of these:
 *
 *   the list    every project that the user can see, as `neuromz project list`
 *   a project   all about the one that was chosen in the list, or on Home (project.c)
 *   a message   for this computer, which has no projects, and while there is no connection
 *
 * The list and the message scroll under the page's title, which has a line under it. */
#include "projects.h"

#include "app.h"
#include "backend/text.h"
#include "backend/rights.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

static void say(lab_projects *p, const char *text, nodis_color color) { lab_changer_say(&p->changer, text, color); }

/* -------------------------------------------------------- what is clicked */

static void on_new_project(nodis_event *ev, void *user) {
    lab_projects *p = user;
    (void)ev;
    lab_new_project_open(p->app);
}

static void on_default_used(const char *error, void *user) {
    lab_projects *p = user;
    lab_changer_end(&p->changer, error, "Your default project is the current one now");
}

static void on_use_default(nodis_event *ev, void *user) {
    static const lab_change change = {LAB_CHANGE_USE, "", "", "", 0, 0, NULL};
    lab_projects *p = user;
    (void)ev;
    if (!p->changer.waiting)
        lab_changer_start(&p->changer, "Switching to your default project…", &change, 1, on_default_used, p);
}

/* the list, as a project's details (the changer and the table ask) */
static const lab_details *known(void *page) {
    lab_projects *p = page;
    const lab_status *s = p->app->status;
    if (!s || lab_blank_is_needed(s)) return NULL;
    p->known.projects = s->projects;
    p->known.project_count = s->project_count;
    return &p->known;
}

static void allow_changes(void *page, int allowed) {
    lab_projects *p = page;
    lab_items_enable(&p->items, allowed);
    lab_enable(p->use_default, allowed);
}

/* --------------------------------------------------------------- building */

static void build_head(lab_projects *p, const nodis_theme *t) {
    p->head = lab_page_head(p->page, t);
    lab_heading(p->head, lab_page_title(LAB_PAGE_PROJECTS), t->font_title);
    lab_changer_build(&p->changer, p->head, 0, t);
    p->buttons = lab_row(p->head, "buttons");
    lab_num(p->buttons, "gap", t->spacing[2]);
    lab_check(nodis_node_create(&p->new_project, "button"));
    lab_str(p->new_project, "text", "+ New project");
    lab_on_click(p->new_project, on_new_project, p);
    lab_check(nodis_node_create(&p->use_default, "button"));
    lab_str(p->use_default, "text", "Use my default project");
    lab_str(p->use_default, "variant", "secondary");
    lab_on_click(p->use_default, on_use_default, p);
}

static void build_list(lab_projects *p, const nodis_theme *t) {
    lab_check(nodis_node_create(&p->list_view, "scroll"));
    lab_num(p->list_view, "grow", 1);
    p->content = lab_page_content(p->list_view, t);
    lab_num(p->content, "gap", t->spacing[3]);
    p->missing = lab_paragraph(p->content, "", t->warning_text);
    lab_detach(p->missing);
    lab_items_build(&p->items, LAB_ITEMS_PROJECTS, &p->changer, p->content);
}

void lab_projects_build(lab_projects *p, struct lab_app *app, nodis_node *page, const nodis_theme *t) {
    p->app = app;
    p->page = page;
    p->changer.app = app;
    p->changer.page = p;
    p->changer.about = "";
    p->changer.known = known;
    p->changer.allow = allow_changes;
    lab_clear(page); /* the title it had before */
    build_head(p, t);
    build_list(p, t);
    lab_blank_build(&p->message, app, t, "This computer has no projects",
                      "Projects are on a server. To see them, switch to a profile that has one.",
                      "The projects come with its answer.");
    lab_project_view_build(&p->one, app, t);
}

void lab_projects_free(lab_projects *p) {
    lab_items_free(&p->items);
    nodis_node_free(p->missing);
    nodis_node_free(p->use_default);
    nodis_node_free(p->new_project);
    lab_changer_free(&p->changer);
    nodis_node_free(p->head);
    nodis_node_free(p->list_view);
    lab_blank_free(&p->message);
    lab_project_view_free(&p->one);
}

/* ---------------------------------------------------------------- showing */

static void show_list(lab_projects *p, const lab_status *s) {
    const lab_project *current = NULL, *own = NULL;
    char text[200 + LAB_NAME_SIZE];
    size_t i;
    for (i = 0; i < s->project_count; i++) {
        if (!strcmp(s->projects[i].name, s->role_project)) current = &s->projects[i];
        if (s->projects[i].is_default) own = &s->projects[i];
    }
    lab_items_show(&p->items);
    lab_place(p->buttons, p->new_project, NULL, lab_may_create_project(s));
    lab_place(p->buttons, p->use_default, p->new_project, own && own != current);
    snprintf(text, sizeof text, "The current project, %s, does not exist, or this login cannot see it. Use "
                                "another one.", s->role_project);
    lab_str(p->missing, "text", text);
    lab_place(p->content, p->missing, nodis_node_first_child(p->content), !current);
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
    lab_place(p->page, p->head, NULL, view != p->one.view);
    lab_attach(p->page, view);
}

static void open_or_close(lab_projects *p, const char *name) {
    lab_project_view_open(&p->one, name);
    lab_backend_open_project(p->app->backend, name);
}

void lab_projects_show(lab_projects *p, const lab_status *s) {
    if (strcmp(lab_or_none(p->profile), lab_or_none(s->profile))) { /* another one's projects */
        lab_held_set(&p->profile, lab_or_none(s->profile));
        open_or_close(p, "");
        say(p, "", nodis_window_theme(p->app->win)->text_muted);
    }
    lab_changer_show(&p->changer, s);
    lab_table_hold(&p->items.table);
    if (lab_blank_is_needed(s)) {
        lab_blank_show(&p->message, s);
        lab_detach(p->new_project);
        lab_detach(p->use_default);
    } else {
        show_list(p, s);
    }
    lab_changer_allow(&p->changer);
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
    say(p, notice, nodis_window_theme(p->app->win)->success_text);
    open_or_close(p, "");
    choose_view(p, p->app->status);
    lab_table_focus(&p->items.table, name);
}
