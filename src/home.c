/* home.c — the Home page. It has a view for each state of the connection:
 *
 *   connected       a header; the job that runs, if any; the cards, as many beside each other as fit
 *   connecting      a bar that moves, and what is being done
 *   not connected   an alert box: why, when it is tried again, and what the user can do
 *
 * The views and the cards stay; the lines in them are made anew from each status, but for the projects. */
#include "home.h"

#include "app.h"
#include "backend/rights.h"
#include "format.h"
#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define ALERT_WIDTH 640     /* at most; the page may have less */
#define ALERT_MIN_WIDTH 400 /* its three buttons beside each other */
#define MOVING_BAR_HEIGHT 3

/* ----------------------------------------------------------- small parts */

static nodis_node *bar(nodis_node *parent, double value) {
    nodis_node *n = lab_node(parent, "progress");
    lab_num(n, "value", value > 1 ? 1 : value);
    return n;
}

/* ------------------------------------------------------------- the cards */

static void fill_server(lab_home *h, nodis_node *body, const lab_status *s) {
    char up[48];
    lab_format_duration((double)s->uptime_s, up, sizeof up);
    lab_line(body, "Version", s->version, h->theme);
    lab_line(body, "Up for", up, h->theme);
    lab_line(body, "Address", s->host, h->theme);
}

static void fill_you(lab_home *h, nodis_node *body, const lab_status *s) {
    lab_line(body, "User", s->user, h->theme);
    lab_line(body, "Role", s->role[0] ? s->role : "none", h->theme);
    lab_line(body, "Signed in with", s->signed_in, h->theme);
}

static long long limit_of(const lab_status *s, const char *name) {
    size_t i;
    for (i = 0; i < s->limit_count; i++)
        if (!strcmp(s->limits[i].name, name)) return s->limits[i].value;
    return 0;
}

static void fill_devices(lab_home *h, nodis_node *body, const lab_status *s) {
    const nodis_theme *t = h->theme;
    size_t i;
    for (i = 0; i < s->device_count; i++) {
        const lab_device *d = &s->devices[i];
        nodis_node *device = lab_node(body, "device"), *top = lab_row(device, "line"), *state;
        char text[96];
        lab_num(top, "gap", t->spacing[2]);
        lab_label(top, strcmp(d->name, "cuda") ? "CPU" : "GPU");
        if (!strcmp(d->name, s->default_device)) lab_mark(top, "default", t);
        lab_spacer(top);
        state = lab_label(top, d->ready ? "ready" : "not usable");
        lab_color(state, "color", d->ready ? t->success : t->text_muted);
        lab_paragraph(device, d->ready ? d->description : d->reason, t->text_muted);
        if (!d->ready || d->total_mb <= 0) continue;
        if (d->free_mb >= 0) snprintf(text, sizeof text, "%.0f MiB, %.0f MiB free", d->total_mb, d->free_mb);
        else snprintf(text, sizeof text, "%.0f MiB", d->total_mb);
        lab_muted(device, text, t);
    }
}

static void fill_limits(lab_home *h, nodis_node *body, const lab_status *s) {
    static const char *const names[] = {"quota_mb",   "max_concurrent_jobs", "max_queued_jobs",
                                        "max_epochs", "gpu_minutes_per_day", "max_keep_alive_minutes"};
    size_t i;
    for (i = 0; i < sizeof names / sizeof names[0]; i++) {
        long long value = limit_of(s, names[i]);
        char number[32], text[80];
        if (!value) continue;
        snprintf(number, sizeof number, "%lld", value);
        lab_line(body, lab_format_setting(names[i], number, text, sizeof text), text, h->theme);
    }
    if (!s->limit_count) lab_muted(body, "No limits set for this user", h->theme);
}

/* what the user has stored, in all projects */
static void fill_storage(lab_home *h, nodis_node *body, const lab_status *s) {
    long long quota = s->quota_mb * 1048576;
    char text[48];
    lab_format_bytes(s->storage_used, text, sizeof text);
    lab_line(body, "Stored", text, h->theme);
    if (quota <= 0) {
        lab_muted(body, quota ? "The server does not say the quota" : "No quota set for this user", h->theme);
        return;
    }
    lab_format_bytes(quota, text, sizeof text);
    lab_line(body, "Quota", text, h->theme);
    bar(body, (double)s->storage_used / (double)quota);
}

