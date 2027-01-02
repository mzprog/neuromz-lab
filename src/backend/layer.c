/* layer.c — the neuromz program's commands, run by its command layer: each in a context of its own, as one run of the
 * program with that command line. */
#include "layer.h"

#include "backend.h"
#include "guard.h"
#include "server.h"

#include <SDL3/SDL.h>
#include <nmzp.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* how often a stop flag is looked at while a command runs */
#define STOP_LOOK_MS 50

/* It asks the layer to stop while the flag is set (the layer clears its own when stoppable work begins). */
typedef struct watcher {
    nmzc_ctx *ctx;
    const volatile sig_atomic_t *flag;
    SDL_AtomicInt done;
} watcher;

static int watch_stop(void *data) {
    watcher *w = data;
    while (!SDL_GetAtomicInt(&w->done)) {
        if (*w->flag) nmzc_request_stop(w->ctx); /* (safe from any thread) */
        SDL_Delay(STOP_LOOK_MS);
    }
    return 0;
}

typedef struct running {
    const lab_login *login;
    const lab_layer_calls *calls;
    lab_layer_ran *out;
    lab_text detach_message; /* what the layer writes when it lets the job go, whole (Lab says so in its own words, with
                              * the server that the message names) */
    lab_text work_step;      /* (round 6a: keeps_work_step) the last result that was no load's or save's */
} running;

static void on_write(void *user, int stream, const char *text, size_t n) {
    running *r = user;
    if (r->detach_message.n && n == r->detach_message.n && !memcmp(text, r->detach_message.s, n)) {
        static const char on[] = " goes on on "; /* ("(detached: job J goes on on server HOST:PORT; ...)") */
        const char *where = strstr(r->detach_message.s, on);
        r->out->detached = 1;
        r->out->where.n = 0;
        if (where) lab_text_add(&r->out->where, where + strlen(on), strcspn(where + strlen(on), ";\n"));
        return;
    }
    if (stream == NMZC_OUT) lab_text_add(&r->out->out, text, n);
    else if (stream == NMZC_ERR) lab_text_add(&r->out->err, text, n);
    else return; /* (NEUROMZ_TIMING's lines) */
    if (r->calls && r->calls->text) r->calls->text(r->calls->user, stream, text, n);
}

static void on_event(void *user, const nmzc_event *ev) {
    running *r = user;
    if (ev->kind == NMZC_EVENT_PROGRESS && ev->progress->what == NMZC_PROGRESS_BYTES &&
        ev->progress->transfer == NMZC_TRANSFER_SENDING && ev->progress->file)
        r->out->sending.n = 0, lab_text_say(&r->out->sending, "%s", ev->progress->file);
    if (ev->kind == NMZC_EVENT_PROGRESS && r->calls && r->calls->progress)
        r->calls->progress(ev->progress, r->calls->user);
    if (ev->kind == NMZC_EVENT_TURN && r->calls && r->calls->turn)
        r->calls->turn(ev->on ? 1 : ev->stop ? -1 : 0, r->calls->user);
    if (ev->kind == NMZC_EVENT_STOPPABLE && ev->stop == NMZC_STOP_DETACH && ev->on && ev->message)
        r->detach_message.n = 0, lab_text_say(&r->detach_message, "%s", ev->message);
    if (ev->kind == NMZC_EVENT_STEP && ev->step_json && r->calls && r->calls->keeps_work_step) {
        json *step = json_read_repeats(ev->step_json);
        const char *name = json_text(json_get(step, "step"));
        if (step && strcmp(name, "save") && strcmp(name, "load"))
            r->work_step.n = 0, lab_text_say(&r->work_step, "%s", ev->step_json);
        json_free(step);
    }
    if (ev->kind == NMZC_EVENT_JOB && ev->job) snprintf(r->out->followed, sizeof r->out->followed, "%s", ev->job);
    if (ev->kind == NMZC_EVENT_JOB && r->calls && r->calls->job)
        r->calls->job(ev->job, ev->state, ev->waiting, r->calls->user);
}

static int on_stop(void *user) {
    running *r = user;
    return r->calls && r->calls->stop && r->calls->stop(r->calls->user);
}

static char *on_line(void *user) {
    running *r = user;
    return r->calls && r->calls->read_line ? r->calls->read_line(r->calls->user) : NULL;
}

static int on_secret(void *user, const char *prompt, char *out, size_t n) {
    running *r = user;
    (void)prompt;
    if (!r->calls || !r->calls->secret || strlen(r->calls->secret) >= n) return -1;
    snprintf(out, n, "%s", r->calls->secret);
    return 0;
}

