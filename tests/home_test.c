/* home_test.c — the Home page: what it shows is what the neuromz program shows for the same server and user, and it
 * follows the connection. One scenario of those at the end, as connect_test.
 *
 *   home_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "backend/name.h"
#include "scenario.h"
#include "shown.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LONG_MS 600000 /* an interval that does not come: what changes was asked for */
#define JOB_MS 100
#define SOON_MS 300
#define LAG_S 0.5
#define SOME 8
#define ROUNDED_S 0.5 /* ("17s") */

/* ------------------------------------------------------ the training job */

/* a state of the job: what Home and `jobs wait` say of it */
typedef struct job_line {
    char text[160]; /* "stage 1/3  50%  epoch 1/2  evaluating 89%" */
    char loss[24], val[24];
    double left, plan;           /* s; -1: not said */
    double most_left, most_plan; /* (Home: the longest seen in this state; above, the shortest) */
} job_line;

static job_line home_lines[4000];
static size_t home_count;
static char last_val[24]; /* the last stage's, on Home */
static SDL_Process *waiting; /* `jobs wait` */
static char wait_file[1024];

/* "2.8s", "42s", "1m 40s" */
static double seconds_of(const char *text) {
    int m, sec;
    if (!text[0]) return -1;
    return sscanf(text, "%dm %ds", &m, &sec) == 2 ? m * 60 + sec : atof(text);
}

/* A plan of three stages. Its mini-batches are few and long, so the states last: `jobs wait` draws one a second.
 * (A server cuts a longer table into more stages.) */
static void start_plan(void) {
    char a[1024], b[1024], c[1024], val[1024];
    const char *const create[] = {cli_program, "new", "2", "1600", "1600", "1", "--seed", "1", "--name", "slow", NULL};
    const char *const train[] = {cli_program, "-m", "slow", "train", a, b, c, "--inputs", "0-1", "--targets", "2",
                                 "--epochs", "2", "--batch", "4000", "--lr", "0.001", "--target-loss", "0",
                                 "--val-file", val, "--device", "cpu", "--stages", "--detach", NULL};
    int code = -1;
    write_table("a.csv", 8000, 0);
    write_table("b.csv", 8000, 1);
    write_table("c.csv", 8000, 2);
    write_table("val.csv", 200, 0);
    in_dir(a, sizeof a, "a.csv");
    in_dir(b, sizeof b, "b.csv");
    in_dir(c, sizeof c, "c.csv");
    in_dir(val, sizeof val, "val.csv");
    SDL_free(run_program(create, NULL, &code));
    CHECK(code == 0);
    cli_run(train);
    CHECK(cli_says("3 stages"));
}

/* `jobs wait` on a terminal of its own (it draws its line on one only), into a file */
static void start_waiting(void) {
    char command[2200];
    const char *const args[] = {"script", "-qfec", command, wait_file, NULL};
    in_dir(wait_file, sizeof wait_file, "jobs-wait.txt");
    snprintf(command, sizeof command, "stty cols 200; '%s' jobs wait slow", cli_program);
    waiting = start_program(args, NULL, 0);
}

/* the shorter of two times, or the one that is known */
static double shorter(double a, double b) { return a < 0 || (b >= 0 && b < a) ? b : a; }

/* keep what Home shows of the job now, as the program would say it */
static void note_job(void) {
    const nodis_node *body = app->home.running.body;
    char percent[16] = "", epoch[32] = "", phase[64] = "", left[32], plan[32], val[24];
    const char *all, *detail, *at;
    long long stages = 0, stage = 0, of = 0;
    job_line now, *known;
    size_t i;
    memset(&now, 0, sizeof now);
    value_in(body, "Loss", now.loss, sizeof now.loss);
    value_in(body, "Validation loss", now.val, sizeof now.val);
    value_in(body, "Last val", val, sizeof val);
    value_in(body, "Stage left", left, sizeof left);
    value_in(body, "Plan left", plan, sizeof plan);
    if (val[0]) snprintf(last_val, sizeof last_val, "%s", val);
    all = texts(body);
    detail = strstr(all, "|plan of ");
    CHECK(strncmp(all, "|slow|plan of ", 14) == 0 && detail);
    if (!detail) return;
    CHECK(sscanf(detail, "|plan of %lld stages · stage %lld/%lld", &stages, &stage, &of) == 3 && stages == of);
    at = strstr(detail, "/3 · ");
    if (at) snprintf(phase, sizeof phase, "%.*s", (int)strcspn(at + strlen("/3 · "), "|"), at + strlen("/3 · "));
    at = strchr(detail + 1, '|');
    if (at) CHECK(sscanf(at, "|%15[0-9%%]|epoch %31[0-9/]", percent, epoch) >= 1);
    snprintf(now.text, sizeof now.text, "stage %lld/%lld  %s  epoch %s  %s", stage, of, percent, epoch, phase);
    now.left = now.most_left = seconds_of(left);
    now.plan = now.most_plan = seconds_of(plan);
    for (i = 0; i < home_count; i++) {
        known = &home_lines[i];
        if (strcmp(known->text, now.text) || strcmp(known->loss, now.loss) || strcmp(known->val, now.val)) continue;
        known->left = shorter(known->left, now.left);
        known->plan = shorter(known->plan, now.plan);
        known->most_left = SDL_max(known->most_left, now.left);
        known->most_plan = SDL_max(known->most_plan, now.plan);
        return;
    }
    if (home_count < COUNT(home_lines)) home_lines[home_count++] = now;
}

