/* table.c — a table: what is around Nodis's "table", and what its rows are made of. A row is
 *
 *   checkbox | a cell for each column that shows | the button of its menu
 *
 * Nodis's table is as high as its rows, and never scrolls: the page does. (A page of rows is not long, so it needs no
 * largest height.) It has all the columns, and hides those that it is too narrow for. */
#include "table.h"

#include "format.h"
#include "jobcells.h"
#include "rows.h"
#include "ui.h"

#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_stdinc.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SEARCH_WIDTH 220
#define CHOICE_WIDTH 140
#define CHECK_WIDTH 40 /* (Nodis has none that is narrower) */
#define MENU_WIDTH 44
#define BUTTON_WIDTH 72
#define ROW_HEIGHT 36
#define INDENT 20 /* of what is under another */
#define SHAPE_KEY "shape"
#define TEXT 256 /* bytes of a cell first asked for: one that fills them is asked for again with more */

static const nodis_theme *theme_of(const lab_table *t) { return nodis_window_theme(t->win); }

/* ------------------------------------------------------------- the things */

static int is_under(const lab_table *t, size_t i) { return t->kind->is_under && t->kind->is_under(t->user, i); }
static int is_group(const lab_table *t, size_t i) {
    return i + 1 < t->count && !is_under(t, i) && is_under(t, i + 1);
}
static const char *name_of(const lab_table *t, size_t i) { return t->kind->name(t->user, i); }
static int may_select(const lab_table *t, size_t i) { return t->kind->may_select && t->kind->may_select(t->user, i); }
static int has_menu(const lab_table *t, size_t i) { return t->kind->has_menu && t->kind->has_menu(t->user, i); }

/* the text of a cell, whole: to free; NULL: there is no memory for it */
static char *read_cell(const lab_table *t, size_t i, size_t column) {
    size_t n = TEXT;
    for (;;) {
        char *out = calloc(1, n); /* (out is "") */
        if (!out) return NULL;
        t->kind->cell(t->user, i, t->kind->columns[column].what, out, n);
        if (strlen(out) + 1 < n || n > ((size_t)-1) / 4) return out;
        free(out); /* (it may have been cut: again, with room for more) */
        n *= 4;
    }
}

size_t lab_table_find(const lab_table *t, const char *name) {
    size_t i = 0;
    while (i < t->count && strcmp(name_of(t, i), name)) i++;
    return i;
}

/* Keep in the set only what is still there. */
static void forget_gone(const lab_table *t, lab_names *set) {
    lab_names kept = {0};
    size_t i;
    if (!set->count) return;
    for (i = 0; i < t->count; i++)
        if (lab_names_has(set, name_of(t, i))) lab_names_set(&kept, name_of(t, i), 1);
    lab_names_clear(set);
    *set = kept;
}

/* -------------------------------------------------------------- the order */

/* one that is in the table, with what it is sorted by */
typedef struct entry {
    size_t i;
    const struct entry *top; /* what it is under; itself: nothing */
    int direction;           /* -1: the largest first */
    long long number;
    char *text; /* NULL: "" */
} entry;

/* the length of the number that starts here, without the zeros before it */
static size_t skip_number(const char **text) {
    const char *from;
    while (**text == '0') (*text)++;
    from = *text;
    while (SDL_isdigit((unsigned char)**text)) (*text)++;
    return (size_t)(*text - from);
}

/* as texts, but the numbers in them as numbers: j9 comes before j10 */
static int compare_texts(const char *a, const char *b) {
    while (*a && *b) {
        if (SDL_isdigit((unsigned char)*a) && SDL_isdigit((unsigned char)*b)) {
            size_t na = skip_number(&a), nb = skip_number(&b);
            int order = na == nb ? strncmp(a - na, b - nb, na) : na < nb ? -1 : 1;
            if (order) return order;
        } else {
            int ca = SDL_tolower((unsigned char)*a++), cb = SDL_tolower((unsigned char)*b++);
            if (ca != cb) return ca - cb;
        }
    }
    return (*a != '\0') - (*b != '\0');
}

static int compare_entries(const entry *a, const entry *b) {
    int order = a->number != b->number ? (a->number < b->number ? -1 : 1)
                                       : compare_texts(a->text ? a->text : "", b->text ? b->text : "");
    return order ? order * a->direction : a->i < b->i ? -1 : 1;
}

/* what is under another comes right after it */
static int in_order(const void *pa, const void *pb) {
    const entry *a = *(const entry *const *)pa, *b = *(const entry *const *)pb;
    if (a == b) return 0;
    if (a->top != b->top) return compare_entries(a->top, b->top);
    if (a->top == a || b->top == b) return a->top == a ? -1 : 1;
    return compare_entries(a, b);
}

static const char *value_of(const nodis_node *n) {
    const char *text = "";
    nodis_node_get_string(n, "value", &text);
    return text;
}

/* which of the choices is chosen; 0: all things */
static size_t chosen(const lab_table *t) {
    size_t i = 0;
    if (!t->kind->choices) return 0;
    while (t->kind->choices[i] && strcmp(t->kind->choices[i], value_of(t->choice))) i++;
    return t->kind->choices[i] ? i : 0;
}

