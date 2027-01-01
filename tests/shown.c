/* shown.c — what the window shows, and that the neuromz program says the same. */
#include "shown.h"
#include "ui.h"

#include <SDL3/SDL_keycode.h>

#include "backend/text.h"
#include "format.h"

#include <neuromz.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* -------------------------------------------------------------- the window */

/* the texts of n and of what is in it, each after a "|" */
static void add_texts(const nodis_node *n, char *out, size_t size) {
    const char *text;
    nodis_node *k;
    if (nodis_node_get_string(n, "text", &text) == NODIS_OK && text[0]) {
        size_t used = strlen(out);
        snprintf(out + used, size - used, "|%s", text);
    }
    for (k = nodis_node_first_child((nodis_node *)n); k; k = nodis_node_next_sibling(k)) add_texts(k, out, size);
}

static char shown[65536];
const char *texts(const nodis_node *n) {
    shown[0] = '\0';
    add_texts(n, shown, sizeof shown);
    return shown;
}

int has(const nodis_node *n, const char *want) {
    if (strstr(texts(n), want)) return 1;
    fprintf(stderr, "  it shows \"%s\", expected \"%s\"\n", shown, want);
    return 0;
}

int in_window(const nodis_node *n) {
    const nodis_node *root = nodis_window_root(app->win), *dialog = app->form.dialog;
    while (n && n != root && n != dialog) n = nodis_node_parent((nodis_node *)n);
    return n != NULL;
}

int has_focus(const nodis_node *n) { return nodis_window_focused(app->win) == n; }

/* what of r is in the rectangle of n too */
static nodis_rect within(nodis_rect r, const nodis_node *n) {
    nodis_rect a = nodis_node_rect(n);
    float x0 = r.x > a.x ? r.x : a.x, y0 = r.y > a.y ? r.y : a.y;
    float x1 = r.x + r.w < a.x + a.w ? r.x + r.w : a.x + a.w, y1 = r.y + r.h < a.y + a.h ? r.y + r.h : a.y + a.h;
    nodis_rect out = {x0, y0, x1 > x0 ? x1 - x0 : 0, y1 > y0 ? y1 - y0 : 0};
    return out;
}

int is_seen(const nodis_node *n) {
    nodis_rect r = nodis_node_rect(n);
    const nodis_node *at = n;
    if (!in_window(n)) return 0;
    while (r.w > 0 && r.h > 0 && (at = nodis_node_parent((nodis_node *)at)) != NULL)
        if (!strcmp(nodis_node_tag(at), "scroll") || !nodis_node_parent((nodis_node *)at)) r = within(r, at);
    return r.w > 0 && r.h > 0;
}

static const nodis_node *seen_spinner(nodis_node *n) {
    nodis_node *c;
    if (!strcmp(nodis_node_tag(n), "spinner") && is_seen(n)) return n;
    for (c = nodis_node_first_child(n); c; c = nodis_node_next_sibling(c)) {
        const nodis_node *found = seen_spinner(c);
        if (found) return found;
    }
    return NULL;
}

const nodis_node *shown_spinner(void) {
    const nodis_node *found = app->form.dialog ? seen_spinner(app->form.dialog) : NULL;
    return found ? found : seen_spinner(nodis_window_root(app->win));
}

void value_in(const nodis_node *n, const char *name, char *out, size_t size) {
    char want[96 + LAB_NAME_SIZE];
    const char *at;
    snprintf(want, sizeof want, "|%s|", name);
    at = strstr(texts(n), want);
    if (at) at += strlen(want);
    snprintf(out, size, "%.*s", at ? (int)strcspn(at, "|") : 0, at ? at : "");
}

const nodis_node *card(lab_card_id id) { return app->home.cards[id].panel; }

void check_connection(nodis_color color, const char *text) {
    CHECK(has_color(app->topbar.dot, color));
    CHECK(has_color(app->statusbar.dot, color));
    CHECK(says(app->statusbar.text, "text", text));
}

void check_account(const char *letter, const char *account, const char *role) {
    CHECK(says(app->topbar.avatar, "text", letter));
    CHECK(says(app->topbar.account, "text", account));
    CHECK(says(app->topbar.role, "text", role));
}

int is_laid_out(const nodis_node *n) { return n && in_window(n) && nodis_node_rect(n).w > 0; }

