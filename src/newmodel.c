/* newmodel.c — the New model page. What is typed goes into a lab_spec (spec.c), which writes the command; the backend
 * asks NeuroMZ's own library whether that is right, a moment after the last change. The command, what the check says
 * and the button that makes the model stay in view under the form. */
#include "newmodel.h"

#include "app.h"
#include "backend/text.h"
#include "backend/name.h"
#include "backend/rights.h"
#include "backend/server.h"
#include "format.h"
#include "ui.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK_MS 250 /* after the last change */
#define SPINNER_SIZE 16
static const lab_choice no_presets[1]; /* (while there is no memory for them) */

static const nodis_theme *theme_of(const lab_newmodel *p) { return nodis_window_theme(p->app->win); }

static int may_create(const lab_newmodel *p) {
    const lab_status *s = p->app->status;
    return s && (s->local || lab_may_add(s->role));
}

static int is_connected(const lab_newmodel *p) {
    return p->app->status && p->app->status->connection == LAB_CONNECTION_CONNECTED;
}

/* ------------------------------------------------------------- the command */

/* the model as the form has it now, to free (lab_wish_free) */
static void read_wish(const lab_newmodel *p, lab_wish *w) {
    memset(w, 0, sizeof *w);
    lab_spec_command(&p->spec, &w->command);
    lab_wish_set(w, lab_entry_text(&p->name), p->is_local ? lab_entry_text(&p->folder) : "");
    w->overwrite = *lab_entry_text(&p->overwrite) != '\0';
    w->is_local = p->is_local;
}

static void show_command(lab_newmodel *p) {
    lab_wish w;
    char *line;
    read_wish(p, &w);
    line = w.command.is_broken ? NULL : lab_spec_line(&w);
    lab_command_box_show(&p->command, line);
    free(line);
    lab_wish_free(&w);
}

/* ------------------------------------------------------------- the checks */

static void say(lab_newmodel *p, const char *text, nodis_color color) {
    lab_str(p->outcome, "text", text);
    lab_color(p->outcome, "color", color);
}

/* another model of the project has the name; NULL: none does, or it is not known */
static const lab_stored *find_taken(const lab_newmodel *p, const char *name) {
    const lab_models *m = p->app->status ? p->app->status->models : NULL;
    size_t i;
    for (i = 0; m && i < m->count; i++)
        if (!strcmp(m->all[i].name, name)) return &m->all[i];
    return NULL;
}

/* 0 = the name is right; -1 = why says why not ("": there is none yet) */
static int name_problem(const lab_newmodel *p, char **why) {
    const char *name = lab_entry_text(&p->name);
    const lab_stored *taken = p->is_local ? NULL : find_taken(p, name);
    int overwrites = *lab_entry_text(&p->overwrite) != '\0';
    free(*why);
    *why = NULL; /* ("": there is none yet) */
    if (!*name) return p->is_local || overwrites ? -1 : 0; /* (a server gives it one) */
    if (lab_name_problem(name, why)) return -1;
    if (taken && !lab_may_change(p->app->status, p->app->status->role, taken->owner)) {
        lab_say(why, "%s has a model of that name: choose another", taken->owner);
        return -1;
    }
    if ((!taken && !(p->is_local && p->checked.is_taken)) || overwrites) return 0;
    lab_say(why, "There is a model of that name: choose another, or overwrite it");
    return -1;
}

/* Put what is wrong beside what it is about. part LAB_PART_NONE and "": nothing is wrong. */
static void show_problem(lab_newmodel *p, int part, const char *why) {
    size_t i;
    lab_entry_say(&p->size, part == LAB_PART_SIZE ? why : "");
    lab_entry_say(&p->image, part == LAB_PART_IMAGE ? why : "");
    for (i = 0; i < LAB_OPTION_COUNT; i++)
        lab_entry_say(&p->options[i], part == LAB_PART_OPTION + (int)i ? why : "");
    lab_layerform_say(&p->layers, part >= 0 && part < LAB_PART_OPTION ? part : -1, why);
    if (part >= LAB_PART_OPTION && strcmp(lab_options[part - LAB_PART_OPTION].group, "Vocabulary") &&
        strcmp(lab_options[part - LAB_PART_OPTION].group, "Writing"))
        lab_check(nodis_node_set_state(p->training, NODIS_STATE_OPEN));
}