static const struct {
    const char *title;
    void (*fill)(lab_home *h, nodis_node *body, const lab_status *s);
} cards[LAB_CARD_COUNT] = {
    [LAB_CARD_SERVER] = {"Server", fill_server},       [LAB_CARD_YOU] = {"You", fill_you},
    [LAB_CARD_LIMITS] = {"Limits", fill_limits},       [LAB_CARD_DEVICES] = {"Devices", fill_devices},
    [LAB_CARD_PROJECTS] = {"Projects", fill_storage},
};

/* ------------------------------------------------------- the running job */

/* a small name over a value */
static void figure(nodis_node *parent, const char *name, const char *value, const nodis_theme *t) {
    nodis_node *n = lab_node(parent, "figure");
    lab_num(n, "gap", t->spacing[0]);
    lab_muted(n, name, t);
    lab_label(n, value);
}

/* (nothing for a figure that is not known yet) */
static void number(nodis_node *parent, const char *name, int digits, double value, const nodis_theme *t) {
    char text[48];
    if (isnan(value)) return;
    snprintf(text, sizeof text, "%.*g", digits, value);
    figure(parent, name, text, t);
}

static void duration(nodis_node *parent, const char *name, double seconds, const nodis_theme *t) {
    char text[48];
    if (seconds < 0) return;
    lab_format_duration(seconds, text, sizeof text);
    figure(parent, name, text, t);
}

static void fill_running(lab_home *h, const lab_status *s) {
    const nodis_theme *t = h->theme;
    const lab_job *j = &s->job;
    nodis_node *body = h->running.body, *n;
    char text[256];
    lab_wrap(lab_heading(body, j->model, t->font_large));
    if (j->stage)
        snprintf(text, sizeof text, "plan of %lld stages · stage %lld/%lld%s%s", j->stages, j->stage, j->stages,
                 j->phase[0] ? " · " : "", j->phase);
    else snprintf(text, sizeof text, "%s", j->phase);
    lab_paragraph(body, text, t->text_muted);

    n = lab_row(body, "line");
    lab_num(n, "gap", t->spacing[3]);
    lab_num(bar(n, j->done), "grow", 1);
    snprintf(text, sizeof text, "%d%%", (int)(100 * j->done));
    lab_label(n, text);
    if (j->epochs) {
        snprintf(text, sizeof text, "epoch %lld/%lld", j->epoch, j->epochs);
        lab_muted(n, text, t);
    }

    n = lab_row(body, "figures");
    lab_check(nodis_node_set_bool(n, "flex_wrap", 1));
    lab_num(n, "gap", t->spacing[6]);
    /* (as many digits as `jobs wait` prints) */
    number(n, "Loss", 5, j->loss, t);
    number(n, "Validation loss", 5, j->val, t);
    number(n, "Last val", 6, j->last_val, t);
    duration(n, j->stage ? "Stage left" : "Time left", j->left_s, t);
    duration(n, "Plan left", j->plan_left_s, t);
    if (s->running > 1) {
        snprintf(text, sizeof text, "and %d more running", (int)s->running - 1);
        lab_muted(body, text, t);
    }
}

/* ------------------------------------------------------------- connected */

static void on_refresh(nodis_event *ev, void *user) {
    lab_app *app = user;
    (void)ev;
    lab_backend_refresh(app->backend);
}

static void on_new_project(nodis_event *ev, void *user) {
    lab_app *app = user;
    (void)ev;
    lab_new_project_open(app);
}

static nodis_node *build_connected(lab_home *h, struct lab_app *app) {
    const nodis_theme *t = h->theme;
    nodis_node *view = NULL, *names, *projects;
    int i;
    lab_check(nodis_node_create(&view, "scroll"));
    lab_num(view, "grow", 1);
    h->content = lab_node(view, "content");
    lab_num(h->content, "padding", t->spacing[5]);
    lab_num(h->content, "gap", t->spacing[4]);

    h->header = lab_row(h->content, "header");
    names = lab_node(h->header, "names");
    lab_num(names, "grow", 1);
    lab_num(names, "gap", t->spacing[1]);
    h->title = lab_wrap(lab_label(names, ""));
    lab_num(h->title, "font_size", t->font_title);
    lab_str(h->title, "font_family", "mono");
    h->subtitle = lab_paragraph(names, "", t->text_muted);
    h->refresh = lab_quiet_button(h->header, "Refresh", t);
    lab_on_click(h->refresh, on_refresh, app);

    lab_card_build(&h->running, "Running now", t);
    lab_spacer(h->running.head);
    h->monitor = lab_quiet_button(h->running.head, "Open monitor", t);
    lab_enable(h->monitor, 0); /* (there is no monitor yet) */

    h->rows = lab_cards(h->content, t);
    for (i = 0; i < LAB_CARD_COUNT; i++) lab_card_build(&h->cards[i], cards[i].title, t);
    projects = h->cards[LAB_CARD_PROJECTS].panel;
    lab_project_list_build(&h->projects, app, projects);
    lab_num(h->projects.rows.box, "padding_top", t->spacing[2] + LAB_LINE);
    lab_border(h->projects.rows.box, "border_top", t);
    h->new_project = lab_quiet_button(projects, "+ New project", t); /* (while the user may create one) */
    lab_on_click(h->new_project, on_new_project, app);
    return view;
}

