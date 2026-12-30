/* layerform.c — the layers of a new model: a row for each, as the command has it, those in a res( … ) further in. The
 * chosen one has its fields under it, and the buttons that change its place. */
#include "layerform.h"

#include "backend/text.h"
#include "ui.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INDENT 24
#define TIMES_WIDTH 64

static const nodis_theme *theme_of(const lab_layerform *f) { return nodis_window_theme(f->win); }
static lab_spec_layers *layers_of(const lab_layerlist *l) { return lab_spec_layers_at(l->form->spec, l->at); }
static lab_layerlist *chosen_list(lab_layerform *f) { return &f->lists[f->at]; }
static lab_spec_layer *chosen_layer(lab_layerform *f) { return &layers_of(chosen_list(f))->all[f->chosen]; }

static int64_t *known_vocabulary(lab_layerform *f) { return &f->vocabulary[f->spec->kind]; }

static void show_list(lab_layerlist *l);

static void free_entries(lab_layerform *f) {
    while (f->entry_count) lab_entry_free(&f->entries[--f->entry_count]);
}

static nodis_node *child_at(nodis_node *parent, size_t i) {
    nodis_node *n = nodis_node_first_child(parent);
    while (n && i--) n = nodis_node_next_sibling(n);
    return n;
}

/* the number of its first layer, counted over all lists */
static int first_of(const lab_layerlist *l) {
    int i, first = 0;
    for (i = 0; i < (int)l->at; i++) first += (int)layers_of(&l->form->lists[i])->count;
    return first;
}

/* ------------------------------------------------------------- the changes */

/* The layers are others: show them, and tell. */
static void end_change(lab_layerform *f) {
    f->faulty = -1;
    show_list(chosen_list(f));
    f->changed(f->user);
}

static void choose(lab_layerform *f, lab_layers_at at, size_t i, int is_chosen) {
    lab_layers_at before = f->at;
    int was_chosen = f->is_chosen;
    free_entries(f);
    f->at = at;
    f->chosen = i;
    f->is_chosen = is_chosen;
    if (was_chosen && before != at) show_list(&f->lists[before]);
    show_list(&f->lists[at]);
}

static void on_row(nodis_event *ev, void *user) {
    lab_layerlist *l = user;
    lab_layerform *f = l->form;
    const nodis_node *row = nodis_node_parent(ev->current);
    size_t i = 0;
    while (child_at(l->rows, i) && child_at(l->rows, i) != row) i++;
    choose(f, l->at, i, !(f->is_chosen && f->at == l->at && f->chosen == i));
    lab_focus(nodis_node_first_child(child_at(l->rows, i)));
}

/* "2 · Convolution · 8:conv:k=3", whole (out->is_broken: no memory) */
static void write_row(const lab_spec_layer *x, size_t i, lab_text *out) {
    lab_text text = {0};
    lab_spec_write_layer(x, &text);
    out->n = 0;
    if (x->kind == LAB_LAYER_RES) lab_text_say(out, "%d · %s", (int)i + 1, lab_layer_types[x->kind].name);
    else lab_text_say(out, "%d · %s · %s", (int)i + 1, lab_layer_types[x->kind].name, lab_text_of(&text));
    if (text.is_broken) out->is_broken = 1;
    lab_text_free(&text);
}

/* a field of the chosen layer */
static void on_entry(void *user) {
    lab_layerform *f = user;
    lab_spec_layer *x = chosen_layer(f);
    lab_text line = {0};
    int i;
    lab_held_set(&x->number, f->entry_count ? lab_entry_text(&f->entries[0]) : ""); /* (whole; what it was is let go) */
    for (i = 1; i < f->entry_count; i++) {
        lab_value *v = &x->values[i - 1];
        lab_held_set(&v->text, lab_entry_text(&f->entries[i]));
        lab_held_set(&v->more, lab_entry_more(&f->entries[i]));
    }
    write_row(x, f->chosen, &line);
    lab_str(nodis_node_first_child(child_at(chosen_list(f)->rows, f->chosen)), "text", lab_text_of(&line));
    lab_text_free(&line);
    f->changed(f->user);
}

static void move(lab_layerform *f, int by) {
    if (!lab_layers_move(layers_of(chosen_list(f)), &f->chosen, by)) return;
    end_change(f);
    lab_focus(by < 0 ? f->up : f->down); /* (to move it again) */
}

static void on_up(nodis_event *ev, void *user) {
    (void)ev;
    move(user, -1);
}

static void on_down(nodis_event *ev, void *user) {
    (void)ev;
    move(user, 1);
}

