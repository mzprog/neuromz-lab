/* collections.c — (round 6d) the collections of a project, or of a folder on this computer: their table, what can be
 * done with each, and the search. What the program or a server says is shown as it was written. */
#include "collections.h"

#include "app.h"
#include "backend/jsonread.h"
#include "backend/name.h"
#include "backend/rights.h"
#include "backend/text.h"
#include "card.h"
#include "format.h"
#include "results.h"
#include "ui.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DETAILS_WIDTH 480
#define HIT_WIDTH 560
#define K_WIDTH 90
#define HITS_SEEN 10 /* the rows of the results shown at once: the rest scroll */

static const nodis_theme *theme_of(const lab_colls *x) { return nodis_window_theme(x->app->win); }

static void say(lab_colls *x, const char *text, int is_error) {
    const nodis_theme *t = theme_of(x);
    lab_changer_say(x->changer, text, is_error ? t->danger_text : t->text_muted);
}

static const lab_status *status_of(const lab_colls *x) { return x->app->status; }

/* ------------------------------------------------------------- the rights */

int lab_colls_may(const lab_status *s, const char *role) {
    return s && (s->local || (s->can.collections && lab_may_read(role)));
}

static int may_add(const lab_colls *x) { return x->is_local || lab_may_add(x->role); }

static int may_delete(const lab_colls *x, const lab_coll *c) {
    const lab_status *s = status_of(x);
    return x->is_local || (s && (s->is_admin || lab_may_change(s, x->role, c->owner)));
}

/* --------------------------------------------------------------- the list */

static long long number_of(const json *j, long long none) {
    return j && j->kind == '0' ? strtoll(j->text, NULL, 10) : none;
}

static char *copy_of(const char *text) {
    char *out = NULL;
    return lab_copy_text(&out, text) ? out : NULL;
}

void lab_colls_free_all(lab_coll *all, size_t count) {
    size_t i;
    for (i = 0; all && i < count; i++) {
        free(all[i].name);
        free(all[i].model);
        free(all[i].owner);
        free(all[i].file);
    }
    free(all);
}

int lab_colls_read(const json *step, lab_coll **out, size_t *count) {
    const json *list = json_get(step, "collections");
    size_t n = list && list->kind == '[' ? list->count : 0, i;
    lab_coll *all = calloc(n ? n : 1, sizeof *all);
    *out = NULL;
    *count = 0;
    if (!all) return -1;
    for (i = 0; i < n; i++) {
        const json *c = list->items[i], *indexed = json_get(c, "indexed");
        lab_coll *k = &all[i];
        k->name = copy_of(json_text(json_get(c, "name")));
        k->model = copy_of(json_text(json_get(c, "model")));
        k->owner = copy_of(json_text(json_get(c, "owner")));
        k->file = copy_of(json_text(json_get(c, "file")));
        k->model_version = number_of(json_get(c, "model_version"), 0);
        k->model_now = number_of(json_get(c, "model_now"), 0);
        k->dim = number_of(json_get(c, "dim"), 0);
        k->items = number_of(json_get(c, "items"), 0);
        k->removed = number_of(json_get(c, "removed"), 0);
        k->size = number_of(json_get(c, "size"), 0);
        k->index_size = number_of(json_get(c, "index_size"), 0);
        k->sources = number_of(json_get(c, "sources"), 0);
        k->created = number_of(json_get(c, "created"), 0);
        k->changed = number_of(json_get(c, "changed"), 0);
        k->indexed = indexed && indexed->kind == 't';
        if (!k->name || !k->model || !k->owner || !k->file) {
            lab_colls_free_all(all, n);
            return -1;
        }
    }
    *out = all;
    *count = n;
    return 0;
}

const char *lab_coll_word(const lab_coll *c, int is_local) { return is_local && c->file[0] ? c->file : c->name; }

void lab_coll_model_name(const lab_coll *c, char *out, size_t n) {
    const char *base = strrchr(c->model, '/');
    size_t len;
#ifdef _WIN32
    if (strrchr(c->model, '\\') && (!base || strrchr(c->model, '\\') > base)) base = strrchr(c->model, '\\');
#endif
    base = base ? base + 1 : c->model;
    len = strlen(base);
    if (len > 4 && !strcmp(base + len - 4, ".nmz")) len -= 4;
    snprintf(out, n, "%.*s", (int)len, base);
}

int lab_coll_is_of(const lab_coll *c, const char *model) {
    char name[LAB_NAME_SIZE];
    size_t len = strcspn(model, "@"); /* (a version is of its model) */
    lab_coll_model_name(c, name, sizeof name);
    return strlen(name) == len && !strncmp(name, model, len);
}

const char *const *lab_colls_list_words(int is_local, const char *folder, int *count) {
    static const char *words[3] = {"collections", "list", NULL};
    words[2] = lab_or_none(folder);
    *count = is_local ? 3 : 2;
    return words;
}

static void ask(lab_colls *x, const char *const *words, int count, lab_answer_fn fn) {
    lab_question q = {0};
    q.words = words;
    q.count = count;
    q.project = x->project;
    q.folder = lab_or_none(x->folder);
    q.is_local = x->is_local;
    lab_backend_ask(x->app->backend, &q, fn, x);
}

