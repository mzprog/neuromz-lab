/* shown.c — what the window shows, and that the neuromz program says the same. */
#include "shown.h"

#include <SDL3/SDL_keycode.h>

#include "format.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* -------------------------------------------------------------- the window */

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

static char shown[65536];
const char *texts(const nodis_node *n) {
    shown[0] = '\0';
    add_texts(n, shown, sizeof shown);
    return shown;
}

int has(const nodis_node *n, const char *want) {
    if (strstr(texts(n), want)) return 1;
    fprintf(stderr, "  it shows \"%s\", expected \"%s\"\n", shown, want);
    return 0;
}

int in_window(const nodis_node *n) {
    const nodis_node *root = nodis_window_root(app->win);
    while (n && n != root) n = nodis_node_parent((nodis_node *)n);
    return n != NULL;
}

int has_focus(const nodis_node *n) { return nodis_window_focused(app->win) == n; }

void value_in(const nodis_node *n, const char *name, char *out, size_t size) {
    char want[96];
    const char *at;
    snprintf(want, sizeof want, "|%s|", name);
    at = strstr(texts(n), want);
    if (at) at += strlen(want);
    snprintf(out, size, "%.*s", at ? (int)strcspn(at, "|") : 0, at ? at : "");
}

const nodis_node *card(lab_card_id id) { return app->home.cards[id].panel; }

void check_connection(nodis_color color, const char *text) {
    CHECK(has_color(app->topbar.dot, color));
    CHECK(has_color(app->statusbar.dot, color));
    CHECK(says(app->statusbar.text, "text", text));
}

void check_account(const char *letter, const char *account, const char *role) {
    CHECK(says(app->topbar.avatar, "text", letter));
    CHECK(says(app->topbar.account, "text", account));
    CHECK(says(app->topbar.role, "text", role));
}

int is_laid_out(const nodis_node *n) { return n && in_window(n) && nodis_node_rect(n).w > 0; }

/* ----------------------------------------------------------- the dialogs */

/* only the window knows Nodis's; it has the focus in it */
static nodis_node *dialog(void) {
    nodis_node *n = nodis_window_focused(app->win);
    while (n && nodis_node_parent(n)) n = nodis_node_parent(n);
    return n == nodis_window_root(app->win) || n == app->form.dialog ? NULL : n;
}

static int passes; /* since it was there: it is laid out after a few */
int is_asked(void) { return dialog() && passes++ > 2; }

void answer(int yes) { /* (Cancel has the focus) */
    passes = 0;
    if (yes) press(SDLK_TAB);
    press(SDLK_RETURN);
}

const char *question(void) { return texts(dialog()); }

int question_has(const char *want) {
    if (strstr(question(), want)) return 1;
    fprintf(stderr, "  the question is \"%s\", expected \"%s\"\n", question(), want);
    return 0;
}

/* ---------------------------------------------- the project that is open */

static lab_project_view *project(void) { return &app->projects.one; }

int outcome_is(const char *text) {
    const char *said_there = "";
    nodis_node_get_string(project()->outcome, "text", &said_there);
    return !project()->waiting && !project()->agreed && !strncmp(said_there, text, strlen(text)) && said_there[0];
}

/* ----------------------------------------------------- the neuromz program */

static char *said; /* its last output */

const char *cli_run(const char *const *args) {
    int code = -1;
    SDL_free(said);
    said = run_program(args, NULL, &code);
    CHECK(code == 0);
    if (code) fprintf(stderr, "  the program says: %s\n", said ? said : "");
    return said ? said : "";
}

const char *cli(const char *a, const char *b, const char *c, const char *d) {
    const char *const args[] = {cli_program, "--profile", app->status->profile, a, b, c, d, NULL};
    return cli_run(args);
}

void cli_free(void) {
    SDL_free(said);
    said = NULL;
}