/* All the cards, in their order, or for this computer only the one with the devices. */
static void choose_cards(lab_home *h, int local) {
    int first = local ? LAB_CARD_DEVICES : 0, end = local ? first + 1 : LAB_CARD_COUNT, i;
    if ((int)nodis_node_child_count(h->rows) == end - first) return;
    for (i = 0; i < LAB_CARD_COUNT; i++) lab_detach(h->cards[i].panel);
    for (i = first; i < end; i++) lab_attach(h->rows, h->cards[i].panel);
}

static void show_connected(lab_home *h, const lab_status *s) {
    char text[512], up[48];
    int i;
    if (s->local) {
        snprintf(text, sizeof text, "Profile %s · local", s->profile);
        lab_str(h->title, "text", s->host);
    } else {
        snprintf(text, sizeof text, "%s@%s", s->user, s->host);
        lab_str(h->title, "text", text);
        lab_format_duration((double)s->uptime_s, up, sizeof up);
        snprintf(text, sizeof text, "Profile %s · %s %s · up %s", s->profile, s->server, s->version, up);
    }
    lab_str(h->subtitle, "text", text);
    lab_place(h->header, h->refresh, NULL, !s->local); /* (it asks a server) */
    lab_clear(h->running.body);
    if (s->running) fill_running(h, s);
    lab_place(h->content, h->running.panel, h->rows, s->running > 0);
    choose_cards(h, s->local);
    for (i = 0; i < LAB_CARD_COUNT; i++) {
        lab_clear(h->cards[i].body);
        cards[i].fill(h, h->cards[i].body, s);
    }
    lab_project_list_show(&h->projects, s);
    lab_place(h->cards[LAB_CARD_PROJECTS].panel, h->new_project, NULL, lab_may_create_project(s));
}

/* ------------------------------------------------------------ connecting */

static nodis_node *build_connecting(lab_home *h) {
    nodis_node *view = NULL, *moving;
    lab_check(nodis_node_create(&view, "connecting"));
    lab_num(view, "grow", 1);
    moving = lab_node(view, "progress");
    lab_num(moving, "height", MOVING_BAR_HEIGHT);
    lab_check(nodis_node_set_bool(moving, "indeterminate", 1));
    lab_spacer(view);
    h->connecting = lab_node(view, "lines");
    lab_num(h->connecting, "padding", h->theme->spacing[5]);
    lab_num(h->connecting, "gap", h->theme->spacing[2]);
    lab_spacer(view);
    return view;
}

static void show_connecting(lab_home *h, const lab_status *s) {
    const nodis_theme *t = h->theme;
    char text[400];
    nodis_node *n;
    lab_clear(h->connecting);
    snprintf(text, sizeof text, "Connecting to %s", s->host);
    lab_wrap(lab_heading(h->connecting, text, t->font_title));
    snprintf(text, sizeof text, "Profile %s · asking the server for its status, your projects and storage", s->profile);
    lab_paragraph(h->connecting, text, t->text_muted);
    snprintf(text, sizeof text, "Times out after %d s", LAB_TIMEOUT_S);
    lab_muted(h->connecting, text, t);
    for (n = nodis_node_first_child(h->connecting); n; n = nodis_node_next_sibling(n))
        lab_str(n, "text_align", "center");
}

/* --------------------------------------------------------- not connected */

static void on_switch_profile(nodis_event *ev, void *user) {
    (void)ev;
    lab_topbar_open_menu(user);
}

static void on_correct(nodis_event *ev, void *user) {
    lab_app *app = user;
    (void)ev;
    lab_app_show(app, LAB_PAGE_SETTINGS);
    lab_settings_correct(&app->settings, app->status);
}

/* what is wrong may be in the profile */
static int is_in_settings(lab_failure f) { return f != LAB_FAILURE_UNREACHED && f != LAB_FAILURE_ERROR; }