/* it is one that is chosen, and a cell of it has this text in it */
static int matches(const lab_table *t, size_t i, const char *text, size_t choice) {
    size_t column;
    if (choice && !t->kind->passes(t->user, i, choice)) return 0;
    if (!*text) return 1;
    for (column = 0; column < t->kind->column_count; column++) {
        char *cell;
        int has;
        if (t->is_hidden[column]) continue;
        cell = read_cell(t, i, column);
        has = cell && SDL_strcasestr(cell, text);
        free(cell);
        if (has) return 1;
    }
    return 0;
}

static void add_entry(const lab_table *t, entry *x, size_t i, const entry *top) {
    x->i = i;
    x->top = top;
    x->direction = t->is_descending ? -1 : 1;
    x->number = 0;
    x->text = NULL;
    if (t->sort < t->kind->column_count &&
        !t->kind->number(t->user, i, t->kind->columns[t->sort].what, &x->number))
        x->text = read_cell(t, i, t->sort);
}

/* Those that the search finds, into `all`; returns how many. What is under a thing is there when that is open, and
 * found by itself or with it. *things: how many are under nothing; *found: of those, how many are there. */
static size_t collect(const lab_table *t, const char *text, entry *all, size_t *things, size_t *found) {
    size_t i, k, end, n = 0, choice = chosen(t);
    *things = *found = 0;
    for (i = 0; i < t->count; i = end) {
        int is_found = matches(t, i, text, choice), any = is_found;
        const entry *top = &all[n];
        for (end = i + 1; end < t->count && is_under(t, end); end++) any = any || matches(t, end, text, choice);
        ++*things;
        if (!any) continue;
        ++*found;
        add_entry(t, &all[n++], i, top);
        if (end == i + 1 || !lab_names_has(&t->opened, name_of(t, i))) continue;
        for (k = i + 1; k < end; k++)
            if (is_found || matches(t, k, text, choice)) add_entry(t, &all[n++], k, top);
    }
    return n;
}

static void say_total(lab_table *t, size_t things, size_t found) {
    char all[32], some[32], text[120];
    int is_searched = *value_of(t->search) != '\0', is_part = is_searched || chosen(t);
    lab_format_count((long long)things, all, sizeof all);
    lab_format_count((long long)found, some, sizeof some);
    snprintf(text, sizeof text, "%s%s%s %s", is_part ? some : "", is_part ? " of " : "", all,
             things == 1 ? t->kind->one : t->kind->many);
    lab_str(t->total, "text", text);
    if (things && is_searched) snprintf(text, sizeof text, "Nothing here has this in it");
    else snprintf(text, sizeof text, "No %s%s", t->kind->many, things ? " like this" : "");
    lab_str(t->none, "text", text);
}

/* Work out which things are in the table, and in what order. */
static void arrange(lab_table *t) {
    entry *all = malloc((t->count + 1) * sizeof *all), **sorted = malloc((t->count + 1) * sizeof(entry *));
    size_t *order = malloc((t->count + 1) * sizeof *order), i, things = 0, found = 0;
    t->shown = t->selectable = 0;
    if (all && sorted && order) {
        t->shown = collect(t, value_of(t->search), all, &things, &found);
        for (i = 0; i < t->shown; i++) sorted[i] = &all[i];
        qsort(sorted, t->shown, sizeof *sorted, in_order);
        for (i = 0; i < t->shown; i++) {
            order[i] = sorted[i]->i;
            t->selectable += may_select(t, order[i]) != 0;
        }
        free(t->order);
        t->order = order;
        order = NULL;
        for (i = 0; i < t->shown; i++) free(all[i].text);
    }
    free(all);
    free(sorted);
    free(order);
    say_total(t, things, found);
}

/* --------------------------------------------------------------- the page */

static size_t page_size(const lab_table *t) { return t->kind->page ? t->kind->page : LAB_TABLE_PAGE; }
static size_t page_count(const lab_table *t) { return (t->shown + page_size(t) - 1) / page_size(t); }

/* the first of the page that shows, and how many it has */
static size_t page_start(const lab_table *t) { return t->page * page_size(t); }
static size_t page_rows(const lab_table *t) {
    size_t left = t->shown > page_start(t) ? t->shown - page_start(t) : 0;
    return left < page_size(t) ? left : page_size(t);
}

/* the thing that the k-th row of the page is about */
static size_t thing_at(const lab_table *t, size_t k) { return t->order[page_start(t) + k]; }

/* the row of the page about this; how many there are: none is */
static size_t row_about(const lab_table *t, const char *name) {
    size_t k = 0;
    while (k < page_rows(t) && strcmp(name_of(t, thing_at(t, k)), name)) k++;
    return k;
}

/* --------------------------------------------------------------- the rows */

/* what parts a row has, by what it is about */
enum { HAS_CHECKBOX = 1, HAS_MENU = 2, IS_GROUP = 4, IS_UNDER = 8, IS_RUNNING = 16 };

static const char *state_in(const lab_table *t, size_t i, size_t column) {
    return t->kind->state ? t->kind->state(t->user, i, t->kind->columns[column].what) : NULL;
}

