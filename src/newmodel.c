/* newmodel.c — the New model page. What is typed goes into a lab_spec (spec.c), which writes the command; the backend
 * asks NeuroMZ's own library whether that is right, a moment after the last change. The command, what the check says
 * and the button that makes the model stay in view under the form. */
#include "newmodel.h"

#include "app.h"
#include "backend/name.h"
#include "backend/rights.h"
#include "format.h"
#include "ui.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK_MS 250 /* after the last change */
#define COMMAND_HEIGHT 62 /* three rows of it, */
#define COMMAND_LOW 30    /* and one in a page lower than this: */
#define LOW_PAGE 420
#define SHORT_ERROR 200   /* what is said beside a field is not said in full again under the form */
#define SPINNER_SIZE 16
#define MOST_PRESETS (sizeof(((lab_newmodel *)0)->presets) / sizeof(lab_choice) - 1)

static const nodis_theme *theme_of(const lab_newmodel *p) { return nodis_window_theme(p->app->win); }

static int may_create(const lab_newmodel *p) {
    const lab_status *s = p->app->status;
    return s && (s->local || lab_may_add(s->role));
}

static int is_connected(const lab_newmodel *p) {
    return p->app->status && p->app->status->connection == LAB_CONNECTION_CONNECTED;
}

/* ------------------------------------------------------------- the command */

/* the model as the form has it now, to free with its command */
static void read_wish(const lab_newmodel *p, lab_wish *w) {
    memset(w, 0, sizeof *w);
    lab_spec_command(&p->spec, &w->command);
    snprintf(w->name, sizeof w->name, "%s", lab_entry_text(&p->name));
    w->overwrite = *lab_entry_text(&p->overwrite) != '\0';
    w->is_local = p->is_local;
    if (p->is_local) snprintf(w->folder, sizeof w->folder, "%s", lab_entry_text(&p->folder));
}

