/* size_test.c — the window at its least size: every page, with the side menu expanded and collapsed, in every state of
 * the connection, shows all that is on it. One scenario of those at the end, as connect_test.
 *
 *   size_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "shown.h"

#include "ui.h"

#include <SDL3/SDL_keycode.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#define LONG_MS 600000 /* an interval that does not come */
/* as long as a name can be */
#define LONG_NAME "a-profile-with-a-name-that-is-as-long-as-a-name-of-one-can-be-1"

/* ----------------------------------------------------------------- checks */

static int overlap(nodis_rect a, nodis_rect b) {
    return a.x + a.w > b.x + 1 && b.x + b.w > a.x + 1 && a.y + a.h > b.y + 1 && b.y + b.h > a.y + 1;
}

static int is_in(nodis_rect in, nodis_rect r, int scrolls) {
    return r.x >= in.x - 1 && r.x + r.w <= in.x + in.w + 1 &&
           (scrolls || (r.y >= in.y - 1 && r.y + r.h <= in.y + in.h + 1));
}

static void complain(const char *what, const nodis_node *n, nodis_rect r, nodis_rect other) {
    fprintf(stderr, "  %s: %s %s: %g,%g %gx%g, and %g,%g %gx%g\n", what, nodis_node_tag(n), texts(n), r.x, r.y, r.w,
            r.h, other.x, other.y, other.w, other.h);
}

/* Nothing in n is outside it (what is higher than a scroll is not cut), and nothing covers what is beside it. */
static void check_inside(const nodis_node *n) {
    nodis_rect in = nodis_node_rect(n);
    int scrolls = !strcmp(nodis_node_tag(n), "scroll");
    nodis_node *k, *other;
    for (k = nodis_node_first_child((nodis_node *)n); k; k = nodis_node_next_sibling(k)) {
        nodis_rect r = nodis_node_rect(k);
        if (k == app->topbar.dot || r.w <= 0 || r.h <= 0) continue; /* (the dot lies on the avatar) */
        CHECK(is_in(in, r, scrolls));
        if (!is_in(in, r, scrolls)) complain("it is cut", k, r, in);
        for (other = nodis_node_next_sibling(k); other; other = nodis_node_next_sibling(other)) {
            nodis_rect o = nodis_node_rect(other);
            if (other == app->topbar.dot || o.w <= 0 || o.h <= 0 || !overlap(r, o)) continue;
            CHECK(!"it covers what is beside it");
            complain("they overlap", k, r, o);
        }
        check_inside(k);
    }
}

/* ------------------------------------------------------------------ steps */

static double least_w, least_h;

/* as small as the user can: a pixel is asked for */
static void shrink(void) {
    lab_app_min_size(app, &least_w, &least_h);
    resize_window(1, 1);
}
static int is_least(void) {
    nodis_rect root = nodis_node_rect(nodis_window_root(app->win));
    return least_w > 0 && fabs(root.w - ceil(least_w)) < 1 && fabs(root.h - ceil(least_h)) < 1;
}

/* the pages in turn, first beside the whole side menu, then beside the narrow one */
static int page;
static void look_at_all(void) {
    check_inside(nodis_window_root(app->win));
    CHECK(is_least());
    page++;
    if (page == LAB_PAGE_COUNT) lab_sidemenu_collapse(&app->sidemenu, 1);
    if (page == 2 * LAB_PAGE_COUNT) return;
    lab_app_show(app, (lab_page)(page % LAB_PAGE_COUNT));
    if (page % LAB_PAGE_COUNT == LAB_PAGE_SETTINGS) lab_settings_open(&app->settings);
}
/* each pass looks at one: the window laid it out since the one before */
static int all_seen(void) {
    static int laid_out;
    if (page < 2 * LAB_PAGE_COUNT && laid_out++ % 3 == 2) look_at_all();
    return page == 2 * LAB_PAGE_COUNT;
}
static void go_home(void) {
    lab_sidemenu_collapse(&app->sidemenu, 0);
    lab_app_show(app, LAB_PAGE_HOME);
}
static int is_expanded(void) { return app->pages.current == LAB_PAGE_HOME && !app->sidemenu.collapsed; }

/* the width is that of the page that needs the most: one pixel less and it would be cut */
static void at_widest(void) {
    nodis_rect area = nodis_node_rect(app->pages.area), alert = nodis_node_rect(nodis_node_parent(app->home.problem));
    CHECK(fabs(alert.w + 48 - area.w) < 1);
    close_window();
}

