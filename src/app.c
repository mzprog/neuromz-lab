/* app.c — the window, and what changes more than one part of it. */
#include "app.h"

#include "assets.h"
#include "ui.h"

#include <SDL3/SDL.h>

#include <stdlib.h>

#define WINDOW_WIDTH 1280
#define WINDOW_HEIGHT 800

/* ------------------------------------------------------- the connection */

static void show_connection(lab_app *app) {
    const lab_status *s = app->status;
    char text[320], tooltip[sizeof s->error];
    lab_connection_text(s, text, sizeof text);
    lab_connection_tooltip(s, lab_clock(), tooltip, sizeof tooltip);
    lab_app_set_connection(app, s->connection, text, tooltip);
}

static void show_status(const lab_status *s, void *user) {
    lab_app *app = user;
    app->status = s;
    show_connection(app);
    lab_topbar_set_account(&app->topbar, app, s);
    lab_home_show(&app->home, s);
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

/* the jobs show on the Home page only */
static void follow_jobs(lab_app *app) {
    if (app->backend) lab_backend_follow_jobs(app->backend, app->pages.current == LAB_PAGE_HOME);
}

nodis_status lab_app_connect(lab_app *app, int check_interval_ms, int job_interval_ms) {
    app->backend = lab_backend_start(app->win, check_interval_ms, job_interval_ms, show_status, app);
    follow_jobs(app);
    return app->backend ? NODIS_OK : NODIS_ERR_NOMEM;
}

void lab_app_switch(lab_app *app, const char *profile) {
    lab_check(lab_backend_switch(app->backend, profile) ? NODIS_ERR_NOMEM : NODIS_OK);
}

/* ------------------------------------------------------ the window's size */

static double display_scale(void) {
    SDL_Window **all = SDL_GetWindows(NULL);
    float scale = all && all[0] ? SDL_GetWindowDisplayScale(all[0]) : 0;
    SDL_free(all);
    return scale > 0 ? (double)scale : 1;
}

void lab_app_fit(lab_app *app) {
    double menu = 0;
    nodis_node_get_number(app->sidemenu.bar, "width", &menu);
    lab_home_set_width(&app->home, (double)nodis_node_rect(nodis_window_root(app->win)).w / display_scale() - menu -
                                       LAB_LINE_WIDTH);
    if (app->status) lab_home_show(&app->home, app->status);
}

static void fit(void *user) { lab_app_fit(user); }

/* Nodis has no event for it (NODIS-NOTES.md). The window itself takes the new size after this, before it calls fit. */
static bool SDLCALL on_sdl_event(void *user, SDL_Event *ev) {
    lab_app *app = user;
    if (ev->type == SDL_EVENT_WINDOW_RESIZED || ev->type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
        ev->type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED)
        nodis_window_post(app->win, fit, app);
    return true;
}

/* ----------------------------------------------------------- the window */

static void build(lab_app *app) {
    const nodis_theme *t = nodis_window_theme(app->win);
    nodis_node *root = nodis_window_root(app->win), *body;
    lab_topbar_build(&app->topbar, app, root, t);
    lab_line(root, "height", t);
    body = lab_node(root, "body");
    lab_str(body, "direction", "row");
    lab_num(body, "grow", 1);
    lab_sidemenu_build(&app->sidemenu, app, body, t);
    lab_line(body, "width", t);
    lab_pages_build(&app->pages, body, t);
    lab_home_build(&app->home, app, app->pages.pages[LAB_PAGE_HOME], t);
    lab_line(root, "height", t);
    lab_statusbar_build(&app->statusbar, root, t);
    lab_check(nodis_node_add_handler(app->statusbar.connection, NODIS_EVENT_TYPE_HOVER_ENTER, on_enter_connection,
                                     app));
    lab_check(nodis_node_add_handler(app->statusbar.connection, NODIS_EVENT_TYPE_HOVER_LEAVE, on_leave_connection,
                                     app));
    lab_app_show(app, LAB_PAGE_HOME);
    lab_app_fit(app);
    lab_check(SDL_AddEventWatch(on_sdl_event, app) ? NODIS_OK : NODIS_ERR_NOMEM);
    lab_app_set_connection(app, LAB_CONNECTION_NONE, "Not connected", "Never checked");
}

nodis_status lab_app_create(lab_app **out) {
    const nodis_theme theme = nodis_theme_dark();
    lab_app *app = calloc(1, sizeof *app);
    *out = NULL;
    if (!app) return NODIS_ERR_NOMEM;
    lab_check(nodis_window_create(&app->win, LAB_NAME, WINDOW_WIDTH, WINDOW_HEIGHT));
    if (app->win) {
        lab_check(nodis_window_set_theme(app->win, &theme));
        lab_check(lab_assets_load(app->win));
        build(app);
    }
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
    SDL_RemoveEventWatch(on_sdl_event, app);
    lab_backend_stop(app->backend);
    lab_home_free(&app->home);
    lab_pages_free(&app->pages);
    nodis_window_free(app->win);
    free(app);
}

void lab_app_show(lab_app *app, lab_page page) {
    lab_pages_show(&app->pages, page);
    lab_sidemenu_select(&app->sidemenu, nodis_window_theme(app->win), page);
    follow_jobs(app);
}

void lab_app_set_model(lab_app *app, const char *name) {
    lab_topbar_set_model(&app->topbar, nodis_window_theme(app->win), name);
}

void lab_app_set_connection(lab_app *app, lab_connection c, const char *text, const char *tooltip) {
    const nodis_theme *t = nodis_window_theme(app->win);
    lab_topbar_set_connection(&app->topbar, t, c);
    lab_statusbar_set_connection(&app->statusbar, t, c, text, tooltip);
}
