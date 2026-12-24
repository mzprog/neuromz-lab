/* smoke_test.c — the app from its start to its end: its window opens, the user goes through the pages, collapses
 * and expands the menu, opens and closes the avatar's menu, and closes the window.
 *
 * The input is SDL events, through the app's own loop. Each step below runs on that loop once the input of the step
 * before it was handled and the window laid out and drawn. CTest gives SDL's dummy video driver: no display. */
#include "app.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <string.h>

#define COUNT(a) (sizeof(a) / sizeof(a)[0])

static lab_app *app;
static const nodis_theme *theme;
static int checks, failures;

#define CHECK(cond) check_at((cond) != 0, #cond, __FILE__, __LINE__)
static void check_at(int ok, const char *what, const char *file, int line) {
    checks++;
    if (ok) return;
    fprintf(stderr, "%s:%d: FAIL: %s\n", file, line, what);
    failures++;
}

/* ------------------------------------------------------------------ input */

static SDL_WindowID window_id(void) {
    SDL_Window **all = SDL_GetWindows(NULL);
    SDL_WindowID id = all && all[0] ? SDL_GetWindowID(all[0]) : 0;
    SDL_free(all);
    return id;
}

/* (the dummy driver's display has the scale 1: a node's pixels are the mouse's) */
static void mouse_to(const nodis_node *n) {
    nodis_rect r = nodis_node_rect(n);
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.windowID = window_id();
    e.motion.x = r.x + r.w / 2, e.motion.y = r.y + r.h / 2;
    CHECK(SDL_PushEvent(&e));
}

static void click(const nodis_node *n) {
    nodis_rect r = nodis_node_rect(n);
    SDL_Event e;
    int down;
    mouse_to(n);
    for (down = 1; down >= 0; down--) {
        SDL_zero(e);
        e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        e.button.windowID = window_id();
        e.button.button = SDL_BUTTON_LEFT;
        e.button.down = down != 0;
        e.button.clicks = 1;
        e.button.x = r.x + r.w / 2, e.button.y = r.y + r.h / 2;
        CHECK(SDL_PushEvent(&e));
    }
}

static void press(SDL_Keycode key) {
    SDL_Event e;
    int down;
    for (down = 1; down >= 0; down--) {
        SDL_zero(e);
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.windowID = window_id();
        e.key.key = key;
        e.key.down = down != 0;
        CHECK(SDL_PushEvent(&e));
    }
}

/* ----------------------------------------------------------------- checks */

static int says(const nodis_node *n, const char *key, const char *want) {
    const char *s = NULL;
    if (nodis_node_get_string(n, key, &s) == NODIS_OK && strcmp(s, want) == 0) return 1;
    fprintf(stderr, "  \"%s\" is \"%s\", expected \"%s\"\n", key, s ? s : "(not set)", want);
    return 0;
}

static int has_color(const nodis_node *n, nodis_color want) {
    nodis_color c = {0, 0, 0, 0};
    return nodis_node_get_color(n, "background", &c) == NODIS_OK && memcmp(&c, &want, sizeof c) == 0;
}

static int is_open(const nodis_node *menu) { return (nodis_node_state(menu) & NODIS_STATE_OPEN) != 0; }

/* the page shows, alone, with its title, and its entry alone is highlighted (none for the Settings page) */
static void check_page(lab_page page) {
    nodis_node *shown = nodis_node_first_child(app->pages.area);
    int i;
    CHECK(shown == app->pages.pages[page] && nodis_node_child_count(app->pages.area) == 1);
    CHECK(says(nodis_node_first_child(shown), "text", lab_page_title(page)));
    for (i = 0; i < LAB_PAGE_MENU_COUNT; i++)
        CHECK(has_color(app->sidemenu.entries[i].button, i == (int)page ? theme->accent : theme->surface));
}

static void check_connection(nodis_color color, const char *text, const char *tooltip) {
    CHECK(has_color(app->topbar.dot, color));
    CHECK(has_color(app->statusbar.dot, color));
    CHECK(says(app->statusbar.text, "text", text));
    CHECK(says(app->statusbar.connection, "tooltip", tooltip));
}

