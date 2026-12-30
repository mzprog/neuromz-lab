/* presetforms.c — the dialogs about presets on the New model page. They are files of this computer: what is done with
 * them is over at once. */
#include "presetforms.h"

#include "app.h"
#include "backend/name.h"
#include "backend/server.h"
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EVERY_ONE "All that come with NeuroMZ"

static void end(lab_form *f, int failed, const char *why, const char *chosen, const char *text) {
    const lab_presetforms *x = f->user;
    lab_form_end(f, failed ? why : NULL);
    if (!failed) x->done(x->user, chosen, text);
}

/* ------------------------------------------------------------------ save */

static int is_preset(const char *name) {
    lab_preset *all;
    size_t i, count = lab_presets_list(&all);
    for (i = 0; i < count && strcmp(all[i].name, name); i++) {
    }
    lab_presets_free(all, count);
    return i < count;
}

static int check_save(lab_form *f, char **why) {
    const char *name = lab_form_value(f, 0);
    if (!*name || lab_name_problem(name, why)) return -1;
    if (is_preset(name)) lab_say(&f->hint, "It replaces the preset of that name");
    return 0;
}

static void save(lab_form *f) {
    lab_presetforms *x = f->user;
    char *why = NULL, *text = NULL, *name = NULL; /* (a copy: the form's value goes when it ends; whole: round 5c cut
                                                 * the name at 64 bytes, and the layer's words at 1400) */
    if (!lab_copy_text(&name, lab_form_value(f, 0)) || lab_say(&text, "The preset %s is saved", name)) {
        lab_form_end(f, "Out of memory");
        free(name);
        return;
    }
    end(f, lab_presets_save(name, &x->command, &why), why ? why : "Out of memory", name, text);
    free(why);
    free(text);
    free(name);
}

void lab_preset_save_open(lab_presetforms *x, const lab_command *command, const char *name) {
    static const lab_form_kind kind = {"Save as preset", "Save", "Saving…", check_save, save, NULL};
    lab_form *f = &x->app->form;
    lab_command_free(&x->command);
    lab_command_copy(&x->command, command, NULL, NULL);
    lab_form_begin(f, x->app, &kind, x);
    lab_form_say(f, "It keeps the kind, the layers and the options of this form, not the name of the model. The "
                    "neuromz program has the same presets.");
    lab_form_input(f, "Name of the preset", name);
    lab_form_show(f);
}

/* --------------------------------------------------------------- restore */

static int check_nothing(lab_form *f, char **why) {
    (void)f, (void)why;
    return 0;
}

static void restore(lab_form *f) {
    char *why = NULL, *text = NULL, *name = NULL; /* (whole, and a copy: the form's value goes when it ends) */
    int count = 0, failed;
    if (!lab_copy_text(&name, strcmp(lab_form_value(f, 0), EVERY_ONE) ? lab_form_value(f, 0) : "")) {
        lab_form_end(f, "Out of memory");
        return;
    }
    failed = lab_presets_restore(name, &count, &why);
    if (name[0]) lab_say(&text, "The preset %s is as it comes with NeuroMZ", name);
    else lab_say(&text, "%d presets are as they come with NeuroMZ", count);
    end(f, failed, why ? why : "Out of memory", name, text ? text : "Restored");
    free(why);
    free(text);
    free(name);
}

void lab_preset_restore_open(lab_presetforms *x) {
    static const lab_form_kind kind = {"Restore presets", "Restore", "Restoring…", check_nothing, restore, NULL};
    static const char **names; /* (the form keeps them while it is open: they stay, as the program's) */
    lab_form *f = &x->app->form;
    size_t i, count = 0;
    while (lab_presets_shipped(count)) count++;
    free((void *)names);
    names = calloc(count + 2, sizeof *names);
    if (!names) return;
    names[0] = EVERY_ONE;
    for (i = 0; i < count; i++) names[i + 1] = lab_presets_shipped(i);
    lab_form_begin(f, x->app, &kind, x);
    lab_form_say(f, "Writes the presets that come with NeuroMZ again: those that you deleted or changed are as they "
                    "were. Your own presets stay.");
    lab_form_choice(f, names);
    lab_form_show(f);
}

/* ---------------------------------------------------------------- delete */

static void on_answer(nodis_window *win, nodis_dialog_result result, void *user) {
    lab_presetforms *x = user;
    char *why = NULL, *text = NULL; /* (whole) */
    (void)win;
    if (result != NODIS_DIALOG_RESULT_OK) return;
    lab_say(&text, "The preset %s is deleted", lab_or_none(x->name));
    x->done(x->user, "", lab_presets_delete(lab_or_none(x->name), &why) ? why ? why : "Out of memory" : text ? text : "Deleted");
    free(why);
    free(text);
}

void lab_preset_ask_delete(lab_presetforms *x, const char *name) {
    char *title = NULL, *copy = NULL;
    size_t i = 0;
    if (lab_say(&title, "Delete the preset %s?", name) || !lab_copy_text(&copy, name)) { /* (whole) */
        free(title);
        return; /* (no memory: nothing is asked) */
    }
    free(x->name);
    x->name = copy;
    while (lab_presets_shipped(i) && strcmp(lab_presets_shipped(i), name)) i++;
    lab_check(nodis_window_confirm(x->app->win, title,
                                   lab_presets_shipped(i) ? "It comes with NeuroMZ: \"Restore presets…\" writes it again. Models "
                                               "that were made from it stay."
                                             : "Models that were made from it stay. This cannot be undone.",
                                   "Delete", NULL, NODIS_CONFIRM_DANGER, on_answer, x));
    free(title);
}

void lab_presetforms_free(lab_presetforms *x) {
    lab_command_free(&x->command);
    free(x->name);
    x->name = NULL;
}
