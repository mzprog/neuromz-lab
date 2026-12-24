/* home_test.c — the Home page: what it shows is what the neuromz program shows for the same server and user, and it
 * follows the connection. One scenario of those at the end, as connect_test.
 *
 *   home_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "format.h"
#include "scenario.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LONG_MS 600000 /* an interval that does not come: what changes was asked for */
#define JOB_MS 100
#define SOON_MS 300

/* ------------------------------------------------------- what Home shows */

/* the texts of n and of what is in it, each after a "|" */
static void add_texts(const nodis_node *n, char *out, size_t size) {
    const char *text;
    nodis_node *k;
    if (nodis_node_get_string(n, "text", &text) == NODIS_OK && text[0]) {
        size_t used = strlen(out);
        snprintf(out + used, size - used, "|%s", text);
    }
    for (k = nodis_node_first_child((nodis_node *)n); k; k = nodis_node_next_sibling(k)) add_texts(k, out, size);
}

static char shown[8192];
static const char *texts(const nodis_node *n) {
    shown[0] = '\0';
    add_texts(n, shown, sizeof shown);
    return shown;
}

/* n shows this text, with others or not */
static int has(const nodis_node *n, const char *want) {
    if (strstr(texts(n), want)) return 1;
    fprintf(stderr, "  it shows \"%s\", expected \"%s\"\n", shown, want);
    return 0;
}

/* the same for a text that is cut into lines */
static int has_lines(const nodis_node *n, const char *want) {
    const char *p = want, *q;
    char *at;
    texts(n);
    for (at = shown; *at; at++) {
        for (p = want, q = at; *p && *q; p++) {
            while (*q == '|' || *q == ' ') q++;
            if (*p == ' ') continue;
            if (*p != *q) break;
            q++;
        }
        if (!*p) return 1;
    }
    fprintf(stderr, "  it shows \"%s\", expected \"%s\"\n", shown, want);
    return 0;
}

static int in_window(const nodis_node *n) {
    const nodis_node *root = nodis_window_root(app->win);
    while (n && n != root) n = nodis_node_parent((nodis_node *)n);
    return n != NULL;
}

/* the text that follows `name` in n ("" when there is none) */
static void value_in(const nodis_node *n, const char *name, char *out, size_t size) {
    char want[96];
    const char *at;
    snprintf(want, sizeof want, "|%s|", name);
    at = strstr(texts(n), want);
    if (at) at += strlen(want);
    snprintf(out, size, "%.*s", at ? (int)strcspn(at, "|") : 0, at ? at : "");
}

static const nodis_node *card(lab_card_id id) { return app->home.cards[id].body; }

/* --------------------------------------------------- the neuromz program */

static char *said; /* its last output */
static const char *cli(const char *a, const char *b, const char *c, const char *d) {
    const char *const args[] = {cli_program, a, b, c, d, NULL};
    int code = -1;
    SDL_free(said);
    said = run_program(args, NULL, &code);
    CHECK(code == 0);
    return said ? said : "";
}

static int cli_says(const char *want) {
    if (said && strstr(said, want)) return 1;
    fprintf(stderr, "  the program says: %s\n  expected: %s\n", said ? said : "", want);
    return 0;
}

/* -------------------------------------------------------- the same as it */

/* `show server`: the version, the user, the role, the storage and the limits */
static void check_server_cards(void) {
    static const struct {
        const char *label, *key;
    } limits[] = {{"Project storage", "quota_mb"},   {"Jobs at the same time", "max_concurrent_jobs"},
                  {"Jobs waiting", "max_queued_jobs"}, {"Epochs of a job", "max_epochs"},
                  {"GPU time a day", "gpu_minutes_per_day"}, {"Model kept loaded", "max_keep_alive_minutes"}};
    char a[128], b[128], c[128], want[600];
    const char *at;
    size_t i;
    int count = 0, commas = 0;
    cli("show", "server", NULL, NULL);
    value_in(card(LAB_CARD_SERVER), "Version", a, sizeof a);
    snprintf(want, sizeof want, "neuromz-server %s, up ", a);
    CHECK(a[0] && cli_says(want));
    CHECK(has(card(LAB_CARD_SERVER), "|Address|" HOST));
    value_in(card(LAB_CARD_YOU), "User", a, sizeof a);
    value_in(card(LAB_CARD_YOU), "Role", b, sizeof b);
    value_in(card(LAB_CARD_STORAGE), "Stored", c, sizeof c);
    snprintf(want, sizeof want, "You: %s, %s in project default, %s stored", a, b, c);
    CHECK(cli_says(want));
    for (i = 0; i < COUNT(limits); i++) {
        value_in(card(LAB_CARD_LIMITS), limits[i].label, a, sizeof a);
        snprintf(want, sizeof want, "%s %d", limits[i].key, atoi(a));
        if (a[0]) CHECK(cli_says(want));
        count += a[0] != '\0';
    }
    for (at = strstr(said, "Limits:"); at && *at && *at != '\n'; at++) commas += *at == ',';
    CHECK(count == commas + 1); /* it lists no more than Home */
    cli("show", "server", "--full", NULL);
    CHECK(has(card(LAB_CARD_YOU), "|Signed in with|token") && cli_says("You: sam (hmac-sha256, token "));
}

