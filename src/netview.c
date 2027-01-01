/* netview.c — (round 6c) the network explorer, in the Network tab of a model's page (netview.h). The command layer's
 * nmzc_explore_* read the model, here or on a server, on a thread of their own (backend.h: lab_backend_explore); this
 * holds what they read and draws it with Nodis's "graph": a column of circles for each stage (and one for the net's
 * input before them), and curves from the neurons a stage reads to its own, coloured by their weights.
 *
 * The graph holds only what is in the view. Lab places every one of its nodes itself, and the view is Lab's: it keeps
 * the graph at zoom 1 and its own pan at 0 (the wheel is Lab's, and after a drag of the background the graph is made
 * again where the drag left it), so that Lab knows where each node and each line is. What Nodis's graph cannot do yet is
 * done so, and noted in NODIS-NOTES.md (notes 38 to 44): a line cannot be clicked (Lab finds the line under the mouse
 * itself), a node cannot be coloured (the lines into a neuron light up with its A, and its A is under it), the view
 * cannot be read or set by code, a node cannot be taken out (the graph is cleared and made again).
 *
 * Memory: the numbers read come in slices of a stage's neurons by their source's, a view's height of neurons each way.
 * What the view needs and what is near it (the next view each way) is asked for, what is in view first; what it needs no
 * more is freed at once. All of it together, held and on its way, stays within explore_memory_kb: what is near is not
 * asked for when it would not fit, and what is in view but does not fit is drawn without its numbers, which is said. */
#include "netview.h"

#include "app.h"
#include "backend/config.h"
#include "backend/rights.h"
#include "backend/text.h"
#include "format.h"
#include "ui.h"

#include <SDL3/SDL_keycode.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SENTENCE_WIDTH 420 /* the sentence's entry, at most; it shrinks with the window */
#define POS_WIDTH 220      /* the token picker */
#define LINE_SAMPLES 24    /* a line's curve, in straight pieces, to find the one under the mouse */

static const nodis_theme *theme_of(const lab_net_view *x) { return nodis_window_theme(x->app->win); }

/* --------------------------------------------------------------- the rights */

int lab_net_may(const lab_status *s, const lab_model *m) {
    return m && !m->is_partial && (s->local || (s->can.explore && lab_may_read(s->role)));
}

/* --------------------------------------------------------------- geometry */

/* in logical pixels, from the theme: a neuron (Nodis's circle), the room from one column to the next and from one
 * neuron to the next (the circle and its title under it), and the margin around them */
static double dot_size(const lab_net_view *x) { return theme_of(x)->spacing[6]; }
static double column_pitch(const lab_net_view *x) { return theme_of(x)->spacing[6] + 3 * theme_of(x)->spacing[7]; }
static double row_pitch(const lab_net_view *x) {
    const nodis_theme *t = theme_of(x);
    return t->spacing[6] + round(1.5 * t->font_small) + t->spacing[1];
}
static double margin(const lab_net_view *x) { return theme_of(x)->spacing[5]; }

static int column_count(const lab_net_view *x) { return x->stage_count + 1; }

static long long units_of(const lab_net_view *x, int column) {
    return column ? x->stages[column - 1].units : x->input_count;
}

static int source_of(const lab_net_view *x, int stage) {
    int s = x->stages[stage].source;
    return s >= -1 && s < x->stage_count ? s + 1 : 0;
}

static const char *column_name(const lab_net_view *x, int column) {
    return column ? x->stages[column - 1].name : "input";
}

/* the neurons of a view's height, and so of a slice each way */
static long long rows_in_view(const lab_net_view *x) {
    long long rows = (long long)floor((x->height - margin(x)) / row_pitch(x));
    return rows > 0 ? rows : 1;
}

static double column_x(const lab_net_view *x, int column) { return margin(x) + column * column_pitch(x) - x->vx; }

static double unit_y(const lab_net_view *x, int column, long long unit) {
    return margin(x) + ((double)unit - x->offset[column]) * row_pitch(x);
}

/* the columns in view at vx: [*first, *last] (last < first: none) */
static void columns_at(const lab_net_view *x, double vx, int *first, int *last) {
    double c = column_pitch(x), d = dot_size(x), m = margin(x);
    long long a = (long long)floor((vx - m - d) / c) + 1, b = (long long)ceil((vx + x->width - m) / c) - 1;
    if (a < 0) a = 0;
    if (b > column_count(x) - 1) b = column_count(x) - 1;
    *first = (int)a;
    *last = (int)b;
}

/* its neurons in view: [*first, *last] (last < first: none) */
static void units_in_view(const lab_net_view *x, int column, long long *first, long long *last) {
    double r = row_pitch(x), off = x->offset[column], m = margin(x);
    long long a = (long long)floor(off - (m + dot_size(x)) / r) + 1, b = (long long)ceil(off + (x->height - m) / r) - 1;
    if (a < 0) a = 0;
    if (b > units_of(x, column) - 1) b = units_of(x, column) - 1;
    *first = a;
    *last = b;
}

/* the view's left edge when the last column is at its right edge (or the first at its left, if all fit) */
static double most_vx(const lab_net_view *x) {
    double v = 2 * margin(x) + (column_count(x) - 1) * column_pitch(x) + dot_size(x) - x->width;
    return v > 0 ? v : 0;
}

static void keep_in_bounds(lab_net_view *x) {
    int c;
    if (x->vx > most_vx(x)) x->vx = most_vx(x);
    if (!(x->vx >= 0)) x->vx = 0;
    for (c = 0; c < column_count(x); c++) {
        double most = (double)(units_of(x, c) - 1);
        if (x->offset[c] > most) x->offset[c] = most;
        if (!(x->offset[c] >= 0)) x->offset[c] = 0;
    }
}

/* --------------------------------------------------------------- the memory */

static void held_free(lab_net_held *h) {
    if (!h) return;
    free(h->numbers);
    free(h);
}

/* it goes: what it counted for is free again */
static void drop(lab_net_view *x, lab_net_held **at) {
    lab_net_held *h = *at;
    *at = h->next;
    x->held_numbers -= h->count;
    held_free(h);
}

static void drop_all(lab_net_view *x) {
    while (x->held) drop(x, &x->held);
}

/* the values held are of another text or position now */
static void drop_values(lab_net_view *x) {
    lab_net_held **at = &x->held;
    while (*at)
        if ((*at)->is_values) drop(x, at);
        else at = &(*at)->next;
    x->values_tag = 0;
    x->values_gen++;
}

static int same_slice(const lab_slice *a, const lab_slice *b) {
    return a->stage == b->stage && a->from == b->from && a->count == b->count && a->in_from == b->in_from &&
           a->in_count == b->in_count;
}

static lab_net_held *find_held(const lab_net_view *x, int is_values, const lab_slice *s) {
    lab_net_held *h;
    for (h = x->held; h; h = h->next)
        if (h->is_values == is_values && same_slice(&h->slice, s)) return h;
    return NULL;
}

/* what a view wants */
typedef struct want {
    int is_values;
    lab_slice slice;
    size_t count, weights;
    long long kernel;
    int in_view;
} want;

typedef struct wants {
    want *all;
    size_t count, room;
    int is_broken;
} wants;

