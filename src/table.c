/* table.c — a table: its rows are nodes, since those of Nodis's "table" are only text. A row is
 *
 *   checkbox | a cell for each column that shows | the button of its menu
 *
 * and the head has the same parts, so that they stand under each other: each has a width that is worked out anew when
 * the table's changes. */
#include "table.h"

#include "format.h"
#include "rows.h"
#include "ui.h"

#include <SDL3/SDL_stdinc.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SEARCH_WIDTH 220
#define CHOICE_WIDTH 140
#define CHECK_WIDTH 32
#define MENU_WIDTH 36
#define BUTTON_WIDTH 64
#define EDGE 8 /* where there is no checkbox, or no button */
#define ROW_HEIGHT 36
#define INDENT 20 /* of what is under another */
#define FIRST_WIDTH 800 /* until the table is laid out */
#define SHAPE_KEY "shape"
#define TEXT 256 /* bytes of a cell */

static const nodis_theme *theme_of(const lab_table *t) { return nodis_window_theme(t->win); }

/* ------------------------------------------------------------- the things */

static int is_under(const lab_table *t, size_t i) { return t->kind->is_under && t->kind->is_under(t->user, i); }
static int is_group(const lab_table *t, size_t i) {
    return i + 1 < t->count && !is_under(t, i) && is_under(t, i + 1);
}
static const char *name_of(const lab_table *t, size_t i) { return t->kind->name(t->user, i); }
static int may_select(const lab_table *t, size_t i) { return t->kind->may_select && t->kind->may_select(t->user, i); }
static int has_menu(const lab_table *t, size_t i) { return t->kind->has_menu && t->kind->has_menu(t->user, i); }

/* what is before the first column, and after the last */
static double check_width(const lab_table *t) { return t->kind->may_select ? CHECK_WIDTH : EDGE; }
static double menu_width(const lab_table *t) {
    return !t->kind->has_menu ? EDGE : t->kind->button ? BUTTON_WIDTH + EDGE : MENU_WIDTH;
}

static void read_cell(const lab_table *t, size_t i, size_t column, char *out) {
    out[0] = '\0';
    t->kind->cell(t->user, i, t->kind->columns[column].what, out, TEXT);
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
    char text[TEXT];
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
    int order = a->number != b->number ? (a->number < b->number ? -1 : 1) : compare_texts(a->text, b->text);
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
    char cell[TEXT];
    size_t column;
    if (choice && !t->kind->passes(t->user, i, choice)) return 0;
    if (!*text) return 1;
    for (column = 0; column < t->kind->column_count; column++) {
        read_cell(t, i, column, cell);
        if (SDL_strcasestr(cell, text)) return 1;
    }
    return 0;
}

static void add_entry(const lab_table *t, entry *x, size_t i, const entry *top) {
    x->i = i;
    x->top = top;
    x->direction = t->is_descending ? -1 : 1;
    x->number = 0;
    x->text[0] = '\0';
    if (t->sort < t->kind->column_count &&
        !t->kind->number(t->user, i, t->kind->columns[t->sort].what, &x->number))
        read_cell(t, i, t->sort, x->text);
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
    }
    free(all);
    free(sorted);
    free(order);
    say_total(t, things, found);
}

/* --------------------------------------------------------------- the rows */

/* what parts a row has, by what it is about */
enum { HAS_CHECKBOX = 1, HAS_MENU = 2, IS_GROUP = 4, IS_UNDER = 8 };

static int shape_of(const lab_table *t, size_t i) {
    int shape = 0;
    if (may_select(t, i)) shape |= HAS_CHECKBOX;
    if (has_menu(t, i)) shape |= HAS_MENU;
    if (is_group(t, i)) shape |= IS_GROUP;
    if (is_under(t, i)) shape |= IS_UNDER;
    return shape;
}

/* the thing that a part of a row is about; the count: none that is there now */
static size_t thing_of(const lab_table *t, nodis_node *part) {
    return lab_table_find(t, lab_row_name(nodis_node_parent(part)));
}

static void show_page(lab_table *t);
static void show_selection(lab_table *t);

