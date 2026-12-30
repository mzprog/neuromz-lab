/* switch_test.c — from one profile to another with the avatar's menu: the new one is there as if the app had started
 * with it, and nothing of the old one is left. One scenario of those at the end, as connect_test.
 *
 *   switch_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "backend/text.h"
#include "shown.h"

#include "ui.h"

#include <SDL3/SDL_keycode.h>

#include <stdio.h>
#include <string.h>

#define LONG_MS 600000 /* an interval that does not come */
#define JOB_MS 100
#define TIMEOUT_MS (LAB_TIMEOUT_S * 1000)

/* ------------------------------------------------------------ the profiles */

/* what the window shows of a profile, and of no other one */
typedef struct look {
    const char *profile, *host, *where; /* (its line in the menu) */
    const char *letter, *account, *role;
    const char *own[4];
} look;

static const look looks[] = {
    {"studio", "localhost", "localhost · server", "M", "mia@localhost", "reader · studio",
     {"|mia|", "|chess|", "localhost", "rofile studio "}},
    {"laptop", LAB_THIS_COMPUTER, "this computer", "S", "this computer", "local · laptop",
     {"this computer", "rofile laptop "}},
    {"gpu", HOST, HOST " · server", "S", "sam@" HOST, "trainer · gpu", {"|sam|", "sam@", "|music|", "rofile gpu "}},
    {"silent", HOST, HOST " · server", "?", HOST, "silent", {"rofile silent "}},
    {"odd", "", "server", "?", "Not connected", "odd", {NULL}},
};

static const look *look_of(const char *profile) {
    size_t i;
    for (i = 0; i < COUNT(looks); i++)
        if (!strcmp(looks[i].profile, profile)) return &looks[i];
    CHECK(!"the profile is one of the test's");
    return &looks[0];
}

static char written[2048]; /* the configuration */
static void write_conf(const char *profile, const char *more) {
    snprintf(written, sizeof written,
             "default = %s\n[studio]\nhost = localhost\nport = %d\ntoken = %s\n[laptop]\nmode = local\n"
             "[gpu]\nhost = " HOST ":%d\ntoken = %s\n%s",
             profile, studio.port, studio.token, gpu.port, gpu.token, more);
    CHECK(write_private(conf, written) == 0);
}

/* ------------------------------------------------------- what is on screen */

/* there is something of the profile's own in n */
static int shows(const nodis_node *n, const look *l) {
    char all[8300];
    size_t i;
    snprintf(all, sizeof all, "%s|", texts(n));
    for (i = 0; i < COUNT(l->own) && l->own[i]; i++) {
        if (!strstr(all, l->own[i])) continue;
        fprintf(stderr, "  \"%s\" of %s shows in \"%s\"\n", l->own[i], l->profile, all);
        return 1;
    }
    return 0;
}

static const char *chosen; /* the profile that the test wants */
static int has_come;       /* a status of it was shown, */
static Uint64 came_at;
static int came_connecting; /* and how many times it was connecting */

/* At each pass: once something of the chosen profile shows, there is nothing of another one, now and later. */
static int here(void) {
    const char *profile = app->status ? lab_or_none(app->status->profile) : "", *tooltip = "";
    size_t i;
    if (strcmp(profile, chosen)) {
        CHECK(!has_come);
        return 0;
    }
    if (!has_come) {
        came_connecting += connecting();
        came_at = SDL_GetTicks();
        has_come = 1;
    }
    nodis_node_get_string(app->statusbar.connection, "tooltip", &tooltip);
    for (i = 0; i < COUNT(looks); i++) {
        if (!strcmp(looks[i].profile, profile)) continue;
        CHECK(!shows(app->pages.area, &looks[i]) && !shows(app->statusbar.bar, &looks[i]));
        CHECK(!shows(app->topbar.account, &looks[i]) && !shows(app->topbar.role, &looks[i]));
        CHECK(strcmp(looks[i].host, "localhost") || !strstr(tooltip, "localhost"));
    }
    return 1;
}
static int here_connecting(void) { return here() && connecting(); }
static int here_connected(void) { return here() && connected(); }
static int here_not_connected(void) { return here() && not_connected(); }