static int has_state(const lab_table *t, int column) { return state_in(t, 0, (size_t)column) != NULL; }

static int is_running(const lab_table *t, size_t i) {
    size_t column;
    for (column = 0; column < t->kind->column_count; column++) {
        const char *state = state_in(t, i, column);
        if (state && lab_state_runs(state)) return 1;
    }
    return 0;
}

static int shape_of(const lab_table *t, size_t i) {
    int shape = 0;
    if (may_select(t, i)) shape |= HAS_CHECKBOX;
    if (has_menu(t, i)) shape |= HAS_MENU;
    if (is_group(t, i)) shape |= IS_GROUP;
    if (is_under(t, i)) shape |= IS_UNDER;
    if (is_running(t, i)) shape |= IS_RUNNING;
    return shape;
}

/* the row that a node is in, or is; NULL: none */
static nodis_node *row_of(const lab_table *t, nodis_node *n) {
    while (n && nodis_node_parent(n) != t->table) n = nodis_node_parent(n);
    return n;
}

/* What a click is about: what the mouse was pressed on, though the rows may have moved since; the count: nothing that
 * is there now. */
static size_t clicked(const lab_table *t, nodis_node *n) {
    return lab_table_find(t, t->pressed[0] ? t->pressed : lab_row_name(row_of(t, n)));
}

static void show_page(lab_table *t);
static void show_selection(lab_table *t);

static void on_name(nodis_event *ev, void *user) {
    lab_table *t = user;
    size_t i = clicked(t, ev->current);
    if (i < t->count) t->kind->open(t->user, i);
}

static void toggle(lab_table *t, nodis_node *part) {
    size_t i = clicked(t, part);
    if (i == t->count || !may_select(t, i)) return;
    lab_names_set(&t->selected, name_of(t, i), !lab_names_has(&t->selected, name_of(t, i)));
    show_selection(t);
}

static void on_check(nodis_event *ev, void *user) { toggle(user, ev->current); }

/* a click beside the checkbox, in its cell: as one on it */
static void on_check_cell(nodis_event *ev, void *user) {
    if (ev->target == ev->current) toggle(user, ev->current);
}

static void on_menu(nodis_event *ev, void *user) {
    lab_table *t = user;
    size_t i = clicked(t, ev->current);
    if (i < t->count) t->kind->menu(t->user, i, ev->current);
}

static void on_group(nodis_event *ev, void *user) {
    lab_table *t = user;
    size_t i = clicked(t, ev->current);
    if (i == t->count) return;
    lab_names_set(&t->opened, name_of(t, i), !lab_names_has(&t->opened, name_of(t, i)));
    arrange(t);
    show_page(t);
}

/* a button that looks like the text it has */
static nodis_node *add_text_button(lab_table *t, nodis_node *cell, nodis_handler_fn fn) {
    const nodis_theme *theme = theme_of(t);
    static const nodis_color none = {0};
    nodis_node *n = lab_node(cell, "button");
    lab_num(n, "padding", theme->spacing[1]);
    lab_color(n, "background", none);
    lab_color(n, "color", theme->text);
    lab_str(n, "font_weight", "regular");
    lab_str(n, "text_align", "start");
    lab_num(n, "icon_size", theme->font_normal);
    lab_on_click(n, fn, t);
    return n;
}

static void add_menu_button(lab_table *t, nodis_node *cell) {
    const nodis_theme *theme = theme_of(t);
    nodis_node *n;
    if (t->kind->button) {
        n = lab_quiet_button(cell, t->kind->button);
        lab_on_click(n, on_menu, t);
    } else {
        n = add_text_button(t, cell, on_menu);
        lab_num(n, "icon_size", theme->font_large);
        lab_color(n, "color", theme->text_muted);
        lab_str(n, "icon", "ellipsis");
        lab_str(n, "tooltip", "What can be done with it");
    }
    lab_num(n, "padding", theme->spacing[1]);
    lab_num(n, "grow", 1);
}

/* Make what the cell of a column has in it: a button or a text, and before a text a state with its dot. */
static void fill_column(lab_table *t, nodis_node *cell, int column, int shape) {
    const nodis_theme *theme = theme_of(t);
    int opens = !column && t->kind->open, is_state = has_state(t, column);
    if (!column && (shape & IS_UNDER)) lab_num(lab_node(cell, "indent"), "width", INDENT);
    if (opens || (column == t->kind->group && (shape & IS_GROUP))) {
        add_text_button(t, cell, opens ? on_name : on_group);
        return;
    }
    if (is_state && (shape & IS_RUNNING)) lab_state_dot(cell, theme);
    if (is_state) lab_label(cell, "");
    lab_color(lab_label(cell, ""), "color", column ? theme->text_muted : theme->text);
}

/* what of a shape makes a difference for this part of the row */
static int shape_for(const lab_table *t, int part) {
    if (part == LAB_TABLE_CHECKBOX) return HAS_CHECKBOX;
    if (part == LAB_TABLE_MENU) return HAS_MENU;
    return (part ? 0 : IS_UNDER) | (part == t->kind->group ? IS_GROUP : 0) | (has_state(t, part) ? IS_RUNNING : 0);
}