static nodis_node *build_not_connected(lab_home *h, struct lab_app *app) {
    const nodis_theme *t = h->theme;
    nodis_node *view = NULL, *middle, *alert, *line;
    lab_check(nodis_node_create(&view, "scroll")); /* (an error may be long, and the window low) */
    lab_num(view, "grow", 1);
    lab_num(view, "padding", t->spacing[5]);
    lab_str(view, "align", "center");
    lab_spacer(view);
    middle = lab_node(view, "middle");
    lab_num(middle, "max_width", ALERT_WIDTH);
    lab_num(middle, "gap", t->spacing[4]);
    alert = lab_node(middle, "panel");
    lab_color(alert, "border_color", t->danger);
    h->problem = lab_node(alert, "problem");
    lab_num(h->problem, "gap", t->spacing[1]);
    line = lab_row(middle, "line"); /* the buttons go under the text when there is no room beside it */
    lab_check(nodis_node_set_bool(line, "flex_wrap", 1));
    lab_num(line, "gap", t->spacing[2]);
    h->again = lab_label(line, "");
    lab_color(h->again, "color", t->text_muted);
    h->buttons = lab_row(line, "buttons");
    lab_num(h->buttons, "grow", 1);
    lab_num(h->buttons, "gap", t->spacing[2]);
    lab_spacer(h->buttons);
    h->switch_profile = lab_quiet_button(h->buttons, "Switch profile", t);
    lab_on_click(h->switch_profile, on_switch_profile, app);
    h->retry = lab_quiet_button(h->buttons, "Retry now", t);
    lab_on_click(h->retry, on_refresh, app);
    lab_check(nodis_node_create(&h->correct, "button"));
    lab_str(h->correct, "text", "Open Settings");
    lab_on_click(h->correct, on_correct, app);
    lab_spacer(view);
    return view;
}

static void show_not_connected(lab_home *h, const lab_status *s) {
    unsigned long long seconds = (s->retry_ms + 999) / 1000;
    const nodis_theme *t = h->theme;
    int in_settings = is_in_settings(s->failure);
    char text[400];
    lab_clear(h->problem);
    lab_connection_problem(s, text, sizeof text);
    lab_wrap(lab_heading(h->problem, text, h->theme->font_large));
    lab_paragraph(h->problem, s->error, h->theme->text);
    if (!seconds) text[0] = '\0'; /* only when asked */
    else if (seconds < 120) snprintf(text, sizeof text, "Trying again every %llu s", seconds);
    else snprintf(text, sizeof text, "Trying again every %llu min", (seconds + 59) / 60);
    lab_str(h->again, "text", text);
    /* the main thing to do is one of the two */
    lab_color(h->retry, "background", in_settings ? t->surface_alt : t->accent);
    lab_color(h->retry, "color", in_settings ? t->text : t->accent_text);
    if (!in_settings) lab_detach(h->correct);
    else if (!nodis_node_parent(h->correct)) lab_attach(h->buttons, h->correct);
}

/* -------------------------------------------------------------- the page */

void lab_home_build(lab_home *h, struct lab_app *app, nodis_node *page, const nodis_theme *t) {
    h->page = page;
    h->theme = t;
    h->views[LAB_CONNECTION_NONE] = build_not_connected(h, app);
    h->views[LAB_CONNECTION_CONNECTING] = build_connecting(h);
    h->views[LAB_CONNECTION_CONNECTED] = build_connected(h, app);
}

double lab_home_min_width(const nodis_theme *t) { return ALERT_MIN_WIDTH + 2 * (double)t->spacing[5]; }

void lab_home_free(lab_home *h) {
    int i;
    nodis_node_free(h->running.panel);
    nodis_node_free(h->refresh);
    nodis_node_free(h->correct);
    nodis_node_free(h->new_project);
    for (i = 0; i < LAB_CARD_COUNT; i++) nodis_node_free(h->cards[i].panel);
    for (i = 0; i < LAB_CONNECTION_COUNT; i++) nodis_node_free(h->views[i]);
}

void lab_home_show(lab_home *h, const lab_status *s) {
    static void (*const show[LAB_CONNECTION_COUNT])(lab_home *h, const lab_status *s) = {
        [LAB_CONNECTION_NONE] = show_not_connected,
        [LAB_CONNECTION_CONNECTING] = show_connecting,
        [LAB_CONNECTION_CONNECTED] = show_connected,
    };
    nodis_node *view = h->views[s->connection];
    int i;
    lab_rows_hold(&h->projects.rows);
    show[s->connection](h, s);
    if (nodis_node_parent(view)) return;
    for (i = 0; i < LAB_CONNECTION_COUNT; i++) lab_detach(h->views[i]);
    lab_clear(h->page); /* the title it had before */
    lab_num(h->page, "padding", 0); /* (the views have their own) */
    lab_attach(h->page, view);
}
