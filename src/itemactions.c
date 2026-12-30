/* itemactions.c — what can be done with the models, the datasets and the jobs of a project: with one of them, or with
 * all that are selected, one after the other, as the neuromz program does it with several names. Each is tried,
 * whatever becomes of the others; what the server refuses is said. */
#include "items.h"

#include "app.h"
#include "backend/rights.h"
#include "backend/states.h"
#include "backend/text.h"
#include "dataset.h"
#include "format.h"
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NEVER_BACK " This cannot be undone."

static void open_copy(lab_items *x, size_t i);
static void open_grow(lab_items *x, size_t i);
static void open_rename(lab_items *x, size_t i);
static void open_reinit(lab_items *x, size_t i);
static void open_download(lab_items *x, size_t i);
static void open_derive(lab_items *x, size_t i);
static void open_move(lab_items *x, size_t i);
static void open_password(lab_items *x, size_t i);

/* one that opens a dialog */
#define DIALOG(change, text, open) {change, text, 0, 0, NULL, NULL, NULL, NULL, open}

#define COPY DIALOG(LAB_CHANGE_COPY, "Copy…", open_copy)
#define GROW DIALOG(LAB_CHANGE_GROW, "Grow…", open_grow)
#define RENAME DIALOG(LAB_CHANGE_RENAME, "Rename…", open_rename)
#define DELETE_LATEST                                                                                \
    {LAB_CHANGE_DELETE_LATEST, "Delete latest…", 1, 1, "Delete the latest state of %s?", "Delete",   \
     "A model goes on from its newest saved version, which stays, as all the others." NEVER_BACK,    \
     "back at the newest saved version", NULL}
#define DELETE_MODEL                                                                                 \
    {LAB_CHANGE_DELETE_MODEL, "Delete…", 1, 1, "Delete %s?", "Delete",                               \
     "The saved versions of a model are deleted with it." NEVER_BACK, "deleted", NULL}

static const lab_item_action model_actions[] = {COPY, GROW, RENAME, DELETE_LATEST, DELETE_MODEL, {0}};

/* of the project in use: only its models can be loaded, and sent elsewhere */
static const lab_item_action current_actions[] = {
    {LAB_CHANGE_LOAD, "Load", 0, 0, NULL, NULL, NULL, "the loaded model now", NULL},
    {LAB_CHANGE_UNLOAD, "Unload", 0, 0, NULL, NULL, NULL, "not loaded any more", NULL},
    COPY,
    GROW,
    RENAME,
    DIALOG(LAB_CHANGE_REINIT, "Reinitialize…", open_reinit),
    DIALOG(LAB_CHANGE_COUNT, "Download…", open_download),
    DELETE_LATEST,
    DELETE_MODEL,
    {0},
};

static const lab_item_action version_actions[] = {
    {LAB_CHANGE_LOAD, "Load", 0, 0, NULL, NULL, NULL, "the loaded model now", NULL},
    {LAB_CHANGE_UNLOAD, "Unload", 0, 0, NULL, NULL, NULL, "not loaded any more", NULL},
    COPY,
    GROW,
    DIALOG(LAB_CHANGE_COUNT, "Download…", open_download),
    {LAB_CHANGE_DELETE_MODEL, "Delete…", 1, 1, "Delete %s?", "Delete",
     "The model and its other versions stay." NEVER_BACK, "deleted", NULL},
    {0},
};

static const lab_item_action dataset_actions[] = {
    DIALOG(LAB_CHANGE_DERIVE, "Derive…", open_derive),
    {LAB_CHANGE_DELETE_DATASET, "Delete…", 1, 1, "Delete %s?", "Delete",
     "No job can use a dataset that is deleted." NEVER_BACK, "deleted", NULL},
    {0},
};