/* the dialogs and the menu fit too */
static void open_dialog(void) {
    lab_focus(app->home.new_project); /* (it is lower than the window now) */
    press(SDLK_RETURN);
}
static int is_dialog(void) { return app->home.dialog.dialog && nodis_node_rect(app->home.dialog.dialog).w > 0; }
static void at_dialog(void) {
    nodis_rect root = nodis_node_rect(nodis_window_root(app->win));
    CHECK(is_in(root, nodis_node_rect(app->home.dialog.dialog), 0));
    check_inside(app->home.dialog.dialog);
    press(SDLK_ESCAPE);
}
static int is_dialog_gone(void) { return !app->home.dialog.dialog; }
static void open_list(void) {
    click(app->topbar.avatar);
    press(SDLK_DOWN);
    press(SDLK_RIGHT);
}
static int is_list(void) { return nodis_node_rect(nodis_node_first_child(app->topbar.profiles)).w > 0; }
static void at_list(void) {
    nodis_node *item;
    for (item = nodis_node_first_child(app->topbar.profiles); item; item = nodis_node_next_sibling(item)) {
        CHECK(is_in(nodis_node_rect(nodis_window_root(app->win)), nodis_node_rect(item), 0));
        check_inside(item);
    }
    close_window();
}
static int is_unreached(void) { return not_connected() && app->status->failure == LAB_FAILURE_UNREACHED; }
static int is_refused(void) { return not_connected() && app->status->failure == LAB_FAILURE_REFUSED; }
static int is_wrong(void) { return not_connected() && app->status->failure == LAB_FAILURE_SAVED_PASSWORD; }
static int is_broken(void) { return not_connected() && app->status->failure == LAB_FAILURE_SETTINGS; }
static int is_password(void) { return app->password.dialog && nodis_node_rect(app->password.dialog).w > 0; }
static void at_password(void) {
    CHECK(is_in(nodis_node_rect(nodis_window_root(app->win)), nodis_node_rect(app->password.dialog), 0));
    check_inside(app->password.dialog);
    close_window();
}

/* -------------------------------------------------------------- scenarios */

static void write_long(int port, const char *more) {
    char text[1024];
    snprintf(text, sizeof text,
             "default = " LONG_NAME "\n[" LONG_NAME "]\nhost = " HOST "\nport = %d\ntoken = " TOKEN "\n"
             "[local]\nmode = local\n%s",
             port, more);
    CHECK(write_private(conf, text) == 0);
}
static void with_long_name(void) {
    with_server();
    write_long(gpu.port, "");
}
static void with_wrong_token(void) {
    with_server();
    write_profile(gpu.port, "token = no");
}
static void with_wrong_password(void) {
    with_server();
    write_profile(gpu.port, "user = boss\npassword = no");
}
static void with_silent_long(void) {
    open_silent_port();
    write_long(silent_port, "");
}
static void with_broken(void) { write_long(1, "token and more of it\n"); }
static void with_nobody(void) { write_long(1, ""); }
static void with_user(void) {
    with_server();
    write_profile(gpu.port, "user = boss");
}

static const scenario scenarios[] = {
    {"connected", with_long_name, LONG_MS, LONG_MS,
     {{connected, shrink}, {is_least, look_at_all}, {all_seen, go_home}, {is_expanded, open_dialog},
      {is_dialog, at_dialog}, {is_dialog_gone, open_list}, {is_list, at_list}}},
    {"connecting", with_silent_long, LONG_MS, LONG_MS,
     {{connecting, shrink}, {is_least, look_at_all}, {all_seen, close_window}}},
    {"unreached", with_nobody, LONG_MS, LONG_MS,
     {{is_unreached, shrink}, {is_least, look_at_all}, {all_seen, go_home}, {is_expanded, at_widest}}},
    {"refused", with_wrong_token, LAB_CHECK_INTERVAL_MS, LONG_MS,
     {{is_refused, shrink}, {is_least, look_at_all}, {all_seen, close_window}}},
    {"wrong-password", with_wrong_password, LAB_CHECK_INTERVAL_MS, LONG_MS,
     {{is_wrong, shrink}, {is_least, look_at_all}, {all_seen, close_window}}},
    {"broken", with_broken, LONG_MS, LONG_MS,
     {{is_broken, shrink}, {is_least, look_at_all}, {all_seen, close_window}}},
    {"password", with_user, LONG_MS, LONG_MS, {{is_password, shrink}, {is_least, at_password}}},
    {"local", with_local, LONG_MS, LONG_MS, {{connected, shrink}, {is_least, look_at_all}, {all_seen, close_window}}},
};

int main(int argc, char **argv) { return run_scenario(argc, argv, scenarios, COUNT(scenarios)); }
