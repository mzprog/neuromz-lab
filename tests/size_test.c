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

#define LONG_PROJECT "a-project-with-a-name-that-is-as-long-as-a-name-of-one-can-be-12"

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
static int is_form_seen(void) { return nodis_node_rect(app->settings.form).w > 0 && is_least(); }
static void at_form(void) {
    CHECK(fabs(nodis_node_rect(app->settings.form).w + 48 - nodis_node_rect(app->pages.area).w) < 1);
    go_home();
}

/* The message box is as wide as the page has room, in the middle, and its text goes on in as many rows as it needs.
 * Returns how many. */
static int check_box(double width) {
    nodis_node *title = nodis_node_first_child(app->home.problem);
    nodis_rect area = nodis_node_rect(app->pages.area), box = nodis_node_rect(nodis_node_parent(app->home.problem)),
               text = nodis_node_rect(nodis_node_next_sibling(title)), again = nodis_node_rect(app->home.again);
    double x, row = 0;
    CHECK(nodis_window_measure_text(app->win, "x", 0, NULL, NULL, 0, &x, &row) == NODIS_OK && row > 0);
    CHECK(fabs(box.w - width) < 1 && fabs((box.x + box.w / 2) - (area.x + area.w / 2)) < 1);
    CHECK(fabs(again.x - box.x) < 1 && again.y > box.y + box.h);
    CHECK(fabs(nodis_node_rect(app->home.retry).x + nodis_node_rect(app->home.retry).w - (box.x + box.w)) < 1);
    check_inside(app->home.page);
    return (int)lround(text.h / row);
}
static void at_least_box(void) {
    CHECK(check_box(least_w - 201 - 48) == 2 && least_w < 700);
    resize_window(1280, 800);
}
static int is_wide(void) { return nodis_node_rect(nodis_window_root(app->win)).w == 1280; }
static int rows_when_wide;
static void at_wide_box(void) {
    rows_when_wide = check_box(640);
    resize_window(800, 500);
}
static int is_between(void) { return nodis_node_rect(nodis_window_root(app->win)).w == 800; }
static void at_box_between(void) {
    CHECK(check_box(800 - 201 - 48) >= rows_when_wide);
    close_window();
}
/* The third button, and a text at their left that has no room beside them. Both show when the line breaks during the
 * login; here the status only says so. */
static void add_text(void) {
    lab_status s = *app->status;
    s.retry_ms = 300000;
    lab_home_show(&app->home, &s);
}
static int is_text_laid_out(void) { return nodis_node_rect(app->home.again).w > 0; }
static void at_three_buttons(void) {
    nodis_rect again = nodis_node_rect(app->home.again), first = nodis_node_rect(app->home.switch_profile);
    CHECK(in_window(app->home.correct) && first.y > again.y + again.h);
    check_inside(app->home.page);
    close_window();
}
static void show_settings(void) {
    lab_sidemenu_collapse(&app->sidemenu, 0);
    lab_app_show(app, LAB_PAGE_SETTINGS);
}