void check_page_top(void) {
    nodis_node *page = nodis_node_first_child(app->pages.area), *top = nodis_node_first_child(page), *below;
    nodis_rect area = nodis_node_rect(app->pages.area), r;
    nodis_color color = {0};
    double line = 0, left = 0;
    float scale = 1;
    CHECK(nodis_window_scale(app->win, &scale) == NODIS_OK);
    if (strcmp(nodis_node_tag(top), "head")) top = nodis_node_first_child(top); /* (in the view that is open) */
    CHECK(!strcmp(nodis_node_tag(top), "head"));
    r = nodis_node_rect(top);
    nodis_node_get_number(top, "border_bottom", &line);
    nodis_node_get_number(top, "padding_left", &left);
    if (left <= 0) nodis_node_get_number(top, "padding", &left);
    nodis_node_get_color(top, "border_color", &color);
    CHECK(line == 1 && !memcmp(&color, &theme->border, sizeof color));
    CHECK(fabs(r.x - area.x) < 1 && fabs(r.y - area.y) < 1 && fabs(r.w - area.w) < 1 && r.h > 30);
    CHECK(fabs(nodis_node_rect(nodis_node_first_child(top)).x - r.x - left * scale) < 1 && left == theme->spacing[5]);
    below = nodis_node_next_sibling(top);
    if (below) CHECK(!strcmp(nodis_node_tag(below), "scroll") && fabs(nodis_node_rect(below).y - r.y - r.h) < 1);
}

/* ----------------------------------------------------------- the dialogs */

/* only the window knows Nodis's; it has the focus in it */
static nodis_node *dialog(void) {
    nodis_node *n = nodis_window_focused(app->win);
    while (n && nodis_node_parent(n)) n = nodis_node_parent(n);
    return n == nodis_window_root(app->win) || n == app->form.dialog ? NULL : n;
}

static int passes; /* since it was there: it is laid out after a few */
int is_asked(void) { return dialog() && passes++ > 2; }

void check_yes(void) {
    const nodis_node *yes = nodis_node_next_sibling(nodis_window_focused(app->win));
    const char *text = "", *variant = "";
    if (!yes) return; /* (it is a message, with one button) */
    nodis_node_get_string(yes, "text", &text);
    nodis_node_get_string(yes, "variant", &variant);
    CHECK(text[0] && !strcmp(text, "Delete") == !strcmp(variant, "danger"));
}

void answer(int yes) { /* (Cancel has the focus) */
    check_yes();
    passes = 0;
    if (yes) press(SDLK_TAB);
    press(SDLK_RETURN);
}

const char *question(void) { return texts(dialog()); }

int question_has(const char *want) {
    if (strstr(question(), want)) return 1;
    fprintf(stderr, "  the question is \"%s\", expected \"%s\"\n", question(), want);
    return 0;
}

int has_preview(void) { return server_has(&gpu, "delete-preview"); }

int delete_asked(const char *title) {
    char want[300];
    snprintf(want, sizeof want, "|%s|%s", title, server_has(&gpu, "delete-preview") ? "Frees " : "");
    if (!question_has(want)) return 0;
    return server_has(&gpu, "delete-preview") ||
           question_has(" listed: the server cannot tell how much of it the delete really frees.");
}

/* ------------------------------------------------------ what a job is doing */

static nodis_color prop_color(const nodis_node *n, const char *key) {
    nodis_color c = {0};
    CHECK(nodis_node_get_color(n, key, &c) == NODIS_OK);
    return c;
}
static int same_color(nodis_color a, nodis_color b) { return !memcmp(&a, &b, sizeof a); }
/* between the two, and none of them */
static int is_between(nodis_color c, nodis_color dark, nodis_color light) {
    return c.r > dark.r && c.r < light.r && c.g > dark.g && c.g < light.g && c.b > dark.b && c.b < light.b;
}

static nodis_node *find_text(nodis_node *n, const char *want) {
    const char *text = "";
    nodis_node *k, *found = NULL;
    if (nodis_node_get_string(n, "text", &text) == NODIS_OK && !strcmp(text, want)) return n;
    for (k = nodis_node_first_child(n); k && !found; k = nodis_node_next_sibling(k)) found = find_text(k, want);
    return found;
}