static const lab_coll *coll_named(const lab_colls *x, const char *name) {
    size_t i;
    for (i = 0; i < x->count; i++)
        if (!strcmp(x->all[i].name, name)) return &x->all[i];
    return NULL;
}

/* the search's choice of the collections: the one chosen stays, while it is there */
static void show_choice(lab_colls *x) {
    const char *now = "";
    char *was = NULL;
    size_t i;
    nodis_node_get_string(x->which, "value", &now);
    lab_copy_text(&was, now);
    lab_clear(x->which);
    for (i = 0; i < x->count; i++) lab_str(lab_node(x->which, "option"), "text", x->all[i].name);
    lab_str(x->which, "value", was && coll_named(x, was) ? was : x->count ? x->all[0].name : "");
    free(was);
    lab_place(x->body, x->finder, NULL, x->count > 0);
}

/* the folder as it is shown: without a last "/." (the folder "." of a path) */
static size_t folder_length(const char *folder) {
    size_t n = strlen(folder);
    while (n > 2 && folder[n - 1] == '.' && (folder[n - 2] == '/' || folder[n - 2] == '\\')) n -= 2;
    return n;
}

static void show_list(lab_colls *x) {
    char text[200 + LAB_NAME_SIZE];
    if (x->is_known && !x->error) lab_table_title(x->tab, "Collections", x->count);
    else lab_str(x->tab, "title", "Collections");
    if (x->error) lab_str(x->about, "text", x->error); /* (the server's words, whole) */
    else if (!x->is_known) lab_str(x->about, "text", "Reading the collections…");
    else {
        if (x->is_local)
            snprintf(text, sizeof text, "The collections in %.*s", (int)folder_length(lab_or_none(x->folder)),
                     lab_or_none(x->folder));
        else snprintf(text, sizeof text, "The collections of the project %s", x->project);
        lab_str(x->about, "text", text);
    }
    lab_color(x->about, "color", x->error ? theme_of(x)->danger_text : theme_of(x)->text_muted);
    lab_place(x->body, x->table.view, x->finder, x->is_known && !x->error);
    lab_table_show(&x->table, x->is_known && !x->error ? x->count : 0);
    show_choice(x);
}

/* (round 6d) The project's usage says the collections' part as the last check found it: when the list, read after it,
 * has other sizes (one was added or removed meanwhile, here or by another program), the usage is asked again, once
 * for these sizes. */
static void check_usage(lab_colls *x) {
    const lab_details *d = x->is_local || !x->changer->known ? NULL : x->changer->known(x->changer->page);
    long long sum = 0;
    size_t i;
    if (!d || strcmp(d->name, x->project) || !d->detail.has_collections || !x->app->backend) return;
    for (i = 0; i < x->count; i++) sum += x->all[i].size;
    if (sum == d->detail.collections || sum == x->asked_for) return;
    x->asked_for = sum;
    lab_backend_refresh(x->app->backend);
}

static void on_list(const char *error, const json *step, const char *out, void *user) {
    lab_colls *x = user;
    lab_coll *all = NULL;
    size_t count = 0;
    (void)out;
    x->is_reading = 0;
    free(x->error);
    x->error = NULL;
    if (error) lab_copy_text(&x->error, error);
    else if (lab_colls_read(step, &all, &count)) lab_copy_text(&x->error, "Out of memory");
    if (!error && !x->error) {
        lab_colls_free_all(x->all, x->count);
        x->all = all;
        x->count = count;
    }
    x->is_known = 1;
    show_list(x);
    if (!error && !x->error) check_usage(x);
}

void lab_colls_refresh(lab_colls *x) {
    const char *const *words;
    int count = 0;
    const lab_status *s = status_of(x);
    if (x->is_reading || !x->app->backend || (!x->is_local && !x->project[0]) || (x->is_local && !x->folder)) return;
    x->is_reading = 1;
    x->read_at = s ? s->last_checked : 0;
    words = lab_colls_list_words(x->is_local, x->folder, &count);
    ask(x, words, count, on_list);
}

/* ------------------------------------------------------------ the changes */

/* the file of a collection here: FOLDER/NAME.nmzc; on a server its name. Whole, to free; NULL: no memory */
static char *word_for(const lab_colls *x, const char *name) {
    const lab_coll *c = coll_named(x, name);
    char *out = NULL;
    if (c) return copy_of(lab_coll_word(c, x->is_local));
    if (!x->is_local) return copy_of(name);
    return lab_say(&out, "%s/%s.nmzc", lab_or_none(x->folder), name) ? NULL : out;
}

/* ---- a new one */

enum { CREATE_NAME = 0, CREATE_MODEL };

/* the project's models, not their versions, for the dialog: a NULL ends them (to free, not its texts) */
static const char **model_names(const lab_colls *x) {
    const lab_details *d = x->changer->known ? x->changer->known(x->changer->page) : NULL;
    size_t i, n = 0;
    const char **all = calloc((d ? d->model_count : 0) + 1, sizeof *all);
    for (i = 0; all && d && i < d->model_count; i++)
        if (!d->models[i].is_version) all[n++] = d->models[i].name;
    return all;
}

