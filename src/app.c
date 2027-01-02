/* app.c — the window, and what changes more than one part of it. */
#include "app.h"

#include "assets.h"
#include "ui.h"
#include "backend/memory.h"

#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>

#include <stdio.h>
#include <stdlib.h>

/* to start with; it fits a screen of 1366 x 768, with its frame and the system's bar */
#define WINDOW_WIDTH 1280
#define WINDOW_HEIGHT 680

/* ------------------------------------------------------- the connection */

static void show_connection(lab_app *app) {
    const lab_status *s = app->status;
    size_t room = strlen(lab_or_none(s->error)) + 64; /* (the server's words, whole) */
    char text[320], *tooltip = malloc(room);
    lab_connection_text(s, text, sizeof text);
    if (tooltip) lab_connection_tooltip(s, lab_clock(), tooltip, room);
    lab_app_set_connection(app, s->connection, text, tooltip ? tooltip : "");
    free(tooltip);
}

static void show_status(const lab_status *s, void *user) {
    lab_app *app = user;
    app->status = s;
    show_connection(app);
    lab_topbar_set_account(&app->topbar, app, s);
    lab_home_show(&app->home, s);
    lab_projects_show(&app->projects, s);
    lab_models_page_show(&app->models, s);
    lab_newmodel_show(&app->new_model, s);
    lab_train_show(&app->train, s);
    lab_run_show(&app->run, s);
    lab_jobs_page_show(&app->jobs, s);
    lab_server_page_show(&app->server, s);
    lab_app_set_model(app, s->loaded[0] ? s->loaded : NULL);
    lab_settings_show(&app->settings, s);
    lab_password_show(&app->password, app, s);
}

/* While the mouse is on the connection its tooltip counts the seconds since the check: again when the next is over. */
static void count_seconds(nodis_window *win, uint64_t id, void *user) {
    lab_app *app = user;
    unsigned long long since = app->status ? lab_clock() - app->status->last_checked : 0;
    (void)id;
    if (app->status) show_connection(app);
    lab_check(nodis_window_set_timer(win, (uint32_t)(1000 - since % 1000), 0, count_seconds, app, &app->seconds));
}

static void on_enter_connection(nodis_event *ev, void *user) {
    lab_app *app = user;
    (void)ev;
    count_seconds(app->win, 0, app);
}

static void on_leave_connection(nodis_event *ev, void *user) {
    lab_app *app = user;
    (void)ev;
    lab_check(nodis_window_cancel_timer(app->win, app->seconds));
    app->seconds = 0;
}

/* The job that runs shows on the Home page only, and the models and the jobs on theirs. (A new model shall not have the
 * name of one that is there, and one of them is trained on the project's datasets.) */
void lab_app_follow(lab_app *app) {
    lab_jobs_wanted w = {0};
    const char *model, *folder; /* (whole: round 5d, it was cut at LAB_NAME_SIZE, and another model was asked for) */
    if (!app->backend) return;
    if (app->pages.current == LAB_PAGE_JOBS) lab_jobs_page_wants(&app->jobs, &w);
    lab_backend_open_jobs(app->backend, &w);
    lab_backend_open_site(app->backend, app->pages.current == LAB_PAGE_SERVER, app->server.wanted);
    lab_backend_follow_jobs(app->backend, app->pages.current == LAB_PAGE_HOME);
    if (app->pages.current == LAB_PAGE_TRAIN) {
        lab_subject_wants(&app->train.subject, &model, &folder);
        lab_backend_open_project(app->backend, app->status ? app->status->role_project : "");
        lab_backend_open_models(app->backend, 1, model, folder);
        lab_let_go(folder);
        lab_let_go(model);
        return;
    }
    if (app->pages.current == LAB_PAGE_RUN) {
        lab_subject_wants(&app->run.subject, &model, &folder);
        lab_backend_open_project(app->backend, app->status ? app->status->role_project : "");
        lab_backend_open_models(app->backend, 1, model, folder);
        lab_let_go(folder);
        lab_let_go(model);
        return;
    }
    lab_backend_open_project(app->backend, app->pages.current == LAB_PAGE_PROJECTS ? app->projects.one.name : "");
    if (app->pages.current == LAB_PAGE_NEW_MODEL) lab_backend_open_models(app->backend, 1, "", "");
    else lab_backend_open_models(app->backend, app->pages.current == LAB_PAGE_MODELS, app->models.one.name,
                                 lab_or_none(app->models.folder));
}