/* the Projects page with a name that is as long as can be: the list, all about the project, and the question */
static int is_laid_out(const nodis_node *n) { return in_window(n) && nodis_node_rect(n).w > 0; }
static void show_projects(void) {
    lab_app_show(app, LAB_PAGE_PROJECTS);
}
static int is_project_list(void) { return is_laid_out(app->projects.panel) && is_least(); }
static void open_long(void) {
    check_inside(app->projects.page);
    lab_app_open_project(app, LONG_PROJECT);
}
static int is_long_open(void) { return is_laid_out(app->projects.one.cards[LAB_PROJECT_ABOUT].panel); }
static void use_long(void) {
    check_inside(app->projects.page);
    click(app->projects.one.use);
}
static int is_long_used(void) { return !strcmp(app->status->role_project, LONG_PROJECT) && !app->projects.one.waiting; }
static void narrow_menu(void) {
    check_inside(app->projects.page);
    lab_sidemenu_collapse(&app->sidemenu, 1);
}
static int is_narrow(void) {
    static int laid_out;
    return laid_out++ > 2;
}
static void ask_to_delete(void) {
    check_inside(app->projects.page);
    click(app->projects.one.remove);
}
static nodis_node *question(void) {
    nodis_node *n = nodis_window_focused(app->win);
    while (n && nodis_node_parent(n)) n = nodis_node_parent(n);
    return n;
}
static int is_question(void) {
    static int laid_out;
    return app->projects.one.agreed && laid_out++ > 2;
}
static void at_question(void) {
    CHECK(strstr(texts(question()), "Delete the project " LONG_PROJECT "?") != NULL);
    CHECK(is_in(nodis_node_rect(nodis_window_root(app->win)), nodis_node_rect(question()), 0));
    check_inside(question());
    press(SDLK_RETURN); /* (Cancel) */
    lab_projects_close(&app->projects, "");
}
static int is_default_offered(void) { return is_laid_out(app->projects.use_default); }
static void at_narrow_list(void) {
    check_inside(app->projects.page);
    close_window();
}

/* the dialogs and the menu fit too */
static void open_dialog(void) {
    lab_focus(app->home.new_project); /* (it is lower than the window now) */
    press(SDLK_RETURN);
}
static int is_dialog(void) { return app->new_project.dialog && nodis_node_rect(app->new_project.dialog).w > 0; }
static void at_dialog(void) {
    nodis_rect root = nodis_node_rect(nodis_window_root(app->win));
    CHECK(is_in(root, nodis_node_rect(app->new_project.dialog), 0));
    check_inside(app->new_project.dialog);
    press(SDLK_ESCAPE);
}
static int is_dialog_gone(void) { return !app->new_project.dialog; }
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
static void with_long_project(void) {
    const char *const project[] = {"name", LONG_PROJECT, "owner", "sam", NULL};
    with_long_name();
    as_admin(&gpu, "projects.create", project, NULL, 0);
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
    {"projects", with_long_project, LONG_MS, LONG_MS,
     {{connected, shrink}, {is_least, show_projects}, {is_project_list, open_long}, {is_long_open, use_long},
      {is_long_used, narrow_menu}, {is_narrow, ask_to_delete}, {is_question, at_question},
      {is_default_offered, at_narrow_list}}},
    {"connecting", with_silent_long, LONG_MS, LONG_MS,
     {{connecting, shrink}, {is_least, look_at_all}, {all_seen, close_window}}},
    {"unreached", with_nobody, LONG_MS, LONG_MS,
     {{is_unreached, shrink}, {is_least, look_at_all}, {all_seen, show_settings}, {is_form_seen, at_form},
      {is_expanded, at_least_box}, {is_wide, at_wide_box}, {is_between, at_box_between}}},
    {"refused", with_wrong_token, LAB_CHECK_INTERVAL_MS, LONG_MS,
     {{is_refused, shrink}, {is_least, look_at_all}, {all_seen, go_home}, {is_expanded, add_text},
      {is_text_laid_out, at_three_buttons}}},
    {"wrong-password", with_wrong_password, LAB_CHECK_INTERVAL_MS, LONG_MS,
     {{is_wrong, shrink}, {is_least, look_at_all}, {all_seen, close_window}}},
    {"broken", with_broken, LONG_MS, LONG_MS,
     {{is_broken, shrink}, {is_least, look_at_all}, {all_seen, close_window}}},
    {"password", with_user, LONG_MS, LONG_MS, {{is_password, shrink}, {is_least, at_password}}},
    {"local", with_local, LONG_MS, LONG_MS, {{connected, shrink}, {is_least, look_at_all}, {all_seen, close_window}}},
};

int main(int argc, char **argv) { return run_scenario(argc, argv, scenarios, COUNT(scenarios)); }
