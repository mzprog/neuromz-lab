/* talk.c — a chat: the neuromz program's `chat`, run by its command layer as at a terminal, here or by a server. The
 * user's lines go to it as they come; what it writes is the greeting, the answers piece by piece, and notes. */
#include "runner.h"

#include "asking.h"
#include "layer.h"
#include "library.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct talk {
    const lab_running *r;
    const lab_talker *with;
    lab_text pending;  /* of what it writes besides the answers: the line that is not ended yet */
    lab_text said;     /* the lines since the user's last one */
    lab_text error;    /* that a line got instead of an answer */
    int lines;         /* of the user, so far */
    int is_answering, is_answered, is_over;
} talk;

static void tell(talk *t, lab_talk what, const char *text, size_t n) {
    if (!t->is_over && t->with->tell(what, text, n, t->with->user)) t->is_over = 1;
}

static void say(talk *t, lab_talk what, const char *text) { tell(t, what, text, strlen(text)); }

/* (round 6d) a line of the context that a line got: "Context: 3 items of collection notes (exact search):", each
 * item "  1. #12      0.8731  notes.txt:3", and "  (dropped, ...)" */
static int is_context(const char *line, size_t n) {
    size_t digits = n > 2 && !strncmp(line, "  ", 2) ? strspn(line + 2, "0123456789") : 0;
    if (n > 9 && !strncmp(line, "Context: ", 9)) return 1;
    if (digits && 2 + digits + 3 <= n && !strncmp(line + 2 + digits, ". #", 3)) return 1;
    return n > 11 && !strncmp(line, "  (dropped,", 11);
}

/* a line that it writes besides the answers */
static void on_line(talk *t, const char *line, size_t n) {
    lab_text note = {0};
    if (!t->lines) { /* (the greeting, line after line) */
        if (t->said.n) lab_text_add(&t->said, "\n", 1);
        lab_text_add(&t->said, line, n);
        return;
    }
    if (is_context(line, n)) { /* (round 6d) the items of --context COLLECTION that the line got, as it wrote them */
        lab_text_add(&note, line + strspn(line, " "), n - strspn(line, " "));
        say(t, LAB_TALK_NOTE, lab_text_of(&note));
        lab_text_free(&note);
        return;
    }
    if (n < 2 || line[0] != '(' || line[n - 1] != ')') return;
    lab_text_add(&note, line + 1, n - 2); /* "(a new conversation)" */
    if (note.s && note.s[0] >= 'a' && note.s[0] <= 'z') note.s[0] = (char)(note.s[0] - 'a' + 'A');
    say(t, LAB_TALK_NOTE, lab_text_of(&note));
    lab_text_free(&note);
}

static void on_text(void *user, int stream, const char *s, size_t n) {
    talk *t = user;
    size_t i, from = 0;
    if (stream == NMZC_ERR) {
        const char *error = strstr(s, "error: ");
        if (error && (size_t)(error - s) < n) {
            t->error.n = 0;
            lab_text_add(&t->error, error + 7, strcspn(error + 7, "\n"));
        }
        return;
    }
    if (stream != NMZC_OUT) return;
    if (t->is_answering) {
        tell(t, LAB_TALK_PIECE, s, n);
        return;
    }
    for (i = 0; i < n; i++) {
        if (s[i] != '\n') continue;
        lab_text_add(&t->pending, s + from, i - from);
        on_line(t, lab_text_of(&t->pending), t->pending.n);
        t->pending.n = 0;
        from = i + 1;
    }
    lab_text_add(&t->pending, s + from, n - from);
}

/* the answer begins (after the agent's prefix) and ends */
static void on_turn(int begins, void *user) {
    talk *t = user;
    t->pending.n = 0; /* (the prefix of the agent's turn) */
    t->is_answering = begins > 0;
    if (!begins) {
        t->is_answered = 1;
        say(t, LAB_TALK_DONE, "");
    }
}

/* the user's next line, to free; NULL: the chat is over */
static char *on_read(void *user) {
    talk *t = user;
    char *line;
    if (!t->lines) say(t, LAB_TALK_OPEN, lab_text_of(&t->said));
    else if (!t->is_answered && t->error.n) say(t, LAB_TALK_REFUSED, lab_text_of(&t->error));
    t->error.n = 0;
    t->is_answered = 0;
    t->pending.n = 0;
    if (t->is_over || (line = t->with->next(t->with->user)) == NULL) return NULL;
    t->lines++;
    if (strcmp(line, "/quit") && strcmp(line, "/exit") && strcmp(line, "/reset")) say(t, LAB_TALK_LINE, line);
    return line;
}

static int on_stop(void *user) {
    talk *t = user;
    if (t->r->base.is_local) lab_library_yield();
    return t->is_over;
}

int lab_talk_run(const lab_config *c, const lab_running *r, const lab_talker *with, int *part, char **err) {
    lab_login l = {c->profile, c->password, NULL};
    lab_ask *a = calloc(1, sizeof *a);
    lab_startable checked;
    lab_layer_calls calls = {0};
    lab_layer_ran ran;
    talk t = {0};
    char *model = NULL; /* (whole: a path has any length) */
    const char **words = NULL;
    int count = 0, failed = -1;
    *part = LAB_PART_NONE;
    if (!a) {
        lab_say(err, "Out of memory");
    } else if (lab_ask_read(a, r, &checked)) {
        lab_say(err, "%s", checked.error);
        *part = checked.part;
    } else if ((words = lab_run_words(r, &count)) == NULL || (model = lab_run_model(r)) == NULL) {
        lab_say(err, "Out of memory");
    } else {
        t.r = r;
        t.with = with;
        calls.user = &t;
        calls.text = on_text;
        calls.stop = on_stop;
        calls.read_line = on_read;
        calls.turn = on_turn;
        calls.interactive = 1;
        if (r->base.is_local) lab_library_lock();
        failed = lab_layer_run_words(&l, r->base.is_local ? "" : c->project, model, count, words, &calls, &ran);
        if (r->base.is_local) lab_library_unlock();
        if (failed && !t.lines) {
            lab_say(err, "%s", lab_text_of(&ran.error));
            if (r->base.is_local && strstr(lab_text_of(&ran.error), model)) *part = LAB_PART_MODEL;
        } else failed = 0; /* (a line that got no answer was told so) */
        lab_layer_ran_free(&ran);
    }
    lab_text_free(&t.pending);
    lab_text_free(&t.said);
    lab_text_free(&t.error);
    free(words);
    free(model);
    if (a) lab_ask_free(a);
    free(a);
    return failed ? -1 : 0;
}