nodis_status lab_app_connect(lab_app *app, int check_interval_ms, int job_interval_ms) {
    app->backend = lab_backend_start(app->win, check_interval_ms, job_interval_ms, show_status, app);
    lab_app_follow(app);
    return app->backend ? NODIS_OK : NODIS_ERR_NOMEM;
}

static void switch_now(lab_app *app) {
    lab_check(!app->switching || lab_backend_switch(app->backend, app->switching) ? NODIS_ERR_NOMEM : NODIS_OK);
}

static int check_switch(lab_form *f, char **why) {
    (void)f, (void)why;
    return 0;
}

static void on_saved_then_switch(const char *error, void *user) {
    lab_form *f = user;
    if (!error) switch_now(f->app);
    lab_form_end(f, error);
}

static void save_then_switch(lab_form *f) { lab_settings_save(&f->app->settings, on_saved_then_switch, f); }

static void discard_then_switch(lab_form *f) {
    lab_settings_discard(&f->app->settings);
    switch_now(f->app);
}

void lab_app_switch(lab_app *app, const char *profile) {
    static const lab_form_kind kind = {"Save the changes in Settings?", "Save", "Saving…", check_switch,
                                       save_then_switch, NULL};
    char *text = NULL, *to = NULL; /* (whole) */
    if (!lab_copy_text(&to, profile)) to = NULL; /* (a copy first: profile may be the one that it had) */
    free(app->switching);
    app->switching = to;
    if (!lab_settings_is_changed(&app->settings)) {
        switch_now(app);
        return;
    }
    lab_say(&text, "The Settings form has changes that are not saved. Save them or discard them before switching to %s.",
            profile);
    lab_form_begin(&app->form, app, &kind, NULL);
    lab_form_say(&app->form, text ? text : "Out of memory");
    free(text);
    lab_form_buttons(&app->form, "Go back", "Discard", discard_then_switch);
    lab_form_show(&app->form);
}

/* ----------------------------------------------------------- the window */

static double larger(double a, double b) { return a > b ? a : b; }

/* The height that the screen has for the window, in the layout's units; 0: not known. */
static double screen_height(const lab_app *app) {
    SDL_Window **all = SDL_GetWindows(NULL), *window = all ? all[0] : NULL; /* (Lab has only this one) */
    SDL_Rect area = {0};
    int top = 0, bottom = 0;
    float scale = 1, density = window ? SDL_GetWindowPixelDensity(window) : 0;
    SDL_free(all);
    if (density <= 0 || !SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window), &area)) return 0;
    if (nodis_window_scale(app->win, &scale) != NODIS_OK || scale <= 0) return 0;
    SDL_GetWindowBordersSize(window, &top, NULL, &bottom, NULL); /* (0 when the system does not tell) */
    return (double)(area.h - top - bottom) * (double)density / (double)scale;
}

/* The least size of the window, in the layout's units: all of the side menu, and beside it, when it is expanded, the
 * widest thing on a page. (What is too high for a page scrolls.) On a screen that is lower than that, as with a display
 * scale of 2, the window is as high as fits, and the side menu scrolls. */
void lab_app_min_size(const lab_app *app, double *width, double *height) {
    const nodis_theme *t = nodis_window_theme(app->win);
    double screen;
    *width = lab_sidemenu_width(0) + larger(lab_home_min_width(t), lab_settings_min_width(t));
    *height = lab_topbar_height() + lab_sidemenu_min_height(t) + lab_statusbar_height();
    screen = screen_height(app);
    if (screen > 0 && screen < *height) *height = screen;
}

static void limit_size(lab_app *app) {
    double width, height;
    int w = 0, h = 0;
    lab_app_min_size(app, &width, &height);
    nodis_window_get_min_size(app->win, &w, &h);
    if (w == (int)width && h == (int)height) return;
    nodis_window_set_min_size(app->win, (int)width, (int)height); /* (a system that has none: it goes on without) */
}

