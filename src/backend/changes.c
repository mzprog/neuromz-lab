/* changes.c — what is changed, on a server or in a model's file on this computer: each change is the neuromz program's
 * command for it, run by the command layer, which checks it, asks the server and says what went wrong. */
#include "changes.h"

#include "deletion.h"
#include "platform.h"
#include "trainer.h"

#include <SDL3/SDL_filesystem.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the words of a command: as many as it has (round 5e: the names of a delete, any number of them) */
typedef struct words {
    const char **at;
    int n, room;
    int is_broken;       /* there was no memory for all of them */
    char numbers[4][32]; /* (for those that are numbers) */
    int numbered;
    char *names;         /* the names of a delete, each ended in place of its line's end */
} words;

static void add(words *w, const char *word) {
    if (w->n == w->room) {
        int room = w->room ? 2 * w->room : 32;
        const char **more = realloc(w->at, (size_t)room * sizeof *more);
        if (!more) {
            w->is_broken = 1;
            return;
        }
        w->at = more;
        w->room = room;
    }
    w->at[w->n++] = word ? word : "";
}

static void words_free(words *w) {
    free(w->at);
    free(w->names);
}

static void add_number(words *w, long long number, const char *unit) {
    char *at = w->numbers[w->numbered++ % 4];
    snprintf(at, sizeof w->numbers[0], "%lld%s", number, unit);
    add(w, at);
}

/* an option and its value, when the value is not "" */
static void add_if(words *w, const char *option, const char *value) {
    if (!value || !value[0]) return;
    add(w, option);
    add(w, value);
}

/* the names of a delete, one in each line, and then what it is: a preview, or the delete itself without a question
 * (Lab asked in its own dialog: the command layer asks nobody) */
static void add_names(words *w, const lab_change *c) {
    char *at;
    if (c->kind != LAB_CHANGE_TRUNCATE) {
        if (!lab_copy_text(&w->names, c->name)) {
            w->is_broken = 1;
            return;
        }
        for (at = w->names; *at;) {
            size_t n = strcspn(at, "\n");
            int is_last = !at[n];
            at[n] = '\0';
            if (n) add(w, at);
            at += n + !is_last;
        }
    }
    add(w, c->flag ? "--dry-run" : "--yes");
}

/* the ids of a remove, as they were typed: with spaces or commas between them (each ended in place) */
static void add_ids(words *w, const char *ids) {
    char *at;
    free(w->names);
    w->names = NULL;
    if (!lab_copy_text(&w->names, ids)) {
        w->is_broken = 1;
        return;
    }
    for (at = w->names; *at;) {
        size_t n = strcspn(at, " ,\t\n");
        int is_last = !at[n];
        at[n] = '\0';
        if (n) add(w, at);
        at += n + !is_last;
    }
}

int lab_change_deletes(lab_change_kind kind) {
    return kind == LAB_CHANGE_DELETE_MODEL || kind == LAB_CHANGE_DELETE_LATEST || kind == LAB_CHANGE_DELETE_DATASET ||
           kind == LAB_CHANGE_DELETE_DATA || kind == LAB_CHANGE_TRUNCATE || kind == LAB_CHANGE_DELETE_COLLECTION;
}

int lab_change_is_of_collection(lab_change_kind kind) {
    return kind >= LAB_CHANGE_CREATE_COLLECTION && kind <= LAB_CHANGE_DELETE_COLLECTION;
}

int lab_change_is_of_file(lab_change_kind kind) {
    return kind == LAB_CHANGE_COPY || kind == LAB_CHANGE_GROW || kind == LAB_CHANGE_REINIT || kind == LAB_CHANGE_SET;
}

/* which change is in a project: its model, its dataset or its batch */
static int is_in_project(lab_change_kind kind) {
    return (kind >= LAB_CHANGE_LOAD && kind <= LAB_CHANGE_DERIVE && kind != LAB_CHANGE_UNLOAD) || /* (the deletes too) */
           kind == LAB_CHANGE_CREATE_BATCH || kind == LAB_CHANGE_PRUNE || lab_change_is_of_collection(kind);
}