static const lab_item_action job_actions[] = {
    {LAB_CHANGE_CANCEL, "Cancel…", 1, 1, "Cancel %s?", "Yes, cancel", "A cancelled job can be retried.", "cancelled",
     NULL},
    {LAB_CHANGE_RETRY, "Retry", 1, 0, "Retry %s?", "Retry", "A job is queued again, and runs once more.",
     "queued again", NULL},
    {LAB_CHANGE_PAUSE, "Pause", 1, 0, "Pause %s?", "Pause",
     "A paused job stays in the queue, and does not start until it is resumed.", "paused", NULL},
    {LAB_CHANGE_RESUME, "Resume", 1, 0, "Resume %s?", "Resume",
     "A job starts when it is its turn.", "resumed", NULL},
    {LAB_CHANGE_MOVE, "Start first", 0, 0, NULL, NULL, NULL, "the first in the queue", NULL},
    DIALOG(LAB_CHANGE_MOVE, "Start before…", open_move),
    {LAB_CHANGE_DELETE_JOB, "Delete…", 1, 1, "Delete %s?", "Delete",
     "The model that a job trained stays; the output of a prediction is deleted." NEVER_BACK, "deleted", NULL},
    {0},
};

static const lab_item_action batch_actions[] = {
    {LAB_CHANGE_CANCEL_BATCH, "Cancel…", 1, 1, "Cancel the jobs of %s?", "Yes, cancel",
     "Those that wait or run, of your own; a project's owners cancel all of them. A cancelled job can be retried.",
     "cancelled", NULL},
    {LAB_CHANGE_DELETE_BATCH, "Delete…", 1, 1, "Delete %s?", "Delete",
     "The jobs of a batch are deleted with it. The models that they trained stay; the output of predictions is "
     "deleted." NEVER_BACK, "deleted", NULL},
    {0},
};

static const lab_item_action user_actions[] = {
    DIALOG(LAB_CHANGE_PASSWORD, "Set password…", open_password),
    {LAB_CHANGE_DELETE_USER, "Delete…", 1, 1, "Delete %s?", "Delete",
     "Their tokens are deleted, too. Their projects, with all that is in them, become yours." NEVER_BACK, "deleted",
     NULL},
    {0},
};

static const lab_item_action token_actions[] = {
    {LAB_CHANGE_DELETE_TOKEN, "Delete…", 1, 1, "Delete %s?", "Delete",
     "Who signs in with it can do so no more." NEVER_BACK, "deleted", NULL},
    {0},
};

/* as `project use` and `project delete` (without --force: one that holds something stays, and the server says so) */
static const lab_item_action project_actions[] = {
    {LAB_CHANGE_USE, "Use", 0, 0, NULL, NULL, NULL, "the current project now", NULL},
    {LAB_CHANGE_DELETE, "Delete…", 1, 1, "Delete %s?", "Delete",
     "One that holds models or datasets stays: open it to delete it with all that is in it." NEVER_BACK, "deleted",
     NULL},
    {0},
};

static const lab_item_action no_actions[] = {{0}};

const lab_item_action *lab_item_actions(lab_item_kind kind) {
    static const lab_item_action *const all[LAB_ITEMS_COUNT] = {
        [LAB_ITEMS_MODELS] = model_actions, [LAB_ITEMS_DATASETS] = dataset_actions, [LAB_ITEMS_JOBS] = job_actions,
        [LAB_ITEMS_CURRENT] = current_actions, [LAB_ITEMS_VERSIONS] = version_actions,
        [LAB_ITEMS_QUEUE] = job_actions, [LAB_ITEMS_JOB] = job_actions,
        [LAB_ITEMS_BATCHES] = batch_actions, [LAB_ITEMS_USERS] = user_actions, [LAB_ITEMS_TOKENS] = token_actions,
        [LAB_ITEMS_KEPT] = no_actions, [LAB_ITEMS_PROJECTS] = project_actions,
    };
    return all[kind];
}

int lab_item_deletes(const lab_item_action *a) {
    return a->change == LAB_CHANGE_DELETE || a->change == LAB_CHANGE_DELETE_MODEL || a->change == LAB_CHANGE_DELETE_LATEST ||
           a->change == LAB_CHANGE_DELETE_DATASET || a->change == LAB_CHANGE_DELETE_JOB ||
           a->change == LAB_CHANGE_DELETE_BATCH || a->change == LAB_CHANGE_DELETE_USER ||
           a->change == LAB_CHANGE_DELETE_TOKEN;
}

