/* check.c — whether a model can be made as a command says, and how large it would be.
 *
 * The library's nmz_model_new reads the command, first without any weights: with no memory to take, it ends there when
 * nothing is wrong. That takes a moment, so that the part that is wrong is found by asking again without some of them.
 * Then the model is made, counted and freed. One that is large is made without the layers that repeat: they are alike,
 * so the parameters of one more of them are counted once.
 *
 * A text model needs its vocabulary only for how many characters or tokens that has. A tokenizer (--bpe N) has N, and
 * is not trained here; a text on the server is not here to be read. A text with as many different characters stands in
 * for them. */
#include "check.h"
#include "config.h"

#include "library.h"
#include "name.h"
#include "platform.h"
#include "server.h"
#include "structure.h"
#include "text.h"

#include <SDL3/SDL.h>
#include <neuromz.h>

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NOTHING 1                           /* of memory: a model is only read, not made */
#define MOST_MEMORY_MB 512    /* that a model may take here, only to be counted (client.conf's check_memory_mb), */
#define MOST_FOR_SHORT_MB 1024 /* and one without the layers that repeat (check_short_memory_mb) */
#define MOST_CHARACTERS 1000000 /* of a text that stands in, as many as a tokenizer's tokens: each is a character of
                                   * its own, from the ranges below, and Unicode has only 1 004 032 there (20 992 and
                                   * 983 040): past that no such text can be written. A larger vocabulary (a tokenizer of
                                   * up to 2^24 tokens) is checked with one of STAND_IN, and not counted (round 5a: it
                                   * was refused, "at most 1000000") */
#define STAND_IN 96
#define FIRST_CHARACTER 0x4E00              /* they are characters that no option changes: from here on, */
#define LAST_CHARACTER 0x9FFF
#define NEXT_CHARACTER 0x20000              /* and from here on */

typedef struct checker {
    const lab_wish *wish;
    lab_command command; /* what the library is asked about */
    char *stands_in;      /* the text for the vocabulary, whole; NULL: none yet, */
    int is_written;       /* (it is a temporary file of this check's, to remove) */
    int asked;            /* and the library wanted it: all before that is right */
    lab_known_text text;  /* what is known of the text for which it stands in */
    int is_guess;         /* nobody here knows how many characters that has */
    int is_too_many;      /* it has more than a text that stands in can: the model is checked with STAND_IN */
    size_t needs;         /* the bytes of the parameters, as the library said last; 0: it did not */
    size_t most, most_for_short; /* MOST_MEMORY_MB and MOST_FOR_SHORT_MB, or what client.conf says, in bytes */
    char *error;          /* the library's, whole; NULL: none */
    lab_checked *out;
} checker;

/* ------------------------------------------------------------ the library */

static void on_line(const char *line, void *user) { (void)line, (void)user; } /* (an explanation: not wanted) */

static int on_text(const char *name, char *path, size_t n, char *err, size_t errn, void *user) {
    checker *k = user;
    (void)name;
    k->asked = 1;
    if (k->stands_in && strlen(k->stands_in) < n) { /* (the library's ABI holds n bytes: a longer one is not cut) */
        snprintf(path, n, "%s", k->stands_in);
        return 0;
    }
    snprintf(err, errn, "%s", k->stands_in ? "the path of the text is longer than the library takes" : "the text is asked for");
    return 1;
}

static void on_need(int device, size_t need, size_t available, void *user) {
    checker *k = user;
    (void)available;
    if (!device) k->needs = need;
}

/* Have the library make the model of c with so much memory (0: all there is), besides what a training here has. The
 * library is locked. */
static nmz_status make(checker *k, const lab_command *c, size_t memory, nmz_net **net) {
    nmz_model_env env = {0};
    nmz_status s;
    env.print = on_line;
    env.data_path = on_text;
    env.user = k;
    k->asked = 0;
    k->needs = 0;
    free(k->error);
    k->error = NULL;
    *net = NULL;
    nmz_memory_set_reclaim(on_need, k);
    nmz_memory_limit(memory > NOTHING ? nmz_memory_used() + memory : memory);
    s = nmz_model_new((int)c->count, c->args, &env, net);
    nmz_memory_limit(0);
    nmz_memory_set_reclaim(NULL, NULL);
    if (s != NMZ_OK) lab_say(&k->error, "%s", nmz_last_error());
    return s;
}

