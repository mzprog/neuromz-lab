/* talkview.c — a chat with a model. A line of the user stands at the right, an answer at the left, where it can be
 * selected and copied. */
#include "talkview.h"

#include "results.h"
#include "ui.h"

#include <stdlib.h>
#include <string.h>

#define TALK_HEIGHT 320
#define LINE_MAX_WIDTH 420
#define LAST 1e9 /* further down than any conversation: the scroll clamps it */

static const nodis_theme *theme_of(const lab_talkview *v) { return nodis_window_theme(v->win); }

static void show_buttons(lab_talkview *v) {
    lab_place(v->card.head, v->anew, v->end, v->is_open);
    lab_place(v->card.head, v->end, NULL, v->is_open);
    lab_enable(v->anew, !v->waits);
    lab_enable(v->send, v->may_send && !v->waits);
}

/* (Only the conversation moves: to scroll what was said last into view would move the page around it, too.) */
static void to_the_end(lab_talkview *v) { lab_num(v->scroll, "offset_y", LAST); }

static void clear(lab_talkview *v) {
    lab_detach(v->hint);
    lab_clear(v->said);
    v->answer = v->busy = NULL;
    lab_text_free(&v->piece);
    lab_text_free(&v->all);
    lab_text_free(&v->lines.out);
    lab_text_free(&v->messages.out);
}

/* (as a value of a run, in the list of them) */
static void begin_list(lab_json *j) {
    lab_json_begin_value(j, 2);
    lab_json_open(j, '[');
}

static void add_message(lab_talkview *v, const char *from, const char *text) {
    lab_json *j = &v->messages;
    lab_json_open(j, '{');
    lab_json_key(j, "from");
    lab_json_string(j, from);
    lab_json_key(j, "text");
    lab_json_string(j, text);
    lab_json_close(j, '}');
}

/* ------------------------------------------------------------ what is said */

static void add_line(lab_talkview *v, const char *text) {
    const nodis_theme *t = theme_of(v);
    nodis_node *row = lab_row(v->said, "line"), *n;
    char *clean = lab_clean_text(text);
    lab_spacer(row);
    n = lab_wrap(lab_label(row, clean ? clean : ""));
    lab_num(n, "max_width", LINE_MAX_WIDTH);
    lab_num(n, "padding", t->spacing[2]);
    lab_num(n, "radius", t->radius_medium);
    lab_color(n, "background", t->surface_alt);
    lab_text_say(&v->all, "%sYou: %s\n", v->all.n ? "\n" : "", text);
    lab_json_string(&v->lines, text);
    add_message(v, "user", text);
    free(clean);
}

static void add_note(lab_talkview *v, const char *text, nodis_color color) {
    nodis_node *n = lab_wrap(lab_muted(v->said, text, theme_of(v)));
    lab_color(n, "color", color);
    lab_text_say(&v->all, "(%s)\n", text);
}

static void stop_spinner(lab_talkview *v) {
    if (v->busy) nodis_node_free(v->busy);
    v->busy = NULL;
}

static void start_spinner(lab_talkview *v, const char *text) {
    stop_spinner(v);
    v->busy = lab_node(v->said, "spinner");
    lab_str(v->busy, "text", text);
}

static void stop_waiting(lab_talkview *v) {
    stop_spinner(v);
    v->waits = v->is_heard = 0;
}

static void add_piece(lab_talkview *v, const char *text) {
    if (!v->answer) {
        stop_spinner(v);
        v->answer = lab_node(v->said, "textview");
    }
    lab_text_add(&v->piece, text, strlen(text));
    lab_write_piece(v->answer, &v->piece, text);
}

/* The answer is there; it can also be nothing. */
static void finish_answer(lab_talkview *v) {
    if (!v->answer) add_note(v, "The model wrote nothing", theme_of(v)->text_muted);
    else {
        lab_end_writing(v->answer, &v->piece);
        lab_text_say(&v->all, "Model: %s\n", lab_text_of(&v->piece));
        add_message(v, "model", lab_text_of(&v->piece));
    }
    lab_text_free(&v->piece);
    v->answer = NULL;
}

void lab_talkview_tell(lab_talkview *v, lab_talk what, const char *text) {
    const nodis_theme *t = theme_of(v);
    switch (what) {
    case LAB_TALK_OPEN:
        stop_spinner(v);
        add_note(v, text, t->text_muted);
        break;
    case LAB_TALK_LINE:
        stop_spinner(v);
        add_line(v, text);
        start_spinner(v, "Writing");
        v->is_heard = 1;
        break;
    case LAB_TALK_PIECE: add_piece(v, text); break;
    case LAB_TALK_NOTE:
        add_note(v, text, t->text_muted);
        add_message(v, "note", text);
        if (!v->is_heard) stop_waiting(v); /* (it was no line for the model, but /reset) */
        break;
    default:
        stop_waiting(v);
        if (what == LAB_TALK_DONE) finish_answer(v);
        else {
            add_note(v, text, t->danger_text);
            add_message(v, "note", text);
        }
        break;
    }
    show_buttons(v);
    to_the_end(v);
}