/* `project list`, `show device`, and `jobs list` when none runs */
static void check_other_cards(void) {
    const lab_status *s = app->status;
    char want[600], name[100], size[48];
    size_t i;
    cli("project", "list", NULL, NULL);
    for (i = 0; i < s->project_count; i++) {
        const lab_project *p = &s->projects[i];
        value_in(card(LAB_CARD_PROJECTS), p->name, name, sizeof name);
        CHECK((strcmp(name, "current") == 0) == p->is_default); /* (no other was chosen) */
        lab_format_bytes(p->usage, size, sizeof size);
        snprintf(want, sizeof want, "|%s%s|%s", p->name, p->is_default ? "|current" : "", size);
        CHECK(has(card(LAB_CARD_PROJECTS), want));
        snprintf(want, sizeof want, "%s%-20s owner %-14s %-10s", p->is_default ? "*" : " ", p->name, p->owner, size);
        CHECK(cli_says(want));
    }
    cli("show", "device", "--full", NULL);
    for (i = 0; i < s->device_count; i++) {
        const lab_device *d = &s->devices[i];
        const char *label = strcmp(d->name, "cuda") ? "CPU" : "GPU";
        int is_default = !strcmp(d->name, s->default_device);
        snprintf(want, sizeof want, "|%s%s|%s|", label, is_default ? "|default" : "",
                 d->ready ? "ready" : "not usable");
        CHECK(has(card(LAB_CARD_DEVICES), want));
        CHECK(has_lines(card(LAB_CARD_DEVICES), d->ready ? d->description : d->reason));
        snprintf(want, sizeof want, "  %-6s %s%s", d->name, d->ready ? "ready: " : "not usable: ",
                 d->ready ? d->description : d->reason);
        CHECK(cli_says(want));
        if (is_default) {
            snprintf(want, sizeof want, ": %s (the server's default", d->name);
            CHECK(cli_says(want));
        }
        if (d->ready && d->total_mb > 0) {
            snprintf(want, sizeof want, "|%.0f MiB", d->total_mb);
            CHECK(has(card(LAB_CARD_DEVICES), want) && cli_says(want + 1));
        }
    }
    cli("jobs", "list", "--state", "running");
    CHECK(!in_window(app->home.running.panel) && cli_says("(0 with state running"));
}

/* the uptime goes on: it is the same as the program's within a moment */
static int same_uptime(void) {
    char up[64], want[80];
    lab_backend_refresh(app->backend);
    value_in(card(LAB_CARD_SERVER), "Up for", up, sizeof up);
    snprintf(want, sizeof want, ", up %s\n", up);
    return strstr(cli("show", "server", NULL, NULL), want) != NULL;
}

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

static void write_table(const char *name, int rows, int first) {
    char path[1024], *text = SDL_malloc((size_t)rows * 12 + 16);
    size_t n;
    int i;
    n = (size_t)sprintf(text, "a,b,y\n");
    for (i = first; i < first + rows; i++)
        n += (size_t)sprintf(text + n, "%d,%d,%d\n", i & 1, i >> 1 & 1, (i ^ i >> 1) & 1);
    in_dir(path, sizeof path, name);
    CHECK(write_private(path, text) == 0);
    SDL_free(text);
}

/* A plan of three stages. Its mini-batches are few and long, so the states last. */
static void start_plan(void) {
    char a[1024], b[1024], c[1024], val[1024];
    const char *const create[] = {cli_program, "new", "2", "768", "768", "1", "--seed", "1", "--name", "slow", NULL};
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
    SDL_free(said);
    said = run_program(train, NULL, &code);
    CHECK(code == 0 && cli_says("3 stages"));
}

/* `jobs wait` on a terminal of its own (it draws its line on one only), into a file */
static void start_waiting(void) {
    char command[2200];
    const char *const args[] = {"script", "-qfec", command, wait_file, NULL};
    in_dir(wait_file, sizeof wait_file, "jobs-wait.txt");
    snprintf(command, sizeof command, "stty cols 200; '%s' jobs wait slow", cli_program);
    waiting = start_program(args, NULL, 0);
}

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
    value_in(body, "Last stage's validation loss", val, sizeof val);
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
        known->left = SDL_min(known->left, now.left);
        known->plan = SDL_min(known->plan, now.plan);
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
    if (value < 0 || least < 0 || (value >= least - off && value <= most + off)) return 1; /* (-1: not known yet) */
    fprintf(stderr, "  the program says %.1f s, Home %.1f to %.1f s\n", value, least, most);
    return 0;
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
        timed += j.left >= 0;
        planned += j.plan >= 0;
        CHECK(within(j.left, home_lines[i].left, home_lines[i].most_left, 1.0));
        CHECK(within(j.plan, home_lines[i].plan, home_lines[i].most_plan, 2.0));
    }
    SDL_free(text);
    printf("figures: %d states of `jobs wait` the same on Home (%d with the stage's time left, %d with the "
           "plan's), %d too short for Home\n",
           same, timed, planned, other);
    CHECK(same >= 3 && timed >= 1 && planned >= 1);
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
    CHECK(has(card(LAB_CARD_STORAGE), "|No quota set for this user"));
    check_server_cards();
    check_other_cards();
}

