/* deleting.c — a delete, as the neuromz program's `models delete`, `datasets delete` and `datasets truncate` do it
 * (round 5e): they list what they delete and the space that really frees, and then ask. Lab asks in a dialog of its
 * own: the command's --dry-run lists it, and once the user agrees, --yes deletes it without the layer's question. The
 * server's reasons for what stays are shown as it wrote them; while a job uses one of them, the server refuses the
 * delete, and the dialog says so instead of asking. */
#include "deleting.h"

#include "app.h"
#include "backend/deletion.h"
#include "backend/text.h"
#include "ui.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SHOWN_LINES 12 /* of the list, in the dialog: the rest are counted */

void lab_deleting_free(lab_deleting *x) {
    free(x->names);
    free(x->project);
    free(x->what);
    free(x->working);
    x->names = x->project = x->what = x->working = NULL;
    x->starts = NULL;
}

void lab_deleting_freed(const lab_deletion *d, char *out, size_t n) {
    char bytes[32];
    *out = '\0';
    if (!d->is_known || !d->freed_known) return;
    lab_deletion_bytes(d->freed, bytes, sizeof bytes);
    snprintf(out, n, ", %s freed", bytes);
}

int lab_deleting_took(const lab_deletion *d, const char *name) {
    const char *at = lab_or_none(d->deleted);
    size_t n = strlen(name);
    while (n && *at) {
        size_t k = strcspn(at, "\n");
        if (k == n && !strncmp(at, name, n)) return 1;
        at += k + (at[k] != '\0');
    }
    return 0;
}

static const lab_deletion *known(const lab_deleting *x) { return &x->changer->app->status->deletion; }

/* the first SHOWN_LINES lines of the list, and how many more there are */
static void add_list(lab_text *t, const char *lines) {
    size_t shown = 0, more = 0;
    while (*lines) {
        size_t k = strcspn(lines, "\n");
        if (shown < SHOWN_LINES) lab_text_add(t, lines, k), lab_text_add(t, "\n", 1), shown++;
        else more++;
        lines += k + (lines[k] != '\0');
    }
    if (more) lab_text_say(t, "… and %zu more\n", more);
}

static void on_deleted(const char *error, void *user) {
    lab_deleting *x = user;
    x->done(x->user, error, known(x));
}

static void delete_them(void *user) {
    lab_deleting *x = user;
    lab_change c = {LAB_CHANGE_DELETE_MODEL, NULL, NULL, NULL, 0, 0, NULL};
    c.kind = x->kind;
    c.name = x->names;
    c.project = x->project;
    if (x->starts) x->starts(x->user);
    lab_changer_start(x->changer, x->working ? x->working : "Deleting…", &c, 1, on_deleted, x);
}

/* "Delete the dataset a?", or of one that is used: "The dataset a cannot be deleted now" */
static void make_title(const lab_deleting *x, int is_blocked, char **out) {
    if (!is_blocked) {
        lab_say(out, "Delete %s?", x->what);
        return;
    }
    if (lab_say(out, "%s cannot be deleted now", x->what) || !*out) return;
    (*out)[0] = (char)toupper((unsigned char)(*out)[0]);
}

/* what the server listed, in the dialog: the space it frees, each item, what stays and why, the jobs that use them */
static void describe(const lab_deletion *d, lab_text *t) {
    char listed[32], freed[32];
    lab_deletion_bytes(d->listed, listed, sizeof listed);
    lab_deletion_bytes(d->freed, freed, sizeof freed);
    if (d->freed_known) lab_text_say(t, "Frees %s on the server (%s listed).", freed, listed);
    else lab_text_say(t, "%s listed: the server cannot tell how much of it the delete really frees.", listed);
    if (!d->blocked) lab_text_say(t, " This cannot be undone.");
    lab_text_say(t, "\n\n");
    if (*lab_or_none(d->warnings)) lab_text_say(t, "%s\n\n", d->warnings);
    add_list(t, lab_or_none(d->lines));
    if (*lab_or_none(d->note)) lab_text_say(t, "\n%s\n", d->note);
    if (t->n && t->s[t->n - 1] == '\n') t->s[--t->n] = '\0';
}

static void on_listed(const char *error, void *user) {
    lab_deleting *x = user;
    const lab_deletion *d = known(x);
    lab_text text = {0};
    char *title = NULL; /* (whole) */
    if (error || !d->is_known || !d->count) {
        lab_changer_end(x->changer, error, "There is nothing to delete");
        return;
    }
    if (!lab_changer_end(x->changer, NULL, "")) return; /* (the page shows something else now) */
    describe(d, &text);
    make_title(x, d->blocked != 0, &title);
    if (d->blocked) lab_changer_say(x->changer, lab_or_none(title), nodis_window_theme(x->changer->app->win)->danger_text);
    if (d->blocked)
        lab_check(nodis_window_alert(x->changer->app->win, lab_or_none(title), text.is_broken ? "Out of memory" : lab_text_of(&text),
                                     "Close", NULL, NULL));
    else
        lab_changer_ask(x->changer, lab_or_none(title), text.is_broken ? "Out of memory" : lab_text_of(&text), "Delete",
                        NULL, NODIS_CONFIRM_DANGER, delete_them, x);
    lab_text_free(&text);
    free(title);
}

void lab_deleting_start(lab_deleting *x, lab_changer *changer, lab_change_kind kind, const char *names,
                        const char *project, const char *what, lab_deleted_fn done, void *user) {
    lab_change c = {LAB_CHANGE_DELETE_MODEL, NULL, NULL, NULL, 0, 1, NULL}; /* (flag: --dry-run) */
    lab_deleting_free(x);
    x->changer = changer;
    x->kind = kind;
    x->done = done;
    x->user = user;
    if (!lab_copy_text(&x->names, lab_or_none(names)) || !lab_copy_text(&x->project, lab_or_none(project)) ||
        !lab_copy_text(&x->what, lab_or_none(what))) {
        lab_deleting_free(x);
        lab_changer_say(changer, "Out of memory", nodis_window_theme(changer->app->win)->danger_text);
        return;
    }
    c.kind = kind;
    c.name = x->names;
    c.project = x->project;
    lab_changer_start(changer, "Looking at what it frees…", &c, 1, on_listed, x);
}
