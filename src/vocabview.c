/* vocabview.c — (round 6a) a text model's units: `tokenize TEXT`, `predict TEXT --top N`, `show vocab --full` and
 * `vocab remove TOKEN...`
 * of the neuromz program, run by its command layer here or on the server (backend.h: lab_backend_ask), as the
 * program's step of --json says them. What a server says is shown as it wrote it. */
#include "vocabview.h"

#include "app.h"
#include "backend/jsonread.h"
#include "backend/rights.h"
#include "backend/text.h"
#include "card.h"
#include "format.h"
#include "ui.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEXT_ROWS 3
#define FACTS_WIDTH 560
#define FEW_GOING 12 /* the tokens that the question names one by one; the count says the rest */
#define TOKENS_SEEN 10 /* the rows of the vocabulary shown at once: the rest scroll, under its tools */
#define TOP_DEFAULT "10" /* the most likely next units, as the program lists them when it is not told how many */
#define COUNT_WIDTH 90

static const nodis_theme *theme_of(const lab_vocab_view *x) { return nodis_window_theme(x->app->win); }

static void say(lab_vocab_view *x, const char *text, int is_error) {
    const nodis_theme *t = theme_of(x);
    lab_changer_say(x->changer, text, is_error ? t->danger_text : t->text_muted);
}

/* -------------------------------------------------------------- the tokens */

static void tokens_free(lab_units *l) {
    size_t i;
    for (i = 0; i < l->count; i++) {
        free(l->all[i].text);
        free(l->all[i].bytes);
        free(l->all[i].what);
    }
    free(l->all);
    l->all = NULL;
    l->count = 0;
}

static char *copy_of(const char *text) {
    char *out = NULL;
    return lab_say(&out, "%s", text) ? NULL : out;
}

static long long number_of(const json *j, long long none) {
    const char *text = json_text(j);
    char *end;
    long long n;
    if (!j || j->kind != '0') return none;
    n = strtoll(text, &end, 10);
    return *end ? none : n;
}

/* what the token of this id is, among those read: its text; "?": not there */
static const char *text_of_id(const json *tokens, long long id) {
    size_t i;
    for (i = 0; tokens && i < tokens->count; i++)
        if (number_of(json_get(tokens->items[i], "id"), -2) == id) return json_text(json_get(tokens->items[i], "text"));
    return "?";
}

/* what the token is: "special", "required", "= L + R", "byte" (one byte, and built on nothing) */
static char *what_of(const json *token, const json *tokens) {
    const json *merge = json_get(token, "merge");
    char *out = NULL;
    int failed;
    if (json_get(token, "special") && json_get(token, "special")->kind == 't') failed = lab_say(&out, "special");
    else if (merge && merge->count == 2)
        failed = lab_say(&out, "%s= %s + %s",
                         json_get(token, "required") && json_get(token, "required")->kind == 't' ? "required, " : "",
                         text_of_id(tokens, number_of(merge->items[0], -2)),
                         text_of_id(tokens, number_of(merge->items[1], -2)));
    else if (json_get(token, "required") && json_get(token, "required")->kind == 't') failed = lab_say(&out, "required");
    else failed = lab_say(&out, "%s", strlen(json_text(json_get(token, "bytes"))) == 2 ? "byte" : "");
    return failed ? NULL : out;
}

/* 0 = read; -1 = no memory */
static int read_tokens(const json *tokens, int has_what, lab_units *out) {
    size_t i, count = tokens && tokens->kind == '[' ? tokens->count : 0;
    tokens_free(out);
    if (!count) return 0;
    out->all = calloc(count, sizeof *out->all);
    if (!out->all) return -1;
    for (i = 0; i < count; i++) {
        const json *x = tokens->items[i];
        lab_unit *k = &out->all[out->count++];
        k->id = number_of(json_get(x, "id"), -1);
        k->text = copy_of(json_text(json_get(x, "text")));
        k->bytes = copy_of(json_text(json_get(x, "bytes")));
        k->what = has_what ? what_of(x, tokens) : copy_of("");
        if (!k->text || !k->bytes || !k->what) return -1;
    }
    return 0;
}

/* ------------------------------------------------------- asking the program */

static void ask(lab_vocab_view *x, const char *const *words, int count, int saves, lab_answer_fn fn) {
    const lab_status *s = x->app->status;
    lab_question q = {0};
    q.words = words;
    q.count = count;
    q.model = x->model;
    q.folder = lab_or_none(x->app->models.folder);
    q.is_local = s && s->local;
    q.saves = saves && q.is_local;
    lab_backend_ask(x->app->backend, &q, fn, x);
}