/* the menu: who and where, and all the profiles in the file's order */
static void check_menu(void) {
    const lab_status *s = app->status;
    const look *now = look_of(s->profile);
    nodis_node *item = nodis_node_first_child(app->topbar.profiles);
    size_t i;
    check_account(now->letter, now->account, now->role);
    CHECK(s->profile_count >= 3);
    for (i = 0; i < s->profile_count; i++) {
        const look *l = look_of(s->profiles[i].name);
        int is_current = l == now, checked = 0;
        char want[100];
        CHECK(l == &looks[i]); /* (they are in this order too) */
        CHECK(nodis_node_get_bool(item, "checked", &checked) == NODIS_OK && checked == is_current);
        snprintf(want, sizeof want, "|%s|%s%s", l->profile, l->where, is_current ? " · current" : "");
        CHECK(item && same_text(texts(item), want));
        item = nodis_node_next_sibling(item);
    }
    CHECK(!item);
}

/* choose it as the user does: the avatar, then with the keys "Switch profile" and the item */
static void choose(const char *profile) {
    const lab_status *s = app->status;
    size_t i;
    click(app->topbar.avatar);
    press(SDLK_DOWN);
    press(SDLK_RIGHT);
    for (i = 0; i < s->profile_count && strcmp(s->profiles[i].name, profile); i++) press(SDLK_DOWN);
    CHECK(i < s->profile_count);
    press(SDLK_RETURN);
    chosen = profile;
    has_come = 0;
}

/* the same with the mouse, at a point of its item: the menu opens first, then the list */
static nodis_node *item_of(const char *profile) {
    nodis_node *n = nodis_node_first_child(app->topbar.profiles);
    while (n && !says(nodis_node_first_child(n), "text", profile)) n = nodis_node_next_sibling(n);
    return n;
}
static void open_list(void) {
    click(app->topbar.avatar);
    press(SDLK_DOWN);
    press(SDLK_RIGHT);
}
static int is_list_open(void) { return nodis_node_rect(nodis_node_first_child(app->topbar.profiles)).w > 0; }

/* ------------------------------------------------------- the same as the CLI */

/* `until` a profile is there with all its figures (its uptime goes on) */
static int here_as_cli(void) { return here_connected() && (app->status->local || same_uptime()); }

static void check_as_cli(void) {
    const look *l = look_of(lab_or_none(app->status->profile));
    char text[100];
    snprintf(text, sizeof text, "Connected · %s", l->host);
    check_connection(theme->success_text, text);
    check_menu();
    CHECK(says(app->home.title, "text", l->account));
    if (app->status->local) {
        check_devices();
        CHECK(!in_window(app->home.running.panel) && !in_window(app->home.cards[LAB_CARD_PROJECTS].panel));
        return;
    }
    check_server_cards();
    check_other_cards();
}

/* ------------------------------------------------------------------ steps */

/* from each of the three to each other one */
static const char *const route[] = {"gpu", "studio", "gpu", "laptop", "studio", "laptop", "gpu"};
static size_t stop_at;
static void at_stop(void) {
    check_as_cli();
    if (++stop_at < COUNT(route)) {
        choose(route[stop_at]);
        return;
    }
    printf("all: %d of %d switches were seen connecting\n", came_connecting - 1, (int)COUNT(route) - 1);
    close_window();
}

static void go_studio(void) { choose("studio"); }

/* the line under the name chooses it, as the name does */
static void click_line(void) {
    nodis_node *item = item_of("studio");
    CHECK(item && nodis_node_child_count(item) == 2);
    chosen = "studio";
    has_come = 0;
    click(nodis_node_next_sibling(nodis_node_first_child(item)));
}
static void back_to_list(void) {
    check_as_cli();
    open_list();
}
static void click_name(void) {
    chosen = "gpu";
    has_come = 0;
    click(nodis_node_first_child(item_of("gpu")));
}
/* and so does the end of the row, beside both */
static void click_beside(void) {
    nodis_node *line = nodis_node_next_sibling(nodis_node_first_child(item_of("laptop")));
    nodis_rect item = nodis_node_rect(nodis_node_parent(line)), r = nodis_node_rect(line);
    CHECK(item.h > 2 * r.h && r.y > nodis_node_rect(nodis_node_first_child(item_of("laptop"))).y);
    chosen = "laptop";
    has_come = 0;
    click(nodis_node_parent(line));
}
static void at_clicked(void) {
    check_as_cli();
    close_window();
}

