/* backend.c — the threads that connect and check, and the way of what they find to the UI.
 *
 * Each profile that is chosen gets a session: a thread that uses this profile to the end. It works on a status of its
 * own. To show it, it leaves a copy in `next` and posts deliver() to the window's loop, which takes the copy from the
 * session in use and calls the UI. What the UI asks for it leaves in the session too, and wakes the thread. The mutex
 * guards what both sides use.
 *
 * A session that is not used any more is told to stop, and then nothing of it reaches the UI. Its thread may still wait
 * for an answer: nobody waits for that. It is freed later, or when the backend stops first, by its own thread. */
#include "backend.h"

#include "config.h"
#include "devices.h"
#include "platform.h"
#include "server.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STOP_WAIT_MS 300 /* for the threads to end, before they are left to end by themselves */
/* A login that was refused is refused again, and each time counts: a server locks out who fails too often (by
 * default 20 times in 10 minutes from one address, all its users with it). So those are tried less often. */
#define REFUSED_FACTOR 10
#define NEVER ((unsigned long long)-1)
#define LONGEST_WAIT_MS 3600000 /* at once: then it waits again */

typedef struct session {
    lab_backend *backend; /* for deliver(): the thread does not look into it */
    nodis_window *win;
    int check_ms, job_ms;
    char profile[64]; /* "": the default one */
    SDL_Thread *thread;
    struct session *before; /* (the UI's) in the list of those that were left */

    SDL_Mutex *mutex; /* guards: */
    SDL_Condition *changed;  /* one of those that follow */
    int stop;                /* the thread shall end */
    int ended, alone;        /* the thread is at its end; it shall free the session itself */
    int asked;               /* to check now */
    int follow, look;        /* the jobs that run: look every job_ms, and now */
    char *create;            /* the project to create */
    int created;             /* that is over, */
    char create_error[1200]; /* and why it failed, or "" */
    lab_status *next;        /* the newest status, not delivered yet */
} session;

/* all of it is the UI's */
struct lab_backend {
    nodis_window *win;
    int check_ms, job_ms;
    lab_status_fn fn;
    void *user;
    session *now;  /* the one in use */
    session *left; /* those that were stopped, and may still run */
    int follow;
    lab_status *shown; /* the last one delivered */
    lab_done_fn create_fn;
    void *create_user;
};

unsigned long long lab_clock(void) { return SDL_GetTicks(); }

/* ----------------------------------------------------------------- status */

static void status_free(lab_status *s) {
    if (!s) return;
    free(s->projects);
    free(s->profiles);
    free(s);
}

/* a copy of an array; NULL when there is no memory */
static void *copy_of(const void *p, size_t bytes) {
    void *copy = malloc(bytes ? bytes : 1);
    if (copy && bytes) memcpy(copy, p, bytes);
    return copy;
}

static lab_status *status_copy(const lab_status *s) {
    lab_status *c = copy_of(s, sizeof *s);
    if (!c) return NULL;
    c->projects = copy_of(s->projects, s->project_count * sizeof *s->projects);
    c->profiles = copy_of(s->profiles, s->profile_count * sizeof *s->profiles);
    if (c->projects && c->profiles) return c;
    status_free(c);
    return NULL;
}

/* on the window's loop */
static void deliver(void *user) {
    lab_backend *b = user;
    session *n = b->now;
    lab_status *s;
    char error[sizeof n->create_error];
    int created;
    SDL_LockMutex(n->mutex);
    s = n->next;
    n->next = NULL;
    created = n->created;
    n->created = 0;
    memcpy(error, n->create_error, sizeof error);
    SDL_UnlockMutex(n->mutex);
    if (s) { /* (else an earlier call took it, or another session posted this one) */
        b->fn(s, b->user);
        status_free(b->shown);
        b->shown = s;
    }
    if (created) b->create_fn(error[0] ? error : NULL, b->create_user);
}

/* on the thread; once the session is stopped, the window is not touched */
static void show(session *n, const lab_status *s) {
    lab_status *copy = status_copy(s);
    if (!copy) return; /* no memory: the next one, then */
    SDL_LockMutex(n->mutex);
    status_free(n->next);
    n->next = copy;
    if (!n->stop) nodis_window_post(n->win, deliver, n->backend);
    SDL_UnlockMutex(n->mutex);
}

/* ------------------------------------------------------------- the thread */

typedef enum wake {
    WAKE_STOP, /* the session stops */
    WAKE_ASKED,
    WAKE_CHECK, /* it is time to check */
    WAKE_JOBS   /* it is time to look at the jobs */
} wake;