void check_state(const nodis_node *n, const char *state) {
    nodis_node *word = find_text((nodis_node *)n, state), *dot, *rest;
    int is_running = !strcmp(state, "running");
    nodis_color c;
    CHECK(word != NULL);
    if (!word) return;
    c = prop_color(word, "color");
    if (is_running || !strcmp(state, "preparing")) CHECK(same_color(c, theme->accent));
    else if (!strcmp(state, "failed") || !strcmp(state, "interrupted")) CHECK(same_color(c, theme->danger_text));
    else if (!strcmp(state, "paused")) CHECK(same_color(c, theme->warning_text));
    else if (!strcmp(state, "queued") || !strcmp(state, "waiting")) CHECK(same_color(c, theme->text_muted));
    else if (!strcmp(state, "cancelled")) CHECK(is_between(c, theme->border, theme->text_muted));
    else CHECK(same_color(c, theme->text));
    rest = nodis_node_next_sibling(word);
    if (rest && texts(rest)[0]) CHECK(same_color(prop_color(rest, "color"), theme->text_muted));
    dot = nodis_node_prev_sibling(word);
    CHECK((dot && !strcmp(nodis_node_tag(dot), "state")) == is_running);
    if (!is_running) return;
    dot = nodis_node_first_child(dot);
    CHECK(has_color(dot, theme->accent) && nodis_node_rect(dot).w >= 4 && nodis_node_rect(dot).w <= 8);
}

void check_state_row(const lab_table *t, const char *name, const char *state) {
    nodis_node *row = row_in(t, name);
    nodis_color behind = prop_color(row, "background");
    check_state(row, state); /* (the word has the state's colour: the row does not, round 4c, item 14) */
    CHECK(same_color(behind, theme->surface));
}

int is_loading(const nodis_node *loading, const nodis_node *known, const char *text) {
    nodis_node *spinner = nodis_node_first_child((nodis_node *)loading);
    return in_window(loading) && !in_window(known) && !strcmp(nodis_node_tag(spinner), "spinner") &&
           says(spinner, "text", text);
}

/* ------------------------------------------------------------ the changes */

int outcome_of(const lab_changer *c, const char *text) {
    const char *said_there = "";
    nodis_node_get_string(c->outcome, "text", &said_there);
    return !c->waiting && !c->agreed && !strncmp(said_there, text, strlen(text)) && said_there[0];
}
int outcome_is(const char *text) { return outcome_of(&app->projects.one.changer, text); }

/* ------------------------------------------------------------- the tables */

nodis_node *row_in(const lab_table *t, const char *name) {
    nodis_node *n = lab_table_row(t, name);
    CHECK(n != NULL);
    return n;
}

nodis_node *part_in(const lab_table *t, const char *name, int column) {
    nodis_node *n = nodis_node_first_child(row_in(t, name));
    int k;
    for (k = 0; k < t->part_count && t->parts[k] != column; k++) n = nodis_node_next_sibling(n);
    CHECK(k < t->part_count); /* (the column shows) */
    return nodis_node_last_child(n);
}

/* the k-th row, NULL after the last; it is the one that the page shows there */
static nodis_node *row_at(const lab_table *t, size_t k) {
    nodis_node *n = nodis_node_first_child(t->table);
    size_t at;
    for (; n; n = nodis_node_next_sibling(n))
        if (nodis_list_row_index(t->table, n, &at) == NODIS_OK && at == k) return n;
    return NULL;
}

size_t row_count(const lab_table *t) {
    size_t k = 0;
    while (row_at(t, k)) k++;
    return k;
}

static const char *names_of(const lab_table *t, int only_selected) {
    static char all[8192];
    nodis_node *n;
    size_t used = 0, k;
    int is_selected;
    all[0] = '\0';
    for (k = 0; (n = row_at(t, k)) != NULL && used < sizeof all; k++) {
        CHECK(nodis_list_is_selected(t->table, k, &is_selected) == NODIS_OK);
        if (only_selected && !is_selected) continue;
        used += (size_t)snprintf(all + used, sizeof all - used, " %s", lab_row_name(n));
    }
    return all;
}
const char *rows_in(const lab_table *t) { return names_of(t, 0); }
const char *selected_in(const lab_table *t) { return names_of(t, 1); }

int are_rows_shown(const lab_table *t) {
    size_t k;
    for (k = 0; k < t->named; k++) {
        nodis_node *n = row_at(t, k);
        if (!n || strcmp(lab_row_name(n), t->names[k])) return 0;
    }
    return !row_at(t, k);
}

