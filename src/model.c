/* model.c — all about one model, or one saved version of it: what the server tells, in cards, as `show`, `models list`
 * and `status` of the neuromz program print it, and what that program can do with a model on a server. What the user
 * may not do is not offered; what the server refuses is said. */
#include "model.h"

#include "app.h"
#include "backend/rights.h"
#include "format.h"
#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define OUTCOME_HEIGHT 20 /* a line: the cards under it stay where they are when it comes and goes */
#define NAMED_VERSIONS 10 /* that the question before a deletion names */

static const nodis_theme *theme_of(const lab_model_view *v) { return nodis_window_theme(v->app->win); }

static void say(lab_model_view *v, const char *text, nodis_color color) {
    v->is_asking = 0;
    lab_str(v->outcome, "text", text);
    lab_color(v->outcome, "color", color);
}

static void say_done(lab_model_view *v, const char *text) { say(v, text, theme_of(v)->success); }

static int is_version(const lab_model_view *v) { return strchr(v->name, '@') != NULL; }

static const lab_model *known(const lab_model_view *v) {
    const lab_model *m = v->app->status ? v->app->status->model : NULL;
    return m && v->name[0] && !strcmp(m->name, v->name) && !m->error[0] ? m : NULL;
}

/* ----------------------------------------------------- what the user may do */

/* the model and all its versions, which some changes are about */
static int may_change_all(const lab_model_view *v, const lab_model *m) {
    const lab_status *s = v->app->status;
    size_t i;
    if (!lab_may_change(s, s->role, m->about.owner)) return 0;
    for (i = 0; i < m->version_count; i++)
        if (!lab_may_change(s, s->role, m->versions[i].owner)) return 0;
    return 1;
}

static int may_change(const lab_model_view *v) {
    const lab_model *m = known(v);
    const lab_status *s = v->app->status;
    return m && !is_version(v) && lab_may_change(s, s->role, m->about.owner); /* (a version stays as it is) */
}

static int may(const lab_model_view *v, lab_model_action a) {
    const lab_model *m = known(v);
    const lab_status *s = v->app->status;
    int is_loaded = m && !strcmp(s->loaded, v->name);
    if (!m) return 0;
    switch (a) {
    case LAB_MODEL_LOAD: return !is_loaded;
    case LAB_MODEL_UNLOAD: return is_loaded;
    case LAB_MODEL_COPY:
    case LAB_MODEL_GROW: return lab_may_add(s->role); /* (it may become a new model) */
    case LAB_MODEL_RENAME: return !is_version(v) && may_change_all(v, m);
    case LAB_MODEL_REINIT: return may_change(v);
    case LAB_MODEL_DELETE_LATEST: return m->version_count && may_change(v);
    case LAB_MODEL_DELETE: return may_change_all(v, m);
    default: return 1; /* (who sees a model may download it) */
    }
}

/* One change at a time, and none before the model is known. */
static void allow_changes(lab_model_view *v) {
    int allowed = !v->waiting && known(v), i;
    for (i = 0; i < LAB_MODEL_ACTION_COUNT; i++) lab_enable(v->actions[i], allowed);
    lab_setform_enable(&v->settings, allowed);
}

/* ------------------------------------------------------------ the changes */

static void on_changed(const char *error, void *user) {
    lab_model_view *v = user;
    char text[300];
    v->waiting = 0;
    allow_changes(v);
    if (error) {
        say(v, error, theme_of(v)->danger);
        return;
    }
    switch (v->doing) {
    case LAB_CHANGE_LOAD: snprintf(text, sizeof text, "%s is the loaded model now", v->name); break;
    case LAB_CHANGE_UNLOAD: snprintf(text, sizeof text, "No model is loaded now"); break;
    case LAB_CHANGE_SET: snprintf(text, sizeof text, "%s is changed", v->other); break;
    case LAB_CHANGE_DELETE_LATEST:
        snprintf(text, sizeof text, "The latest state of %s is deleted: it is what its newest version was", v->name);
        break;
    default: snprintf(text, sizeof text, "%s is deleted", v->name); break;
    }
    if (v->doing == LAB_CHANGE_DELETE_MODEL) lab_models_page_close(&v->app->models, text);
    else say_done(v, text);
    if (v->doing == LAB_CHANGE_SET) lab_setform_reset(&v->settings);
}