/* ------------------------------------------------------------------ steps */

static void at_start(void) {
    static const char *const names[] = {"Home", "Projects", "Models", "New model", "Train", "Jobs", "Try"};
    nodis_rect root = nodis_node_rect(nodis_window_root(app->win)), top = nodis_node_rect(app->topbar.bar),
               bottom = nodis_node_rect(app->statusbar.bar), menu = nodis_node_rect(app->sidemenu.bar),
               area = nodis_node_rect(app->pages.area), avatar = nodis_node_rect(app->topbar.avatar),
               dot = nodis_node_rect(app->topbar.dot);
    size_t i;
    CHECK(top.y == 0 && top.w == root.w && top.h == 56);
    CHECK(bottom.h == 32 && bottom.w == root.w && bottom.y + bottom.h == root.h);
    CHECK(menu.x == 0 && menu.y == 56 && menu.y + menu.h == bottom.y);
    CHECK(area.x == menu.w && area.x + area.w == root.w && area.h == menu.h);
    CHECK(avatar.w == avatar.h && avatar.x + avatar.w <= root.w);
    CHECK(dot.x > avatar.x + avatar.w / 2 && dot.x + dot.w <= avatar.x + avatar.w); /* at its bottom right */
    CHECK(dot.y > avatar.y + avatar.h / 2 && dot.y + dot.h <= avatar.y + avatar.h);
    CHECK(says(app->topbar.avatar, "text", "?"));
    CHECK(app->topbar.model == NULL);
    CHECK(COUNT(names) == LAB_PAGE_MENU_COUNT);
    for (i = 0; i < COUNT(names); i++) CHECK(says(app->sidemenu.entries[i].label, "text", names[i]));
    CHECK(nodis_node_rect(app->sidemenu.entries[0].label).w > 0); /* (the fonts are there) */
    check_page(LAB_PAGE_HOME);
    check_connection(theme->danger, "Not connected", "Never checked");
}

static int visited; /* the page of the side menu clicked last */
static void next_page(void) {
    visited = (visited + 1) % LAB_PAGE_MENU_COUNT;
    click(app->sidemenu.entries[visited].button);
}
static void on_next_page(void) {
    check_page((lab_page)visited);
    next_page();
}

static void click_toggle(void) {
    check_page((lab_page)visited);
    click(app->sidemenu.entries[LAB_SIDEMENU_TOGGLE].button);
}

static float expanded_width;
static void at_expanded(void) {
    expanded_width = nodis_node_rect(app->sidemenu.bar).w;
    click_toggle();
}

static void at_collapsed(void) {
    static const char *const marks[] = {"H", "P", "M", "N", "T", "J", "T", "»"};
    nodis_rect menu = nodis_node_rect(app->sidemenu.bar);
    size_t i;
    CHECK(app->sidemenu.collapsed && menu.w < expanded_width / 2);
    CHECK(nodis_node_rect(app->pages.area).x == menu.w);
    CHECK(COUNT(marks) == COUNT(app->sidemenu.entries));
    for (i = 0; i < COUNT(marks); i++) CHECK(says(app->sidemenu.entries[i].label, "text", marks[i]));
    CHECK(says(app->sidemenu.entries[LAB_PAGE_TRY].button, "tooltip", "Try"));
    next_page(); /* (the entries work in the strip too) */
}

static void at_expanded_again(void) {
    CHECK(!app->sidemenu.collapsed && nodis_node_rect(app->sidemenu.bar).w == expanded_width);
    CHECK(says(app->sidemenu.entries[LAB_PAGE_TRY].label, "text", "Try"));
    CHECK(says(app->sidemenu.entries[LAB_PAGE_TRY].button, "tooltip", ""));
}

static void click_avatar(void) {
    CHECK(!is_open(app->topbar.menu));
    click(app->topbar.avatar);
}

static void escape_menu(void) {
    CHECK(is_open(app->topbar.menu));
    press(SDLK_ESCAPE);
}