nodis_node *lab_item_button(nodis_node *parent, const lab_item_action *a) {
    return lab_item_deletes(a) ? lab_danger_button(parent, a->text) : lab_quiet_button(parent, a->text);
}

/* ------------------------------------------------------- what may be done */

static int job_fits(const lab_job *j, lab_change_kind change) {
    int waits = lab_job_waits(j->state), has_ended = lab_job_has_ended(j->state);
    switch (change) {
    case LAB_CHANGE_CANCEL: return !has_ended && strcmp(j->state, "cancelling");
    case LAB_CHANGE_RETRY: return has_ended && strcmp(j->state, "succeeded");
    case LAB_CHANGE_PAUSE: return waits && !j->is_paused;
    case LAB_CHANGE_RESUME: return waits && j->is_paused;
    case LAB_CHANGE_MOVE: return waits;
    default: return has_ended;
    }
}

/* A batch is cancelled for the jobs in it that the user may cancel, and deleted once all have ended, when they are all
 * the user's to delete. */
static int batch_fits(const lab_status *s, const lab_batch *b, const char *role, int is_cancel) {
    size_t i;
    if (!is_cancel && (b->finished < b->jobs || !lab_may_change(s, role, b->owner))) return 0;
    for (i = 0; s->jobs && i < s->jobs->count; i++) {
        const lab_job *j = &s->jobs->all[i];
        if (strcmp(j->batch, b->id)) continue;
        if (!is_cancel && !lab_may_change(s, role, j->owner)) return 0;
        if (is_cancel && !lab_job_has_ended(j->state) && lab_may_steer(s, role, j->owner)) return 1;
    }
    return !is_cancel;
}

/* (the last one stays) */
static size_t count_admins(const lab_details *d) {
    size_t i, count = 0;
    for (i = 0; i < d->user_count; i++) count += d->users[i].is_admin != 0;
    return count;
}

/* the user may change the i-th model and all its versions */
static int may_change_all(const lab_status *s, const lab_details *d, size_t i) {
    size_t k;
    for (k = 0; k <= d->models[i].versions; k++)
        if (!lab_may_change(s, d->role, d->models[i + k].owner)) return 0;
    return 1;
}

int lab_item_fits(const lab_items *x, const lab_item_action *a, size_t i) {
    const lab_status *s = x->changer->app->status;
    const lab_details *d = lab_items_known(x);
    switch (a->change) {
    case LAB_CHANGE_COUNT: return 1; /* (who sees a model may download it) */
    case LAB_CHANGE_LOAD: return strcmp(s->loaded, d->models[i].name) != 0;
    case LAB_CHANGE_UNLOAD: return !strcmp(s->loaded, d->models[i].name);
    case LAB_CHANGE_COPY:
    case LAB_CHANGE_GROW: return lab_may_add(d->role);
    case LAB_CHANGE_DERIVE: return lab_may_add(d->role) && !strcmp(d->datasets[i].kind, "csv");
    case LAB_CHANGE_RENAME: return !strchr(d->models[i].name, '@') && may_change_all(s, d, i);
    case LAB_CHANGE_DELETE_MODEL: return may_change_all(s, d, i);
    case LAB_CHANGE_REINIT: return !strchr(d->models[i].name, '@') && lab_may_change(s, d->role, d->models[i].owner);
    case LAB_CHANGE_DELETE_LATEST: return d->models[i].versions && lab_may_change(s, d->role, d->models[i].owner);
    case LAB_CHANGE_CANCEL:
    case LAB_CHANGE_RETRY:
    case LAB_CHANGE_PAUSE:
    case LAB_CHANGE_RESUME:
    case LAB_CHANGE_MOVE:
        return lab_may_steer(s, lab_item_role(d, x->kind, i), d->jobs[i].owner) && job_fits(&d->jobs[i], a->change);
    case LAB_CHANGE_USE: return strcmp(d->projects[i].name, s->role_project) != 0;
    case LAB_CHANGE_DELETE: return lab_may_delete_project(s, d->projects[i].role, d->projects[i].name);
    case LAB_CHANGE_PASSWORD: return lab_may_set_password(s, d->users[i].name);
    case LAB_CHANGE_DELETE_USER: return s->is_admin && !(d->users[i].is_admin && count_admins(d) == 1);
    case LAB_CHANGE_DELETE_TOKEN: return s->is_admin || !strcmp(d->tokens[i].user, s->user);
    case LAB_CHANGE_CANCEL_BATCH:
    case LAB_CHANGE_DELETE_BATCH:
        return batch_fits(s, &d->batches[i], d->role, a->change == LAB_CHANGE_CANCEL_BATCH);
    default:
        return lab_may_change(s, lab_item_role(d, x->kind, i), lab_item_owner(d, x->kind, i)) &&
               (!lab_item_is_job(x->kind) || job_fits(&d->jobs[i], a->change));
    }
}