static void want_add(wants *w, const want *one) {
    if (w->count == w->room) {
        size_t room = w->room ? 2 * w->room : 64;
        want *more = realloc(w->all, room * sizeof *more);
        if (!more) {
            w->is_broken = 1;
            return;
        }
        w->all = more;
        w->room = room;
    }
    w->all[w->count++] = *one;
}

/* the slices of neurons [a, b] of a column, by slices of `rows`: their first and last */
static void slices_of(long long a, long long b, long long rows, long long *first, long long *last) {
    *first = a / rows;
    *last = b / rows;
}

/* a weights slice of stage s, neurons slice k by its source's slice i (-1: its biases alone) */
static void want_weights(const lab_net_view *x, wants *w, int s, long long k, long long i, long long rows, int in_view) {
    const lab_net_stage *st = &x->stages[s];
    long long units = st->units, inputs = st->inputs;
    want one;
    memset(&one, 0, sizeof one);
    one.slice.stage = s;
    one.slice.from = k * rows;
    one.slice.count = units - one.slice.from < rows ? units - one.slice.from : rows;
    one.kernel = st->kernel > 0 ? st->kernel : 1;
    one.in_view = in_view;
    if (one.slice.count <= 0) return;
    if (st->links == LAB_LINKS_ONE_TO_ONE) {
        one.slice.in_from = one.slice.from;
        one.slice.in_count = one.slice.count;
        one.weights = (size_t)one.slice.count * (size_t)one.kernel;
    } else if (i >= 0 && st->links != LAB_LINKS_NONE) {
        one.slice.in_from = i * rows;
        one.slice.in_count = inputs - one.slice.in_from < rows ? inputs - one.slice.in_from : rows;
        if (one.slice.in_count <= 0) return;
        one.weights = (size_t)one.slice.count * (size_t)one.slice.in_count * (size_t)one.kernel;
    }
    one.count = one.weights + (size_t)one.slice.count;
    want_add(w, &one);
}

/* all that the view at vx wants, what is in view first */
static void wanted(const lab_net_view *x, double vx, wants *w) {
    long long rows = rows_in_view(x);
    int first, last, near_first, near_last, c, pass;
    double was = x->vx;
    ((lab_net_view *)x)->vx = vx; /* (the view there) */
    columns_at(x, vx, &first, &last);
    near_first = first - (last - first + 1), near_last = last + (last - first + 1);
    if (near_first < 1) near_first = 1;
    if (near_last > column_count(x) - 1) near_last = column_count(x) - 1;
    for (pass = 0; pass < 2; pass++) /* what is in view, then what is near */
        for (c = near_first; c <= near_last; c++) {
            const lab_net_stage *st = &x->stages[c - 1];
            int sc = source_of(x, c - 1), in_view_column = c >= first && c <= last, source_shown = sc >= first && sc <= last;
            long long u0, u1, i0, i1, k0, k1, j0, j1, k, i;
            units_in_view(x, c, &u0, &u1);
            if (u1 < u0) continue;
            slices_of(u0, u1, rows, &k0, &k1);
            units_in_view(x, sc, &i0, &i1);
            if (i1 < i0) i0 = i1 = 0;
            slices_of(i0, i1, rows, &j0, &j1);
            for (k = k0 - 1; k <= k1 + 1; k++) {
                int unit_in_view = in_view_column && k >= k0 && k <= k1;
                if (k < 0 || k * rows >= st->units) continue;
                if (st->links == LAB_LINKS_NONE || st->links == LAB_LINKS_ONE_TO_ONE) {
                    if ((st->links != LAB_LINKS_NONE || st->has_bias) && unit_in_view == !pass)
                        want_weights(x, w, c - 1, k, -1, rows, unit_in_view);
                } else {
                    for (i = j0 - 1; i <= j1 + 1; i++) { /* (the source's near slices only while it shows) */
                        int in_view = unit_in_view && i >= j0 && i <= j1;
                        if (i < 0 || i * rows >= st->inputs || (!source_shown && (i < j0 || i > j1))) continue;
                        if (in_view == !pass) want_weights(x, w, c - 1, k, i, rows, in_view);
                    }
                }
                if (x->text && st->has_values && unit_in_view == !pass) {
                    want one;
                    memset(&one, 0, sizeof one);
                    one.is_values = 1;
                    one.slice.stage = c - 1;
                    one.slice.from = k * rows;
                    one.slice.count = st->units - one.slice.from < rows ? st->units - one.slice.from : rows;
                    one.count = 3 * (size_t)one.slice.count;
                    one.in_view = unit_in_view;
                    want_add(w, &one);
                }
            }
        }
    ((lab_net_view *)x)->vx = was;
}

static void say_read_error(lab_net_view *x, const char *error) {
    if (!x->read_error || strcmp(x->read_error, error)) lab_copy_text(&x->read_error, error);
}

/* Ask for what the view at vx wants and is not here, within the setting; free what it does not want. 1: all that is in
 * view is here (or cannot come). */
static int ask_for(lab_net_view *x, double vx) {
    wants w = {0};
    lab_net_held **at, *h;
    lab_neurons *asks = NULL;
    size_t i, ask_count = 0, ask_numbers = 0;
    int all_here = 1;
    wanted(x, vx, &w);
    x->views++;
    for (i = 0; i < w.count; i++)
        if ((h = find_held(x, w.all[i].is_values, &w.all[i].slice)) != NULL) h->used = x->views;
    for (at = &x->held; *at;) /* what the view has left: freed at once (on its way: not read, or freed when it comes) */
        if ((*at)->used != x->views &&
            (!(*at)->tag || (!(*at)->is_values && lab_backend_explore_forget(x->app->backend, (*at)->tag))))
            drop(x, at);
        else
            at = &(*at)->next;
    x->is_short = 0;
    if (!w.is_broken) asks = calloc(w.count ? w.count : 1, sizeof *asks);
    for (i = 0; asks && i < w.count; i++) {
        const want *one = &w.all[i];
        if ((h = find_held(x, one->is_values, &one->slice)) != NULL) {
            if (one->in_view && !h->numbers && !h->failed) all_here = 0;
            continue;
        }
        if (one->is_values && x->values_tag) { /* (one pass at a time: the rest after it) */
            if (one->in_view) all_here = 0;
            continue;
        }
        if (x->held_numbers + ask_numbers + one->count > x->most_numbers) { /* (it does not fit) */
            x->is_short |= one->in_view;
            continue;
        }
        if (!(h = calloc(1, sizeof *h))) break;
        h->is_values = one->is_values;
        h->slice = one->slice;
        h->count = one->count;
        h->weights = one->weights;
        h->kernel = one->kernel;
        h->used = x->views;
        h->tag = one->is_values ? 0 : ++x->next_tag;
        if (!one->is_values && lab_backend_explore_weights(x->app->backend, h->tag, &h->slice)) {
            held_free(h);
            say_read_error(x, "Out of memory");
            continue;
        }
        if (one->is_values) {
            asks[ask_count].stage = one->slice.stage;
            asks[ask_count].from = one->slice.from;
            asks[ask_count].count = one->slice.count;
            ask_count++;
            ask_numbers += one->count;
        }
        h->next = x->held;
        x->held = h;
        x->held_numbers += h->count;
        if (one->in_view) all_here = 0;
    }
    if (ask_count) { /* one pass for them all */
        x->values_tag = ++x->next_tag;
        for (h = x->held; h; h = h->next)
            if (h->is_values && !h->numbers && !h->failed && !h->tag) h->tag = x->values_tag;
        if (lab_backend_explore_values(x->app->backend, x->values_tag, x->text, x->text_n, x->pos, asks,
                                       (int)ask_count)) {
            for (at = &x->held; *at;)
                if ((*at)->tag == x->values_tag) drop(x, at);
                else at = &(*at)->next;
            x->values_tag = 0;
            say_read_error(x, "Out of memory");
        }
    }
    if (w.is_broken || !asks) say_read_error(x, "Out of memory");
    if (x->held_numbers > x->peak_numbers) x->peak_numbers = x->held_numbers;
    free(asks);
    free(w.all);
    return all_here;
}

