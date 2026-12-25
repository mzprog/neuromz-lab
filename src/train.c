/* train.c — the Train page. What is typed goes into a lab_trainform (trainform.c), which writes the command; the
 * backend checks that by the rules of the neuromz program, a moment after the last change. The command, what the check
 * says and the button that starts it stay in view under the form, and there it shows how far the files are on their
 * way. */
#include "train.h"

#include "app.h"
#include "backend/platform.h"
#include "backend/rights.h"
#include "backend/sources.h"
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
#define COMMAND_HEIGHT 62 /* three rows of it, */
#define COMMAND_LOW 30    /* and one in a page lower than this: */
#define LOW_PAGE 420
#define LOG_HEIGHT 130
#define SHORT_ERROR 200   /* what is said beside a field is not said in full again under the form */
#define SPINNER_SIZE 16
#define MOST_DATA 1000    /* lines; each may be a folder or a pattern */
#define MOST_VALIDATIONS 16

static const nodis_theme *theme_of(const lab_train *p) { return nodis_window_theme(p->app->win); }

static int is_connected(const lab_train *p) {
    return p->app->status && p->app->status->connection == LAB_CONNECTION_CONNECTED;
}

static int may_train(const lab_train *p) {
    const lab_status *s = p->app->status;
    return s && (s->local || lab_may_add(s->role));
}

static lab_entry *entry_of(lab_train *p, const char *key) { return &p->options[lab_train_find(key)]; }
static const char *text_of(const lab_train *p, const char *key) {
    return lab_entry_text(&p->options[lab_train_find(key)]);
}

/* -------------------------------------------------------------- the model */

/* the one to train: NAME or NAME@LABEL, or the path of a file; "": none is chosen */
static void model_name(const lab_train *p, char *out, size_t n) {
    const lab_status *s = p->app->status;
    const char *file = lab_entry_text(&p->file);
    *out = '\0';
    if (!p->is_local) SDL_strlcpy(out, p->chosen[0] || !s ? p->chosen : s->loaded, n);
    else if (*file) lab_platform_resolve(file, "", out, n);
}

/* the name of a model, and the folder that it is in: "" for one on a server */
static const char *split(const lab_train *p, const char *model, char *folder, size_t n) {
    const char *name = p->is_local ? lab_source_file_name(model) : model;
    int at = (int)(name - model);
    snprintf(folder, n, "%.*s", at > 1 ? at - 1 : at, model);
    return name;
}

void lab_train_wants(const lab_train *p, char *model, size_t n, char *folder, size_t folder_n) {
    char path[1024];
    model_name(p, path, sizeof path);
    SDL_strlcpy(model, split(p, path, folder, folder_n), n);
}

/* the project's model of this name, as the server lists it; NULL: there is none, or it is not known */
static const lab_stored *find_model(const lab_train *p, const char *name) {
    const lab_models *m = p->app->status ? p->app->status->models : NULL;
    size_t i;
    for (i = 0; m && i < m->count; i++)
        if (!strcmp(m->all[i].name, name)) return &m->all[i];
    return NULL;
}

/* ------------------------------------------------------------ the command */

/* Read the form: what it has, and the command that this is. */
static void read_form(lab_train *p) {
    char path[1024];
    size_t i;
    lab_command_free(&p->form.data);
    lab_command_free(&p->form.validation);
    lab_sourcelist_read(&p->data, &p->form.data);
    lab_sourcelist_read(&p->validation, &p->form.validation);
    for (i = 0; i < LAB_TRAIN_COUNT; i++) {
        lab_option_value *v = &p->form.options[i];
        snprintf(v->text, sizeof v->text, "%s", lab_entry_text(&p->options[i]));
        snprintf(v->more, sizeof v->more, "%s", lab_entry_more(&p->options[i]));
    }
    if (!p->is_local) return;
    /* (the program saves the model only when it is told where) */
    i = lab_train_find("-o");
    model_name(p, path, sizeof path);
    if (p->form.options[i].text[0]) lab_platform_resolve(lab_entry_text(&p->options[i]), "", path, sizeof path);
    snprintf(p->form.options[i].text, sizeof p->form.options[i].text, "%.990s", path);
}