/* (the model may be another one now: then what came is not shown) */
static int is_about(const lab_vocab_view *x, const json *step) {
    const char *model = json_text(json_get(step, "model"));
    return !*model || !strcmp(model, x->model) || x->app->status->local;
}

/* ---------------------------------------------------------- the rights */

static int is_text_model(const lab_model *m) { return m && !m->is_partial && m->traits.has_units; }

int lab_vocab_may_tokenize(const lab_status *s, const lab_model *m) {
    return is_text_model(m) && (s->local || s->can.tokenize);
}

int lab_vocab_may_review(const lab_status *s, const lab_model *m) {
    return is_text_model(m) && m->traits.has_tokens && (s->local || s->can.vocab_review);
}

/* (the program's `predict TEXT` is for a model of the kind "text": not one that draws, nor one that reads images) */
int lab_vocab_may_predict(const lab_status *s, const lab_model *m) {
    return is_text_model(m) && !m->traits.is_diffusion && !m->traits.reads_images &&
           (s->local || lab_may_read(s->role));
}

/* the user may take tokens out of it: on a server one who may train in the project, and not of a version */
static int may_remove(const lab_vocab_view *x) {
    const lab_status *s = x->app->status;
    return s && x->is_read && x->is_editable && (s->local || (!x->is_version && lab_may_add(s->role)));
}

/* ----------------------------------------------------- a text, in units */

static const char *unit_name(void *user, size_t i) {
    static char name[32];
    (void)user;
    snprintf(name, sizeof name, "%zu", i + 1);
    return name;
}

enum { UNIT_AT = 0, UNIT_TEXT, UNIT_ID, UNIT_BYTES };

static void unit_cell(void *user, size_t i, int what, char *out, size_t n) {
    const lab_unit *k = &((lab_vocab_view *)user)->found.all[i];
    switch (what) {
    case UNIT_AT: snprintf(out, n, "%zu", i + 1); break;
    case UNIT_TEXT: snprintf(out, n, "%s", k->text); break;
    case UNIT_ID:
        if (k->id >= 0) snprintf(out, n, "%lld", k->id);
        else snprintf(out, n, "not in the vocabulary");
        break;
    default: snprintf(out, n, "%s", k->bytes); break;
    }
}

static int unit_number(void *user, size_t i, int what, long long *out) {
    const lab_unit *k = &((lab_vocab_view *)user)->found.all[i];
    if (what == UNIT_AT) *out = (long long)i;
    else if (what == UNIT_ID) *out = k->id;
    return what == UNIT_AT || what == UNIT_ID;
}

static const lab_table_kind units_kind = {
    "unit", "units",
    {{"#", 70, 0, 1, 0, UNIT_AT},
     {"Unit", 140, 1, 0, 0, UNIT_TEXT},
     {"Id", 120, 0, 1, 0, UNIT_ID},
     {"Bytes", 140, 1, 0, 560, UNIT_BYTES}},
    4, 4, 0, NULL, -1, unit_name, NULL, unit_cell, unit_number, NULL, NULL, NULL, NULL, NULL, NULL, NULL, 0, NULL};

static void on_cut(const char *error, const json *step, const char *out, void *user) {
    lab_vocab_view *x = user;
    char *text = NULL;
    const char *units = json_text(json_get(step, "units"));
    long long count = number_of(json_get(step, "count"), 0), unknown = number_of(json_get(step, "unknown"), 0);
    (void)out;
    x->is_cutting = 0;
    lab_enable(x->cut, 1);
    if (error) {
        say(x, error, 1);
        return;
    }
    if (!is_about(x, step)) return;
    if (read_tokens(json_get(step, "tokens"), 0, &x->found)) {
        say(x, "Out of memory", 1);
        return;
    }
    lab_say(&text, "%lld %s", count, !strcmp(units, "characters") ? count == 1 ? "character" : "characters"
                                                                   : count == 1 ? "token" : "tokens");
    if (unknown && text) {
        char *more = NULL;
        lab_say(&more, "%s, %lld of them not in the vocabulary", text, unknown);
        free(text);
        text = more;
    }
    lab_str(x->summary, "text", text ? text : "Out of memory");
    free(text);
    lab_table_reset(&x->units);
    lab_table_show(&x->units, x->found.count);
    say(x, "", 0);
}

