/* train.c — the Train page. What is typed goes into a lab_trainform (trainform.c), which writes the command; the
 * backend checks that by the rules of the neuromz program, a moment after the last change. The command, what the check
 * says and the button that starts it stay in view under the form, and there it shows how far the files are on their
 * way. */
#include "train.h"

#include "app.h"
#include "backend/platform.h"
#include "backend/rights.h"
#include "format.h"
#include "jobcells.h"
#include "ui.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK_MS 250      /* after the last change */
#define LOG_HEIGHT 130
#define SPINNER_SIZE 16

static const nodis_theme *theme_of(const lab_train *p) { return nodis_window_theme(p->app->win); }

static int may_train(const lab_train *p) {
    const lab_status *s = p->app->status;
    return s && (s->local || lab_may_add(s->role));
}

static lab_entry *entry_of(lab_train *p, const char *key) { return &p->options[lab_train_find(key)]; }
static const char *text_of(const lab_train *p, const char *key) {
    return lab_entry_text(&p->options[lab_train_find(key)]);
}

/* -------------------------------------------------------------- the model */

/* ------------------------------------------------------------ the command */

/* Read the form: what it has, and the command that this is. */
static void read_form(lab_train *p) {
    char *path; /* (the path of a file of this computer, whole) */
    size_t i;
    lab_command_free(&p->form.data);
    lab_command_free(&p->form.validation);
    lab_sourcelist_read(&p->data, &p->form.data);
    lab_sourcelist_read(&p->validation, &p->form.validation);
    for (i = 0; i < LAB_TRAIN_COUNT; i++) {
        lab_option_value *v = &p->form.options[i];
        if (lab_option_value_set(v, lab_entry_text(&p->options[i]), lab_entry_more(&p->options[i])))
            p->form.data.is_broken = 1; /* (no memory: it is said) */
    }
    if (!p->subject.is_local) return;
    /* (the program saves the model only when it is told where) */
    i = lab_train_find("-o");
    path = lab_or_none(p->form.options[i].text)[0] ? lab_platform_resolve(lab_entry_text(&p->options[i]), "")
                                                    : lab_subject_name(&p->subject);
    if (!path || lab_option_value_set(&p->form.options[i], path, lab_or_none(p->form.options[i].more)))
        p->form.data.is_broken = 1;
    free(path);
}

/* the training as the form has it now, to free */
static void read_training(const lab_train *p, lab_training *t) {
    memset(t, 0, sizeof *t);
    lab_trainform_command(&p->form, p->subject.is_local, &t->command);
    lab_subject_read(&p->subject, t);
}

static int has_relative(const lab_train *p) {
    size_t i;
    for (i = 0; i < p->form.data.count; i++)
        if (lab_subject_is_relative(&p->subject, p->form.data.args[i])) return 1;
    for (i = 0; i < p->form.validation.count; i++)
        if (lab_subject_is_relative(&p->subject, p->form.validation.args[i])) return 1;
    return lab_subject_is_relative(&p->subject, lab_or_none(p->form.options[lab_train_find("--normalize-from")].text));
}

static void show_command(lab_train *p) {
    char *title = NULL, *line; /* (whole: round 5c had 1200 bytes, with a folder in it) */
    lab_command c = {0};
    lab_trainform_command(&p->form, p->subject.is_local, &c);
    line = lab_subject_command(&p->subject, "train", &c, has_relative(p), &title);
    lab_command_box_show(&p->command, line);
    lab_str(p->command.title, "text", lab_or_none(title));
    free(title);
    free(line);
    lab_command_free(&c);
}

/* ------------------------------------------------------------- the checks */

static void say(lab_train *p, const char *text, nodis_color color) {
    lab_str(p->outcome, "text", text);
    lab_color(p->outcome, "color", color);
}

