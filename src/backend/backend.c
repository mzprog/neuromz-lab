/* backend.c — the thread that connects and checks, and the way of what it finds to the UI.
 *
 * The thread works on a status of its own. To show it, it leaves a copy in `next` and posts deliver() to the window's
 * loop, which takes the copy and calls the UI. What the UI asks for it leaves here too, and wakes the thread. The
 * mutex guards what both sides use. */
#include "backend.h"

#include "config.h"
#include "devices.h"
#include "platform.h"
#include "server.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define THIS_COMPUTER "this computer"
#define STOP_WAIT_MS 300 /* for the thread to end, before it is left to end by itself */
/* A login that was refused is refused again, and each time counts: a server locks out who fails too often (by
 * default 20 times in 10 minutes from one address, all its users with it). So those are tried less often. */
#define REFUSED_FACTOR 10
#define NEVER ((unsigned long long)-1)
#define LONGEST_WAIT_MS 3600000 /* at once: then it waits again */

struct lab_backend {
    nodis_window *win;
    int check_ms, job_ms;
    lab_status_fn fn;
    void *user;
    SDL_Thread *thread;

    SDL_Mutex *mutex; /* guards: */
    SDL_Condition *changed;  /* one of those that follow */
    int stop;                /* the thread shall end */
    int ended, alone;        /* the thread: it is at its end; it frees the backend itself */
    int asked;               /* to check now */
    int follow, look;        /* the jobs that run: look every job_ms, and now */
    char *create;            /* the project to create */
    int created;             /* that is over, */
    char create_error[1200]; /* and why it failed, or "" */
    lab_status *next;        /* the newest status, not delivered yet */

    /* the UI's: */
    lab_status *shown; /* the last one delivered */
    lab_done_fn create_fn;
    void *create_user;
};

unsigned long long lab_clock(void) { return SDL_GetTicks(); }

/* ----------------------------------------------------------------- status */

static void status_free(lab_status *s) {
    if (s) free(s->projects);
    free(s);
}

static lab_status *status_copy(const lab_status *s) {
    lab_status *c = malloc(sizeof *c);
    size_t bytes = s->project_count * sizeof *s->projects;
    if (!c) return NULL;
    *c = *s;
    c->projects = malloc(bytes ? bytes : 1);
    if (!c->projects) {
        free(c);
        return NULL;
    }
    if (bytes) memcpy(c->projects, s->projects, bytes);
    return c;
}

/* on the window's loop */
static void deliver(void *user) {
    lab_backend *b = user;
    lab_status *s;
    char error[sizeof b->create_error];
    int created;
    SDL_LockMutex(b->mutex);
    s = b->next;
    b->next = NULL;
    created = b->created;
    b->created = 0;
    memcpy(error, b->create_error, sizeof error);
    SDL_UnlockMutex(b->mutex);
    if (s) { /* (else an earlier call took it) */
        b->fn(s, b->user);
        status_free(b->shown);
        b->shown = s;
    }
    if (created) b->create_fn(error[0] ? error : NULL, b->create_user);
}

/* on the thread; once the backend is stopped, the window is not touched */
static void show(lab_backend *b, const lab_status *s) {
    lab_status *copy = status_copy(s);
    if (!copy) return; /* no memory: the next one, then */
    SDL_LockMutex(b->mutex);
    status_free(b->next);
    b->next = copy;
    if (!b->stop) nodis_window_post(b->win, deliver, b);
    SDL_UnlockMutex(b->mutex);
}

/* ------------------------------------------------------------- the thread */

typedef enum wake {
    WAKE_STOP, /* the backend stops */
    WAKE_ASKED,
    WAKE_CHECK, /* it is time to check */
    WAKE_JOBS   /* it is time to look at the jobs */
} wake;

/* Wait until something is to do; at the time `check` it is a check. busy: the jobs are looked at before. */
static wake wait_until(lab_backend *b, unsigned long long check, const lab_status *s, int busy) {
    int on_server = s->connection == LAB_CONNECTION_CONNECTED && !s->local;
    unsigned long long now = lab_clock(), jobs = busy ? now + (unsigned long long)b->job_ms : NEVER, until;
    wake w;
    SDL_LockMutex(b->mutex);
    for (;; now = lab_clock()) {
        if (b->look) jobs = now;
        b->look = 0;
        until = b->follow && on_server && jobs < check ? jobs : check;
        if (b->stop) w = WAKE_STOP;
        else if (b->asked) w = WAKE_ASKED;
        else if (now >= until) w = until == check ? WAKE_CHECK : WAKE_JOBS;
        else {
            SDL_WaitConditionTimeout(b->changed, b->mutex,
                                     (Sint32)(until - now < LONGEST_WAIT_MS ? until - now : LONGEST_WAIT_MS));
            continue;
        }
        break;
    }
    if (w == WAKE_ASKED) b->asked = 0;
    SDL_UnlockMutex(b->mutex);
    return w;
}