static void on_row(nodis_event *ev, void *user) {
    lab_table *t = user;
    size_t i = lab_table_find(t, lab_row_name(ev->current));
    if (i < t->count && strcmp(nodis_node_tag(ev->target), "checkbox")) t->kind->open(t->user, i);
}

static void on_check(nodis_event *ev, void *user) {
    lab_table *t = user;
    size_t i = thing_of(t, ev->current);
    int checked = 0;
    nodis_node_get_bool(ev->current, "checked", &checked);
    if (i == t->count) return;
    lab_names_set(&t->selected, name_of(t, i), checked);
    show_selection(t);
}

static void on_menu(nodis_event *ev, void *user) {
    lab_table *t = user;
    size_t i = thing_of(t, ev->current);
    nodis_event_stop(ev); /* (the row does not open) */
    if (i < t->count) t->kind->menu(t->user, i, ev->current);
}

static void on_group(nodis_event *ev, void *user) {
    lab_table *t = user;
    size_t i = thing_of(t, ev->current);
    nodis_event_stop(ev);
    if (i == t->count) return;
    lab_names_set(&t->opened, name_of(t, i), !lab_names_has(&t->opened, name_of(t, i)));
    arrange(t);
    show_page(t);
}

/* a button that looks like the text it has */
static nodis_node *add_text_button(nodis_node *parent, const nodis_theme *theme, nodis_color background) {
    nodis_node *n = lab_node(parent, "button");
    lab_num(n, "padding", theme->spacing[1]);
    lab_color(n, "background", background);
    lab_color(n, "color", theme->text);
    lab_str(n, "font_weight", "regular");
    lab_str(n, "text_align", "start");
    return n;
}

/* (with room before the next column, which begins at its left) */
static void end_at_right(nodis_node *n, const nodis_theme *theme) {
    lab_str(n, "text_align", "end");
    lab_num(n, "padding_right", theme->spacing[4]);
}

static nodis_node *add_cell(lab_table *t, nodis_node *row, size_t column, int shape) {
    const nodis_theme *theme = theme_of(t);
    int is_button = (!column && t->kind->open) || ((int)column == t->kind->group && (shape & IS_GROUP));
    nodis_node *n;
    if (is_button) {
        n = add_text_button(row, theme, theme->surface);
        if (column) lab_on_click(n, on_group, t); /* (the row takes a click on its name) */
        if (column) lab_num(n, "icon_size", theme->font_normal);
    } else {
        n = lab_label(row, "");
        lab_num(n, "padding", theme->spacing[1]);
        if (column) lab_color(n, "color", theme->text_muted);
    }
    if (!column && (shape & IS_UNDER)) lab_num(n, "padding_left", theme->spacing[1] + INDENT);
    if (t->kind->columns[column].is_right) end_at_right(n, theme);
    return n;
}

static nodis_node *add_row(lab_table *t, nodis_node *next, size_t i, int shape) {
    const nodis_theme *theme = theme_of(t);
    nodis_node *row = NULL, *n;
    size_t column;
    lab_check(nodis_node_create(&row, "row"));
    lab_str(row, "direction", "row");
    lab_str(row, "align", "center");
    lab_num(row, "min_height", ROW_HEIGHT);
    lab_border(row, "border_top", theme);
    lab_num(row, "padding_top", LAB_LINE);
    lab_row_set_name(row, name_of(t, i));
    lab_check(nodis_node_set_int(row, SHAPE_KEY, shape));
    if (t->kind->open) lab_on_click(row, on_row, t);
    n = lab_node(row, shape & HAS_CHECKBOX ? "checkbox" : "none");
    lab_num(n, "width", check_width(t));
    lab_num(n, "padding_left", theme->spacing[2]);
    if (shape & HAS_CHECKBOX) lab_check(nodis_node_add_handler(n, NODIS_EVENT_TYPE_CHANGE, on_check, t));
    for (column = 0; column < t->kind->column_count; column++)
        if (t->widths[column] > 0) add_cell(t, row, column, shape);
    n = lab_node(row, shape & HAS_MENU ? "button" : "none");
    lab_num(n, "width", t->kind->button ? BUTTON_WIDTH : menu_width(t));
    if (shape & HAS_MENU) lab_num(n, "padding", theme->spacing[1]);
    if (shape & HAS_MENU) lab_on_click(n, on_menu, t);
    if ((shape & HAS_MENU) && t->kind->button) {
        lab_str(n, "text", t->kind->button);
        lab_color(n, "background", theme->surface_alt);
        lab_color(n, "color", theme->text);
    } else if (shape & HAS_MENU) {
        lab_num(n, "icon_size", theme->font_large);
        lab_color(n, "background", theme->surface);
        lab_color(n, "color", theme->text_muted);
        lab_str(n, "icon", "ellipsis");
        lab_str(n, "tooltip", "What can be done with it");
    }
    lab_check(next ? nodis_node_insert_before(t->rows, row, next) : nodis_node_append(t->rows, row));
    return row;
}