/* The program would take it for one of its own options. */
static int looks_like_option(const char *text) {
    return (!strncmp(text, "--", 2) && text[2]) || !strcmp(text, "-m") || !strcmp(text, "-o") || !strcmp(text, "-h");
}

static void on_tokenize(nodis_event *ev, void *user) {
    lab_vocab_view *x = user;
    const char *text = "";
    const char *words[2] = {"tokenize", NULL};
    (void)ev;
    if (x->is_cutting || !x->model[0]) return;
    nodis_node_get_string(x->text, "value", &text);
    if (!*text) {
        say(x, "Write a text first: it is cut into the model's units", 1);
        return;
    }
    if (looks_like_option(text)) {
        say(x, "A text cannot start with --, nor be -m, -o or -h: the program would read an option", 1);
        return;
    }
    words[1] = text;
    x->is_cutting = 1;
    lab_enable(x->cut, 0);
    say(x, "Cutting the text…", 0);
    ask(x, words, 2, 0, on_cut);
}

/* ------------------------------------------- the most likely next units */

static void next_free(lab_vocab_view *x) {
    size_t i;
    for (i = 0; i < x->next_count; i++) free(x->next[i].text);
    free(x->next);
    x->next = NULL;
    x->next_count = 0;
}

static double probability_of(const json *j) {
    const char *text = json_text(j);
    char *end;
    double p;
    if (!j || j->kind != '0') return -1;
    p = strtod(text, &end);
    return *end ? -1 : p;
}

/* 0 = read; -1 = no memory */
static int read_next(lab_vocab_view *x, const json *next) {
    size_t i, count = next && next->kind == '[' ? next->count : 0;
    next_free(x);
    if (!count) return 0;
    x->next = calloc(count, sizeof *x->next);
    if (!x->next) return -1;
    for (i = 0; i < count; i++) {
        const json *u = next->items[i];
        lab_next *k = &x->next[x->next_count++];
        k->id = number_of(json_get(u, "id"), -1);
        k->p = probability_of(json_get(u, "p"));
        k->text = copy_of(json_text(json_get(u, "text")));
        if (!k->text) return -1;
    }
    return 0;
}

static const char *next_name(void *user, size_t i) {
    static char name[32];
    (void)user;
    snprintf(name, sizeof name, "%zu", i + 1);
    return name;
}

enum { NEXT_AT = 0, NEXT_TEXT, NEXT_P, NEXT_ID };

static void next_cell(void *user, size_t i, int what, char *out, size_t n) {
    const lab_next *k = &((lab_vocab_view *)user)->next[i];
    switch (what) {
    case NEXT_AT: snprintf(out, n, "%zu", i + 1); break;
    case NEXT_TEXT: snprintf(out, n, "%s", k->text); break;
    case NEXT_P:
        if (k->p >= 0) snprintf(out, n, "%.2f%%", 100.0 * k->p);
        else snprintf(out, n, "-");
        break;
    default:
        if (k->id >= 0) snprintf(out, n, "%lld", k->id);
        else snprintf(out, n, "-");
        break;
    }
}

static int next_number(void *user, size_t i, int what, long long *out) {
    const lab_next *k = &((lab_vocab_view *)user)->next[i];
    if (what == NEXT_AT) *out = (long long)i;
    else if (what == NEXT_ID) *out = k->id;
    else if (what == NEXT_P) *out = (long long)(k->p * 1e15);
    return what != NEXT_TEXT;
}

static const lab_table_kind nexts_kind = {
    "unit", "units",
    {{"#", 70, 0, 1, 0, NEXT_AT},
     {"Next", 140, 1, 0, 0, NEXT_TEXT},
     {"Probability", 120, 0, 1, 0, NEXT_P},
     {"Id", 100, 0, 1, 560, NEXT_ID}},
    4, 4, 0, NULL, -1, next_name, NULL, next_cell, next_number, NULL, NULL, NULL, NULL, NULL, NULL, NULL, 0, NULL};