static void on_repeat(nodis_event *ev, void *user) {
    lab_layerform *f = user;
    double times = 0;
    (void)ev;
    nodis_node_get_number(f->times, "value", &times);
    if (!(times >= 0) || times >= (double)(SIZE_MAX / 2) || /* (more than any memory has) */
        lab_layers_repeat(layers_of(chosen_list(f)), f->chosen, (size_t)times))
        lab_check(NODIS_ERR_NOMEM);
    end_change(f);
    lab_focus(nodis_node_first_child(child_at(chosen_list(f)->rows, f->chosen)));
}

static void on_remove(nodis_event *ev, void *user) {
    lab_layerform *f = user;
    lab_spec_layers *l = layers_of(chosen_list(f));
    nodis_node *next;
    (void)ev;
    lab_layers_remove(l, f->chosen);
    f->is_chosen = 0;
    end_change(f);
    next = child_at(chosen_list(f)->rows, f->chosen < l->count ? f->chosen : l->count - 1);
    lab_focus(l->count ? nodis_node_first_child(next) : chosen_list(f)->add);
}

/* ------------------------------------------------------------ a new layer */

/* A model ends with these: a new layer goes before them. */
static int is_end(lab_layer_kind kind) {
    return kind == LAB_LAYER_OUT || kind == LAB_LAYER_IMAGE_OUT || kind == LAB_LAYER_UNPATCH;
}

/* where a new layer goes in the list, and how deep: in the chosen group, after the chosen layer, or at the end */
static size_t find_place(const lab_layerlist *l, int *depth) {
    const lab_layerform *f = l->form;
    const lab_spec_layers *all = layers_of(l);
    size_t i = all->count;
    *depth = 0;
    if (f->is_chosen && f->at == l->at) {
        i = f->chosen + lab_layers_span(all, f->chosen);
        *depth = all->all[f->chosen].depth + f->adds_inside;
    }
    while (i > 0 && is_end(all->all[i - 1].kind)) i--;
    return i;
}

static void on_kind(nodis_event *ev, void *user) {
    lab_layerlist *l = user;
    lab_layerform *f = l->form;
    lab_spec_layers *all = layers_of(l);
    int64_t kind = 0;
    int depth;
    size_t i = find_place(l, &depth);
    nodis_node_get_int(ev->current, "kind", &kind);
    if (lab_layers_insert(all, i, (lab_layer_kind)kind, depth)) {
        lab_check(NODIS_ERR_NOMEM);
        return;
    }
    if (kind == LAB_LAYER_OUT) {
        char number[24]; /* (a 64-bit number) */
        snprintf(number, sizeof number, "%" PRId64, *known_vocabulary(f));
        lab_held_set(&all->all[i].number, number);
    }
    choose(f, l->at, i, 1);
    end_change(f);
    lab_focus(f->entry_count ? f->entries[0].control : f->inside);
}

static void open_menu(lab_layerlist *l, const nodis_node *button, int adds_inside) {
    lab_layerform *f = l->form;
    nodis_rect r = nodis_node_rect(button);
    int depth, kind;
    f->adds_inside = adds_inside;
    find_place(l, &depth);
    lab_clear(l->menu);
    for (kind = 0; kind < LAB_LAYER_KIND_COUNT; kind++) {
        nodis_node *n;
        if (!lab_layer_fits(f->spec, l->at, (lab_layer_kind)kind, depth)) continue;
        n = lab_node(l->menu, "menuitem");
        lab_str(n, "text", lab_layer_types[kind].name);
        lab_check(nodis_node_set_int(n, "kind", kind));
        lab_on_click(n, on_kind, l);
    }
    lab_check(nodis_window_open_menu(f->win, l->menu, r.x, r.y + r.h));
}

static void on_add(nodis_event *ev, void *user) { open_menu(user, ev->current, 0); }

static void on_add_inside(nodis_event *ev, void *user) {
    lab_layerform *f = user;
    open_menu(chosen_list(f), ev->current, 1);
}

/* ------------------------------------------------------------ the form */

static nodis_node *add_button(lab_layerform *f, nodis_node *parent, const char *text, nodis_handler_fn fn) {
    nodis_node *n = lab_quiet_button(parent, text);
    lab_on_click(n, fn, f);
    return n;
}