static void show_command(lab_newmodel *p) {
    lab_wish w;
    char *line;
    read_wish(p, &w);
    line = w.command.is_broken ? NULL : lab_spec_line(&w);
    lab_check(line ? nodis_textview_set_text(p->command, line) : NODIS_ERR_NOMEM);
    free(line);
    lab_command_free(&w.command);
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
static int name_problem(const lab_newmodel *p, char *why, size_t n) {
    const char *name = lab_entry_text(&p->name);
    const lab_stored *taken = p->is_local ? NULL : find_taken(p, name);
    int overwrites = *lab_entry_text(&p->overwrite) != '\0';
    *why = '\0';
    if (!*name) return p->is_local || overwrites ? -1 : 0; /* (a server gives it one) */
    if (lab_name_problem(name, why, n)) return -1;
    if (taken && !lab_may_change(p->app->status, p->app->status->role, taken->owner)) {
        snprintf(why, n, "%s has a model of that name: choose another", taken->owner);
        return -1;
    }
    if ((!taken && !(p->is_local && p->checked.is_taken)) || overwrites) return 0;
    snprintf(why, n, "There is a model of that name: choose another, or overwrite it");
    return -1;
}

/* The option that is written at the start of a text: *n gets its length. LAB_OPTION_COUNT: none is. */
static size_t option_at(const char *text, size_t *n) {
    size_t i;
    *n = strcspn(text, " :,;)");
    for (i = 0; i < LAB_OPTION_COUNT; i++) {
        const lab_field *f = &lab_options[i];
        const lab_choice *c;
        if (*n > 2 && !strncmp(text, f->key, *n) && !f->key[*n]) return i;
        for (c = !*f->key ? f->choices : NULL; c && c->value; c++)
            if (*n > 2 && !strncmp(text, c->value, *n) && !c->value[*n]) return i;
    }
    return i;
}

/* An error with the names that the options have in the form: "--lr needs a positive number", "it needs --vocab FILE".
 * An option with a value of its own, "--vocab ascii", is a piece of the command, and stays as it is. */
static void name_options(const char *error, char *out, size_t n) {
    const char *at = error;
    size_t used = 0;
    *out = '\0';
    while (*at && used + 1 < n) {
        size_t length, i = strncmp(at, "--", 2) ? LAB_OPTION_COUNT : option_at(at, &length);
        size_t stands_for = i < LAB_OPTION_COUNT && at[length] == ' ' ? strspn(at + length + 1, "NFILEDR|") : 0;
        if (stands_for && !strchr(" :,;)", at[length + 1 + stands_for])) stands_for = 0;
        if (i == LAB_OPTION_COUNT || (at != error && !stands_for)) {
            out[used++] = *at++;
            out[used] = '\0';
            continue;
        }
        snprintf(out + used, n - used, at == error ? "%s" : "'%s'", lab_options[i].label);
        used += strlen(out + used);
        at += length + (stands_for ? 1 + stands_for : 0);
    }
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

/* "17 parameters · 68 B of weights · training in batches of 32 takes 17.0 KiB more" */
static void describe(const lab_checked *c, char *out, size_t n) {
    char count[32], weights[32], training[32];
    size_t used = 0;
    lab_format_count(c->params, count, sizeof count);
    lab_format_bytes(c->weights, weights, sizeof weights);
    lab_format_bytes(c->training, training, sizeof training);
    if (c->params < 0) used = (size_t)snprintf(out, n, "%s", c->uncounted);
    else used = (size_t)snprintf(out, n, "%s parameter%s", count, c->params == 1 ? "" : "s");
    if (c->weights >= 0) used += (size_t)snprintf(out + used, n - used, " · %s of weights", weights);
    if (c->training >= 0)
        snprintf(out + used, n - used, " · training in batches of %d takes %s more", c->batch, training);
}

/* what is wrong with the model, for one who may not see the part of the form that it is about */
static void say_where(const lab_newmodel *p, char *out, size_t n) {
    char where[64] = "", error[sizeof p->checked.error + 200];
    int part = p->checked.part;
    name_options(p->checked.error, error, sizeof error);
    if (part >= 0 && part < LAB_PART_OPTION) lab_layerform_name(&p->layers, part, where, sizeof where);
    else if (part >= LAB_PART_OPTION && strncmp(error, lab_options[part - LAB_PART_OPTION].label,
                                                strlen(lab_options[part - LAB_PART_OPTION].label)))
        snprintf(where, sizeof where, "%s", lab_options[part - LAB_PART_OPTION].label);
    if (part != LAB_PART_NONE && strlen(error) > SHORT_ERROR) {
        size_t end = SHORT_ERROR;
        while (end && error[end] != ' ') end--;
        snprintf(error + end, sizeof error - end, " …");
    }
    snprintf(out, n, "%s%s%s", where, *where ? ": " : "", error);
}

/* what is known of the model, and whether it can be made now */
static void show_outcome(lab_newmodel *p) {
    const nodis_theme *t = theme_of(p);
    char why[300], text[1400];
    int is_named = !name_problem(p, why, sizeof why);
    int is_busy = p->is_creating || !p->is_known;
    lab_entry_say(&p->name, why);
    lab_place(nodis_node_parent(p->outcome), p->busy, p->outcome, is_busy);
    lab_place(nodis_node_parent(p->outcome), p->create, NULL, may_create(p));
    lab_enable(p->create, !is_busy && p->checked.is_valid && is_named && is_connected(p));
    if (p->is_creating) return; /* (that says how far it is) */
    if (!p->is_known) {
        say(p, "Checking…", t->text_muted);
        return;
    }
    if (!p->checked.is_valid) {
        say_where(p, text, sizeof text);
        say(p, text, lab_error_color());
        return;
    }
    if (p->checked.error[0]) { /* it can be made, but was not */
        say(p, p->checked.error, lab_error_color());
        return;
    }
    describe(&p->checked, text, sizeof text);
    if (!may_create(p))
        SDL_strlcat(text, " · Your role in this project only reads: it cannot make models", sizeof text);
    else if (!is_named) SDL_strlcat(text, *why ? " · It needs another name" : " · It needs a name", sizeof text);
    say(p, text, t->text);
}

/* the settings that a model gets where nothing is written */
static void show_defaults(lab_newmodel *p, const lab_checked *c) {
    size_t i, k;
    for (i = 0; i < LAB_OPTION_COUNT; i++) {
        char text[sizeof c->settings->value + 16];
        if (*lab_entry_text(&p->options[i])) continue; /* (then the setting is that) */
        for (k = 0; k < c->setting_count && strcmp(c->settings[k].name, lab_option_name(i)); k++) {
        }
        if (k == c->setting_count || !c->settings[k].value[0]) continue;
        if (lab_options[i].type == LAB_FIELD_TEXT && !strcmp(c->settings[k].value, "none")) continue; /* (as said) */
        if (lab_options[i].type == LAB_FIELD_CHOICE) snprintf(text, sizeof text, "Default: %s", c->settings[k].value);
        else snprintf(text, sizeof text, "%s", c->settings[k].value);
        lab_entry_set_default(&p->options[i], text);
    }
}

static void change(lab_newmodel *p);

static void on_checked(const lab_checked *c, void *user) {
    lab_newmodel *p = user;
    char text[sizeof c->error + 200];
    if (p->timer) return; /* it is another model again */
    if (!c->is_valid && lab_layerform_follow(&p->layers, c->outputs)) {
        change(p);
        return;
    }
    p->is_known = 1;
    p->checked = *c;
    p->checked.settings = NULL;
    p->checked.setting_count = 0;
    name_options(c->error, text, sizeof text);
    show_problem(p, c->is_valid ? LAB_PART_NONE : c->part, c->is_valid ? "" : text);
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
    (void)win, (void)id;
    p->timer = 0;
    if (lab_spec_problem(&p->spec, &c.part, c.error, sizeof c.error)) {
        on_checked(&c, p);
        return;
    }
    read_wish(p, &w);
    lab_backend_check(p->app->backend, &w, on_checked, p);
    lab_command_free(&w.command);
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
        if (strcmp(lab_options[i].group, "Batches and epochs")) continue;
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
    lab_entry_set(&p->size, b->size, "");
    lab_entry_set(&p->image, b->image, "");
    lab_entry_set(&p->first, b->image_first ? "image" : "text", "");
    for (i = 0; i < LAB_OPTION_COUNT; i++)
        lab_entry_set(&p->options[i], p->spec.options[i].text, p->spec.options[i].more);
    arrange(p);
    show_problem(p, LAB_PART_NONE, "");
    lab_layerform_reset(&p->layers);
}

static void on_layers(void *user) { change(user); }

static void on_kind(void *user) {
    lab_newmodel *p = user;
    p->spec.kind = (lab_model_kind)atoi(lab_entry_text(&p->kind));
    lab_entry_set(&p->preset, "", "");
    fill(p);
    change(p);
}

static void on_input(void *user) {
    lab_newmodel *p = user;
    lab_spec_body *b = &p->spec.bodies[p->spec.kind];
    snprintf(b->size, sizeof b->size, "%s", lab_entry_text(&p->size));
    snprintf(b->image, sizeof b->image, "%s", lab_entry_text(&p->image));
    b->image_first = p->spec.kind == LAB_MODEL_JOIN || !strcmp(lab_entry_text(&p->first), "image");
    change(p);
}

static void on_option(void *user) {
    lab_newmodel *p = user;
    size_t i;
    for (i = 0; i < LAB_OPTION_COUNT; i++) {
        lab_option_value *v = &p->spec.options[i];
        snprintf(v->text, sizeof v->text, "%s", lab_entry_text(&p->options[i]));
        snprintf(v->more, sizeof v->more, "%s", lab_entry_more(&p->options[i]));
    }
    change(p);
}

/* The name says nothing about the model, but the folder has other files. */
static void on_name(void *user) { change(user); }

static void on_preset(void *user) {
    lab_newmodel *p = user;
    const char *name = lab_entry_text(&p->preset);
    lab_command c = {0};
    char why[300] = "The file of this preset cannot be read";
    if (!*name) return;
    if (!lab_presets_read(name, &c) && !lab_spec_read(&p->spec, &c, why, sizeof why)) {
        *why = '\0';
        fill(p);
        change(p);
    }
    lab_entry_say(&p->preset, why);
    lab_command_free(&c);
}

/* The presets there are: the neuromz program may have written some since. */
static void read_presets(lab_newmodel *p) {
    lab_preset *old = p->all_presets;
    size_t i, count = lab_presets_list(&p->all_presets);
    nodis_node *n;
    char chosen[65];
    snprintf(chosen, sizeof chosen, "%s", lab_entry_text(&p->preset));
    while ((n = nodis_node_next_sibling(nodis_node_first_child(p->preset.control))) != NULL) nodis_node_free(n);
    if (count > MOST_PRESETS) count = MOST_PRESETS;
    for (i = 0; i < count; i++) {
        p->presets[i].value = p->presets[i].text = p->all_presets[i].name;
        n = lab_node(p->preset.control, "option");
        lab_str(n, "value", p->presets[i].value);
        lab_str(n, "text", p->presets[i].text);
    }
    p->presets[count].value = NULL;
    lab_entry_set(&p->preset, chosen, "");
    lab_place(nodis_node_parent(p->kind.view), p->preset.view, p->name.view, count > 0);
    free(old);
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

static void on_made(const char *error, int part, const char *name, void *user) {
    lab_newmodel *p = user;
    p->is_creating = 0;
    if (!error) {
        lab_entry_set(&p->name, "", ""); /* (the next one is another) */
        lab_entry_set(&p->overwrite, "", "");
        change(p);
        if (p->app->pages.current != LAB_PAGE_NEW_MODEL) return; /* the user is at something else */
        if (p->is_local) lab_app_open_file(p->app, p->created_in, name);
        else lab_app_open_model(p->app, name);
        return;
    }
    if (p->is_known) snprintf(p->checked.error, sizeof p->checked.error, "%s", error);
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
    p->checked.error[0] = '\0';
    snprintf(p->created_in, sizeof p->created_in, "%s", w.folder);
    say(p, "Creating the model…", theme_of(p)->text_muted);
    show_outcome(p);
    lab_backend_create(p->app->backend, &w, on_progress, on_made, p);
    lab_command_free(&w.command);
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
    preset.choices = p->presets;
    lab_card_build(&card, "Model", t);
    add_card(content, &card);
    fields = lab_entries(card.body, t);
    lab_entry_build(&p->kind, fields, &kind, win, on_kind, p);
    lab_entry_build(&p->preset, fields, &preset, win, on_preset, p);
    lab_entry_build(&p->name, fields, &name, win, on_name, p);
    lab_entry_build(&p->overwrite, fields, &overwrite, win, on_name, p);
    lab_entry_build(&p->size, fields, &size, win, on_input, p);
    lab_entry_build(&p->image, fields, &image, win, on_input, p);
    lab_entry_build(&p->first, fields, &first, win, on_input, p);
    lab_entry_build(&p->folder, fields, &folder, win, on_name, p);
    lab_entry_set(&p->folder, here ? here : "", "");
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

/* In a low window most of the page is for the form. */
static void on_resize(nodis_event *ev, void *user) {
    lab_newmodel *p = user;
    double height = ev->height < LOW_PAGE ? COMMAND_LOW : COMMAND_HEIGHT;
    lab_num(p->command, "height", height);
}

static void build_foot(lab_newmodel *p, nodis_node *page, const nodis_theme *t) {
    nodis_node *foot = lab_node(page, "foot"), *row;
    lab_num(foot, "padding", t->spacing[5]);
    lab_num(foot, "padding_top", t->spacing[3] + LAB_LINE);
    lab_num(foot, "padding_bottom", t->spacing[3]);
    lab_num(foot, "gap", t->spacing[2]);
    lab_border(foot, "border_top", t);
    p->command_title = lab_muted(foot, "The same command in the neuromz program", t);
    p->command = lab_node(foot, "textview");
    lab_num(p->command, "height", COMMAND_HEIGHT);
    lab_check(nodis_node_add_handler(page, NODIS_EVENT_TYPE_RESIZE, on_resize, p));
    lab_num(p->command, "font_size", t->font_small);
    lab_check(nodis_node_set_bool(p->command, "follow", 0));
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
    nodis_node *head, *content;
    p->app = app;
    if (lab_spec_init(&p->spec)) lab_check(NODIS_ERR_NOMEM);
    lab_clear(page); /* the title it had before */
    head = lab_page_head(page, t);
    lab_num(head, "gap", t->spacing[2]);
    p->back = lab_step(head, lab_page_title(LAB_PAGE_MODELS), t);
    lab_on_click(p->back, on_back, p);
    lab_label(head, lab_page_title(LAB_PAGE_NEW_MODEL));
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
    if (p->timer) lab_check(nodis_window_cancel_timer(p->app->win, p->timer));
    for (i = 0; i < sizeof all / sizeof *all; i++) free_entry(all[i]);
    for (i = 0; i < LAB_OPTION_COUNT; i++) free_entry(&p->options[i]);
    lab_layerform_free(&p->layers);
    if (!nodis_node_parent(p->vocabulary.panel)) nodis_node_free(p->vocabulary.panel);
    if (!nodis_node_parent(p->writing.panel)) nodis_node_free(p->writing.panel);
    if (!nodis_node_parent(p->busy)) nodis_node_free(p->busy);
    if (!nodis_node_parent(p->create)) nodis_node_free(p->create);
    lab_spec_free(&p->spec);
    free(p->all_presets);
}

/* ---------------------------------------------------------------- showing */

void lab_newmodel_show(lab_newmodel *p, const lab_status *s) {
    int is_other = strcmp(p->profile, s->profile) || p->is_local != s->local;
    if (is_other || s->connection == LAB_CONNECTION_CONNECTING) p->is_creating = 0;
    if (is_other) {
        snprintf(p->profile, sizeof p->profile, "%s", s->profile);
        p->is_local = s->local;
        lab_entry_set_default(&p->name, s->local ? "Needed" : "The server gives it one");
        lab_str(p->command_title, "text", s->local ? "The same command in the neuromz program, in that folder"
                                                   : "The same command in the neuromz program");
        arrange(p);
        change(p);
    }
    show_outcome(p);
}

void lab_newmodel_open(lab_newmodel *p) {
    read_presets(p);
    if (!p->is_known && !p->timer) change(p); /* (it is checked only while it shows) */
}