/* a job that takes longer than the test, unless it is stopped */
static void start_job(void) {
    char table[1024];
    const char *const create[] = {cli_program, "new", "2", "768", "768", "1", "--seed", "1", "--name", "slow", NULL};
    const char *const train[] = {cli_program, "-m", "slow", "train", table, "--inputs", "0-1", "--targets", "2",
                                 "--epochs", "77", "--batch", "4000", "--lr", "0.001", "--target-loss", "0",
                                 "--device", "cpu", "--detach", NULL};
    write_table("job.csv", 8000, 0);
    in_dir(table, sizeof table, "job.csv");
    cli_run(create);
    cli_run(train);
}
static int job_shows(void) {
    if (here_connected() && in_window(app->home.running.panel)) return 1;
    lab_backend_refresh(app->backend); /* it may wait still */
    return 0;
}
static void at_job(void) {
    cli("jobs", "list", "--state", "running");
    CHECK(cli_says("(1 with state running") && has(app->home.running.body, "|slow|"));
}
static void leave_job(void) {
    at_job();
    choose("studio");
}
static void away_from_job(void) {
    CHECK(app->status->running == 0 && !in_window(app->home.running.panel));
    check_as_cli();
    choose("gpu");
}
static void back_at_job(void) {
    at_job();
    cli("jobs", "cancel", app->status->live.id, NULL);
    close_window();
}

static void at_silent(void) {
    const nodis_node *view = app->home.views[LAB_CONNECTION_CONNECTING];
    check_connection(theme->warning_text, "Connecting · " HOST);
    CHECK(says(app->statusbar.connection, "tooltip", "Never checked"));
    CHECK(nodis_node_first_child(app->home.page) == view);
    CHECK(has(view, "|Connecting to " HOST "|Profile silent · asking the server"));
    check_menu();
    click(app->sidemenu.entries[LAB_PAGE_JOBS].button); /* the window goes on */
}
static int here_jobs(void) { return here_connecting() && app->pages.current == LAB_PAGE_JOBS; }
static void home_and_studio(void) {
    lab_app_show(app, LAB_PAGE_HOME);
    choose("studio");
}
static void home_and_gpu(void) {
    lab_app_show(app, LAB_PAGE_HOME);
    choose("gpu");
}
static Uint64 noted;
static void from_silent(void) {
    CHECK(came_at - step_since < TIMEOUT_MS / 2); /* it did not wait for the old attempt's end */
    check_as_cli();
    choose("silent");
}
static void from_silent_again(void) {
    CHECK(came_at - step_since < TIMEOUT_MS / 2);
    noted = SDL_GetTicks() + TIMEOUT_MS + 1000;
}
static int attempts_ended(void) { return here_connected() && SDL_GetTicks() >= noted; }
static void at_attempts_ended(void) {
    check_as_cli();
    close_window();
}

/* several at once: the last one counts, and the window closes while the others still wait */
static void hurry(void) {
    const char *const all[] = {"silent", "studio", "silent", "laptop", "silent", "gpu"};
    size_t i;
    for (i = 0; i < COUNT(all); i++) lab_app_switch(app, all[i]);
    chosen = "gpu";
    has_come = 0;
}
static void at_hurried(void) {
    check_as_cli();
    lab_app_switch(app, "silent");
    close_window();
}

/* the time of the last check, and this under it */
static int has_tooltip(const char *error) {
    const char *text = "", *under;
    nodis_node_get_string(app->statusbar.connection, "tooltip", &text);
    under = strchr(text, '\n');
    return !strncmp(text, "Checked ", 8) && under && same_text(under + 1, error);
}

