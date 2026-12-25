/* smoke_test.c — the app from its start to its end: its window opens, the user goes through the pages, collapses
 * and expands the menu, opens and closes the avatar's menu, reads the connection's tooltip, and closes the window.
 *
 * The input is SDL events, through the app's own loop. Each step below runs on that loop once the input of the step
 * before it was handled and the window laid out and drawn. CTest gives SDL's dummy video driver: no display. */
#include "app.h"
#include "testing.h"

#include "ui.h"

#include <stdio.h>
#include <string.h>

static lab_app *app;
static const nodis_theme *theme;

static const char *const names[] = {"Home", "Projects", "Models", "Train", "Jobs", "Run"};
static const char *const icons[] = {"house", "folder", "box", "play", "list", "zap"};

/* ----------------------------------------------------------------- checks */

static int is_open(const nodis_node *menu) { return (nodis_node_state(menu) & NODIS_STATE_OPEN) != 0; }

static void check_border(const nodis_node *n, const char *side);

/* the page shows, alone, with its title and the line under it (Home's comes with a connection), and its entry alone is
 * highlighted (none for a page not in the menu) */
static void check_page(lab_page page) {
    nodis_node *shown = nodis_node_first_child(app->pages.area), *title = shown; /* (what comes first in it) */
    int i, has_way = page == LAB_PAGE_NEW_MODEL || page == LAB_PAGE_TRAIN || page == LAB_PAGE_RUN;
    CHECK(shown == app->pages.pages[page] && nodis_node_child_count(app->pages.area) == 1);
    while (nodis_node_first_child(title)) title = nodis_node_first_child(title);
    CHECK(says(title, "text", lab_page_title(has_way ? LAB_PAGE_MODELS : page))); /* (the way back) */
    if (page != LAB_PAGE_HOME) check_border(nodis_node_first_child(shown), "border_bottom");
    for (i = 0; i < LAB_PAGE_MENU_COUNT; i++)
        CHECK(has_color(app->sidemenu.entries[i].button, i == (int)page ? theme->surface_alt : theme->surface));
}

static void check_connection(nodis_color color, const char *text, const char *tooltip) {
    CHECK(has_color(app->topbar.dot, color));
    CHECK(has_color(app->statusbar.dot, color));
    CHECK(says(app->statusbar.text, "text", text));
    CHECK(says(app->statusbar.connection, "tooltip", tooltip));
}

/* what the window shows there now, to free with SDL_DestroySurface */
static SDL_Surface *picture(nodis_rect r) {
    const SDL_Rect area = {(int)r.x, (int)r.y, (int)r.w, (int)r.h};
    SDL_Window **all = SDL_GetWindows(NULL);
    SDL_Surface *s = SDL_RenderReadPixels(SDL_GetRenderer(all[0]), &area);
    SDL_free(all);
    CHECK(s != NULL);
    return s;
}

static int same_color(SDL_Surface *a, int ax, int ay, SDL_Surface *b, int bx, int by) {
    Uint8 p[4], q[4];
    SDL_ReadSurfacePixel(a, ax, ay, &p[0], &p[1], &p[2], &p[3]);
    SDL_ReadSurfacePixel(b, bx, by, &q[0], &q[1], &q[2], &q[3]);
    return memcmp(p, q, sizeof p) == 0;
}

/* something is drawn in the 36 pixels at the left of n, on its background */
static int shows_icon(const nodis_node *n) {
    nodis_rect r = nodis_node_rect(n);
    SDL_Surface *s;
    int x, y, ink = 0;
    r.x += 4, r.y += 4, r.w = 32, r.h -= 8; /* (without its round corners) */
    s = picture(r);
    for (y = 0; s && y < s->h; y++)
        for (x = 0; x < s->w; x++) ink += !same_color(s, x, y, s, 0, 0);
    SDL_DestroySurface(s);
    return ink > 20;
}

/* a pixel there has this very colour */
static int shows_color(nodis_rect r, nodis_color want) {
    SDL_Surface *s = picture(r);
    int x, y, found = 0;
    for (y = 0; s && y < s->h; y++)
        for (x = 0; x < s->w; x++) {
            Uint8 p[4];
            SDL_ReadSurfacePixel(s, x, y, &p[0], &p[1], &p[2], &p[3]);
            found += p[0] == want.r && p[1] == want.g && p[2] == want.b;
        }
    SDL_DestroySurface(s);
    return found > 0;
}

/* Every pixel there has this very colour. */
static int is_all(nodis_rect r, nodis_color want) {
    SDL_Surface *s = picture(r);
    int x, y, other = 0;
    for (y = 0; s && y < s->h; y++)
        for (x = 0; x < s->w; x++) {
            Uint8 p[4];
            SDL_ReadSurfacePixel(s, x, y, &p[0], &p[1], &p[2], &p[3]);
            other += p[0] != want.r || p[1] != want.g || p[2] != want.b;
        }
    SDL_DestroySurface(s);
    return s && !other;
}