size_t lab_net_held_numbers(const lab_net_view *x) { return x->held_numbers; }

/* ------------------------------------------------------------ what is held */

/* the weight of line input -> unit of stage s (NaN: not here), and its kernel's numbers */
static double weight_of(const lab_net_view *x, int s, long long unit, long long input, const float **kernel) {
    const lab_net_held *h;
    const lab_net_stage *st = &x->stages[s];
    for (h = x->held; h; h = h->next) {
        const lab_slice *sl = &h->slice;
        long long at;
        if (h->is_values || !h->numbers || sl->stage != s || unit < sl->from || unit >= sl->from + sl->count || !h->weights)
            continue;
        if (st->links == LAB_LINKS_ONE_TO_ONE) {
            if (input != unit) return NAN;
            at = (unit - sl->from) * h->kernel;
        } else {
            if (input < sl->in_from || input >= sl->in_from + sl->in_count) continue;
            at = ((unit - sl->from) * sl->in_count + (input - sl->in_from)) * h->kernel;
        }
        if (kernel) *kernel = h->numbers + at;
        if (h->kernel == 1) return h->numbers[at];
        {
            double sum = 0;
            long long k;
            for (k = 0; k < h->kernel; k++) sum += h->numbers[at + k];
            return sum / (double)h->kernel; /* (a kernel's line: the mean of its numbers) */
        }
    }
    return NAN;
}

static double bias_of(const lab_net_view *x, int s, long long unit) {
    const lab_net_held *h;
    for (h = x->held; h; h = h->next)
        if (!h->is_values && h->numbers && h->slice.stage == s && unit >= h->slice.from &&
            unit < h->slice.from + h->slice.count)
            return h->numbers[h->weights + (size_t)(unit - h->slice.from)];
    return NAN;
}

/* its Input, Z and A (0: not here) */
static int values_of(const lab_net_view *x, int s, long long unit, double *input, double *z, double *a) {
    const lab_net_held *h;
    for (h = x->held; h; h = h->next)
        if (h->is_values && h->numbers && h->slice.stage == s && unit >= h->slice.from &&
            unit < h->slice.from + h->slice.count) {
            size_t j = (size_t)(unit - h->slice.from), c = (size_t)h->slice.count;
            *input = h->numbers[j];
            *z = h->numbers[c + j];
            *a = h->numbers[2 * c + j];
            return 1;
        }
    return 0;
}

/* ---------------------------------------------------------------- showing */

static void say(lab_net_view *x, const char *text, int is_error) {
    const nodis_theme *t = theme_of(x);
    lab_changer_say(x->changer, text, is_error ? t->danger_text : t->text_muted);
}

static void info(lab_net_view *x, const char *text) { lab_str(x->info, "text", text); }

/* what the view holds, as a fact under it */
static void show_facts(lab_net_view *x) {
    char *text = NULL, held[32], most[32];
    if (!x->is_open) {
        lab_str(x->facts, "text", "");
        return;
    }
    lab_format_bytes((long long)(x->held_numbers * sizeof(float)), held, sizeof held);
    lab_format_bytes((long long)(x->most_numbers * sizeof(float)), most, sizeof most);
    if (x->last_column >= x->first_column)
        lab_say(&text, "%d stages; in view %s to %s · it holds %s of the %s that explore_memory_kb lets it hold%s",
                x->stage_count, column_name(x, x->first_column), column_name(x, x->last_column), held, most,
                x->is_short ? ": not all that is in view fits, and some of it shows without its numbers" : "");
    else
        lab_say(&text, "%d stages · it holds %s of %s", x->stage_count, held, most);
    lab_str(x->facts, "text", text ? text : "");
    free(text);
}

static void show_bar(lab_net_view *x) {
    int c;
    for (c = 0; x->stage_buttons && c < column_count(x); c++)
        lab_str(x->stage_buttons[c], "variant",
                c >= x->first_column && c <= x->last_column ? "primary" : "secondary");
}

/* After the user moved the view: the bar shows the first stage in view (its own scroll alone, not the page's, as
 * nodis_node_scroll_into_view would). */
static void follow_in_bar(lab_net_view *x) {
    nodis_rect b = nodis_node_rect(x->bar_row), n;
    float s = 1;
    double off = 0, left, right, w;
    if (!x->stage_buttons || x->first_column < 0 || x->first_column >= column_count(x) || b.w <= 0) return;
    n = nodis_node_rect(x->stage_buttons[x->first_column]);
    if (n.w <= 0) return;
    if (nodis_window_scale(x->app->win, &s) != NODIS_OK || !(s > 0)) s = 1;
    nodis_node_get_number(x->bar_row, "offset_x", &off);
    left = (n.x - b.x) / s + off, right = left + n.w / s, w = b.w / s;
    if (left < off) off = left;
    else if (right > off + w) off = right - w;
    else return;
    lab_num(x->bar_row, "offset_x", off);
}

/* the heads of the columns over them: the scroll they are in goes with the view */
static void show_heads(lab_net_view *x, double dx) {
    double c = column_pitch(x), d = dot_size(x);
    lab_num(x->heads, "offset_x", c + x->vx - dx - margin(x) + (c - d) / 2);
}

static int grow_dots(lab_net_view *x) {
    if (x->dot_count < x->dot_room) return 1;
    {
        size_t room = x->dot_room ? 2 * x->dot_room : 256;
        lab_net_dot *more = realloc(x->dots, room * sizeof *more);
        if (!more) return 0;
        x->dots = more;
        x->dot_room = room;
    }
    return 1;
}

static int grow_lines(lab_net_view *x) {
    if (x->line_count < x->line_room) return 1;
    {
        size_t room = x->line_room ? 2 * x->line_room : 1024;
        lab_net_line *more = realloc(x->lines, room * sizeof *more);
        if (!more) return 0;
        x->lines = more;
        x->line_room = room;
    }
    return 1;
}

/* a neuron's title: its number (a token's id), and its A when a sentence went through */
static void dot_title(const lab_net_view *x, int column, long long unit, char *out, size_t n) {
    double in, z, a;
    int is_token = column == 0 && x->stage_count && x->reads_text;
    if (column && values_of(x, column - 1, unit, &in, &z, &a)) snprintf(out, n, "%lld · %.3g", unit + 1, a);
    else snprintf(out, n, "%lld", is_token ? unit : unit + 1); /* (as the program numbers neurons: from 1) */
}