/* a whole number, as a name: the program reads that as generate's --context N, a smaller window */
static int is_number(const char *text) { return *text && strspn(text, "0123456789") == strlen(text); }

static int check_create(lab_form *f, char **why) {
    const lab_colls *x = f->user;
    const char *name = lab_form_value(f, CREATE_NAME);
    if (!*name) return -1;
    if (is_number(name)) {
        lab_say(why, "A name that is a plain number is generate's --context N, a smaller window: give it a letter too");
        return -1;
    }
    if (lab_name_problem(name, why)) return -1;
    if (coll_named(x, name)) {
        lab_say(why, "There is a collection %s already", name);
        return -1;
    }
    if (x->is_local) lab_say(&f->hint, "It is the file %s/%s.nmzc, made by %s", lab_or_none(x->folder), name,
                             lab_or_none(x->model));
    return 0;
}

static void on_created(const char *error, void *user) {
    lab_form *f = user;
    lab_colls *x = f->user;
    char *text = NULL;
    if (!error) {
        lab_say(&text, "%s is created", lab_form_value(f, CREATE_NAME));
        lab_changer_end(x->changer, NULL, lab_or_none(text));
        free(text);
        lab_colls_refresh(x);
    }
    lab_form_end(f, error);
}

static void create(lab_form *f) {
    lab_colls *x = f->user;
    lab_change c = {LAB_CHANGE_CREATE_COLLECTION, NULL, NULL, NULL, 0, 0, NULL};
    char *path = NULL, *model = NULL;
    const char *name = lab_form_value(f, CREATE_NAME);
    if (x->is_local) {
        lab_say(&path, "%s/%s.nmzc", lab_or_none(x->folder), name);
        lab_say(&model, "%s/%s.nmz", lab_or_none(x->folder), lab_or_none(x->model));
    }
    c.name = x->is_local ? lab_or_none(path) : name;
    c.other = x->is_local ? lab_or_none(model) : lab_form_value(f, CREATE_MODEL);
    c.project = x->is_local ? "" : x->project;
    lab_backend_change(x->app->backend, &c, on_created, f);
    free(path);
    free(model);
}

static void on_create(nodis_event *ev, void *user) {
    static const lab_form_kind kind = {"Create a collection", "Create", "Creating…", check_create, create, NULL};
    lab_colls *x = user;
    lab_form *f = &x->app->form;
    const char **models = NULL;
    (void)ev;
    if (x->changer->waiting) return;
    if (!x->is_local && ((models = model_names(x)) == NULL || !models[0])) {
        say(x, models ? "The project has no model to make the vectors: make one first" : "Out of memory", 1);
        free((void *)models);
        return;
    }
    lab_form_begin(f, x->app, &kind, x);
    lab_form_say(f, "A collection holds texts and their vectors, made by one model (a text model): it is searched by "
                    "meaning, and gives a generation the nearest texts before its question. Adding or searching with "
                    "another model is refused.");
    lab_form_input(f, "Name", "");
    if (models) lab_form_choice(f, models);
    lab_form_show(f);
    free((void *)models);
}

/* ---- a text, or files */

static void on_text_added(const char *error, void *user) {
    lab_form *f = user;
    lab_colls *x = f->user;
    char *text = NULL;
    if (!error) {
        lab_say(&text, "The text is added to %s", x->name);
        lab_changer_end(x->changer, NULL, lab_or_none(text));
        free(text);
        lab_colls_refresh(x);
    }
    lab_form_end(f, error);
}

static int check_text(lab_form *f, char **why) {
    (void)why;
    return *lab_form_value(f, 0) ? 0 : -1;
}

static void add_text(lab_form *f) {
    lab_colls *x = f->user;
    lab_change c = {LAB_CHANGE_ADD_TEXT, NULL, NULL, NULL, 0, 0, NULL};
    char *word = word_for(x, x->name);
    c.name = lab_or_none(word);
    c.value = lab_form_value(f, 0);
    c.project = x->is_local ? "" : x->project;
    lab_backend_change(x->app->backend, &c, on_text_added, f);
    free(word);
}

static void open_add_text(lab_colls *x) {
    static const lab_form_kind kind = {"Add a text", "Add", "Adding…", check_text, add_text, NULL};
    lab_form *f = &x->app->form;
    char *text = NULL;
    lab_form_begin(f, x->app, &kind, x);
    lab_say(&text, "The text becomes an item of %s, with its vector, made by its model.", x->name);
    lab_form_say(f, lab_or_none(text));
    free(text);
    lab_form_input(f, "Text; \\n is a line break", "");
    lab_form_show(f);
}

static void on_files_added(void *user, const lab_chored *out, const char *text) {
    lab_colls *x = user;
    (void)out;
    lab_changer_end(x->changer, NULL, text);
    lab_colls_refresh(x);
}

static void open_add_files(lab_colls *x) {
    char *word = word_for(x, x->name), *model = NULL;
    x->files.app = x->app;
    snprintf(x->files.project, sizeof x->files.project, "%s", x->is_local ? "" : x->project);
    x->files.done = on_files_added;
    x->files.user = x;
    if (x->is_local) lab_say(&model, "%s/%s.nmz", lab_or_none(x->folder), lab_or_none(x->model));
    lab_fileform_collect(&x->files, lab_or_none(word), x->name, x->is_local, model);
    free(word);
    free(model);
}