/* The command is right, as far as it can be told without the model and its text; else k->error says why not. */
static int is_right(checker *k, const lab_command *c) {
    nmz_net *net;
    nmz_status s = make(k, c, NOTHING, &net);
    nmz_net_free(net);
    return s == NMZ_OK || s == NMZ_ERR_NOMEM || k->asked;
}

/* ------------------------------------------------------- what is wrong */

typedef struct without {
    int from, to; /* the layers from this one on, up to that one, */
    int option;   /* and this option are left out */
} without;

static int keep_others(const lab_command *c, size_t i, void *user) {
    const without *w = user;
    int part = c->parts[i];
    if (part >= LAB_PART_OPTION) return part != w->option;
    return part < w->from || part >= w->to;
}

/* What does the library say of the command without some parts? The same: 1; nothing, it is right: 0; else -1. */
static int say_without(checker *k, int from, int to, int option) {
    without w = {0};
    lab_command c = {0};
    char *error = k->error; /* (it stays) */
    int same;
    w.from = from;
    w.to = to;
    w.option = option;
    k->error = NULL;
    lab_command_copy(&c, &k->command, keep_others, &w);
    same = c.is_broken ? 0 : is_right(k, &c) ? 0 : strcmp(lab_or_none(error), lab_or_none(k->error)) ? -1 : 1;
    free(k->error);
    k->error = error;
    lab_command_free(&c);
    return same;
}

/* The error is about this argument: it begins with it, or has it in quotes. */
static int is_about(const char *error, const char *arg) {
    size_t n = strlen(arg);
    const char *at = error;
    if (!strncmp(error, arg, n) && (!strncmp(error + n, ": ", 2) || !strncmp(error + n, " (", 2)))
        return 1;
    while ((at = strchr(at, '\'')) != NULL)
        if (!strncmp(++at, arg, n) && at[n] == '\'') return 1;
    return 0;
}

static int layer_count(const lab_command *c) {
    int count = 0;
    size_t i;
    for (i = 0; i < c->count; i++)
        if (c->parts[i] >= count && c->parts[i] < LAB_PART_OPTION) count = c->parts[i] + 1;
    return count;
}

/* The first layer with which the error comes, if those from `end` on are always there; -1: it is there without any. */
static int first_wrong_layer(checker *k, int end) {
    int i = end;
    while (i > 0 && say_without(k, i - 1, end, LAB_PART_NONE) == 1) i--;
    return i - 1;
}

/* The error comes only with the last layer: it is that one's, or one of a layer before it, at which the library does
 * not look while the model has no output. (That is one layer; or two, if the first makes an image of steps.) */
static int before_the_last(checker *k, int last) {
    const lab_command *c = &k->command;
    int output = last, first;
    size_t i;
    if (!say_without(k, last, last + 1, LAB_PART_NONE)) return last; /* (the one before it is an output) */
    for (i = 0; i < c->count; i++)
        if (c->parts[i] == last - 1 && strstr(c->args[i], ":unpatch")) output = last - 1;
    first = first_wrong_layer(k, output);
    return first >= 0 ? first : last;
}

/* It is named in the error. */
static int is_named(const char *error, const char *option) {
    size_t n = strlen(option);
    const char *at = error;
    while ((at = strstr(at, option)) != NULL) {
        at += n;
        if (*at != '-' && !SDL_isalnum((unsigned char)*at)) return 1;
    }
    return 0;
}

static int is_option(const lab_command *c, size_t i) {
    return c->parts[i] >= LAB_PART_OPTION && !strncmp(c->args[i], "--", 2) && (!i || c->parts[i - 1] != c->parts[i]);
}

