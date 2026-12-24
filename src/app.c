/* app.c — the window, and what changes more than one part of it. */
#include "app.h"

#include "fonts.h"
#include "ui.h"

#include <stdlib.h>

#define WINDOW_WIDTH 1280
#define WINDOW_HEIGHT 800

/* ------------------------------------------------------- the connection */

static void show_status(const lab_status *s, void *user) {
    lab_app *app = user;
    char text[320], tooltip[sizeof s->error];
    app->status = s;
    lab_connection_text(s, text, sizeof text);
    lab_connection_tooltip(s, lab_clock(), tooltip, sizeof tooltip);
    lab_app_set_connection(app, s->connection, text, tooltip);
    lab_topbar_set_account(&app->topbar, s);
}

/* the mouse comes to the connection, whose tooltip shows next: how long ago the check was, by now */
static void on_hover_connection(nodis_event *ev, void *user) {
    lab_app *app = user;
    (void)ev;
    if (app->status) show_status(app->status, app);
}

nodis_status lab_app_connect(lab_app *app, int check_interval_ms) {
    app->backend = lab_backend_start(app->win, check_interval_ms, show_status, app);
    return app->backend ? NODIS_OK : NODIS_ERR_NOMEM;
}

/* ----------------------------------------------------------- the window */

static void build(lab_app *app) {
    const nodis_theme *t = nodis_window_theme(app->win);
    nodis_node *root = nodis_window_root(app->win), *body;
    lab_topbar_build(&app->topbar, app, root, t);
    body = lab_node(root, "body");
    lab_str(body, "direction", "row");
    lab_num(body, "grow", 1);
    lab_sidemenu_build(&app->sidemenu, app, body, t);
    lab_pages_build(&app->pages, body, t);
    lab_statusbar_build(&app->statusbar, root, t);
    lab_check(nodis_node_add_handler(app->statusbar.connection, NODIS_EVENT_TYPE_HOVER_ENTER, on_hover_connection,
                                     app));
    lab_app_show(app, LAB_PAGE_HOME);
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
        lab_check(lab_fonts_load(app->win));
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
    lab_backend_stop(app->backend);
    lab_pages_free(&app->pages);
    nodis_window_free(app->win);
    free(app);
}

void lab_app_show(lab_app *app, lab_page page) {
    lab_pages_show(&app->pages, page);
    lab_sidemenu_select(&app->sidemenu, nodis_window_theme(app->win), page);
}

void lab_app_set_model(lab_app *app, const char *name) {
    lab_topbar_set_model(&app->topbar, nodis_window_theme(app->win), name);
}

void lab_app_set_connection(lab_app *app, lab_connection c, const char *text, const char *tooltip) {
    const nodis_theme *t = nodis_window_theme(app->win);
    lab_topbar_set_connection(&app->topbar, t, c);
    lab_statusbar_set_connection(&app->statusbar, t, c, text, tooltip);
}