static void at_down(void) {
    check_connection(theme->danger_text, "Not connected · localhost");
    check_account("?", "localhost", "studio");
    CHECK(nodis_node_first_child(app->home.page) == app->home.views[LAB_CONNECTION_NONE]);
    char want[100];
    snprintf(want, sizeof want, "cannot connect to localhost:%d: ", studio.port); /* (A3: with its port) */
    CHECK(has(app->home.problem, "|Can't reach localhost|") && strstr(status_error(), want));
    CHECK(has_tooltip(status_error()));
}
static void back_from_down(void) {
    at_down();
    choose("gpu");
}
static void at_back(void) {
    check_as_cli();
    choose("studio");
}
static void retry_down(void) {
    at_down();
    start_server(&studio);
    click(app->home.retry); /* it is still this profile that is tried */
}
static void at_up(void) {
    check_as_cli();
    close_window();
}

static void at_mistake(void) {
    check_connection(theme->danger_text, "Not connected");
    check_account("?", "Not connected", "odd");
    CHECK(has(app->home.problem, "|Your settings have a problem|The profile odd has a line for a setting"));
    CHECK(has_tooltip(status_error()));
    CHECK(app->status->profile_count == 4);
    choose("laptop");
}

/* -------------------------------------------------------------- scenarios */

static void with_both(void) {
    static const char *const user[] = {"user", "mia", "key", "quota_mb", NULL};
    new_server(&gpu);
    new_server(&studio);
    as_admin(&studio, "settings.set", user, "value", 50);
    set_variable("USER", "sam");
    set_variable("USERNAME", "sam");
    chosen = "gpu";
    write_conf("gpu", "");
}
static void with_job(void) {
    with_both();
    start_job();
}
static void with_silent_first(void) {
    char profile[200];
    with_both();
    open_silent_port();
    snprintf(profile, sizeof profile, "[silent]\nhost = " HOST "\nport = %d\ntoken = x\n", silent_port);
    chosen = "silent";
    write_conf("silent", profile);
}
static void with_one_down(void) {
    with_both();
    stop_server(&studio);
}
static void with_mistake(void) {
    with_local();
    chosen = "laptop";
    write_conf("laptop", "[odd]\nhost = " HOST "\ncolour = red\n");
}
static void go_odd(void) {
    check_connection(theme->success_text, "Connected · this computer");
    choose("odd");
}

static const scenario scenarios[] = {
    {"all", with_both, LONG_MS, LONG_MS,
     {{here_as_cli, at_stop}, {here_as_cli, at_stop}, {here_as_cli, at_stop}, {here_as_cli, at_stop},
      {here_as_cli, at_stop}, {here_as_cli, at_stop}, {here_as_cli, at_stop}}},
    {"click", with_both, LONG_MS, LONG_MS,
     {{here_as_cli, open_list}, {is_list_open, click_line}, {here_as_cli, back_to_list}, {is_list_open, click_name},
      {here_as_cli, back_to_list}, {is_list_open, click_beside}, {here_as_cli, at_clicked}}},
    {"job", with_job, LONG_MS, JOB_MS,
     {{job_shows, leave_job}, {here_connected, away_from_job}, {job_shows, back_at_job}}},
    {"silent", with_silent_first, LONG_MS, LONG_MS,
     {{here_connecting, at_silent}, {here_jobs, home_and_studio}, {here_as_cli, from_silent},
      {here_connecting, at_silent}, {here_jobs, home_and_gpu}, {here_connected, from_silent_again},
      {attempts_ended, at_attempts_ended}}},
    {"quick", with_silent_first, LONG_MS, LONG_MS, {{here_connecting, hurry}, {here_connected, at_hurried}}},
    {"down", with_one_down, LONG_MS, LONG_MS,
     {{here_connected, go_studio}, {here_not_connected, back_from_down}, {here_as_cli, at_back},
      {here_not_connected, retry_down}, {here_as_cli, at_up}}},
    {"mistake", with_mistake, LONG_MS, LONG_MS,
     {{here_connected, go_odd}, {here_not_connected, at_mistake}, {here_connected, close_window}}},
};

int main(int argc, char **argv) {
    int code;
    char *now;
    chosen = "";
    code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    now = SDL_LoadFile(conf, NULL);
    if (!now || strcmp(now, written)) {
        fprintf(stderr, "FAIL: the client configuration changed\n");
        code = 1;
    }
    SDL_free(now);
    cli_free();
    return code;
}