/* A text that is cut short is whole in the tooltip. */
static void write_cell(lab_table *t, nodis_node *n, const char *text, double width) {
    double needs = 0, height, room = 0, left = 0, right = 0;
    lab_str(n, "text", text);
    lab_num(n, "width", width);
    nodis_node_get_number(n, "padding", &room);
    if (nodis_node_get_number(n, "padding_left", &left) != NODIS_OK) left = room;
    if (nodis_node_get_number(n, "padding_right", &right) != NODIS_OK) right = room;
    lab_check(nodis_window_measure_text(t->win, text, 0, NULL, NULL, 0, &needs, &height));
    lab_str(n, "tooltip", needs > width - left - right ? text : "");
}

static void write_row(lab_table *t, nodis_node *row, size_t i) {
    nodis_node *n = nodis_node_first_child(row);
    char text[TEXT];
    size_t column;
    if (shape_of(t, i) & HAS_CHECKBOX)
        lab_check(nodis_node_set_bool(n, "checked", lab_names_has(&t->selected, name_of(t, i))));
    for (column = 0; column < t->kind->column_count; column++) {
        if (!(t->widths[column] > 0)) continue;
        n = nodis_node_next_sibling(n);
        read_cell(t, i, column, text);
        write_cell(t, n, text, t->widths[column]);
        if ((int)column == t->kind->group && is_group(t, i))
            lab_str(n, "icon", lab_names_has(&t->opened, name_of(t, i)) ? "chevron-down" : "chevron-right");
    }
}

static int shape_in(const nodis_node *row) {
    int64_t shape = 0;
    nodis_node_get_int(row, SHAPE_KEY, &shape);
    return (int)shape;
}

static size_t page_size(const lab_table *t) { return t->kind->page ? t->kind->page : LAB_TABLE_PAGE; }
static size_t page_count(const lab_table *t) { return (t->shown + page_size(t) - 1) / page_size(t); }

/* the first of the page that shows, and the one after its last */
static size_t page_start(const lab_table *t) { return t->page * page_size(t); }
static size_t page_end(const lab_table *t) {
    return page_start(t) + page_size(t) < t->shown ? page_start(t) + page_size(t) : t->shown;
}

static void show_pager(lab_table *t) {
    char text[64];
    snprintf(text, sizeof text, "Page %d of %d", (int)t->page + 1, (int)page_count(t));
    lab_str(t->page_text, "text", text);
    lab_enable(t->previous, t->page > 0);
    lab_enable(t->next, t->page + 1 < page_count(t));
    lab_place(t->view, t->pager, NULL, page_count(t) > 1);
}

static void show_head(lab_table *t) {
    nodis_node *next = NULL; /* the title after it */
    size_t column;
    char text[64];
    for (column = t->kind->column_count; column-- > 0;) {
        nodis_node *n = t->titles[column];
        snprintf(text, sizeof text, "%s%s", t->kind->columns[column].title,
                 column != t->sort ? "" : t->is_descending ? " ↓" : " ↑");
        lab_str(n, "text", text);
        lab_num(n, "width", t->widths[column]);
        lab_place(t->head, n, next, t->widths[column] > 0);
        if (t->widths[column] > 0) next = n;
    }
}