/* a live line of `jobs wait`: 1 = read */
static int read_line(const char *line, job_line *j) {
    const char *phase, *end, *at;
    memset(j, 0, sizeof *j);
    j->left = j->plan = -1;
    if (strncmp(line, "  stage ", 8) || !(phase = strstr(line, "  epoch "))) return 0;
    if (!(phase = strstr(phase + 2, "  "))) return 0; /* (between two phases) */
    end = strstr(phase + 2, "  ");
    snprintf(j->text, sizeof j->text, "%.*s", (int)((end ? end : line + strlen(line)) - line - 2), line + 2);
    if ((at = strstr(line, "  loss ")) != NULL) sscanf(at, "  loss %23s", j->loss);
    if ((at = strstr(line, "  val ")) != NULL) sscanf(at, "  val %23s", j->val);
    if (end && strstr(end, " left")) j->left = seconds_of(end + 2);
    if ((at = strstr(line, " left, plan ")) != NULL) j->plan = seconds_of(at + strlen(" left, plan "));
    return 1;
}

static int within(double value, double least, double most, double off) {
    if (value >= least - off && value <= most + off) return 1;
    fprintf(stderr, "  the program says %.1f s, Home %.1f to %.1f s\n", value, least, most);
    return 0;
}

/* The program's times, against those that Home said in the same epoch at the same percent of the stage: they are about
 * that point, whatever the phase. They count when both know them. At one percent such a time grows as the seconds go
 * by, the faster the less is done, and the two do not look at the same moment: LAG_S apart is right. */
static void compare_times(const job_line *j, int *timed, int *planned) {
    size_t i, point = (size_t)(strstr(j->text, "  epoch ") - j->text) + strlen("  epoch 1/2");
    job_line home = {.left = -1, .plan = -1, .most_left = -1, .most_plan = -1};
    int stage = 0, stages = 0, percent = 0;
    double off;
    CHECK(sscanf(j->text, "stage %d/%d  %d%%", &stage, &stages, &percent) == 3);
    for (i = 0; i < home_count; i++) {
        const job_line *k = &home_lines[i];
        if (strncmp(k->text, j->text, point)) continue;
        home.left = shorter(home.left, k->left);
        home.plan = shorter(home.plan, k->plan);
        home.most_left = SDL_max(home.most_left, k->most_left);
        home.most_plan = SDL_max(home.most_plan, k->most_plan);
    }
    off = ROUNDED_S + LAG_S * (100 - percent) / percent;
    if (j->left >= 0 && home.left >= 0) {
        CHECK(within(j->left, home.left, home.most_left, off));
        ++*timed;
    }
    if (j->plan >= 0 && home.plan >= 0) {
        off += LAG_S * (stages - stage) * 100 / percent;
        CHECK(within(j->plan, home.plan, home.most_plan, off));
        ++*planned;
    }
}

/* Home showed this loss and this validation loss in that stage, not in the same state */
static int figures_seen(const job_line *j) {
    int loss = !j->loss[0], val = !j->val[0];
    size_t i;
    for (i = 0; i < home_count; i++) {
        if (strncmp(home_lines[i].text, j->text, strlen("stage 1/3"))) continue;
        loss |= !strcmp(home_lines[i].loss, j->loss);
        val |= !strcmp(home_lines[i].val, j->val);
    }
    return loss && val;
}