static void change(lab_model_view *v, lab_change_kind kind, const char *other, const char *value) {
    lab_change c = {LAB_CHANGE_LOAD, NULL, NULL, NULL, 0, 0, NULL};
    c.kind = v->doing = kind;
    c.name = v->name;
    c.other = other;
    c.value = value;
    c.flag = kind == LAB_CHANGE_DELETE_LATEST;
    snprintf(v->other, sizeof v->other, "%s", other);
    v->waiting = 1;
    allow_changes(v);
    say(v, "Asking the server…", theme_of(v)->text_muted);
    lab_backend_change(v->app->backend, &c, on_changed, v);
}

static void on_answer(nodis_window *win, nodis_dialog_result result, void *user) {
    lab_model_view *v = user;
    int latest = v->asked == LAB_MODEL_DELETE_LATEST;
    (void)win;
    v->asked = LAB_MODEL_ACTION_COUNT;
    if (result == NODIS_DIALOG_RESULT_OK && !v->waiting && known(v))
        change(v, latest ? LAB_CHANGE_DELETE_LATEST : LAB_CHANGE_DELETE_MODEL, "", "");
}

/* "its 12 saved versions are deleted too: @stage101, @stage102, ... and 2 more" */
static void list_versions(const lab_model *m, char *out, size_t n) {
    size_t i, used;
    if (!m->version_count) {
        snprintf(out, n, "It has no saved versions.");
        return;
    }
    if (m->version_count == 1) used = (size_t)snprintf(out, n, "Its saved version is deleted too: ");
    else used = (size_t)snprintf(out, n, "Its %d saved versions are deleted too: ", (int)m->version_count);
    for (i = 0; i < m->version_count && i < NAMED_VERSIONS; i++)
        used += (size_t)snprintf(out + used, n - used, "%s%s", i ? ", " : "",
                                 m->versions[i].name + strcspn(m->versions[i].name, "@"));
    if (i < m->version_count) snprintf(out + used, n - used, " and %d more.", (int)(m->version_count - i));
    else snprintf(out + used, n - used, ".");
}

static void ask_to_delete(lab_model_view *v, lab_model_action a) {
    const lab_model *m = known(v);
    char title[200], text[1400], versions[1000];
    if (a == LAB_MODEL_DELETE_LATEST) {
        snprintf(title, sizeof title, "Delete the latest state of %s?", v->name);
        snprintf(text, sizeof text, "%s as it is now is deleted. It goes on from its newest saved version, which "
                                    "stays, as all the others. This cannot be undone.", v->name);
    } else if (is_version(v)) {
        snprintf(title, sizeof title, "Delete the version %s?", v->name);
        snprintf(text, sizeof text, "This saved version is deleted. The model and its other versions stay. This cannot "
                                    "be undone.");
    } else {
        list_versions(m, versions, sizeof versions);
        snprintf(title, sizeof title, "Delete the model %s?", v->name);
        snprintf(text, sizeof text, "%s This cannot be undone.", versions);
    }
    v->asked = a;
    lab_check(nodis_window_confirm(v->app->win, title, text, "Delete", NULL, on_answer, v));
}

/* A dialog has done what it is for. */
static void on_form_done(void *user, const char *text) {
    lab_model_view *v = user;
    if (v->target.action == LAB_MODEL_RENAME) lab_models_page_open(&v->app->models, v->target.other);
    say_done(v, text);
}

static void open_form(lab_model_view *v, lab_model_action a) {
    lab_model_target *x = &v->target;
    x->app = v->app;
    snprintf(x->name, sizeof x->name, "%s", v->name);
    x->may_change = may_change(v);
    x->goes_when_loaded = known(v)->about.goes_when_loaded;
    x->done = on_form_done;
    x->user = v;
    lab_model_form_open(x, a);
}

static void on_action(nodis_event *ev, void *user) {
    lab_model_view *v = user;
    lab_model_action a = 0;
    while (a < LAB_MODEL_ACTION_COUNT && v->actions[a] != ev->current) a++;
    if (v->waiting || a == LAB_MODEL_ACTION_COUNT || !known(v)) return;
    if (a == LAB_MODEL_LOAD) change(v, LAB_CHANGE_LOAD, "", "");
    else if (a == LAB_MODEL_UNLOAD) change(v, LAB_CHANGE_UNLOAD, "", "");
    else if (a == LAB_MODEL_DELETE || a == LAB_MODEL_DELETE_LATEST) ask_to_delete(v, a);
    else open_form(v, a);
}

