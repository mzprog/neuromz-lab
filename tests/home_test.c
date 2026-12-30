/* home_test.c — the Home page: what it shows is what the neuromz program shows for the same server and user, and it
 * follows the connection. One scenario of those at the end, as connect_test.
 *
 *   home_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#if defined(__linux__)
#define _GNU_SOURCE /* (sched_setaffinity, for "busy") */
#endif
#include "backend/name.h"
#include "scenario.h"
#include "shown.h"
#include "waited.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__linux__)
#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#endif

#define LONG_MS 600000 /* an interval that does not come: what changes was asked for */
#define JOB_MS 100
#define SOON_MS 300
#define SOME 8

/* ------------------------------------------------- steps: the figures */

static Uint64 noted;
static int soon(void) { return SDL_GetTicks() >= noted; }

static void at_connected(void) {
    CHECK(app->status->connection == LAB_CONNECTION_CONNECTED);
    CHECK(nodis_node_first_child(app->home.page) == app->home.views[LAB_CONNECTION_CONNECTED]);
    CHECK(says(app->home.title, "text", "sam@" HOST) && says(app->home.title, "font_family", "mono"));
    CHECK(has(app->home.subtitle, "Profile gpu · neuromz-server ") && has(app->home.subtitle, " · up "));
    CHECK(has(card(LAB_CARD_PROJECTS), "|No quota set for this user"));
    check_server_cards();
    check_other_cards();
}

static void set_quota(void) {
    const char *const user[] = {"user", "sam", "key", "quota_mb", NULL};
    const char *const project[] = {"project", "default", "key", "quota_mb", NULL};
    CHECK(strstr(cli("show", "storage", NULL, NULL), "(no quota: "));
    as_admin(&gpu, "settings.set", user, "value", 100);
    as_admin(&gpu, "settings.set", project, "value", 200);
    click(app->home.refresh);
}
static int quota_shows(void) { return strstr(texts(card(LAB_CARD_PROJECTS)), "|Quota|100.0 MiB") != NULL; }
static void at_quota(void) {
    check_server_cards();
    CHECK(has(card(LAB_CARD_LIMITS), "|Project storage|200 MiB"));
    CHECK(!strstr(texts(card(LAB_CARD_PROJECTS)), "No quota"));
    CHECK(strstr(cli("show", "storage", NULL, NULL), " of 100 MiB ("));
    start_plan();
}

static int job_shows(void) {
    if (in_window(app->home.running.panel)) return app->status->live.stage == 1;
    lab_backend_refresh(app->backend); /* it may wait still */
    return 0;
}
static void at_job(void) {
    char want[200];
    CHECK(!(nodis_node_state(app->home.monitor) & NODIS_STATE_DISABLED) && in_window(app->home.monitor));
    cli("jobs", "list", "--state", "running");
    snprintf(want, sizeof want, "  %-7s %-10s %-11s ", app->status->live.id, "train", "running");
    CHECK(cli_says(want) && cli_says("(1 with state running") && cli_says(" slow "));
    CHECK(app->status->running == 1);
    lab_app_show(app, LAB_PAGE_TRAIN); /* where no job shows it is not followed */
    noted = SDL_GetTicks() + 3 * JOB_MS;
}
static const lab_status *seen;
static void away(void) {
    seen = app->status;
    noted = SDL_GetTicks() + 4 * JOB_MS;
}
static void back_home(void) {
    CHECK(app->status == seen);
    lab_app_show(app, LAB_PAGE_HOME);
    start_waiting();
}
static int plan_ended(void) {
    if (in_window(app->home.running.panel)) {
        CHECK(has(app->home.running.body, "|slow|plan of 3 stages"));
        note_live(app->home.running.body);
        return 0;
    }
    if (not_connected()) lab_backend_refresh(app->backend); /* on a busy disk the server may not answer in time */
    if (!connected()) return 0;
    return has_waited();
}
static void at_plan_ended(void) {
    CHECK(app->status->running == 0);
    compare_with_wait();
    click(app->home.refresh);
    noted = SDL_GetTicks() + SOON_MS;
}
static void at_end(void) {
    char stored[48];
    value_in(card(LAB_CARD_PROJECTS), "Stored", stored, sizeof stored);
    CHECK(strcmp(stored, "0 B") != 0);
    check_server_cards();
    check_other_cards();
    close_window();
}

/* ------------------------------------------------------- steps: a project */

