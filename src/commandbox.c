/* commandbox.c — the command under a form. It wraps, and the box is as high as all of its lines. In a low page it
 * scrolls with the form, which has more room so. */
#include "commandbox.h"

#include "ui.h"

#include <stdlib.h>
#include <string.h>

#define LOW_PAGE 420
#define SHARE 3 /* of a page, that the lines get in its foot: a third; what is longer scrolls */

/* the height of this text in lines of so many logical pixels */
static double height_of(const lab_command_box *b, const char *text, double width) {
    double wide, height = 0;
    lab_check(nodis_window_measure_text(b->win, text, nodis_window_theme(b->win)->font_small, NULL, "mono", width,
                                        &wide, &height));
    return height;
}

static void fit(lab_command_box *b) {
    double around = 2 * (double)nodis_window_theme(b->win)->spacing[2], row, height; /* (its padding) */
    if (b->width <= around) return; /* (it was not laid out yet) */
    row = height_of(b, "x", 0);
    height = b->line && *b->line ? height_of(b, b->line, b->width - around) : row;
    if (!b->is_low && row > 0 && height > b->most) height = row * (double)(int)(b->most / row);
    lab_num(b->text, "height", height + around);
}

static void on_text_resize(nodis_event *ev, void *user) {
    lab_command_box *b = user;
    if (ev->width == b->width) return;
    b->width = ev->width;
    fit(b);
}

static void on_page_resize(nodis_event *ev, void *user) {
    lab_command_box *b = user;
    nodis_node *parent;
    b->is_low = ev->height < LOW_PAGE;
    b->most = ev->height / SHARE;
    parent = b->is_low ? b->content : b->foot;
    if (nodis_node_parent(b->box) != parent) {
        lab_detach(b->box);
        lab_place(parent, b->box, b->is_low ? b->before : nodis_node_first_child(parent), 1);
    }
    fit(b);
}

void lab_command_box_show(lab_command_box *b, const char *line) {
    char *copy = line ? malloc(strlen(line) + 1) : NULL;
    lab_check(copy ? nodis_textview_set_text(b->text, line) : NODIS_ERR_NOMEM);
    if (copy) memcpy(copy, line, strlen(line) + 1);
    free(b->line);
    b->line = copy;
    fit(b);
}

void lab_command_box_build(lab_command_box *b, nodis_window *win, nodis_node *page, nodis_node *foot,
                           nodis_node *content, nodis_node *before) {
    const nodis_theme *t = nodis_window_theme(win);
    memset(b, 0, sizeof *b);
    b->win = win;
    b->foot = foot;
    b->content = content;
    b->before = before;
    b->box = lab_node(foot, "command");
    lab_num(b->box, "gap", t->spacing[2]);
    b->title = lab_wrap(lab_muted(b->box, "", t));
    b->text = lab_node(b->box, "textview");
    lab_num(b->text, "font_size", t->font_small);
    lab_check(nodis_node_set_bool(b->text, "follow", 0));
    lab_check(nodis_node_add_handler(b->text, NODIS_EVENT_TYPE_RESIZE, on_text_resize, b));
    lab_check(nodis_node_add_handler(page, NODIS_EVENT_TYPE_RESIZE, on_page_resize, b));
}

void lab_command_box_free(lab_command_box *b) {
    free(b->line);
    b->line = NULL;
}