static void on_back(nodis_event *ev, void *user) {
    lab_model_view *v = user;
    char name[sizeof v->name];
    (void)ev;
    snprintf(name, sizeof name, "%.*s", (int)strcspn(v->name, "@"), v->name);
    if (is_version(v)) lab_models_page_open(&v->app->models, name);
    else lab_models_page_close(&v->app->models, "");
}

static void on_version(nodis_event *ev, void *user) {
    lab_model_view *v = user;
    char name[sizeof v->name];
    snprintf(name, sizeof name, "%s", lab_row_name(ev->current)); /* (the row goes) */
    lab_models_page_open(&v->app->models, name);
}

/* ----------------------------------------------------------- the settings */

/* what may be typed; the others are numbers */
static const char *hint_of(const char *name) {
    static const struct {
        const char *name, *hint;
    } hints[] = {
        {"optimizer", "sgd, adam or adamw"},
        {"schedule", "constant, step, cosine, warmup-cosine or steps"},
        {"loss", "mse, ce, huber, gauss, bce, l1 or heads, as in the neuromz program"},
        {"decay-all", "on or off"},
        {"shuffle", "on or off"},
        {"carry", "on or off"},
        {"val", "The part of the rows to validate on, 0 to 1"},
        {"warmup", "A number of updates, or a percentage: 5%"},
        {"min-lr", "A number, or a percentage of the learning rate: 10%"},
        {"lr-steps", "EPOCH:RATE pairs with commas between them, or none"},
        {"normalize", "none, minmax or zscore: fitted again at the next training"},
        {"length", "How many characters or tokens it writes at most, or none"},
        {"temperature", "A number above 0, or none"},
        {"end", "The text that it stops at; \\n is a new line; none when it is empty"},
        {"chat-user", "The text before a user's message; \\n is a new line"},
        {"chat-agent", "The text before the model's answer; \\n is a new line"},
    };
    size_t i;
    for (i = 0; i < sizeof hints / sizeof hints[0]; i++)
        if (!strcmp(hints[i].name, name)) return hints[i].hint;
    return "A number";
}

static int setting_at(void *user, size_t i, lab_set_choice *out) {
    const lab_model *m = known(user);
    if (!m || i >= m->setting_count) return 0;
    snprintf(out->key, sizeof out->key, "%s", m->settings[i].name);
    snprintf(out->label, sizeof out->label, "%s", m->settings[i].name);
    snprintf(out->hint, sizeof out->hint, "%s", hint_of(out->key));
    snprintf(out->value, sizeof out->value, "%s", m->settings[i].value);
    return 1;
}

static void set(void *user, const char *key, const char *value) { change(user, LAB_CHANGE_SET, key, value); }

/* -------------------------------------------------------------- the cards */

/* "loss 0.1234 · val loss 0.2345"; "": not known */
static void format_losses(const lab_stored *x, char *out, size_t n) {
    size_t used = 0;
    *out = '\0';
    if (!isnan(x->loss)) used = (size_t)snprintf(out, n, "loss %.6g", x->loss);
    if (!isnan(x->val)) snprintf(out + used, n - used, "%sval loss %.6g", used ? " · " : "", x->val);
}

static void fill_about(lab_model_view *v, nodis_node *body, const lab_model *m) {
    const nodis_theme *t = theme_of(v);
    const lab_stored *x = &m->about;
    char text[120];
    size_t i;
    lab_format_count(x->params, text, sizeof text);
    lab_line(body, "Parameters", text, t);
    lab_format_bytes(x->size, text, sizeof text);
    lab_line(body, "Size", text, t);
    for (i = 0; i < m->fact_count; i++) lab_line(body, m->facts[i].name, m->facts[i].value, t);
    format_losses(x, text, sizeof text);
    if (text[0]) lab_line(body, "Its last training", text, t);
    lab_line(body, "Made by", x->made_by[0] ? x->made_by : "no job", t);
    lab_line(body, "Owner", x->owner, t);
    lab_line(body, "Kept", !strcmp(x->kind, "client") ? "until it is downloaded" : "on the server", t);
    snprintf(text, sizeof text, "%lld", x->version);
    lab_line(body, "Changes", text, t);
    lab_format_time(x->created, text, sizeof text);
    lab_line(body, "Created", text, t);
    lab_format_time(x->changed, text, sizeof text);
    lab_line(body, "Changed", text, t);
    lab_format_time(x->expires, text, sizeof text);
    if (x->expires) lab_line(body, "Deleted", text, t);
}