int is_current(const lab_table *t, const char *name) {
    int64_t k = -1;
    nodis_node *n;
    nodis_node_get_int(t->table, "current_row", &k);
    n = k < 0 ? NULL : row_at(t, (size_t)k);
    return has_focus(t->table) && n && !strcmp(lab_row_name(n), name);
}

/* where the title of a column is among those that show */
static int place_of(const lab_table *t, size_t column) {
    int k = 0;
    while (k < t->part_count && t->parts[k] != (int)column) k++;
    CHECK(k < t->part_count);
    return k;
}
nodis_node *header_of(const lab_table *t) {
    nodis_node *n = nodis_node_first_child(t->table);
    while (n && strcmp(nodis_node_tag(n), "header")) n = nodis_node_next_sibling(n);
    CHECK(n != NULL);
    return n;
}
nodis_node *title_of(const lab_table *t, size_t column) {
    nodis_node *n = nodis_node_first_child(header_of(t));
    int k = place_of(t, column);
    while (k--) n = nodis_node_next_sibling(n);
    return n;
}
int is_hidden_cell(nodis_node *n) {
    nodis_node *table = nodis_node_parent(n) ? nodis_node_parent(nodis_node_parent(n)) : NULL;
    int column = 0, is_visible = 1;
    if (!table || strcmp(nodis_node_tag(n), "cell") || strcmp(nodis_node_tag(table), "table")) return 0;
    while ((n = nodis_node_prev_sibling(n)) != NULL) column++;
    CHECK(nodis_table_get_column_visible(table, column, &is_visible) == NODIS_OK);
    return !is_visible;
}

void check_fit(nodis_node *table) {
    nodis_rect all = nodis_node_rect(table);
    double high = 0, wide = 0, x = 0, y = 0;
    nodis_node *n, *cell;
    size_t k;
    for (n = nodis_node_first_child(table); n; n = nodis_node_next_sibling(n)) {
        int is_header = !strcmp(nodis_node_tag(n), "header");
        if (!is_header && nodis_list_row_index(table, n, &k) != NODIS_OK) continue; /* (a spare one) */
        high += nodis_node_rect(n).h;
        for (cell = is_header ? nodis_node_first_child(n) : NULL; cell; cell = nodis_node_next_sibling(cell))
            if (!is_hidden_cell(cell)) wide += nodis_node_rect(cell).w;
    }
    nodis_node_get_number(table, "offset_x", &x);
    nodis_node_get_number(table, "offset_y", &y);
    CHECK(fabs(high - all.h) < 1.5 && fabs(wide - all.w) < 1.5 && x == 0 && y == 0);
    if (fabs(high - all.h) >= 1.5 || fabs(wide - all.w) >= 1.5)
        fprintf(stderr, "  the table is %gx%g, what is in it %gx%g\n", all.w, all.h, wide, high);
}

void check_columns_shown(const lab_table *t) {
    double width = nodis_node_rect(t->table).w; /* (the scale of the tests' display is 1) */
    size_t i;
    check_fit(t->table);
    for (i = 0; i < t->kind->column_count; i++) {
        const lab_table_column *c = &t->kind->columns[i];
        nodis_node *title = title_of(t, i);
        double is = nodis_node_rect(title).w;
        CHECK(is_hidden_cell(title) == !lab_table_fits(t, i, width));
        if (is_hidden_cell(title)) continue;
        CHECK(c->grows ? is >= c->width - 0.5 : fabs(is - c->width) < 1);
        CHECK(fabs(t->widths[i] - is) < 1);
    }
}

void sort_by(const lab_table *t, size_t column) {
    nodis_rect r = nodis_node_rect(title_of(t, column)), all = nodis_node_rect(nodis_window_root(app->win));
    CHECK(r.w > 0 && r.y > all.y && r.y + r.h < all.y + all.h); /* (it can be clicked) */
    click_at(r.x + r.w / 2, r.y + r.h / 2, 1, SDL_KMOD_NONE);
}
int is_sorted_by(const lab_table *t, size_t column, int is_descending) {
    int64_t k = -1;
    int is_down = 0;
    nodis_node_get_int(t->table, "sort_column", &k);
    nodis_node_get_bool(t->table, "sort_descending", &is_down);
    return k == place_of(t, column) && is_down == is_descending && are_rows_shown(t);
}

void activate(nodis_node *n, SDL_Keycode key) {
    CHECK(in_window(n));
    lab_focus(n);
    press(key);
}