static const struct {
    const char *title, *groups[4];
} sections[LAB_TRAIN_SECTIONS] = {
    {"How it is trained: an empty field is as the model keeps it",
     {"Batches and epochs", "Learning rate", "Training", NULL}},
    {"Columns and windows of a table", {LAB_TRAIN_COLUMNS, LAB_TRAIN_WINDOWS, NULL}},
    {"Images", {LAB_TRAIN_IMAGES, NULL}},
    {"While it trains: samples and checkpoints", {LAB_TRAIN_WHILE, NULL}},
    {"How it runs: device, queue and upload", {LAB_TRAIN_PROGRAM, NULL}},
};

/* Open the section that has this option. */
static void open_section(lab_train *p, size_t option) {
    const char *group = lab_train_field(option)->group;
    size_t i, k;
    for (i = 0; i < LAB_TRAIN_SECTIONS; i++)
        for (k = 0; sections[i].groups[k]; k++)
            if (!strcmp(sections[i].groups[k], group))
                lab_check(nodis_node_set_state(p->sections[i], NODIS_STATE_OPEN));
}

/* the option that a part of the form is; LAB_TRAIN_COUNT: it is none */
static size_t option_of(int part) {
    if (part == LAB_PART_NOISE) return lab_train_find("--noise");
    return part >= LAB_PART_OPTION ? (size_t)(part - LAB_PART_OPTION) : LAB_TRAIN_COUNT;
}

/* Put what is wrong beside what it is about. LAB_PART_NONE and "": nothing is wrong. */
static void show_problem(lab_train *p, int part, const char *why) {
    int is_validation = part >= LAB_PART_VALIDATION && part < LAB_PART_OPTION;
    int is_data = part == LAB_PART_DATA || (part >= 0 && part < LAB_PART_VALIDATION);
    size_t i, option = option_of(part);
    lab_entry_say(&p->subject.model, part == LAB_PART_MODEL ? why : "");
    lab_entry_say(&p->subject.file, part == LAB_PART_MODEL ? why : "");
    lab_sourcelist_say(&p->data, part == LAB_PART_DATA ? LAB_SOURCES_NONE : part, is_data ? why : "");
    lab_sourcelist_say(&p->validation, part - LAB_PART_VALIDATION, is_validation ? why : "");
    for (i = 0; i < LAB_TRAIN_COUNT; i++) lab_entry_say(&p->options[i], i == option ? why : "");
    if (option < LAB_TRAIN_COUNT) open_section(p, option);
}

/* what the part is called in the form */
static const char *part_name(const lab_train *p, int part) {
    size_t option = option_of(part);
    if (option < LAB_TRAIN_COUNT) return lab_train_field(option)->label;
    if (part == LAB_PART_MODEL) return p->subject.is_local ? "Model file" : "Model";
    return part >= LAB_PART_VALIDATION ? "Validation" : part >= 0 ? "Data" : "";
}

/* What the lists of the server say against it, which the rules of the command do not know. 0 = nothing. */
static int find_conflict(const lab_train *p, int *part, char **why) {
    const lab_status *s = p->app->status;
    const char *copy = text_of(p, "--as");
    char *name;
    const lab_stored *m;
    if (p->subject.is_local) return 0;
    name = lab_subject_name(&p->subject);
    m = name ? lab_subject_find(&p->subject, name) : NULL;
    free(name);
    if (*copy && lab_subject_find(&p->subject, copy)) {
        *part = LAB_PART_OPTION + (int)lab_train_find("--as");
        lab_say(why, "There is a model of that name: choose another");
        return 1;
    }
    if (*copy || !m || !may_train(p) || lab_may_change(s, s->role, m->owner)) return 0;
    *part = LAB_PART_MODEL;
    lab_say(why, "This model belongs to %s: train a copy of it, with a name of its own", m->owner);
    return 1;
}

/* Keep that this is wrong, and show it. */
static void refuse(lab_train *p, int part, const char *why) {
    p->checked.is_valid = 0;
    p->checked.part = part;
    if (why != p->checked.error) lab_say(&p->checked.error, "%s", why);
    show_problem(p, part, why);
}

static size_t add_count(char *out, size_t n, size_t used, int count, const char *one, const char *many) {
    if (!count || used >= n) return used;
    return used + (size_t)snprintf(out + used, n - used, "%s%d %s", used ? " · " : "", count, count == 1 ? one : many);
}