/* "17 parameters · 68 B of weights · training in batches of 32 takes 17.0 KiB more", and then `more`: whole, to free
 * (NULL: no memory; round 5c had 1400 bytes) */
static char *describe(const lab_checked *c, const char *more) {
    char count[32], weights[32], training[32], *weighs = NULL, *trains = NULL, *out = NULL;
    lab_format_count(c->params, count, sizeof count);
    lab_format_bytes(c->weights, weights, sizeof weights);
    lab_format_bytes(c->training, training, sizeof training);
    if (c->weights >= 0) lab_say(&weighs, " · %s of weights", weights);
    if (c->training >= 0) lab_say(&trains, " · training in batches of %" PRId64 " takes %s more", c->batch, training);
    if (c->params < 0) lab_say(&out, "%s%s%s%s", c->uncounted, lab_or_none(weighs), lab_or_none(trains), more);
    else lab_say(&out, "%s parameter%s%s%s%s", count, c->params == 1 ? "" : "s", lab_or_none(weighs), lab_or_none(trains),
                 more);
    free(weighs);
    free(trains);
    return out;
}

/* what is wrong with the model, for one who may not see the part of the form that it is about; to free (NULL: no
 * memory) */
static char *say_where(const lab_newmodel *p) {
    const char *error = lab_or_none(p->checked.error);
    char where[64] = "", *out = NULL;
    int part = p->checked.part;
    if (part >= 0 && part < LAB_PART_OPTION) lab_layerform_name(&p->layers, part, where, sizeof where);
    else if (part >= LAB_PART_OPTION && strncmp(error, lab_options[part - LAB_PART_OPTION].label,
                                                strlen(lab_options[part - LAB_PART_OPTION].label)))
        snprintf(where, sizeof where, "%s", lab_options[part - LAB_PART_OPTION].label);
    lab_say(&out, "%s%s%s", where, *where ? ": " : "", error); /* (whole: round 5c cut it at 200 bytes) */
    return out;
}

/* what is known of the model, and whether it can be made now */
static void show_outcome(lab_newmodel *p) {
    const nodis_theme *t = theme_of(p);
    char *why = NULL, *text = NULL; /* (whole: round 5c had 300 and 1400 bytes) */
    int is_named = !name_problem(p, &why);
    int is_busy = p->is_creating || !p->is_known;
    lab_enable(p->save_preset, p->is_known && p->checked.is_valid);
    lab_entry_say(&p->name, lab_or_none(why));
    lab_place(nodis_node_parent(p->outcome), p->busy, p->outcome, is_busy);
    lab_place(nodis_node_parent(p->outcome), p->create, NULL, may_create(p));
    lab_enable(p->create, !is_busy && p->checked.is_valid && is_named && is_connected(p));
    if (p->is_creating) {
        free(why);
        return; /* (that says how far it is) */
    }
    if (!p->is_known) {
        say(p, "Checking…", t->text_muted);
    } else if (!p->checked.is_valid) {
        char *where = say_where(p);
        say(p, where ? where : "Out of memory", t->danger_text);
        free(where);
    } else if (p->checked.error) { /* it can be made, but was not */
        say(p, p->checked.error, t->danger_text);
    } else {
        text = describe(&p->checked, !may_create(p) ? " · Your role in this project only reads: it cannot make models"
                                     : is_named     ? ""
                                     : lab_or_none(why)[0] ? " · It needs another name"
                                                           : " · It needs a name");
        say(p, text ? text : "Out of memory", t->text);
    }
    free(text);
    free(why);
}