/* the command of a change on a server; *model: the one it acts on with -m */
static void server_words(const lab_change *c, words *w, const char **model) {
    *model = "";
    switch (c->kind) {
    case LAB_CHANGE_CREATE: add(w, "project"), add(w, "create"), add(w, c->name), add_if(w, "--owner", c->value); break;
    case LAB_CHANGE_USE: add(w, "project"), add(w, "use"), add(w, c->name[0] ? c->name : "-"); break;
    case LAB_CHANGE_DELETE:
        add(w, "project"), add(w, "delete"), add(w, c->name);
        if (c->flag) add(w, "--force");
        break;
    case LAB_CHANGE_DESCRIBE:
        add(w, "project"), add(w, "set"), add(w, c->name), add(w, "--description"), add(w, c->value);
        break;
    case LAB_CHANGE_GRANT: add(w, "grant"), add(w, c->other), add(w, c->value), add_if(w, "--project", c->name); break;
    case LAB_CHANGE_REVOKE: add(w, "revoke"), add(w, c->other), add_if(w, "--project", c->name); break;
    case LAB_CHANGE_LIMIT:
    case LAB_CHANGE_USER_LIMIT:
        add(w, "settings"), add(w, "set"), add(w, c->other), add(w, c->value);
        add_if(w, c->kind == LAB_CHANGE_LIMIT ? "--project" : "--user", c->name);
        break;
    case LAB_CHANGE_LOAD: add(w, "load"), add(w, c->name); break;
    case LAB_CHANGE_COPY:
        add(w, "models"), add(w, "copy"), add(w, c->name), add(w, c->other);
        if (c->flag) add(w, "--overwrite");
        break;
    case LAB_CHANGE_RENAME: add(w, "models"), add(w, "rename"), add(w, c->name), add(w, c->other); break;
    case LAB_CHANGE_GROW:
        add(w, "models"), add(w, "grow"), add(w, c->name), add(w, "--add"), add_number(w, c->number, "");
        add_if(w, "--as", c->other);
        break;
    case LAB_CHANGE_REINIT:
        *model = c->name;
        add(w, "reinit");
        if (c->number >= 0) add_number(w, c->number, "");
        break;
    case LAB_CHANGE_SET: *model = c->name, add(w, "set"), add(w, c->other), add(w, c->value); break;
    case LAB_CHANGE_DELETE_MODEL: add(w, "models"), add(w, "delete"), add_names(w, c); break;
    case LAB_CHANGE_DELETE_LATEST: add(w, "models"), add(w, "delete"), add(w, "--latest"), add_names(w, c); break;
    case LAB_CHANGE_DELETE_DATASET: add(w, "datasets"), add(w, "delete"), add_names(w, c); break;
    case LAB_CHANGE_DELETE_DATA: add(w, "datasets"), add(w, "delete"), add(w, "-m"), add_names(w, c); break;
    case LAB_CHANGE_TRUNCATE: add(w, "datasets"), add(w, "truncate"), add_names(w, c); break;
    case LAB_CHANGE_DERIVE:
        add(w, "datasets"), add(w, "derive"), add(w, c->other), add(w, "--from"), add(w, c->name);
        add(w, "--columns-file"), add(w, c->value);
        break;
    case LAB_CHANGE_CANCEL: add(w, "jobs"), add(w, "cancel"), add(w, c->name); break;
    case LAB_CHANGE_RETRY: add(w, "jobs"), add(w, "retry"), add(w, c->name); break;
    case LAB_CHANGE_DELETE_JOB: add(w, "jobs"), add(w, "delete"), add(w, c->name); break;
    case LAB_CHANGE_PAUSE: add(w, "jobs"), add(w, "pause"), add(w, c->name); break;
    case LAB_CHANGE_RESUME: add(w, "jobs"), add(w, "resume"), add(w, c->name); break;
    case LAB_CHANGE_MOVE:
        add(w, "jobs"), add(w, "move"), add(w, c->name);
        if (c->other[0]) add(w, "--before"), add(w, c->other);
        else add(w, "--first");
        break;
    case LAB_CHANGE_PRUNE:
        add(w, "jobs"), add(w, "prune");
        add_if(w, "--tag", c->name), add_if(w, "--model", c->other), add_if(w, "--state", c->value);
        if (c->number > 0) add(w, "--older-than"), add_number(w, c->number, "s");
        if (c->flag) add(w, "--dry-run");
        if (c->project && !strcmp(c->project, LAB_ALL_PROJECTS)) add(w, "--all-projects");
        break;
    case LAB_CHANGE_CREATE_BATCH:
        add(w, "batch"), add(w, "create");
        if (c->name[0]) add(w, c->name);
        if (c->number > 0) add(w, "--jobs"), add_number(w, c->number, "");
        break;
    case LAB_CHANGE_CANCEL_BATCH: add(w, "batch"), add(w, "cancel"), add(w, c->name); break;
    case LAB_CHANGE_DELETE_BATCH: add(w, "batch"), add(w, "delete"), add(w, c->name); break;
    case LAB_CHANGE_PAUSE_BATCH: add(w, "batch"), add(w, "pause"), add(w, c->name); break;
    case LAB_CHANGE_RESUME_BATCH: add(w, "batch"), add(w, "resume"), add(w, c->name); break;
    case LAB_CHANGE_CREATE_USER:
        add(w, "user"), add(w, "create"), add(w, c->name);
        if (c->flag) add(w, "--admin");
        add(w, c->value[0] ? "--password-stdin" : "--no-password");
        break;
    case LAB_CHANGE_PASSWORD:
        add(w, "user"), add(w, "passwd");
        if (c->name[0]) add(w, c->name);
        add(w, "--password-stdin");
        break;
    case LAB_CHANGE_DELETE_USER: add(w, "user"), add(w, "delete"), add(w, c->name); break;
    case LAB_CHANGE_CREATE_TOKEN:
        add(w, "token"), add(w, "create"), add(w, c->name), add_if(w, "--user", c->other);
        add_if(w, "--scope", c->value);
        if (c->number > 0) add(w, "--expires-hours"), add_number(w, c->number, "");
        break;
    case LAB_CHANGE_DELETE_TOKEN: {
        const char *name = strchr(c->name, '/');
        add(w, "token"), add(w, "delete"), add(w, name ? name + 1 : c->name);
        if (name) { /* (USER/NAME: the user's part, in its own buffer) */
            char *user = w->numbers[w->numbered++ % 4];
            snprintf(user, sizeof w->numbers[0], "%.*s", (int)(name - c->name), c->name);
            add(w, "--user"), add(w, user);
        }
        break;
    }
    case LAB_CHANGE_RELEASE: add(w, "release"); break;
    case LAB_CHANGE_CREATE_COLLECTION:
        *model = c->other;
        add(w, "collections"), add(w, "create"), add(w, c->name);
        break;
    case LAB_CHANGE_ADD_TEXT: add(w, "collections"), add(w, "add"), add(w, c->name), add(w, c->value); break;
    case LAB_CHANGE_REMOVE_ITEMS:
        add(w, "collections"), add(w, "remove"), add(w, c->name);
        if (c->value[0]) add_ids(w, c->value);
        else add(w, "--source"), add(w, c->other);
        break;
    case LAB_CHANGE_DELETE_COLLECTION: add(w, "collections"), add(w, "delete"), add_names(w, c); break;
    default: break;
    }
}

