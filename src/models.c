/* models.c — the Models page. It shows one of these:
 *
 *   the list    the models of the current project, as `neuromz models list`, and what can be done with them (items.c)
 *   a model     all about the one that was chosen in the list, or about one of its versions (model.c)
 *   a message   for this computer, where models are files, and while there is no connection
 *
 * The list and the message scroll under the page's title, which has a line under it. */
#include "models.h"

#include "app.h"
#include "backend/rights.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

static void say(lab_models_page *p, const char *text) {
    lab_changer_say(&p->changer, text, nodis_window_theme(p->app->win)->text_muted);
}

/* the models of the project in use; NULL: they are not known now */
static const lab_details *known(void *page) {
    lab_models_page *p = page;
    const lab_status *s = p->app->status;
    const lab_models *m = s && s->connection == LAB_CONNECTION_CONNECTED ? s->models : NULL;
    if (!m || m->error[0]) return NULL;
    snprintf(p->list.name, sizeof p->list.name, "%s", m->project);
    snprintf(p->list.role, sizeof p->list.role, "%s", s->role);
    p->list.models = m->all;
    p->list.model_count = m->count;
    return &p->list;
}

static void allow_changes(void *page, int allowed) {
    lab_models_page *p = page;
    lab_items_enable(&p->items, allowed);
}

static void on_new_model(nodis_event *ev, void *user) {
    (void)ev;
    lab_app_show(user, LAB_PAGE_NEW_MODEL);
}

/* --------------------------------------------------------------- building */

static void build_head(lab_models_page *p, const nodis_theme *t) {
    lab_check(nodis_node_create(&p->head, "head"));
    lab_str(p->head, "direction", "row");
    lab_str(p->head, "align", "center");
    lab_num(p->head, "gap", t->spacing[4]);
    lab_num(p->head, "padding", t->spacing[5]);
    lab_num(p->head, "padding_top", t->spacing[4]);
    lab_num(p->head, "padding_bottom", t->spacing[4] + LAB_LINE);
    lab_border(p->head, "border_bottom", t);
    lab_heading(p->head, lab_page_title(LAB_PAGE_MODELS), t->font_title);
    p->changer.outcome = lab_paragraph(p->head, "", t->text_muted);
    lab_num(p->changer.outcome, "grow", 1);
    p->new_model = lab_node(p->head, "button");
    lab_str(p->new_model, "text", "New model");
    lab_on_click(p->new_model, on_new_model, p->app);
}

static void build_list(lab_models_page *p, const nodis_theme *t) {
    lab_check(nodis_node_create(&p->list_view, "scroll"));
    lab_num(p->list_view, "grow", 1);
    p->content = lab_node(p->list_view, "content");
    lab_num(p->content, "padding", t->spacing[5]);
    lab_num(p->content, "padding_top", t->spacing[4]);
    lab_num(p->content, "gap", t->spacing[3]);
    p->about = lab_paragraph(p->content, "Asking the server…", t->text_muted);
    p->known = lab_node(p->content, "known");
    lab_items_build(&p->items, LAB_ITEMS_CURRENT, &p->changer, p->known, t);
    lab_detach(p->known);
}

void lab_models_page_build(lab_models_page *p, struct lab_app *app, nodis_node *page, const nodis_theme *t) {
    p->app = app;
    p->page = page;
    p->changer.app = app;
    p->changer.page = p;
    p->changer.about = p->project;
    p->changer.known = known;
    p->changer.allow = allow_changes;
    lab_clear(page); /* the title it had before */
    lab_num(page, "padding", 0);
    lab_num(page, "gap", 0);
    build_head(p, t);
    build_list(p, t);
    lab_blank_build(&p->message, app, t, "Models on this computer are files",
                      "Without a server there is no list of models: the neuromz program works on a .nmz file by its "
                      "path. To see a server's models, switch to a profile that has one.",
                      "The models come with its answer.");
    lab_model_view_build(&p->one, app, t);
    lab_attach(page, p->head);
}

