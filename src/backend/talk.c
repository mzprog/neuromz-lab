/* talk.c — a chat with a model, as the neuromz program's `chat`: on this computer or by a server.
 *
 * With each line of the user the model gets all of the conversation that it can see at once, every turn written as it
 * was trained on them, and goes on with it. A session keeps what it has read, so only what is new is read. */
#include "library.h"
#include "loader.h"
#include "runner.h"
#include "sending.h"
#include "structure.h"
#include "trainer.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define USUAL_TOP_K 40

typedef struct turn {
    char *user, *agent;
} turn;

typedef struct talk {
    const lab_config *c;
    const lab_running *r;
    const lab_talker *with;
    lab_ask ask;
    nmz_net *net; /* of a server's model its structure */
    const char *user, *agent; /* what a turn's lines begin with */
    nmz_gen_opts g;
    int context;  /* what the model sees at once; 0: there is no end to it */
    unsigned long long seed;
    int lines;    /* that were read: each one has a seed of its own */
    turn *turns;
    size_t count, room;
    nmz_gen_session *here;
    lab_server *v; /* NULL: here */
    char there[40]; /* a server's session */
    /* the answer that is written now */
    lab_text answer, blanks; /* the blanks at its end so far: they count only when more follows */
    int is_over;
} talk;

static int tell(talk *t, lab_talk what, const char *text, size_t n) {
    if (t->with->tell(what, text, n, t->with->user)) t->is_over = 1;
    return t->is_over;
}

static void say(talk *t, lab_talk what, const char *text) { tell(t, what, text, strlen(text)); }

/* ----------------------------------------------------------- the answer */

static void on_answer(talk *t, const char *s, size_t n) {
    size_t i, from = t->answer.n;
    for (i = 0; i < n; i++) {
        int is_blank = s[i] == ' ' || s[i] == '\n' || s[i] == '\r';
        if (!t->answer.n && !t->blanks.n && (s[i] == ' ' || s[i] == '\n')) continue;
        if (is_blank) {
            lab_text_add(&t->blanks, s + i, 1);
            continue;
        }
        if (t->blanks.n) lab_text_add(&t->answer, t->blanks.s, t->blanks.n);
        t->blanks.n = 0;
        lab_text_add(&t->answer, s + i, 1);
    }
    if (t->answer.n > from) tell(t, LAB_TALK_PIECE, t->answer.s + from, t->answer.n - from);
}

static int on_text(void *user, const char *s, size_t n) {
    talk *t = user;
    on_answer(t, s, n);
    return t->is_over || t->answer.is_broken;
}

static int on_bytes(void *user, const void *p, size_t n) { return on_text(user, p, n); }

static int on_step(void *user) {
    lab_library_yield();
    return ((talk *)user)->is_over;
}

/* 0 = it is written; -1 = why says why not */
static int answer_here(talk *t, char *why, size_t n) {
    char *out = NULL;
    int failed;
    t->g.on_text = on_text;
    t->g.on_step = on_step;
    t->g.user = t;
    lab_library_lock();
    failed = lab_choose_device(t->c, t->ask.o.device, t->ask.o.gpu_driver, t->ask.o.cpu_kernels) ||
             nmz_gen_session_generate(t->here, &t->g, &out, NULL) != NMZ_OK;
    if (failed) snprintf(why, n, "%s", nmz_last_error());
    nmz_backend_select_thread(NULL);
    lab_library_unlock();
    free(out);
    return failed ? -1 : 0;
}

static int answer_there(talk *t, char *why, size_t n) {
    const nmz_gen_opts *g = &t->g;
    lab_request r;
    nmzp_val *head = NULL;
    nmzp_error e;
    int failed;
    memset(&e, 0, sizeof e);
    lab_request_begin(&r, "chat.turn", t->v->project);
    nmzp_mw_kstr(&r.w, "session", t->there);
    if (nmzp_utf8_valid(g->prime, strlen(g->prime))) nmzp_mw_kstr(&r.w, "prime", g->prime);
    else nmzp_mw_kbin(&r.w, "prime", g->prime, strlen(g->prime)); /* (a model of bytes may write half a one) */
    nmzp_mw_kint(&r.w, "length", g->length);
    nmzp_mw_kfloat(&r.w, "temperature", (double)g->temperature);
    nmzp_mw_kint(&r.w, "top_k", g->top_k);
    nmzp_mw_kint(&r.w, "seed", (long long)g->seed);
    if (g->context > 0) nmzp_mw_kint(&r.w, "context", g->context);
    nmzp_mw_key(&r.w, "stop");
    nmzp_mw_arr(&r.w);
    nmzp_mw_str(&r.w, t->user);
    nmzp_mw_end_arr(&r.w);
    failed = lab_request_download(t->v, &r, &head, on_bytes, t, &e);
    nmzp_val_free(head);
    if (failed) lab_error_text(&e, why, n);
    return failed;
}

/* ------------------------------------------------------ the conversation */