/* the graph anew, as the view is now */
static void draw(lab_net_view *x) {
    nodis_node *g = x->graph;
    const nodis_theme *t = theme_of(x);
    int c, first, last, selected = -1, count;
    long long *first_unit = NULL, *last_unit = NULL;
    int *first_id = NULL;
    double range = 0;
    x->dot_count = x->line_count = 0;
    lab_check(nodis_graph_clear(g));
    if (!x->is_open || x->width <= 0 || x->height <= 0) return;
    columns_at(x, x->vx, &first, &last);
    x->first_column = first, x->last_column = last;
    count = last >= first ? last - first + 1 : 0;
    first_unit = calloc(count ? (size_t)count : 1, sizeof *first_unit);
    last_unit = calloc(count ? (size_t)count : 1, sizeof *last_unit);
    first_id = calloc(count ? (size_t)count : 1, sizeof *first_id);
    if (!first_unit || !last_unit || !first_id) goto out;
    for (c = first; c <= last; c++) {
        long long u0, u1, u;
        units_in_view(x, c, &u0, &u1);
        first_unit[c - first] = u0, last_unit[c - first] = u1;
        first_id[c - first] = (int)x->dot_count;
        for (u = u0; u <= u1; u++) {
            char title[64];
            int id;
            if (!grow_dots(x)) goto out;
            dot_title(x, c, u, title, sizeof title);
            lab_check(nodis_graph_add_node(g, title, &id));
            lab_check(nodis_graph_add_port(g, id, NODIS_GRAPH_PORT_INPUT, NULL, NULL));
            lab_check(nodis_graph_add_port(g, id, NODIS_GRAPH_PORT_OUTPUT, NULL, NULL));
            lab_check(nodis_graph_set_node_position(g, id, column_x(x, c), unit_y(x, c, u)));
            x->dots[x->dot_count].column = c;
            x->dots[x->dot_count].unit = u;
            if (x->chosen.column == c && x->chosen.unit == u) selected = id;
            x->dot_count++;
        }
    }
    for (c = first < 1 ? 1 : first; c <= last; c++) { /* the lines into each column from its source's */
        const lab_net_stage *st = &x->stages[c - 1];
        int sc = source_of(x, c - 1), k = c - first, ks = sc - first, one_to_one;
        long long j, i;
        if (sc < first || sc > last) continue;
        one_to_one = st->links == LAB_LINKS_ONE_TO_ONE || (st->links == LAB_LINKS_NONE && st->units == st->inputs);
        if (st->links == LAB_LINKS_NONE && !one_to_one) continue; /* (no neuron reads one neuron: attention, ...) */
        for (j = first_unit[k]; j <= last_unit[k]; j++) {
            double in, z, a, lit = NAN;
            if (x->lit && values_of(x, c - 1, j, &in, &z, &a)) lit = a;
            for (i = one_to_one ? j : first_unit[ks]; i <= (one_to_one ? j : last_unit[ks]); i++) {
                int link;
                double value;
                if (i < first_unit[ks] || i > last_unit[ks]) continue;
                if (!grow_lines(x)) goto out;
                lab_check(nodis_graph_add_link(g, first_id[ks] + (int)(i - first_unit[ks]), 1,
                                               first_id[k] + (int)(j - first_unit[k]), 0, &link));
                value = x->lit ? lit : st->links == LAB_LINKS_NONE ? NAN : weight_of(x, c - 1, j, i, NULL);
                if (!isnan(value)) {
                    lab_check(nodis_graph_set_link_value(g, link, value));
                    if (fabs(value) > range) range = fabs(value);
                }
                x->lines[x->line_count].from = first_id[ks] + (int)(i - first_unit[ks]);
                x->lines[x->line_count].to = first_id[k] + (int)(j - first_unit[k]);
                x->lines[x->line_count].stage = c - 1;
                x->lines[x->line_count].unit = j;
                x->lines[x->line_count].input = i;
                x->line_count++;
            }
        }
    }
    lab_num(g, "value_range", range > 0 ? range : 1);
    lab_color(g, "near_color", t->border);
    lab_color(g, "far_color", x->lit ? t->warning : t->accent);
    lab_check(nodis_node_set_int(g, "selected_node", selected));
out:
    free(first_unit);
    free(last_unit);
    free(first_id);
    show_heads(x, 0);
    show_bar(x);
    show_facts(x);
}

/* the view moved, or more came: what it wants is asked for, and it is drawn (a jump waits until what shows there has
 * come, and then goes there) */
static void refresh(lab_net_view *x) {
    if (!x->is_open) return;
    keep_in_bounds(x);
    if (x->jump_to >= 0) {
        if (!ask_for(x, x->jump_vx)) return; /* (the spinner shows until then) */
        x->vx = x->jump_vx;
        x->jump_to = -1;
        lab_detach(x->loader);
        ask_for(x, x->vx);
        draw(x);
        x->jump_ms = (double)(lab_clock() - x->jump_began);
        x->loads++;
        return;
    }
    ask_for(x, x->vx);
    draw(x);
}

static void jump(lab_net_view *x, int column) {
    x->jump_to = column;
    x->jump_vx = column * column_pitch(x) - (x->width - margin(x)) / 3; /* (a third in: what it reads shows before it) */
    if (x->jump_vx > most_vx(x)) x->jump_vx = most_vx(x);
    if (x->jump_vx < 0) x->jump_vx = 0;
    x->jump_began = lab_clock();
    lab_place(x->bar_row, x->loader, NULL, 1);
    refresh(x);
}

/* ------------------------------------------------------ the neuron, the line */

static void show_chosen(lab_net_view *x) {
    lab_text t = {0};
    char *name;
    if (x->has_chosen_line) {
        const lab_net_line *l = &x->chosen_line;
        const lab_net_stage *st = &x->stages[l->stage];
        int sc = source_of(x, l->stage);
        const float *k = NULL;
        double w = weight_of(x, l->stage, l->unit, l->input, &k);
        if (sc == 0 && x->reads_text && st->links == LAB_LINKS_TABLE)
            lab_text_say(&t, "The line from token %lld to neuron %lld of %s", l->input, l->unit + 1, st->name);
        else
            lab_text_say(&t, "The line from neuron %lld of %s to neuron %lld of %s", l->input + 1, column_name(x, sc),
                         l->unit + 1, st->name);
        if (st->links == LAB_LINKS_NONE)
            lab_text_say(&t, ": it has no weight (the stage takes its source's value as it is)");
        else if (isnan(w))
            lab_text_say(&t, ": its weight is not read yet");
        else if (st->kernel > 1 && k) {
            long long i;
            lab_text_say(&t, ": its kernel of %lld numbers,", st->kernel);
            for (i = 0; i < st->kernel; i++) lab_text_say(&t, " %.6g", k[i]);
        } else
            lab_text_say(&t, ": weight %.6g", w);
    } else if (x->chosen.column > 0) {
        int s = x->chosen.column - 1;
        const lab_net_stage *st = &x->stages[s];
        double b = bias_of(x, s, x->chosen.unit), in, z, a;
        lab_text_say(&t, "Neuron %lld of %lld of %s: ", x->chosen.unit + 1, st->units, st->name);
        if (!st->has_bias) lab_text_say(&t, "no bias");
        else if (isnan(b)) lab_text_say(&t, "its bias is not read yet");
        else lab_text_say(&t, "bias %.6g", b);
        if (values_of(x, s, x->chosen.unit, &in, &z, &a)) {
            lab_text_say(&t, " · Input %.6g, Z %.6g, A %.6g", in, z, a);
            if (st->activation) lab_text_say(&t, " (%s)", st->activation);
            if (x->read_pos >= 0 && (size_t)x->read_pos < x->label_count)
                lab_text_say(&t, ", at token %lld %s", x->read_pos, x->labels[x->read_pos]);
        } else if (x->text && st->has_values) {
            lab_text_say(&t, " · its Input, Z and A are not read yet");
        }
    } else if (x->chosen.column == 0) {
        if (x->reads_text && x->stage_count && x->stages[0].links == LAB_LINKS_TABLE)
            lab_text_say(&t, "Token %lld of the vocabulary's %lld: the input that the network reads", x->chosen.unit,
                         x->input_count);
        else
            lab_text_say(&t, "Input %lld of %lld that the network reads", x->chosen.unit + 1, x->input_count);
    } else {
        lab_text_say(&t, "Click a neuron for its bias and its values, or a line for its weight");
    }
    name = t.is_broken ? NULL : (char *)lab_text_of(&t);
    info(x, name ? name : "Out of memory");
    lab_text_free(&t);
}