/* the same of any length, as the layer asks for it when it can (round 5c: only into its 512 bytes); NULL: none */
static char *on_password(void *user, const char *prompt) {
    running *r = user;
    char *out = NULL;
    (void)prompt;
    if (!r->calls || !r->calls->secret) return NULL;
    return lab_copy_text(&out, r->calls->secret) ? out : NULL; /* (the layer wipes and frees it) */
}

static const char *on_getenv(void *user, const char *name) {
    running *r = user;
    if (r->login->config && !strcmp(name, "NEUROMZ_CLIENT_CONFIG")) return r->login->config;
    return SDL_getenv(name); /* (Lab's environment, as config.c reads it: not the C runtime's, which SDL does not change) */
}

lab_guard_fn lab_guard;

static int on_connect(void *user, const char *host, int port) {
    running *r = user;
    if (lab_guard) /* (the tests': it ends the program when it refuses) */
        lab_guard(r->login->config ? r->login->config : SDL_getenv("NEUROMZ_CLIENT_CONFIG"), SDL_getenv("HOME"), host,
                  port);
    return 0;
}

/* ------------------------------------------------------------- a reader */

struct lab_reader {
    nmzc_ctx *ctx;
    int has_config;
    char *config; /* (whole: it was cut at 1099 bytes) */
};

static const char *reader_getenv(void *user, const char *name) {
    const lab_reader *r = user;
    if (r->has_config && !strcmp(name, "NEUROMZ_CLIENT_CONFIG")) return r->config;
    return SDL_getenv(name);
}

static void reader_write(void *user, int stream, const char *text, size_t n) {
    (void)user, (void)stream, (void)text, (void)n;
}

static int reader_secret(void *user, const char *prompt, char *out, size_t n) {
    (void)user, (void)prompt, (void)out, (void)n;
    return -1; /* (Lab asks in a dialog of its own, and gives the layer what was typed) */
}

static int reader_connect(void *user, const char *host, int port) {
    const lab_reader *r = user;
    if (lab_guard) lab_guard(r->has_config ? r->config : SDL_getenv("NEUROMZ_CLIENT_CONFIG"), SDL_getenv("HOME"), host, port);
    return 0;
}

lab_reader *lab_reader_open(const char *config) {
    lab_reader *r = calloc(1, sizeof *r);
    nmzc_callbacks cb;
    nmzc_options o;
    if (!r) return NULL;
    if (config) {
        r->has_config = 1;
        if (!lab_copy_text(&r->config, config)) {
            free(r);
            return NULL;
        }
    }
    if (lab_guard) lab_guard(r->has_config ? r->config : SDL_getenv("NEUROMZ_CLIENT_CONFIG"), SDL_getenv("HOME"), NULL, 0);
    memset(&cb, 0, sizeof cb);
    cb.user = r;
    cb.write = reader_write;
    cb.read_secret = reader_secret;
    cb.getenv = reader_getenv;
    cb.connect = reader_connect;
    memset(&o, 0, sizeof o);
    o.program = "neuromz-lab";
    o.program_version = LAB_VERSION;
    o.no_run_object = 1; /* (it lives as long as a profile is used) */
    o.reply_timeout_ms = LAB_TIMEOUT_S * 1000; /* (Lab's default; client.conf's reply_timeout_ms, as for the program) */
    r->ctx = nmzc_create(&cb, &o);
    if (r->ctx) return r;
    free(r->config);
    free(r);
    return NULL;
}

nmzc_ctx *lab_reader_ctx(const lab_reader *r) { return r->ctx; }

void lab_reader_close(lab_reader *r) {
    if (!r) return;
    nmzc_destroy(r->ctx);
    free(r->config);
    free(r);
}

/* the first line of the messages that is an error, without "error: " */
static void first_error(const lab_text *err, lab_text *out) {
    const char *at = lab_text_of(err), *line = strstr(at, "error: ");
    if (!line) line = at;
    else line += strlen("error: ");
    lab_text_add(out, line, strcspn(line, "\n"));
}

/* No server was reached: Lab says so as its own connection does ("cannot connect to HOST:PORT: why"), without the
 * program's "server HOST:PORT (profile P):" before it (round 5c left the port out, too). */
static void unreached_words(lab_text *error) {
    static const char lead[] = "cannot connect to ";
    char *at = error->s ? strstr(error->s, lead) : NULL;
    if (!at) return;
    memmove(error->s, at, strlen(at) + 1);
    error->n = strlen(error->s);
}