static void checked(lab_status *s) {
    s->connection = LAB_CONNECTION_CONNECTED;
    s->error[0] = '\0';
    s->last_checked = lab_clock();
    s->retry_ms = 0;
}

static void error_text(const nmzp_error *e, char *out, size_t n) {
    if (e->code > 0) snprintf(out, n, "%s: %s", e->name, e->message); /* the server's answer */
    else snprintf(out, n, "%s", e->message);
}

static void failed(lab_status *s, const nmzp_error *e, unsigned long long retry_ms) {
    s->connection = LAB_CONNECTION_NONE;
    error_text(e, s->error, sizeof s->error);
    s->retry_ms = retry_ms;
}

/* how long to wait after a check that ended with e */
static unsigned long long pause_after(const lab_backend *b, const nmzp_error *e) {
    unsigned long long ms = (unsigned long long)b->check_ms, locked = (unsigned long long)e->retry_after_s * 1000;
    if (e->code == NMZP_E_UNAUTHORIZED) ms *= REFUSED_FACTOR;
    return ms > locked ? ms : locked;
}

/* Create the project that the UI asked for, if it did; v NULL: there is no server to ask, for the status's reason.
 * The next status shown brings the end of it. */
static void create_project(lab_backend *b, lab_server *v, const lab_status *s) {
    char error[sizeof b->create_error] = "", *name;
    nmzp_error e;
    SDL_LockMutex(b->mutex);
    name = b->create;
    b->create = NULL;
    SDL_UnlockMutex(b->mutex);
    if (!name) return;
    memset(&e, 0, sizeof e);
    if (!v) snprintf(error, sizeof error, "%s", s->error);
    else if (lab_server_create_project(v, name, &e)) error_text(&e, error, sizeof error);
    SDL_free(name);
    SDL_LockMutex(b->mutex);
    memcpy(b->create_error, error, sizeof error);
    b->created = 1;
    SDL_UnlockMutex(b->mutex);
}

/* check, look at the jobs, or for this computer read its devices */
static int look(lab_server *v, lab_status *s, wake why, nmzp_error *e) {
    if (why == WAKE_JOBS) return lab_server_check_jobs(v, s, e);
    if (!s->local) return lab_server_check(v, s, e);
    lab_devices_read(s);
    return 0;
}

/* Check again and again, until it stops, or is asked while there is no connection. */
static wake run_checks(lab_backend *b, lab_server *v, lab_status *s) {
    unsigned long long check = 0, pause;
    wake why = WAKE_CHECK;
    nmzp_error e;
    int failure, busy = 0; /* a job was seen since the last check: a plan's next stage takes a moment to start */
    do {
        create_project(b, v, s);
        memset(&e, 0, sizeof e);
        failure = look(v, s, why, &e);
        pause = pause_after(b, &e);
        if (failure) failed(s, &e, pause);
        else checked(s);
        if (why != WAKE_JOBS || failure) check = lab_clock() + pause;
        busy = s->running || (busy && why == WAKE_JOBS);
        show(b, s);
        why = wait_until(b, check, s, busy);
    } while (why != WAKE_STOP && (why != WAKE_ASKED || s->connection == LAB_CONNECTION_CONNECTED));
    return why;
}

/* It cannot even try, for the status's reason: wait until it is asked to. */
static wake run_nothing(lab_backend *b, lab_status *s) {
    s->connection = LAB_CONNECTION_NONE;
    create_project(b, NULL, s);
    show(b, s);
    return wait_until(b, NEVER, s, 0);
}

static wake run_profile(lab_backend *b, const lab_config *c, lab_status *s) {
    lab_server *v;
    wake why;
    if (c->local) {
        lab_devices_setup(c);
        return run_checks(b, NULL, s);
    }
    v = malloc(sizeof *v);
    if (!v) snprintf(s->error, sizeof s->error, "out of memory");
    if (!v || lab_server_init(v, c, s->error, sizeof s->error)) {
        why = run_nothing(b, s);
    } else {
        why = run_checks(b, v, s);
        lab_server_close(v);
    }
    free(v);
    return why;
}