/* the settings that a model gets where nothing is written */
static void show_defaults(lab_newmodel *p, const lab_checked *c) {
    size_t i, k;
    for (i = 0; i < LAB_OPTION_COUNT; i++) {
        char *text = NULL; /* (whole) */
        if (*lab_entry_text(&p->options[i])) continue; /* (then the setting is that) */
        for (k = 0; k < c->setting_count && strcmp(c->settings[k].name, lab_option_name(i)); k++) {
        }
        if (k == c->setting_count || !c->settings[k].value || !c->settings[k].value[0]) continue;
        if (lab_options[i].type == LAB_FIELD_TEXT && !strcmp(c->settings[k].value, "none")) continue; /* (as said) */
        if (lab_options[i].type == LAB_FIELD_CHOICE) lab_say(&text, "Default: %s", c->settings[k].value);
        else lab_say(&text, "%s", c->settings[k].value);
        if (text) lab_entry_set_default(&p->options[i], text);
        free(text);
    }
}

static void change(lab_newmodel *p);

static void on_checked(const lab_checked *c, void *user) {
    lab_newmodel *p = user;
    if (p->timer) return; /* it is another model again */
    if (!c->is_valid && lab_layerform_follow(&p->layers, c->outputs)) {
        change(p);
        return;
    }
    p->is_known = 1;
    free(p->checked.error);
    p->checked = *c;
    p->checked.settings = NULL;
    p->checked.setting_count = 0;
    p->checked.error = NULL;
    if (c->error && lab_say(&p->checked.error, "%s", c->error)) lab_say(&p->checked.error, "Out of memory");
    show_problem(p, c->is_valid ? LAB_PART_NONE : c->part, c->is_valid ? "" : lab_or_none(c->error));
    if (c->is_valid) {
        lab_layerform_learn(&p->layers);
        show_defaults(p, c);
    }
    show_outcome(p);
}

static void check(nodis_window *win, uint64_t id, void *user) {
    lab_newmodel *p = user;
    lab_checked c = {0};
    lab_wish w;
    char *why = NULL; /* (Lab's own words about the form, with what was typed: whole, round 5c had 1200 bytes) */
    (void)win, (void)id;
    p->timer = 0;
    if (lab_spec_problem(&p->spec, &c.part, &why)) {
        c.error = why ? why : "Out of memory";
        on_checked(&c, p);
        free(why);
        return;
    }
    read_wish(p, &w);
    lab_backend_check(p->app->backend, &w, on_checked, p);
    lab_wish_free(&w);
}

/* The form has changed: the command is another one, and it is checked when the user pauses. */
static void change(lab_newmodel *p) {
    p->is_known = 0;
    p->is_changed = 1;
    show_command(p);
    if (p->timer) lab_check(nodis_window_cancel_timer(p->app->win, p->timer));
    p->timer = 0;
    if (p->app->pages.current == LAB_PAGE_NEW_MODEL && p->app->backend) /* (else when it opens) */
        lab_check(nodis_window_set_timer(p->app->win, CHECK_MS, 0, check, p, &p->timer));
    show_outcome(p);
}

/* --------------------------------------------------------------- the form */

/* Show the fields that this kind of model has. */
static void arrange(lab_newmodel *p) {
    static const lab_model_kind kinds_of_text[] = {LAB_MODEL_TEXT, LAB_MODEL_JOIN, LAB_MODEL_DIFFUSION};
    int is_text = 0, writes, has_join = lab_model_has_join(p->spec.kind);
    nodis_node *fields = nodis_node_parent(p->kind.view), *n = NULL;
    size_t i;
    for (i = 0; i < sizeof kinds_of_text / sizeof *kinds_of_text; i++) is_text |= p->spec.kind == kinds_of_text[i];
    writes = is_text && p->spec.kind != LAB_MODEL_DIFFUSION;
    lab_str(nodis_node_first_child(p->size.view), "text", lab_model_input_name(p->spec.kind));
    lab_place(fields, p->image.view, NULL, has_join);
    lab_place(fields, p->first.view, NULL, p->spec.kind == LAB_MODEL_DIFFUSION);
    lab_place(fields, p->folder.view, NULL, p->is_local);
    n = nodis_node_parent(p->training);
    n = nodis_node_parent(n);
    lab_place(n, p->writing.panel, nodis_node_parent(p->training), writes);
    lab_place(n, p->vocabulary.panel, writes ? p->writing.panel : nodis_node_parent(p->training), is_text);
    for (i = 0; i < LAB_OPTION_COUNT; i++) { /* (only some of the training's come and go) */
        size_t next = i + 1;
        nodis_node *before = NULL;
        if (strcmp(lab_options[i].group, "Batches and epochs") && !lab_option_needs_bpe(i)) continue;
        while (next < LAB_OPTION_COUNT && !nodis_node_parent(p->options[next].view)) next++;
        if (next < LAB_OPTION_COUNT) before = p->options[next].view;
        if (before) lab_place(nodis_node_parent(before), p->options[i].view, before, lab_option_fits(&p->spec, i));
    }
}