static void add_turn(const talk *t, lab_text *p, const turn *u) {
    size_t n = strlen(u->agent);
    int ends = (n && u->agent[n - 1] == '\n') || t->user[0] == '\n';
    lab_text_say(p, "%s%s\n", t->user, u->user);
    lab_text_say(p, "%s%s%s", t->agent, u->agent, ends ? "" : "\n");
}

/* the turns from this one on, and the new line */
static void write_prompt(const talk *t, size_t from, const char *line, lab_text *p) {
    lab_text_free(p);
    for (; from < t->count; from++) add_turn(t, p, &t->turns[from]);
    lab_text_say(p, "%s%s\n%s", t->user, line, t->agent);
}

/* its length as the model counts: tokens, or characters */
static long long count_units(const talk *t, const lab_text *p) {
    const nmz_bpe *b = nmz_net_tokenizer(t->net);
    int *ids = NULL;
    size_t n = 0, i;
    if (b) {
        if (nmz_bpe_encode(b, lab_text_of(p), p->n, 1, &ids, &n) != NMZ_OK) return -1;
        free(ids);
        return (long long)n;
    }
    for (i = 0; i < p->n; i++) n += ((unsigned char)p->s[i] & 0xC0) != 0x80;
    return (long long)n;
}

static void forget(talk *t, size_t count) {
    size_t i;
    for (i = 0; i < count; i++) {
        free(t->turns[i].user);
        free(t->turns[i].agent);
    }
    t->count -= count;
    if (t->count) memmove(t->turns, t->turns + count, t->count * sizeof *t->turns);
}

/* Keep a turn that went well. 0 = ok */
static int keep(talk *t, const char *line) {
    turn u;
    if (t->count == t->room) {
        size_t room = t->room ? 2 * t->room : 8;
        turn *more = realloc(t->turns, room * sizeof *more);
        if (!more) return -1;
        t->turns = more;
        t->room = room;
    }
    u.user = SDL_strdup(line);
    u.agent = SDL_strdup(lab_text_of(&t->answer));
    if (!u.user || !u.agent) {
        SDL_free(u.user);
        SDL_free(u.agent);
        return -1;
    }
    t->turns[t->count++] = u;
    return 0;
}

/* The newest turns that leave room for the answer: a third of what the model sees, at most. Returns the first one. */
static size_t fit(const talk *t, const char *line, lab_text *p) {
    int space = t->g.length < t->context / 3 ? t->g.length : t->context / 3;
    size_t from = 0;
    for (;; from++) {
        long long n;
        write_prompt(t, from, line, p);
        n = count_units(t, p);
        if (t->context <= 0 || n < 0 || n + space <= t->context || from == t->count) return from;
    }
}

static void answer(talk *t, const char *line) {
    lab_text prompt = {0};
    char why[1200];
    size_t from = fit(t, line, &prompt);
    int failed = 0;
    if (from) {
        snprintf(why, sizeof why, "The oldest %s no longer fit%s what the model sees at once, and %s left out",
                 from == 1 ? "turn" : "turns", from == 1 ? "s" : "", from == 1 ? "is" : "are");
        say(t, LAB_TALK_NOTE, why);
    }
    if (prompt.is_broken) {
        snprintf(why, sizeof why, "Out of memory");
        failed = 1;
    } else if (t->context > 0 && count_units(t, &prompt) >= t->context) {
        snprintf(why, sizeof why, "This line alone is longer than what the model sees at once (%d %s)", t->context,
                 nmz_net_tokenizer(t->net) ? "tokens" : "characters");
        failed = 1;
    } else {
        t->g.prime = lab_text_of(&prompt);
        t->g.seed = t->seed + (unsigned long long)(t->lines - 1);
        if (t->context > 0) t->g.context = t->context;
        lab_text_free(&t->answer);
        lab_text_free(&t->blanks);
        failed = t->v ? answer_there(t, why, sizeof why) : answer_here(t, why, sizeof why);
        if (!failed) {
            snprintf(why, sizeof why, "Out of memory");
            failed = t->answer.is_broken || t->blanks.is_broken || keep(t, line);
        }
        if (!failed) forget(t, from);
    }
    lab_text_free(&prompt);
    if (t->is_over) return;
    say(t, failed ? LAB_TALK_REFUSED : LAB_TALK_DONE, failed ? why : "");
}

static void hold(talk *t) {
    char *line;
    while (!t->is_over && (line = t->with->next(t->with->user)) != NULL) {
        t->lines++;
        if (!strcmp(line, "/quit") || !strcmp(line, "/exit")) t->is_over = 1;
        else if (!strcmp(line, "/reset")) {
            forget(t, t->count);
            say(t, LAB_TALK_NOTE, "A new conversation");
        } else {
            say(t, LAB_TALK_LINE, line);
            answer(t, line);
        }
        free(line);
    }
}

/* --------------------------------------------------------- its beginning */