/* ---- items out */

enum { REMOVE_IDS = 0, REMOVE_SOURCE };

static int check_remove(lab_form *f, char **why) {
    const char *ids = lab_form_value(f, REMOVE_IDS), *source = lab_form_value(f, REMOVE_SOURCE);
    if (*ids && *source) {
        lab_say(why, "Either the ids or a file, not both");
        return -1;
    }
    if (*ids && strspn(ids, "0123456789 ,") != strlen(ids)) {
        lab_say(why, "The ids are whole numbers, with spaces or commas between them");
        return -1;
    }
    return *ids || *source ? 0 : -1;
}

static void on_removed(const char *error, void *user) {
    lab_form *f = user;
    lab_colls *x = f->user;
    char *text = NULL;
    if (!error) {
        lab_say(&text, "The items are removed from %s", x->name);
        lab_changer_end(x->changer, NULL, lab_or_none(text));
        free(text);
        lab_colls_refresh(x);
    }
    lab_form_end(f, error);
}

static void remove_items(lab_form *f) {
    lab_colls *x = f->user;
    lab_change c = {LAB_CHANGE_REMOVE_ITEMS, NULL, NULL, NULL, 0, 0, NULL};
    char *word = word_for(x, x->name);
    c.name = lab_or_none(word);
    c.value = lab_form_value(f, REMOVE_IDS);
    c.other = lab_form_value(f, REMOVE_SOURCE);
    c.project = x->is_local ? "" : x->project;
    lab_backend_change(x->app->backend, &c, on_removed, f);
    free(word);
}

static void open_remove(lab_colls *x) {
    static const lab_form_kind kind = {"Remove items", "Remove", "Removing…", check_remove, remove_items, NULL};
    lab_form *f = &x->app->form;
    char *text = NULL;
    lab_form_begin(f, x->app, &kind, x);
    lab_say(&text, "Items of %s by their ids, as a search shows them; or every item that came from a file, as it was "
                   "given when it was added: so a changed document is updated, removed and added again. An id is never "
                   "given again.", x->name);
    lab_form_say(f, lab_or_none(text));
    free(text);
    lab_form_input(f, "Ids, as 12 13 40", "");
    lab_form_input(f, "Or the file, as notes/day1.txt", "");
    lab_form_show(f);
}

/* ---- the collection */

static void on_deleted(void *user, const char *error, const lab_deletion *d) {
    lab_colls *x = user;
    char *text = NULL, freed[64];
    lab_deleting_freed(d, freed, sizeof freed);
    lab_say(&text, "%s is deleted%s", x->name, freed);
    lab_changer_end(x->changer, error, lab_or_none(text));
    free(text);
    lab_colls_refresh(x);
}

static void open_delete(lab_colls *x) {
    char *word = word_for(x, x->name), *what = NULL;
    lab_say(&what, "the collection %s", x->name);
    lab_deleting_start(&x->deleting, x->changer, LAB_CHANGE_DELETE_COLLECTION, lab_or_none(word),
                       x->is_local ? "" : x->project, lab_or_none(what), on_deleted, x);
    free(word);
    free(what);
}

/* ---- all about one */

static void on_close(nodis_event *ev, void *user) {
    lab_app *app = user;
    nodis_node *buttons = nodis_node_parent(ev->current);
    lab_check(nodis_window_close_modal(app->win, nodis_node_parent(buttons)));
}

static void close_button(lab_app *app, nodis_node *dialog) {
    nodis_node *buttons = lab_row(dialog, "buttons"), *close;
    lab_spacer(buttons);
    close = lab_quiet_button(buttons, "Close");
    lab_on_click(close, on_close, app);
    lab_check(nodis_window_open_modal(app->win, dialog));
    lab_focus(close);
}

static void open_details(lab_colls *x, const lab_coll *c) {
    const nodis_theme *t = theme_of(x);
    nodis_node *dialog = lab_dialog(c->name, DETAILS_WIDTH, t), *lines;
    char text[300 + LAB_NAME_SIZE], size[48];
    lab_wrap(nodis_node_first_child(dialog));
    lines = lab_node(dialog, "lines");
    lab_num(lines, "gap", t->spacing[2]);
    lab_line(lines, "Model", c->model, t);
    if (!x->is_local && c->model_now > c->model_version && c->model_version > 0) {
        snprintf(text, sizeof text, "version %lld; the model is at version %lld now (its vectors have the same size: "
                                    "they are still searched)", c->model_version, c->model_now);
        lab_line(lines, "Vectors made by", text, t);
    } else if (!x->is_local && c->model_version > 0) {
        snprintf(text, sizeof text, "version %lld", c->model_version);
        lab_line(lines, "Vectors made by", text, t);
    }
    snprintf(text, sizeof text, "%lld numbers each", c->dim);
    lab_line(lines, "Vectors", text, t);
    lab_format_count(c->items, text, sizeof text);
    lab_line(lines, "Items", text, t);
    if (c->removed) {
        lab_format_count(c->removed, text, sizeof text);
        lab_line(lines, "Removed", text, t);
    }
    snprintf(text, sizeof text, "%lld", c->sources);
    lab_line(lines, "Files", text, t);
    lab_format_bytes(c->size, size, sizeof size);
    lab_line(lines, "Size", size, t);
    if (c->indexed) {
        lab_format_bytes(c->index_size, size, sizeof size);
        snprintf(text, sizeof text, "HNSW, %s: a search goes through it unless it is exact", size);
    } else {
        snprintf(text, sizeof text, "none: each search reads every vector");
    }
    lab_line(lines, "Index", text, t);
    if (c->owner[0]) lab_line(lines, "Owner", c->owner, t);
    if (c->file[0]) lab_line(lines, "File", c->file, t);
    if (c->created) {
        lab_format_time(c->created, text, sizeof text);
        lab_line(lines, "Created", text, t);
    }
    if (c->changed) {
        lab_format_time(c->changed, text, sizeof text);
        lab_line(lines, "Changed", text, t);
    }
    close_button(x->app, dialog);
}