/* "2 files · 1 dataset of the server · 12.0 MiB · 1 validates · 3 epochs" */
static void describe(const lab_train *p, char *out, size_t n) {
    const lab_startable *c = &p->checked;
    const char *epochs = text_of(p, "--epochs");
    int count = *epochs ? atoi(epochs) : (int)p->epochs, is_cut;
    char size[32];
    size_t used = add_count(out, n, 0, c->files, "file of this computer", "files of this computer");
    lab_format_bytes(c->bytes, size, sizeof size);
    if (c->bytes) used += (size_t)snprintf(out + used, n - used, ", %s", size);
    used = add_count(out, n, used, c->datasets, "dataset of the server", "datasets of the server");
    used = add_count(out, n, used, c->validations, "of them validates", "of them validate");
    used = add_count(out, n, used, count, "epoch", "epochs");
    is_cut = !*text_of(p, "--no-split") && !*text_of(p, "--limit");
    if (p->subject.is_local || used >= n) return;
    if (*text_of(p, "--stages")) used += (size_t)snprintf(out + used, n - used, " · a stage for each file");
    if (is_cut && used < n)
        snprintf(out + used, n - used, " · the server cuts what is too large into stages");
}

static void say_problem(lab_train *p) {
    const char *where = part_name(p, p->checked.part), *error = lab_or_none(p->checked.error);
    char *text = NULL;
    lab_say(&text, "%s%s%s", where, *where ? ": " : "", error); /* (whole: round 5c cut it at 200 bytes) */
    say(p, text ? text : "Out of memory", theme_of(p)->danger_text);
    free(text);
}

/* what is known of the training, and whether it can be started now */
static void show_outcome(lab_train *p) {
    const nodis_theme *t = theme_of(p);
    nodis_node *row = nodis_node_parent(p->outcome);
    int is_busy = p->is_sending || !p->is_checked;
    char text[600];
    lab_place(row, p->busy, p->outcome, is_busy);
    lab_place(row, p->cancel, NULL, p->is_sending);
    lab_place(row, p->start, NULL, may_train(p) && !p->is_sending);
    lab_place(nodis_node_parent(row), p->bar, row, p->is_sending);
    lab_enable(p->cancel, !p->is_asked);
    lab_enable(p->start, !is_busy && p->checked.is_valid && lab_subject_is_connected(&p->subject) &&
                             !(p->subject.is_local && p->is_training));
    if (p->is_sending || p->is_told) return; /* (that says how it goes, or went) */
    if (!may_train(p)) {
        say(p, "Your role in this project only reads: it cannot train", t->text);
        return;
    }
    if (!p->is_checked) {
        say(p, "Checking…", t->text_muted);
        return;
    }
    if (!p->checked.is_valid) {
        say_problem(p);
        return;
    }
    describe(p, text, sizeof text);
    if (p->subject.is_local && p->is_training) SDL_strlcat(text, " · Another training runs here now", sizeof text);
    say(p, text, t->text);
}

static void on_checked(const lab_startable *c, void *user) {
    lab_train *p = user;
    char *why = NULL; /* (whole: round 5c had 300 bytes and a name's) */
    int part;
    if (p->timer) return; /* it is another training again */
    p->is_checked = 1;
    if (lab_startable_copy(&p->checked, c)) {
        lab_startable_free(&p->checked);
        p->checked = *c;
        p->checked.error = NULL;
        lab_say(&p->checked.error, "Out of memory");
    }
    if (!c->is_valid) refuse(p, c->part, lab_or_none(p->checked.error));
    else if (find_conflict(p, &part, &why)) refuse(p, part, why ? why : "Out of memory");
    else if (!p->is_told) show_problem(p, LAB_PART_NONE, "");
    free(why);
    show_outcome(p);
}