/* Fill the fields from the spec: it is another model. */
static void fill(lab_newmodel *p) {
    const lab_spec_body *b = &p->spec.bodies[p->spec.kind];
    char kind[8];
    size_t i;
    snprintf(kind, sizeof kind, "%d", (int)p->spec.kind);
    lab_entry_set(&p->kind, kind, "");
    lab_entry_set(&p->size, lab_or_none(b->size), "");
    lab_entry_set(&p->image, lab_or_none(b->image), "");
    lab_entry_set(&p->first, b->image_first ? "image" : "text", "");
    for (i = 0; i < LAB_OPTION_COUNT; i++)
        lab_entry_set(&p->options[i], lab_or_none(p->spec.options[i].text), lab_or_none(p->spec.options[i].more));
    arrange(p);
    show_problem(p, LAB_PART_NONE, "");
    lab_layerform_reset(&p->layers);
}

static void on_layers(void *user) { change(user); }

/* what the chosen preset is for, or else `text` */
static void show_preset(lab_newmodel *p, const char *text) {
    const char *name = lab_entry_text(&p->preset);
    char *about = NULL; /* (whole) */
    size_t i;
    for (i = 0; i < p->preset_count && strcmp(p->all_presets[i].name, name); i++) {
    }
    if (*name && !*text && i < p->preset_count &&
        !lab_say(&about, "%s%s%s", p->all_presets[i].summary,
                 *p->all_presets[i].summary && p->all_presets[i].is_edited ? " · " : "",
                 p->all_presets[i].is_edited ? "This is your edited copy: NeuroMZ comes with another version" : ""))
        text = about;
    lab_str(p->about_preset, "text", text);
    lab_place(nodis_node_parent(nodis_node_parent(p->kind.view)), p->about_preset, NULL, *text != '\0');
    free(about);
    lab_place(nodis_node_parent(p->save_preset), p->delete_preset, NULL, *name != '\0');
}

static void on_kind(void *user) {
    lab_newmodel *p = user;
    p->spec.kind = (lab_model_kind)atoi(lab_entry_text(&p->kind));
    lab_entry_set(&p->preset, "", "");
    show_preset(p, "");
    fill(p);
    change(p);
}

static void on_input(void *user) {
    lab_newmodel *p = user;
    lab_spec_body *b = &p->spec.bodies[p->spec.kind];
    lab_held_set(&b->size, lab_entry_text(&p->size)); /* (whole; what it was is let go) */
    lab_held_set(&b->image, lab_entry_text(&p->image));
    b->image_first = p->spec.kind == LAB_MODEL_JOIN || !strcmp(lab_entry_text(&p->first), "image");
    change(p);
}

static void on_option(void *user) {
    lab_newmodel *p = user;
    size_t i;
    for (i = 0; i < LAB_OPTION_COUNT; i++) {
        lab_option_value *v = &p->spec.options[i];
        lab_option_value_set(v, lab_entry_text(&p->options[i]), lab_entry_more(&p->options[i])); /* (whole) */
    }
    arrange(p); /* (round 6a: the options of BPE come with --bpe N) */
    change(p);
}

/* The name says nothing about the model, but the folder has other files. */
static void on_name(void *user) { change(user); }