/* a press outside an open menu closes it, and does nothing else */
static void click_outside_menu(void) {
    CHECK(is_open(app->topbar.menu));
    click(app->sidemenu.entries[LAB_PAGE_JOBS].button);
}

static void click_avatar_to_close(void) {
    CHECK(is_open(app->topbar.menu));
    click(app->topbar.avatar);
}

/* Settings is the last item */
static void choose_settings(void) {
    CHECK(is_open(app->topbar.menu));
    CHECK(app->pages.current == (lab_page)visited);
    press(SDLK_END);
    press(SDLK_RETURN);
}

static void at_settings(void) {
    CHECK(!is_open(app->topbar.menu));
    check_page(LAB_PAGE_SETTINGS);
    visited = LAB_PAGE_HOME;
    click(app->sidemenu.entries[visited].button);
}

static void load_model(void) {
    check_page(LAB_PAGE_HOME);
    lab_app_set_model(app, "tiny");
    lab_app_set_connection(app, LAB_CONNECTION_CONNECTING, "Connecting…", "Checking now");
}

static void unload_model(void) {
    nodis_rect pill = nodis_node_rect(app->topbar.model);
    CHECK(says(app->topbar.model, "text", "Model: tiny"));
    CHECK(pill.w > 0 && pill.x + pill.w < nodis_node_rect(app->topbar.avatar).x);
    check_connection(theme->warning, "Connecting…", "Checking now");
    lab_app_set_model(app, "small"); /* (the pill there is) */
    CHECK(says(app->topbar.model, "text", "Model: small"));
    lab_app_set_model(app, NULL);
    CHECK(app->topbar.model == NULL);
    lab_app_set_connection(app, LAB_CONNECTION_CONNECTED, "Connected", "Checked now");
    check_connection(theme->success, "Connected", "Checked now");
}

static void hover_connection(void) { mouse_to(app->statusbar.connection); }

/* the tooltip shows after half a second: it is drawn in the pass this one runs in, and the last ones with it */
static void wait_for_tooltip(void) {
    CHECK(nodis_node_state(app->statusbar.connection) & NODIS_STATE_HOVER);
    SDL_Delay(600);
}

static void close_window(void) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    e.window.windowID = window_id();
    CHECK(SDL_PushEvent(&e));
}

static void (*const steps[])(void) = {
    at_start, next_page, on_next_page, on_next_page, on_next_page, on_next_page, on_next_page, /* to the last page */
    at_expanded, at_collapsed, click_toggle, at_expanded_again,
    click_avatar, escape_menu, click_avatar, click_outside_menu, click_avatar, click_avatar_to_close,
    click_avatar, choose_settings, at_settings,
    load_model, unload_model, hover_connection, wait_for_tooltip, close_window,
};

/* Run a step in every second pass of the loop, from its second one on: the pass between two steps handles the input
 * of the first, then lays out and draws. What is posted while a pass runs waits for the next. */
#define PASSES (2 * COUNT(steps))
static size_t passes;
static void on_pass(void *user) {
    (void)user;
    if (passes % 2) steps[passes / 2]();
    if (++passes < PASSES) CHECK(nodis_window_post(app->win, on_pass, NULL) == NODIS_OK);
}

int main(void) {
    nodis_status s = lab_app_create(&app);
    if (s != NODIS_OK) {
        fprintf(stderr, "smoke: the app does not start: %s: %s\n", nodis_status_str(s), nodis_last_error());
        return 1;
    }
    theme = nodis_window_theme(app->win);
    CHECK(strcmp(SDL_GetCurrentVideoDriver(), "dummy") == 0);
    CHECK(nodis_window_post(app->win, on_pass, NULL) == NODIS_OK);
    CHECK(lab_app_run(app) == NODIS_OK);
    CHECK(passes == PASSES); /* it ended by the last step, not before */
    lab_app_free(app);
    SDL_Quit();
    printf("smoke: %d steps, %d checks, %d failed\n", (int)COUNT(steps), checks, failures);
    return failures != 0;
}