/* Make the rows those of the page. */
static void show_page(lab_table *t) {
    nodis_node *at, *row;
    size_t k;
    if (t->page && t->page >= page_count(t)) t->page = page_count(t) ? page_count(t) - 1 : 0;
    at = nodis_node_first_child(t->rows);
    for (k = page_start(t); k < page_end(t); k++) {
        int shape = shape_of(t, t->order[k]);
        row = lab_row_find(at, name_of(t, t->order[k]));
        if (row && shape_in(row) == shape) lab_rows_remove(at, row);
        else row = add_row(t, at, t->order[k], shape);
        write_row(t, row, t->order[k]);
        at = nodis_node_next_sibling(row);
    }
    lab_rows_remove(at, NULL);
    lab_place(t->view, t->panel, t->pager, t->shown > 0);
    lab_place(t->view, t->none, t->pager, !t->shown);
    show_pager(t);
    show_selection(t);
}

/* ---------------------------------------------------------- the selection */

/* The rows of the page have their checkboxes as they are selected; so has the head, when all of them are. */
static void show_selection(lab_table *t) {
    nodis_node *row = nodis_node_first_child(t->rows);
    char count[32], text[80];
    size_t able = 0, selected = 0;
    for (; row; row = nodis_node_next_sibling(row)) {
        int is_selected = lab_names_has(&t->selected, lab_row_name(row));
        if (!(shape_in(row) & HAS_CHECKBOX)) continue;
        lab_check(nodis_node_set_bool(nodis_node_first_child(row), "checked", is_selected));
        able++;
        selected += is_selected != 0;
    }
    lab_check(nodis_node_set_bool(t->all, "checked", able && able == selected));
    lab_place(nodis_node_first_child(t->head), t->all, NULL, able > 0);
    lab_format_count((long long)t->selected.count, count, sizeof count);
    snprintf(text, sizeof text, "%s selected", count);
    lab_str(t->selected_count, "text", text);
    lab_format_count((long long)t->selectable, count, sizeof count);
    snprintf(text, sizeof text, "Select all %s", count);
    lab_str(t->select_all, "text", text);
    lab_place(t->tools, t->select_all, t->clear, page_count(t) > 1 && t->selected.count < t->selectable);
    lab_place(nodis_node_parent(t->search), t->tools, NULL, t->selected.count > 0);
    if (t->kind->selected) t->kind->selected(t->user);
}

static void select_range(lab_table *t, size_t from, size_t to, int on) {
    for (; from < to; from++)
        if (may_select(t, t->order[from])) lab_names_set(&t->selected, name_of(t, t->order[from]), on);
    show_selection(t);
}