/* The same on this computer: the model is the file c->name in the folder c->project. -1 = out->error says why it is
 * not made. */
static int file_words(const lab_change *c, words *w, const char **model, const char **save, char **paths,
                      lab_changed *out) {
    char *path = paths[0] = lab_trainer_find(c->project, c->name), *new_path;
    new_path = paths[1] = c->other[0] ? lab_platform_resolve(c->other, c->project) : NULL;
    if (!path || (c->other[0] && !new_path)) {
        lab_say(&out->error, "Out of memory");
        return -1;
    }
    if (!new_path) new_path = "";
    *model = "";
    *save = NULL;
    if (c->kind == LAB_CHANGE_COPY && c->number) { /* (a copy without the optimizer's state) */
        if (!c->flag && SDL_GetPathInfo(new_path, NULL)) {
            lab_say(&out->error, "%s exists (--overwrite replaces it)", new_path);
            return -1;
        }
        *model = path, add(w, "save"), add(w, new_path), add(w, "--no-optimizer");
    } else if (c->kind == LAB_CHANGE_COPY) {
        add(w, "models"), add(w, "copy"), add(w, path), add(w, new_path);
        if (c->flag) add(w, "--overwrite");
    } else if (c->kind == LAB_CHANGE_GROW) {
        add(w, "models"), add(w, "grow"), add(w, path), add(w, "--add"), add_number(w, c->number, "");
        if (c->other[0]) add(w, "--as"), add(w, new_path);
    } else if (c->kind == LAB_CHANGE_REINIT) {
        *model = path, *save = path, add(w, "reinit");
        if (c->number >= 0) add_number(w, c->number, "");
    } else {
        *model = path, *save = path, add(w, "set"), add(w, c->other), add(w, c->value);
    }
    return 0;
}