void lab_models_page_free(lab_models_page *p) {
    lab_items_free(&p->items);
    nodis_node_free(p->new_model);
    nodis_node_free(p->known);
    nodis_node_free(p->head);
    nodis_node_free(p->list_view);
    lab_blank_free(&p->message);
    lab_model_view_free(&p->one);
}

/* ---------------------------------------------------------------- showing */

static void show_list(lab_models_page *p, const lab_status *s) {
    char text[1300];
    if (!s->models) return;
    if (s->models->error[0]) snprintf(text, sizeof text, "%s", s->models->error);
    else snprintf(text, sizeof text, "The models of the project %s", s->models->project);
    lab_str(p->about, "text", text);
    lab_place(p->content, p->known, NULL, !s->models->error[0]);
    lab_items_show(&p->items);
}

/* Put the view that is right now in the page. */
static void choose_view(lab_models_page *p, const lab_status *s) {
    nodis_node *view = lab_blank_is_needed(s) ? p->message.view : p->one.name[0] ? p->one.view : p->list_view;
    if (nodis_node_parent(view)) return;
    lab_detach(p->list_view);
    lab_detach(p->one.view);
    lab_detach(p->message.view);
    lab_place(p->page, p->head, NULL, view != p->one.view);
    lab_attach(p->page, view);
}

/* It shows the models of another project now. */
static void start_anew(lab_models_page *p) {
    lab_model_view_open(&p->one, "");
    lab_app_follow(p->app);
    lab_table_reset(&p->items.table);
    lab_place(p->content, p->known, NULL, 0);
    lab_str(p->about, "text", "Asking the server…");
    say(p, "");
}

/* s is about another project. (Which one is not known without a connection: when that comes back, all is as before.) */
static int is_other(const lab_models_page *p, const lab_status *s) {
    return strcmp(p->profile, s->profile) ||
           (s->connection == LAB_CONNECTION_CONNECTED && strcmp(p->project, s->role_project));
}

void lab_models_page_show(lab_models_page *p, const lab_status *s) {
    lab_table_hold(&p->items.table);
    lab_changer_show(&p->changer, s);
    if (is_other(p, s)) {
        snprintf(p->profile, sizeof p->profile, "%s", s->profile);
        snprintf(p->project, sizeof p->project, "%s", s->role_project);
        start_anew(p);
    }
    lab_place(p->head, p->new_model, NULL, s->local || !s->role[0] || lab_may_add(s->role));
    if (lab_blank_is_needed(s)) lab_blank_show(&p->message, s);
    else if (!p->one.name[0]) show_list(p, s);
    lab_changer_allow(&p->changer);
    lab_model_view_show(&p->one, s);
    choose_view(p, s);
}

void lab_models_page_open(lab_models_page *p, const char *name) {
    say(p, "");
    lab_model_view_open(&p->one, name);
    lab_app_follow(p->app);
    lab_model_view_show(&p->one, p->app->status);
    choose_view(p, p->app->status);
    nodis_node_focus(p->one.back); /* (the row that had it is gone; an open dialog keeps it) */
}

static void go_back(lab_models_page *p) {
    lab_model_view_open(&p->one, "");
    lab_app_follow(p->app);
    show_list(p, p->app->status);
    choose_view(p, p->app->status);
}

void lab_models_page_leave(lab_models_page *p) {
    if (p->one.name[0]) {
        say(p, "");
        go_back(p);
    }
    lab_table_first_page(&p->items.table);
}

void lab_models_page_close(lab_models_page *p, const char *notice) {
    char name[sizeof p->one.name];
    snprintf(name, sizeof name, "%.*s", (int)strcspn(p->one.name, "@"), p->one.name);
    lab_changer_say(&p->changer, notice, nodis_window_theme(p->app->win)->success);
    go_back(p);
    lab_table_focus(&p->items.table, name);
}