/* n has a border of 1 pixel at this side alone, and it shows along the whole of it */
static void check_border(const nodis_node *n, const char *side) {
    static const char *const sides[] = {"border_top", "border_right", "border_bottom", "border_left"};
    nodis_rect r = nodis_node_rect(n);
    nodis_color color = {0};
    size_t i;
    for (i = 0; i < COUNT(sides); i++) {
        double width = 0;
        nodis_node_get_number(n, sides[i], &width);
        CHECK(width == !strcmp(sides[i], side));
    }
    CHECK(nodis_node_get_color(n, "border_color", &color) == NODIS_OK && !memcmp(&color, &theme->border, sizeof color));
    if (!strcmp(side, "border_bottom")) r.y += r.h - 1;
    if (!strcmp(side, "border_right")) r.x += r.w - 1;
    if (!strcmp(side, "border_right")) r.w = 1;
    else r.h = 1;
    CHECK(is_all(r, theme->border));
}

/* the lines between the parts are borders of the three bars: nothing else is between them */
static void check_borders(void) {
    nodis_node *root = nodis_window_root(app->win), *body = nodis_node_parent(app->sidemenu.bar);
    CHECK(nodis_node_child_count(root) == 3 && nodis_node_child_count(body) == 2);
    CHECK(nodis_node_next_sibling(app->topbar.bar) == body && nodis_node_next_sibling(body) == app->statusbar.bar);
    CHECK(nodis_node_next_sibling(app->sidemenu.bar) == app->pages.area);
    check_border(app->topbar.bar, "border_bottom");
    check_border(app->sidemenu.bar, "border_right");
    check_border(app->statusbar.bar, "border_top");
}

/* each entry has its icon, and its name beside it or as its tooltip */
static void check_entries(int collapsed) {
    const nodis_node *toggle = app->sidemenu.toggle;
    size_t i;
    CHECK(COUNT(names) == LAB_PAGE_MENU_COUNT && COUNT(icons) == LAB_PAGE_MENU_COUNT);
    for (i = 0; i < COUNT(names); i++) {
        const nodis_node *b = app->sidemenu.entries[i].button;
        CHECK(says(b, "icon", icons[i]) && says(b, "text_align", "start") && shows_icon(b));
        CHECK(says(b, "text", collapsed ? "" : names[i]) && says(b, "tooltip", collapsed ? names[i] : ""));
    }
    CHECK(says(toggle, "icon", collapsed ? "panel-left-open" : "panel-left-close") && shows_icon(toggle));
    CHECK(says(toggle, "tooltip", collapsed ? "Expand" : "Collapse"));
}

/* ------------------------------------------------------------------ steps */

/* a small screen, and what the window's title and the system's bar take of its height */
#define SCREEN_WIDTH 1366
#define SCREEN_HEIGHT 768
#define FRAME_HEIGHT 88