/* (a key goes to what has the focus when it comes: so the next one waits for this) */
static lab_table *select_in;
static const char *const *to_select;
static int pressed;
void select_these(lab_table *t, const char *const *names) {
    select_in = t;
    to_select = names;
    pressed = 0;
}
int are_selected(void) {
    if (!*to_select) return 1;
    if (lab_names_has(&select_in->selected, *to_select)) {
        to_select++;
        pressed = 0;
    } else if (!pressed) {
        activate(part_in(select_in, *to_select, LAB_TABLE_CHECKBOX), SDLK_SPACE);
        pressed = 1;
    }
    return 0;
}

void search_in(lab_table *t, const char *text) {
    lab_str(t->search, "value", "");
    lab_focus(t->search);
    type_text(text);
}

/* the option whose `key`, "text" or "value", is this one; -1: none is */
static int option_index(const nodis_node *dropdown, const char *key, const char *text) {
    nodis_node *n = nodis_node_first_child((nodis_node *)dropdown);
    const char *has = "";
    int i = 0;
    for (; n; n = nodis_node_next_sibling(n), i++)
        if (nodis_node_get_string(n, key, &has) == NODIS_OK && !strcmp(has, text)) return i;
    return -1;
}
void choose_in(nodis_node *dropdown, const char *text) {
    const char *now = "";
    int to = option_index(dropdown, "text", text), from, moves;
    nodis_node_get_string(dropdown, "value", &now);
    from = option_index(dropdown, "value", now);
    if (from < 0) from = option_index(dropdown, "text", now); /* (an option without a value has its text as that) */
    CHECK(to >= 0 && from >= 0);
    moves = to - from;
    activate(dropdown, SDLK_RETURN);
    for (; moves; moves += moves > 0 ? -1 : 1) press(moves > 0 ? SDLK_DOWN : SDLK_UP);
    press(SDLK_RETURN);
}

void write_in(nodis_node *input, const char *text) {
    lab_focus(input);
    press_with(SDLK_A, SDL_KMOD_CTRL);
    if (*text) type_text(text);
    else press(SDLK_DELETE);
}

char copied[4096];
void copy_text(nodis_node *view) {
    SDL_SetClipboardText("");
    lab_focus(view);
    press_with(SDLK_A, SDL_KMOD_CTRL);
    press_with(SDLK_C, SDL_KMOD_CTRL);
}
int is_text_copied(void) {
    char *text = SDL_GetClipboardText();
    snprintf(copied, sizeof copied, "%s", text ? text : "");
    SDL_free(text);
    return copied[0] != '\0';
}

static int text_is(const nodis_node *n, const char *want) {
    const char *text = "";
    nodis_node_get_string(n, "text", &text);
    return !strcmp(text, want);
}
int total_has(const lab_table *t, const char *text) { return are_rows_shown(t) && strstr(texts(t->total), text); }
int page_is(const lab_table *t, const char *text) {
    return in_window(t->pager) && are_rows_shown(t) && text_is(t->page_text, text);
}

static lab_items *menu_of; /* the table with the open menu */
void open_menu(lab_items *x, const char *name) {
    menu_of = x;
    activate(part_in(&x->table, name, LAB_TABLE_MENU), SDLK_RETURN);
}
int is_menu(void) { return (nodis_node_state(menu_of->menu) & NODIS_STATE_OPEN) != 0; }
const char *menu_texts(void) { return texts(menu_of->menu); }
void pick(const char *text) {
    nodis_node *n = nodis_node_first_child(menu_of->menu);
    press(SDLK_HOME);
    for (; n && strcmp(texts(n) + 1, text); n = nodis_node_next_sibling(n)) press(SDLK_DOWN);
    CHECK(n != NULL);
    press(SDLK_RETURN);
}

const char *bulk_texts(const lab_items *x) {
    static char all[400];
    const char *after = x->table.selected.count ? strstr(texts(x->table.tools), "|Clear") : NULL;
    snprintf(all, sizeof all, "%s", after ? after + strlen("|Clear") : "");
    return all;
}
nodis_node *bulk_button(const lab_items *x, lab_change_kind change) {
    const lab_item_action *a = lab_item_actions(x->kind);
    size_t i = 0;
    while (a[i].change != change) i++;
    CHECK(in_window(x->bulk[i]));
    return x->bulk[i];
}

