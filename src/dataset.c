/* dataset.c — a dataset: what `datasets.describe` of the protocol tells, and `datasets derive` of the neuromz
 * program. */
#include "dataset.h"

#include "app.h"
#include "backend/name.h"
#include "format.h"
#include "ui.h"

#include <SDL3/SDL_filesystem.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WIDTH 460

/* ------------------------------------------------------------ all about it */

static void on_close(nodis_event *ev, void *user) {
    lab_app *app = user;
    nodis_node *buttons = nodis_node_parent(ev->current);
    lab_check(nodis_window_close_modal(app->win, nodis_node_parent(buttons)));
}

void lab_dataset_open(lab_app *app, const lab_stored *x) {
    const nodis_theme *t = nodis_window_theme(app->win);
    nodis_node *dialog = lab_dialog(x->name, WIDTH, t), *lines, *buttons, *close;
    char text[64];
    lab_wrap(nodis_node_first_child(dialog));
    lines = lab_node(dialog, "lines");
    lab_num(lines, "gap", t->spacing[2]);
    lab_line(lines, "Type", x->kind, t);
    lab_format_bytes(x->size, text, sizeof text);
    lab_line(lines, "Size", text, t);
    if (x->parts) { /* (round 5e: split the old way, its parts are on the server's disk beside it) */
        char size[32], parts[128];
        lab_format_bytes(x->parts_size, size, sizeof size);
        snprintf(parts, sizeof parts, "%lld on the server's disk, %s: deleted with it", x->parts, size);
        lab_line(lines, "Parts", parts, t);
    }
    lab_line(lines, "Uploaded by", x->owner, t);
    lab_format_time(x->created, text, sizeof text);
    lab_line(lines, "Created", text, t);
    lab_line(lines, "Kept", x->path && x->path[0] ? "as a file of the server, where it was" : "on the server", t);
    if (x->path && x->path[0]) lab_line(lines, "File", x->path, t);
    if (x->labels[0]) lab_line(lines, "Labels", x->labels, t);
    lab_format_time(x->expires, text, sizeof text);
    if (x->expires) lab_line(lines, "Deleted", text, t);
    if (x->goes_when_used) lab_line(lines, "Deleted", "once a job has trained on it", t);
    if (x->sha256[0]) lab_line(lines, "SHA-256", x->sha256, t);
    buttons = lab_row(dialog, "buttons");
    lab_spacer(buttons);
    close = lab_quiet_button(buttons, "Close");
    lab_on_click(close, on_close, app);
    lab_check(nodis_window_open_modal(app->win, dialog));
    lab_focus(close);
}

/* ----------------------------------------------------- another one from it */

enum { DERIVE_FILE = 0, DERIVE_NAME };

static int check_derive(lab_form *f, char **why) {
    const lab_items *x = f->user;
    const char *path = lab_form_value(f, DERIVE_FILE), *name = lab_form_value(f, DERIVE_NAME);
    SDL_PathInfo info;
    if (*path && (!SDL_GetPathInfo(path, &info) || info.type != SDL_PATHTYPE_FILE)) {
        lab_say(why, "There is no such file");
        return -1;
    }
    if (!strcmp(name, x->name)) {
        lab_say(why, "The new one needs another name");
        return -1;
    }
    return !*path || !*name || lab_name_problem(name, why) ? -1 : 0;
}

static void on_derived(const char *error, void *user) {
    lab_form *f = user;
    const lab_items *x = f->user;
    char *text = NULL; /* (whole: round 5c had 300 bytes) */
    lab_say(&text, "%s is made", lab_form_value(f, DERIVE_NAME));
    if (!error) lab_changer_end(x->changer, NULL, text ? text : "Made");
    free(text);
    lab_form_end(f, error);
}

static void derive(lab_form *f) {
    const lab_items *x = f->user;
    lab_change c = {LAB_CHANGE_DERIVE, NULL, NULL, NULL, 0, 0, NULL};
    c.name = x->name;
    c.other = lab_form_value(f, DERIVE_NAME);
    c.value = lab_form_value(f, DERIVE_FILE);
    c.project = x->project;
    lab_backend_change(f->app->backend, &c, on_derived, f);
}

void lab_dataset_derive(lab_items *x) {
    static const lab_form_kind kind = {"Derive a dataset", "Derive", "Deriving…", check_derive, derive, NULL};
    lab_form *f = &x->changer->app->form;
    char *text = NULL; /* (whole) */
    lab_say(&text, "Makes a new dataset from %s. The file is a CSV with a line of names and as many rows: a column of it "
                   "takes the place of the one of its name, or is added. %s stays as it is.", x->name, x->name);
    lab_form_begin(f, x->changer->app, &kind, x);
    lab_form_say(f, lab_or_none(text));
    free(text);
    lab_form_file(f, "File with the columns", "", 1);
    lab_form_input(f, "Name of the new dataset", "");
    lab_form_show(f);
}