static void at_start(void) {
    nodis_rect root = nodis_node_rect(nodis_window_root(app->win)), top = nodis_node_rect(app->topbar.bar),
               bottom = nodis_node_rect(app->statusbar.bar), menu = nodis_node_rect(app->sidemenu.bar),
               area = nodis_node_rect(app->pages.area), avatar = nodis_node_rect(app->topbar.avatar),
               dot = nodis_node_rect(app->topbar.dot);
    CHECK(root.w <= SCREEN_WIDTH && root.h <= SCREEN_HEIGHT - FRAME_HEIGHT); /* (the dummy driver's scale is 1) */
    CHECK(top.y == 0 && top.w == root.w && top.h == 57);
    CHECK(bottom.h == 33 && bottom.w == root.w && bottom.y + bottom.h == root.h);
    CHECK(menu.x == 0 && menu.y == top.h && menu.y + menu.h == bottom.y);
    CHECK(area.x == menu.w && area.x + area.w == root.w && area.h == menu.h);
    CHECK(avatar.w == avatar.h && avatar.x + avatar.w <= root.w);
    CHECK(dot.x > avatar.x + avatar.w / 2 && dot.x + dot.w <= avatar.x + avatar.w); /* at its bottom right */
    CHECK(dot.y > avatar.y + avatar.h / 2 && dot.y + dot.h <= avatar.y + avatar.h);
    CHECK(says(app->topbar.avatar, "text", "?"));
    CHECK(app->topbar.model == NULL);
    CHECK(nodis_node_rect(app->statusbar.text).w > 0); /* (the fonts are there) */
    check_borders();
    check_entries(0);
    check_page(LAB_PAGE_HOME);
    check_connection(theme->danger_text, "Not connected", "Never checked");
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

/* the page that opens from another one */
static void open_new_model(void) {
    check_page(LAB_PAGE_MODELS);
    click(app->models.new_model);
}
static void at_new_model(void) {
    check_page(LAB_PAGE_NEW_MODEL);
    next_page();
}

static void click_toggle(void) {
    check_page((lab_page)visited);
    click(app->sidemenu.toggle);
}

static float expanded_width;
static void at_expanded(void) {
    expanded_width = nodis_node_rect(app->sidemenu.bar).w;
    click_toggle();
}

static void at_collapsed(void) {
    nodis_rect menu = nodis_node_rect(app->sidemenu.bar);
    CHECK(app->sidemenu.collapsed && menu.w < expanded_width / 2);
    CHECK(nodis_node_rect(app->pages.area).x == menu.w);
    check_borders();
    check_entries(1);
    next_page(); /* (the entries work in the strip too) */
}

static void at_expanded_again(void) {
    CHECK(!app->sidemenu.collapsed && nodis_node_rect(app->sidemenu.bar).w == expanded_width);
    check_entries(0);
}

static void click_avatar(void) {
    CHECK(!is_open(app->topbar.menu));
    click(app->topbar.avatar);
}

/* The first two lines are to read: labels, which show in the text colours. (An item that cannot be chosen is
 * fainter.) */
static void escape_menu(void) {
    const nodis_node *lines[] = {app->topbar.account, app->topbar.role};
    nodis_rect header = nodis_node_rect(app->topbar.bar);
    size_t i;
    header.x = header.w - 200, header.w = 200, header.y = header.h + 2, header.h = 50;
    CHECK(is_open(app->topbar.menu));
    CHECK(says(lines[0], "text", "Not connected") && says(lines[1], "text", "No profile"));
    for (i = 0; i < COUNT(lines); i++) {
        CHECK(strcmp(nodis_node_tag(lines[i]), "label") == 0);
        CHECK(!(nodis_node_state(lines[i]) & NODIS_STATE_DISABLED));
    }
    CHECK(shows_color(header, theme->text) && shows_color(header, theme->text_muted));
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
    check_connection(theme->warning_text, "Connecting…", "Checking now");
    lab_app_set_model(app, "small"); /* (the pill there is) */
    CHECK(says(app->topbar.model, "text", "Model: small"));
    lab_app_set_model(app, NULL);
    CHECK(app->topbar.model == NULL);
    lab_app_set_connection(app, LAB_CONNECTION_CONNECTED, "Connected", "Checked now");
    check_connection(theme->success_text, "Connected", "Checked now");
}

/* checked 5 s ago, with the mouse on it */
static lab_status status;
static void hover_connection(void) {
    status.connection = LAB_CONNECTION_CONNECTED;
    status.last_checked = lab_clock() - 5000;
    app->status = &status;
    CHECK(app->seconds == 0);
    mouse_to(app->statusbar.connection);
}

/* the seconds in the tooltip */
static int counted(void) {
    const char *text = "";
    int n = -1;
    nodis_node_get_string(app->statusbar.connection, "tooltip", &text);
    CHECK(sscanf(text, "Checked %d s ago", &n) == 1);
    return n;
}

/* the tooltip shows after half a second: it is drawn in the pass this one runs in */
static void wait_for_tooltip(void) {
    CHECK(nodis_node_state(app->statusbar.connection) & NODIS_STATE_HOVER);
    CHECK(counted() >= 5 && app->seconds != 0);
    SDL_Delay(600);
}

/* the page above the status bar, where the tooltip is */
static nodis_rect above(void) {
    nodis_rect r = nodis_node_rect(app->statusbar.bar);
    r.h = 60, r.y -= r.h;
    return r;
}
static SDL_Surface *before;
static int counted_before;
static void wait_a_second(void) {
    counted_before = counted();
    before = picture(above());
    SDL_Delay(1050);
}

/* the mouse did not move: the tooltip that shows has another number */
static void at_next_second(void) {
    SDL_Surface *now = picture(above());
    int x, y, other = 0;
    CHECK(counted() > counted_before);
    for (y = 0; y < now->h; y++)
        for (x = 0; x < now->w; x++) other += !same_color(before, x, y, now, x, y);
    CHECK(other > 0);
    SDL_DestroySurface(before);
    SDL_DestroySurface(now);
    mouse_to(app->pages.area);
}

static void at_left(void) {
    CHECK(app->seconds == 0); /* nothing is counted for nobody */
    close_window();
}

static void (*const steps[])(void) = {
    at_start, next_page, on_next_page, open_new_model, at_new_model, on_next_page, on_next_page, /* to the last page */
    at_expanded, at_collapsed, click_toggle, at_expanded_again,
    click_avatar, escape_menu, click_avatar, click_outside_menu, click_avatar, click_avatar_to_close,
    click_avatar, choose_settings, at_settings,
    load_model, unload_model, hover_connection, wait_for_tooltip, wait_a_second, at_next_second,
    at_left,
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
    nodis_status s;
    set_variable("NEUROMZ_CLIENT_CONFIG", "no-such-folder/client.conf");
    s = lab_app_create(&app);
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
    return checks_done("smoke");
}