/* Make what the cell has in it for something of this shape, unless it has that: a button in it may have the focus. */
static void fill_cell(lab_table *t, nodis_node *cell, int part, int shape) {
    int64_t has = -1; /* (it is a new one) */
    shape &= shape_for(t, part);
    nodis_node_get_int(cell, SHAPE_KEY, &has);
    if (has == shape) return;
    lab_check(nodis_node_set_int(cell, SHAPE_KEY, shape));
    lab_clear(cell);
    if (part >= 0) fill_column(t, cell, part, shape);
    if (shape & HAS_MENU) add_menu_button(t, cell);
    if (shape & HAS_CHECKBOX)
        lab_check(nodis_node_add_handler(lab_node(cell, "checkbox"), NODIS_EVENT_TYPE_CHANGE, on_check, t));
}

static double text_width(const lab_table *t, const char *text) {
    double width = 0, height;
    lab_check(nodis_window_measure_text(t->win, text, 0, NULL, NULL, 0, &width, &height));
    return width;
}

/* Write the text. One that has no room for all of it takes all there is, and is whole in the tooltip. */
static void write_cell(lab_table *t, nodis_node *cell, size_t column, size_t i, int shape) {
    const nodis_theme *theme = theme_of(t);
    double room = t->widths[column] - theme->spacing[3] - theme->spacing[1], needs;
    nodis_node *n = nodis_node_last_child(cell), *word;
    const char *state = state_in(t, i, column);
    char *text = read_cell(t, i, column); /* (whole: the tooltip has all of it) */
    size_t start = 0;
    if (!text) return;
    needs = text_width(t, text);
    if (!column && (shape & IS_UNDER)) room -= INDENT;
    if (!strcmp(nodis_node_tag(n), "button")) room -= theme->spacing[1]; /* (its padding at both sides) */
    if ((int)column == t->kind->group && (shape & IS_GROUP)) {
        lab_str(n, "icon", lab_names_has(&t->opened, name_of(t, i)) ? "chevron-down" : "chevron-right");
        room -= theme->font_normal + theme->spacing[2];
    }
    if (state) {
        start = strlen(state);
        word = nodis_node_prev_sibling(n);
        lab_str(word, "text", state);
        lab_color(word, "color", lab_state_color(state, theme));
        if (shape & IS_RUNNING) room -= LAB_STATE_DOT;
    }
    lab_str(n, "text", strlen(text) >= start ? text + start : "");
    lab_num(n, "grow", needs > room);
    lab_str(cell, "tooltip", needs > room ? text : "");
    free(text);
}

/* a new row, for whatever comes */
static void set_up(nodis_node *table, nodis_node *row, void *user) {
    lab_table *t = user;
    const nodis_theme *theme = theme_of(t);
    nodis_node *cell = nodis_node_first_child(row);
    int k;
    (void)table;
    for (k = 0; k < t->part_count; k++, cell = nodis_node_next_sibling(cell)) {
        int part = t->parts[k], is_right = part >= 0 && t->kind->columns[part].is_right;
        if (part == LAB_TABLE_CHECKBOX) {
            lab_on_click(cell, on_check_cell, t);
            continue;
        }
        lab_num(cell, is_right ? "padding_left" : "padding_right", theme->spacing[1]);
        if (part == LAB_TABLE_MENU) lab_num(cell, "padding_left", theme->spacing[1]);
        else if ((!part && t->kind->open) || part == t->kind->group) /* a button, which has padding, too */
            lab_num(cell, "padding_left", theme->spacing[2]);
    }
    lab_color(row, "border_color", theme->border);
}

/* Show the k-th thing of the page in it. */
static void bind(nodis_node *table, nodis_node *row, size_t k, void *user) {
    lab_table *t = user;
    const nodis_theme *theme = theme_of(t);
    nodis_node *cell;
    size_t i;
    int shape, p;
    (void)table;
    if (!t->count || k >= page_rows(t)) return; /* (nothing is known now: it stays as it is) */
    i = thing_at(t, k);
    shape = shape_of(t, i);
    lab_row_set_name(row, name_of(t, i));
    lab_color(row, "background", theme->surface); /* (a state has its colour in its word only) */
    lab_num(row, "border_top", k ? LAB_LINE : 0); /* (the titles have a line under them) */
    cell = nodis_node_first_child(row);
    for (p = 0; p < t->part_count; p++, cell = nodis_node_next_sibling(cell)) {
        fill_cell(t, cell, t->parts[p], shape);
        if (t->parts[p] >= 0) write_cell(t, cell, (size_t)t->parts[p], i, shape);
        else if (t->parts[p] == LAB_TABLE_CHECKBOX && (shape & HAS_CHECKBOX))
            lab_check(nodis_node_set_bool(nodis_node_first_child(cell), "checked",
                                          lab_names_has(&t->selected, name_of(t, i))));
    }
}