/* --------------------------------- how long a pass of the window's loop takes */

#define TIMES 8
#define PASSES 25 /* until it is over */
/* A pass is smooth when the window's thread works less than so many times the reference: 20 times its 2.5 ms on the
 * laptop where SMOOTH_MS was set, 50 ms. (An optimized build only: elsewhere SMOOTH_MS, as before.) */
#define SMOOTH_REFERENCES 20.0

/* The reference: work of the kind that a pass does (it writes pixels, and reads and compares in memory), measured as a
 * pass is (longest_work_ms). How long it takes is what this computer does now: what else runs beside the test makes a
 * processor slower (its other half of a core is busy, its clock is lower, its caches and memory are shared), and a
 * pass of the window as much. Round 5c: jobs-many measured 54.8 ms for a page beside other tests that takes 23.5 ms
 * alone, as the processor's time of its thread too. The best of three, in ms. */
#define REFERENCE_BYTES (4u << 20)
static volatile unsigned reference_sum; /* (what it found: it is done, and not left out) */
static double reference_ms(void) {
    static unsigned char *from, *to;
    double best = 1e9;
    int k, r;
    if (!from && ((from = calloc(1, REFERENCE_BYTES)) == NULL || (to = calloc(1, REFERENCE_BYTES)) == NULL)) return 1;
    for (k = 0; k < 3; k++) {
        double began = work_ms();
        unsigned add = 0, i;
        for (r = 0; r < 2; r++) {
            memcpy(to, from, REFERENCE_BYTES);
            for (i = 0; i < REFERENCE_BYTES; i += 16) {
                from[i] = (unsigned char)(from[i] + to[(i * 7u) & (REFERENCE_BYTES - 1)]);
                add += from[i] > 128 ? from[i] : 3u * from[i];
            }
        }
        reference_sum = add;
        best = SDL_min(best, work_ms() - began);
    }
    return best > 0 ? best : 1e-3;
}
static double reference; /* as it was before the act */

/* (in a pass of the window's loop of its own) */
static void work_slowly(void *user) {
    double from = work_ms(), slow = 2 * SMOOTH_REFERENCES * reference;
    volatile Uint64 sum = 0;
    (void)user;
    while (work_ms() - from < slow) sum = sum + 1;
}
void slow_pass(int i) {
    (void)i;
    CHECK(nodis_window_post(app->win, work_slowly, NULL) == NODIS_OK);
}

int all_done(const act *acts, size_t count) {
    static const act *done; /* (a step asks once more) */
    static size_t at;
    static int i, waited;
    static double least[2] = {1e9, 1e9}, times[2] = {1e9, 1e9}; /* there, and back: in references, and in ms */
    int is_slow;
    if (acts == done) return 1;
    if (waited) {
        if (++waited < PASSES) return 0;
        least[i % 2] = SDL_min(least[i % 2], longest_work_ms() / reference);
        times[i % 2] = SDL_min(times[i % 2], longest_work_ms());
        i++;
    }
    if (i == TIMES) {
        is_slow = acts[at].act == slow_pass;
        printf("  %-24s %5.1f ms, and back %5.1f ms (%4.1f and %4.1f times the reference)\n", acts[at].what, times[0],
               times[1], least[0], least[1]);
#ifdef NDEBUG
        if (is_slow) CHECK(least[0] >= SMOOTH_REFERENCES && least[1] >= SMOOTH_REFERENCES); /* (it is not smooth) */
        else CHECK(least[0] < SMOOTH_REFERENCES && least[1] < SMOOTH_REFERENCES);
#else
        if (!is_slow) CHECK(times[0] < SMOOTH_MS && times[1] < SMOOTH_MS);
#endif
        least[0] = least[1] = times[0] = times[1] = 1e9;
        i = 0;
        at++;
    }
    waited = at < count;
    if (at == count) {
        at = 0;
        done = acts;
        return 1;
    }
    reference = reference_ms();
    acts[at].act(i);
    measure_passes();
    return 0;
}

/* ----------------------------------------------------- the neuromz program */

static char *said; /* its last output */

const char *cli_run(const char *const *args) {
    int code = -1;
    SDL_free(said);
    said = run_program(args, NULL, &code);
    CHECK(code == 0);
    if (code) fprintf(stderr, "  the program says: %s\n", said ? said : "");
    return said ? said : "";
}