static void check(nodis_window *win, uint64_t id, void *user) {
    lab_train *p = user;
    lab_startable refused = {0};
    lab_training t;
    char *name = lab_subject_name(&p->subject);
    int has_model = name && *name;
    (void)win, (void)id;
    free(name);
    p->timer = 0;
    if (has_model && p->subject.refusal) {
        refused.part = LAB_PART_MODEL;
        refused.error = p->subject.refusal; /* (on_checked copies it) */
        on_checked(&refused, p);
        return;
    }
    /* (it is checked when the model is known) */
    if (has_model && !p->subject.knows_model && lab_subject_is_connected(&p->subject)) return;
    read_training(p, &t);
    lab_backend_check_training(p->app->backend, &t, on_checked, p);
    lab_training_free(&t);
}

/* Check it when the user pauses. */
static void check_soon(lab_train *p) {
    p->is_checked = 0;
    if (p->timer) lab_check(nodis_window_cancel_timer(p->app->win, p->timer));
    p->timer = 0;
    if (p->app->pages.current == LAB_PAGE_TRAIN && p->app->backend) /* (else when it opens) */
        lab_check(nodis_window_set_timer(p->app->win, CHECK_MS, 0, check, p, &p->timer));
}

static void refresh(lab_train *p) {
    read_form(p);
    show_command(p);
    check_soon(p);
    show_outcome(p);
}

/* The form has changed: the command is another one. */
static void change(lab_train *p) {
    p->is_changed = 1;
    p->is_told = 0;
    refresh(p);
}

static void on_form(void *user) { change(user); }

/* The .nmzd that was made of a CSV is data to train on. */
static void on_packed(void *user, const lab_chored *out, const char *text) {
    lab_train *p = user;
    (void)out;
    lab_sourcelist_add(&p->data, lab_or_none(p->files.written));
    change(p);
    say(p, text, theme_of(p)->success_text);
}

static void on_pack(nodis_event *ev, void *user) {
    lab_train *p = user;
    (void)ev;
    p->files.app = p->app;
    p->files.done = on_packed;
    p->files.user = p;
    lab_fileform_open(&p->files, LAB_FILEFORM_PACK);
}

/* --------------------------------------------------- what the server tells */

/* what an empty field stands for: what the model keeps */
static void show_defaults(const lab_model *m, void *user) {
    lab_train *p = user;
    size_t i, k;
    p->epochs = 0;
    for (i = 0; i < LAB_TRAIN_COUNT; i++) {
        const lab_field *f = lab_train_field(i);
        const char *name = lab_train_setting(i), *value = "";
        char *text = NULL; /* (whole: round 5c cut the value at 150 bytes) */
        if (!name) continue;
        for (k = 0; m && k < m->setting_count; k++)
            if (!strcmp(m->settings[k].name, name)) value = m->settings[k].value;
        if (!strcmp(name, "epochs")) p->epochs = atoll(value);
        if (!*value || (f->type == LAB_FIELD_TEXT && !strcmp(value, "none")))
            lab_say(&text, "%s", f->hint ? f->hint : "");
        else lab_say(&text, "%s%s", f->type == LAB_FIELD_CHOICE ? "Default: " : "", value);
        lab_entry_set_default(&p->options[i], lab_or_none(text));
        free(text);
    }
}

/* ------------------------------------------------------ on this computer */

/* What is new in it goes under the rest, which stays with what is selected in it, until the oldest lines go. */
static void show_log(lab_train *p, const char *log) {
    static const nodis_color its_own = {0};
    const char *was = lab_or_none(p->logged);
    size_t n = strlen(was);
    if (!strcmp(log, was)) return;
    if (!n || strncmp(log, was, n) || log[n] != '\n') {
        lab_check(nodis_textview_clear(p->log));
        n = 0;
    }
    lab_check(nodis_textview_append(p->log, log + n + (n > 0), its_own));
    lab_check(nodis_textview_append(p->log, "\n", its_own)); /* (the last line has no end of its own) */
    free(p->logged);
    if (!lab_copy_text(&p->logged, log)) p->logged = NULL; /* (no memory: it is drawn again next time) */
}

static void show_run(lab_train *p, const lab_local_run *run) {
    lab_clear(p->live);
    if (p->is_training) lab_live_show(p->live, &run->live, theme_of(p));
    show_log(p, lab_or_none(run->log));
    lab_place(p->here.body, p->log, p->result, run->log && run->log[0] != '\0');
}