static void on_chosen(nodis_event *ev, void *user) {
    lab_net_view *x = user;
    int64_t id = -1;
    (void)ev;
    nodis_node_get_int(x->graph, "selected_node", &id);
    x->has_chosen_line = 0;
    if (id >= 0 && (size_t)id < x->dot_count) x->chosen = x->dots[id];
    else x->chosen.column = -1;
    show_chosen(x);
}

static float scale_of(const lab_net_view *x) {
    float s = 1;
    if (nodis_window_scale(x->app->win, &s) != NODIS_OK || !(s > 0)) s = 1;
    return s;
}

/* the window point in graph coordinates (the graph's own pan is 0: after a drag it is made again) */
static void to_graph(const lab_net_view *x, float wx, float wy, double *gx, double *gy) {
    nodis_rect r = nodis_node_rect(x->graph);
    float s = scale_of(x);
    *gx = (wx - r.x) / s;
    *gy = (wy - r.y) / s;
}

static int dot_at(const lab_net_view *x, double gx, double gy) {
    double d = dot_size(x), px, py;
    size_t i;
    for (i = 0; i < x->dot_count; i++)
        if (nodis_graph_get_node_position(x->graph, (int)i, &px, &py) == NODIS_OK &&
            hypot(gx - (px + d / 2), gy - (py + d / 2)) < d / 2)
            return (int)i;
    return -1;
}

static double to_segment(double px, double py, double ax, double ay, double bx, double by) {
    double dx = bx - ax, dy = by - ay, l = dx * dx + dy * dy, u = l > 0 ? ((px - ax) * dx + (py - ay) * dy) / l : 0;
    if (u < 0) u = 0;
    if (u > 1) u = 1;
    return hypot(px - (ax + u * dx), py - (ay + u * dy));
}

/* the line under graph point (gx, gy): the curve that the graph draws (from the right of the one circle to the left of
 * the other, its control points pulled out along the way, to the back of its arrowhead), at zoom 1; -1: none */
static int line_at(const lab_net_view *x, double gx, double gy) {
    double d = dot_size(x), width = 2, head, best = HUGE_VAL, near;
    int found = -1;
    size_t i;
    nodis_node_get_number(x->graph, "link_width", &width);
    if (!(width > 0)) width = 2;
    head = 4 + 2 * width;
    near = fmax(2 * width, theme_of(x)->spacing[1]);
    for (i = 0; i < x->line_count; i++) {
        double ax, ay, bx, by, p[8], ahead, pull, lx, ly, dist = HUGE_VAL;
        int k;
        if (nodis_graph_get_node_position(x->graph, x->lines[i].from, &ax, &ay) != NODIS_OK ||
            nodis_graph_get_node_position(x->graph, x->lines[i].to, &bx, &by) != NODIS_OK)
            continue;
        p[0] = ax + d, p[1] = ay + d / 2;
        p[6] = bx - head, p[7] = by + d / 2;
        if (gx < fmin(p[0], p[6]) - 40 - near || gx > fmax(p[0], bx) + 40 + near) continue;
        ahead = p[6] - p[0];
        pull = fmax(ahead / 2, 40 - ahead / 2);
        p[2] = p[0] + pull, p[3] = p[1], p[4] = p[6] - pull, p[5] = p[7];
        lx = p[0], ly = p[1];
        for (k = 1; k <= LINE_SAMPLES; k++) {
            double t = (double)k / LINE_SAMPLES, u = 1 - t;
            double cx = u * u * u * p[0] + 3 * u * u * t * p[2] + 3 * u * t * t * p[4] + t * t * t * p[6];
            double cy = u * u * u * p[1] + 3 * u * u * t * p[3] + 3 * u * t * t * p[5] + t * t * t * p[7];
            dist = fmin(dist, to_segment(gx, gy, lx, ly, cx, cy));
            lx = cx, ly = cy;
        }
        dist = fmin(dist, to_segment(gx, gy, lx, ly, bx, by + d / 2)); /* (the arrowhead) */
        if (dist < near && dist < best) best = dist, found = (int)i;
    }
    return found;
}

/* a click: on a line (and no neuron), that line */
static void on_click(nodis_event *ev, void *user) {
    lab_net_view *x = user;
    double gx, gy;
    int line;
    if (ev->button != NODIS_BUTTON_LEFT) return;
    to_graph(x, ev->x, ev->y, &gx, &gy);
    if (dot_at(x, gx, gy) >= 0 || (line = line_at(x, gx, gy)) < 0) return; /* (the graph chooses the neuron, or none) */
    x->chosen_line = x->lines[line];
    x->has_chosen_line = 1;
    nodis_event_stop(ev); /* (the neuron chosen before stays so) */
    show_chosen(x);
}

static void on_press(nodis_event *ev, void *user) {
    lab_net_view *x = user;
    double gx, gy;
    x->press_x = ev->x;
    x->press_y = ev->y;
    to_graph(x, ev->x, ev->y, &gx, &gy);
    x->pressed_dot = dot_at(x, gx, gy);
}

static void on_drag_start(nodis_event *ev, void *user) {
    (void)ev;
    ((lab_net_view *)user)->is_dragging = 1;
}

/* the heads go with the background that is dragged */
static void on_drag(nodis_event *ev, void *user) {
    lab_net_view *x = user;
    if (x->pressed_dot < 0) show_heads(x, (ev->x - x->press_x) / scale_of(x));
}

/* A drag of the background moved the graph's view: the view is there now, and the graph is made again at zoom 1, pan
 * 0. A neuron that was dragged goes back to its place. */
static void on_drag_end(nodis_event *ev, void *user) {
    lab_net_view *x = user;
    float s = scale_of(x);
    int c;
    x->is_dragging = 0;
    if (x->pressed_dot < 0 && x->is_open) {
        double dx = (ev->x - x->press_x) / s, dy = (ev->y - x->press_y) / s;
        x->vx -= dx;
        for (c = 0; c < column_count(x); c++) x->offset[c] -= dy / row_pitch(x);
    }
    refresh(x);
    follow_in_bar(x);
}