/* the training as the form has it now, to free */
static void read_training(const lab_train *p, lab_training *t) {
    memset(t, 0, sizeof *t);
    lab_trainform_command(&p->form, p->is_local, &t->command);
    lab_train_wants(p, t->model, sizeof t->model, t->folder, sizeof t->folder);
    t->is_local = p->is_local;
    t->traits = p->traits;
    t->knows_model = p->knows_model;
    t->knows_datasets = p->knows_datasets;
    lab_command_copy(&t->datasets, &p->datasets, NULL, NULL);
}

/* a path that depends on the folder where the program runs */
static int is_relative(const lab_train *p, const char *text) {
    if (!*text || strchr("/\\~", *text) || text[1] == ':') return 0;
    if (*text == '@') return is_relative(p, text + 1);
    return lab_command_find(&p->datasets, text) == p->datasets.count;
}

static int has_relative(const lab_train *p) {
    size_t i;
    for (i = 0; i < p->form.data.count; i++)
        if (is_relative(p, p->form.data.args[i])) return 1;
    for (i = 0; i < p->form.validation.count; i++)
        if (is_relative(p, p->form.validation.args[i])) return 1;
    return is_relative(p, p->form.options[lab_train_find("--normalize-from")].text);
}

static void show_command(lab_train *p) {
    const lab_status *s = p->app->status;
    char model[1024], title[1200], *line, *here = SDL_GetCurrentDirectory();
    lab_command c = {0};
    lab_trainform_command(&p->form, p->is_local, &c);
    model_name(p, model, sizeof model);
    line = lab_trainform_line(s && strcmp(s->profile, s->default_profile) ? s->profile : "", model, &c);
    lab_check(line ? nodis_textview_set_text(p->command, line) : NODIS_ERR_NOMEM);
    snprintf(title, sizeof title, "The same command%s%s", here && has_relative(p) ? ", in the folder " : "",
             here && has_relative(p) ? here : "");
    lab_str(p->command_title, "text", title);
    SDL_free(here);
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
    lab_entry_say(&p->model, part == LAB_PART_MODEL ? why : "");
    lab_entry_say(&p->file, part == LAB_PART_MODEL ? why : "");
    lab_sourcelist_say(&p->data, part == LAB_PART_DATA ? LAB_SOURCES_NONE : part, is_data ? why : "");
    lab_sourcelist_say(&p->validation, part - LAB_PART_VALIDATION, is_validation ? why : "");
    for (i = 0; i < LAB_TRAIN_COUNT; i++) lab_entry_say(&p->options[i], i == option ? why : "");
    if (option < LAB_TRAIN_COUNT) open_section(p, option);
}

/* what the part is called in the form */
static const char *part_name(const lab_train *p, int part) {
    size_t option = option_of(part);
    if (option < LAB_TRAIN_COUNT) return lab_train_field(option)->label;
    if (part == LAB_PART_MODEL) return p->is_local ? "Model file" : "Model";
    return part >= LAB_PART_VALIDATION ? "Validation" : part >= 0 ? "Data" : "";
}

/* What the lists of the server say against it, which the rules of the command do not know. 0 = nothing. */
static int find_conflict(const lab_train *p, int *part, char *why, size_t n) {
    const lab_status *s = p->app->status;
    const char *copy = text_of(p, "--as");
    char name[130];
    const lab_stored *m;
    if (p->is_local) return 0;
    model_name(p, name, sizeof name);
    m = find_model(p, name);
    if (*copy && find_model(p, copy)) {
        *part = LAB_PART_OPTION + (int)lab_train_find("--as");
        snprintf(why, n, "There is a model of that name: choose another");
        return 1;
    }
    if (*copy || !m || !may_train(p) || lab_may_change(s, s->role, m->owner)) return 0;
    *part = LAB_PART_MODEL;
    snprintf(why, n, "This model belongs to %s: train a copy of it, with a name of its own", m->owner);
    return 1;
}