static void on_preset(void *user) {
    lab_newmodel *p = user;
    const char *name = lab_entry_text(&p->preset);
    lab_command c = {0};
    char *why = NULL; /* (whole: round 5c had 300 bytes) */
    show_preset(p, "");
    if (!*name) return;
    if (lab_presets_read(name, &c)) {
        lab_entry_say(&p->preset, "The file of this preset cannot be read");
    } else if (lab_spec_read(&p->spec, &c, &why)) {
        lab_entry_say(&p->preset, why ? why : "Out of memory");
    } else {
        fill(p);
        change(p);
        lab_entry_say(&p->preset, "");
    }
    free(why);
    lab_command_free(&c);
}

/* The presets there are, which the neuromz program may have changed since; one of them is chosen, without its model. */
static void read_presets(lab_newmodel *p, const char *wanted, const char *text) {
    lab_preset *old = p->all_presets;
    lab_choice *choices;
    size_t i, old_count = p->preset_count, count = lab_presets_list(&p->all_presets);
    nodis_node *n;
    char *chosen = NULL; /* (whole; wanted may be a name in the old list) */
    if (!lab_copy_text(&chosen, wanted)) chosen = NULL;
    while ((n = nodis_node_next_sibling(nodis_node_first_child(p->preset.control))) != NULL) nodis_node_free(n);
    choices = realloc(p->presets, (count + 1) * sizeof *choices); /* (every one) */
    if (choices) p->presets = choices;
    if (!choices) { /* (no memory: none is offered) */
        lab_presets_free(p->all_presets, count);
        p->all_presets = NULL;
        count = 0;
    }
    for (i = 0; i < count; i++) {
        p->presets[i].value = p->presets[i].text = p->all_presets[i].name;
        n = lab_node(p->preset.control, "option");
        lab_str(n, "value", p->presets[i].value);
        lab_str(n, "text", p->presets[i].text);
    }
    if (p->presets) p->presets[count].value = NULL;
    p->preset_field.choices = p->presets ? p->presets : no_presets;
    p->preset_count = count;
    for (i = 0; i < count && strcmp(p->all_presets[i].name, lab_or_none(chosen)); i++) {
    }
    lab_entry_set(&p->preset, i < count ? chosen : "", "");
    show_preset(p, text);
    lab_place(nodis_node_parent(p->kind.view), p->preset.view, p->name.view, count > 0);
    lab_presets_free(old, old_count);
    free(chosen);
}

static void on_presets_changed(void *user, const char *chosen, const char *text) { read_presets(user, chosen, text); }

static void on_save_preset(nodis_event *ev, void *user) {
    lab_newmodel *p = user;
    lab_wish w;
    (void)ev;
    read_wish(p, &w);
    lab_preset_save_open(&p->forms, &w.command, lab_entry_text(&p->preset));
    lab_wish_free(&w);
}

static void on_restore_presets(nodis_event *ev, void *user) {
    (void)ev;
    lab_preset_restore_open(&((lab_newmodel *)user)->forms);
}

static void on_delete_preset(nodis_event *ev, void *user) {
    lab_newmodel *p = user;
    (void)ev;
    lab_preset_ask_delete(&p->forms, lab_entry_text(&p->preset));
}

/* ------------------------------------------------------------ making it */

static void on_progress(long long done, long long size, void *user) {
    lab_newmodel *p = user;
    char text[200], sent[32], all[32];
    lab_format_bytes(done, sent, sizeof sent);
    lab_format_bytes(size, all, sizeof all);
    if (size) snprintf(text, sizeof text, "Sending the text of the vocabulary: %s of %s", sent, all);
    else snprintf(text, sizeof text, "Creating the model…");
    say(p, text, theme_of(p)->text_muted);
}

static void on_made(const char *error, int part, const char *name, const char *explained, void *user) {
    lab_newmodel *p = user;
    p->is_creating = 0;
    if (!error) {
        lab_entry_set(&p->name, "", ""); /* (the next one is another) */
        lab_entry_set(&p->overwrite, "", "");
        change(p);
        if (p->app->pages.current != LAB_PAGE_NEW_MODEL) return; /* the user is at something else */
        if (p->is_local) lab_app_open_file(p->app, lab_or_none(p->created_in), name);
        else lab_app_open_model(p->app, name);
        lab_model_view_explain(&p->app->models.one, explained);
        return;
    }
    if (p->is_known && error != p->checked.error) lab_say(&p->checked.error, "%s", error); /* (whole) */
    if (!p->is_changed && part != LAB_PART_NAME) show_problem(p, part, error);
    show_outcome(p);
    if (!p->is_changed && part == LAB_PART_NAME) lab_entry_say(&p->name, error);
}