const char *cli_run_input(const char *const *args, const char *input) {
    int code = -1;
    SDL_free(said);
    said = run_program(args, input, &code);
    CHECK(code == 0);
    if (code) fprintf(stderr, "  the program says: %s\n", said ? said : "");
    return said ? said : "";
}

const char *cli(const char *a, const char *b, const char *c, const char *d) {
    const char *const args[] = {cli_program, "--profile", lab_or_none(app->status->profile), a, b, c, d, NULL};
    return cli_run(args);
}

void cli_free(void) {
    SDL_free(said);
    said = NULL;
}

void run_in_music(const char *const *more) {
    const char *args[24] = {cli_program, "--profile", "gpu", "--project", "music"};
    size_t i;
    for (i = 5; *more && i < COUNT(args) - 1; i++) args[i] = *more++;
    args[i] = NULL;
    cli_run(args);
}

const char *cli_in_music(const char *a, const char *b, const char *c, const char *d) {
    const char *const args[] = {cli_program, "--profile", "gpu", "--project", "music", a, b, c, d, NULL};
    return cli_run(args);
}

void save_model(const char *model, const char *file) {
    char path[1024];
    const char *const args[] = {"-m", model, "save", path, NULL};
    in_dir(path, sizeof path, file);
    run_in_music(args);
}
int same_files(const char *a, const char *b) {
    char path[1024];
    size_t na = 0, nb = 0;
    void *pa, *pb;
    int same;
    in_dir(path, sizeof path, a);
    pa = SDL_LoadFile(path, &na);
    in_dir(path, sizeof path, b);
    pb = SDL_LoadFile(path, &nb);
    same = pa && pb && na && na == nb && !memcmp(pa, pb, na);
    SDL_free(pa);
    SDL_free(pb);
    return same;
}
/* the file saved again without its app_data: the server keeps there which job wrote it (j1 or j2), not the model */
static void without_app_data(const char *file, const char *as) {
    char path[1024];
    nmz_net *net = NULL;
    in_dir(path, sizeof path, as);
    SDL_RemovePath(path); /* (an earlier one is not this) */
    in_dir(path, sizeof path, file);
    if (nmz_net_load(&net, path) != NMZ_OK) return; /* (then it is not there, and not the same) */
    nmz_net_set_app_data(net, NULL);
    in_dir(path, sizeof path, as);
    nmz_net_save(net, path);
    nmz_net_free(net);
}
int same_models(const char *a, const char *b) {
    save_model(a, "a.nmz");
    save_model(b, "b.nmz");
    without_app_data("a.nmz", "a-model.nmz");
    without_app_data("b.nmz", "b-model.nmz");
    return same_files("a-model.nmz", "b-model.nmz");
}

int cli_has_result(const char *key, double value) {
    char want[64];
    double number = 0;
    const char *at;
    snprintf(want, sizeof want, "\"%s\":", key);
    at = said ? strstr(said, "\"result\":") : NULL; /* (before it is the progress, maybe of an earlier epoch) */
    at = at ? strstr(at, want) : NULL;
    if (at && SDL_sscanf(at + strlen(want), "%lf", &number) == 1 && fabs(number - value) < 1e-5) return 1;
    fprintf(stderr, "  the program says: %s\n  expected: %s %g\n", said ? said : "", want, value);
    return 0;
}

int is_wide_enough(const nodis_node *n) { return nodis_node_rect(n).w >= 150; }

int cli_says(const char *want) {
    if (said && strstr(said, want)) return 1;
    fprintf(stderr, "  the program says: %s\n  expected: %s\n", said ? said : "", want);
    return 0;
}

/* -------------------------------------------------------- the same as it */