/* The wheel is the explorer's (the graph would zoom out: there is no zoom out, memory cannot hold all of it): over a
 * column it scrolls that column's neurons, with Shift (or sideways) the columns. */
static void on_wheel(nodis_event *ev, void *user) {
    lab_net_view *x = user;
    double gx, gy;
    nodis_event_stop(ev);
    if (!x->is_open || x->jump_to >= 0) return;
    to_graph(x, ev->x, ev->y, &gx, &gy);
    if ((ev->mods & NODIS_MOD_SHIFT) || ev->scroll_x != 0) {
        x->vx -= (ev->scroll_x != 0 ? -ev->scroll_x : ev->scroll_y) * column_pitch(x) / 2;
    } else {
        long long c = (long long)floor((gx + x->vx - margin(x) + (column_pitch(x) - dot_size(x)) / 2) / column_pitch(x));
        if (c < 0 || c >= column_count(x)) return;
        x->offset[c] -= ev->scroll_y * (double)(rows_in_view(x) > 3 ? rows_in_view(x) / 3 : 1);
    }
    refresh(x);
    follow_in_bar(x);
}

/* the keys: Left and Right a column, Up and Down a neuron, Page Up and Page Down a view's height, Home the start */
static void on_key(nodis_event *ev, void *user) {
    lab_net_view *x = user;
    double rows = (double)rows_in_view(x), dy = 0;
    int c;
    if (!x->is_open || x->jump_to >= 0) return;
    switch (ev->key) {
    case SDLK_LEFT: x->vx -= column_pitch(x); break;
    case SDLK_RIGHT: x->vx += column_pitch(x); break;
    case SDLK_UP: dy = -1; break;
    case SDLK_DOWN: dy = 1; break;
    case SDLK_PAGEUP: dy = -rows; break;
    case SDLK_PAGEDOWN: dy = rows; break;
    case SDLK_HOME:
        x->vx = 0;
        for (c = 0; c < column_count(x); c++) x->offset[c] = 0;
        break;
    default: return;
    }
    for (c = 0; dy != 0 && c < column_count(x); c++) x->offset[c] += dy;
    nodis_event_stop(ev);
    refresh(x);
    follow_in_bar(x);
}

/* The graph is as high as the page shows below its top, less the two lines under it (their last size), so that the
 * whole view is on the page; at least a few neurons high. */
static void fit_height(lab_net_view *x) {
    const nodis_theme *t = theme_of(x);
    nodis_rect p = nodis_node_rect(x->page), g = nodis_node_rect(x->graph), i = nodis_node_rect(x->info),
               f = nodis_node_rect(x->facts);
    float s = scale_of(x);
    double off = 0, top, below, h, was = 0, least = 4 * row_pitch(x) + margin(x);
    if (!(x->page_height > 0) || g.w <= 0) return; /* (not laid out yet: the next layout tells) */
    nodis_node_get_number(x->page, "offset_y", &off);
    top = (g.y - p.y) / s + off;
    below = fmax(i.h / s, t->row_height) + fmax(f.h / s, t->row_height) + 2 * t->spacing[3] + 2 * t->spacing[5];
    h = p.h / s - top - below; /* (the page's rectangle: what of it shows) */
    if (h < least) h = least;
    nodis_node_get_number(x->graph, "height", &was);
    if (fabs(h - was) >= 1) lab_num(x->graph, "height", floor(h));
}

static void on_resize(nodis_event *ev, void *user) {
    lab_net_view *x = user;
    fit_height(x);
    if (ev->width == x->width && ev->height == x->height) return;
    x->width = ev->width;
    x->height = ev->height;
    refresh(x);
}

static void on_page_resize(nodis_event *ev, void *user) {
    lab_net_view *x = user;
    x->page_height = ev->height;
    fit_height(x);
}

static void stop_wheel(nodis_event *ev, void *user) {
    (void)user;
    nodis_event_stop(ev); /* (the heads go with the view) */
}

/* ------------------------------------------------------------ the model */

static void free_stages(lab_net_view *x) {
    int i;
    for (i = 0; x->stages && i < x->stage_count; i++) {
        free(x->stages[i].name);
        free(x->stages[i].activation);
    }
    free(x->stages);
    free(x->offset);
    if (x->stage_buttons) {
        for (i = 0; i < x->stage_count + 1; i++) nodis_node_free(x->stage_buttons[i]);
    }
    free(x->stage_buttons);
    free(x->head_labels);
    x->stages = NULL;
    x->offset = NULL;
    x->stage_buttons = x->head_labels = NULL;
    x->stage_count = 0;
    lab_clear(x->heads_row);
}

static void free_labels(lab_net_view *x) {
    size_t i;
    for (i = 0; i < x->label_count; i++) free(x->labels[i]);
    free(x->labels);
    x->labels = NULL;
    x->label_count = 0;
}

static void on_stage(nodis_event *ev, void *user) {
    lab_net_view *x = user;
    int c;
    for (c = 0; c < column_count(x); c++)
        if (ev->current == x->stage_buttons[c]) {
            jump(x, c);
            return;
        }
}

/* the stages: the bar, the heads over the columns */
static int take_stages(lab_net_view *x, const lab_explored *e) {
    const nodis_theme *t = theme_of(x);
    double c = column_pitch(x);
    nodis_node *n;
    int i;
    free_stages(x);
    x->stages = calloc(e->stage_count > 0 ? (size_t)e->stage_count : 1, sizeof *x->stages);
    x->offset = calloc((size_t)e->stage_count + 1, sizeof *x->offset);
    x->stage_buttons = calloc((size_t)e->stage_count + 1, sizeof *x->stage_buttons);
    x->head_labels = calloc((size_t)e->stage_count + 1, sizeof *x->head_labels);
    if (!x->stages || !x->offset || !x->stage_buttons || !x->head_labels) return -1;
    x->input_count = 0;
    for (i = 0; i < e->stage_count; i++) {
        const lab_net_stage *from = &e->stages[i];
        lab_net_stage *to = &x->stages[i];
        *to = *from;
        to->name = to->activation = NULL;
        if (!lab_copy_text(&to->name, from->name) || (from->activation && !lab_copy_text(&to->activation, from->activation)))
            return -1;
        x->stage_count = i + 1;
        if (from->source < 0 && from->inputs > x->input_count) x->input_count = from->inputs;
    }
    n = lab_node(x->heads_row, "lead");
    lab_num(n, "width", c);
    for (i = 0; i <= x->stage_count; i++) {
        const char *name = column_name(x, i);
        x->stage_buttons[i] = lab_node(x->bar_row, "button");
        lab_str(x->stage_buttons[i], "text", name);
        lab_str(x->stage_buttons[i], "variant", "secondary");
        lab_num(x->stage_buttons[i], "padding_left", t->spacing[2]);
        lab_num(x->stage_buttons[i], "padding_right", t->spacing[2]);
        lab_on_click(x->stage_buttons[i], on_stage, x);
        x->head_labels[i] = lab_node(x->heads_row, "label");
        lab_str(x->head_labels[i], "text", name);
        lab_str(x->head_labels[i], "tooltip", name);
        lab_str(x->head_labels[i], "text_align", "center");
        lab_num(x->head_labels[i], "width", c);
        lab_num(x->head_labels[i], "font_size", t->font_small);
        lab_color(x->head_labels[i], "color", t->text_muted);
    }
    n = lab_node(x->heads_row, "tail");
    lab_num(n, "width", x->width > 0 ? x->width : c);
    return 0;
}