static void on_guessed(const char *error, const json *step, const char *out, void *user) {
    lab_vocab_view *x = user;
    char *text = NULL;
    (void)out;
    x->is_guessing = 0;
    lab_enable(x->guess, 1);
    if (error) {
        say(x, error, 1);
        return;
    }
    if (!is_about(x, step)) return;
    if (read_next(x, json_get(step, "next"))) {
        say(x, "Out of memory", 1);
        return;
    }
    lab_say(&text, "The %zu most likely next %s", x->next_count,
            x->has_tokens ? x->next_count == 1 ? "token" : "tokens" : x->next_count == 1 ? "character" : "characters");
    lab_str(x->guess_summary, "text", text ? text : "Out of memory");
    free(text);
    lab_table_reset(&x->nexts);
    lab_table_show(&x->nexts, x->next_count);
    say(x, "", 0);
}

/* the count of the most likely, as it is typed: a whole number, 1 or more; 0 = it is not one */
static int read_count(const char *text, char *out, size_t n) {
    char *end;
    long long count;
    if (strspn(text, "0123456789") != strlen(text) || !*text) return 0;
    errno = 0;
    count = strtoll(text, &end, 10);
    if (errno || count < 1) return 0;
    snprintf(out, n, "%lld", count);
    return 1;
}

static void on_predict(nodis_event *ev, void *user) {
    lab_vocab_view *x = user;
    const char *text = "", *count = "";
    const char *words[4] = {"predict", NULL, "--top", NULL};
    char top[32];
    (void)ev;
    if (x->is_guessing || !x->model[0]) return;
    nodis_node_get_string(x->guess_text, "value", &text);
    if (!*text) {
        say(x, "Write a text first: the model tells what it takes to come next after it", 1);
        return;
    }
    if (looks_like_option(text)) {
        say(x, "A text cannot start with --, nor be -m, -o or -h: the program would read an option", 1);
        return;
    }
    words[1] = text;
    if (nodis_node_parent(x->count_row)) { /* (else the server lists its 10) */
        nodis_node_get_string(x->count, "value", &count);
        if (!read_count(count, top, sizeof top)) {
            say(x, "How many of the most likely to list is a whole number, 1 or more", 1);
            return;
        }
        words[3] = top;
    }
    x->is_guessing = 1;
    lab_enable(x->guess, 0);
    say(x, "Predicting what comes next…", 0);
    ask(x, words, words[3] ? 4 : 2, 0, on_guessed);
}

/* ------------------------------------------------------ its vocabulary */

static const char *token_name(void *user, size_t i) {
    static char name[32];
    snprintf(name, sizeof name, "%lld", ((lab_vocab_view *)user)->all.all[i].id);
    return name;
}

enum { TOKEN_ID = 0, TOKEN_TEXT, TOKEN_WHAT, TOKEN_BYTES };

static void token_cell(void *user, size_t i, int what, char *out, size_t n) {
    const lab_unit *k = &((lab_vocab_view *)user)->all.all[i];
    switch (what) {
    case TOKEN_ID: snprintf(out, n, "%lld", k->id); break;
    case TOKEN_TEXT: snprintf(out, n, "%s", k->text); break;
    case TOKEN_WHAT: snprintf(out, n, "%s", k->what); break;
    default: snprintf(out, n, "%s", k->bytes); break;
    }
}

static int token_number(void *user, size_t i, int what, long long *out) {
    if (what == TOKEN_ID) *out = ((lab_vocab_view *)user)->all.all[i].id;
    return what == TOKEN_ID;
}

/* (a byte and a special token are the tokenizer's own: the library refuses them, and says so) */
static int may_select(void *user, size_t i) {
    const lab_vocab_view *x = user;
    (void)i;
    return may_remove(x) && !x->is_removing;
}

static void show_tools(void *user) {
    lab_vocab_view *x = user;
    lab_enable(x->remove, x->vocabulary.selected.count && !x->is_removing);
}

static const char *const token_choices[] = {"All tokens", "Learned", "Required", "Special", "Bytes", NULL};

static int token_passes(void *user, size_t i, size_t choice) {
    const char *what = ((lab_vocab_view *)user)->all.all[i].what;
    switch (choice) {
    case 1: return what[0] == '=';
    case 2: return strstr(what, "required") != NULL;
    case 3: return !strcmp(what, "special");
    default: return !strcmp(what, "byte");
    }
}

static const lab_table_kind tokens_kind = {
    "token", "tokens",
    {{"Id", 90, 0, 1, 0, TOKEN_ID},
     {"Token", 140, 1, 0, 0, TOKEN_TEXT},
     {"What it is", 200, 1, 0, 0, TOKEN_WHAT},
     {"Bytes", 140, 1, 0, 640, TOKEN_BYTES}},
    4, 0, 0, NULL, -1, token_name, NULL, token_cell, token_number, may_select, NULL, NULL, NULL, show_tools,
    token_choices, token_passes, 0, NULL};