/* the k-th row, once it was laid out */
static nodis_node *row_at(const lab_table *t, size_t k) {
    nodis_node *row = nodis_node_first_child(t->table);
    size_t at;
    for (; row; row = nodis_node_next_sibling(row))
        if (nodis_list_row_index(t->table, row, &at) == NODIS_OK && at == k) return row;
    return NULL;
}

static size_t current_row(const lab_table *t) {
    int64_t row = -1;
    nodis_node_get_int(t->table, "current_row", &row);
    return row < 0 || (size_t)row >= t->named ? t->named : (size_t)row;
}

/* ---------------------------------------------------------- the selection */

/* Its rows are selected as their names are; so is the checkbox for all of them, when all are. */
static void show_selection(lab_table *t) {
    nodis_node *bar = nodis_node_parent(t->search);
    size_t able = 0, selected = 0, k;
    char count[32], text[80];
    lab_check(nodis_table_refresh(t->table, page_rows(t)));
    lab_str(t->table, "selection", t->selectable ? "multi" : "none");
    lab_check(nodis_list_clear_selection(t->table));
    for (k = 0; t->count && k < page_rows(t); k++) {
        if (!may_select(t, thing_at(t, k))) continue;
        able++;
        if (!lab_names_has(&t->selected, name_of(t, thing_at(t, k)))) continue;
        selected++;
        lab_check(nodis_list_select(t->table, k, 1, 1));
    }
    lab_check(nodis_node_set_bool(t->all, "checked", able && able == selected));
    lab_place(t->all_cell, t->all, NULL, able > 0);
    lab_format_count((long long)t->selected.count, count, sizeof count);
    snprintf(text, sizeof text, "%s selected", count);
    lab_str(t->selected_count, "text", text);
    lab_format_count((long long)t->selectable, count, sizeof count);
    snprintf(text, sizeof text, "Select all %s", count);
    lab_str(t->select_all, "text", text);
    lab_place(t->tools, t->select_all, t->clear, page_count(t) > 1 && t->selected.count < t->selectable);
    lab_place(bar, t->tools, NULL, t->selected.count > 0);
    if (t->kind->selected) t->kind->selected(t->user);
}

static void select_range(lab_table *t, size_t from, size_t count, int on) {
    size_t i;
    for (i = from; i < from + count; i++)
        if (may_select(t, t->order[i])) lab_names_set(&t->selected, name_of(t, t->order[i]), on);
    show_selection(t);
}

static void on_all(nodis_event *ev, void *user) {
    lab_table *t = user;
    int checked = 0;
    nodis_node_get_bool(ev->current, "checked", &checked);
    if (t->count) select_range(t, page_start(t), page_rows(t), checked);
}

static void on_select_all(nodis_event *ev, void *user) {
    lab_table *t = user;
    (void)ev;
    if (t->count) select_range(t, 0, t->shown, 1);
}

static void on_clear(nodis_event *ev, void *user) {
    lab_table *t = user;
    (void)ev;
    lab_names_clear(&t->selected);
    show_selection(t);
}

/* The rows are the ones that the user sees: those of a status that came in this pass are not laid out yet. */
static int is_seen(const lab_table *t) {
    nodis_node *row = nodis_node_first_child(t->table);
    size_t k;
    for (; row; row = nodis_node_next_sibling(row))
        if (nodis_list_row_index(t->table, row, &k) == NODIS_OK && strcmp(lab_row_name(row), t->names[k])) return 0;
    return t->count > 0;
}

/* The user selected rows of the page. What is selected on the others stays only if these were added. */
static void on_select(nodis_event *ev, void *user) {
    lab_table *t = user;
    size_t k;
    int on;
    if (ev->target != t->table) return; /* (a checkbox in it) */
    if (is_seen(t)) {
        if (!t->adds) lab_names_clear(&t->selected);
        for (k = 0; k < page_rows(t); k++) {
            size_t i = thing_at(t, k);
            on = 0;
            lab_check(nodis_list_is_selected(t->table, k, &on));
            lab_names_set(&t->selected, name_of(t, i), on && may_select(t, i));
        }
    }
    if (t->count) show_selection(t);
}

/* Enter, or a double click: as a click on its name */
static void on_submit(nodis_event *ev, void *user) {
    lab_table *t = user;
    size_t k = current_row(t);
    if (ev->target != t->table || k == t->named || !is_seen(t)) return;
    if (t->kind->open) t->kind->open(t->user, thing_at(t, k));
    else if (t->kind->button && has_menu(t, thing_at(t, k))) t->kind->menu(t->user, thing_at(t, k), NULL);
}

/* (before Nodis does what the mouse or the key is for) */
static void on_mouse_down(nodis_event *ev, void *user) {
    lab_table *t = user;
    nodis_node *row = row_of(t, ev->target);
    snprintf(t->pressed, sizeof t->pressed, "%s", row ? lab_row_name(row) : "");
    t->adds = (ev->mods & NODIS_MOD_CTRL) != 0;
}

static void on_key_down(nodis_event *ev, void *user) {
    lab_table *t = user;
    t->pressed[0] = '\0';
    t->adds = ev->key == SDLK_SPACE || ((ev->mods & NODIS_MOD_CTRL) && ev->key != SDLK_A);
}

/* ------------------------------------------------------- Nodis's own table */

