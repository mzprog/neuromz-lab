/* models.c — the Models page. Under its title it shows one of these:
 *
 *   the list    the models of the current project, as `neuromz models list`, without their versions
 *   a model     all about the one that was chosen in the list, or about one of its versions (model.c)
 *   a message   for this computer, where models are files, and while there is no connection */
#include "models.h"

#include "app.h"
#include "backend/rights.h"
#include "format.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

static void say(lab_models_page *p, const char *text, nodis_color color) {
    lab_str(p->notice, "text", text);
    lab_color(p->notice, "color", color);
    lab_place(p->content, p->notice, p->panel, text[0] != '\0');
}

/* --------------------------------------------------------------- the list */

/* the loaded one is this, or a version of it */
static int is_loaded(const char *loaded, const char *name) {
    size_t n = strlen(name);
    return !strncmp(loaded, name, n) && (!loaded[n] || (loaded[n] == '@' && !strchr(name, '@')));
}

static int describe(void *user, size_t i, lab_row_text *out) {
    const lab_models_page *p = user;
    const lab_status *s = p->app->status;
    const lab_stored *x = &s->models->all[i];
    char params[32], when[32];
    if (x->is_version) return 0;
    lab_format_count(x->params, params, sizeof params);
    lab_format_time(x->changed, when, sizeof when);
    snprintf(out->name, sizeof out->name, "%s", x->name);
    if (is_loaded(s->loaded, x->name)) snprintf(out->mark, sizeof out->mark, "loaded");
    lab_format_bytes(x->size, out->value, sizeof out->value);
    snprintf(out->more, sizeof out->more, "%s parameter%s · %d version%s · %s · %s", params, x->params == 1 ? "" : "s",
             (int)x->versions, x->versions == 1 ? "" : "s", x->owner, when);
    return 1;
}

static void on_model(nodis_event *ev, void *user) { lab_models_page_open(user, lab_row_name(ev->current)); }

static void show_list(lab_models_page *p, const lab_status *s) {
    const lab_models *m = s->models;
    char text[1300];
    size_t i, count = 0;
    if (!m) return;
    for (i = 0; i < m->count; i++) count += !m->all[i].is_version;
    if (m->error[0]) snprintf(text, sizeof text, "%s", m->error);
    else if (!count) snprintf(text, sizeof text, "The project %s has no models", m->project);
    else snprintf(text, sizeof text, "%d model%s in the project %s", (int)count, count == 1 ? "" : "s", m->project);
    lab_str(p->count, "text", text);
    lab_place(p->content, p->panel, NULL, count > 0);
    lab_rows_show(&p->rows, m->count);
}

/* --------------------------------------------------------------- building */

void lab_models_page_build(lab_models_page *p, struct lab_app *app, nodis_node *page, nodis_node *new_model,
                           const nodis_theme *t) {
    p->app = app;
    p->page = page;
    p->new_model = new_model;
    p->head = nodis_node_parent(new_model);
    lab_num(page, "padding", 0); /* (the views have their own) */
    lab_num(page, "gap", t->spacing[2]);
    lab_num(p->head, "padding", t->spacing[5]);
    lab_num(p->head, "padding_bottom", 0);
    lab_check(nodis_node_create(&p->list_view, "scroll"));
    lab_num(p->list_view, "grow", 1);
    p->content = lab_node(p->list_view, "content");
    lab_num(p->content, "gap", t->spacing[4]);
    lab_pad_view(p->content, t);
    p->count = lab_paragraph(p->content, "Asking the server…", t->text_muted);
    p->notice = lab_paragraph(p->content, "", t->text_muted);
    lab_detach(p->notice);
    lab_check(nodis_node_create(&p->panel, "panel"));
    lab_rows_build(&p->rows, app->win, p->panel, describe, on_model, p);
    lab_blank_build(&p->message, app, t, "Models on this computer are files",
                      "Without a server there is no list of models: the neuromz program works on a .nmz file by its "
                      "path. To see a server's models, switch to a profile that has one.",
                      "The models come with its answer.");
    lab_model_view_build(&p->one, app, t);
}

void lab_models_page_free(lab_models_page *p) {
    nodis_node_free(p->new_model);
    nodis_node_free(p->notice);
    nodis_node_free(p->panel);
    nodis_node_free(p->list_view);
    lab_blank_free(&p->message);
    lab_model_view_free(&p->one);
}

/* ---------------------------------------------------------------- showing */

/* Put the view that is right now in the page, under its title. */
static void choose_view(lab_models_page *p, const lab_status *s) {
    nodis_node *view = lab_blank_is_needed(s) ? p->message.view : p->one.name[0] ? p->one.view : p->list_view;
    if (nodis_node_parent(view)) return;
    lab_detach(p->list_view);
    lab_detach(p->one.view);
    lab_detach(p->message.view);
    lab_attach(p->page, view);
}

/* It shows the models of another project now. */
static void start_anew(lab_models_page *p) {
    lab_model_view_open(&p->one, "");
    lab_app_follow(p->app);
    lab_rows_clear(&p->rows);
    lab_place(p->content, p->panel, NULL, 0);
    lab_str(p->count, "text", "Asking the server…");
    say(p, "", nodis_window_theme(p->app->win)->text_muted);
}

/* s is about another project. (Which one is not known without a connection: when that comes back, all is as before.) */
static int is_other(const lab_models_page *p, const lab_status *s) {
    return strcmp(p->profile, s->profile) ||
           (s->connection == LAB_CONNECTION_CONNECTED && strcmp(p->project, s->role_project));
}

void lab_models_page_show(lab_models_page *p, const lab_status *s) {
    lab_rows_hold(&p->rows);
    if (is_other(p, s)) {
        snprintf(p->profile, sizeof p->profile, "%s", s->profile);
        snprintf(p->project, sizeof p->project, "%s", s->role_project);
        start_anew(p);
    }
    lab_place(p->head, p->new_model, NULL, s->local || !s->role[0] || lab_may_make_model(s->role));
    if (lab_blank_is_needed(s)) lab_blank_show(&p->message, s);
    else show_list(p, s);
    lab_model_view_show(&p->one, s);
    choose_view(p, s);
}

void lab_models_page_open(lab_models_page *p, const char *name) {
    say(p, "", nodis_window_theme(p->app->win)->text_muted);
    lab_model_view_open(&p->one, name);
    lab_app_follow(p->app);
    lab_model_view_show(&p->one, p->app->status);
    choose_view(p, p->app->status);
    nodis_node_focus(p->one.back); /* (the row that had it is gone; an open dialog keeps it) */
}

void lab_models_page_close(lab_models_page *p, const char *notice) {
    char name[sizeof p->one.name];
    snprintf(name, sizeof name, "%.*s", (int)strcspn(p->one.name, "@"), p->one.name);
    say(p, notice, nodis_window_theme(p->app->win)->success);
    lab_model_view_open(&p->one, "");
    lab_app_follow(p->app);
    choose_view(p, p->app->status);
    lab_rows_focus(&p->rows, name);
}