static int describe_layer(void *user, size_t i, lab_row_text *out) {
    const lab_layer *l = &known(user)->layers[i];
    snprintf(out->name, sizeof out->name, "%d  %s", (int)i, l->description);
    lab_format_count(l->params, out->value, sizeof out->value);
    return 1;
}

static void fill_layers(lab_model_view *v, nodis_node *body, const lab_model *m) {
    (void)body;
    lab_rows_show(&v->layers, m->layer_count);
}

static int describe_version(void *user, size_t i, lab_row_text *out) {
    const lab_model_view *v = user;
    const lab_stored *x = &known(v)->versions[i];
    char when[32], losses[80];
    lab_format_time(x->changed, when, sizeof when);
    format_losses(x, losses, sizeof losses);
    snprintf(out->name, sizeof out->name, "%s", x->name);
    if (!strcmp(v->app->status->loaded, x->name)) snprintf(out->mark, sizeof out->mark, "loaded");
    lab_format_bytes(x->size, out->value, sizeof out->value);
    snprintf(out->more, sizeof out->more, "%s%s%s%s%s", losses[0] ? losses : "loss not known", " · ", when,
             x->made_by[0] ? " · made by " : "", x->made_by);
    return 1;
}

static void fill_versions(lab_model_view *v, nodis_node *body, const lab_model *m) {
    lab_rows_show(&v->versions, m->version_count);
    lab_place(body, v->no_versions, NULL, !m->version_count);
}

/* how far a job is, in a few words, as `status` */
static void format_progress(const lab_model_job *j, char *out, size_t n) {
    char time[48];
    int percent = (int)(100 * j->done);
    if (!strcmp(j->state, "running") || !strcmp(j->state, "cancelling")) {
        lab_format_duration(j->done > 0 ? j->elapsed_s * (1 - j->done) / j->done : 0, time, sizeof time);
        if (j->done > 0) snprintf(out, n, "%d%%, %s left", percent, time);
        else snprintf(out, n, "starting");
    } else if (!strcmp(j->state, "queued") || !strcmp(j->state, "held")) {
        if (j->is_paused || !j->after[0]) snprintf(out, n, "%s", j->is_paused ? "paused" : "waiting");
        else snprintf(out, n, "after %s", j->after);
    } else if (!strcmp(j->state, "succeeded")) {
        lab_format_duration(j->elapsed_s, time, sizeof time);
        snprintf(out, n, "done in %s", time);
    } else if (j->done > 0) {
        snprintf(out, n, "stopped at %d%%", percent);
    } else {
        *out = '\0';
    }
}

static int describe_job(void *user, size_t i, lab_row_text *out) {
    const lab_model_job *j = &known(user)->jobs[i];
    char progress[80];
    format_progress(j, progress, sizeof progress);
    snprintf(out->name, sizeof out->name, "%s", j->id);
    snprintf(out->value, sizeof out->value, "%s", j->state);
    snprintf(out->more, sizeof out->more, "%s%s%s%s%s%s%s%s%s", j->type, j->stage[0] ? " · stage " : "", j->stage,
             j->dataset[0] ? " · " : "", j->dataset, j->version[0] ? " · saved " : "", j->version,
             progress[0] ? " · " : "", progress);
    return 1;
}

static void fill_jobs(lab_model_view *v, nodis_node *body, const lab_model *m) {
    lab_rows_show(&v->jobs, m->job_count);
    lab_place(body, v->no_jobs, NULL, !m->job_count);
}

static void fill_settings(lab_model_view *v, nodis_node *body, const lab_model *m) {
    size_t i;
    for (i = 0; i < m->setting_count; i++)
        lab_line(body, m->settings[i].name, m->settings[i].value[0] ? m->settings[i].value : "-", theme_of(v));
}