const char *cli_in_music(const char *a, const char *b, const char *c, const char *d) {
    const char *const args[] = {cli_program, "--profile", "gpu", "--project", "music", a, b, c, d, NULL};
    return cli_run(args);
}

int cli_has_result(const char *key, double value) {
    char want[64];
    double number = 0;
    const char *at;
    snprintf(want, sizeof want, "\"%s\":", key);
    at = said ? strstr(said, "\"result\":") : NULL; /* (before it is the progress, maybe of an earlier epoch) */
    at = at ? strstr(at, want) : NULL;
    if (at && SDL_sscanf(at + strlen(want), "%lf", &number) == 1 && fabs(number - value) < 1e-5) return 1;
    fprintf(stderr, "  the program says: %s\n  expected: %s %g\n", said ? said : "", want, value);
    return 0;
}

int is_wide_enough(const nodis_node *n) { return nodis_node_rect(n).w >= 150; }

int cli_says(const char *want) {
    if (said && strstr(said, want)) return 1;
    fprintf(stderr, "  the program says: %s\n  expected: %s\n", said ? said : "", want);
    return 0;
}

/* -------------------------------------------------------- the same as it */

void check_server_cards(void) {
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
    snprintf(want, sizeof want, "|Address|%s", app->status->host);
    CHECK(has(card(LAB_CARD_SERVER), want));
    value_in(card(LAB_CARD_YOU), "User", a, sizeof a);
    value_in(card(LAB_CARD_YOU), "Role", b, sizeof b);
    value_in(card(LAB_CARD_PROJECTS), "Stored", c, sizeof c);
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
    value_in(card(LAB_CARD_YOU), "User", a, sizeof a);
    snprintf(want, sizeof want, "You: %s (hmac-sha256, token ", a);
    CHECK(has(card(LAB_CARD_YOU), "|Signed in with|token") && cli_says(want));
}

void check_devices(void) {
    const lab_status *s = app->status;
    char want[600];
    size_t i;
    cli("show", "device", "--full", NULL);
    CHECK(s->device_count == 2);
    for (i = 0; i < s->device_count; i++) {
        const lab_device *d = &s->devices[i];
        const char *label = strcmp(d->name, "cuda") ? "CPU" : "GPU", *text = d->ready ? d->description : d->reason;
        /* (the reason on this computer goes on with the folder of the program that asks) */
        int length = (int)(s->local && !d->ready ? strcspn(text, "(") : strlen(text));
        int is_default = !strcmp(d->name, s->default_device);
        snprintf(want, sizeof want, "|%s%s|%s|", label, is_default ? "|default" : "",
                 d->ready ? "ready" : "not usable");
        CHECK(has(card(LAB_CARD_DEVICES), want));
        CHECK(has(card(LAB_CARD_DEVICES), text));
        snprintf(want, sizeof want, "  %-6s %s%.*s", d->name, d->ready ? "ready: " : "not usable: ", length, text);
        CHECK(cli_says(want));
        if (is_default) {
            snprintf(want, sizeof want, s->local ? "Device: %s [auto]" : ": %s (the server's default", d->name);
            CHECK(cli_says(want));
        }
        if (d->ready && d->total_mb > 0) {
            snprintf(want, sizeof want, "|%.0f MiB", d->total_mb);
            CHECK(has(card(LAB_CARD_DEVICES), want) && cli_says(want + 1));
        }
    }
}

void check_other_cards(void) {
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
    check_devices();
    cli("jobs", "list", "--state", "running");
    snprintf(want, sizeof want, "(%d with state running", (int)s->running);
    CHECK(in_window(app->home.running.panel) == (s->running > 0) && cli_says(want));
}

int same_uptime(void) {
    char up[64], want[80];
    lab_backend_refresh(app->backend);
    value_in(card(LAB_CARD_SERVER), "Up for", up, sizeof up);
    snprintf(want, sizeof want, ", up %s\n", up);
    return strstr(cli("show", "server", NULL, NULL), want) != NULL;
}
