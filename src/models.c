/* models.c — the Models page. It shows one of these:
 *
 *   the list    the models of the current project, as `neuromz models list`, and what can be done with them (items.c)
 *   a model     all about the one that was chosen in the list, or about one of its versions (model.c)
 *   a message   for this computer, where models are files (one that was made here can be open, though), and while there
 *               is no connection
 *
 * The list and the message scroll under the page's title, which has a line under it. */
#include "models.h"

#include "app.h"
#include "backend/text.h"
#include "backend/rights.h"
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void say(lab_models_page *p, const char *text) {
    lab_changer_say(&p->changer, text, nodis_window_theme(p->app->win)->text_muted);
}

/* the models of the project in use; NULL: they are not known now */
static const lab_details *known(void *page) {
    lab_models_page *p = page;
    const lab_status *s = p->app->status;
    const lab_models *m = s && s->connection == LAB_CONNECTION_CONNECTED ? s->models : NULL;
    if (!m || m->error) return NULL;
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

/* ------------------------------------------------ files of this computer */

/* The file at this path is open, as the model that it is. */
static void open_file(lab_models_page *p, const char *path) {
    char *folder = NULL, name[LAB_NAME_SIZE]; /* (the folder whole: round 5c had 1024 bytes for it) */
    const char *file = strrchr(path, '/');
    size_t end = strlen(path);
#ifdef _WIN32
    const char *other = strrchr(path, '\\');
    if (!file || (other && other > file)) file = other;
#endif
    if (end > 4 && !strcmp(path + end - 4, ".nmz")) end -= 4;
    lab_say(&folder, "%.*s", file ? (int)(file - path) : 1, file ? path : "."); /* (all of it before the name) */
    file = file ? file + 1 : path;
    snprintf(name, sizeof name, "%.*s", (int)(end - (size_t)(file - path)), file);
    lab_app_open_file(p->app, folder ? folder : ".", name);
    free(folder);
}

/* A server's model is loaded once it is uploaded, as `load FILE` does it. */
static void on_loaded(const char *error, void *user) {
    lab_models_page *p = user;
    (void)error;
    lab_statusbar_work_ended(&p->app->statusbar);
}

static void on_files_done(void *user, const lab_chored *out, const char *text) {
    lab_models_page *p = user;
    lab_change c = {LAB_CHANGE_LOAD, NULL, "", "", 0, 0, NULL};
    if (p->app->status->local) {
        open_file(p, lab_or_none(p->files.written));
        return;
    }
    lab_changer_say(&p->changer, text, nodis_window_theme(p->app->win)->success_text);
    c.name = out->name;
    {
        char *loading = NULL; /* (the name whole: round 5c cut it at 150 bytes) */
        lab_say(&loading, "Loading %s…", out->name);
        lab_statusbar_work(&p->app->statusbar, loading ? loading : "Loading…");
        free(loading);
    }
    lab_backend_change(p->app->backend, &c, on_loaded, p);
}

static void open_form(lab_models_page *p, lab_fileform_kind kind) {
    p->files.app = p->app;
    p->files.done = on_files_done;
    p->files.user = p;
    lab_fileform_open(&p->files, kind);
}

static void on_import(nodis_event *ev, void *user) {
    lab_models_page *p = user;
    (void)ev;
    open_form(p, p->app->status->local ? LAB_FILEFORM_IMPORT_HERE : LAB_FILEFORM_IMPORT);
}

static void on_upload(nodis_event *ev, void *user) {
    (void)ev;
    open_form(user, LAB_FILEFORM_MODEL);
}

static void on_file(nodis_window *win, nodis_status status, const char *const *paths, size_t count, void *user) {
    lab_models_page *p = user;
    (void)win;
    if (status != NODIS_OK) say(p, lab_no_file_dialog());
    if (count && p->app->status->local) open_file(p, paths[0]);
}

static void on_open(nodis_event *ev, void *user) {
    static const nodis_file_filter filter = {"NeuroMZ models", "nmz"};
    lab_models_page *p = user;
    (void)ev;
    lab_check(nodis_window_open_file(p->app->win, &filter, 1, NULL, 0, on_file, p));
}

/* The server is asked for the list: that shows in its place. */
static void show_loading(lab_models_page *p, int is_loading) {
    lab_place(p->content, p->about, nodis_node_first_child(p->content), !is_loading);
    lab_place(p->content, p->loading, NULL, is_loading);
}

/* --------------------------------------------------------------- building */

static void build_head(lab_models_page *p, const nodis_theme *t) {
    p->head = lab_page_head(p->page, t);
    lab_heading(p->head, lab_page_title(LAB_PAGE_MODELS), t->font_title);
    lab_changer_build(&p->changer, p->head, 0, t);
    p->open = lab_quiet_button(p->head, "Open…");
    lab_str(p->open, "tooltip", "Open a model file of this computer");
    lab_on_click(p->open, on_open, p);
    p->import = lab_quiet_button(p->head, "Import…");
    lab_str(p->import, "tooltip", "Make a model from one of another program");
    lab_on_click(p->import, on_import, p);
    p->upload = lab_quiet_button(p->head, "Upload…");
    lab_str(p->upload, "tooltip", "Send a model file to the server");
    lab_on_click(p->upload, on_upload, p);
    p->new_model = lab_node(p->head, "button");
    lab_str(p->new_model, "text", "New model");
    lab_on_click(p->new_model, on_new_model, p->app);
    lab_detach(p->open);
    lab_detach(p->import);
    lab_detach(p->upload);
}

static void build_list(lab_models_page *p, const nodis_theme *t) {
    lab_check(nodis_node_create(&p->list_view, "scroll"));
    lab_num(p->list_view, "grow", 1);
    p->content = lab_page_content(p->list_view, t);
    lab_num(p->content, "gap", t->spacing[3]);
    p->about = lab_paragraph(p->content, "", t->text_muted);
    p->loading = lab_loading("Loading the models", t);
    p->known = lab_node(p->content, "known");
    lab_items_build(&p->items, LAB_ITEMS_CURRENT, &p->changer, p->known);
    lab_detach(p->known);
    show_loading(p, 1);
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
    build_head(p, t);
    build_list(p, t);
    lab_blank_build(&p->message, app, t, "Models on this computer are files",
                      "Without a server there is no list of models: the neuromz program works on a .nmz file by its "
                      "path. To see a server's models, switch to a profile that has one.",
                      "The models come with its answer.");
    lab_model_view_build(&p->one, app, t);
}

void lab_models_page_free(lab_models_page *p) {
    lab_items_free(&p->items);
    lab_fileform_free(&p->files);
    nodis_node_free(p->new_model);
    nodis_node_free(p->open);
    nodis_node_free(p->import);
    nodis_node_free(p->upload);
    nodis_node_free(p->known);
    nodis_node_free(p->about);
    nodis_node_free(p->loading);
    lab_changer_free(&p->changer);
    nodis_node_free(p->head);
    nodis_node_free(p->list_view);
    lab_blank_free(&p->message);
    lab_model_view_free(&p->one);
    lab_held_set(&p->folder, NULL);
}

/* ---------------------------------------------------------------- showing */

static void show_list(lab_models_page *p, const lab_status *s) {
    char text[200 + LAB_NAME_SIZE];
    if (!s->models) return;
    snprintf(text, sizeof text, "The models of the project %s", s->models->project);
    show_loading(p, 0);
    lab_str(p->about, "text", s->models->error ? s->models->error : text); /* (the server's words, whole) */
    lab_place(p->content, p->known, NULL, !s->models->error);
    lab_items_show(&p->items);
}

/* Put the view that is right now in the page. */
static void choose_view(lab_models_page *p, const lab_status *s) {
    int has_message = lab_blank_is_needed(s) && !(s->local && p->one.name[0]);
    nodis_node *view = has_message ? p->message.view : p->one.name[0] ? p->one.view : p->list_view;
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
    show_loading(p, 1);
    say(p, "");
}

/* s is about another project. (Which one is not known without a connection: when that comes back, all is as before.) */
static int is_other(const lab_models_page *p, const lab_status *s) {
    return strcmp(lab_or_none(p->profile), lab_or_none(s->profile)) ||
           (s->connection == LAB_CONNECTION_CONNECTED && strcmp(p->project, s->role_project));
}

void lab_models_page_show(lab_models_page *p, const lab_status *s) {
    int may_add;
    lab_table_hold(&p->items.table);
    lab_changer_show(&p->changer, s);
    if (is_other(p, s)) {
        lab_held_set(&p->profile, lab_or_none(s->profile));
        snprintf(p->project, sizeof p->project, "%s", s->role_project);
        start_anew(p);
    }
    may_add = !lab_blank_is_needed(s) && lab_may_add(s->role);
    lab_place(p->head, p->new_model, NULL, s->local || !s->role[0] || lab_may_add(s->role));
    lab_place(p->head, p->upload, p->new_model, may_add);
    lab_place(p->head, p->import, may_add ? p->upload : p->new_model, s->local || may_add);
    lab_place(p->head, p->open, p->import, s->local);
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
    lab_table_show_all(&p->items.table);
}

void lab_models_page_close(lab_models_page *p, const char *notice) {
    char name[sizeof p->one.name];
    snprintf(name, sizeof name, "%.*s", (int)strcspn(p->one.name, "@"), p->one.name);
    lab_changer_say(&p->changer, notice, nodis_window_theme(p->app->win)->success_text);
    go_back(p);
    lab_table_focus(&p->items.table, name);
}