static void take_failure(nmzc_ctx *ctx, lab_layer_ran *out) {
    nmzc_failure f;
    nmzc_failure_get(ctx, &f);
    out->reached = f.reached;
    out->code = f.code;
    out->retry_after_s = f.retry_after_s;
    out->error.n = 0;
    if (f.reached && lab_or_none(f.server_message)[0]) lab_text_say(&out->error, "%s", f.server_message); /* (whole) */
    else if (lab_or_none(f.message)[0]) lab_text_say(&out->error, "%s", f.message);
    else first_error(&out->err, &out->error);
    nmzc_failure_free(&f); /* (the caller's since round 5d) */
    if (!out->error.n) lab_text_say(&out->error, "The command failed (exit code %d)", out->rc);
    if (!f.reached) unreached_words(&out->error);
    /* (a refusal is as the server or the protocol wrote it, whole: that of a size that a server cannot read,
     * PROTOCOL.md §4.5, names the server by its HOST:PORT, which Lab left out before round 5c) */
}

int lab_layer_run_words(const lab_login *l, const char *project, const char *model, int argc, const char *const *argv,
                        const lab_layer_calls *calls, lab_layer_ran *out) {
    return lab_layer_run_saving(l, project, model, NULL, argc, argv, calls, out);
}

int lab_layer_run_saving(const lab_login *l, const char *project, const char *model, const char *save, int argc,
                         const char *const *argv, const lab_layer_calls *calls, lab_layer_ran *out) {
    running r;
    nmzc_callbacks cb;
    nmzc_options o;
    nmzc_ctx *ctx;
    watcher w;
    SDL_Thread *looking = NULL;
    char **words;
    int n = 0, i, shell = 0;
    memset(out, 0, sizeof *out);
    memset(&r, 0, sizeof r);
    r.login = l;
    r.calls = calls;
    r.out = out;
    memset(&cb, 0, sizeof cb);
    cb.user = &r;
    cb.write = on_write;
    cb.event = on_event;
    cb.stop = on_stop;
    cb.read_line = on_line;
    cb.read_secret = on_secret;
    cb.read_password = on_password;
    cb.getenv = on_getenv;
    cb.connect = on_connect;
    memset(&o, 0, sizeof o);
    o.program = "neuromz-lab";
    o.program_version = LAB_VERSION;
    o.progress = 1;
    o.stdin_terminal = calls && calls->interactive;
    o.stop_name = ""; /* ("Stopped ...": Lab has a button, and no Ctrl-C) */
    if (lab_guard) /* (the tests': before the layer reads the configuration) */
        lab_guard(l->config ? l->config : SDL_getenv("NEUROMZ_CLIENT_CONFIG"), SDL_getenv("HOME"), NULL, 0);
    words = calloc((size_t)argc + 10, sizeof *words);
    ctx = words ? nmzc_create(&cb, &o) : NULL;
    if (!ctx) {
        free(words);
        out->rc = 1;
        lab_text_say(&out->error, "There is no memory for it");
        return -1;
    }
    if (l->password && l->password[0]) nmzc_set_password(ctx, l->password);
    words[n++] = (char *)"neuromz";
    words[n++] = (char *)"--quiet"; /* (no "=> server HOST:PORT" line: Lab names its server in its own words) */
    if (l->profile && l->profile[0]) {
        words[n++] = (char *)"--profile";
        words[n++] = (char *)l->profile;
    }
    if (project && project[0]) {
        words[n++] = (char *)"--project";
        words[n++] = (char *)project;
    }
    if (model && model[0]) {
        words[n++] = (char *)"-m";
        words[n++] = (char *)model;
    }
    if (save) {
        words[n++] = (char *)"-o";
        words[n++] = (char *)save;
    }
    for (i = 0; i < argc; i++) words[n++] = (char *)argv[i];
    if (calls && calls->stop_flag) {
        w.ctx = ctx;
        w.flag = calls->stop_flag;
        SDL_SetAtomicInt(&w.done, 0);
        looking = SDL_CreateThread(watch_stop, "lab-stop", &w); /* (NULL: then the stop callback alone) */
    }
    out->rc = nmzc_start(ctx, n, words, &shell);
    if (looking) {
        SDL_SetAtomicInt(&w.done, 1);
        SDL_WaitThread(looking, NULL);
    }
    {
        char *result = nmzc_result(ctx); /* (the caller's since round 5d; NULL: no memory) */
        if (save && r.work_step.n && !r.work_step.is_broken) out->step = json_read_repeats(lab_text_of(&r.work_step));
        else if (result && result[0]) out->step = json_read_repeats(result);
        free(result);
    }
    if (out->rc) take_failure(ctx, out);
    nmzc_finish(ctx, out->rc);
    nmzc_destroy(ctx);
    free(words);
    lab_text_free(&r.detach_message);
    lab_text_free(&r.work_step);
    if (out->out.is_broken || out->err.is_broken) {
        out->rc = out->rc ? out->rc : 1;
        out->error.n = 0;
        lab_text_say(&out->error, "There is no memory for all that the command wrote");
    }
    return out->rc ? -1 : 0;
}