/* ------------------------------------------------------------- the table */

enum { COLL_NAME = 0, COLL_MODEL, COLL_ITEMS, COLL_SIZE, COLL_INDEX, COLL_OWNER, COLL_CHANGED };

static const char *coll_name(void *user, size_t i) { return ((lab_colls *)user)->all[i].name; }

static void coll_cell(void *user, size_t i, int what, char *out, size_t n) {
    const lab_colls *x = user;
    const lab_coll *c = &x->all[i];
    switch (what) {
    case COLL_NAME: snprintf(out, n, "%s", c->name); break;
    case COLL_MODEL:
        if (!x->is_local && c->model_now > c->model_version && c->model_version > 0)
            snprintf(out, n, "%s (v%lld, now v%lld)", c->model, c->model_version, c->model_now);
        else lab_coll_model_name(c, out, n);
        break;
    case COLL_ITEMS: lab_format_count(c->items, out, n); break;
    case COLL_SIZE: lab_format_bytes(c->size, out, n); break; /* (with its index) */
    case COLL_INDEX: snprintf(out, n, "%s", c->indexed ? "HNSW" : "none"); break;
    case COLL_OWNER: snprintf(out, n, "%s", c->owner); break;
    default: lab_format_time(c->changed, out, n); break;
    }
}

static int coll_number(void *user, size_t i, int what, long long *out) {
    const lab_coll *c = &((lab_colls *)user)->all[i];
    if (what == COLL_ITEMS) *out = c->items;
    else if (what == COLL_SIZE) *out = c->size;
    else if (what == COLL_CHANGED) *out = c->changed;
    return what == COLL_ITEMS || what == COLL_SIZE || what == COLL_CHANGED;
}

static void coll_open(void *user, size_t i) {
    lab_colls *x = user;
    open_details(x, &x->all[i]);
}

enum { DO_SEARCH = 0, DO_TEXT, DO_FILES, DO_REMOVE, DO_DELETE, DO_COUNT };

static int fits(const lab_colls *x, int what, const lab_coll *c) {
    if (what == DO_SEARCH) return 1;
    if (what == DO_DELETE) return may_delete(x, c);
    return may_add(x);
}

static int coll_has_menu(void *user, size_t i) {
    (void)user, (void)i;
    return 1; /* (a search at least) */
}

static void choose_for_search(lab_colls *x, const char *name) {
    lab_str(x->which, "value", name);
    lab_focus(x->query);
}

static void on_menu_item(nodis_event *ev, void *user) {
    lab_colls *x = user;
    int64_t k = 0;
    nodis_node_get_int(ev->current, "action", &k);
    if (x->changer->waiting && k != DO_SEARCH) return;
    switch (k) {
    case DO_SEARCH: choose_for_search(x, x->name); break;
    case DO_TEXT: open_add_text(x); break;
    case DO_FILES: open_add_files(x); break;
    case DO_REMOVE: open_remove(x); break;
    default: open_delete(x); break;
    }
}

static void coll_menu(void *user, size_t i, nodis_node *button) {
    static const char *const texts[DO_COUNT] = {"Search in it", "Add a text…", "Add files…", "Remove items…",
                                                "Delete…"};
    lab_colls *x = user;
    nodis_rect r = nodis_node_rect(button);
    int k;
    snprintf(x->name, sizeof x->name, "%s", x->all[i].name);
    lab_clear(x->menu);
    for (k = 0; k < DO_COUNT; k++) {
        nodis_node *n;
        if (!fits(x, k, &x->all[i])) continue;
        n = lab_node(x->menu, "menuitem");
        lab_check(nodis_node_set_int(n, "action", k));
        if (k == DO_DELETE) lab_color(lab_label(n, texts[k]), "color", theme_of(x)->danger_text);
        else lab_str(n, "text", texts[k]);
        lab_on_click(n, on_menu_item, x);
    }
    lab_check(nodis_window_open_menu(x->app->win, x->menu, r.x, r.y + r.h));
}

static const lab_table_kind colls_kind = {
    "collection", "collections",
    {{"Name", 116, 1, 0, 0, COLL_NAME},
     {"Model", 96, 0, 0, 0, COLL_MODEL},
     {"Items", 80, 0, 1, 0, COLL_ITEMS},
     {"Size", 80, 0, 1, 0, COLL_SIZE},
     {"Index", 90, 0, 0, 560, COLL_INDEX},
     {"Owner", 100, 0, 0, 680, COLL_OWNER},
     {"Changed", 140, 0, 0, 840, COLL_CHANGED}},
    7, 0, 0, NULL, -1, coll_name, NULL, coll_cell, coll_number, NULL, coll_has_menu, coll_open, coll_menu, NULL, NULL,
    NULL, 0, NULL};