/* (it may be on another screen now) */
static void on_resize(nodis_event *ev, void *user) { (void)ev, limit_size(user); }

static void build(lab_app *app) {
    const nodis_theme *t = nodis_window_theme(app->win);
    nodis_node *root = nodis_window_root(app->win), *body;
    lab_topbar_build(&app->topbar, app, root, t);
    body = lab_node(root, "body");
    lab_str(body, "direction", "row");
    lab_num(body, "grow", 1);
    lab_sidemenu_build(&app->sidemenu, app, body, t);
    lab_pages_build(&app->pages, body, t);
    lab_home_build(&app->home, app, app->pages.pages[LAB_PAGE_HOME], t);
    lab_projects_build(&app->projects, app, app->pages.pages[LAB_PAGE_PROJECTS], t);
    lab_models_page_build(&app->models, app, app->pages.pages[LAB_PAGE_MODELS], t);
    lab_newmodel_build(&app->new_model, app, app->pages.pages[LAB_PAGE_NEW_MODEL], t);
    lab_train_build(&app->train, app, app->pages.pages[LAB_PAGE_TRAIN], t);
    lab_run_build(&app->run, app, app->pages.pages[LAB_PAGE_RUN], t);
    lab_jobs_page_build(&app->jobs, app, app->pages.pages[LAB_PAGE_JOBS], t);
    lab_server_page_build(&app->server, app, app->pages.pages[LAB_PAGE_SERVER], t);
    lab_settings_build(&app->settings, app, app->pages.pages[LAB_PAGE_SETTINGS], t);
    lab_statusbar_build(&app->statusbar, root, t);
    lab_check(nodis_node_add_handler(app->statusbar.connection, NODIS_EVENT_TYPE_HOVER_ENTER, on_enter_connection,
                                     app));
    lab_check(nodis_node_add_handler(app->statusbar.connection, NODIS_EVENT_TYPE_HOVER_LEAVE, on_leave_connection,
                                     app));
    limit_size(app);
    lab_check(nodis_node_add_handler(root, NODIS_EVENT_TYPE_RESIZE, on_resize, app));
    lab_app_show(app, LAB_PAGE_HOME);
    lab_app_set_connection(app, LAB_CONNECTION_NONE, "Not connected", "Never checked");
}

nodis_status lab_app_create(lab_app **out) {
    const nodis_theme theme = nodis_theme_dark();
    lab_app *app = calloc(1, sizeof *app);
    *out = NULL;
    if (!app) return NODIS_ERR_NOMEM;
    lab_doing(lab_no_window());
    lab_check(nodis_window_create(&app->win, LAB_NAME, WINDOW_WIDTH, WINDOW_HEIGHT));
    if (app->win) {
        lab_doing("Lab's fonts and icons could not be loaded");
        lab_check(nodis_window_set_theme(app->win, &theme));
        lab_check(lab_assets_load(app->win));
        lab_doing("Lab's window could not be made");
        build(app);
    }
    lab_doing("Lab stopped working");
    if (lab_failed() != NODIS_OK) {
        lab_app_free(app);
        return lab_failed();
    }
    *out = app;
    return NODIS_OK;
}

nodis_status lab_app_run(lab_app *app) {
    lab_check(nodis_window_run(app->win));
    return lab_failed();
}

void lab_app_free(lab_app *app) {
    if (!app) return;
    free(app->switching);
    app->switching = NULL;
    lab_backend_stop(app->backend);
    app->backend = NULL; /* (round 6d: it is freed; the views that forget their questions see it is gone) */
    lab_home_free(&app->home);
    lab_projects_free(&app->projects);
    lab_models_page_free(&app->models);
    lab_newmodel_free(&app->new_model);
    lab_train_free(&app->train);
    lab_run_free(&app->run);
    lab_jobs_page_free(&app->jobs);
    lab_server_page_free(&app->server);
    lab_settings_free(&app->settings);
    lab_form_free(&app->form);
    lab_statusbar_free(&app->statusbar);
    lab_pages_free(&app->pages);
    nodis_window_free(app->win);
    free(app);
}