static void on_create(nodis_event *ev, void *user) {
    lab_newmodel *p = user;
    lab_wish w;
    (void)ev;
    if (p->is_creating || (nodis_node_state(p->create) & NODIS_STATE_DISABLED)) return;
    read_wish(p, &w);
    p->is_creating = 1;
    p->is_changed = 0;
    free(p->checked.error);
    p->checked.error = NULL;
    free(p->created_in);
    if (!lab_copy_text(&p->created_in, w.folder)) p->created_in = NULL;
    say(p, "Creating the model…", theme_of(p)->text_muted);
    show_outcome(p);
    lab_backend_create(p->app->backend, &w, on_progress, on_made, p);
    lab_wish_free(&w);
}

/* --------------------------------------------------------------- building */

static void on_back(nodis_event *ev, void *user) {
    lab_newmodel *p = user;
    (void)ev;
    lab_app_show(p->app, LAB_PAGE_MODELS);
}

/* The cards are one under the other, each as high as it needs. */
static void add_card(nodis_node *content, lab_card *c) {
    lab_num(c->panel, "grow", 0);
    lab_attach(content, c->panel);
}

static void build_model(lab_newmodel *p, nodis_node *content, const nodis_theme *t) {
    static lab_choice kinds[LAB_MODEL_KIND_COUNT + 1];
    static char numbers[LAB_MODEL_KIND_COUNT][12];
    static const lab_choice firsts[] = {
        {"text", "The text", NULL, NULL}, {"image", "The image", NULL, NULL}, {NULL, NULL, NULL, NULL}};
    static const lab_field kind = {LAB_FIELD_CHOICE, "", "Kind", NULL, kinds, NULL, NULL, 0},
                           size = {LAB_FIELD_TEXT, "", "", "", NULL, NULL, NULL, 0},
                           image = {LAB_FIELD_TEXT, "", "Image: channels x h x w", "3x32x32", NULL, NULL, NULL, 0},
                           first = {LAB_FIELD_CHOICE, "", "Comes first", NULL, firsts, NULL, NULL, 0},
                           name = {LAB_FIELD_TEXT, "", "Name", "", NULL, NULL, NULL, 0},
                           overwrite = {LAB_FIELD_FLAG, "", "Overwrite", NULL, NULL, NULL, NULL, 0},
                           folder = {LAB_FIELD_FILE, "", "Folder of its file", LAB_ENTRY_FOLDER, NULL, NULL, NULL, 0};
    static lab_field preset = {LAB_FIELD_CHOICE, "", "Start from a preset", "None", NULL, NULL, NULL, 0};
    nodis_window *win = p->app->win;
    lab_card card;
    nodis_node *fields;
    char *here = SDL_GetCurrentDirectory();
    int i;
    for (i = 0; i < LAB_MODEL_KIND_COUNT; i++) {
        snprintf(numbers[i], sizeof numbers[i], "%d", i);
        kinds[i].value = numbers[i];
        kinds[i].text = lab_model_kind_name((lab_model_kind)i);
    }
    p->preset_field = preset;
    p->preset_field.choices = p->presets ? p->presets : no_presets;
    lab_card_build(&card, "Model", t);
    add_card(content, &card);
    fields = lab_entries(card.body, t);
    lab_entry_build(&p->kind, fields, &kind, win, on_kind, p);
    lab_entry_build(&p->preset, fields, &p->preset_field, win, on_preset, p);
    lab_entry_build(&p->name, fields, &name, win, on_name, p);
    lab_entry_build(&p->overwrite, fields, &overwrite, win, on_name, p);
    lab_entry_build(&p->size, fields, &size, win, on_input, p);
    lab_entry_build(&p->image, fields, &image, win, on_input, p);
    lab_entry_build(&p->first, fields, &first, win, on_input, p);
    lab_entry_build(&p->folder, fields, &folder, win, on_name, p);
    lab_entry_set(&p->folder, here ? here : "", "");
    p->about_preset = lab_paragraph(card.body, "", t->text_muted);
    lab_detach(p->about_preset);
    SDL_free(here);
}