static lab_form *dialog(void) { return &app->form; }
static int is_open(void) { return dialog()->dialog && nodis_node_rect(dialog()->send).w > 0; }
static int is_closed(void) { return !dialog()->dialog; }
static int can_create(void) { return !(nodis_node_state(dialog()->send) & NODIS_STATE_DISABLED); }
static int is_refused(void) { return dialog()->dialog && texts(dialog()->note)[0]; }

static void click_new(void) { click(app->home.new_project); }
static void escape(void) { press(SDLK_ESCAPE); }
static void click_title(void) { /* so nothing in the dialog has the focus: Escape works still */
    click(nodis_node_first_child(dialog()->dialog));
    press(SDLK_ESCAPE);
}
static void type_taken(void) {
    type_text("music");
    press(SDLK_RETURN);
}
static void at_taken(void) {
    CHECK(!strcmp(texts(dialog()->note), "|a project named 'music' exists")); /* (without the error's name) */
    CHECK(has(dialog()->send, "Create") && can_create());
    type_text("-2");
    click(dialog()->send);
}

/* the name's rule, while it is typed */
static int shows_rule(const char *wrong) {
    return is_open() && has(dialog()->dialog, "|" LAB_NAME_RULE) && !strcmp(texts(dialog()->note), wrong);
}
static void type_space(void) {
    CHECK(shows_rule("") && !can_create()); /* nothing is typed yet */
    CHECK(has_focus(dialog()->fields[0]));
    type_text("Test project");
}
static void at_wrong(void) {
    CHECK(shows_rule("|A name cannot have a space in it") && !can_create());
    press(SDLK_RETURN); /* it does nothing */
    click(dialog()->send);
    noted = SDL_GetTicks() + SOON_MS;
}
static void correct(void) {
    int i;
    CHECK(shows_rule("|A name cannot have a space in it") && !dialog()->is_waiting);
    click(dialog()->fields[0]);
    press(SDLK_END);
    for (i = 0; i < 8; i++) press(SDLK_BACKSPACE);
    type_text("-project");
}
static void at_right(void) {
    CHECK(shows_rule(""));
    click(dialog()->send);
}
static void at_test_project(void) {
    CHECK(app->status->project_count == 3 && !strcmp(app->status->role_project, "default")); /* (still) */
    CHECK(has(card(LAB_CARD_PROJECTS), "|Test-project|0 B|default|current|0 B"));
    cli("project", "list", NULL, NULL);
    CHECK(cli_says("Test-project         owner sam ") && cli_says("*default "));
    close_window();
}

/* A login that the server lets create a project, and then does not show it: in this mode a token of its tokens file is
 * a member of `default` only, also when the user has an account. */
static void with_token_alone(void) {
    gpu.mode = "both";
    with_server();
}
static void type_hidden(void) {
    type_text("hidden");
    press(SDLK_RETURN);
}
static void at_hidden(void) {
    CHECK(has(dialog()->note, "|hidden is created, but the server does not show it to sam with this login. "));
    CHECK(app->status->project_count == 1 && !dialog()->is_waiting);
    cli("project", "list", NULL, NULL);
    CHECK(!cli_says("hidden")); /* the program does not show it either */
    click(dialog()->cancel);
}

/* Create some while a status from before is on its way: when Lab says that one has ended, Home has it. It is after some
 * answers of the slow server that the window goes on: the project is created, but not in a list yet. */
static int created, creating;
static void on_made(const char *error, void *user) {
    char name[32];
    snprintf(name, sizeof name, "|made-%d|", created);
    CHECK(!error && !user && strstr(texts(card(LAB_CARD_PROJECTS)), name));
    creating = 0;
    created++;
}
static int some_made(void) {
    char name[32];
    const lab_change create = {LAB_CHANGE_CREATE, name, NULL, NULL, 0, 0, NULL};
    if (creating || created == SOME) return !creating;
    snprintf(name, sizeof name, "made-%d", created);
    creating = 1;
    lab_backend_follow_jobs(app->backend, 1); /* a look at the jobs, and its status */
    SDL_Delay(2 * SLOW_MS);
    lab_backend_change(app->backend, &create, on_made, NULL);
    SDL_Delay(3 * SLOW_MS);
    return 0;
}

static void at_created(void) {
    CHECK(app->status->project_count == 3);
    CHECK(has(card(LAB_CARD_PROJECTS), "|music-2|0 B"));
    cli("project", "list", NULL, NULL);
    CHECK(cli_says("music-2              owner sam "));
    close_window();
}