static void show_sort(lab_table *t) {
    int k = 0;
    while (k < t->part_count && t->parts[k] != (int)t->sort) k++;
    lab_check(nodis_node_set_int(t->table, "sort_column", k < t->part_count ? k : -1));
    lab_check(nodis_node_set_bool(t->table, "sort_descending", t->is_descending));
}

/* Show it from the first page on, in another order or with others in it. */
static void start_over(lab_table *t) {
    if (!t->count) return;
    t->page = 0;
    arrange(t);
    show_page(t);
}

static void on_sort(nodis_event *ev, void *user) {
    lab_table *t = user;
    int64_t k = 0;
    int is_descending = 0;
    (void)ev;
    nodis_node_get_int(t->table, "sort_column", &k);
    nodis_node_get_bool(t->table, "sort_descending", &is_descending);
    if (t->parts[k] >= 0) { /* (else it is that of the checkboxes, or of the menus) */
        t->sort = (size_t)t->parts[k];
        t->is_descending = is_descending;
        start_over(t);
    }
    show_sort(t);
}

int lab_table_fits(const lab_table *t, size_t i, double width) {
    size_t k;
    for (k = 0; k < t->kind->column_count; k++)
        if (t->kind->columns[k].from == LAB_TABLE_EXTRA && !t->is_hidden[k]) width -= t->kind->columns[k].width;
    return !t->is_hidden[i] && width >= t->kind->columns[i].from;
}

/* The table shows the columns that it is wide enough for. */
static void show_columns(lab_table *t) {
    int k;
    for (k = 0; k < t->part_count; k++) {
        int column = t->parts[k];
        if (column < 0) continue;
        lab_check(nodis_table_set_column_visible(t->table, k, lab_table_fits(t, (size_t)column, t->width)));
    }
}

static void on_resize(nodis_event *ev, void *user) {
    lab_table *t = user;
    t->width = ev->width;
    show_columns(t);
}

void lab_table_hide(lab_table *t, int what, int is_hidden) {
    size_t i = 0;
    while (t->kind->columns[i].what != what) i++;
    if (t->is_hidden[i] == is_hidden) return;
    t->is_hidden[i] = is_hidden;
    show_columns(t);
}

/* A column has another width: more of its texts has room, or less. */
static void on_column_resize(nodis_event *ev, void *user) {
    lab_table *t = user;
    nodis_node *cell = ev->current;
    int k = 0;
    while ((cell = nodis_node_prev_sibling(cell)) != NULL) k++;
    t->widths[t->parts[k]] = ev->width;
    if (t->count) lab_check(nodis_table_refresh(t->table, page_rows(t)));
}

static double end_width(const lab_table *t, int part) {
    return part == LAB_TABLE_CHECKBOX ? CHECK_WIDTH : t->kind->button ? BUTTON_WIDTH : MENU_WIDTH;
}

/* The user drags the edge of a column. The two at the ends stay as they are. */
static void on_drag(nodis_event *ev, void *user) {
    lab_table *t = user;
    int k;
    (void)ev;
    for (k = 0; k < t->part_count; k++)
        if (t->parts[k] < 0) lab_check(nodis_table_set_column_width(t->table, k, (float)end_width(t, t->parts[k])));
}

static void add_part(lab_table *t, int part) {
    const lab_table_column *c = part >= 0 ? &t->kind->columns[part] : NULL;
    int k = t->part_count++;
    t->parts[k] = part;
    lab_check(nodis_table_add_column(t->table, c ? c->title : "", (float)(c ? c->width : end_width(t, part)),
                                     c && c->is_right ? NODIS_TABLE_ALIGN_RIGHT : NODIS_TABLE_ALIGN_LEFT));
    if (c) lab_check(nodis_table_set_column_grow(t->table, k, (float)c->grows));
}

/* (the checkbox for all rows gets its place with them) */
static void set_up_header(nodis_node *table, nodis_node *header, void *user) {
    lab_table *t = user;
    nodis_node *cell = nodis_node_first_child(header);
    int k;
    (void)table;
    for (k = 0; k < t->part_count; k++, cell = nodis_node_next_sibling(cell)) {
        if (t->parts[k] >= 0) lab_check(nodis_node_add_handler(cell, NODIS_EVENT_TYPE_RESIZE, on_column_resize, t));
        if (t->parts[k] == LAB_TABLE_CHECKBOX) t->all_cell = cell;
    }
}