/* ------------------------------------------------ (round 6b) a session that stays */

struct lab_layer_session {
    running r;
    lab_layer_ran ran;   /* what its commands write (kept short: each command begins it anew) */
    lab_login login;
    char *profile, *password, *config, *project, *model; /* its own copies, whole */
    char **words;        /* nmzc_start's, valid until nmzc_finish */
    nmzc_ctx *ctx;
    watcher w;
    SDL_Thread *looking;
};

static int copy_or_null(char **out, const char *text) { return !text || lab_copy_text(out, text); }

void lab_layer_close(lab_layer_session *s) {
    if (!s) return;
    if (s->looking) {
        SDL_SetAtomicInt(&s->w.done, 1);
        SDL_WaitThread(s->looking, NULL);
    }
    if (s->ctx) {
        nmzc_finish(s->ctx, 0);
        nmzc_destroy(s->ctx);
    }
    free(s->words);
    lab_layer_ran_free(&s->ran);
    lab_text_free(&s->r.detach_message);
    lab_text_free(&s->r.work_step);
    free(s->profile);
    lab_wipe_free(s->password);
    free(s->config);
    free(s->project);
    free(s->model);
    free(s);
}

lab_layer_session *lab_layer_open(const lab_login *l, const char *project, const char *model,
                                  const lab_layer_calls *calls, lab_text *error) {
    lab_layer_session *s = calloc(1, sizeof *s);
    nmzc_callbacks cb;
    nmzc_options o;
    int n = 0, shell = 0, rc;
    if (!s || !copy_or_null(&s->profile, l->profile) || !copy_or_null(&s->password, l->password) ||
        !copy_or_null(&s->config, l->config) || !lab_copy_text(&s->project, lab_or_none(project)) ||
        !lab_copy_text(&s->model, lab_or_none(model)) || !(s->words = calloc(10, sizeof *s->words))) {
        lab_layer_close(s);
        lab_text_say(error, "There is no memory for it");
        return NULL;
    }
    s->login.profile = s->profile;
    s->login.password = s->password;
    s->login.config = s->config;
    s->r.login = &s->login;
    s->r.calls = calls;
    s->r.out = &s->ran;
    memset(&cb, 0, sizeof cb);
    cb.user = &s->r;
    cb.write = on_write;
    cb.event = on_event;
    cb.stop = on_stop;
    cb.read_line = on_line;
    cb.read_secret = on_secret;
    cb.read_password = on_password;
    cb.getenv = on_getenv;
    cb.connect = on_connect;
    memset(&o, 0, sizeof o);
    o.program = "neuromz-lab";
    o.program_version = LAB_VERSION;
    o.stop_name = "";
    o.no_run_object = 1; /* (it lives as long as the text is built) */
    if (lab_guard) lab_guard(s->config ? s->config : SDL_getenv("NEUROMZ_CLIENT_CONFIG"), SDL_getenv("HOME"), NULL, 0);
    if (!(s->ctx = nmzc_create(&cb, &o))) {
        lab_layer_close(s);
        lab_text_say(error, "There is no memory for it");
        return NULL;
    }
    if (s->password && s->password[0]) nmzc_set_password(s->ctx, s->password);
    s->words[n++] = (char *)"neuromz";
    s->words[n++] = (char *)"--quiet";
    if (s->profile && s->profile[0]) {
        s->words[n++] = (char *)"--profile";
        s->words[n++] = s->profile;
    }
    if (s->project[0]) {
        s->words[n++] = (char *)"--project";
        s->words[n++] = s->project;
    }
    if (s->model[0]) {
        s->words[n++] = (char *)"-m";
        s->words[n++] = s->model;
    }
    if (calls && calls->stop_flag) {
        s->w.ctx = s->ctx;
        s->w.flag = calls->stop_flag;
        SDL_SetAtomicInt(&s->w.done, 0);
        s->looking = SDL_CreateThread(watch_stop, "lab-stop", &s->w);
    }
    rc = nmzc_start(s->ctx, n, s->words, &shell); /* (no command: the model is loaded, or chosen on the server) */
    if (rc) {
        s->ran.rc = rc;
        take_failure(s->ctx, &s->ran);
        lab_text_say(error, "%s", lab_text_of(&s->ran.error));
        lab_layer_close(s);
        return NULL;
    }
    lab_layer_ran_free(&s->ran);
    return s;
}