/* ------------------------------------------------ steps: not connected */

static int is_menu_open(void) { return (nodis_node_state(app->topbar.menu) & NODIS_STATE_OPEN) != 0; }

static void lose(void) {
    stop_server(&gpu);
    click(app->home.refresh);
}
static void at_lost(void) {
    CHECK(nodis_node_first_child(app->home.page) == app->home.views[LAB_CONNECTION_NONE]);
    CHECK(has(app->home.problem, "|Can't reach " HOST "|") && status_error()[0]);
    CHECK(has(app->home.again, "|Trying again every 10 min") && !in_window(app->home.correct));
    click(app->home.switch_profile);
}
static void at_menu(void) {
    press(SDLK_ESCAPE);
    click(app->home.retry); /* the server is still stopped */
}
static int gone(void) { /* (A3: with its port, as the program says it) */
    char want[100];
    snprintf(want, sizeof want, "cannot connect to " HOST ":%d: ", gpu.port);
    return not_connected() && strstr(status_error(), want) != NULL;
}
static void at_gone(void) {
    char want[300];
    snprintf(want, sizeof want, "|%.60s", status_error());
    CHECK(has(app->home.problem, want));
    start_server(&gpu);
    click(app->home.retry);
}
static void at_back(void) {
    CHECK(nodis_node_first_child(app->home.page) == app->home.views[LAB_CONNECTION_CONNECTED]);
    CHECK(says(app->home.title, "text", "sam@" HOST));
    check_other_cards();
    close_window();
}

/* with short intervals, nothing is clicked */
static char first_up[64];
static void note_uptime(void) { value_in(card(LAB_CARD_SERVER), "Up for", first_up, sizeof first_up); }
static int uptime_goes_on(void) {
    char up[64];
    value_in(card(LAB_CARD_SERVER), "Up for", up, sizeof up);
    return strcmp(up, first_up) != 0;
}
static void stop_gpu(void) { stop_server(&gpu); }
static void at_gone_by_itself(void) {
    CHECK(has(app->home.again, "|Trying again every 1 s"));
    start_server(&gpu);
}

/* the server answered: it was reached */
static void at_refused(void) {
    CHECK(has(app->home.problem, "|" HOST " refused the login|the token is not valid") && in_window(app->home.correct));
    CHECK(!strstr(texts(app->home.views[LAB_CONNECTION_NONE]), "Can't reach"));
    CHECK(app->status->retry_ms == 0 && !strstr(texts(app->home.views[LAB_CONNECTION_NONE]), "Trying again"));
    write_profile(gpu.port, "token = " TOKEN); /* the user corrects the file */
    click(app->home.retry);
}

/* the server wants a login, and the profile has none */
static void at_no_login(void) {
    char want[200];
    snprintf(want, sizeof want, "|Can't sign in to " HOST "|" HOST ":%d needs a token or a user", gpu.port); /* (A3) */
    CHECK(has(app->home.problem, want));
    CHECK(in_window(app->home.correct) && app->status->retry_ms == 0); /* (another check would end the same) */
    close_window();
}

/* too many wrong logins: the server refuses them all for a while, and says how long */
static int tries;
static int is_locked(void) {
    if (not_connected() && strstr(status_error(), "too many")) return 1;
    if (not_connected() && tries < 30) {
        tries++;
        lab_backend_refresh(app->backend);
    }
    return 0;
}
static void at_locked(void) {
    CHECK(app->status->failure == LAB_FAILURE_REFUSED && app->status->retry_ms == 0);
    CHECK(has(app->home.problem, "|" HOST " refused the login|too many"));
    close_window();
}