static void build_table(lab_table *t) {
    static const struct {
        nodis_event_type type;
        nodis_handler_fn fn;
    } handlers[] = {{NODIS_EVENT_TYPE_CHANGE, on_select},       {NODIS_EVENT_TYPE_SUBMIT, on_submit},
                    {NODIS_EVENT_TYPE_MOUSE_DOWN, on_mouse_down}, {NODIS_EVENT_TYPE_KEY_DOWN, on_key_down},
                    {NODIS_EVENT_TYPE_RESIZE, on_resize},       {NODIS_EVENT_TYPE_SORT, on_sort},
                    {NODIS_EVENT_TYPE_DRAG_MOVE, on_drag},      {NODIS_EVENT_TYPE_DRAG_END, on_drag}};
    size_t i;
    lab_check(nodis_node_create(&t->all, "checkbox"));
    lab_str(t->all, "tooltip", "All on this page");
    lab_check(nodis_node_add_handler(t->all, NODIS_EVENT_TYPE_CHANGE, on_all, t));
    t->table = lab_node(t->view, "table");
    lab_num(t->table, "row_height", ROW_HEIGHT);
    lab_check(nodis_node_set_bool(t->table, "fit_rows", 1));
    if (t->kind->may_select) add_part(t, LAB_TABLE_CHECKBOX);
    for (i = 0; i < t->kind->column_count; i++) add_part(t, (int)i);
    if (t->kind->has_menu) add_part(t, LAB_TABLE_MENU);
    for (i = 0; i < sizeof handlers / sizeof handlers[0]; i++)
        lab_check(nodis_node_add_handler(t->table, handlers[i].type, handlers[i].fn, t));
    lab_check(nodis_table_set_header(t->table, set_up_header, t));
    lab_check(nodis_table_set_rows(t->table, 0, set_up, bind, t));
    show_sort(t);
}

/* ------------------------------------------------------- what the page has */

static void show_pager(lab_table *t) {
    char text[64];
    snprintf(text, sizeof text, "Page %d of %d", (int)t->page + 1, (int)page_count(t));
    lab_str(t->page_text, "text", text);
    lab_enable(t->previous, t->page > 0);
    lab_enable(t->next, t->page + 1 < page_count(t));
    lab_place(t->view, t->pager, NULL, page_count(t) > 1);
}

/* A button or checkbox in the row that was at `was` has the focus, and what that was about is in another one now: the
 * focus goes there. */
static void move_focus(lab_table *t, nodis_node *row, size_t was, const char *name) {
    nodis_node *part = nodis_window_focused(t->win), *cell = nodis_node_first_child(row), *to;
    size_t now = row_about(t, name);
    to = now == was ? NULL : row_at(t, now);
    if (!to) return;
    to = nodis_node_first_child(to);
    for (; cell != nodis_node_parent(part) && cell; cell = nodis_node_next_sibling(cell))
        to = nodis_node_next_sibling(to);
    if (cell && nodis_node_last_child(to)) nodis_node_focus(nodis_node_last_child(to));
}

/* Make the rows those of the page. The current one, and the one with the focus, are about what they were. */
static void show_page(lab_table *t) {
    size_t current = current_row(t), at = 0, k;
    nodis_node *focused = row_of(t, nodis_window_focused(t->win));
    char name[LAB_TABLE_NAME] = "";
    if (t->page && t->page >= page_count(t)) t->page = page_count(t) ? page_count(t) - 1 : 0;
    if (current < t->named) current = row_about(t, t->names[current]);
    else current = page_rows(t);
    if (focused && nodis_list_row_index(t->table, focused, &at) == NODIS_OK && at < t->named)
        snprintf(name, sizeof name, "%s", t->names[at]);
    t->named = page_rows(t);
    for (k = 0; k < t->named; k++) snprintf(t->names[k], LAB_TABLE_NAME, "%s", name_of(t, thing_at(t, k)));
    lab_check(nodis_node_set_int(t->table, "current_row", current < t->named ? (int64_t)current : -1));
    lab_place(t->view, t->table, t->pager, t->shown > 0);
    lab_place(t->view, t->none, t->pager, !t->shown);
    show_pager(t);
    show_selection(t);
    if (name[0]) move_focus(t, focused, at, name);
}

/* -------------------------------------------------------- what is clicked */

static void on_search(nodis_event *ev, void *user) {
    (void)ev;
    start_over(user);
}

static void turn(lab_table *t, size_t page) {
    if (!t->count) return;
    t->page = page;
    lab_num(t->table, "offset_y", 0); /* (another page: from its first row) */
    show_page(t);
    nodis_node_focus(t->table);
}

static void on_previous(nodis_event *ev, void *user) {
    lab_table *t = user;
    (void)ev;
    turn(t, t->page - 1);
}

static void on_next(nodis_event *ev, void *user) {
    lab_table *t = user;
    (void)ev;
    turn(t, t->page + 1);
}

/* --------------------------------------------------------------- building */

static nodis_node *add_small_button(nodis_node *parent, const char *text, nodis_handler_fn fn, lab_table *t) {
    nodis_node *n = lab_quiet_button(parent, text);
    lab_on_click(n, fn, t);
    return n;
}

static void build_choice(lab_table *t, nodis_node *bar) {
    size_t i;
    t->choice = lab_node(bar, "dropdown");
    lab_num(t->choice, "width", CHOICE_WIDTH);
    for (i = 0; t->kind->choices[i]; i++) lab_str(lab_node(t->choice, "option"), "text", t->kind->choices[i]);
    lab_str(t->choice, "value", t->kind->choices[0]);
    lab_check(nodis_node_add_handler(t->choice, NODIS_EVENT_TYPE_CHANGE, on_search, t));
}