static void set_quota(void) {
    const char *const user[] = {"user", "sam", "key", "quota_mb", NULL};
    const char *const project[] = {"project", "default", "key", "quota_mb", NULL};
    CHECK(strstr(cli("show", "storage", NULL, NULL), "(no quota: "));
    as_admin("settings.set", user, "value", 100);
    as_admin("settings.set", project, "value", 200);
    click(app->home.refresh);
}
static int quota_shows(void) { return strstr(texts(card(LAB_CARD_STORAGE)), "|Quota|100.0 MiB") != NULL; }
static void at_quota(void) {
    check_server_cards();
    CHECK(has(card(LAB_CARD_LIMITS), "|Project storage|200 MiB"));
    CHECK(!strstr(texts(card(LAB_CARD_STORAGE)), "No quota"));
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
    value_in(card(LAB_CARD_STORAGE), "Stored", stored, sizeof stored);
    CHECK(strcmp(stored, "0 B") != 0);
    check_server_cards();
    check_other_cards();
    close_window();
}

/* ------------------------------------------------------- steps: a project */

static lab_new_project *dialog(void) { return &app->home.dialog; }
static int is_open(void) { return dialog()->dialog && nodis_node_rect(dialog()->create).w > 0; }
static int is_closed(void) { return !dialog()->dialog; }
static int is_refused(void) { return dialog()->dialog && nodis_node_first_child(dialog()->error) != NULL; }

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
    CHECK(has(dialog()->error, "conflict: "));
    CHECK(has(dialog()->create, "Create"));
    type_text("-2");
    click(dialog()->create);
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
    stop_server();
    click(app->home.refresh);
}
static void at_lost(void) {
    CHECK(nodis_node_first_child(app->home.page) == app->home.views[LAB_CONNECTION_NONE]);
    CHECK(has(app->home.problem, "|Can't reach " HOST "|") && app->status->error[0]);
    CHECK(has(app->home.again, "|Trying again every 10 min"));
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
    start_server();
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
static void at_gone_by_itself(void) {
    CHECK(has(app->home.again, "|Trying again every 1 s"));
    start_server();
}

static void at_refused(void) {
    CHECK(has(app->home.problem, "|unauthorized: "));
    CHECK(has(app->home.again, "|Trying again every 5 min"));
    write_profile("token = " TOKEN); /* the user corrects the file */
    click(app->home.retry);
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
    CHECK(has(app->home.problem, "|Can't read the client configuration|"));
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

/* the cards lie in as many columns as fit, and none is outside the page */
static int columns(void) {
    nodis_rect area = nodis_node_rect(app->pages.area);
    int i, n = 0;
    float right = -1;
    for (i = 0; i < LAB_CARD_COUNT; i++) {
        nodis_rect c = nodis_node_rect(app->home.cards[i].panel);
        CHECK(c.x >= area.x && c.x + c.w <= area.x + area.w && c.w >= 320);
        if (c.x > right) right = c.x + c.w, n++;
    }
    return n;
}
static void at_wide(void) {
    CHECK(columns() == 3);
    resize_window(900, 700);
}
static int is_narrow(void) { return nodis_node_rect(app->pages.area).w == 700 && app->home.columns == 1; }
static void at_narrow(void) { resize_window(960, 700); }
static int is_middle(void) { return nodis_node_rect(app->pages.area).w == 760; }
static void at_middle(void) {
    CHECK(columns() == 2);
    click(app->sidemenu.entries[LAB_SIDEMENU_TOGGLE].button);
    resize_window(1200, 700);
}
static int is_collapsed(void) { return nodis_node_rect(app->pages.area).w == 1144; }
static void at_collapsed(void) {
    CHECK(columns() == 3);
    click_new();
}

/* -------------------------------------------------------------- scenarios */

static void with_wrong_token(void) {
    with_server();
    write_profile("token = not-the-token");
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
    {"lost", with_server, LONG_MS, LONG_MS,
     {{connected, lose}, {not_connected, at_lost}, {is_menu_open, at_menu}, {gone, at_gone}, {connected, at_back}}},
    {"back", with_server, SOON_MS, SOON_MS,
     {{connected, note_uptime}, {uptime_goes_on, stop_server}, {gone, at_gone_by_itself}, {connected, at_back}}},
    {"refused", with_wrong_token, LAB_CHECK_INTERVAL_MS, LONG_MS, {{not_connected, at_refused}, {connected, at_back}}},
    {"connecting", listen_silently, LONG_MS, LONG_MS, {{connecting, at_connecting}}},
    {"local", with_local, LONG_MS, LONG_MS, {{connected, at_local}}},
    {"broken", with_broken, LONG_MS, LONG_MS, {{not_connected, at_broken}, {connected, at_local}}},
};

int main(int argc, char **argv) {
    int code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    SDL_free(said);
    return code;
}