static void at_connecting(void) {
    const nodis_node *view = app->home.views[LAB_CONNECTION_CONNECTING];
    nodis_rect moving = nodis_node_rect(nodis_node_first_child((nodis_node *)view)),
               top = nodis_node_rect(app->topbar.bar), lines = nodis_node_rect(app->home.connecting),
               first = nodis_node_rect(nodis_node_first_child(app->home.connecting)),
               area = nodis_node_rect(app->pages.area);
    int on = 0;
    CHECK(nodis_node_first_child(app->home.page) == view);
    CHECK(has(view, "|Connecting to " HOST
                    "|Profile gpu · asking the server for its status, your projects and storage|Times out after 10 s"));
    CHECK(moving.y == top.y + top.h && moving.h == 3 && moving.w == area.w);
    CHECK(nodis_node_get_bool(nodis_node_first_child((nodis_node *)view), "indeterminate", &on) == NODIS_OK && on);
    CHECK(fabs((lines.y + lines.h / 2) - (area.y + area.h / 2)) < 4);
    CHECK(first.w > 0 && fabs((first.x + first.w / 2) - (area.x + area.w / 2)) < 2);
    close_window();
}
static void at_broken(void) {
    CHECK(has(app->home.problem, "|Your settings have a problem|A line in client.conf is not of the form"));
    CHECK(in_window(app->home.correct));
    CHECK(!strstr(texts(app->home.views[LAB_CONNECTION_NONE]), "Trying again"));
    with_local();
    click(app->home.retry);
}

/* ------------------------------------------------ steps: this computer */

static void at_local(void) {
    int i;
    CHECK(says(app->home.title, "text", "this computer") && says(app->home.subtitle, "text", "Profile local · local"));
    for (i = 0; i < LAB_CARD_COUNT; i++) CHECK(in_window(app->home.cards[i].panel) == (i == LAB_CARD_DEVICES));
    CHECK(!in_window(app->home.running.panel) && !in_window(app->home.refresh));
    CHECK(has(card(LAB_CARD_DEVICES), "|CPU") && has(card(LAB_CARD_DEVICES), "|GPU"));
    close_window();
}

/* The cards lie in lines, in their order: in each as many as fit, which fill it and are alike in width and height.
 * Returns how many are in the first. */
static int columns(void) {
    nodis_rect area = nodis_node_rect(app->pages.area);
    float left = area.x + 24, room = area.w - 48;
    int i, n, first = 0;
    for (i = 0; i < LAB_CARD_COUNT; i += n) {
        nodis_rect a = nodis_node_rect(app->home.cards[i].panel), c = a;
        float right = left;
        for (n = 0; i + n < LAB_CARD_COUNT; n++, right = c.x + c.w + 16) {
            c = nodis_node_rect(app->home.cards[i + n].panel);
            if (c.y != a.y) break;
            CHECK(c.w >= 320 && c.h == a.h && fabs(c.w - a.w) <= 1 && fabs(c.x - right) <= 1);
        }
        CHECK(fabs(right - 16 - (left + room)) <= 1);
        CHECK(i + n == LAB_CARD_COUNT || (float)(n + 1) * 336 - 16 > room); /* the next one does not fit */
        if (!i) first = n;
    }
    return first;
}
static void at_wide(void) {
    CHECK(columns() == 3);
    resize_window(900, 700);
}
static int is_narrow(void) { return nodis_node_rect(app->pages.area).w == 699; }
static void at_narrow(void) {
    CHECK(columns() == 1);
    resize_window(960, 700);
}
static int is_middle(void) { return nodis_node_rect(app->pages.area).w == 759; }
static void at_middle(void) {
    CHECK(columns() == 2);
    click(app->sidemenu.toggle);
    resize_window(1200, 700);
}
static int is_collapsed(void) { return nodis_node_rect(app->pages.area).w == 1143; }
static void at_collapsed(void) {
    CHECK(columns() == 3);
    click_new();
}

/* -------------------------------------------------------------- scenarios */

static void with_wrong_token(void) {
    with_server();
    write_profile(gpu.port, "token = not-the-token");
}
static void without_login(void) {
    with_server();
    write_profile(gpu.port, "");
}
static void with_broken(void) { CHECK(write_private(conf, "default = gpu\nhost\n") == 0); }
static void nothing(void) {}

/* A busy computer (round 5a: models-many failed in a parallel run): Lab's thread is ready, but another thread has the
 * processor. What a pass of the window's loop is measured to take leaves that wait out, so that the computer being
 * busy does not make Lab seem slow; the wait still shows in the time on the clock. Each pass does 5 ms of work, as a
 * page with much on it does (a thread that does little is not kept waiting). (Linux: elsewhere the wait is not known,
 * and the scenario is not there.) */