/* ------------------------------------------------------------- the search */

static void forget_hits(lab_colls *x) {
    size_t i;
    for (i = 0; i < x->hit_count; i++) {
        free(x->hits[i].text);
        free(x->hits[i].source);
    }
    free(x->hits);
    x->hits = NULL;
    x->hit_count = 0;
}

static const char *hit_name(void *user, size_t i) {
    static char name[32];
    snprintf(name, sizeof name, "%lld", ((lab_colls *)user)->hits[i].id);
    return name;
}

enum { HIT_SCORE = 0, HIT_TEXT, HIT_SOURCE, HIT_ID };

/* "notes.txt:12", or "a text" for one that was added alone; here a file in the folder without the folder (the program
 * records the whole path) */
const char *lab_coll_source_shown(const char *source, const char *folder) {
    size_t k = folder ? folder_length(folder) : 0;
    return k && !strncmp(source, folder, k) && (source[k] == '/' || source[k] == '\\') ? source + k + 1 : source;
}

static void source_of(const lab_colls *x, const lab_hit *h, char *out, size_t n) {
    const char *source = x->is_local ? lab_coll_source_shown(h->source, x->folder) : h->source;
    if (h->source[0]) snprintf(out, n, "%s:%lld", source, h->line);
    else snprintf(out, n, "a text");
}

static void hit_cell(void *user, size_t i, int what, char *out, size_t n) {
    const lab_hit *h = &((lab_colls *)user)->hits[i];
    switch (what) {
    case HIT_SCORE: snprintf(out, n, "%.4f", h->score); break;
    case HIT_TEXT: { /* (its first line: it opens whole) */
        char *clean = lab_clean_text(h->text), *at;
        if (clean)
            for (at = clean; *at; at++)
                if (*at == '\n' || *at == '\t') *at = ' ';
        snprintf(out, n, "%s", clean ? clean : "");
        free(clean);
        break;
    }
    case HIT_SOURCE: source_of(user, h, out, n); break;
    default: snprintf(out, n, "%lld", h->id); break;
    }
}

static int hit_number(void *user, size_t i, int what, long long *out) {
    const lab_hit *h = &((lab_colls *)user)->hits[i];
    if (what == HIT_SCORE) *out = (long long)(h->score * 1e12);
    else if (what == HIT_ID) *out = h->id;
    else if (what == HIT_SOURCE) *out = h->line;
    return what != HIT_TEXT && what != HIT_SOURCE;
}

static void hit_open(void *user, size_t i) {
    lab_colls *x = user;
    const lab_hit *h = &x->hits[i];
    const nodis_theme *t = theme_of(x);
    char title[64], text[LAB_NAME_SIZE + 64], *clean = lab_clean_text(h->text);
    nodis_node *dialog, *lines, *view;
    snprintf(title, sizeof title, "Item %lld", h->id);
    dialog = lab_dialog(title, HIT_WIDTH, t);
    lines = lab_node(dialog, "lines");
    lab_num(lines, "gap", t->spacing[2]);
    snprintf(text, sizeof text, "%.4f", h->score);
    lab_line(lines, "Score", text, t);
    snprintf(text, sizeof text, "%s", h->source[0] ? h->source : "a text"); /* (whole) */
    lab_line(lines, "From", text, t);
    if (h->source[0]) {
        snprintf(text, sizeof text, "%lld", h->line);
        lab_line(lines, "Line", text, t);
    }
    if (h->source[0]) {
        snprintf(text, sizeof text, "%lld to %lld", h->start, h->end);
        lab_line(lines, "Bytes", text, t);
    }
    view = lab_node(dialog, "textview");
    lab_num(view, "height", 200);
    lab_check(nodis_textview_set_text(view, clean ? clean : ""));
    free(clean);
    close_button(x->app, dialog);
}

static const lab_table_kind hits_kind = {
    "item", "items",
    {{"Score", 84, 0, 1, 0, HIT_SCORE},
     {"Text", 180, 1, 0, 0, HIT_TEXT},
     {"From", 170, 0, 0, 0, HIT_SOURCE},
     {"Id", 70, 0, 1, 560, HIT_ID}},
    4, LAB_TABLE_COLUMNS, 0, NULL, -1, hit_name, NULL, hit_cell, hit_number, NULL, NULL, hit_open, NULL, NULL,
    NULL, NULL, 0, NULL};

static int read_hits(lab_colls *x, const json *step) {
    const json *list = json_get(step, "hits");
    size_t n = list && list->kind == '[' ? list->count : 0, i;
    forget_hits(x);
    x->hits = calloc(n ? n : 1, sizeof *x->hits);
    if (!x->hits) return -1;
    for (i = 0; i < n; i++) {
        const json *h = list->items[i];
        lab_hit *k = &x->hits[x->hit_count++];
        k->id = number_of(json_get(h, "id"), -1);
        k->score = strtod(json_text(json_get(h, "score")), NULL);
        k->start = number_of(json_get(h, "start"), 0);
        k->end = number_of(json_get(h, "end"), 0);
        k->line = number_of(json_get(h, "line"), 0);
        k->text = copy_of(json_text(json_get(h, "text")));
        k->source = copy_of(json_text(json_get(h, "source")));
        if (!k->text || !k->source) return -1;
    }
    return 0;
}