static void build_buttons(lab_layerform *f, nodis_node *parent, int is_group) {
    const nodis_theme *t = theme_of(f);
    nodis_node *n = lab_row(parent, "buttons"), *repeat;
    lab_check(nodis_node_set_bool(n, "flex_wrap", 1));
    lab_num(n, "gap", t->spacing[2]);
    f->inside = is_group ? add_button(f, n, "Add layer inside", on_add_inside) : NULL;
    f->up = add_button(f, n, "Move up", on_up);
    f->down = add_button(f, n, "Move down", on_down);
    repeat = lab_row(n, "repeat");
    lab_num(repeat, "gap", t->spacing[1]);
    f->repeat = add_button(f, repeat, "Repeat", on_repeat);
    f->times = lab_node(repeat, "number");
    lab_num(f->times, "width", TIMES_WIDTH + 2 * (double)t->spacing[5]);
    lab_num(f->times, "min", 1);
    lab_check(nodis_node_set_int(f->times, "decimals", 0));
    lab_num(f->times, "value", 2);
    lab_label(repeat, "times");
    f->remove = lab_danger_button(n, "Delete");
    lab_on_click(f->remove, on_remove, f);
}

/* the fields of the chosen layer, under its row */
static void build_form(lab_layerform *f, nodis_node *row) {
    const nodis_theme *t = theme_of(f);
    const lab_spec_layer *x = chosen_layer(f);
    const lab_layer_type *type = &lab_layer_types[x->kind];
    nodis_node *n = lab_node(row, "form"), *fields;
    int i;
    lab_num(n, "gap", t->spacing[3]);
    lab_num(n, "padding", t->spacing[2]);
    lab_num(n, "padding_bottom", t->spacing[3]);
    f->entry_count = 0;
    if (type->number) {
        fields = lab_entries(n, t);
        f->number.type = LAB_FIELD_TEXT;
        f->number.label = type->number;
        lab_entry_build(&f->entries[f->entry_count++], fields, &f->number, f->win, on_entry, f);
        lab_entry_set(&f->entries[0], lab_or_none(x->number), "");
        for (i = 0; type->fields[i].type; i++) {
            lab_entry *e = &f->entries[f->entry_count++];
            lab_entry_build(e, fields, &type->fields[i], f->win, on_entry, f);
            lab_entry_set(e, lab_or_none(x->values[i].text), lab_or_none(x->values[i].more));
        }
    }
    build_buttons(f, n, x->kind == LAB_LAYER_RES);
}

/* ------------------------------------------------------------ the rows */

/* what is wrong with the layer, under its button */
static void add_problem(const lab_layerform *f, nodis_node *row) {
    nodis_node *n = lab_paragraph(row, lab_or_none(f->why), theme_of(f)->danger_text);
    lab_num(n, "padding", theme_of(f)->spacing[1]);
    lab_detach(n);
    lab_place(row, n, nodis_node_next_sibling(nodis_node_first_child(row)), 1);
}

static void add_row(lab_layerlist *l, size_t i) {
    lab_layerform *f = l->form;
    const lab_spec_layer *x = &layers_of(l)->all[i];
    int is_chosen = f->is_chosen && f->at == l->at && f->chosen == i;
    lab_text line = {0};
    nodis_node *row = lab_node(l->rows, "layer"), *button;
    lab_num(row, "padding_left", INDENT * (double)x->depth);
    write_row(x, i, &line);
    button = lab_quiet_button(row, lab_text_of(&line));
    lab_text_free(&line);
    lab_str(button, "text_align", "start");
    if (is_chosen) lab_color(button, "border_color", theme_of(f)->accent);
    lab_on_click(button, on_row, l);
    if (f->faulty == first_of(l) + (int)i) add_problem(f, row);
    if (is_chosen) build_form(f, row);
}

static void show_list(lab_layerlist *l) {
    lab_layerform *f = l->form;
    size_t i;
    if (f->at == l->at) free_entries(f);
    lab_clear(l->rows);
    for (i = 0; i < layers_of(l)->count; i++) add_row(l, i);
}

/* ------------------------------------------------------------ from outside */

void lab_layerform_build(lab_layerform *f, nodis_node *parent, nodis_window *win, lab_spec *spec, lab_entry_fn changed,
                         void *user) {
    const nodis_theme *t = nodis_window_theme(win);
    int i;
    f->win = win;
    f->spec = spec;
    f->changed = changed;
    f->user = user;
    f->faulty = -1;
    for (i = 0; i < LAB_MODEL_KIND_COUNT; i++) f->vocabulary[i] = 96; /* printable ASCII and newline */
    for (i = 0; i < LAB_LAYERS_AT_COUNT; i++) {
        lab_layerlist *l = &f->lists[i];
        l->form = f;
        l->at = (lab_layers_at)i;
        lab_card_build(&l->card, "", t);
        lab_num(l->card.panel, "grow", 0); /* (as high as its layers need) */
        lab_num(l->card.body, "gap", t->spacing[1]);
        l->rows = lab_node(l->card.body, "rows");
        lab_num(l->rows, "gap", t->spacing[1]);
        lab_spacer(l->card.head);
        l->add = lab_quiet_button(l->card.head, "Add layer");
        lab_on_click(l->add, on_add, l);
        l->menu = lab_node(l->card.panel, "menu");
        lab_attach(parent, l->card.panel);
    }
    lab_layerform_reset(f);
}

