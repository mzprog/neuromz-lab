/* topbar.c — the bar at the top. */
#include "topbar.h"

#include "app.h"
#include "backend/text.h"
#include "ui.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BAR_HEIGHT 56
#define AVATAR_SIZE 36
#define DOT_SIZE 12
#define DOT_BORDER 2 /* in the bar's colour: it sets the dot off from the avatar */
#define PILL_HEIGHT 28
#define PILL_NAME 40     /* the characters of a model's name that fit in the least window, */
#define PILL_NAME_END 14 /* and how many of them are its last ones: a version's label is there */
/* until a user, a host and a profile are known */
#define NO_LETTER "?"
#define NO_ACCOUNT "Not connected"
#define NO_PROFILE "No profile"

/* ----------------------------------------------------------- the avatar */

/* The menu opens where the bar ends, moved left by Nodis to stay in the window. */
void lab_topbar_open_menu(lab_app *app) {
    nodis_rect a = nodis_node_rect(app->topbar.avatar), bar = nodis_node_rect(app->topbar.bar);
    lab_check(nodis_window_open_menu(app->win, app->topbar.menu, a.x, bar.y + bar.h));
}

static void on_avatar(nodis_event *ev, void *user) {
    (void)ev;
    lab_topbar_open_menu(user);
}

static void on_settings(nodis_event *ev, void *user) {
    lab_app *app = user;
    (void)ev;
    lab_settings_open(&app->settings);
    lab_app_show(app, LAB_PAGE_SETTINGS);
}

static void on_server(nodis_event *ev, void *user) {
    (void)ev;
    lab_app_show_top(user, LAB_PAGE_SERVER);
}

static void on_add_profile(nodis_event *ev, void *user) {
    lab_app *app = user;
    (void)ev;
    lab_app_show(app, LAB_PAGE_SETTINGS);
    lab_settings_add(&app->settings);
}

static void build_avatar(lab_topbar *b, struct lab_app *app, const nodis_theme *t) {
    b->avatar = lab_node(b->bar, "button");
    lab_num(b->avatar, "width", AVATAR_SIZE);
    lab_num(b->avatar, "height", AVATAR_SIZE);
    lab_num(b->avatar, "radius", AVATAR_SIZE / 2.0);
    lab_num(b->avatar, "padding", 0);
    lab_str(b->avatar, "text", NO_LETTER);
    lab_str(b->avatar, "align", "end"); /* the dot: at the right, and under a spacer at the bottom */
    lab_on_click(b->avatar, on_avatar, app);
    lab_spacer(b->avatar);
    b->dot = lab_dot(b->avatar, DOT_SIZE);
    lab_num(b->dot, "border_width", DOT_BORDER);
    lab_color(b->dot, "border_color", t->surface);
}

/* ------------------------------------------------------------- its menu */

static void on_profile(nodis_event *ev, void *user) {
    const char *name = "";
    nodis_node_get_string(nodis_node_first_child(ev->current), "text", &name);
    lab_app_switch(user, name);
}

/* an item for each profile: its name, and under it where it is */
static void fill_profiles(lab_topbar *b, struct lab_app *app, const lab_status *s) {
    const nodis_theme *t = nodis_window_theme(app->win);
    size_t i;
    lab_clear(b->profiles);
    for (i = 0; i < s->profile_count; i++) {
        const lab_profile *p = &s->profiles[i];
        nodis_node *n;
        int current = !strcmp(lab_or_none(p->name), lab_or_none(s->profile));
        char text[320]; /* (a host, 253 bytes at most, and words) */
        n = lab_node(b->profiles, "menuitem");
        lab_num(n, "gap", t->spacing[0]);
        lab_label(n, lab_or_none(p->name));
        lab_check(nodis_node_set_bool(n, "checked", current));
        lab_on_click(n, on_profile, app);
        snprintf(text, sizeof text, "%s%s%s%s", p->host, p->host[0] && !p->local ? " · " : "",
                 p->local ? "" : "server", current ? " · current" : "");
        lab_muted(n, text, t);
    }
}

static void build_menu(lab_topbar *b, struct lab_app *app, const nodis_theme *t) {
    b->menu = lab_node(b->bar, "menu");
    b->account = lab_label(b->menu, NO_ACCOUNT);
    lab_str(b->account, "font_weight", "semibold");
    b->role = lab_muted(b->menu, NO_PROFILE, t);
    lab_node(b->menu, "separator");
    b->profiles = lab_node(b->menu, "menu");
    lab_str(b->profiles, "title", "Switch profile");
    lab_node(b->menu, "separator");
    b->add_profile = lab_node(b->menu, "menuitem");
    lab_str(b->add_profile, "text", "Add profile…");
    lab_on_click(b->add_profile, on_add_profile, app);
    b->server = lab_node(b->menu, "menuitem");
    lab_str(b->server, "text", lab_server_page_title(NULL));
    lab_on_click(b->server, on_server, app);
    b->settings = lab_node(b->menu, "menuitem");
    lab_str(b->settings, "text", "Settings");
    lab_on_click(b->settings, on_settings, app);
}

/* -------------------------------------------------------------- the bar */

double lab_topbar_height(void) { return BAR_HEIGHT + LAB_LINE; }

void lab_topbar_build(lab_topbar *b, struct lab_app *app, nodis_node *parent, const nodis_theme *t) {
    nodis_node *name;
    b->bar = lab_row(parent, "topbar");
    lab_num(b->bar, "height", lab_topbar_height());
    lab_num(b->bar, "padding_bottom", LAB_LINE);
    lab_border(b->bar, "border_bottom", t);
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
    build_menu(b, app, t);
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
    int length = name ? (int)strlen(name) : 0;
    if (!name) {
        nodis_node_free(b->model);
        b->model = NULL;
        return;
    }
    if (!b->model) b->model = build_pill(b, t);
    if (length > PILL_NAME)
        snprintf(text, sizeof text, "Model: %.*s…%s", PILL_NAME - PILL_NAME_END, name, name + length - PILL_NAME_END);
    else snprintf(text, sizeof text, "Model: %s", name);
    lab_str(b->model, "text", text);
    lab_str(b->model, "tooltip", name);
}

void lab_topbar_set_connection(lab_topbar *b, const nodis_theme *t, lab_connection c) {
    lab_color(b->dot, "background", lab_connection_color(t, c));
}

/* the first letter of a name, a capital; NO_LETTER for "" */
static void first_letter(const char *name, char *out, size_t n) {
    const char *end = name;
    Uint32 c = SDL_StepUTF8(&end, NULL);
    if (c) snprintf(out, n, "%.*s", (int)(end - name), name);
    else snprintf(out, n, NO_LETTER);
    out[0] = (char)SDL_toupper((unsigned char)out[0]);
}

/* "first<between>second", or the one there is, or `none`: n's text, whole */
static void join(nodis_node *n, const char *first, const char *between, const char *second, const char *none) {
    char *text = NULL;
    lab_say(&text, "%s%s%s", first, first[0] && second[0] ? between : "", second);
    lab_str(n, "text", text && text[0] ? text : none);
    free(text);
}

void lab_topbar_set_account(lab_topbar *b, struct lab_app *app, const lab_status *s) {
    char text[512];
    first_letter(s->user, text, sizeof text);
    lab_str(b->avatar, "text", text);
    join(b->account, s->host[0] && !s->local ? s->user : "", "@", s->host, NO_ACCOUNT);
    join(b->role, s->local ? "local" : s->role, " · ", lab_or_none(s->profile), NO_PROFILE);
    lab_str(b->server, "text", lab_server_page_title(s));
    fill_profiles(b, app, s);
}