static void show_result(lab_train *p, const char *text, nodis_color color) {
    lab_str(p->result, "text", text);
    lab_color(p->result, "color", color);
}

static void on_running(const lab_local_run *run, void *user) { show_run(user, run); }

static void on_trained(const char *error, int part, const lab_local_run *run, void *user) {
    lab_train *p = user;
    p->is_training = 0;
    show_run(p, run);
    show_result(p, error ? error : lab_or_none(run->outcome), error ? theme_of(p)->danger_text : theme_of(p)->text);
    lab_str(p->here.title, "text", error ? "The training on this computer failed" : "Trained on this computer");
    lab_color(p->here.title, "color", theme_of(p)->text);
    lab_detach(p->stop);
    if (error && !p->is_changed) show_problem(p, part, error);
    show_outcome(p);
}

static void on_stop(nodis_event *ev, void *user) {
    lab_train *p = user;
    (void)ev;
    lab_enable(p->stop, 0);
    show_result(p, "Stopping: it ends its batch, and saves the model", theme_of(p)->text_muted);
    lab_backend_end_training(p->app->backend);
}

static void train_here(lab_train *p, const lab_training *t) {
    lab_local_run nothing = {0};
    char *title = NULL; /* (the model's name whole: round 5d) */
    nothing.live.loss = nothing.live.val = nothing.live.last_val = NAN;
    nothing.live.left_s = nothing.live.plan_left_s = -1;
    p->is_training = 1;
    lab_say(&title, "Training on this computer: %s", lab_or_none(t->model));
    lab_str(p->here.title, "text", title ? title : "Training on this computer");
    free(title);
    lab_color(p->here.title, "color", lab_state_color("running", theme_of(p)));
    show_run(p, &nothing);
    show_result(p, "", theme_of(p)->text);
    lab_attach(p->here.head, p->stop);
    lab_enable(p->stop, 1);
    lab_place(p->content, p->here.panel, nodis_node_first_child(p->content), 1);
    lab_num(p->scroll, "offset_y", 0);
    lab_backend_train_here(p->app->backend, t, on_running, on_trained, p);
}

/* ------------------------------------------------------------ on a server */

static void on_sending(const lab_sent *s, void *user) {
    lab_train *p = user;
    char text[500];
    double part = s->size ? (double)s->done / (double)s->size : 0;
    p->is_asked = s->state == LAB_SENT_ASKING;
    if (p->is_asked) snprintf(text, sizeof text, "The server has the data, and queues the training…");
    else lab_format_sent(s, text, sizeof text);
    lab_num(p->bar, "value", p->is_asked ? 1 : part);
    say(p, text, theme_of(p)->text_muted);
    show_outcome(p);
}

/* The program loads the copy that it has made. (When that fails, the page about the job tells.) */
static void on_loaded(const char *error, void *user) {
    lab_train *p = user;
    (void)error;
    lab_statusbar_work_ended(&p->app->statusbar);
}

static void on_started(const char *error, int part, const lab_started *s, void *user) {
    lab_train *p = user;
    int is_copy = *text_of(p, "--as") != '\0', only_queues = *text_of(p, "--detach") != '\0';
    lab_jobs_wanted w = {0};
    p->is_sending = p->is_asked = 0;
    p->is_told = 1;
    if (error) {
        if (!p->is_changed) show_problem(p, part, error);
        say(p, error, theme_of(p)->danger_text);
        show_outcome(p);
        return;
    }
    say(p, lab_or_none(s->plan), theme_of(p)->success_text);
    if (is_copy) {
        lab_change c = {LAB_CHANGE_LOAD, NULL, "", "", 0, 0, NULL};
        c.name = s->model;
        {
            char *text = NULL; /* (the name whole: round 5c cut it at 150 bytes) */
            lab_say(&text, "Loading %s…", s->model);
            lab_statusbar_work(&p->app->statusbar, text ? text : "Loading…");
            free(text);
        }
        lab_backend_change(p->app->backend, &c, on_loaded, p);
        lab_entry_set(entry_of(p, "--as"), "", ""); /* (the name is taken now) */
        change(p);
        p->is_told = 1;
        say(p, lab_or_none(s->plan), theme_of(p)->success_text);
    }
    show_outcome(p);
    if (only_queues || p->app->pages.current != LAB_PAGE_TRAIN) return; /* (or the user is at something else) */
    snprintf(w.model, sizeof w.model, "%s", s->model);
    snprintf(w.batch, sizeof w.batch, "%s", s->batch);
    if (!s->batch[0]) {
        lab_app_open_job(p->app, s->first);
        return;
    }
    lab_app_open_plan(p->app, &w);
    lab_plan_view_tell(&p->app->jobs.plan, lab_or_none(s->plan));
}