static void ended(lab_net_view *x, const char *error) {
    x->is_open = x->is_opening = 0;
    x->jump_to = -1;
    lab_detach(x->loader);
    drop_all(x);
    draw(x);
    info(x, "");
    say(x, error, 1);
}

static void on_explored(lab_explored *e, void *user) {
    lab_net_view *x = user;
    lab_net_held **at, *h;
    if (e->what == LAB_EXPLORED_OPENED || !e->epoch) {
        if (e->error) {
            ended(x, e->error);
            return;
        }
        drop_all(x); /* (of the model as it was, if it was open) */
        x->values_tag = 0;
        x->epoch = e->epoch;
        if (take_stages(x, e)) {
            lab_backend_explore_end(x->app->backend);
            ended(x, "Out of memory");
            return;
        }
        x->is_open = 1;
        x->is_opening = 0;
        x->chosen.column = -1;
        x->has_chosen_line = 0;
        lab_place(x->body, x->sentence_row, x->bar, x->reads_text && x->stage_count);
        show_chosen(x);
        if (e->epoch > 1) say(x, "The model changed: it is read again as it is now", 0);
        jump(x, x->jump_to >= 0 && x->jump_to < column_count(x) ? x->jump_to : 0);
        return;
    }
    if (e->epoch != x->epoch) return; /* (of the model before it changed) */
    for (at = &x->held; *at && (*at)->tag != e->tag; at = &(*at)->next) continue;
    if (e->what == LAB_EXPLORED_VALUES) {
        if (e->tag != x->values_tag) return; /* (of another text or position: what it held is freed already) */
        x->values_tag = 0;
        if (e->error) {
            for (h = x->held; h; h = h->next)
                if (h->tag == e->tag) h->failed = 1, h->tag = 0;
            say_read_error(x, e->error);
            say(x, e->error, 1);
        } else {
            size_t at_number = 0;
            int k;
            for (k = 0; k < e->asked_count; k++) {
                lab_slice s;
                memset(&s, 0, sizeof s);
                s.stage = e->asked[k].stage;
                s.from = e->asked[k].from;
                s.count = e->asked[k].count;
                h = find_held(x, 1, &s);
                if (h && h->tag == e->tag && !h->numbers) {
                    h->numbers = malloc(3 * (size_t)s.count * sizeof *h->numbers);
                    if (h->numbers) memcpy(h->numbers, e->numbers + at_number, 3 * (size_t)s.count * sizeof *h->numbers);
                    else h->failed = 1;
                    h->tag = 0;
                }
                at_number += 3 * (size_t)s.count;
            }
            for (h = x->held; h; h = h->next) /* (asked and not told: it cannot come) */
                if (h->tag == e->tag) h->failed = 1, h->tag = 0;
            if (!x->label_count || x->read_pos != e->pos) {
                size_t i;
                char **labels = calloc(e->label_count ? e->label_count : 1, sizeof *labels);
                free_labels(x);
                x->labels = labels;
                for (i = 0; labels && i < e->label_count; i++)
                    if (lab_copy_text(&labels[i], e->labels[i])) x->label_count = i + 1;
                    else break;
                x->read_pos = e->pos;
                lab_clear(x->pick);
                for (i = 0; i < x->label_count + 1; i++) {
                    nodis_node *o = lab_node(x->pick, "option");
                    char value[32], *text = NULL;
                    if (!i) {
                        snprintf(value, sizeof value, "-1");
                        lab_say(&text, "The last: %zu. %s", x->label_count ? x->label_count - 1 : 0,
                                x->label_count ? x->labels[x->label_count - 1] : "");
                    } else {
                        snprintf(value, sizeof value, "%zu", i - 1);
                        lab_say(&text, "%zu. %s", i - 1, x->labels[i - 1]);
                    }
                    lab_str(o, "value", value);
                    lab_str(o, "text", text ? text : "");
                    free(text);
                }
                {
                    char value[32];
                    snprintf(value, sizeof value, "%lld", x->pos);
                    lab_str(x->pick, "value", value);
                }
                lab_enable(x->pick, x->label_count > 0);
            }
            say(x, "", 0);
        }
    } else {
        if (!*at) return; /* (asked for a view that it has left, and dropped: not any more) */
        h = *at;
        h->tag = 0;
        if (e->error) {
            h->failed = 1;
            x->held_numbers -= h->count;
            h->count = 0;
            say_read_error(x, e->error);
            say(x, e->error, 1);
        } else if (h->used != x->views) { /* (the view left it while it came) */
            drop(x, at);
            return;
        } else {
            h->numbers = e->numbers;
            e->numbers = NULL;
            h->weights = e->weight_count;
        }
    }
    if (x->jump_to >= 0) refresh(x);
    else if (x->is_dragging) ask_for(x, x->vx); /* (drawn at the drag's end) */
    else {
        ask_for(x, x->vx); /* (what did not fit before the values came) */
        draw(x);
    }
    if (x->has_chosen_line || x->chosen.column >= 0) show_chosen(x);
}

static void begin(lab_net_view *x) {
    const lab_status *s = x->app->status;
    lab_question q = {0};
    if (!x->model[0] || !s || x->is_open || x->is_opening) return;
    x->most_numbers = (size_t)lab_config_lab_number("explore_memory_kb", LAB_EXPLORE_MEMORY_KB) * 1024 / sizeof(float);
    q.model = x->model;
    q.folder = lab_or_none(x->app->models.folder);
    q.is_local = s->local;
    x->is_opening = 1;
    x->jump_to = 0;
    x->jump_began = lab_clock();
    lab_place(x->bar_row, x->loader, NULL, 1);
    info(x, "");
    lab_backend_explore(x->app->backend, &q, on_explored, x);
}

/* -------------------------------------------------------------- the sentence */

static void on_run(nodis_event *ev, void *user) {
    lab_net_view *x = user;
    const char *typed = "";
    size_t n = 0;
    char *text;
    (void)ev;
    if (!x->is_open) return;
    nodis_node_get_string(x->sentence, "value", &typed);
    if (!*typed) {
        say(x, "Write a sentence first: it goes through the network, and the neurons light up by their A", 1);
        return;
    }
    if ((text = lab_typed_text(typed, &n)) == NULL) {
        say(x, "Out of memory", 1);
        return;
    }
    free(x->text);
    x->text = text;
    x->text_n = n;
    x->pos = -1;
    free_labels(x);
    x->read_pos = -1;
    lab_clear(x->pick);
    lab_enable(x->pick, 0);
    drop_values(x);
    x->lit = 1;
    say(x, "Running the sentence through the network…", 0);
    refresh(x);
}

static void on_pos(nodis_event *ev, void *user) {
    lab_net_view *x = user;
    const char *value = "-1";
    (void)ev;
    nodis_node_get_string(x->pick, "value", &value);
    x->pos = strtoll(value, NULL, 10);
    if (!x->text) return;
    drop_values(x);
    say(x, "Running the sentence through the network…", 0);
    refresh(x);
}