static int find_part(checker *k) {
    const lab_command *c = &k->command;
    int layers = layer_count(c), first;
    size_t i, same;
    for (i = 0; i < c->count; i++)
        if (c->parts[i] < LAB_PART_OPTION && is_about(k->error, c->args[i])) break;
    if (i < c->count && c->parts[i] < 0) return c->parts[i];
    if (i < c->count) {
        for (same = i + 1; same < c->count && strcmp(c->args[same], c->args[i]); same++) {
        }
        if (same == c->count) return c->parts[i];
        first = first_wrong_layer(k, layers); /* another layer is written the same: which one it is */
        return first >= 0 ? first : c->parts[i];
    }
    for (i = 0; i < c->count; i++)
        if (is_option(c, i) && is_named(k->error, c->args[i])) return c->parts[i];
    for (i = 0; i < c->count; i++)
        if (is_option(c, i) && say_without(k, layers, layers, c->parts[i]) != 1) return c->parts[i];
    first = first_wrong_layer(k, layers);
    if (first < 0) return LAB_PART_SIZE;
    return first == layers - 1 ? before_the_last(k, first) : LAB_PART_NONE;
}

/* (the library's words, as they are) */
static void put_error(checker *k, int part) {
    k->out->part = part;
    lab_say(&k->out->error, "%s", lab_or_none(k->error));
}

/* how many outputs the library wants, when the error is that they are not the vocabulary's; else 0 */
static int64_t outputs_wanted(const char *error) {
    const char *at = strstr(error, ":out: the ");
    at = at ? strstr(at, "; write ") : NULL;
    return at ? strtoll(at + 8, NULL, 10) : 0;
}

/* a layer's or an option's number, as the library reads it (one that is no number is 0) */
static int64_t number_of(const char *text) { return strtoll(text, NULL, 10); }

/* The library has refused the command. */
static void refuse(checker *k) {
    int part = find_part(k);
    k->out->outputs = outputs_wanted(lab_or_none(k->error));
    put_error(k, part);
}

/* -------------------------------------------------------- the vocabulary */

static size_t output_of(const lab_command *c) {
    size_t i = c->count;
    while (i-- > 0) {
        size_t digits = strspn(c->args[i], "0123456789");
        if (digits && !strncmp(c->args[i] + digits, ":out", 4)) return i;
    }
    return c->count;
}

/* Take an option out, with its value if it has one. */
static int keep_all_but(const lab_command *c, size_t i, void *user) {
    const char *option = user;
    size_t of = lab_command_find(c, option);
    return of == c->count || c->parts[i] != c->parts[of];
}

static void drop(checker *k, const char *option) {
    lab_command c = {0};
    char name[24];
    snprintf(name, sizeof name, "%s", option);
    lab_command_copy(&c, &k->command, keep_all_but, name);
    lab_command_free(&k->command);
    k->command = c;
}