static void on_cancel(nodis_event *ev, void *user) {
    lab_train *p = user;
    (void)ev;
    if (!p->is_sending || p->is_asked) return;
    lab_backend_stop_sending(p->app->backend);
    p->is_sending = 0;
    p->is_told = 1;
    say(p, "The upload is stopped, and no training was started", theme_of(p)->text);
    show_outcome(p);
}

static void on_start(nodis_event *ev, void *user) {
    lab_train *p = user;
    lab_training t;
    (void)ev;
    if (p->is_sending || (nodis_node_state(p->start) & NODIS_STATE_DISABLED)) return;
    read_training(p, &t);
    p->is_changed = 0;
    p->is_told = 0;
    if (p->subject.is_local) train_here(p, &t);
    else {
        p->is_sending = 1;
        lab_num(p->bar, "value", 0);
        say(p, "Reading the data…", theme_of(p)->text_muted);
        lab_backend_start_training(p->app->backend, &t, p->epochs, on_sending, on_started, p);
    }
    lab_training_free(&t);
    show_outcome(p);
}

/* --------------------------------------------------------------- building */

/* The cards are one under the other, each as high as it needs. */
static void add_card(nodis_node *content, lab_card *c, const char *title, const nodis_theme *t) {
    lab_card_build(c, title, t);
    lab_num(c->panel, "grow", 0);
    lab_attach(content, c->panel);
}

/* the options of a group, in a row that wraps */
static nodis_node *build_options(lab_train *p, nodis_node *fields, const char *group) {
    size_t i;
    for (i = 0; i < LAB_TRAIN_COUNT; i++)
        if (!strcmp(lab_train_field(i)->group, group))
            lab_entry_build(&p->options[i], fields, lab_train_field(i), p->app->win, on_form, p);
    return fields;
}

static void build_model(lab_train *p, nodis_node *head, const nodis_theme *t) {
    lab_card card;
    nodis_node *fields;
    add_card(p->content, &card, "Model", t);
    fields = lab_entries(card.body, t);
    p->subject.changed = on_form;
    p->subject.defaults = show_defaults;
    p->subject.user = p;
    lab_subject_build(&p->subject, p->app, LAB_PAGE_TRAIN, head, fields);
    build_options(p, fields, LAB_TRAIN_MODEL);
}

static void build_data(lab_train *p, const nodis_theme *t) {
    lab_card card;
    add_card(p->content, &card, "Data that it trains on", t);
    lab_sourcelist_build(&p->data, card.body, p->app->win, "No data yet", "day1.csv, day*.csv, a folder, @LIST, mnist",
                         SIZE_MAX, on_form, p); /* (any number: round 5c took 1000 lines) */
    lab_spacer(card.head);
    p->pack = lab_quiet_button(card.head, "Convert a CSV…");
    lab_str(p->pack, "tooltip", "Make a .nmzd of it, which is read faster, and add that");
    lab_on_click(p->pack, on_pack, p);
    build_options(p, lab_entries(card.body, t), LAB_TRAIN_DATA);
    add_card(p->content, &card, "Files that validate it", t);
    lab_sourcelist_build(&p->validation, card.body, p->app->win,
                         "None: then a part of the data can validate it, which is chosen under Batches and epochs",
                         "check.csv", SIZE_MAX, on_form, p); /* (any number: a server before NeuroMZ 2.3 takes
                                                                        64, which the command layer says) */
}