/* from the configuration on */
static wake run(lab_backend *b, lab_config *c, lab_status *s) {
    char path[1024];
    unsigned mode;
    lab_config_path(path, sizeof path);
    if (lab_platform_open_to_others(path, &mode))
        fprintf(stderr,
                "neuromz-lab: warning: %s can be read by other users of this computer (mode %04o); it may hold "
                "tokens or passwords: chmod 600 %s\n",
                path, mode, path);
    if (lab_config_read(path, c, s->error, sizeof s->error)) return run_nothing(b, s);
    s->connection = LAB_CONNECTION_CONNECTING;
    s->local = c->local;
    snprintf(s->profile, sizeof s->profile, "%s", c->profile);
    snprintf(s->host, sizeof s->host, "%s", c->local ? THIS_COMPUTER : c->host);
    if (c->local) lab_platform_user(s->user, sizeof s->user);
    else snprintf(s->user, sizeof s->user, "%s", c->user); /* (the server names a token's) */
    show(b, s);
    return run_profile(b, c, s);
}

static void destroy(lab_backend *b) {
    status_free(b->next);
    status_free(b->shown);
    SDL_free(b->create);
    SDL_DestroyCondition(b->changed);
    SDL_DestroyMutex(b->mutex);
    free(b);
}

static int SDLCALL thread_main(void *user) {
    lab_backend *b = user;
    lab_config *c = malloc(sizeof *c);
    lab_status *s;
    wake why = WAKE_ASKED;
    int alone;
    while (c && why != WAKE_STOP && (s = calloc(1, sizeof *s)) != NULL) {
        why = run(b, c, s);
        status_free(s);
    }
    free(c);
    SDL_LockMutex(b->mutex);
    b->ended = 1;
    alone = b->alone;
    SDL_SignalCondition(b->changed);
    SDL_UnlockMutex(b->mutex);
    if (alone) destroy(b);
    return 0;
}

/* ---------------------------------------------------------- start and stop */

lab_backend *lab_backend_start(nodis_window *win, int check_ms, int job_ms, lab_status_fn fn, void *user) {
    lab_backend *b = calloc(1, sizeof *b);
    if (!b) return NULL;
    b->win = win;
    b->check_ms = check_ms;
    b->job_ms = job_ms;
    b->fn = fn;
    b->user = user;
    b->mutex = SDL_CreateMutex();
    b->changed = SDL_CreateCondition();
    if (b->mutex && b->changed) b->thread = SDL_CreateThread(thread_main, "backend", b);
    if (!b->thread) {
        destroy(b);
        return NULL;
    }
    return b;
}

void lab_backend_stop(lab_backend *b) {
    unsigned long long end = lab_clock() + STOP_WAIT_MS, now;
    SDL_Thread *thread;
    int ended;
    if (!b) return;
    thread = b->thread;
    SDL_LockMutex(b->mutex);
    b->stop = 1;
    SDL_SignalCondition(b->changed);
    while (!b->ended && (now = lab_clock()) < end) SDL_WaitConditionTimeout(b->changed, b->mutex, (Sint32)(end - now));
    ended = b->ended;
    b->alone = !ended;
    SDL_UnlockMutex(b->mutex);
    if (ended) {
        SDL_WaitThread(thread, NULL);
        destroy(b);
    } else { /* still waiting for the server or for the password's command: b is the thread's now */
        SDL_DetachThread(thread);
    }
}

/* ------------------------------------------------------- what the UI asks */

void lab_backend_refresh(lab_backend *b) {
    SDL_LockMutex(b->mutex);
    b->asked = 1;
    SDL_SignalCondition(b->changed);
    SDL_UnlockMutex(b->mutex);
}

void lab_backend_follow_jobs(lab_backend *b, int on) {
    SDL_LockMutex(b->mutex);
    b->follow = b->look = on;
    SDL_SignalCondition(b->changed);
    SDL_UnlockMutex(b->mutex);
}

void lab_backend_create_project(lab_backend *b, const char *name, lab_done_fn fn, void *user) {
    char *copy = SDL_strdup(name);
    if (!copy) {
        fn("out of memory", user);
        return;
    }
    b->create_fn = fn;
    b->create_user = user;
    SDL_LockMutex(b->mutex);
    SDL_free(b->create);
    b->create = copy;
    b->asked = 1;
    SDL_SignalCondition(b->changed);
    SDL_UnlockMutex(b->mutex);
}