/* Each state that `jobs wait` drew is one that Home showed, with the same figures. In the first
 * stage the program takes the plan's pace from the percent of its look before: its time for the plan is compared when
 * that percent was the same. */
static void compare_with_wait(void) {
    char *text = SDL_LoadFile(wait_file, NULL), *line, *rest = text, val[24] = "", before[24] = "", percent[24];
    int same = 0, other = 0, timed = 0, planned = 0;
    CHECK(text != NULL);
    while (text && (line = SDL_strtok_r(rest, "\r\n", &rest)) != NULL) {
        job_line j;
        size_t i, n = strlen(line);
        const char *at;
        while (n && line[n - 1] == ' ') line[--n] = '\0';
        if (strstr(line, "@stage2") && (at = strstr(line, "  val ")) != NULL) sscanf(at, "  val %23s", val);
        if (!read_line(line, &j)) continue;
        snprintf(percent, sizeof percent, "%.*s", (int)strcspn(j.text, "%"), j.text);
        if (!strncmp(percent, "stage 1/", 8) && strcmp(percent, before)) j.plan = -1;
        snprintf(before, sizeof before, "%s", percent);
        compare_times(&j, &timed, &planned);
        for (i = 0; i < home_count && strcmp(home_lines[i].text, j.text); i++) {
        }
        if (i == home_count) { /* a state shorter than Home's interval */
            other++;
            continue;
        }
        while (i < home_count && !(!strcmp(home_lines[i].text, j.text) && !strcmp(home_lines[i].loss, j.loss) &&
                                   !strcmp(home_lines[i].val, j.val)))
            i++;
        if (i == home_count) { /* the figures changed within the state */
            other++;
            CHECK(figures_seen(&j));
            if (!figures_seen(&j)) fprintf(stderr, "  only the program says: %s\n", line);
            continue;
        }
        same++;
    }
    SDL_free(text);
    printf("figures: %d states of `jobs wait` the same on Home, %d too short for Home; the stage's time left compared "
           "%d times, the plan's %d times\n",
           same, other, timed, planned);
    CHECK(same >= 3 && timed >= 3 && planned >= 1);
    CHECK(val[0] && same_text(last_val, val));
}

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
    if (in_window(app->home.running.panel)) return app->status->job.stage == 1;
    lab_backend_refresh(app->backend); /* it may wait still */
    return 0;
}
static void at_job(void) {
    char want[200];
    CHECK((nodis_node_state(app->home.monitor) & NODIS_STATE_DISABLED) && in_window(app->home.monitor));
    cli("jobs", "list", "--state", "running");
    snprintf(want, sizeof want, "  %-7s %-10s %-11s ", app->status->job.id, "train", "running");
    CHECK(cli_says(want) && cli_says("(1 with state running") && cli_says(" slow "));
    CHECK(app->status->running == 1);
    lab_app_show(app, LAB_PAGE_JOBS); /* away from Home it is not followed */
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
        note_job();
        return 0;
    }
    if (not_connected()) lab_backend_refresh(app->backend); /* on a busy disk the server may not answer in time */
    if (!connected()) return 0;
    return waiting && SDL_WaitProcess(waiting, false, NULL);
}
static void at_plan_ended(void) {
    SDL_DestroyProcess(waiting);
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
    CHECK(has(app->home.problem, "|Can't reach " HOST "|") && app->status->error[0]);
    CHECK(has(app->home.again, "|Trying again every 10 min") && !in_window(app->home.correct));
    click(app->home.switch_profile);
}
static void at_menu(void) {
    press(SDLK_ESCAPE);
    click(app->home.retry); /* the server is still stopped */
}
static int gone(void) { return not_connected() && strstr(app->status->error, "cannot connect to " HOST) != NULL; }
static void at_gone(void) {
    char want[300];
    snprintf(want, sizeof want, "|%.60s", app->status->error);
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
    CHECK(has(app->home.problem, "|Can't sign in to " HOST "|" HOST " needs a token or a user"));
    CHECK(in_window(app->home.correct) && app->status->retry_ms == 0); /* (another check would end the same) */
    close_window();
}

/* too many wrong logins: the server refuses them all for a while, and says how long */
static int tries;
static int is_locked(void) {
    if (not_connected() && strstr(app->status->error, "too many")) return 1;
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
};

int main(int argc, char **argv) {
    int code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    cli_free();
    return code;
}