static void build_section(lab_train *p, size_t i, const nodis_theme *t) {
    nodis_node *panel = lab_node(p->content, "panel"), *n;
    size_t k;
    n = p->sections[i] = lab_node(panel, "collapsible");
    lab_str(n, "title", sections[i].title);
    lab_num(n, "padding_left", 0);
    lab_num(n, "padding_right", 0);
    lab_num(n, "gap", t->spacing[3]);
    for (k = 0; sections[i].groups[k]; k++) {
        if (sections[i].groups[1]) lab_heading(n, sections[i].groups[k], t->font_normal);
        build_options(p, lab_entries(n, t), sections[i].groups[k]);
    }
}

/* the training on this computer; it is not in the tree yet */
static void build_here(lab_train *p, const nodis_theme *t) {
    lab_card_build(&p->here, "", t);
    lab_num(p->here.panel, "grow", 0);
    lab_num(p->here.title, "grow", 1);
    lab_num(p->here.head, "gap", t->spacing[3]);
    p->stop = lab_quiet_button(p->here.head, "Stop");
    lab_str(p->stop, "tooltip", "It ends its batch, and saves the model");
    lab_on_click(p->stop, on_stop, p);
    p->live = lab_node(p->here.body, "live");
    lab_num(p->live, "gap", t->spacing[2]);
    p->log = lab_node(p->here.body, "textview");
    lab_num(p->log, "height", LOG_HEIGHT);
    lab_num(p->log, "font_size", t->font_small);
    p->result = lab_paragraph(p->here.body, "", t->text);
}

static void build_foot(lab_train *p, nodis_node *page, const nodis_theme *t) {
    nodis_node *foot = lab_node(page, "foot"), *row;
    lab_num(foot, "padding", t->spacing[5]);
    lab_num(foot, "padding_top", t->spacing[3] + LAB_LINE);
    lab_num(foot, "padding_bottom", t->spacing[3]);
    lab_num(foot, "gap", t->spacing[2]);
    lab_border(foot, "border_top", t);
    lab_command_box_build(&p->command, p->app->win, page, foot, p->content, NULL);
    p->bar = lab_bar(foot, 0);
    row = lab_row(foot, "row");
    lab_num(row, "gap", t->spacing[2]);
    p->busy = lab_node(row, "spinner");
    lab_num(p->busy, "size", SPINNER_SIZE);
    p->outcome = lab_paragraph(row, "", t->text_muted);
    lab_num(p->outcome, "grow", 1);
    lab_num(p->outcome, "min_width", 0);
    p->cancel = lab_quiet_button(row, "Cancel");
    lab_on_click(p->cancel, on_cancel, p);
    p->start = lab_node(row, "button");
    lab_str(p->start, "text", "Start");
    lab_on_click(p->start, on_start, p);
}

/* (round 6a) the server takes the counts of count-options */
static int counts(const lab_train *p) {
    const lab_status *s = p->app->status;
    return s && s->can.count_options;
}

/* Show the options that there are on a server, or on this computer. */
static void arrange(lab_train *p) {
    const lab_subject *x = &p->subject;
    p->counts = counts(p);
    nodis_node *fields = nodis_node_parent(x->is_local ? x->file.view : x->model.view);
    size_t i, k;
    for (i = LAB_TRAIN_COUNT; i-- > 0;) { /* each before the next one of its group */
        const char *group = lab_train_field(i)->group;
        nodis_node *next = NULL, *parent = NULL;
        for (k = LAB_TRAIN_COUNT; k-- > 0;) {
            nodis_node *in = nodis_node_parent(p->options[k].view);
            if (k == i || !in || strcmp(lab_train_field(k)->group, group)) continue;
            parent = in;
            if (k > i) next = p->options[k].view;
        }
        lab_place(parent ? parent : fields, p->options[i].view, next, lab_train_fits(i, p->subject.is_local) &&
                  (strcmp(lab_train_field(i)->key, "--health-rows") || p->subject.is_local || counts(p)));
    }
}