/* ------------------------------------------------------------ the changes */

void lab_item_forget(lab_items *x) {
    size_t i;
    for (i = 0; i < x->task_count; i++) {
        free(x->tasks[i].error);
        free(x->tasks[i].more);
    }
    free(x->tasks);
    x->tasks = NULL;
    x->task_count = x->ended = x->failed = 0;
}

static const char *word_for(const lab_items *x, size_t count) {
    return count == 1 ? x->table.kind->one : x->table.kind->many;
}

/* a text that grows; without memory it ends early */
typedef struct long_text {
    char *text;
    size_t length, room;
} long_text;

static void add_line(long_text *t, const char *a, const char *b, const char *c) {
    size_t needs = t->length + strlen(a) + strlen(b) + strlen(c) + 2;
    if (needs > t->room) {
        char *more = realloc(t->text, 2 * needs);
        if (!more) return;
        t->text = more;
        t->room = 2 * needs;
    }
    t->length += (size_t)snprintf(t->text + t->length, t->room - t->length, "%s%s%s\n", a, b, c);
}

static void say_failures(lab_items *x, const char *title) {
    long_text list = {0};
    char text[80];
    size_t i;
    snprintf(text, sizeof text, "Not %s:", x->doing->done);
    add_line(&list, text, "", "");
    for (i = 0; i < x->task_count; i++)
        if (x->tasks[i].error) add_line(&list, x->tasks[i].name, ": ", x->tasks[i].error);
    if (list.text) list.text[list.length - 1] = '\0';
    lab_check(nodis_window_alert(x->changer->app->win, title, list.text ? list.text : text, "Close", NULL, NULL));
    free(list.text);
}

/* All have been tried, and the status after them has come. Those that failed stay selected. */
static void finish(lab_items *x) {
    size_t done = x->task_count - x->failed, i;
    int is_one = x->task_count == 1;
    char *text = NULL, some[32], all[32]; /* (whole) */
    lab_format_count((long long)done, some, sizeof some);
    lab_format_count((long long)x->task_count, all, sizeof all);
    if (is_one) lab_say(&text, "%s is %s%s", x->tasks[0].name, x->doing->done, x->freed);
    else if (!x->failed) lab_say(&text, "%s %s are %s%s", all, word_for(x, done), x->doing->done, x->freed);
    else lab_say(&text, "%s of %s %s are %s%s", some, all, word_for(x, 2), x->doing->done, x->freed);
    if (!text && lab_say(&text, "%s", "")) text = NULL;
    lab_detach(x->busy);
    if (lab_changer_end(x->changer, is_one ? x->tasks[0].error : x->failed ? lab_or_none(text) : NULL, lab_or_none(text))) {
        for (i = 0; i < x->task_count; i++)
            if (!x->tasks[i].error) lab_names_set(&x->table.selected, x->tasks[i].name, 0);
        lab_items_show(x);
        if (x->gone && !x->failed && x->doing->change == LAB_CHANGE_DELETE_JOB) x->gone(x->changer->page, lab_or_none(text));
    }
    if (x->failed && !is_one) say_failures(x, lab_or_none(text));
    free(text);
}