/* the model's structure, which has its prefixes and its tokenizer */
static int read_there(talk *t, nmzp_error *e) {
    lab_request r;
    nmzp_val *head = NULL, *a = NULL;
    nmzp_buf file;
    char why[600];
    int failed;
    if (lab_server_can(t->v, "chat", e) || lab_server_can(t->v, "model-structure", e)) return -1;
    nmzp_buf_init(&file);
    lab_request_begin(&r, "models.download", t->v->project);
    nmzp_mw_kstr(&r.w, "name", t->r->base.model);
    nmzp_mw_kbool(&r.w, "parameters", 0);
    failed = lab_request_download(t->v, &r, &head, nmzp_write_to_buf, &file, e);
    nmzp_val_free(head);
    if (!failed) {
        lab_library_lock();
        if (lab_structure_open(file.data, file.len, &t->net, why, sizeof why)) failed = lab_refuse(e, why);
        lab_library_unlock();
    }
    nmzp_buf_free(&file);
    if (failed) return -1;
    lab_request_begin(&r, "chat.open", t->v->project);
    nmzp_mw_kstr(&r.w, "name", t->r->base.model);
    lab_put_device(&r.w, t->v, t->c, &t->ask.o);
    t->v->client.timeout_ms = LAB_WORK_ANSWER_MS;
    if (lab_request_send(t->v, &r, &a, e)) return -1;
    lab_get_text(a, "session", t->there, sizeof t->there);
    nmzp_val_free(a);
    return t->there[0] ? 0 : lab_refuse(e, "The server began no chat");
}

static int read_here(talk *t, int *part, char *err, size_t errn) {
    const lab_training *b = &t->r->base;
    char path[1200];
    int failed;
    lab_trainer_find(b->folder, b->model, path, sizeof path);
    *part = LAB_PART_MODEL;
    lab_library_lock();
    failed = nmz_net_load(&t->net, path) != NMZ_OK || nmz_gen_session_new(t->net, &t->here) != NMZ_OK;
    if (failed) snprintf(err, errn, "%s", nmz_last_error());
    lab_library_unlock();
    if (!failed) *part = LAB_PART_NONE;
    return failed;
}

static int open_talk(talk *t, int *part, char *err, size_t errn) {
    nmzp_error e;
    int failed;
    memset(&e, 0, sizeof e);
    if (t->v) {
        failed = read_there(t, &e);
        if (failed) lab_error_text(&e, err, errn);
    } else failed = read_here(t, part, err, errn);
    if (failed) return -1;
    t->user = nmz_net_chat_user(t->net);
    t->agent = nmz_net_chat_agent(t->net);
    if (!t->user || !t->agent) {
        snprintf(err, errn, "This model does not know how a chat's turns begin");
        return -1;
    }
    t->g = nmz_net_gen_opts(t->net);
    t->g.top_k = t->ask.has_top_k ? t->ask.top_k : USUAL_TOP_K;
    if (t->ask.length) t->g.length = t->ask.length;
    if (t->ask.temperature > 0) t->g.temperature = (float)t->ask.temperature;
    t->g.stops = &t->user;
    t->g.n_stops = 1;
    t->g.stop_at_end = 1;
    t->context = nmz_net_context_length(t->net);
    t->seed = t->ask.o.has_seed ? t->ask.o.seed : 1;
    return 0;
}

static void greet(talk *t) {
    char text[1300], context[80] = "";
    if (t->context > 0)
        snprintf(context, sizeof context, "it sees %d %s at once, ", t->context,
                 nmz_net_tokenizer(t->net) ? "tokens" : "characters");
    snprintf(text, sizeof text, "Chat with %.1000s (%stemperature %g, top-k %d)", t->r->base.model, context,
             (double)t->g.temperature, t->g.top_k);
    say(t, LAB_TALK_OPEN, text);
}

static void close_talk(talk *t) {
    forget(t, t->count);
    free(t->turns);
    lab_text_free(&t->answer);
    lab_text_free(&t->blanks);
    if (t->v && t->there[0] && t->v->client.connected) {
        lab_request r;
        nmzp_error e;
        t->v->client.timeout_ms = 1000; /* (it ends with the connection anyway) */
        lab_request_begin(&r, "chat.close", t->v->project);
        nmzp_mw_kstr(&r.w, "session", t->there);
        lab_request_send(t->v, &r, NULL, &e);
    }
    if (t->v) lab_server_close(t->v);
    free(t->v);
    lab_library_lock();
    nmz_gen_session_free(t->here);
    nmz_net_free(t->net);
    lab_library_unlock();
}

int lab_talk_run(const lab_config *c, const lab_running *r, const lab_talker *with, int *part, char *err, size_t errn) {
    talk t = {0};
    lab_startable checked;
    int failed;
    t.c = c;
    t.r = r;
    t.with = with;
    *part = LAB_PART_NONE;
    failed = lab_ask_read(&t.ask, r, &checked);
    if (failed) {
        snprintf(err, errn, "%s", checked.error);
        *part = checked.part;
    }
    if (!failed && !r->base.is_local) {
        t.v = malloc(sizeof *t.v);
        failed = !t.v;
        if (t.v) lab_server_init(t.v, c);
        else snprintf(err, errn, "Out of memory");
    }
    if (!failed) failed = open_talk(&t, part, err, errn);
    if (!failed) {
        greet(&t);
        hold(&t);
    }
    close_talk(&t);
    lab_ask_free(&t.ask);
    return failed ? -1 : 0;
}