static void add_fact(lab_vocab_view *x, const char *name, const char *format, ...) {
    va_list args;
    char *text = NULL;
    va_start(args, format);
    lab_vsay(&text, format, args);
    va_end(args);
    lab_line(x->facts, name, text ? text : "Out of memory", theme_of(x));
    free(text);
}

/* the rules a BPE was learned by: the recipe here, the server's rules and source there */
static void show_facts(lab_vocab_view *x, const json *step) {
    const json *recipe = json_get(step, "recipe"), *rules = json_get(step, "rules"), *source = json_get(step, "source");
    const json *of = recipe ? recipe : rules, *removed = json_get(step, "removed_tokens");
    const char *data = recipe ? json_text(json_get(recipe, "data")) : json_text(json_get(source, "dataset"));
    const char *symbols = json_get(of, "symbols_apart") ? json_get(of, "symbols_apart")->kind == 't'
                                                             ? "apart from letters and digits" : "with letters and digits"
                                                       : "";
    long long required = number_of(json_get(recipe ? recipe : step, "required"), -1),
              gone = number_of(json_get(recipe ? recipe : step, "removed"), -1);
    lab_clear(x->facts);
    add_fact(x, "Tokens", "%lld", number_of(json_get(step, "size"), 0));
    if (json_get(recipe ? recipe : step, "target"))
        add_fact(x, "Asked for", "%lld", number_of(json_get(recipe ? recipe : step, "target"), 0));
    if (required < 0) required = number_of(json_get(source, "required"), -1);
    if (gone < 0) gone = number_of(json_get(source, "removed"), -1);
    if (*data) { /* (here a file: its name, as the program's own list of files says it) */
        const char *name = strrchr(data, '/') ? strrchr(data, '/') + 1 : data;
        if (strrchr(name, '\\')) name = strrchr(name, '\\') + 1;
        add_fact(x, "Learned from", "%s", recipe ? name : data);
    }
    if (recipe && json_get(recipe, "data_bytes")) {
        char bytes[48];
        lab_format_bytes(number_of(json_get(recipe, "data_bytes"), 0), bytes, sizeof bytes);
        add_fact(x, "Its text", "%s, SHA-256 %s", bytes, json_text(json_get(recipe, "sha256")));
    }
    if (json_get(of, "digits")) add_fact(x, "Numbers", "%s", json_text(json_get(of, "digits")));
    if (json_get(of, "max_repeat")) {
        long long most = number_of(json_get(of, "max_repeat"), 0);
        if (most) add_fact(x, "Longest run of one symbol", "%lld", most);
        else add_fact(x, "Longest run of one symbol", "any");
    }
    if (*symbols) add_fact(x, "Symbols", "%s", symbols);
    if (required >= 0) add_fact(x, "Required tokens", "%lld", required);
    if (gone > 0) {
        lab_text names = {0};
        size_t i;
        for (i = 0; removed && i < removed->count; i++)
            lab_text_say(&names, "%s%s", i ? " " : "", json_text(json_get(removed->items[i], "text")));
        add_fact(x, "Removed so far", "%lld%s%s", gone, names.n ? ": " : "", names.n ? lab_text_of(&names) : "");
        lab_text_free(&names);
    }
}

static void place_vocabulary(lab_vocab_view *x) {
    char *text = NULL;
    const lab_status *s = x->app->status;
    int may = s && (s->local || (!x->is_version && lab_may_add(s->role)));
    if (x->is_read && !x->is_editable && may)
        lab_say(&text, "Tokens cannot be removed: %s", x->why_not ? x->why_not : "the program does not say why");
    else if (x->is_read && x->is_editable && may)
        lab_say(&text, "Select tokens to remove them before the model trains: what goes is listed first, and as many "
                       "new ones take their places");
    lab_str(x->refusal, "text", text ? text : "");
    lab_place(nodis_node_parent(x->vocabulary.view), x->refusal, x->vocabulary.view, text != NULL);
    free(text);
}