static void show_hits(lab_colls *x) {
    lab_table_reset(&x->hits_table);
    lab_table_show(&x->hits_table, x->hit_count);
    lab_place(x->finder, x->hits_table.view, NULL, x->searched != NULL);
}

static void on_searched(const char *error, const json *step, const char *out, void *user) {
    lab_colls *x = user;
    char text[300 + LAB_NAME_SIZE], count[32];
    const char *method = json_text(json_get(step, "search"));
    (void)out;
    x->is_searching = 0;
    lab_enable(x->go, 1);
    if (error) {
        forget_hits(x);
        lab_str(x->found, "text", error); /* (as the program or the server wrote it) */
        lab_color(x->found, "color", theme_of(x)->danger_text);
        show_hits(x);
        return;
    }
    if (read_hits(x, step)) {
        forget_hits(x);
        lab_str(x->found, "text", "Out of memory");
        lab_color(x->found, "color", theme_of(x)->danger_text);
        show_hits(x);
        return;
    }
    lab_format_count((long long)x->hit_count, count, sizeof count);
    snprintf(text, sizeof text, "%s nearest item%s in %s, best first · %s", count, x->hit_count == 1 ? "" : "s",
             lab_or_none(x->searched),
             !strcmp(method, "hnsw") ? "searched through its HNSW index (approximate)"
             : !strcmp(method, "exact") ? "an exact search: every vector"
                                       : method);
    lab_str(x->found, "text", text);
    lab_color(x->found, "color", theme_of(x)->text_muted);
    show_hits(x);
}

/* k as typed: "" is the program's own (collections.search_k); else a whole number, 1 or more (0: it is not one) */
static long long read_k(const char *text) {
    char *end;
    long long k;
    if (strspn(text, "0123456789") != strlen(text)) return 0;
    errno = 0;
    k = strtoll(text, &end, 10);
    return errno || k < 1 ? 0 : k;
}

static void search(lab_colls *x) {
    const char *name = "", *typed = "", *k = "";
    const char *words[7];
    char *word;
    int count = 0, exact = 0;
    nodis_node_get_string(x->which, "value", &name);
    nodis_node_get_string(x->query, "value", &typed);
    nodis_node_get_string(x->k, "value", &k);
    nodis_node_get_bool(x->exact, "checked", &exact);
    if (x->is_searching || !*name || !*typed) return;
    if (*k && !read_k(k)) {
        lab_str(x->found, "text", "How many to find is a whole number, 1 or more");
        lab_color(x->found, "color", theme_of(x)->danger_text);
        return;
    }
    word = word_for(x, name);
    words[count++] = "search";
    words[count++] = lab_or_none(word);
    words[count++] = typed; /* (as the program reads a typed text: \n a line break) */
    if (*k) words[count++] = "--k", words[count++] = k;
    if (exact) words[count++] = "--exact";
    free(x->searched);
    x->searched = copy_of(name);
    x->is_searching = 1;
    lab_enable(x->go, 0);
    lab_str(x->found, "text", "Searching…");
    lab_color(x->found, "color", theme_of(x)->text_muted);
    ask(x, words, count, on_searched);
    free(word);
}

static void on_go(nodis_event *ev, void *user) {
    (void)ev;
    search(user);
}

static void on_refresh(nodis_event *ev, void *user) {
    (void)ev;
    lab_colls_refresh(user);
}

/* --------------------------------------------------------------- building */

static void build_finder(lab_colls *x, const nodis_theme *t) {
    nodis_node *row, *k;
    x->finder = lab_node(x->body, "finder");
    lab_num(x->finder, "gap", t->spacing[2]);
    lab_heading(x->finder, "Search", t->font_normal);
    row = lab_row(x->finder, "search");
    lab_check(nodis_node_set_bool(row, "flex_wrap", 1));
    lab_num(row, "gap", t->spacing[2]);
    x->which = lab_node(row, "dropdown");
    lab_str(x->which, "tooltip", "The collection to search in");
    x->query = lab_node(row, "input");
    lab_num(x->query, "grow", 1);
    lab_num(x->query, "min_width", 200);
    lab_str(x->query, "placeholder", "A text; the items nearest to it in meaning are found");
    lab_check(nodis_node_add_handler(x->query, NODIS_EVENT_TYPE_SUBMIT, on_go, x));
    k = lab_row(row, "k");
    lab_num(k, "gap", t->spacing[2]);
    lab_label(k, "How many");
    x->k = lab_node(k, "input");
    lab_num(x->k, "width", K_WIDTH);
    lab_str(x->k, "placeholder", "default");
    lab_str(x->k, "tooltip", "None: the program's collections.search_k");
    lab_check(nodis_node_add_handler(x->k, NODIS_EVENT_TYPE_SUBMIT, on_go, x));
    x->exact = lab_node(row, "checkbox");
    lab_str(x->exact, "text", "Exact");
    lab_str(x->exact, "tooltip", "Every vector, also in a collection with an HNSW index");
    x->go = lab_node(row, "button");
    lab_str(x->go, "text", "Search");
    lab_on_click(x->go, on_go, x);
    x->found = lab_wrap(lab_muted(x->finder, "", t));
    lab_table_build(&x->hits_table, x->app->win, x->finder, &hits_kind, x);
    lab_table_rows_seen(&x->hits_table, HITS_SEEN);
    lab_detach(x->hits_table.view);
}

