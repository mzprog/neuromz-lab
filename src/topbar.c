/* topbar.c — the bar at the top. */
#include "topbar.h"

#include "app.h"
#include "ui.h"

#include <stdio.h>

#define BAR_HEIGHT 56
#define AVATAR_SIZE 36
#define DOT_SIZE 8
#define DOT_RING 2 /* around the dot, in the bar's colour: it sets the dot off from the avatar */
#define PILL_HEIGHT 28

/* ----------------------------------------------------------- the avatar */

/* The menu opens where the bar ends, moved left by Nodis to stay in the window. */
static void on_avatar(nodis_event *ev, void *user) {
    lab_app *app = user;
    nodis_rect a = nodis_node_rect(app->topbar.avatar), bar = nodis_node_rect(app->topbar.bar);
    (void)ev;
    lab_check(nodis_window_open_menu(app->win, app->topbar.menu, a.x, bar.y + bar.h));
}

static void on_settings(nodis_event *ev, void *user) {
    (void)ev;
    lab_app_show(user, LAB_PAGE_SETTINGS);
}

static void build_avatar(lab_topbar *b, struct lab_app *app, const nodis_theme *t) {
    nodis_node *ring;
    b->avatar = lab_node(b->bar, "button");
    lab_num(b->avatar, "width", AVATAR_SIZE);
    lab_num(b->avatar, "height", AVATAR_SIZE);
    lab_num(b->avatar, "radius", AVATAR_SIZE / 2.0);
    lab_num(b->avatar, "padding", 0);
    lab_str(b->avatar, "text", "?");
    lab_str(b->avatar, "align", "end"); /* the dot: at the right, and under a spacer at the bottom */
    lab_on_click(b->avatar, on_avatar, app);
    lab_spacer(b->avatar);
    ring = lab_dot(b->avatar, DOT_SIZE + 2 * DOT_RING); /* (a border would let the dot shine through its edge) */
    lab_num(ring, "padding", DOT_RING);
    lab_color(ring, "background", t->surface);
    b->dot = lab_dot(ring, DOT_SIZE);
}

/* ------------------------------------------------------------- its menu */

/* an item that does nothing (yet): a line to read, muted */
static nodis_node *line(nodis_node *menu, const char *text) {
    nodis_node *n = lab_node(menu, "menuitem");
    lab_str(n, "text", text);
    lab_check(nodis_node_set_state(n, NODIS_STATE_DISABLED));
    return n;
}

static void build_menu(lab_topbar *b, struct lab_app *app) {
    b->menu = lab_node(b->bar, "menu");
    b->account = line(b->menu, "Not connected");
    b->role = line(b->menu, "No profile");
    lab_node(b->menu, "separator");
    b->profiles = lab_node(b->menu, "menu");
    lab_str(b->profiles, "title", "Switch profile");
    lab_node(b->menu, "separator");
    b->add_profile = line(b->menu, "Add profile…");
    b->settings = lab_node(b->menu, "menuitem");
    lab_str(b->settings, "text", "Settings");
    lab_on_click(b->settings, on_settings, app);
}

/* -------------------------------------------------------------- the bar */

void lab_topbar_build(lab_topbar *b, struct lab_app *app, nodis_node *parent, const nodis_theme *t) {
    nodis_node *name;
    b->bar = lab_row(parent, "topbar");
    lab_num(b->bar, "height", BAR_HEIGHT);
    lab_num(b->bar, "padding_left", t->spacing[4]);
    lab_num(b->bar, "padding_right", t->spacing[4]);
    lab_num(b->bar, "gap", t->spacing[3]);
    lab_color(b->bar, "background", t->surface);
    name = lab_label(b->bar, LAB_NAME);
    lab_num(name, "font_size", t->font_large);
    lab_str(name, "font_weight", "semibold");
    lab_spacer(b->bar);
    b->model = NULL;
    build_avatar(b, app, t);
    build_menu(b, app);
}

/* the pill, before the avatar */
static nodis_node *build_pill(lab_topbar *b, const nodis_theme *t) {
    nodis_node *n = NULL;
    lab_check(nodis_node_create(&n, "label"));
    lab_num(n, "height", PILL_HEIGHT);
    lab_num(n, "radius", PILL_HEIGHT / 2.0);
    lab_num(n, "padding_left", t->spacing[3]);
    lab_num(n, "padding_right", t->spacing[3]);
    lab_num(n, "border_width", 1);
    lab_color(n, "border_color", t->border);
    lab_color(n, "background", t->surface_alt);
    lab_check(nodis_node_insert_before(b->bar, n, b->avatar));
    return n;
}

void lab_topbar_set_model(lab_topbar *b, const nodis_theme *t, const char *name) {
    char text[256];
    if (!name) {
        nodis_node_free(b->model);
        b->model = NULL;
        return;
    }
    if (!b->model) b->model = build_pill(b, t);
    snprintf(text, sizeof text, "Model: %s", name);
    lab_str(b->model, "text", text);
}

void lab_topbar_set_connection(lab_topbar *b, const nodis_theme *t, lab_connection c) {
    lab_color(b->dot, "background", lab_connection_color(t, c));
}