static void on_read(const char *error, const json *step, const char *out, void *user) {
    lab_vocab_view *x = user;
    const json *editable = json_get(step, "editable");
    (void)out;
    x->is_reading = 0;
    lab_enable(x->again, 1);
    if (error) {
        x->has_failed = 1; /* (it is read again when the user asks) */
        say(x, error, 1);
        return;
    }
    if (!is_about(x, step)) return;
    if (!json_get(step, "tokens")) { /* (the program's view of a vocabulary of characters) */
        x->has_failed = 1;
        say(x, "This model's vocabulary is of characters: it has no tokens to review", 0);
        return;
    }
    if (read_tokens(json_get(step, "tokens"), 1, &x->all)) {
        say(x, "Out of memory", 1);
        return;
    }
    x->is_read = 1;
    x->is_editable = editable && editable->kind == 't';
    free(x->why_not);
    x->why_not = json_get(step, "why_not") ? copy_of(json_text(json_get(step, "why_not"))) : NULL;
    show_facts(x, step);
    place_vocabulary(x);
    lab_table_show(&x->vocabulary, x->all.count);
    show_tools(x);
    say(x, x->after_read ? x->after_read : "", 0); /* (a removal's outcome stays) */
    free(x->after_read);
    x->after_read = NULL;
}

static void read_vocabulary(lab_vocab_view *x) {
    static const char *const words[] = {"show", "vocab", "--full"};
    if (x->is_reading || !x->model[0]) return;
    x->is_reading = 1;
    x->has_failed = 0;
    lab_enable(x->again, 0);
    say(x, "Reading the vocabulary…", 0);
    ask(x, words, 3, 0, on_read);
}

static void on_again(nodis_event *ev, void *user) {
    (void)ev;
    read_vocabulary(user);
}

/* ------------------------------------------------------- a removal */

static void forget_going(lab_vocab_view *x) {
    size_t i;
    for (i = 0; i < x->going_count; i++) free(x->going[i]);
    free(x->going);
    x->going = NULL;
    x->going_count = 0;
}

/* the command: vocab remove TOKEN... and the flag */
static void ask_removal(lab_vocab_view *x, const char *flag, lab_answer_fn fn) {
    const char **words = malloc((x->going_count + 3) * sizeof *words);
    size_t i;
    if (!words) {
        x->is_removing = 0;
        say(x, "Out of memory", 1);
        return;
    }
    words[0] = "vocab";
    words[1] = "remove";
    for (i = 0; i < x->going_count; i++) words[i + 2] = x->going[i];
    words[x->going_count + 2] = flag;
    ask(x, words, (int)x->going_count + 3, !strcmp(flag, "--yes"), fn);
    free(words);
}

static void on_removed(const char *error, const json *step, const char *out, void *user) {
    lab_vocab_view *x = user;
    const json *added = json_get(step, "added");
    char *text = NULL;
    long long count = number_of(json_get(step, "count"), 0), size = number_of(json_get(step, "size"), 0);
    size_t made = added ? added->count : 0;
    (void)out;
    x->is_removing = 0;
    forget_going(x);
    if (error) {
        say(x, error, 1);
        show_tools(x);
        return;
    }
    lab_say(&text, "%lld token%s removed, %zu new one%s in their places: the vocabulary has %lld tokens%s", count,
            count == 1 ? "" : "s", made, made == 1 ? "" : "s", size,
            x->app->status->local ? ", and the file is saved" : "; the model is a new version on the server");
    lab_names_clear(&x->vocabulary.selected);
    x->is_read = 0;
    free(x->after_read);
    x->after_read = text;
    read_vocabulary(x);
    say(x, text ? text : "Out of memory", 0);
    lab_backend_build_changed(x->app->backend); /* (round 6b: a text built of the model before is built no further) */
    lab_backend_refresh(x->app->backend); /* (its facts, and on a server its versions) */
}

static void remove_them(void *user) {
    lab_vocab_view *x = user;
    x->is_removing = 1;
    show_tools(x);
    say(x, "Removing the tokens…", 0);
    ask_removal(x, "--yes", on_removed);
}