void check_server_cards(void) {
    static const struct {
        const char *label, *key;
    } limits[] = {{"Project storage", "quota_mb"},   {"Jobs at the same time", "max_concurrent_jobs"},
                  {"Jobs waiting", "max_queued_jobs"}, {"Epochs of a job", "max_epochs"},
                  {"GPU time a day", "gpu_minutes_per_day"}, {"Model kept loaded", "max_keep_alive_minutes"}};
    char a[128], b[128], c[128], want[600];
    const char *at;
    size_t i;
    int count = 0, commas = 0;
    cli("show", "server", NULL, NULL);
    value_in(card(LAB_CARD_SERVER), "Version", a, sizeof a);
    snprintf(want, sizeof want, "neuromz-server %s, up ", a);
    CHECK(a[0] && cli_says(want));
    snprintf(want, sizeof want, "|Address|%s", app->status->host);
    CHECK(has(card(LAB_CARD_SERVER), want));
    value_in(card(LAB_CARD_YOU), "User", a, sizeof a);
    value_in(card(LAB_CARD_YOU), "Role", b, sizeof b);
    value_in(card(LAB_CARD_PROJECTS), "Stored", c, sizeof c);
    snprintf(want, sizeof want, "You: %s, %s in project default, %s stored", a, b, c);
    CHECK(cli_says(want));
    for (i = 0; i < COUNT(limits); i++) {
        value_in(card(LAB_CARD_LIMITS), limits[i].label, a, sizeof a);
        snprintf(want, sizeof want, "%s %d", limits[i].key, atoi(a));
        if (a[0]) CHECK(cli_says(want));
        count += a[0] != '\0';
    }
    for (at = strstr(said, "Limits:"); at && *at && *at != '\n'; at++) commas += *at == ',';
    CHECK(count == commas + 1); /* it lists no more than Home */
    cli("show", "server", "--full", NULL);
    value_in(card(LAB_CARD_YOU), "User", a, sizeof a);
    snprintf(want, sizeof want, "You: %s (hmac-sha256, token ", a);
    CHECK(has(card(LAB_CARD_YOU), "|Signed in with|token") && cli_says(want));
}

void check_devices(void) {
    const lab_status *s = app->status;
    char want[600];
    size_t i;
    cli("show", "device", "--full", NULL);
    CHECK(s->device_count == 2);
    for (i = 0; i < s->device_count; i++) {
        const lab_device *d = &s->devices[i];
        const char *label = strcmp(d->name, "cuda") ? "CPU" : "GPU", *text = d->ready ? d->description : d->reason;
        /* (the reason on this computer goes on with the folder of the program that asks) */
        int length = (int)(s->local && !d->ready ? strcspn(text, "(") : strlen(text));
        int is_default = !strcmp(d->name, s->default_device);
        snprintf(want, sizeof want, "|%s%s|%s|", label, is_default ? "|default" : "",
                 d->ready ? "ready" : "not usable");
        CHECK(has(card(LAB_CARD_DEVICES), want));
        CHECK(has(card(LAB_CARD_DEVICES), text));
        snprintf(want, sizeof want, "  %-6s %s%.*s", d->name, d->ready ? "ready: " : "not usable: ", length, text);
        CHECK(cli_says(want));
        if (is_default) {
            snprintf(want, sizeof want, s->local ? "Device: %s [auto]" : ": %s (the server's default", d->name);
            CHECK(cli_says(want));
        }
        if (d->ready && d->total_mb > 0) {
            snprintf(want, sizeof want, "|%.0f MiB", d->total_mb);
            CHECK(has(card(LAB_CARD_DEVICES), want) && cli_says(want + 1));
        }
    }
}

void check_other_cards(void) {
    const lab_status *s = app->status;
    char want[600], name[100], size[48];
    size_t i;
    cli("project", "list", NULL, NULL);
    for (i = 0; i < s->project_count; i++) {
        const lab_project *p = &s->projects[i];
        value_in(card(LAB_CARD_PROJECTS), p->name, name, sizeof name);
        CHECK((strcmp(name, "current") == 0) == p->is_default); /* (no other was chosen) */
        lab_format_bytes(p->usage, size, sizeof size);
        snprintf(want, sizeof want, "|%s%s|%s", p->name, p->is_default ? "|current" : "", size);
        CHECK(has(card(LAB_CARD_PROJECTS), want));
        snprintf(want, sizeof want, "%s%-20s owner %-14s %-10s", p->is_default ? "*" : " ", p->name, p->owner, size);
        CHECK(cli_says(want));
    }
    check_devices();
    cli("jobs", "list", "--state", "running");
    snprintf(want, sizeof want, "(%d with state running", (int)s->running);
    CHECK(in_window(app->home.running.panel) == (s->running > 0) && cli_says(want));
}

int same_uptime(void) {
    char up[64], want[80];
    lab_backend_refresh(app->backend);
    value_in(card(LAB_CARD_SERVER), "Up for", up, sizeof up);
    snprintf(want, sizeof want, ", up %s\n", up);
    return strstr(cli("show", "server", NULL, NULL), want) != NULL;
}