nmzc_ctx *lab_layer_ctx(const lab_layer_session *s) { return s->ctx; }

int lab_layer_again(lab_layer_session *s, int argc, const char *const *argv, lab_text *error) {
    int rc;
    lab_layer_ran_free(&s->ran);
    rc = nmzc_run(s->ctx, argc, (char **)argv);
    if (rc) {
        s->ran.rc = rc;
        take_failure(s->ctx, &s->ran);
        lab_text_say(error, "%s", lab_text_of(&s->ran.error));
    }
    lab_layer_ran_free(&s->ran);
    return rc ? -1 : 0;
}

void lab_layer_failure(lab_layer_session *s, lab_text *error) {
    lab_layer_ran_free(&s->ran);
    s->ran.rc = 1;
    take_failure(s->ctx, &s->ran);
    lab_text_say(error, "%s", lab_text_of(&s->ran.error));
    lab_layer_ran_free(&s->ran);
}

int lab_layer_run(const lab_login *l, const char *project, const char *model, const char *word, const lab_command *c,
                  const lab_layer_calls *calls, lab_layer_ran *out) {
    const char **argv;
    size_t i;
    int failed;
    if (c->is_broken || !(argv = malloc((c->count + 1) * sizeof *argv))) {
        memset(out, 0, sizeof *out);
        out->rc = 1;
        lab_text_say(&out->error, "There is no memory for it");
        return -1;
    }
    argv[0] = word;
    for (i = 0; i < c->count; i++) argv[i + 1] = c->args[i];
    failed = lab_layer_run_words(l, project, model, (int)c->count + 1, argv, calls, out);
    free(argv);
    return failed;
}

int lab_layer_sent(const nmzc_progress *p, lab_sent *s) {
    const char *name;
    if (p->what != NMZC_PROGRESS_BYTES) return 0;
    memset(s, 0, sizeof *s);
    s->state = p->transfer == NMZC_TRANSFER_READING ? LAB_SENT_READING
               : p->done >= p->size && p->size ? LAB_SENT_ASKING : LAB_SENT_SENDING;
    name = p->file ? p->file : "";
    if (strrchr(name, '/')) name = strrchr(name, '/') + 1;
    if (strrchr(name, '\\')) name = strrchr(name, '\\') + 1;
    snprintf(s->file, sizeof s->file, "%s", name);
    s->k = s->count = 1;
    s->done = p->done;
    s->size = p->size;
    /* (round 6a) the layer's own time left; an older one's progress has none (its `left` -1): from the pace then */
    s->left_s = p->left >= 0 ? p->left
                : p->done > 0 && p->elapsed >= 1 && p->size > p->done
                    ? p->elapsed * (double)(p->size - p->done) / (double)p->done : -1;
    return 1;
}

int lab_layer_working(const nmzc_progress *p, lab_sent *s) {
    const char *text, *at;
    if (p->what != NMZC_PROGRESS_LINE && p->what != NMZC_PROGRESS_TEXT) return 0;
    text = p->what == NMZC_PROGRESS_LINE ? p->phase : p->text;
    memset(s, 0, sizeof *s);
    s->state = LAB_SENT_WORKING;
    snprintf(s->working, sizeof s->working, "%s", text ? text : "");
    s->fraction = p->what == NMZC_PROGRESS_LINE ? p->fraction : -1;
    s->left_s = p->what == NMZC_PROGRESS_LINE ? p->left : -1;
    /* a job's line says its part itself: "chunks 120/500  24%" */
    for (at = strchr(s->working, '%'); p->what == NMZC_PROGRESS_TEXT && at; at = strchr(at + 1, '%')) {
        const char *digits = at;
        while (digits > s->working && (SDL_isdigit((unsigned char)digits[-1]) || digits[-1] == '.')) digits--;
        if (digits < at) s->fraction = SDL_atof(digits) / 100;
    }
    return 1;
}

void lab_layer_ran_free(lab_layer_ran *r) {
    lab_text_free(&r->out);
    lab_text_free(&r->err);
    lab_text_free(&r->error);
    lab_text_free(&r->where);
    lab_text_free(&r->sending);
    json_free(r->step);
    memset(r, 0, sizeof *r);
}

const char *lab_layer_text(const lab_layer_ran *r, const char *key) { return json_text(json_get(r->step, key)); }

const char *lab_layer_job(const lab_layer_ran *r) {
    const json *j = json_get(r->step, "job");
    return json_get(j, "id") ? json_text(json_get(j, "id")) : json_text(j);
}