static void build_bar(lab_table *t, const nodis_theme *theme) {
    nodis_node *bar = lab_row(t->view, "bar");
    char hint[64];
    lab_check(nodis_node_set_bool(bar, "flex_wrap", 1));
    lab_num(bar, "gap", theme->spacing[2]);
    lab_num(bar, "min_height", ROW_HEIGHT); /* (that of the tools, which come and go) */
    t->search = lab_node(bar, "input");
    lab_num(t->search, "width", SEARCH_WIDTH);
    snprintf(hint, sizeof hint, "Search the %s", t->kind->many);
    lab_str(t->search, "placeholder", hint);
    lab_str(t->search, "value", ""); /* (nothing is searched for) */
    lab_check(nodis_node_add_handler(t->search, NODIS_EVENT_TYPE_CHANGE, on_search, t));
    if (t->kind->choices) build_choice(t, bar);
    t->total = lab_muted(bar, "", theme);
    lab_spacer(bar);
    t->tools = lab_row(bar, "tools");
    lab_check(nodis_node_set_bool(t->tools, "flex_wrap", 1));
    lab_num(t->tools, "gap", theme->spacing[2]);
    t->selected_count = lab_label(t->tools, "");
    t->select_all = add_small_button(t->tools, "", on_select_all, t);
    t->clear = add_small_button(t->tools, "Clear", on_clear, t);
    lab_detach(t->tools);
}

void lab_table_build(lab_table *t, nodis_window *win, nodis_node *parent, const lab_table_kind *kind, void *user) {
    const nodis_theme *theme = nodis_window_theme(win);
    t->win = win;
    t->kind = kind;
    t->user = user;
    t->sort = kind->sort;
    t->is_descending = kind->is_descending;
    t->view = lab_node(parent, "items");
    lab_num(t->view, "gap", theme->spacing[2]);
    build_bar(t, theme);
    build_table(t);
    t->none = lab_muted(t->view, "", theme);
    t->pager = lab_row(t->view, "pager");
    lab_num(t->pager, "gap", theme->spacing[2]);
    lab_spacer(t->pager);
    t->previous = add_small_button(t->pager, "Previous", on_previous, t);
    t->page_text = lab_muted(t->pager, "", theme);
    t->next = add_small_button(t->pager, "Next", on_next, t);
    lab_detach(t->table);
    lab_detach(t->none);
    lab_detach(t->pager);
}

void lab_table_rows_seen(lab_table *t, size_t rows) {
    lab_num(t->table, "max_height", (double)(rows + 1) * ROW_HEIGHT); /* (and its header) */
}

void lab_table_free(lab_table *t) {
    nodis_node_free(t->select_all);
    nodis_node_free(t->tools);
    nodis_node_free(t->all);
    nodis_node_free(t->table);
    nodis_node_free(t->none);
    nodis_node_free(t->pager);
    lab_names_clear(&t->selected);
    lab_names_clear(&t->opened);
    free(t->order);
}

/* ---------------------------------------------------------------- showing */

static void empty_search(lab_table *t) {
    lab_str(t->search, "value", "");
    if (t->choice) lab_str(t->choice, "value", t->kind->choices[0]);
}

void lab_table_reset(lab_table *t) {
    lab_table_hold(t);
    lab_names_clear(&t->selected);
    lab_names_clear(&t->opened);
    empty_search(t);
    t->page = 0; /* (the sort is the user's: it stays) */
    t->shown = t->selectable = t->named = 0;
    show_sort(t);
    show_selection(t);
}

void lab_table_sort_by(lab_table *t, size_t sort, int is_descending) {
    t->sort = sort;
    t->is_descending = is_descending;
    show_sort(t);
    start_over(t);
}

void lab_table_show(lab_table *t, size_t count) {
    t->count = count;
    forget_gone(t, &t->selected);
    forget_gone(t, &t->opened);
    arrange(t);
    show_page(t);
}

void lab_table_show_all(lab_table *t) {
    empty_search(t);
    start_over(t);
}

void lab_table_focus(lab_table *t, const char *name) {
    size_t i = lab_table_find(t, name), k = 0;
    while (k < t->shown && t->order[k] != i) k++;
    if (i == t->count || k == t->shown) return;
    t->page = k / page_size(t);
    show_page(t);
    lab_check(nodis_node_set_int(t->table, "current_row", (int64_t)(k - page_start(t))));
    nodis_node_focus(t->table); /* (not while a dialog is in front: that is no failure) */
    lab_check(nodis_list_scroll_to(t->table, k - page_start(t)));
}

void lab_table_title(nodis_node *tab, const char *name, size_t count) {
    char number[32], text[64];
    lab_format_count((long long)count, number, sizeof number);
    snprintf(text, sizeof text, "%s (%s)", name, number);
    lab_str(tab, "title", text);
}

void lab_table_hold(lab_table *t) { t->count = 0; }

nodis_node *lab_table_row(const lab_table *t, const char *name) {
    nodis_node *row = nodis_node_first_child(t->table);
    size_t k;
    for (; row; row = nodis_node_next_sibling(row))
        if (nodis_list_row_index(t->table, row, &k) == NODIS_OK && !strcmp(lab_row_name(row), name)) return row;
    return NULL;
}