void lab_train_build(lab_train *p, struct lab_app *app, nodis_node *page, const nodis_theme *t) {
    nodis_node *head;
    size_t i;
    p->app = app;
    lab_clear(page); /* the title it had before */
    head = lab_page_head(page, t);
    p->scroll = lab_node(page, "scroll");
    lab_num(p->scroll, "grow", 1);
    p->content = lab_page_content(p->scroll, t);
    build_model(p, head, t);
    build_data(p, t);
    for (i = 0; i < LAB_TRAIN_SECTIONS; i++) build_section(p, i, t);
    lab_check(nodis_node_set_state(p->sections[0], NODIS_STATE_OPEN));
    build_here(p, t);
    build_foot(p, page, t);
    arrange(p);
    change(p);
}

static void free_unless_placed(nodis_node *n) {
    if (!nodis_node_parent(n)) nodis_node_free(n);
}

static void free_entry(lab_entry *e) {
    lab_entry_free(e);
    free_unless_placed(e->view);
}

void lab_train_free(lab_train *p) {
    size_t i;
    if (!p->app) return;
    lab_fileform_free(&p->files);
    lab_subject_free(&p->subject);
    lab_startable_free(&p->checked);
    lab_option_values_free(p->form.options, LAB_TRAIN_COUNT);
    lab_command_box_free(&p->command);
    for (i = 0; i < LAB_TRAIN_COUNT; i++) free_entry(&p->options[i]);
    lab_sourcelist_free(&p->data);
    lab_sourcelist_free(&p->validation);
    free_unless_placed(p->log);
    free_unless_placed(p->stop);
    free_unless_placed(p->here.panel);
    free_unless_placed(p->bar);
    free_unless_placed(p->busy);
    free_unless_placed(p->cancel);
    free_unless_placed(p->start);
    lab_command_free(&p->form.data);
    lab_command_free(&p->form.validation);
    free(p->logged);
    p->logged = NULL;
}

/* ---------------------------------------------------------------- showing */

/* Another profile or project is used: it has other models. */
static void start_anew(lab_train *p, const lab_status *s) {
    int was_local = p->subject.is_local;
    lab_subject_forget(&p->subject, s);
    p->is_sending = p->is_asked = p->is_told = 0;
    lab_sourcelist_offer(&p->data, &p->subject.datasets);
    lab_sourcelist_offer(&p->validation, &p->subject.datasets);
    if (was_local != p->subject.is_local) arrange(p);
    if (p->app->pages.current == LAB_PAGE_TRAIN) lab_app_follow(p->app);
}

void lab_train_show(lab_train *p, const lab_status *s) {
    int is_new = lab_subject_is_other(&p->subject, s), learned;
    if (is_new) start_anew(p, s);
    if (p->counts != counts(p)) arrange(p); /* (round 6a: the server's capabilities are known now) */
    if (p->app->pages.current != LAB_PAGE_TRAIN) return; /* (then nothing is read for it) */
    learned = lab_subject_learn(&p->subject, s);
    if (learned & LAB_SUBJECT_DATASETS) {
        lab_sourcelist_offer(&p->data, &p->subject.datasets);
        lab_sourcelist_offer(&p->validation, &p->subject.datasets);
    }
    if (is_new || learned) refresh(p);
    else show_outcome(p);
}

void lab_train_open(lab_train *p) {
    lab_sourcelist_offer(&p->data, &p->subject.datasets); /* (lab_train_leave freed them) */
    lab_sourcelist_offer(&p->validation, &p->subject.datasets);
    if (p->app->status) lab_train_show(p, p->app->status);
    if (!p->is_checked && !p->timer) refresh(p); /* (it is checked only while it shows) */
}

void lab_train_leave(lab_train *p) {
    static const lab_command nothing;
    lab_sourcelist_offer(&p->data, &nothing); /* (a project's datasets may be many: their options are made again) */
    lab_sourcelist_offer(&p->validation, &nothing);
}

void lab_train_choose(lab_train *p, const char *model) {
    lab_subject_choose(&p->subject, model);
    if (*model) p->is_told = 0;
}