/* the options of a group, in a row that wraps */
static void build_options(lab_newmodel *p, nodis_node *parent, const char *group, const nodis_theme *t) {
    nodis_node *fields = lab_entries(parent, t);
    size_t i;
    for (i = 0; i < LAB_OPTION_COUNT; i++)
        if (!strcmp(lab_options[i].group, group))
            lab_entry_build(&p->options[i], fields, &lab_options[i], p->app->win, on_option, p);
}

static void build_training(lab_newmodel *p, nodis_node *content, const nodis_theme *t) {
    static const char *const groups[] = {"Training", "Learning rate", "Batches and epochs"};
    nodis_node *panel = lab_node(content, "panel");
    size_t i;
    p->training = lab_node(panel, "collapsible");
    lab_str(p->training, "title", "How it is trained: the settings that it keeps");
    lab_num(p->training, "padding_left", 0);
    lab_num(p->training, "padding_right", 0);
    lab_num(p->training, "gap", t->spacing[3]);
    for (i = 0; i < sizeof groups / sizeof *groups; i++) {
        lab_heading(p->training, groups[i], t->font_normal);
        build_options(p, p->training, groups[i], t);
    }
}

static void build_foot(lab_newmodel *p, nodis_node *page, const nodis_theme *t) {
    nodis_node *foot = lab_node(page, "foot"), *row;
    lab_num(foot, "padding", t->spacing[5]);
    lab_num(foot, "padding_top", t->spacing[3] + LAB_LINE);
    lab_num(foot, "padding_bottom", t->spacing[3]);
    lab_num(foot, "gap", t->spacing[2]);
    lab_border(foot, "border_top", t);
    lab_command_box_build(&p->command, p->app->win, page, foot, nodis_node_first_child(p->scroll), NULL);
    lab_str(p->command.title, "text", "The same command in the neuromz program");
    row = lab_row(foot, "row");
    lab_num(row, "gap", t->spacing[2]);
    p->busy = lab_node(row, "spinner");
    lab_num(p->busy, "size", SPINNER_SIZE);
    p->outcome = lab_paragraph(row, "", t->text_muted);
    lab_num(p->outcome, "grow", 1);
    lab_num(p->outcome, "min_width", 0);
    p->create = lab_node(row, "button");
    lab_str(p->create, "text", "Create");
    lab_on_click(p->create, on_create, p);
}

void lab_newmodel_build(lab_newmodel *p, struct lab_app *app, nodis_node *page, const nodis_theme *t) {
    nodis_node *head, *content, *space;
    p->app = p->forms.app = app;
    p->forms.done = on_presets_changed;
    p->forms.user = p;
    if (lab_spec_init(&p->spec)) lab_check(NODIS_ERR_NOMEM);
    lab_clear(page); /* the title it had before */
    head = lab_page_head(page, t);
    lab_num(head, "gap", t->spacing[2]);
    p->back = lab_step(head, lab_page_title(LAB_PAGE_MODELS), t);
    lab_on_click(p->back, on_back, p);
    lab_label(head, lab_page_title(LAB_PAGE_NEW_MODEL));
    space = lab_node(head, "space");
    lab_num(space, "grow", 1);
    p->save_preset = lab_quiet_button(head, "Save as preset…");
    lab_on_click(p->save_preset, on_save_preset, p);
    p->restore_presets = lab_quiet_button(head, "Restore presets…");
    lab_on_click(p->restore_presets, on_restore_presets, p);
    p->delete_preset = lab_quiet_button(head, "Delete preset…");
    lab_str(p->delete_preset, "variant", "danger");
    lab_on_click(p->delete_preset, on_delete_preset, p);
    lab_detach(p->delete_preset);
    p->scroll = lab_node(page, "scroll");
    lab_num(p->scroll, "grow", 1);
    content = lab_page_content(p->scroll, t);
    build_model(p, content, t);
    lab_layerform_build(&p->layers, content, app->win, &p->spec, on_layers, p);
    lab_card_build(&p->vocabulary, "Vocabulary", t);
    add_card(content, &p->vocabulary);
    build_options(p, p->vocabulary.body, "Vocabulary", t);
    lab_card_build(&p->writing, "Writing: what it keeps for generating text", t);
    add_card(content, &p->writing);
    build_options(p, p->writing.body, "Writing", t);
    build_training(p, content, t);
    build_foot(p, page, t);
    fill(p);
    change(p);
}