/* ------------------------------------------------------------- the buttons */

static void send(lab_talkview *v, const char *line) {
    if (v->waits || !v->may_send || !*line) return;
    v->spoken(line, v->user);
}

static void on_send(nodis_event *ev, void *user) {
    lab_talkview *v = user;
    const char *line = "";
    char *copy;
    (void)ev;
    nodis_node_get_string(v->input, "value", &line);
    copy = malloc(strlen(line) + 1);
    if (!copy) return;
    strcpy(copy, line);
    if (!v->waits && v->may_send) lab_str(v->input, "value", "");
    send(v, copy);
    free(copy);
    lab_focus(v->input);
}

static void on_anew(nodis_event *ev, void *user) {
    (void)ev;
    send(user, "/reset");
}

static void on_end(nodis_event *ev, void *user) {
    lab_talkview *v = user;
    (void)ev;
    v->ended(v->user);
}

/* --------------------------------------------------------------- the chat */

void lab_talkview_allow(lab_talkview *v, int may_send) {
    v->may_send = may_send;
    show_buttons(v);
}

void lab_talkview_begin(lab_talkview *v) {
    clear(v);
    begin_list(&v->lines);
    begin_list(&v->messages);
    v->is_open = 1;
    v->waits = v->is_heard = 0;
}

void lab_talkview_wait(lab_talkview *v) {
    v->waits = 1;
    v->is_heard = 0;
    start_spinner(v, "Waiting for the model");
    show_buttons(v);
    to_the_end(v);
}

void lab_talkview_finish(lab_talkview *v) {
    if (v->answer) finish_answer(v); /* (as far as it came) */
    stop_waiting(v);
    lab_json_close(&v->lines, ']');
    lab_json_close(&v->messages, ']');
    v->is_open = 0;
    show_buttons(v);
}

/* --------------------------------------------------------------- building */

void lab_talkview_build(lab_talkview *v, nodis_window *win) {
    const nodis_theme *t = nodis_window_theme(win);
    nodis_node *row;
    v->win = win;
    lab_card_build(&v->card, "Conversation", t);
    lab_num(v->card.panel, "grow", 0);
    lab_num(v->card.title, "grow", 1);
    lab_num(v->card.head, "gap", t->spacing[2]);
    v->anew = lab_quiet_button(v->card.head, "New conversation");
    lab_str(v->anew, "tooltip", "The model forgets what was said: /reset");
    lab_on_click(v->anew, on_anew, v);
    v->end = lab_quiet_button(v->card.head, "End chat");
    lab_on_click(v->end, on_end, v);
    v->scroll = lab_node(v->card.body, "scroll");
    lab_num(v->scroll, "height", TALK_HEIGHT);
    v->said = lab_node(v->scroll, "said");
    lab_num(v->said, "gap", t->spacing[2]);
    v->hint = lab_paragraph(v->said, "Write a line, and the model answers it. The options below hold for the whole "
                                     "chat.", t->text_muted);
    row = lab_row(v->card.body, "row");
    lab_num(row, "gap", t->spacing[2]);
    v->input = lab_node(row, "input");
    lab_num(v->input, "grow", 1);
    lab_num(v->input, "min_width", 0);
    lab_str(v->input, "placeholder", "Your line");
    lab_check(nodis_node_add_handler(v->input, NODIS_EVENT_TYPE_SUBMIT, on_send, v));
    v->send = lab_node(row, "button");
    lab_str(v->send, "text", "Send");
    lab_on_click(v->send, on_send, v);
    show_buttons(v);
}

void lab_talkview_free(lab_talkview *v) {
    if (v->hint && !nodis_node_parent(v->hint)) nodis_node_free(v->hint);
    if (v->anew && !nodis_node_parent(v->anew)) nodis_node_free(v->anew);
    if (v->end && !nodis_node_parent(v->end)) nodis_node_free(v->end);
    if (v->card.panel && !nodis_node_parent(v->card.panel)) nodis_node_free(v->card.panel);
    lab_text_free(&v->piece);
    lab_text_free(&v->all);
    lab_text_free(&v->lines.out);
    lab_text_free(&v->messages.out);
}