static void on_done(const char *error, void *user) {
    lab_items *x = user;
    lab_item_task *task = &x->tasks[x->ended++];
    if (error) {
        size_t bytes = strlen(error) + 1;
        task->error = malloc(bytes);
        if (task->error) memcpy(task->error, error, bytes);
        x->failed++;
    }
    if (x->ended == x->task_count) finish(x);
}

/* A delete has ended (round 5e: all names in one command, as the neuromz program takes them): those it took are done;
 * when it failed, the others are not, for the reason it gave. */
static void on_deleted(void *user, const char *error, const lab_deletion *d) {
    lab_items *x = user;
    size_t i;
    lab_deleting_freed(d, x->freed, sizeof x->freed);
    x->ended = x->task_count;
    x->failed = 0;
    for (i = 0; error && i < x->task_count; i++) {
        if (lab_deleting_took(d, x->tasks[i].name)) continue;
        lab_copy_text(&x->tasks[i].error, error); /* (without memory: it counts as not done all the same) */
        x->failed++;
    }
    if (x->failed > 1 && x->failed == x->task_count) { /* nothing went: why, once */
        lab_detach(x->busy);
        if (lab_changer_end(x->changer, error, "")) lab_items_show(x);
        return;
    }
    finish(x);
}

/* where it was asked for, too: what goes on (the same as the bar's) */
static void show_busy(void *user) {
    lab_items *x = user;
    lab_str(x->busy, "text", lab_or_none(x->deleting.working));
    if (x->with_selected && nodis_node_parent(x->table.tools)) lab_attach(x->table.tools, x->busy);
}

/* The server lists what goes and what that frees first; then Lab asks, with that list. */
static void preview(lab_items *x) {
    lab_text names = {0};
    char *what = NULL, count[32]; /* (whole) */
    size_t i;
    int is_latest = x->doing->change == LAB_CHANGE_DELETE_LATEST;
    for (i = 0; i < x->task_count; i++) lab_text_say(&names, "%s%s", i ? "\n" : "", x->tasks[i].name);
    lab_format_count((long long)x->task_count, count, sizeof count);
    if (x->task_count == 1)
        lab_say(&what, "%sthe %s %s", is_latest ? "the latest state of " : "",
                strchr(x->tasks[0].name, '@') ? "saved version" : word_for(x, 1), x->tasks[0].name);
    else lab_say(&what, "%s%s %s", is_latest ? "the latest state of " : "", count, word_for(x, x->task_count));
    x->freed[0] = '\0';
    if (names.is_broken || !what) lab_changer_say(x->changer, "Out of memory", nodis_window_theme(x->changer->app->win)->danger_text);
    else {
        lab_deleting_start(&x->deleting, x->changer, x->doing->change, lab_text_of(&names), x->project, what, on_deleted, x);
        x->deleting.starts = show_busy;
        if (x->task_count == 1) lab_say(&x->deleting.working, "Working on %s…", x->tasks[0].name);
        else lab_say(&x->deleting.working, "Working on %s %s…", count, word_for(x, x->task_count));
    }
    lab_text_free(&names);
    free(what);
}

static void run(void *user) {
    lab_items *x = user;
    lab_change *all = calloc(x->task_count, sizeof *all);
    char *text = NULL, count[32]; /* (whole) */
    size_t i;
    if (!all) return;
    for (i = 0; i < x->task_count; i++) {
        all[i].kind = x->doing->change;
        all[i].name = x->tasks[i].name;
        all[i].project = x->project;
    }
    lab_format_count((long long)x->task_count, count, sizeof count);
    if (x->task_count == 1) lab_say(&text, "Working on %s…", x->tasks[0].name);
    else lab_say(&text, "Working on %s %s…", count, word_for(x, x->task_count));
    lab_str(x->busy, "text", lab_or_none(text));
    if (x->with_selected && nodis_node_parent(x->table.tools)) lab_attach(x->table.tools, x->busy); /* (where it was asked) */
    lab_changer_start(x->changer, lab_or_none(text), all, x->task_count, on_done, x);
    free(all);
    free(text);
}