static const struct {
    const char *title;
    void (*fill)(lab_model_view *v, nodis_node *body, const lab_model *m);
    int stays; /* what is in it is not made anew each time */
} cards[LAB_MODEL_CARD_COUNT] = {
    [LAB_MODEL_ABOUT] = {"Model", fill_about, 0},
    [LAB_MODEL_VERSIONS] = {"Saved versions", fill_versions, 1},
    [LAB_MODEL_LAYERS] = {"Layers", fill_layers, 1},
    [LAB_MODEL_SETTINGS] = {"Settings", fill_settings, 0},
    [LAB_MODEL_JOBS] = {"Jobs", fill_jobs, 1},
};

/* --------------------------------------------------------------- building */

static void build_actions(lab_model_view *v, nodis_node *parent, const nodis_theme *t) {
    static const char *const names[LAB_MODEL_ACTION_COUNT] = {
        [LAB_MODEL_LOAD] = "Load",           [LAB_MODEL_UNLOAD] = "Unload",
        [LAB_MODEL_COPY] = "Copy…",          [LAB_MODEL_GROW] = "Grow…",
        [LAB_MODEL_RENAME] = "Rename…",      [LAB_MODEL_REINIT] = "Reinitialize…",
        [LAB_MODEL_DOWNLOAD] = "Download…",  [LAB_MODEL_DELETE_LATEST] = "Delete latest…",
        [LAB_MODEL_DELETE] = "Delete…",
    };
    int i;
    v->buttons = lab_row(parent, "buttons");
    lab_check(nodis_node_set_bool(v->buttons, "flex_wrap", 1));
    lab_num(v->buttons, "gap", t->spacing[2]);
    for (i = 0; i < LAB_MODEL_ACTION_COUNT; i++) {
        nodis_node *n = v->actions[i] = lab_node(v->buttons, "button");
        lab_str(n, "text", names[i]);
        if (i != LAB_MODEL_LOAD) {
            int deletes = i == LAB_MODEL_DELETE || i == LAB_MODEL_DELETE_LATEST;
            lab_color(n, "background", t->surface_alt);
            lab_color(n, "color", deletes ? t->danger : t->text);
        }
        lab_on_click(n, on_action, v);
        lab_detach(n);
    }
    lab_str(v->actions[LAB_MODEL_DOWNLOAD], "tooltip", "To send the model elsewhere");
}

void lab_model_view_build(lab_model_view *v, struct lab_app *app, const nodis_theme *t) {
    nodis_node *content, *line;
    int i;
    v->app = app;
    v->asked = LAB_MODEL_ACTION_COUNT;
    lab_check(nodis_node_create(&v->view, "scroll"));
    lab_num(v->view, "grow", 1);
    content = lab_node(v->view, "content");
    lab_num(content, "gap", t->spacing[4]);
    lab_pad_view(content, t);

    line = lab_row(content, "line");
    v->back = lab_quiet_button(line, "All models", t);
    lab_on_click(v->back, on_back, v);
    line = lab_row(content, "line"); /* the marks go under a long name */
    lab_check(nodis_node_set_bool(line, "flex_wrap", 1));
    lab_num(line, "gap", t->spacing[2]);
    v->title = lab_wrap(lab_heading(line, "", t->font_large));
    v->marks = lab_row(line, "marks");
    lab_num(v->marks, "gap", t->spacing[2]);
    build_actions(v, content, t);
    v->outcome = lab_paragraph(content, "", t->text_muted);
    lab_num(v->outcome, "min_height", OUTCOME_HEIGHT);

    v->rows = lab_cards(content, t);
    for (i = 0; i < LAB_MODEL_CARD_COUNT; i++) lab_card_build(&v->cards[i], cards[i].title, t);
    lab_rows_build(&v->layers, app->win, v->cards[LAB_MODEL_LAYERS].body, describe_layer, NULL, v);
    lab_rows_build(&v->versions, app->win, v->cards[LAB_MODEL_VERSIONS].body, describe_version, on_version, v);
    lab_rows_build(&v->jobs, app->win, v->cards[LAB_MODEL_JOBS].body, describe_job, NULL, v);
    v->no_versions = lab_muted(v->cards[LAB_MODEL_VERSIONS].body, "No saved versions", t);
    v->no_jobs = lab_muted(v->cards[LAB_MODEL_JOBS].body, "No jobs", t);
    lab_setform_build(&v->settings, v->cards[LAB_MODEL_SETTINGS].panel, 0, setting_at, set, v, t);
}