static size_t put_character(unsigned c, char *out) {
    if (c < 0x10000) {
        out[0] = (char)(0xE0 | c >> 12);
        out[1] = (char)(0x80 | (c >> 6 & 0x3F));
        out[2] = (char)(0x80 | (c & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | c >> 18);
    out[1] = (char)(0x80 | (c >> 12 & 0x3F));
    out[2] = (char)(0x80 | (c >> 6 & 0x3F));
    out[3] = (char)(0x80 | (c & 0x3F));
    return 4;
}

/* Write a text with so many different characters, a line break the last if it shall have one. 0 = ok; -1 = it is said
 * why not. */
static int write_text(checker *k, int count) {
    char *text = malloc((size_t)count * 4 + 1);
    size_t used = 0;
    unsigned c = FIRST_CHARACTER;
    int i, failed;
    for (i = 0; text && i < count; i++) {
        if (i == count - 1 && k->text.has_newline) text[used++] = '\n';
        else used += put_character(c, text + used);
        c = c == LAST_CHARACTER ? NEXT_CHARACTER : c + 1;
    }
    free(k->stands_in);
    k->stands_in = text ? lab_platform_temporary_file(text, used) : NULL;
    k->is_written = k->stands_in != NULL;
    failed = !k->stands_in;
    if (failed) {
        lab_say(&k->out->error, "%s",
                text ? "A temporary file is needed to check the model, and cannot be written" : "Out of memory");
    }
    free(text);
    return failed ? -1 : 0;
}

/* the options that say how a text is read */
static int keep_rules(const lab_command *c, size_t i, void *user) {
    static const char *const rules[] = {"--items", "--no-items", "--strip-diacritics", "--unify-alef"};
    size_t r;
    (void)user;
    for (r = 0; r < sizeof rules / sizeof rules[0]; r++)
        if (!strcmp(c->args[i], rules[r])) return 1;
    return 0;
}

/* The library reads the text, for a small model: its arguments, NULL at the end. *net may be freed. */
static nmz_status read_text(checker *k, const char *const *model, const char *path, nmz_net **net) {
    lab_command c = {0};
    nmz_status s = NMZ_ERR_NOMEM;
    *net = NULL;
    for (; *model; model++) lab_command_add(&c, *model, LAB_PART_NONE);
    lab_command_add(&c, "--vocab", LAB_PART_NONE);
    lab_command_add(&c, path, LAB_PART_NONE);
    lab_command_copy(&c, &k->command, keep_rules, NULL);
    if (k->is_written) SDL_RemovePath(k->stands_in); /* (as before: this one stands in now) */
    free(k->stands_in);
    k->is_written = 0;
    if (lab_copy_text(&k->stands_in, path) && !c.is_broken) s = make(k, &c, 0, net); /* (whole) */
    free(k->stands_in);
    k->stands_in = NULL;
    lab_command_free(&c);
    return s;
}

/* What the text has, by the models that can be made with it. (vocabulary 0: it cannot be read, and k->error says
 * why.) */
static void read_characters(checker *k, const char *path, lab_known_text *out) {
    static const char *const any[] = {"text", "2", "2:embed", "1:out", NULL};
    static const char *const drawing[] = {"join( text 4 8:embed + image 1x8x8 8:patch:k=8 )", "8:attn=full",
                                          "1:unpatch:k=8", "1:out", "--diffusion", NULL};
    char output[24];
    const char *const carrying[] = {"text", "2", "2:embed", "2:rnn", output, NULL};
    nmz_net *net;
    out->vocabulary = read_text(k, any, path, &net) == NMZ_OK ? 1 : outputs_wanted(lab_or_none(k->error));
    nmz_net_free(net);
    if (!out->vocabulary) return;
    snprintf(output, sizeof output, "%" PRId64 ":out", out->vocabulary);
    /* (a state is carried on from line to line, but not from text to text) */
    out->is_items = read_text(k, carrying, path, &net) == NMZ_OK && !nmz_net_train_config(net)->carry_state;
    nmz_net_free(net);
    out->has_newline = read_text(k, drawing, path, &net) == NMZ_OK;
    nmz_net_free(net);
}

/* the same, if it is not known from before */
static int64_t characters_of(checker *k, const char *path, const SDL_PathInfo *info, lab_known_text *known) {
    lab_known_text now = {0};
    lab_text rules = {0};
    size_t i;
    now.path = lab_hold(path);
    for (i = 0; i < k->command.count; i++) /* (whole: round 5c kept 79 bytes of them) */
        if (keep_rules(&k->command, i, NULL)) lab_text_say(&rules, "%s ", k->command.args[i]);
    now.rules = lab_hold(lab_text_of(&rules));
    now.size = (long long)info->size;
    now.changed = (long long)info->modify_time;
    if (rules.is_broken || (rules.n && !now.rules[0]) || (*path && !now.path[0])) { /* (no memory: none is known) */
        lab_text_free(&rules);
        lab_known_text_free(&now);
        lab_known_text_free(known);
        read_characters(k, path, &now);
        k->text = now; /* (the checker's alone: it holds nothing) */
        return now.vocabulary;
    }
    lab_text_free(&rules);
    if (known->vocabulary && !strcmp(now.path, lab_or_none(known->path)) && !strcmp(now.rules, lab_or_none(known->rules)) &&
        now.size == known->size && now.changed == known->changed) {
        lab_known_text_free(&now);
        k->text = *known;
        return known->vocabulary;
    }
    read_characters(k, path, &now);
    lab_known_text_free(known);
    *known = k->text = now; /* (known holds them, and the checker has them while it is there) */
    return now.vocabulary;
}

/* The size of the vocabulary that the command names; -1: it is known only on the server; 0: there is none, and that is
 * said. */
static int64_t vocabulary_of(checker *k, lab_known_text *known) {
    const lab_command *c = &k->command;
    size_t bpe = lab_command_find(c, "--bpe"), at = lab_command_find(c, "--vocab") + 1;
    const char *name = at < c->count ? c->args[at] : "";
    char *path = lab_platform_resolve(name, k->wish->folder);
    SDL_PathInfo info;
    int is_here;
    int64_t count;
    is_here = path && SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE;
    if (!is_here) free(path);
    if (!is_here && !k->wish->is_local && !lab_name_problem(name, NULL))
        return bpe + 1 < c->count ? number_of(c->args[bpe + 1]) : -1; /* (a dataset of the server) */
    if (!is_here) {
        lab_say(&k->out->error, "There is no file %s", name);
        k->out->part = c->parts[at];
        return 0;
    }
    count = bpe + 1 < c->count ? number_of(c->args[bpe + 1]) : characters_of(k, path, &info, known);
    free(path);
    if (!count && bpe + 1 >= c->count) put_error(k, c->parts[at]);
    return count;
}

/* The outputs of a text model are its vocabulary. 0 = these are not, and that is said. */
static int has_right_outputs(checker *k, int64_t count, int is_bpe) {
    lab_checked *out = k->out;
    size_t at = output_of(&k->command);
    if (number_of(k->command.args[at]) == count) return 1;
    out->part = k->command.parts[at];
    out->outputs = count;
    lab_say(&out->error, "The %s has %" PRId64 " %s: the outputs must be as many, %" PRId64,
            is_bpe ? "tokenizer" : "vocabulary", count, is_bpe ? "tokens" : "characters", count);
    return 0;
}

/* The library asked for the text: have one stand in for it, with as many characters as the vocabulary has. 1 = the
 * command is right with it. (A model that draws has a vocabulary, but no outputs for it.) */
static int is_right_with_text(checker *k, lab_known_text *known) {
    const lab_command *c = &k->command;
    int draws = lab_command_find(c, "--diffusion") < c->count, is_bpe = lab_command_find(c, "--bpe") < c->count;
    int64_t count;
    k->text.has_newline = 1; /* (as a tokenizer's end of a text, and most texts of a server) */
    k->text.is_items = lab_command_find(c, "--items") < c->count;
    count = vocabulary_of(k, known);
    if (!count) return 0;
    if (count < 0 && draws) k->is_guess = 1;
    if (count < 0) count = draws ? 96 : number_of(c->args[output_of(c)]);
    if (!draws && !has_right_outputs(k, count, is_bpe)) return 0;
    if (count > MOST_CHARACTERS) { /* the model is checked with as many outputs as the text that stands in has */
        size_t at = output_of(c);
        char *fewer = NULL;
        if (!draws && at < c->count) {
            if (lab_say(&fewer, "%d%s", STAND_IN, c->args[at] + strspn(c->args[at], "0123456789"))) {
                lab_say(&k->out->error, "Out of memory");
                return 0;
            }
            lab_command_replace(&k->command, at, fewer);
            free(fewer);
        }
        k->is_too_many = 1;
        count = STAND_IN;
    }
    if (write_text(k, (int)count)) return 0; /* (at most MOST_CHARACTERS) */
    drop(k, "--bpe");
    if (is_bpe) { /* (round 6a: the rules of a BPE go with it; the whole command was checked with them above) */
        static const char *const rules[] = {"--digits", "--max-repeat", "--symbols-apart", "--no-symbols-apart",
                                            "--required", "--require"};
        size_t r;
        for (r = 0; r < sizeof rules / sizeof *rules; r++) drop(k, rules[r]);
    }
    drop(k, "--items");
    drop(k, "--no-items");
    if (k->text.is_items) lab_command_add(&k->command, "--items", LAB_PART_NONE);
    else lab_command_add(&k->command, "--no-items", LAB_PART_NONE);
    if (is_right(k, &k->command)) return 1;
    refuse(k);
    return 0;
}

/* ------------------------------------------------------------- the count */

/* a run of layers that are written the same */
typedef struct run {
    size_t first, count;
} run;

typedef struct shortened {
    const run *runs;
    size_t count, twice; /* of this one two stay, and of the others one */
} shortened;

static int keep_short(const lab_command *c, size_t i, void *user) {
    const shortened *s = user;
    size_t r;
    (void)c;
    for (r = 0; r < s->count; r++)
        if (i >= s->runs[r].first && i < s->runs[r].first + s->runs[r].count)
            return i - s->runs[r].first < (r == s->twice ? 2u : 1u);
    return 1;
}

static int is_layer(const lab_command *c, size_t i) {
    return c->parts[i] >= 0 && c->parts[i] < LAB_PART_OPTION && c->args[i][0] >= '0' && c->args[i][0] <= '9';
}

/* The layers that repeat; *runs to free. (With a layer that changes the size of an image, a layer less is not only
 * that: then there are none.) */
static size_t find_runs(const lab_command *c, run **runs) {
    size_t i, end, n = 0;
    *runs = calloc(c->count + 1, sizeof **runs);
    for (i = 0; i < c->count; i++)
        if (strstr(c->args[i], ":conv") || strstr(c->args[i], ":pool")) return 0;
    for (i = 0; *runs && i < c->count; i = end) {
        for (end = i + 1; end < c->count && !strcmp(c->args[i], c->args[end]); end++) {
        }
        if (end == i + 1 || !is_layer(c, i)) continue;
        (*runs)[n].first = i;
        (*runs)[n++].count = end - i;
    }
    return n;
}

/* The parameters of the model without most of the layers that repeat; -1: there is no memory for it here; -2: it cannot
 * be made. */
static long long count_short(checker *k, const run *runs, size_t count, size_t twice, nmz_net **net) {
    shortened s = {0};
    lab_command c = {0};
    nmz_status status;
    s.runs = runs;
    s.count = count;
    s.twice = twice;
    lab_command_copy(&c, &k->command, keep_short, &s);
    status = c.is_broken ? NMZ_ERR_NOMEM : make(k, &c, k->most_for_short, net);
    lab_command_free(&c);
    if (status != NMZ_OK) return status == NMZ_ERR_NOMEM ? -1 : -2;
    return (long long)nmz_net_param_count(*net);
}

static int take_settings(checker *k, const nmz_net *net) {
    if (!lab_structure_settings(net, &k->out->settings, &k->out->setting_count)) return 0;
    lab_say(&k->out->error, "Out of memory");
    return -1;
}

/* It is too large to make it here. 1 = it is valid; whether it was counted, *out says. */
static int count_large(checker *k) {
    lab_checked *out = k->out;
    run *runs;
    size_t count = find_runs(&k->command, &runs), i;
    nmz_net *net = NULL;
    long long all = count_short(k, runs, count, count, &net), one, total = all;
    int is_valid = all != -2;
    if (all >= 0) is_valid = !take_settings(k, net);
    else if (!is_valid) refuse(k);
    nmz_net_free(net);
    for (i = 0; i < count && total >= 0; i++) {
        net = NULL;
        one = count_short(k, runs, count, i, &net);
        nmz_net_free(net);
        total = one < 0 ? -1 : total + (long long)(runs[i].count - 1) * (one - all);
    }
    free(runs);
    if (total < 0) snprintf(out->uncounted, sizeof out->uncounted, "Too large to be counted on this computer");
    out->params = total < 0 ? -1 : total;
    return is_valid;
}

/* The command is right: make the model, for what can be told only then. 1 = it is valid. */
static int count_all(checker *k) {
    lab_checked *out = k->out;
    nmz_net *net;
    nmz_status s = make(k, &k->command, k->most, &net);
    int is_valid = s == NMZ_OK;
    if (s == NMZ_ERR_NOMEM && k->needs) out->weights = (long long)k->needs;
    if (s == NMZ_ERR_NOMEM) return count_large(k);
    if (!is_valid) refuse(k);
    if (is_valid) {
        size_t training;
        out->params = (long long)nmz_net_param_count(net);
        out->weights = (long long)nmz_net_host_bytes(net);
        out->batch = nmz_net_train_config(net)->batch_size;
        training = nmz_net_train_memory(net, out->batch, 0);
        out->training = training == (size_t)-1 ? -1 : (long long)training;
        is_valid = !take_settings(k, net);
    }
    nmz_net_free(net);
    return is_valid;
}

/* ------------------------------------------------------------- the check */

/* A tokenizer that is a file: the library reads it here; one of the server's is known only there, and then a text
 * stands in for it. (What does not go with it, the library says before it reads any.) */
static void prepare_tokenizer(checker *k) {
    lab_command *c = &k->command;
    size_t at = lab_command_find(c, "--tokenizer");
    char *path;
    if (at + 1 >= c->count) return;
    if (k->wish->is_local) {
        path = lab_platform_resolve(c->args[at + 1], k->wish->folder);
        if (path) lab_command_replace(c, at + 1, path);
        else c->is_broken = 1;
        free(path);
    } else if (lab_command_find(c, "--vocab") == c->count && lab_command_find(c, "--bpe") == c->count) {
        lab_command_replace(c, at, "--vocab");
        lab_command_replace(c, at + 1, "tokenizer"); /* (as a dataset of the server) */
    }
}

static int is_taken(const lab_wish *w) {
    char *path = NULL;
    int is;
    if (!w->is_local || !w->name || !w->name[0]) return 0;
    if (lab_say(&path, "%s/%s.nmz", lab_or_none(w->folder), w->name)) return 0;
    is = SDL_GetPathInfo(path, NULL);
    free(path);
    return is;
}

void lab_check_run(const lab_wish *w, lab_known_text *known, lab_checked *out) {
    checker *k = calloc(1, sizeof *k);
    memset(out, 0, sizeof *out);
    out->part = LAB_PART_NONE;
    out->params = out->weights = out->training = -1;
    out->is_taken = is_taken(w);
    lab_say(&out->error, "Out of memory");
    if (!k) return;
    k->wish = w;
    k->out = out;
    k->most = (size_t)lab_config_lab_number("check_memory_mb", MOST_MEMORY_MB) << 20;
    k->most_for_short = (size_t)lab_config_lab_number("check_short_memory_mb", MOST_FOR_SHORT_MB) << 20;
    lab_command_copy(&k->command, &w->command, NULL, NULL);
    prepare_tokenizer(k);
    if (!k->command.is_broken) {
        lab_library_lock();
        if (!is_right(k, &k->command)) refuse(k);
        else if (!k->asked || is_right_with_text(k, known)) out->is_valid = count_all(k);
        lab_library_unlock();
    }
    if (out->is_valid) {
        free(out->error);
        out->error = NULL;
    }
    if (out->is_valid && k->is_too_many) {
        out->params = out->weights = out->training = -1;
        snprintf(out->uncounted, sizeof out->uncounted, "A vocabulary of more than %d tokens is not counted here",
                 MOST_CHARACTERS);
    }
    if (out->is_valid && k->is_guess) {
        out->params = out->weights = out->training = -1;
        snprintf(out->uncounted, sizeof out->uncounted, "%s",
                 "Only the server knows how large the vocabulary is, and so the model");
    }
    if (k->is_written) SDL_RemovePath(k->stands_in);
    free(k->stands_in);
    lab_command_free(&k->command);
    free(k->error);
    free(k);
}

void lab_known_text_free(lab_known_text *k) {
    lab_let_go(k->path);
    lab_let_go(k->rules);
    memset(k, 0, sizeof *k);
}

void lab_checked_free(lab_checked *c) {
    free(c->error);
    lab_facts_free(c->settings, c->setting_count);
    c->error = NULL;
    c->settings = NULL;
    c->setting_count = 0;
}