/* -------------------------------------------------- with what, and is it meant */

/* the i-th item is a version whose model is selected, too: that takes it along */
static int goes_with_its_model(const lab_items *x, const lab_details *d, const lab_item_action *a, size_t i) {
    if (a->change != LAB_CHANGE_DELETE_MODEL || x->kind == LAB_ITEMS_VERSIONS || !d->models[i].is_version) return 0;
    while (d->models[i].is_version) i--;
    return lab_names_has(&x->table.selected, d->models[i].name);
}

/* what the question says of the i-th item, after its name */
/* (whole, to free; NULL: nothing, or no memory) */
static char *describe(const lab_details *d, lab_item_kind kind, lab_change_kind change, size_t i) {
    size_t versions = change == LAB_CHANGE_DELETE_MODEL ? d->models[i].versions : 0;
    char *out = NULL;
    if (versions) lab_say(&out, "  (with %zu saved version%s)", versions, versions == 1 ? "" : "s");
    else if (lab_item_is_job(kind)) lab_say(&out, "  (%s, %s, %s)", d->jobs[i].type, d->jobs[i].model, d->jobs[i].state);
    else if (kind == LAB_ITEMS_BATCHES)
        lab_say(&out, "  (%s%s%lld job%s, %s)", lab_or_none(d->batches[i].label),
                lab_or_none(d->batches[i].label)[0] ? ", " : "", d->batches[i].jobs, d->batches[i].jobs == 1 ? "" : "s",
                d->batches[i].state);
    return out;
}

/* What it is done with: the oldest job or batch first, and the others as in the project's list. */
static void choose(lab_items *x, const lab_item_action *a, int with_selected) {
    const lab_details *d = lab_items_known(x);
    const lab_names *selected = &x->table.selected;
    size_t count = lab_item_count(d, x->kind), room = with_selected ? selected->count : 1, k;
    lab_item_forget(x);
    x->doing = a;
    x->tasks = calloc(room + 1, sizeof *x->tasks);
    for (k = 0; x->tasks && k < count && x->task_count < room; k++) {
        size_t i = lab_item_is_job(x->kind) || x->kind == LAB_ITEMS_BATCHES ? count - 1 - k : k;
        const char *name = lab_item_name(d, x->kind, i);
        if (with_selected ? !lab_names_has(selected, name) : strcmp(name, x->name) != 0) continue;
        if (with_selected && goes_with_its_model(x, d, a, i)) continue;
        snprintf(x->tasks[x->task_count].name, LAB_ITEM_NAME, "%s", name);
        x->tasks[x->task_count].more = describe(d, x->kind, a->change, i);
        x->task_count++;
    }
}

/* One question for all of them, with the name of each. */
static void ask(lab_items *x) {
    long_text list = {0};
    char *what = NULL, *title = NULL, count[32]; /* (whole) */
    size_t i;
    lab_format_count((long long)x->task_count, count, sizeof count);
    if (x->task_count == 1)
        lab_say(&what, "the %s %s", strchr(x->tasks[0].name, '@') ? "saved version" : word_for(x, 1), x->tasks[0].name);
    else lab_say(&what, "%s %s", count, word_for(x, x->task_count));
    if (what) lab_say(&title, "%.*s%s%s", (int)strcspn(x->doing->question, "%"), x->doing->question, what,
                      strchr(x->doing->question, '%') + 2);
    free(what);
    if (!title) return;
    add_line(&list, x->doing->note, "\n", "");
    for (i = 0; i < x->task_count; i++) add_line(&list, x->tasks[i].name, lab_or_none(x->tasks[i].more), "");
    if (!list.text) {
        free(title);
        return;
    }
    list.text[list.length - 1] = '\0';
    lab_changer_ask(x->changer, title, list.text, x->doing->yes,
                    x->doing->change == LAB_CHANGE_CANCEL || x->doing->change == LAB_CHANGE_CANCEL_BATCH ? "No" : NULL,
                    lab_item_deletes(x->doing) ? NODIS_CONFIRM_DANGER : 0,
                    run, x);
    free(list.text);
    free(title);
}