static void on_all(nodis_event *ev, void *user) {
    lab_table *t = user;
    int checked = 0;
    nodis_node_get_bool(ev->current, "checked", &checked);
    if (t->count) select_range(t, page_start(t), page_end(t), checked);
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

/* -------------------------------------------------------- what is clicked */

/* Show it from the first page on, in another order or with others in it. */
static void start_over(lab_table *t) {
    if (!t->count) return;
    t->page = 0;
    arrange(t);
    show_head(t);
    show_page(t);
}

static void on_title(nodis_event *ev, void *user) {
    lab_table *t = user;
    size_t column = 0;
    while (t->titles[column] != ev->current) column++;
    t->is_descending = column == t->sort && !t->is_descending;
    t->sort = column;
    start_over(t);
}

static void on_search(nodis_event *ev, void *user) {
    (void)ev;
    start_over(user);
}

static void turn(lab_table *t, size_t page) {
    if (!t->count) return;
    t->page = page;
    show_page(t);
    nodis_node_focus(t->titles[0]); /* (the page begins there: this scrolls it into view) */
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

/* -------------------------------------------------------------- the width */

/* What each column gets of a table that is so wide; 1 = other columns show than before. */
static int share_width(lab_table *t, double width) {
    double rest = width - check_width(t) - menu_width(t);
    int grow = 0, others = 0;
    size_t i;
    for (i = 0; i < t->kind->column_count; i++) {
        const lab_table_column *c = &t->kind->columns[i];
        int shows = width >= c->from;
        others |= shows != (t->widths[i] > 0);
        t->widths[i] = shows ? c->width : 0;
        if (shows) rest -= c->width;
        if (shows) grow += c->grows;
    }
    for (i = 0; rest > 0 && i < t->kind->column_count; i++)
        if (t->widths[i] > 0) t->widths[i] += rest * t->kind->columns[i].grows / grow;
    return others;
}

static void on_resize(nodis_event *ev, void *user) {
    lab_table *t = user;
    if (share_width(t, ev->width - 2 * LAB_LINE)) lab_clear(t->rows);
    show_head(t);
    if (t->count) show_page(t);
}

/* --------------------------------------------------------------- building */

static nodis_node *add_small_button(nodis_node *parent, const char *text, nodis_handler_fn fn, lab_table *t) {
    nodis_node *n = lab_quiet_button(parent, text, theme_of(t));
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

static void build_head(lab_table *t, const nodis_theme *theme) {
    nodis_node *n;
    size_t i;
    t->head = lab_row(t->panel, "head");
    lab_num(t->head, "min_height", ROW_HEIGHT);
    n = lab_node(t->head, "none"); /* (the checkbox lies in it) */
    lab_num(n, "width", check_width(t));
    lab_num(n, "padding_left", theme->spacing[2]);
    t->all = lab_node(n, "checkbox");
    lab_str(t->all, "tooltip", "All on this page");
    lab_check(nodis_node_add_handler(t->all, NODIS_EVENT_TYPE_CHANGE, on_all, t));
    for (i = 0; i < t->kind->column_count; i++) {
        n = t->titles[i] = add_text_button(t->head, theme, theme->surface);
        lab_num(n, "height", ROW_HEIGHT);
        lab_color(n, "color", theme->text_muted);
        lab_str(n, "font_weight", "semibold");
        if (t->kind->columns[i].is_right) end_at_right(n, theme);
        lab_on_click(n, on_title, t);
    }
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
    t->panel = lab_node(t->view, "panel");
    lab_num(t->panel, "padding", LAB_LINE);
    lab_check(nodis_node_add_handler(t->panel, NODIS_EVENT_TYPE_RESIZE, on_resize, t));
    build_head(t, theme);
    t->rows = lab_node(t->panel, "rows");
    t->none = lab_muted(t->view, "", theme);
    t->pager = lab_row(t->view, "pager");
    lab_num(t->pager, "gap", theme->spacing[2]);
    lab_spacer(t->pager);
    t->previous = add_small_button(t->pager, "Previous", on_previous, t);
    t->page_text = lab_muted(t->pager, "", theme);
    t->next = add_small_button(t->pager, "Next", on_next, t);
    lab_detach(t->panel);
    lab_detach(t->none);
    lab_detach(t->pager);
    share_width(t, FIRST_WIDTH);
    show_head(t);
}

void lab_table_free(lab_table *t) {
    size_t i;
    for (i = 0; i < t->kind->column_count; i++) nodis_node_free(t->titles[i]);
    nodis_node_free(t->select_all);
    nodis_node_free(t->tools);
    nodis_node_free(t->all);
    nodis_node_free(t->panel);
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
    t->sort = t->kind->sort;
    t->is_descending = t->kind->is_descending;
    t->page = 0;
    t->shown = 0;
    lab_clear(t->rows);
    show_head(t);
    show_selection(t);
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
    t->page = 0;
    start_over(t);
}

void lab_table_focus(lab_table *t, const char *name) {
    size_t i = lab_table_find(t, name), k = 0;
    while (k < t->shown && t->order[k] != i) k++;
    if (i == t->count || k == t->shown) return;
    t->page = k / page_size(t);
    show_page(t);
    /* its name; (not while a dialog is in front: that is no failure) */
    nodis_node_focus(nodis_node_next_sibling(nodis_node_first_child(lab_table_row(t, name))));
}

void lab_table_title(nodis_node *tab, const char *name, size_t count) {
    char number[32], text[64];
    lab_format_count((long long)count, number, sizeof number);
    snprintf(text, sizeof text, "%s (%s)", name, number);
    lab_str(tab, "title", text);
}

void lab_table_hold(lab_table *t) { t->count = 0; }

nodis_node *lab_table_row(const lab_table *t, const char *name) {
    return lab_row_find(nodis_node_first_child(t->rows), name);
}
