/* backend.c — the thread that connects and checks, and the way of what it finds to the UI.
 *
 * The thread works on a status of its own. To show it, it leaves a copy in `next` and posts deliver() to the window's
 * loop, which takes the copy and calls the UI. The mutex guards what both sides use. */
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

struct lab_backend {
    nodis_window *win;
    int interval_ms;
    lab_status_fn fn;
    void *user;
    SDL_Thread *thread;

    SDL_Mutex *mutex; /* guards: */
    SDL_Condition *changed;     /* stop, or ended */
    volatile sig_atomic_t stop; /* (the protocol's client looks at it too, while it waits) */
    int ended, alone;           /* the thread: it is at its end; it frees the backend itself */
    lab_status *next;           /* the newest status, not delivered yet */

    lab_status *shown; /* the UI's: the last one delivered */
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
    SDL_LockMutex(b->mutex);
    s = b->next;
    b->next = NULL;
    SDL_UnlockMutex(b->mutex);
    if (!s) return; /* (an earlier call took it) */
    b->fn(s, b->user);
    status_free(b->shown);
    b->shown = s;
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

/* wait; 1 = stopped */
static int pause_for(lab_backend *b, unsigned long long ms) {
    unsigned long long end = lab_clock() + ms, now;
    int stop;
    SDL_LockMutex(b->mutex);
    while (!b->stop && (now = lab_clock()) < end) SDL_WaitConditionTimeout(b->changed, b->mutex, (Sint32)(end - now));
    stop = b->stop != 0;
    SDL_UnlockMutex(b->mutex);
    return stop;
}

static void checked(lab_status *s) {
    s->connection = LAB_CONNECTION_CONNECTED;
    s->error[0] = '\0';
    s->last_checked = lab_clock();
}

static void failed(lab_status *s, const nmzp_error *e) {
    s->connection = LAB_CONNECTION_NONE;
    if (e->code > 0) snprintf(s->error, sizeof s->error, "%s: %s", e->name, e->message); /* the server's answer */
    else snprintf(s->error, sizeof s->error, "%s", e->message);
}

/* how long to wait after a check that ended with e */
static unsigned long long pause_after(const lab_backend *b, const nmzp_error *e) {
    unsigned long long ms = (unsigned long long)b->interval_ms, locked = (unsigned long long)e->retry_after_s * 1000;
    if (e->code == NMZP_E_UNAUTHORIZED) ms *= REFUSED_FACTOR;
    return ms > locked ? ms : locked;
}

static void run_server(lab_backend *b, const lab_config *c, lab_status *s) {
    lab_server *v = malloc(sizeof *v);
    nmzp_error e;
    if (!v || lab_server_init(v, c, &b->stop, s->error, sizeof s->error)) {
        s->connection = LAB_CONNECTION_NONE;
        if (!v) snprintf(s->error, sizeof s->error, "out of memory");
        show(b, s);
        free(v);
        return;
    }
    do {
        memset(&e, 0, sizeof e);
        if (lab_server_check(v, s, &e)) failed(s, &e);
        else checked(s);
        show(b, s);
    } while (!pause_for(b, pause_after(b, &e)));
    lab_server_close(v);
    free(v);
}

static void run_local(lab_backend *b, const lab_config *c, lab_status *s) {
    lab_devices_setup(c);
    do {
        lab_devices_read(s);
        checked(s);
        show(b, s);
    } while (!pause_for(b, (unsigned long long)b->interval_ms));
}

static void run(lab_backend *b, lab_status *s) {
    char path[1024];
    unsigned mode;
    lab_config *c = malloc(sizeof *c);
    if (!c) return;
    lab_config_path(path, sizeof path);
    if (lab_platform_open_to_others(path, &mode))
        fprintf(stderr,
                "neuromz-lab: warning: %s can be read by other users of this computer (mode %04o); it may hold "
                "tokens or passwords: chmod 600 %s\n",
                path, mode, path);
    if (lab_config_read(path, c, s->error, sizeof s->error)) {
        show(b, s);
        free(c);
        return;
    }
    s->connection = LAB_CONNECTION_CONNECTING;
    snprintf(s->profile, sizeof s->profile, "%s", c->profile);
    snprintf(s->host, sizeof s->host, "%s", c->local ? THIS_COMPUTER : c->host);
    if (c->local) lab_platform_user(s->user, sizeof s->user);
    else snprintf(s->user, sizeof s->user, "%s", c->user); /* (the server names a token's) */
    show(b, s);
    (c->local ? run_local : run_server)(b, c, s);
    free(c);
}

static void destroy(lab_backend *b) {
    status_free(b->next);
    status_free(b->shown);
    SDL_DestroyCondition(b->changed);
    SDL_DestroyMutex(b->mutex);
    free(b);
}

static int SDLCALL thread_main(void *user) {
    lab_backend *b = user;
    lab_status *s = calloc(1, sizeof *s);
    int alone;
    if (s) run(b, s);
    status_free(s);
    SDL_LockMutex(b->mutex);
    b->ended = 1;
    alone = b->alone;
    SDL_SignalCondition(b->changed);
    SDL_UnlockMutex(b->mutex);
    if (alone) destroy(b);
    return 0;
}

/* ---------------------------------------------------------- start and stop */

lab_backend *lab_backend_start(nodis_window *win, int interval_ms, lab_status_fn fn, void *user) {
    lab_backend *b = calloc(1, sizeof *b);
    if (!b) return NULL;
    b->win = win;
    b->interval_ms = interval_ms;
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
    } else { /* still connecting, or in the password's command: b is the thread's now */
        SDL_DetachThread(thread);
    }
}