static void open_password(lab_items *x, size_t i) {
    x->open_password(x->changer->page, lab_items_known(x)->users[i].name);
}

/* ----------------------------------------------- a job's place in the queue */

static int check_move(lab_form *f, char **why) {
    const lab_items *x = f->user;
    const char *before = lab_form_value(f, 0);
    if (!strcmp(before, x->name)) lab_say(why, "It cannot start before itself");
    return !*before || !strcmp(before, x->name) ? -1 : 0;
}

static void on_moved(const char *error, void *user) {
    lab_form *f = user;
    lab_items *x = f->user;
    char *text = NULL; /* (whole) */
    lab_say(&text, "%s starts before %s", x->name, lab_form_value(f, 0));
    if (!error) lab_changer_end(x->changer, NULL, lab_or_none(text));
    free(text);
    lab_form_end(f, error);
}

static void move(lab_form *f) {
    const lab_items *x = f->user;
    lab_change c = {LAB_CHANGE_MOVE, NULL, NULL, NULL, 0, 0, NULL};
    c.name = x->name;
    c.other = lab_form_value(f, 0);
    lab_backend_change(f->app->backend, &c, on_moved, f);
}

static void open_move(lab_items *x, size_t i) {
    static const lab_form_kind kind = {"Start before another job", "Move", "Moving…", check_move, move, NULL};
    lab_form *f = &x->changer->app->form;
    char *text = NULL; /* (whole) */
    (void)i;
    lab_say(&text, "%s takes its place in the queue before this one, which waits too:", x->name);
    lab_form_begin(f, x->changer->app, &kind, x);
    lab_form_say(f, lab_or_none(text));
    free(text);
    lab_form_input(f, "Job, as j12", "");
    lab_form_show(f);
}

/* ------------------------------------------------------- the other dialogs */

static void on_form_done(void *user, const char *text) { lab_changer_end(user, NULL, text); }

static void open_form(lab_items *x, size_t i, lab_model_action a) {
    const lab_details *d = lab_items_known(x);
    const lab_stored *model = &d->models[i];
    lab_model_target *m = &x->model;
    m->app = x->changer->app;
    lab_held_set(&m->project, x->project);
    lab_held_set(&m->name, x->name);
    m->may_change = !strchr(x->name, '@') && lab_may_change(m->app->status, d->role, model->owner);
    m->goes_when_loaded = model->goes_when_loaded;
    m->done = on_form_done;
    m->user = x->changer;
    lab_model_form_open(m, a);
}

static void open_copy(lab_items *x, size_t i) { open_form(x, i, LAB_MODEL_COPY); }
static void open_grow(lab_items *x, size_t i) { open_form(x, i, LAB_MODEL_GROW); }
static void open_rename(lab_items *x, size_t i) { open_form(x, i, LAB_MODEL_RENAME); }
static void open_reinit(lab_items *x, size_t i) { open_form(x, i, LAB_MODEL_REINIT); }
static void open_download(lab_items *x, size_t i) { open_form(x, i, LAB_MODEL_DOWNLOAD); }

static void open_derive(lab_items *x, size_t i) {
    (void)i;
    lab_dataset_derive(x);
}

/* ------------------------------------------------------------ what to do */

void lab_item_do(lab_items *x, const lab_item_action *a, int with_selected) {
    const lab_details *d = lab_items_known(x);
    size_t i;
    if (!d) return;
    snprintf(x->project, sizeof x->project, "%s", d->name);
    x->with_selected = with_selected;
    if (a->open) {
        i = lab_table_find(&x->table, x->name);
        if (i < x->table.count) a->open(x, i); /* (else it is gone meanwhile) */
        return;
    }
    choose(x, a, with_selected);
    if (!x->task_count) return;
    x->freed[0] = '\0';
    if (lab_change_deletes(a->change)) preview(x);
    else if (a->asks || x->task_count > 1) ask(x);
    else run(x);
}