void lab_colls_build(lab_colls *x, struct lab_app *app, lab_changer *changer, nodis_node *parent,
                     const nodis_theme *t) {
    memset(x, 0, sizeof *x);
    x->asked_for = -1;
    x->app = app;
    x->changer = changer;
    x->tab = parent;
    x->body = lab_node(parent, "collections");
    lab_num(x->body, "gap", t->spacing[3]);
    x->bar = lab_row(x->body, "bar");
    lab_check(nodis_node_set_bool(x->bar, "flex_wrap", 1));
    lab_num(x->bar, "gap", t->spacing[2]);
    x->about = lab_wrap(lab_muted(x->bar, "", t));
    lab_num(x->about, "grow", 1);
    x->refresh = lab_quiet_button(x->bar, "Refresh");
    lab_str(x->refresh, "tooltip", "Read the list again");
    lab_on_click(x->refresh, on_refresh, x);
    x->create = lab_quiet_button(x->bar, "Create…");
    lab_str(x->create, "tooltip", "A new collection, for texts searched by meaning");
    lab_on_click(x->create, on_create, x);
    lab_table_build(&x->table, app->win, x->body, &colls_kind, x);
    x->menu = lab_node(x->body, "menu");
    build_finder(x, t);
    lab_detach(x->finder);
    lab_detach(x->table.view);
}

void lab_colls_free(lab_colls *x) {
    nodis_node *view = x->table.view, *hits = x->hits_table.view;
    if (x->app && x->app->backend) lab_backend_forget_questions(x->app->backend, x);
    lab_table_free(&x->hits_table);
    if (hits && !nodis_node_parent(hits)) nodis_node_free(hits);
    if (x->finder && !nodis_node_parent(x->finder)) nodis_node_free(x->finder);
    lab_table_free(&x->table);
    if (view && !nodis_node_parent(view)) nodis_node_free(view);
    if (x->create && !nodis_node_parent(x->create)) nodis_node_free(x->create);
    lab_deleting_free(&x->deleting);
    lab_fileform_free(&x->files);
    lab_colls_free_all(x->all, x->count);
    x->all = NULL;
    x->count = 0;
    forget_hits(x);
    free(x->searched);
    free(x->error);
    free(x->folder);
    free(x->model);
    x->searched = x->error = x->folder = x->model = NULL;
}

/* ---------------------------------------------------------------- showing */

static void start_anew(lab_colls *x) {
    if (x->app->backend) lab_backend_forget_questions(x->app->backend, x); /* (what comes for another is not shown) */
    x->is_reading = x->is_searching = 0;
    x->is_known = 0;
    lab_colls_free_all(x->all, x->count);
    x->all = NULL;
    x->count = 0;
    free(x->error);
    x->error = NULL;
    forget_hits(x);
    free(x->searched);
    x->searched = NULL;
    lab_str(x->found, "text", "");
    lab_str(x->query, "value", "");
    lab_enable(x->go, 1);
    lab_table_reset(&x->table);
    show_list(x);
    show_hits(x);
}

void lab_colls_open_project(lab_colls *x, const char *project) {
    if (!x->is_local && !strcmp(project, x->project)) return;
    x->is_local = 0;
    snprintf(x->project, sizeof x->project, "%s", project);
    x->asked_for = -1;
    free(x->folder);
    free(x->model);
    x->folder = x->model = NULL;
    lab_table_hide(&x->table, COLL_OWNER, 0);
    start_anew(x);
}

void lab_colls_open_folder(lab_colls *x, const char *folder, const char *model) {
    if (x->is_local && x->folder && !strcmp(folder, x->folder) && !strcmp(lab_or_none(model), lab_or_none(x->model)))
        return;
    x->is_local = 1;
    x->project[0] = '\0';
    free(x->folder);
    free(x->model);
    x->folder = copy_of(folder);
    x->model = model ? copy_of(model) : NULL;
    lab_table_hide(&x->table, COLL_OWNER, 1);
    start_anew(x);
}

void lab_colls_enable(lab_colls *x, int enabled) {
    lab_enable(x->create, enabled);
    lab_enable(x->refresh, enabled || !x->changer->waiting);
}

void lab_colls_show(lab_colls *x, const lab_status *s, const char *role) {
    snprintf(x->role, sizeof x->role, "%s", lab_or_none(role));
    lab_place(x->bar, x->create, NULL, may_add(x) && (!x->is_local || (x->model && x->model[0])));
    if (s->connection != LAB_CONNECTION_CONNECTED) return;
    if (!x->is_known || (s->last_checked != x->read_at && !x->changer->waiting)) lab_colls_refresh(x);
}