/* the token that `token create` printed, once */
static void find_token(const lab_layer_ran *r, char *out, size_t n) {
    const char *at = strstr(lab_text_of(&r->out), "nmz_");
    size_t k = at ? 4 + strspn(at + 4, "0123456789abcdef") : 0;
    *out = '\0';
    if (at && k > 4 && k < n) snprintf(out, n, "%.*s", (int)k, at);
}

static void take_result(const lab_change *c, const lab_layer_ran *r, lab_changed *out) {
    if (c->kind == LAB_CHANGE_PRUNE) {
        const json *p = json_get(r->step, "pruned");
        out->pruned.jobs = json_get(p, "deleted") ? json_get(p, "deleted")->count : 0;
        out->pruned.batches = json_get(p, "batches") ? json_get(p, "batches")->count : 0;
        out->pruned.followed = strtoll(json_text(json_get(p, "followed")), NULL, 10);
    }
    if (c->kind == LAB_CHANGE_CREATE_BATCH) snprintf(out->made, sizeof out->made, "%s", lab_layer_text(r, "batch"));
    if (c->kind == LAB_CHANGE_CREATE_TOKEN) find_token(r, out->secret, sizeof out->secret);
    if (c->kind == LAB_CHANGE_RELEASE) {
        out->released.freed_mb = strtod(lab_layer_text(r, "freed_mb"), NULL);
        out->released.held_mb = strtod(lab_layer_text(r, "held_mb"), NULL);
        out->released.has_ended = json_get(r->step, "context_released") &&
                                  json_get(r->step, "context_released")->kind == 't';
    }
}

int lab_change_run(const lab_login *l, const char *project, int is_local, const lab_change *c, lab_changed *out) {
    words w;
    lab_layer_ran r;
    lab_layer_calls calls;
    const char *model = "", *in = "", *save = NULL;
    char *paths[2] = {NULL, NULL}; /* the model's file, and the new one: whole */
    int failed;
    memset(out, 0, sizeof *out);
    memset(&w, 0, sizeof w);
    memset(&calls, 0, sizeof calls);
    if (is_local && lab_change_is_of_file(c->kind)) {
        if (file_words(c, &w, &model, &save, paths, out)) {
            free(paths[0]);
            free(paths[1]);
            words_free(&w);
            return -1;
        }
    } else {
        server_words(c, &w, &model);
        if (is_in_project(c->kind) && !(c->project && !strcmp(c->project, LAB_ALL_PROJECTS)) && !is_local)
            in = c->project && c->project[0] ? c->project : project;
    }
    if (w.is_broken) {
        lab_say(&out->error, "Out of memory");
        free(paths[0]);
        free(paths[1]);
        words_free(&w);
        return -1;
    }
    if (c->kind == LAB_CHANGE_CREATE_USER || c->kind == LAB_CHANGE_PASSWORD) calls.secret = c->value;
    failed = lab_layer_run_saving(l, in, model, save, w.n, w.at, &calls, &r);
    if (!failed && c->kind == LAB_CHANGE_CANCEL && !strcmp(lab_layer_text(&r, "cancelled"), "0")) {
        /* it had ended: the program says so ("Job j1 has already succeeded") and counts it as not cancelled */
        const char *said = lab_text_of(&r.out);
        r.error.n = 0;
        lab_text_add(&r.error, said, strcspn(said, "\n"));
        failed = -1;
    }
    if (!failed) take_result(c, &r, out);
    else lab_say(&out->error, "%s", lab_text_of(&r.error));
    if (lab_change_deletes(c->kind)) /* (also when it failed: what it listed, and what it deleted before that) */
        lab_deletion_read(r.step, c->kind, c->flag, &out->deletion);
    out->reached = r.reached;
    lab_layer_ran_free(&r);
    free(paths[0]);
    free(paths[1]);
    words_free(&w);
    return failed ? -1 : 0;
}