/* Keep that this is wrong, and show it. */
static void refuse(lab_train *p, int part, const char *why) {
    p->checked.is_valid = 0;
    p->checked.part = part;
    snprintf(p->checked.error, sizeof p->checked.error, "%s", why);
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
    if (p->is_local || used >= n) return;
    if (*text_of(p, "--stages")) used += (size_t)snprintf(out + used, n - used, " · a stage for each file");
    if (is_cut && used < n)
        snprintf(out + used, n - used, " · the server cuts what is too large into stages");
}

static void say_problem(lab_train *p) {
    const char *where = part_name(p, p->checked.part);
    char text[1400], error[sizeof p->checked.error + 8];
    snprintf(error, sizeof error, "%s", p->checked.error);
    if (p->checked.part != LAB_PART_NONE && strlen(error) > SHORT_ERROR) {
        size_t end = SHORT_ERROR;
        while (end && error[end] != ' ') end--;
        snprintf(error + end, sizeof error - end, " …");
    }
    snprintf(text, sizeof text, "%s%s%s", where, *where ? ": " : "", error);
    say(p, text, lab_error_color());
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
    lab_enable(p->start, !is_busy && p->checked.is_valid && is_connected(p) && !(p->is_local && p->is_training));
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
    if (p->is_local && p->is_training) SDL_strlcat(text, " · Another training runs here now", sizeof text);
    say(p, text, t->text);
}

static void on_checked(const lab_startable *c, void *user) {
    lab_train *p = user;
    char why[300];
    int part;
    if (p->timer) return; /* it is another training again */
    p->is_checked = 1;
    p->checked = *c;
    if (!c->is_valid) refuse(p, c->part, c->error);
    else if (find_conflict(p, &part, why, sizeof why)) refuse(p, part, why);
    else if (!p->is_told) show_problem(p, LAB_PART_NONE, "");
    show_outcome(p);
}