void lab_layerform_free(lab_layerform *f) {
    int i;
    free(f->why);
    f->why = NULL;
    free_entries(f);
    for (i = 0; i < LAB_LAYERS_AT_COUNT; i++)
        if (!nodis_node_parent(f->lists[i].card.panel)) nodis_node_free(f->lists[i].card.panel);
}

void lab_layerform_reset(lab_layerform *f) {
    static const char *const titles[LAB_LAYERS_AT_COUNT] = {"Layers of the image", "Layers of the text",
                                                            "Layers after the join"};
    int i, has_join = lab_model_has_join(f->spec->kind);
    nodis_node *parent = nodis_node_parent(f->lists[LAB_LAYERS_MAIN].card.panel);
    free_entries(f);
    f->is_chosen = 0;
    f->faulty = -1;
    for (i = 0; i < LAB_LAYERS_AT_COUNT; i++) {
        lab_layerlist *l = &f->lists[i];
        lab_str(l->card.title, "text", has_join ? titles[i] : "Layers");
        lab_place(parent, l->card.panel, f->lists[LAB_LAYERS_MAIN].card.panel, has_join || i == LAB_LAYERS_MAIN);
        show_list(l);
    }
}

/* the list of a layer that is counted over all of them, and its place there; NULL: there is none */
static const lab_layerlist *find_layer(const lab_layerform *f, int layer, int *i) {
    int at = LAB_LAYERS_AT_COUNT;
    while (layer >= 0 && at-- > 0) {
        *i = layer - first_of(&f->lists[at]);
        if (*i >= 0) return &f->lists[at];
    }
    return NULL;
}

static nodis_node *find_row(const lab_layerform *f, int layer) {
    int i = 0;
    const lab_layerlist *l = find_layer(f, layer, &i);
    return l ? child_at(l->rows, (size_t)i) : NULL;
}

void lab_layerform_name(const lab_layerform *f, int layer, char *out, size_t n) {
    static const char *const places[LAB_LAYERS_AT_COUNT] = {" of the image", " of the text", " after the join"};
    int i = 0;
    const lab_layerlist *l = find_layer(f, layer, &i);
    snprintf(out, n, "Layer %d%s", i + 1, l && lab_model_has_join(f->spec->kind) ? places[l->at] : "");
}

void lab_layerform_say(lab_layerform *f, int layer, const char *why) {
    nodis_node *row = find_row(f, f->faulty);
    if (layer == f->faulty && (layer < 0 || !strcmp(why, lab_or_none(f->why)))) return;
    if (row) nodis_node_free(nodis_node_next_sibling(nodis_node_first_child(row)));
    {
        char *copy = NULL; /* (whole; a copy first: why may be f->why) */
        if (!lab_copy_text(&copy, why)) copy = NULL;
        free(f->why);
        f->why = copy;
    }
    f->faulty = layer;
    row = find_row(f, layer);
    if (row) add_problem(f, row);
}

/* the output layer of a text model; NULL: it has none */
static lab_spec_layer *find_output(const lab_layerform *f, size_t *i) {
    const lab_spec_layers *l = layers_of(&f->lists[LAB_LAYERS_MAIN]);
    for (*i = l->count; *i > 0; --*i)
        if (l->all[*i - 1].kind == LAB_LAYER_OUT) return &l->all[--*i];
    return NULL;
}

int lab_layerform_follow(lab_layerform *f, int64_t outputs) {
    size_t i;
    int64_t *known = known_vocabulary(f);
    lab_spec_layer *x = find_output(f, &i);
    char number[24]; /* (a 64-bit number) */
    if (!x || !outputs || outputs == *known || strtoll(lab_or_none(x->number), NULL, 10) != *known) return 0;
    *known = outputs;
    snprintf(number, sizeof number, "%" PRId64, outputs);
    lab_held_set(&x->number, number);
    f->faulty = -1;
    show_list(&f->lists[LAB_LAYERS_MAIN]);
    return 1;
}

void lab_layerform_learn(lab_layerform *f) {
    size_t i;
    const lab_spec_layer *x = find_output(f, &i);
    if (x) *known_vocabulary(f) = strtoll(lab_or_none(x->number), NULL, 10);
}