void lab_app_show(lab_app *app, lab_page page) {
    /* What the Jobs page has open is freed when it is left: back on it, the list shows (as from the side menu) */
    lab_page was = app->pages.current;
    if (was == LAB_PAGE_JOBS && page != LAB_PAGE_JOBS) lab_jobs_page_leave(&app->jobs);
    if (was == LAB_PAGE_TRAIN && page != LAB_PAGE_TRAIN) lab_train_leave(&app->train);
    if (was == LAB_PAGE_RUN && page != LAB_PAGE_RUN) lab_run_leave(&app->run);
    lab_pages_show(&app->pages, page);
    if (was == LAB_PAGE_JOBS && page != LAB_PAGE_JOBS) lab_jobs_page_left(&app->jobs);
    if (page == LAB_PAGE_JOBS) lab_jobs_page_enter(&app->jobs);
    lab_sidemenu_select(&app->sidemenu, nodis_window_theme(app->win), page);
    lab_app_follow(app);
    if (page == LAB_PAGE_NEW_MODEL) lab_newmodel_open(&app->new_model);
    if (page == LAB_PAGE_TRAIN) lab_train_open(&app->train);
    if (page == LAB_PAGE_RUN) lab_run_open(&app->run);
    if (was != page) lab_give_back_memory(); /* (what the page left had made is freed) */
}

void lab_app_show_top(lab_app *app, lab_page page) {
    if (page == LAB_PAGE_PROJECTS) lab_projects_leave(&app->projects);
    if (page == LAB_PAGE_MODELS) lab_models_page_leave(&app->models);
    if (page == LAB_PAGE_TRAIN) lab_train_choose(&app->train, "");
    if (page == LAB_PAGE_RUN) lab_run_choose(&app->run, "");
    if (page == LAB_PAGE_JOBS) lab_jobs_page_leave(&app->jobs);
    if (page == LAB_PAGE_SERVER) lab_server_page_leave(&app->server);
    lab_app_show(app, page);
    lab_scroll_to_top(app->pages.pages[page]);
}

void lab_app_open_model(lab_app *app, const char *name) {
    lab_app_show(app, LAB_PAGE_MODELS);
    lab_models_page_open(&app->models, name);
}

void lab_app_open_file(lab_app *app, const char *folder, const char *name) {
    lab_held_set(&app->models.folder, folder);
    lab_app_open_model(app, name);
}

void lab_app_open_train(lab_app *app, const char *model) {
    lab_train_choose(&app->train, model);
    lab_app_show(app, LAB_PAGE_TRAIN);
    lab_scroll_to_top(app->pages.pages[LAB_PAGE_TRAIN]);
}

void lab_app_open_run(lab_app *app, const char *model) {
    lab_run_choose(&app->run, model);
    lab_app_show(app, LAB_PAGE_RUN);
    lab_scroll_to_top(app->pages.pages[LAB_PAGE_RUN]);
}

void lab_app_open_job(lab_app *app, const char *id) {
    lab_app_show(app, LAB_PAGE_JOBS);
    lab_jobs_page_open(&app->jobs, id);
}

void lab_app_open_plan(lab_app *app, const lab_jobs_wanted *w) {
    lab_app_show(app, LAB_PAGE_JOBS);
    lab_jobs_page_open_plan(&app->jobs, w);
}

void lab_app_open_project(lab_app *app, const char *name) {
    lab_app_show(app, LAB_PAGE_PROJECTS);
    lab_projects_open(&app->projects, name);
}

void lab_app_set_model(lab_app *app, const char *name) {
    lab_topbar_set_model(&app->topbar, nodis_window_theme(app->win), name);
}

void lab_app_set_connection(lab_app *app, lab_connection c, const char *text, const char *tooltip) {
    const nodis_theme *t = nodis_window_theme(app->win);
    lab_topbar_set_connection(&app->topbar, t, c);
    lab_statusbar_set_connection(&app->statusbar, t, c, text, tooltip);
}