static void on_listed(const char *error, const json *step, const char *out, void *user) {
    lab_vocab_view *x = user;
    const json *going = json_get(step, "remove");
    lab_text text = {0};
    char title[80];
    long long count = number_of(json_get(step, "count"), 0);
    size_t i, k, named = 0;
    (void)out;
    if (error) {
        x->is_removing = 0;
        forget_going(x);
        say(x, error, 1);
        show_tools(x);
        return;
    }
    for (i = 0; going && i < going->count; i++) {
        const json *with = json_get(going->items[i], "with");
        if (named < FEW_GOING)
            lab_text_say(&text, "%s%s (%s)", named ? ", " : "", json_text(json_get(going->items[i], "text")),
                         json_text(json_get(going->items[i], "id")));
        named++;
        for (k = 0; with && k < with->count; k++, named++)
            if (named < FEW_GOING)
                lab_text_say(&text, ", %s (%s, built on it)", json_text(json_get(with->items[k], "text")),
                             json_text(json_get(with->items[k], "id")));
    }
    if ((long long)named < count) named = (size_t)count;
    if (named > FEW_GOING) lab_text_say(&text, ", and %zu more", named - FEW_GOING);
    lab_text_say(&text, ".\n\nThe other tokens keep their ids; as many new ones are learned from the same text.%s",
                 x->app->status->local ? " The model's file is saved then." : " The model becomes a new version.");
    snprintf(title, sizeof title, "Remove %lld token%s?", count, count == 1 ? "" : "s");
    say(x, "", 0);
    lab_changer_ask(x->changer, title, text.is_broken ? "Out of memory" : lab_text_of(&text), "Remove", NULL,
                    NODIS_CONFIRM_DANGER, remove_them, x);
    lab_text_free(&text);
    x->is_removing = 0; /* (until the user agrees) */
    show_tools(x);
}

static void on_remove(nodis_event *ev, void *user) {
    lab_vocab_view *x = user;
    size_t i, k = 0;
    (void)ev;
    if (x->is_removing || !x->vocabulary.selected.count || !may_remove(x)) return;
    forget_going(x);
    x->going = calloc(x->vocabulary.selected.count, sizeof *x->going);
    for (i = 0; x->going && i < x->all.count && k < x->vocabulary.selected.count; i++) {
        char id[32];
        snprintf(id, sizeof id, "%lld", x->all.all[i].id);
        if (!lab_names_has(&x->vocabulary.selected, id)) continue;
        if (!(x->going[k] = copy_of(x->all.all[i].text))) break;
        x->going_count = ++k;
    }
    if (!x->going || k < x->vocabulary.selected.count) {
        forget_going(x);
        say(x, "Out of memory", 1);
        return;
    }
    x->is_removing = 1;
    show_tools(x);
    say(x, "Listing what goes…", 0);
    ask_removal(x, "--dry-run", on_listed);
}

/* --------------------------------------------------------------- building */

static void build_units(lab_vocab_view *x, nodis_node *tab, const nodis_theme *t) {
    nodis_node *body = lab_node(tab, "units"), *row;
    lab_num(body, "gap", t->spacing[3]);
    lab_paragraph(body, "How the model's tokenizer cuts a text: each unit with its id.", t->text_muted);
    x->text = lab_node(body, "textarea");
    lab_check(nodis_node_set_int(x->text, "rows", TEXT_ROWS));
    lab_str(x->text, "placeholder", "A text");
    row = lab_row(body, "line");
    lab_num(row, "gap", t->spacing[3]);
    x->cut = lab_node(row, "button");
    lab_str(x->cut, "text", "Tokenize");
    lab_on_click(x->cut, on_tokenize, x);
    x->summary = lab_muted(row, "", t);
    lab_table_build(&x->units, x->app->win, body, &units_kind, x);
}

static void build_predict(lab_vocab_view *x, nodis_node *tab, const nodis_theme *t) {
    nodis_node *body = lab_node(tab, "next"), *row;
    lab_num(body, "gap", t->spacing[3]);
    lab_paragraph(body, "What the model takes to come next after a text: its most likely next units, each with its "
                        "probability.", t->text_muted);
    x->guess_text = lab_node(body, "textarea");
    lab_check(nodis_node_set_int(x->guess_text, "rows", TEXT_ROWS));
    lab_str(x->guess_text, "placeholder", "A text");
    row = lab_row(body, "line");
    lab_num(row, "gap", t->spacing[3]);
    x->count_row = lab_row(row, "count");
    lab_num(x->count_row, "gap", t->spacing[2]);
    lab_label(x->count_row, "Most likely");
    x->count = lab_node(x->count_row, "input");
    lab_num(x->count, "width", COUNT_WIDTH);
    lab_str(x->count, "value", TOP_DEFAULT);
    lab_str(x->count, "tooltip", "How many of them are listed");
    x->guess = lab_node(row, "button");
    lab_str(x->guess, "text", "Predict");
    lab_on_click(x->guess, on_predict, x);
    x->guess_summary = lab_muted(row, "", t);
    lab_table_build(&x->nexts, x->app->win, body, &nexts_kind, x);
}