static void check(nodis_window *win, uint64_t id, void *user) {
    lab_train *p = user;
    lab_startable refused = {0};
    lab_training t;
    char model[1024];
    (void)win, (void)id;
    p->timer = 0;
    model_name(p, model, sizeof model);
    if (*model && p->refusal[0]) {
        refused.part = LAB_PART_MODEL;
        snprintf(refused.error, sizeof refused.error, "%s", p->refusal);
        on_checked(&refused, p);
        return;
    }
    if (*model && !p->knows_model && is_connected(p)) return; /* (it is checked when the model is known) */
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

/* --------------------------------------------------- what the server tells */

/* Offer the models of the project, and the versions of the one that is chosen. */
static void offer_models(lab_train *p) {
    const lab_status *s = p->app->status;
    const lab_models *m = s->models;
    lab_command names = {0}, versions = {0};
    char model[1024], base[130], text[200];
    size_t i;
    model_name(p, model, sizeof model);
    snprintf(base, sizeof base, "%.*s", (int)strcspn(model, "@"), model);
    for (i = 0; m && i < m->count; i++) {
        const char *name = m->all[i].name, *at = strchr(name, '@');
        if (!at) lab_command_add(&names, name, 0);
        else if ((size_t)(at - name) == strlen(base) && !strncmp(name, base, strlen(base)))
            lab_command_add(&versions, at + 1, 0);
    }
    lab_chooser_offer(&p->models, &names);
    lab_chooser_offer(&p->versions, &versions);
    if (s->loaded[0]) snprintf(text, sizeof text, "The loaded one: %s", s->loaded);
    else snprintf(text, sizeof text, "Choose a model");
    lab_entry_set_default(&p->model, text);
    lab_entry_set(&p->model, p->chosen[0] ? base : "", "");
    lab_entry_set(&p->version, model[strlen(base)] ? model + strlen(base) + 1 : "", "");
}

/* what an empty field stands for: what the model keeps */
static void show_defaults(lab_train *p, const lab_model *m) {
    size_t i, k;
    p->epochs = 0;
    for (i = 0; i < LAB_TRAIN_COUNT; i++) {
        const lab_field *f = lab_train_field(i);
        const char *name = lab_train_setting(i), *value = "";
        char text[200];
        if (!name) continue;
        for (k = 0; m && k < m->setting_count; k++)
            if (!strcmp(m->settings[k].name, name)) value = m->settings[k].value;
        if (!strcmp(name, "epochs")) p->epochs = atoll(value);
        if (!*value || (f->type == LAB_FIELD_TEXT && !strcmp(value, "none")))
            snprintf(text, sizeof text, "%s", f->hint ? f->hint : "");
        else snprintf(text, sizeof text, "%s%.150s", f->type == LAB_FIELD_CHOICE ? "Default: " : "", value);
        lab_entry_set_default(&p->options[i], text);
    }
}

/* Learn what is known of the model. Returns 1 when that is something else than before. */
static int learn_model(lab_train *p, const lab_status *s) {
    static const lab_traits none;
    const lab_model *m = s->connection == LAB_CONNECTION_CONNECTED ? s->model : NULL;
    lab_traits before = p->traits;
    char name[130], folder[1024], refusal[sizeof p->refusal];
    int knew = p->knows_model;
    snprintf(refusal, sizeof refusal, "%s", p->refusal);
    lab_train_wants(p, name, sizeof name, folder, sizeof folder);
    if (m && strcmp(m->name, name)) m = NULL;
    if (!m && *name && s->connection != LAB_CONNECTION_CONNECTED) return 0; /* (it is as it was, once that is back) */
    p->knows_model = m && !m->error[0];
    p->traits = p->knows_model ? m->traits : none;
    snprintf(p->refusal, sizeof p->refusal, "%s", m ? m->error : "");
    show_defaults(p, p->knows_model ? m : NULL);
    return knew != p->knows_model || memcmp(&before, &p->traits, sizeof before) || strcmp(refusal, p->refusal);
}

static int learn_datasets(lab_train *p, const lab_status *s) {
    const lab_details *d = s->connection == LAB_CONNECTION_CONNECTED ? s->details : NULL;
    size_t i, count = p->datasets.count;
    int knew = p->knows_datasets, is_same;
    if (!s->local && (!d || strcmp(d->name, s->role_project))) return 0;
    is_same = knew == !s->local && count == (s->local ? 0 : d->dataset_count);
    for (i = 0; is_same && i < count; i++) is_same = !strcmp(p->datasets.args[i], d->datasets[i].name);
    if (is_same) return 0;
    lab_command_free(&p->datasets);
    for (i = 0; !s->local && i < d->dataset_count; i++) lab_command_add(&p->datasets, d->datasets[i].name, 0);
    p->knows_datasets = !s->local && !d->error[0];
    lab_sourcelist_offer(&p->data, &p->datasets);
    lab_sourcelist_offer(&p->validation, &p->datasets);
    return 1;
}

/* Forget the model that was chosen before, if it is another one now. Returns whether it is. */
static int forget_model(lab_train *p) {
    char now[sizeof p->current];
    model_name(p, now, sizeof now);
    if (!strcmp(now, p->current)) return 0;
    snprintf(p->current, sizeof p->current, "%s", now);
    p->knows_model = 0;
    p->refusal[0] = '\0';
    lab_app_follow(p->app);
    return 1;
}

static void change_model(lab_train *p) {
    forget_model(p);
    if (p->app->status) {
        offer_models(p);
        learn_model(p, p->app->status);
    }
    change(p);
}

static void on_model(void *user) {
    lab_train *p = user;
    snprintf(p->chosen, sizeof p->chosen, "%s", lab_entry_text(&p->model));
    change_model(p);
}

static void on_version(void *user) {
    lab_train *p = user;
    const char *label = lab_entry_text(&p->version);
    char model[1024];
    model_name(p, model, sizeof model);
    snprintf(p->chosen, sizeof p->chosen, "%.*s%s%s", (int)strcspn(model, "@"), model, *label ? "@" : "", label);
    change_model(p);
}

static void on_file(void *user) { change_model(user); }

/* ------------------------------------------------------ on this computer */

static void show_run(lab_train *p, const lab_local_run *run) {
    lab_clear(p->live);
    if (p->is_training) lab_live_show(p->live, &run->live, theme_of(p));
    lab_check(nodis_textview_set_text(p->log, run->log));
    lab_place(p->here.body, p->log, p->result, run->log[0] != '\0');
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
    show_result(p, error ? error : run->outcome, error ? lab_error_color() : theme_of(p)->text);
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
    char title[200];
    nothing.live.loss = nothing.live.val = nothing.live.last_val = NAN;
    nothing.live.left_s = nothing.live.plan_left_s = -1;
    p->is_training = 1;
    snprintf(title, sizeof title, "Training on this computer: %s", t->model);
    lab_str(p->here.title, "text", title);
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
    char text[500], done[32], size[32], left[32], count[40] = "";
    double part = s->size ? (double)s->done / (double)s->size : 0;
    p->is_asked = s->state == LAB_SENT_ASKING;
    lab_format_bytes(s->done, done, sizeof done);
    lab_format_bytes(s->size, size, sizeof size);
    lab_format_duration(s->left_s, left, sizeof left);
    if (s->count > 1) snprintf(count, sizeof count, " (%d of %d)", s->k, s->count);
    if (p->is_asked) snprintf(text, sizeof text, "The server has the data, and queues the training…");
    else
        snprintf(text, sizeof text, "%s %s%s: %s of %s, %d%%%s%s", s->state == LAB_SENT_READING ? "Reading" : "Sending",
                 s->file, count, done, size, (int)(100 * part), s->left_s >= 0 ? ", time left " : "",
                 s->left_s >= 0 ? left : "");
    lab_num(p->bar, "value", p->is_asked ? 1 : part);
    say(p, text, theme_of(p)->text_muted);
    show_outcome(p);
}

/* The program loads the copy that it has made. (When that fails, the page about the job tells.) */
static void on_loaded(const char *error, void *user) { (void)error, (void)user; }

static void on_started(const char *error, int part, const lab_started *s, void *user) {
    lab_train *p = user;
    int is_copy = *text_of(p, "--as") != '\0', only_queues = *text_of(p, "--detach") != '\0';
    lab_jobs_wanted w = {0};
    p->is_sending = p->is_asked = 0;
    p->is_told = 1;
    if (error) {
        if (!p->is_changed) show_problem(p, part, error);
        say(p, error, lab_error_color());
        show_outcome(p);
        return;
    }
    say(p, s->plan, theme_of(p)->success);
    if (is_copy) {
        lab_change c = {LAB_CHANGE_LOAD, NULL, "", "", 0, 0, NULL};
        c.name = s->model;
        lab_backend_change(p->app->backend, &c, on_loaded, p);
        lab_entry_set(entry_of(p, "--as"), "", ""); /* (the name is taken now) */
        change(p);
        p->is_told = 1;
        say(p, s->plan, theme_of(p)->success);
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
    lab_plan_view_tell(&p->app->jobs.plan, s->plan);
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
    if (p->is_local) train_here(p, &t);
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

static void on_back(nodis_event *ev, void *user) {
    lab_train *p = user;
    (void)ev;
    lab_app_show_top(p->app, LAB_PAGE_MODELS);
}

static void on_to_model(nodis_event *ev, void *user) {
    lab_train *p = user;
    char folder[sizeof p->from];
    const char *name = split(p, p->from, folder, sizeof folder);
    (void)ev;
    if (p->is_local) lab_app_open_file(p->app, folder, name);
    else lab_app_open_model(p->app, p->from);
}

/* "Models › Train", or from a model's page "Models › xor › Train" */
static void show_way(lab_train *p) {
    const nodis_theme *t = theme_of(p);
    char folder[sizeof p->from];
    lab_clear(p->way);
    p->back = lab_step(p->way, lab_page_title(LAB_PAGE_MODELS), t);
    lab_on_click(p->back, on_back, p);
    p->to_model = p->from[0] ? lab_step(p->way, split(p, p->from, folder, sizeof folder), t) : NULL;
    if (p->to_model) lab_on_click(p->to_model, on_to_model, p);
    lab_label(p->way, lab_page_title(LAB_PAGE_TRAIN));
}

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

static void build_model(lab_train *p, const nodis_theme *t) {
    static const lab_choice none[] = {{NULL, NULL, NULL, NULL}};
    static const lab_field model = {LAB_FIELD_CHOICE, "", "Model", "Choose a model", none, NULL, NULL, 0},
                           version = {LAB_FIELD_CHOICE, "", "Version", "The latest state", none, NULL, NULL, 0},
                           file = {LAB_FIELD_FILE, "", "Model file", "A .nmz file", NULL, NULL, NULL, 0};
    lab_card card;
    nodis_node *fields;
    add_card(p->content, &card, "Model", t);
    fields = lab_entries(card.body, t);
    lab_entry_build(&p->model, fields, &model, p->app->win, on_model, p);
    lab_entry_build(&p->version, fields, &version, p->app->win, on_version, p);
    lab_entry_build(&p->file, fields, &file, p->app->win, on_file, p);
    p->models.dropdown = p->model.control;
    p->versions.dropdown = p->version.control;
    build_options(p, fields, LAB_TRAIN_MODEL);
}

static void build_data(lab_train *p, const nodis_theme *t) {
    lab_card card;
    add_card(p->content, &card, "Data that it trains on", t);
    lab_sourcelist_build(&p->data, card.body, p->app->win, "No data yet", "day1.csv, day*.csv, a folder, @LIST, mnist",
                         MOST_DATA, on_form, p);
    build_options(p, lab_entries(card.body, t), LAB_TRAIN_DATA);
    add_card(p->content, &card, "Files that validate it", t);
    lab_sourcelist_build(&p->validation, card.body, p->app->win,
                         "None: then a part of the data can validate it, which is chosen under Batches and epochs",
                         "check.csv", MOST_VALIDATIONS, on_form, p);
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

/* In a low window most of the page is for the form. */
static void on_resize(nodis_event *ev, void *user) {
    lab_train *p = user;
    lab_num(p->command, "height", ev->height < LOW_PAGE ? COMMAND_LOW : COMMAND_HEIGHT);
}

static void build_foot(lab_train *p, nodis_node *page, const nodis_theme *t) {
    nodis_node *foot = lab_node(page, "foot"), *row;
    lab_num(foot, "padding", t->spacing[5]);
    lab_num(foot, "padding_top", t->spacing[3] + LAB_LINE);
    lab_num(foot, "padding_bottom", t->spacing[3]);
    lab_num(foot, "gap", t->spacing[2]);
    lab_border(foot, "border_top", t);
    p->command_title = lab_wrap(lab_muted(foot, "", t));
    p->command = lab_node(foot, "textview");
    lab_num(p->command, "height", COMMAND_HEIGHT);
    lab_check(nodis_node_add_handler(page, NODIS_EVENT_TYPE_RESIZE, on_resize, p));
    lab_num(p->command, "font_size", t->font_small);
    lab_check(nodis_node_set_bool(p->command, "follow", 0));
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

/* Show the fields that a server has, or this computer. */
static void arrange(lab_train *p) {
    nodis_node *fields = nodis_node_parent(p->is_local ? p->file.view : p->model.view);
    size_t i, k;
    if (!fields) fields = nodis_node_parent(p->is_local ? p->model.view : p->file.view);
    lab_place(fields, p->model.view, nodis_node_first_child(fields), !p->is_local);
    lab_place(fields, p->file.view, nodis_node_first_child(fields), p->is_local);
    lab_place(fields, p->version.view, nodis_node_next_sibling(nodis_node_first_child(fields)), !p->is_local);
    for (i = LAB_TRAIN_COUNT; i-- > 0;) { /* each before the next one of its group */
        const char *group = lab_train_field(i)->group;
        nodis_node *next = NULL, *parent = NULL;
        for (k = LAB_TRAIN_COUNT; k-- > 0;) {
            nodis_node *in = nodis_node_parent(p->options[k].view);
            if (k == i || !in || strcmp(lab_train_field(k)->group, group)) continue;
            parent = in;
            if (k > i) next = p->options[k].view;
        }
        lab_place(parent ? parent : fields, p->options[i].view, next, lab_train_fits(i, p->is_local));
    }
}

void lab_train_build(lab_train *p, struct lab_app *app, nodis_node *page, const nodis_theme *t) {
    size_t i;
    p->app = app;
    lab_clear(page); /* the title it had before */
    p->way = lab_page_head(page, t);
    lab_num(p->way, "gap", t->spacing[2]);
    p->scroll = lab_node(page, "scroll");
    lab_num(p->scroll, "grow", 1);
    p->content = lab_page_content(p->scroll, t);
    build_model(p, t);
    build_data(p, t);
    for (i = 0; i < LAB_TRAIN_SECTIONS; i++) build_section(p, i, t);
    lab_check(nodis_node_set_state(p->sections[0], NODIS_STATE_OPEN));
    build_here(p, t);
    build_foot(p, page, t);
    show_way(p);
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
    free_entry(&p->model);
    free_entry(&p->version);
    free_entry(&p->file);
    for (i = 0; i < LAB_TRAIN_COUNT; i++) free_entry(&p->options[i]);
    lab_sourcelist_free(&p->data);
    lab_sourcelist_free(&p->validation);
    lab_chooser_free(&p->models);
    lab_chooser_free(&p->versions);
    free_unless_placed(p->log);
    free_unless_placed(p->stop);
    free_unless_placed(p->here.panel);
    free_unless_placed(p->bar);
    free_unless_placed(p->busy);
    free_unless_placed(p->cancel);
    free_unless_placed(p->start);
    lab_command_free(&p->form.data);
    lab_command_free(&p->form.validation);
    lab_command_free(&p->datasets);
}

/* ---------------------------------------------------------------- showing */

/* Another profile or project is used: it has other models. */
static void start_anew(lab_train *p, const lab_status *s) {
    int was_local = p->is_local;
    snprintf(p->profile, sizeof p->profile, "%s", s->profile);
    snprintf(p->project, sizeof p->project, "%s", s->role_project);
    p->is_local = s->local;
    p->is_sending = p->is_asked = p->is_told = 0;
    p->chosen[0] = p->from[0] = p->current[0] = '\0';
    p->knows_model = p->knows_datasets = 0;
    p->refusal[0] = '\0';
    lab_command_free(&p->datasets);
    lab_sourcelist_offer(&p->data, &p->datasets);
    lab_sourcelist_offer(&p->validation, &p->datasets);
    if (was_local != p->is_local) arrange(p);
    show_way(p);
    if (p->app->pages.current == LAB_PAGE_TRAIN) lab_app_follow(p->app);
}

void lab_train_show(lab_train *p, const lab_status *s) {
    int is_new = strcmp(p->profile, s->profile) || p->is_local != s->local ||
                 (s->connection == LAB_CONNECTION_CONNECTED && strcmp(p->project, s->role_project));
    if (is_new) start_anew(p, s);
    if (p->app->pages.current != LAB_PAGE_TRAIN) return; /* (then nothing is read for it) */
    is_new |= forget_model(p);
    offer_models(p);
    is_new |= learn_model(p, s);
    is_new |= learn_datasets(p, s);
    if (is_new) refresh(p);
    else show_outcome(p);
}

void lab_train_open(lab_train *p) {
    if (p->app->status) lab_train_show(p, p->app->status);
    if (!p->is_checked && !p->timer) refresh(p); /* (it is checked only while it shows) */
}

void lab_train_choose(lab_train *p, const char *model) {
    snprintf(p->from, sizeof p->from, "%s", model);
    show_way(p);
    if (!*model) return;
    p->is_told = 0;
    if (p->is_local) lab_entry_set(&p->file, model, "");
    else snprintf(p->chosen, sizeof p->chosen, "%s", model);
}