/* --------------------------------------------------------------- building */

void lab_net_build(lab_net_view *x, struct lab_app *app, lab_changer *changer, nodis_node *tab, nodis_node *page,
                   const nodis_theme *t) {
    nodis_node *body;
    memset(x, 0, sizeof *x);
    x->app = app;
    x->changer = changer;
    x->page = page;
    x->jump_to = -1;
    x->chosen.column = -1;
    x->read_pos = -1;
    x->pick = NULL;
    body = x->body = lab_node(tab, "network");
    lab_num(body, "gap", t->spacing[3]);
    lab_paragraph(body, "The network, stage by stage: each neuron a circle, each weight a line into it. A click on a stage "
                        "above goes there; on a neuron it shows its bias, on a line its weight. The wheel scrolls a "
                        "stage's neurons, with Shift the stages; or drag the background. Only what is near the view is "
                        "read, within explore_memory_kb.",
                  t->text_muted);
    x->sentence_row = lab_row(body, "sentence");
    lab_num(x->sentence_row, "gap", t->spacing[2]);
    x->sentence = lab_node(x->sentence_row, "input");
    lab_num(x->sentence, "grow", 1);
    lab_num(x->sentence, "max_width", SENTENCE_WIDTH);
    lab_str(x->sentence, "placeholder", "A sentence through the network (\\n is a line break)");
    lab_check(nodis_node_add_handler(x->sentence, NODIS_EVENT_TYPE_SUBMIT, on_run, x));
    x->run = lab_node(x->sentence_row, "button");
    lab_str(x->run, "text", "Run");
    lab_str(x->run, "tooltip", "Its Input, Z and A at the token chosen: the neurons light up by their A");
    lab_on_click(x->run, on_run, x);
    x->pick = lab_node(x->sentence_row, "dropdown");
    lab_num(x->pick, "width", POS_WIDTH);
    lab_str(x->pick, "tooltip", "The token whose values show");
    lab_enable(x->pick, 0);
    lab_check(nodis_node_add_handler(x->pick, NODIS_EVENT_TYPE_CHANGE, on_pos, x));
    lab_detach(x->sentence_row);
    x->bar = lab_row(body, "bar");
    lab_num(x->bar, "gap", t->spacing[2]);
    x->bar_row = lab_node(x->bar, "scroll");
    lab_check(nodis_node_set_bool(x->bar_row, "scroll_x", 1));
    lab_num(x->bar_row, "grow", 1);
    lab_str(x->bar_row, "direction", "row");
    lab_num(x->bar_row, "gap", t->spacing[1]);
    x->loader = lab_node(x->bar, "spinner");
    lab_str(x->loader, "text", "Reading…");
    lab_detach(x->loader);
    x->heads = lab_node(body, "scroll");
    lab_check(nodis_node_set_bool(x->heads, "scroll_x", 1));
    lab_check(nodis_node_add_handler(x->heads, NODIS_EVENT_TYPE_SCROLL, stop_wheel, x));
    x->heads_row = lab_row(x->heads, "heads");
    x->graph = lab_node(body, "graph");
    lab_str(x->graph, "node_shape", "circle");
    lab_str(x->graph, "direction", "left_right");
    lab_check(nodis_node_set_bool(x->graph, "minimap", 0)); /* (it would show only what the graph holds: the view) */
    lab_num(x->graph, "height", 4 * row_pitch(x) + margin(x));
    lab_check(nodis_node_add_handler(x->graph, NODIS_EVENT_TYPE_CHANGE, on_chosen, x));
    lab_check(nodis_node_add_handler(x->graph, NODIS_EVENT_TYPE_CLICK, on_click, x));
    lab_check(nodis_node_add_handler(x->graph, NODIS_EVENT_TYPE_MOUSE_DOWN, on_press, x));
    lab_check(nodis_node_add_handler(x->graph, NODIS_EVENT_TYPE_DRAG_START, on_drag_start, x));
    lab_check(nodis_node_add_handler(x->graph, NODIS_EVENT_TYPE_DRAG_MOVE, on_drag, x));
    lab_check(nodis_node_add_handler(x->graph, NODIS_EVENT_TYPE_DRAG_END, on_drag_end, x));
    lab_check(nodis_node_add_handler(x->graph, NODIS_EVENT_TYPE_SCROLL, on_wheel, x));
    lab_check(nodis_node_add_handler(x->graph, NODIS_EVENT_TYPE_KEY_DOWN, on_key, x));
    lab_check(nodis_node_add_handler(x->graph, NODIS_EVENT_TYPE_RESIZE, on_resize, x));
    lab_check(nodis_node_add_handler(page, NODIS_EVENT_TYPE_RESIZE, on_page_resize, x));
    x->info = lab_wrap(lab_label(body, ""));
    x->facts = lab_wrap(lab_muted(body, "", t));
}

void lab_net_free(lab_net_view *x) {
    drop_all(x); /* (the backend has ended already, the explorer's thread with it) */
    free_stages(x);
    free_labels(x);
    free(x->text);
    free(x->read_error);
    free(x->dots);
    free(x->lines);
    if (!nodis_node_parent(x->sentence_row)) nodis_node_free(x->sentence_row);
    if (!nodis_node_parent(x->loader)) nodis_node_free(x->loader);
    x->text = x->read_error = NULL;
    x->dots = NULL;
    x->lines = NULL;
}

void lab_net_open(lab_net_view *x, const char *model, int is_local) {
    if (!strcmp(model, x->model) && x->is_local == is_local) return;
    if (x->app->backend) lab_backend_explore_end(x->app->backend); /* (what comes for the one before is not shown) */
    snprintf(x->model, sizeof x->model, "%s", model);
    x->is_local = is_local;
    x->is_open = x->is_opening = 0;
    x->epoch = 0;
    x->jump_to = -1;
    x->vx = 0;
    x->chosen.column = -1;
    x->has_chosen_line = 0;
    x->peak_numbers = 0;
    x->is_marked = 0;
    drop_all(x);
    free_stages(x);
    free_labels(x);
    free(x->text);
    x->text = NULL;
    x->lit = 0;
    x->read_pos = -1;
    free(x->read_error);
    x->read_error = NULL;
    lab_str(x->sentence, "value", "");
    lab_clear(x->pick);
    lab_enable(x->pick, 0);
    lab_detach(x->sentence_row);
    lab_detach(x->loader);
    draw(x);
    info(x, "");
    show_facts(x);
}

void lab_net_know(lab_net_view *x, const lab_model *m) {
    const lab_status *s = x->app->status;
    long long mark;
    if (!m || m->is_partial || !s || strcmp(m->name, x->model)) return;
    x->reads_text = m->traits.has_units && !m->traits.reads_images && !m->traits.is_diffusion;
    if (x->is_open) lab_place(x->body, x->sentence_row, x->bar, x->reads_text && x->stage_count);
    mark = s->local ? m->about.changed : m->about.version; /* (another version, or the file written again) */
    if (x->is_marked && mark != x->mark && (x->is_open || x->is_opening)) lab_backend_explore_changed(x->app->backend);
    x->mark = mark;
    x->is_marked = 1;
}

void lab_net_show(lab_net_view *x) {
    begin(x);
    if (x->is_open && !x->dot_count) refresh(x);
}