static void build_vocabulary(lab_vocab_view *x, nodis_node *tab, const nodis_theme *t) {
    nodis_node *body = lab_node(tab, "vocabulary"), *row;
    lab_num(body, "gap", t->spacing[3]);
    row = lab_row(body, "line");
    lab_num(row, "gap", t->spacing[3]);
    x->facts = lab_node(row, "lines");
    lab_num(x->facts, "max_width", FACTS_WIDTH);
    lab_num(x->facts, "gap", t->spacing[2]);
    lab_num(x->facts, "grow", 1);
    x->again = lab_quiet_button(row, "Read again");
    lab_on_click(x->again, on_again, x);
    x->refusal = lab_wrap(lab_muted(body, "", t));
    lab_table_build(&x->vocabulary, x->app->win, body, &tokens_kind, x);
    lab_table_rows_seen(&x->vocabulary, TOKENS_SEEN); /* (its tools stay in sight while it scrolls) */
    x->remove = lab_danger_button(x->vocabulary.tools, "Remove…");
    lab_str(x->remove, "tooltip", "Take them out before the model trains: what goes is listed first");
    lab_on_click(x->remove, on_remove, x);
}

void lab_vocab_build(lab_vocab_view *x, struct lab_app *app, lab_changer *changer, nodis_node *tokenize_tab,
                     nodis_node *predict_tab, nodis_node *vocabulary_tab, const nodis_theme *t) {
    memset(x, 0, sizeof *x);
    x->app = app;
    x->changer = changer;
    build_units(x, tokenize_tab, t);
    build_predict(x, predict_tab, t);
    build_vocabulary(x, vocabulary_tab, t);
}

void lab_vocab_free(lab_vocab_view *x) { /* (after the backend: it has stopped, and tells nothing more) */
    lab_table_free(&x->units);
    lab_table_free(&x->nexts);
    lab_table_free(&x->vocabulary);
    if (!nodis_node_parent(x->refusal)) nodis_node_free(x->refusal);
    if (!nodis_node_parent(x->count_row)) nodis_node_free(x->count_row);
    next_free(x);
    tokens_free(&x->found);
    tokens_free(&x->all);
    forget_going(x);
    free(x->why_not);
    x->why_not = NULL;
    free(x->after_read);
    x->after_read = NULL;
}

void lab_vocab_open(lab_vocab_view *x, const char *model, int is_version) {
    if (!strcmp(model, x->model) && x->is_version == is_version) return;
    lab_backend_forget_questions(x->app->backend, x); /* (what comes for the one before is not shown) */
    snprintf(x->model, sizeof x->model, "%s", model);
    x->is_version = is_version;
    x->is_cutting = x->is_reading = x->is_removing = x->is_read = x->is_editable = x->has_failed = 0;
    x->is_guessing = 0;
    lab_enable(x->cut, 1);
    lab_enable(x->guess, 1);
    lab_enable(x->again, 1);
    lab_str(x->summary, "text", "");
    lab_str(x->guess_summary, "text", "");
    next_free(x);
    lab_clear(x->facts);
    lab_detach(x->refusal);
    tokens_free(&x->found);
    tokens_free(&x->all);
    forget_going(x);
    free(x->why_not);
    x->why_not = NULL;
    free(x->after_read);
    x->after_read = NULL;
    lab_table_reset(&x->units);
    lab_table_reset(&x->nexts);
    lab_table_reset(&x->vocabulary);
}

void lab_vocab_show_units(lab_vocab_view *x) { lab_table_show(&x->units, x->found.count); }

void lab_vocab_show_predict(lab_vocab_view *x, const lab_model *m) {
    const lab_status *s = x->app->status;
    x->has_tokens = m && m->traits.has_tokens;
    lab_place(nodis_node_parent(x->guess), x->count_row, x->guess, s && (s->local || s->can.count_options));
    lab_table_show(&x->nexts, x->next_count);
}

void lab_vocab_show_vocabulary(lab_vocab_view *x) {
    if (!x->is_read) {
        lab_table_hold(&x->vocabulary);
        if (!x->has_failed) read_vocabulary(x);
        return;
    }
    place_vocabulary(x);
    lab_table_show(&x->vocabulary, x->all.count);
    show_tools(x);
}
