/* home.c — the Home page. It has a view for each state of the connection:
 *
 *   connected       the server's name at the top, which stays; under it the job that runs, if any, and the cards, as
 *                   many beside each other as fit
 *   connecting      a bar that moves, and what is being done
 *   not connected   an alert box: why, when it is tried again, and what the user can do
 *
 * The views and the cards stay; the lines in them are made anew from each status, but for the projects. */
#include "home.h"

#include "app.h"
#include "backend/rights.h"
#include "backend/text.h"
#include "format.h"
#include "jobcells.h"
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ALERT_WIDTH 640     /* at most; the page may have less */
#define ALERT_MIN_WIDTH 400 /* its three buttons beside each other */
#define MOVING_BAR_HEIGHT 3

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
        lab_color(state, "color", d->ready ? t->success_text : t->text_muted);
        lab_paragraph(device, d->ready ? d->description : d->reason, t->text_muted); /* (never NULL) */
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
    lab_bar(body, (double)s->storage_used / (double)quota);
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

static void fill_running(lab_home *h, const lab_status *s) {
    nodis_node *body = h->running.body;
    char text[64];
    lab_wrap(lab_heading(body, s->live.model, h->theme->font_large));
    lab_live_show(body, &s->live, h->theme);
    if (s->running > 1) {
        snprintf(text, sizeof text, "and %d more running", (int)s->running - 1);
        lab_muted(body, text, h->theme);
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

static void on_monitor(nodis_event *ev, void *user) {
    lab_app *app = user;
    lab_jobs_wanted w = {0};
    (void)ev;
    snprintf(w.model, sizeof w.model, "%s", app->status->live.model);
    lab_app_open_plan(app, &w);
}

static nodis_node *build_connected(lab_home *h, struct lab_app *app) {
    const nodis_theme *t = h->theme;
    nodis_node *view = NULL, *scroll, *names, *projects;
    int i;
    lab_check(nodis_node_create(&view, "connected"));
    lab_num(view, "grow", 1);
    h->header = lab_page_head(view, t);
    lab_check(nodis_node_set_bool(h->header, "flex_wrap", 0)); /* (a long name goes on in rows of its own) */
    scroll = lab_node(view, "scroll");
    lab_num(scroll, "grow", 1);
    h->content = lab_page_content(scroll, t);
    names = lab_node(h->header, "names");
    lab_num(names, "grow", 1);
    lab_num(names, "gap", t->spacing[1]);
    h->title = lab_wrap(lab_label(names, ""));
    lab_num(h->title, "font_size", t->font_title);
    lab_str(h->title, "font_family", "mono");
    h->subtitle = lab_paragraph(names, "", t->text_muted);
    h->refresh = lab_quiet_button(h->header, "Refresh");
    lab_on_click(h->refresh, on_refresh, app);

    lab_live_build(&h->running, t);
    lab_spacer(h->running.head);
    h->monitor = lab_quiet_button(h->running.head, "Open monitor");
    lab_on_click(h->monitor, on_monitor, app);

    h->rows = lab_cards(h->content, t);
    for (i = 0; i < LAB_CARD_COUNT; i++) lab_card_build(&h->cards[i], cards[i].title, t);
    projects = h->cards[LAB_CARD_PROJECTS].panel;
    lab_project_list_build(&h->projects, app, projects);
    lab_num(h->projects.rows.box, "padding_top", t->spacing[2] + LAB_LINE);
    lab_border(h->projects.rows.box, "border_top", t);
    h->new_project = lab_quiet_button(projects, "+ New project"); /* (while the user may create one) */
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
    char *text = NULL, up[48]; /* (whole: a profile's name has any length) */
    int i;
    if (s->local) {
        lab_say(&text, "Profile %s · local", lab_or_none(s->profile));
        lab_str(h->title, "text", s->host);
    } else {
        lab_say(&text, "%s@%s", s->user, s->host);
        lab_str(h->title, "text", lab_or_none(text));
        lab_format_duration((double)s->uptime_s, up, sizeof up);
        lab_say(&text, "Profile %s · %s %s · up %s", lab_or_none(s->profile), s->server, s->version, up);
    }
    lab_str(h->subtitle, "text", lab_or_none(text));
    free(text);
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
    {
        char *whole = NULL; /* (a profile's name has any length) */
        lab_say(&whole, "Profile %s · asking the server for its status, your projects and storage", lab_or_none(s->profile));
        lab_paragraph(h->connecting, lab_or_none(whole), t->text_muted);
        free(whole);
    }
    if (s->timeout_ms % 1000) snprintf(text, sizeof text, "Times out after %lld ms", s->timeout_ms);
    else snprintf(text, sizeof text, "Times out after %lld s", s->timeout_ms / 1000);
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
    h->switch_profile = lab_quiet_button(h->buttons, "Switch profile");
    lab_on_click(h->switch_profile, on_switch_profile, app);
    h->retry = lab_quiet_button(h->buttons, "Retry now");
    lab_on_click(h->retry, on_refresh, app);
    lab_check(nodis_node_create(&h->correct, "button"));
    lab_str(h->correct, "text", "Open Settings");
    lab_on_click(h->correct, on_correct, app);
    lab_spacer(view);
    return view;
}

static void show_not_connected(lab_home *h, const lab_status *s) {
    unsigned long long seconds = (s->retry_ms + 999) / 1000;
    int in_settings = is_in_settings(s->failure);
    char text[400];
    lab_clear(h->problem);
    lab_connection_problem(s, text, sizeof text);
    lab_wrap(lab_heading(h->problem, text, h->theme->font_large));
    lab_paragraph(h->problem, lab_or_none(s->error), h->theme->text);
    if (!seconds) text[0] = '\0'; /* only when asked */
    else if (seconds < 120) snprintf(text, sizeof text, "Trying again every %llu s", seconds);
    else snprintf(text, sizeof text, "Trying again every %llu min", (seconds + 59) / 60);
    lab_str(h->again, "text", text);
    /* the main thing to do is one of the two */
    lab_str(h->retry, "variant", in_settings ? "secondary" : "primary");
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
    lab_attach(h->page, view);
}