#if defined(__linux__)
static SDL_AtomicInt crowding;
static SDL_Thread *crowder;
static int crowded_cpu, passes;
static int SDLCALL crowd_on(void *user) {
    cpu_set_t one;
    (void)user;
    CPU_ZERO(&one);
    CPU_SET(crowded_cpu, &one);
    if (sched_setaffinity(0, sizeof one, &one)) return -1;
    while (SDL_GetAtomicInt(&crowding)) {
    }
    return 0;
}
static void crowd(void) { /* Lab's thread on one processor, behind a thread that never waits */
    cpu_set_t one;
    crowded_cpu = sched_getcpu();
    CPU_ZERO(&one);
    CPU_SET(crowded_cpu, &one);
    CHECK(crowded_cpu >= 0 && sched_setaffinity(0, sizeof one, &one) == 0);
    SDL_SetAtomicInt(&crowding, 1);
    CHECK((crowder = SDL_CreateThread(crowd_on, "crowd", NULL)) != NULL); /* (first: a thread is as nice as its maker) */
    CHECK(setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10) == 0); /* (about a tenth of it) */
    passes = 0;
    measure_passes();
}
static double thread_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}
static void work(void *user) { /* in the pass after: what it does is measured */
    double until = thread_ms() + 5;
    (void)user;
    while (thread_ms() < until) {
    }
}
static int some_passes(void) {
    CHECK(nodis_window_post(app->win, work, NULL) == NODIS_OK);
    return ++passes > 40;
}
static void at_crowded(void) {
    int code = 0;
    SDL_SetAtomicInt(&crowding, 0);
    SDL_WaitThread(crowder, &code);
    printf("busy: the longest pass %.1f ms, %.1f ms on the clock\n", longest_pass_ms(), longest_wall_ms());
    CHECK(code == 0);
    CHECK(longest_wall_ms() > 4 * longest_pass_ms() && longest_wall_ms() > 20); /* it waited */
    CHECK(longest_pass_ms() < SMOOTH_MS);
    close_window();
}
#endif

static const scenario scenarios[] = {
    {"figures", with_server, LONG_MS, JOB_MS,
     {{connected, at_connected}, {same_uptime, set_quota}, {quota_shows, at_quota}, {job_shows, at_job}, {soon, away},
      {soon, back_home}, {plan_ended, at_plan_ended}, {soon, nothing}, {same_uptime, at_end}}},
    {"project", with_server, LONG_MS, LONG_MS,
     {{connected, at_wide}, {is_narrow, at_narrow}, {is_middle, at_middle}, {is_collapsed, at_collapsed},
      {is_open, escape}, {is_closed, click_new}, {is_open, click_title}, {is_closed, click_new}, {is_open, type_taken},
      {is_refused, at_taken}, {is_closed, at_created}}},
    {"names", with_server, LONG_MS, LONG_MS,
     {{connected, click_new}, {is_open, type_space}, {is_refused, at_wrong}, {soon, correct}, {can_create, at_right},
      {is_closed, at_test_project}}},
    {"hidden", with_token_alone, LONG_MS, LONG_MS,
     {{connected, click_new}, {is_open, type_hidden}, {is_refused, at_hidden}, {is_closed, close_window}}},
    {"created", with_slow_server, LONG_MS, LONG_MS, {{connected, nothing}, {some_made, close_window}}},
    {"lost", with_server, LONG_MS, LONG_MS,
     {{connected, lose}, {not_connected, at_lost}, {is_menu_open, at_menu}, {gone, at_gone}, {connected, at_back}}},
    {"back", with_server, SOON_MS, SOON_MS,
     {{connected, note_uptime}, {uptime_goes_on, stop_gpu}, {gone, at_gone_by_itself}, {connected, at_back}}},
    {"refused", with_wrong_token, LAB_CHECK_INTERVAL_MS, LONG_MS, {{not_connected, at_refused}, {connected, at_back}}},
    {"no-login", without_login, LONG_MS, LONG_MS, {{not_connected, at_no_login}}},
    {"locked", with_wrong_token, LAB_CHECK_INTERVAL_MS, LONG_MS, {{is_locked, at_locked}}},
    {"connecting", with_silence, LONG_MS, LONG_MS, {{connecting, at_connecting}}},
    {"local", with_local, LONG_MS, LONG_MS, {{connected, at_local}}},
    {"broken", with_broken, LONG_MS, LONG_MS, {{not_connected, at_broken}, {connected, at_local}}},
#if defined(__linux__)
    {"busy", with_server, LONG_MS, LONG_MS, {{connected, crowd}, {some_passes, at_crowded}}},
#endif
};

int main(int argc, char **argv) {
    int code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    cli_free();
    return code;
}