void lab_model_view_free(lab_model_view *v) {
    int i;
    for (i = 0; i < LAB_MODEL_ACTION_COUNT; i++) nodis_node_free(v->actions[i]);
    nodis_node_free(v->no_versions);
    nodis_node_free(v->no_jobs);
    lab_setform_free(&v->settings);
    for (i = 0; i < LAB_MODEL_CARD_COUNT; i++) nodis_node_free(v->cards[i].panel);
    nodis_node_free(v->view);
}

/* ---------------------------------------------------------------- showing */

/* the cards, or none of them; a version has no versions */
static void place_cards(lab_model_view *v, int shown) {
    nodis_node *next = NULL;
    int i;
    for (i = LAB_MODEL_CARD_COUNT - 1; i >= 0; i--) {
        lab_place(v->rows, v->cards[i].panel, next, shown && (i != LAB_MODEL_VERSIONS || !is_version(v)));
        if (nodis_node_parent(v->cards[i].panel)) next = v->cards[i].panel;
    }
}

static void place_actions(lab_model_view *v) {
    nodis_node *next = NULL;
    int i;
    for (i = LAB_MODEL_ACTION_COUNT - 1; i >= 0; i--) {
        lab_place(v->buttons, v->actions[i], next, may(v, (lab_model_action)i));
        if (nodis_node_parent(v->actions[i])) next = v->actions[i];
    }
}

static void show_count(lab_model_view *v, lab_model_card c, size_t count) {
    char text[64];
    snprintf(text, sizeof text, count ? "%s (%d)" : "%s", cards[c].title, (int)count);
    lab_str(v->cards[c].title, "text", text);
}

static void show_model(lab_model_view *v, const lab_model *m) {
    int i;
    lab_clear(v->marks);
    if (!strcmp(v->app->status->loaded, v->name)) lab_mark(v->marks, "loaded", theme_of(v));
    for (i = 0; i < LAB_MODEL_CARD_COUNT; i++) {
        if (!cards[i].stays) lab_clear(v->cards[i].body);
        cards[i].fill(v, v->cards[i].body, m);
    }
    lab_setform_show(&v->settings, may_change(v));
    show_count(v, LAB_MODEL_VERSIONS, m->version_count);
    show_count(v, LAB_MODEL_LAYERS, m->layer_count);
    show_count(v, LAB_MODEL_JOBS, m->job_count);
}

static void hold_rows(lab_model_view *v) {
    lab_rows_hold(&v->layers);
    lab_rows_hold(&v->versions);
    lab_rows_hold(&v->jobs);
}

void lab_model_view_show(lab_model_view *v, const lab_status *s) {
    const lab_model *m = known(v);
    int was_known = nodis_node_first_child(v->rows) != NULL;
    int is_told = s->model && !strcmp(s->model->name, v->name); /* (not while the page is not in front) */
    hold_rows(v);
    if (s->connection == LAB_CONNECTION_CONNECTING) v->waiting = 0; /* (what was asked before has no answer) */
    if (s->connection != LAB_CONNECTION_CONNECTED || !v->name[0] || !is_told) return;
    place_cards(v, m != NULL);
    place_actions(v);
    if (m) show_model(v, m);
    if (m && !was_known) lab_setform_reset(&v->settings); /* (it had another model's) */
    if (m && v->is_asking) say(v, "", theme_of(v)->text_muted);
    if (!m) say(v, s->model->error, theme_of(v)->danger);
    allow_changes(v);
}

void lab_model_view_open(lab_model_view *v, const char *name) {
    int i;
    if (!strcmp(name, v->name)) return;
    snprintf(v->name, sizeof v->name, "%s", name);
    v->waiting = 0;
    lab_str(v->title, "text", name);
    lab_str(v->back, "text", is_version(v) ? "Back to the model" : "All models");
    lab_clear(v->marks);
    hold_rows(v);
    lab_rows_clear(&v->layers);
    lab_rows_clear(&v->versions);
    lab_rows_clear(&v->jobs);
    place_cards(v, 0);
    for (i = 0; i < LAB_MODEL_ACTION_COUNT; i++) lab_place(v->buttons, v->actions[i], NULL, 0);
    say(v, name[0] ? "Asking the server…" : "", theme_of(v)->text_muted);
    v->is_asking = 1;
    allow_changes(v);
    lab_num(v->view, "offset_y", 0);
}