static void free_entry(lab_entry *e) {
    nodis_node *view = e->view;
    lab_entry_free(e);
    if (view && !nodis_node_parent(view)) nodis_node_free(view);
}

void lab_newmodel_free(lab_newmodel *p) {
    lab_entry *all[] = {&p->kind, &p->preset, &p->name, &p->folder, &p->size, &p->image, &p->first, &p->overwrite};
    size_t i;
    for (i = 0; i < sizeof all / sizeof *all; i++) free_entry(all[i]);
    for (i = 0; i < LAB_OPTION_COUNT; i++) free_entry(&p->options[i]);
    free(p->checked.error);
    p->checked.error = NULL;
    free(p->created_in);
    p->created_in = NULL;
    lab_layerform_free(&p->layers);
    if (!nodis_node_parent(p->vocabulary.panel)) nodis_node_free(p->vocabulary.panel);
    if (!nodis_node_parent(p->writing.panel)) nodis_node_free(p->writing.panel);
    if (!nodis_node_parent(p->busy)) nodis_node_free(p->busy);
    if (!nodis_node_parent(p->create)) nodis_node_free(p->create);
    lab_command_box_free(&p->command);
    lab_spec_free(&p->spec);
    lab_presets_free(p->all_presets, p->preset_count);
    p->all_presets = NULL;
    p->preset_count = 0;
    free(p->presets);
    p->presets = NULL;
    if (!nodis_node_parent(p->delete_preset)) nodis_node_free(p->delete_preset);
    if (!nodis_node_parent(p->about_preset)) nodis_node_free(p->about_preset);
    lab_presetforms_free(&p->forms);
}

/* ---------------------------------------------------------------- showing */

void lab_newmodel_show(lab_newmodel *p, const lab_status *s) {
    int is_other = strcmp(lab_or_none(p->profile), lab_or_none(s->profile)) || p->is_local != s->local;
    int lacks = !s->local && !s->can.vocab_review; /* (round 6a: an older server knows no rules of a BPE) */
    if (lacks != p->spec.lacks_bpe_rules) {
        p->spec.lacks_bpe_rules = lacks;
        if (!is_other) arrange(p), change(p);
    }
    if (is_other || s->connection == LAB_CONNECTION_CONNECTING) p->is_creating = 0;
    if (is_other) {
        lab_held_set(&p->profile, lab_or_none(s->profile));
        p->is_local = s->local;
        lab_entry_set_default(&p->name, s->local ? "Needed" : "The server gives it one");
        lab_str(p->command.title, "text", s->local ? "The same command in the neuromz program, in that folder"
                                                   : "The same command in the neuromz program");
        arrange(p);
        change(p);
    }
    show_outcome(p);
}

void lab_newmodel_open(lab_newmodel *p) {
    char *why = NULL, *chosen = NULL; /* (whole: round 5c had 1400 bytes for the layer's words, and a name's size) */
    lab_presets_prepare(&why);
    if (!lab_copy_text(&chosen, lab_entry_text(&p->preset))) chosen = NULL; /* (a copy: the list is made again) */
    read_presets(p, lab_or_none(chosen), lab_or_none(why));
    free(chosen);
    free(why);
    if (!p->is_known && !p->timer) change(p); /* (it is checked only while it shows) */
}