/* Wait until something is to do; at the time `check` it is a check. busy: the jobs are looked at before. */
static wake wait_until(session *n, unsigned long long check, const lab_status *s, int busy) {
    int on_server = s->connection == LAB_CONNECTION_CONNECTED && !s->local;
    unsigned long long now = lab_clock(), jobs = busy ? now + (unsigned long long)n->job_ms : NEVER, until;
    wake w;
    SDL_LockMutex(n->mutex);
    for (;; now = lab_clock()) {
        if (n->look) jobs = now;
        n->look = 0;
        until = n->follow && on_server && jobs < check ? jobs : check;
        if (n->stop) w = WAKE_STOP;
        else if (n->asked) w = WAKE_ASKED;
        else if (now >= until) w = until == check ? WAKE_CHECK : WAKE_JOBS;
        else {
            SDL_WaitConditionTimeout(n->changed, n->mutex,
                                     (Sint32)(until - now < LONGEST_WAIT_MS ? until - now : LONGEST_WAIT_MS));
            continue;
        }
        break;
    }
    if (w == WAKE_ASKED) n->asked = 0;
    SDL_UnlockMutex(n->mutex);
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
static unsigned long long pause_after(const session *n, const nmzp_error *e) {
    unsigned long long ms = (unsigned long long)n->check_ms, locked = (unsigned long long)e->retry_after_s * 1000;
    if (e->code == NMZP_E_UNAUTHORIZED) ms *= REFUSED_FACTOR;
    return ms > locked ? ms : locked;
}

/* Create the project that the UI asked for, if it did; v NULL: there is no server to ask, for the status's reason.
 * The next status shown brings the end of it. */
static void create_project(session *n, lab_server *v, const lab_status *s) {
    char error[sizeof n->create_error] = "", *name;
    nmzp_error e;
    SDL_LockMutex(n->mutex);
    name = n->create;
    n->create = NULL;
    SDL_UnlockMutex(n->mutex);
    if (!name) return;
    memset(&e, 0, sizeof e);
    if (!v) snprintf(error, sizeof error, "%s", s->error);
    else if (lab_server_create_project(v, name, &e)) error_text(&e, error, sizeof error);
    SDL_free(name);
    SDL_LockMutex(n->mutex);
    memcpy(n->create_error, error, sizeof error);
    n->created = 1;
    SDL_UnlockMutex(n->mutex);
}

/* check, look at the jobs, or for this computer read its devices */
static int look(const lab_config *c, lab_server *v, lab_status *s, wake why, nmzp_error *e) {
    if (why == WAKE_JOBS) return lab_server_check_jobs(v, s, e);
    if (!s->local) return lab_server_check(v, s, e);
    lab_devices_read(c, s);
    return 0;
}

/* Check again and again, until it stops, or is asked while there is no connection. */
static wake run_checks(session *n, const lab_config *c, lab_server *v, lab_status *s) {
    unsigned long long check = 0, pause;
    wake why = WAKE_CHECK;
    nmzp_error e;
    int failure, busy = 0; /* a job was seen since the last check: a plan's next stage takes a moment to start */
    do {
        create_project(n, v, s);
        memset(&e, 0, sizeof e);
        failure = look(c, v, s, why, &e);
        pause = pause_after(n, &e);
        if (failure) failed(s, &e, pause);
        else checked(s);
        if (why != WAKE_JOBS || failure) check = lab_clock() + pause;
        busy = s->running || (busy && why == WAKE_JOBS);
        show(n, s);
        why = wait_until(n, check, s, busy);
    } while (why != WAKE_STOP && (why != WAKE_ASKED || s->connection == LAB_CONNECTION_CONNECTED));
    return why;
}

/* It cannot even try, for the status's reason: wait until it is asked to. */
static wake run_nothing(session *n, lab_status *s) {
    s->connection = LAB_CONNECTION_NONE;
    create_project(n, NULL, s);
    show(n, s);
    return wait_until(n, NEVER, s, 0);
}

static wake run_profile(session *n, const lab_config *c, lab_status *s) {
    lab_server *v;
    wake why;
    if (c->local) return run_checks(n, c, NULL, s);
    v = malloc(sizeof *v);
    if (!v) snprintf(s->error, sizeof s->error, "out of memory");
    if (!v || lab_server_init(v, c, s->error, sizeof s->error)) {
        why = run_nothing(n, s);
    } else {
        why = run_checks(n, c, v, s);
        lab_server_close(v);
    }
    free(v);
    return why;
}

/* from the configuration on */
static wake run(session *n, lab_config *c, lab_status *s) {
    char path[1024];
    unsigned mode;
    int broken;
    lab_config_path(path, sizeof path);
    if (lab_platform_open_to_others(path, &mode))
        fprintf(stderr,
                "neuromz-lab: warning: %s can be read by other users of this computer (mode %04o); it may hold "
                "tokens or passwords: chmod 600 %s\n",
                path, mode, path);
    s->profile_count = lab_config_profiles(path, &s->profiles);
    broken = lab_config_read(path, n->profile, c, s->error, sizeof s->error);
    snprintf(s->profile, sizeof s->profile, "%s", c->profile);
    if (broken) return run_nothing(n, s);
    s->connection = LAB_CONNECTION_CONNECTING;
    s->local = c->local;
    snprintf(s->host, sizeof s->host, "%s", c->local ? LAB_THIS_COMPUTER : c->host);
    if (c->local) lab_platform_user(s->user, sizeof s->user);
    else snprintf(s->user, sizeof s->user, "%s", c->user); /* (the server names a token's) */
    show(n, s);
    return run_profile(n, c, s);
}

static void destroy(session *n) {
    status_free(n->next);
    SDL_free(n->create);
    SDL_DestroyCondition(n->changed);
    SDL_DestroyMutex(n->mutex);
    free(n);
}

static int SDLCALL thread_main(void *user) {
    session *n = user;
    lab_config *c = malloc(sizeof *c);
    lab_status *s;
    wake why = WAKE_ASKED;
    int alone;
    while (c && why != WAKE_STOP && (s = calloc(1, sizeof *s)) != NULL) {
        why = run(n, c, s);
        status_free(s);
    }
    free(c);
    SDL_LockMutex(n->mutex);
    n->ended = 1;
    alone = n->alone;
    SDL_SignalCondition(n->changed);
    SDL_UnlockMutex(n->mutex);
    if (alone) destroy(n);
    return 0;
}

/* --------------------------------------------------------------- sessions */

/* NULL when there is no memory or thread for it */
static session *session_start(lab_backend *b, const char *profile) {
    session *n = calloc(1, sizeof *n);
    if (!n) return NULL;
    n->backend = b;
    n->win = b->win;
    n->check_ms = b->check_ms;
    n->job_ms = b->job_ms;
    n->follow = b->follow;
    snprintf(n->profile, sizeof n->profile, "%s", profile);
    n->mutex = SDL_CreateMutex();
    n->changed = SDL_CreateCondition();
    if (n->mutex && n->changed) n->thread = SDL_CreateThread(thread_main, "backend", n);
    if (n->thread) return n;
    destroy(n);
    return NULL;
}

/* From here on nothing of it reaches the UI. */
static void session_stop(session *n) {
    SDL_LockMutex(n->mutex);
    n->stop = 1;
    SDL_SignalCondition(n->changed);
    SDL_UnlockMutex(n->mutex);
}

/* Free one that was stopped, when its thread has ended; from the time `end` on it is left to do that itself. */
static void session_free(session *n, unsigned long long end) {
    unsigned long long now;
    SDL_Thread *thread = n->thread;
    int ended;
    SDL_LockMutex(n->mutex);
    while (!n->ended && (now = lab_clock()) < end) SDL_WaitConditionTimeout(n->changed, n->mutex, (Sint32)(end - now));
    ended = n->ended;
    n->alone = !ended;
    SDL_UnlockMutex(n->mutex);
    if (ended) {
        SDL_WaitThread(thread, NULL);
        destroy(n);
    } else { /* it waits for the server or for the password's command: n is the thread's now */
        SDL_DetachThread(thread);
    }
}

static int has_ended(session *n) {
    int ended;
    SDL_LockMutex(n->mutex);
    ended = n->ended;
    SDL_UnlockMutex(n->mutex);
    return ended;
}

/* stop the one in use, and free those before it that have ended by now */
static void leave(lab_backend *b) {
    session **at = &b->left, *n;
    while ((n = *at) != NULL) {
        if (has_ended(n)) {
            *at = n->before;
            session_free(n, 0);
        } else {
            at = &n->before;
        }
    }
    session_stop(b->now);
    b->now->before = b->left;
    b->left = b->now;
    b->now = NULL;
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
    if (!lab_devices_init()) b->now = session_start(b, "");
    if (b->now) return b;
    free(b);
    return NULL;
}

void lab_backend_stop(lab_backend *b) {
    unsigned long long end = lab_clock() + STOP_WAIT_MS;
    session *n;
    if (!b) return;
    leave(b);
    while ((n = b->left) != NULL) {
        b->left = n->before;
        session_free(n, end);
    }
    status_free(b->shown);
    free(b);
}

/* ------------------------------------------------------- what the UI asks */

int lab_backend_switch(lab_backend *b, const char *profile) {
    session *n = session_start(b, profile);
    if (!n) return -1;
    leave(b);
    b->now = n;
    return 0;
}

void lab_backend_refresh(lab_backend *b) {
    session *n = b->now;
    SDL_LockMutex(n->mutex);
    n->asked = 1;
    SDL_SignalCondition(n->changed);
    SDL_UnlockMutex(n->mutex);
}

void lab_backend_follow_jobs(lab_backend *b, int on) {
    session *n = b->now;
    b->follow = on;
    SDL_LockMutex(n->mutex);
    n->follow = n->look = on;
    SDL_SignalCondition(n->changed);
    SDL_UnlockMutex(n->mutex);
}

void lab_backend_create_project(lab_backend *b, const char *name, lab_done_fn fn, void *user) {
    session *n = b->now;
    char *copy = SDL_strdup(name);
    if (!copy) {
        fn("out of memory", user);
        return;
    }
    b->create_fn = fn;
    b->create_user = user;
    SDL_LockMutex(n->mutex);
    SDL_free(n->create);
    n->create = copy;
    n->asked = 1;
    SDL_SignalCondition(n->changed);
    SDL_UnlockMutex(n->mutex);
}
