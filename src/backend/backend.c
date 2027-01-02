/* backend.c — the threads that connect and check, and the way of what they find to the UI.
 *
 * Each profile that is chosen gets a session: a thread that uses this profile to the end. It works on a status of its
 * own. To show it, it leaves a copy in `next` and posts deliver() to the window's loop, which takes the copy from the
 * session in use and calls the UI. What the UI asks for it leaves in the session too, and wakes the thread. The mutex
 * guards what both sides use.
 *
 * A session that is not used any more is told to stop, and then nothing of it reaches the UI. Its thread may still wait
 * for an answer: nobody waits for that. It is freed later, or when the backend stops first, by its own thread.
 *
 * The test of a profile is a session too, which tries once and ends; and so is a download, which has a connection of
 * its own: the checks go on beside it. The check of a new model is one, too, and the making of it. A change of the
 * configuration is one as well: a busy disk may take seconds. */
#include "backend.h"
#include "memory.h"

#include "config.h"
#include "changes.h"
#include "create.h"
#include "deletion.h"
#include "devices.h"
#include "jsonread.h"
#include "layer.h"
#include "download.h"
#include "library.h"
#include "platform.h"
#include "question.h"
#include "refusals.h"
#include "runner.h"
#include "server.h"
#include "state.h"
#include "states.h"
#include "submit.h"
#include "trainer.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STOP_WAIT_MS 300 /* for the threads to end, before they are left to end by themselves */
#define NEVER ((unsigned long long)-1)
#define LONGEST_WAIT_MS 3600000 /* at once: then it waits again */
#define PROGRESS_MS 100 /* between two reports of a download */
#define WATCH_MS 1000   /* between two looks at the one job or plan that the user watches, as in `jobs wait` */

/* why a thread goes on */
typedef enum wake {
    WAKE_NOT = 0,
    WAKE_STOP,  /* the session stops */
    WAKE_ASKED,
    WAKE_RETRY, /* the same by the user, who wants a login tried that was refused */
    WAKE_LIST,  /* the profiles may be others now */
    WAKE_CHECK, /* it is time to check */
    WAKE_JOBS,  /* it is time to look at the jobs */
    WAKE_OPEN   /* something is opened: it is to read */
} wake;

/* what the UI shows, besides what is in every status */
typedef struct wanted {
    char project[LAB_NAME_SIZE]; /* all about this one; "": about none */
    int models;       /* the models of the project in use, */
    const char *model;  /* and all about this one of them, held (lab_hold), whole, by each copy; NULL or "": about none
                         * (round 5d: char[LAB_NAME_SIZE], which asked for another than a longer one), */
    const char *folder; /* which is on this computer a file in here: held (lab_hold) by each copy, whole; NULL is "" */
    lab_jobs_wanted jobs;
    int site;         /* the server itself, */
    char user[LAB_NAME_SIZE];    /* with what this user of it stores and may; "": oneself */
} wanted;

/* *to is a copy of *from, which holds its folder and its model, and no longer what it had */
static void open_copy(wanted *to, const wanted *from) {
    const char *was = to->folder, *had = to->model;
    *to = *from;
    to->folder = lab_hold(from->folder);
    to->model = lab_hold(from->model);
    lab_let_go(was);
    lab_let_go(had);
}

/* what it holds: it is let go of */
static void open_let_go(wanted *w) {
    lab_let_go(w->folder);
    lab_let_go(w->model);
    w->folder = w->model = NULL;
}

/* something to change, that the UI asked for, and how it ended */
typedef struct pending {
    struct pending *next;
    lab_change change;    /* its texts are these, whole: in texts */
    char *name, *other, *value, *project;
    int goes_on;    /* the next one was asked for together with it */
    lab_done_fn fn; /* the UI's */
    void *user;
    int worked;
    char *error; /* why it did not, whole; NULL: it is not known yet, or there was no memory to say it */
    char texts[]; /* (a flexible array member) */
} pending;

/* a change of the configuration, that the UI asked for */
typedef enum writing_kind {
    WRITE_PROFILE = 0,
    WRITE_PASSWORD, /* into the profile */
    WRITE_CORRECTION,
    WRITE_DELETION
} writing_kind;

typedef struct writing {
    struct writing *next;
    writing_kind kind;
    lab_profile_values was, now; /* (of the others: the name in `was`, and the password in `now`); each whole */
    lab_fault fault;             /* the line that is corrected, */
    char *line;                  /* and what it shall be, whole (round 5c: line[1024]) */
    char *first;                 /* the default profile, before one is deleted (whole; round 5c: first[64]) */
    lab_done_fn fn;              /* the UI's */
    void *user;
} writing;

/* a new model: to check, or to make */
typedef struct making {
    lab_wish wish;
    int is_check;
    lab_known_text known; /* from the last check, and for the next */
    lab_checked checked;  /* what that found; or */
    char name[LAB_NAME_SIZE];       /* the name of the model that was made, */
    int part;             /* or what was wrong with it */
    lab_text explained;   /* why it is as it is */
} making;

/* a training */
typedef enum attempt_kind {
    ATTEMPT_CHECK = 0,
    ATTEMPT_SUBMIT, /* a server does it */
    ATTEMPT_RUN     /* here */
} attempt_kind;

typedef struct attempt {
    attempt_kind kind;
    lab_training *wish;
    long long epochs;      /* the model's own */
    int part;              /* what was wrong with it */
    lab_startable checked; /* what came of it: one of these */
    lab_started started;
    lab_local_run run;     /* the thread's, */
    lab_local_run run_now; /* and a copy; */
    lab_sent sent_now;     /* the session's mutex guards both of them */
} attempt;

/* a run of a model, or a chat with it */
typedef enum trip_kind {
    TRIP_CHECK = 0,
    TRIP_RUN,
    TRIP_TALK
} trip_kind;

/* something that happened in a chat, or (of one that is said) a line of the user */
typedef struct talk_event {
    struct talk_event *next;
    lab_talk what;
    lab_text text;
} talk_event;

typedef struct trip {
    trip_kind kind;
    lab_running *wish;
    int part;              /* what was wrong with it */
    lab_startable checked; /* what came of it: one of these */
    lab_result *result;
    /* the session's mutex guards: */
    char *phase;         /* what it is at, whole (the layer's words: round 5c cut them at 100 bytes); NULL: nothing */
    lab_text more;       /* what was written since the UI was told */
    talk_event *said;    /* the lines that are not answered yet, */
    talk_event *happened; /* and what the UI was not told yet, in this order */
} trip;

/* the records of runs that are written */
typedef struct exporting {
    lab_export *what;
    char *text; /* what came of it */
} exporting;

/* a model that a dialog is about, read beside all else */
typedef struct reading {
    int is_file;
    char *where, name[LAB_NAME_SIZE]; /* its folder, whole, or its project ("": the one in use) */
    lab_model *model;            /* what came of it */
} reading;

/* files that are sent or written */
typedef struct chore {
    lab_chore *wish;
    lab_chored done;   /* what came of it */
    lab_sent sent_now; /* how far it is: the session's mutex guards it */
    char job[32];      /* (round 6d, the thread's) the server's job that it follows, and that job's state */
    char state[64];
    lab_server *server; /* (round 6d, the thread's) a collect job's status is asked there; NULL: not yet */
    int is_unasked;     /* it could not be asked: the program's line alone is shown */
    unsigned long long asked_at;
    char told[96];      /* what the status said last: ", 120 chunks cut, 118 added"; "": nothing */
} chore;

/* (round 6a) a command that the UI asks, and what came of it */
typedef struct asked {
    struct asked *next;
    lab_question *q;
    lab_answer_fn fn; /* (the UI's: NULL once it is forgotten) */
    void *user;
    lab_layer_ran ran; /* the thread's */
} asked;

/* (round 6b) a text built one unit at a time: what the UI asks for next, and what came of the last thing asked */
enum { BUILD_NONE = 0, BUILD_CHOOSE, BUILD_TOP, BUILD_RELOAD };

typedef struct building {
    lab_question *q;   /* its model, here or on the server (its folder, its project) */
    char *prime;
    long long top;
    lab_built_fn fn;   /* (the UI's: NULL once it is forgotten) */
    void *user;
    /* under the session's mutex: */
    int want;          /* BUILD_*: what the thread does next, */
    long long value;   /* with this (an id, a count) */
    int reload;        /* the model changed: the session loads it again before it goes on */
    int has_news;      /* what follows is new for the UI */
    lab_text error;    /* why the last call failed ("": it did not) */
    int is_over;       /* the build has ended: it is begun again */
    lab_text text;     /* the text so far */
    lab_built_unit *next; /* the list for the next unit, the texts in `labels` */
    size_t count;
    lab_text labels;   /* their labels, each ended by a NUL */
    long long chosen;
    int tokens;
    lab_text last;     /* the label of the last one chosen */
} building;

/* (round 6c) the network explorer: what the UI asks, in its order, and what came of it, in the same order */
typedef struct explore_ask {
    struct explore_ask *next;
    int what;           /* LAB_EXPLORED_WEIGHTS or LAB_EXPLORED_VALUES */
    long long tag;
    lab_slice slice;    /* (weights) */
    char *text;         /* (values) its bytes, */
    size_t n;
    long long pos;
    lab_neurons *asks;  /* and what of it */
    int count;
} explore_ask;

typedef struct explore_news {
    struct explore_news *next;
    lab_explored e;     /* its texts and arrays are these: */
    char *error;
    lab_net_stage *stages;
    lab_neurons *asked;
    lab_text labels;    /* each ended by a NUL, */
    char **label_at;    /* and where each begins */
} explore_news;

typedef struct exploring {
    lab_question *q;    /* its model, here or on the server (its folder, its project) */
    lab_explored_fn fn; /* (the UI's: NULL once it is forgotten) */
    void *user;
    /* under the session's mutex: */
    explore_ask *asks;  /* what is to do, the first first */
    explore_news *news; /* what the UI was not told yet, the same */
    int reopen;         /* the model changed: it is opened again before the next ask */
} exploring;

static void explore_ask_free(explore_ask *a);
static void explore_news_free(explore_news *x);

/* what a session does once, instead of using a profile to the end */
typedef struct errand {
    lab_config *test;       /* try this, */
    lab_download *download; /* or download this, */
    lab_config *login;      /* with this login, */
    writing *writing;       /* or write this, */
    making *making;         /* or make this, with that login if it is for a server */
    attempt *attempt;       /* the same for a training, */
    trip *trip;             /* and for a run */
    exporting *exporting;   /* or write this, */
    chore *chore;           /* or do this, with that login if it is for a server */
    reading *reading;       /* or read this, the same */
    asked *asked;           /* or ask this, the same (round 6a) */
    building *building;     /* or build this text, the same (round 6b) */
    exploring *exploring;   /* or explore this model, the same (round 6c) */
} errand;

typedef struct session {
    lab_backend *backend; /* for deliver(): the thread does not look into it */
    nodis_window *win;
    int check_ms, job_ms;
    char *profile;    /* "": the default one (whole; round 5c: profile[64]) */
    errand errand;    /* (its login also: the profile the thread connects with, its password too; NULL: not yet) */
    lab_refusals *refusals;
    SDL_Thread *thread;
    struct session *before; /* (the UI's) in the list of those that were left */

    SDL_Mutex *mutex; /* guards: */
    SDL_Condition *changed;  /* one of those that follow */
    int stop;                /* the thread shall end */
    int ended, alone;        /* the thread is at its end; it shall free the session itself */
    wake asked;              /* to check now: WAKE_ASKED or WAKE_RETRY */
    int list;                /* to read again which profiles there are */
    char *password;          /* what the user gave, whole (NULL: nothing; round 5c: password[512], cut at 511) */
    int follow, look;        /* the jobs that run: look every job_ms, and now */
    wanted open;             /* what to read, too */
    int opened;              /* that was not read yet */
    pending *changes;        /* what is to change, in this order */
    pending *made;           /* what has changed, not delivered yet: it came with `next` */
    int halt;                /* the training shall end, and the model be saved; or the run */
    volatile sig_atomic_t interrupt; /* the same, or stop, for what waits for a server (it looks without the mutex) */
    int over, works;         /* the errand has ended, */
    char *outcome;           /* and what the test found, or why the others failed, whole; NULL: nothing */
    long long done, size;    /* how far the download or the upload is, */
    unsigned long long reported; /* and when the UI was told last; */
    int is_posted;           /* or it will be told soon, with all that is new by then */
    lab_status *next;        /* the newest status, not delivered yet */
    int want_whole;          /* the next status brings the whole plan (the window could not take a part of it) */

    /* the thread's own */
    pending *finished;     /* what has changed: the next status shown brings it */
    int used;              /* the user chose a project here: */
    char project[LAB_NAME_SIZE];      /* this one ("": their default one), whatever the configuration says */
    char loaded[LAB_NAME_SIZE];      /* the model that is loaded, in the project of this name; "": none */
    unsigned long long plan_sent; /* the plan (its serial) of the last status shown, whole or what changed; 0: none */
    char loaded_in[LAB_NAME_SIZE];
} session;

/* a password that the user gave for a profile, for this run */
typedef struct kept_password {
    struct kept_password *next;
    char *profile, *password; /* whole (round 5c: profile[64], password[512], cut at 511) */
} kept_password;

/* all of it is the UI's */
struct lab_backend {
    nodis_window *win;
    int check_ms, job_ms;
    lab_status_fn fn;
    void *user;
    int give_back; /* a plan was left: memory is given back with the next status too (the thread frees its own then) */
    session *now;  /* the one in use */
    session *test; /* the test that runs; NULL: none */
    session *download; /* the same */
    session *writer;   /* what is written now; NULL: nothing */
    writing *writings; /* what is to be written after that */
    session *check;    /* the check of a new model that runs, */
    making *check_next; /* and what is to be checked after it; NULL: nothing */
    session *maker;    /* the model that is made */
    session *trial;        /* the check of a training that runs, */
    attempt *trial_next;   /* and what is to be checked after it; NULL: nothing */
    session *sender;       /* the training that a server gets, */
    session *trainer;      /* and the one that runs here */
    session *glance;       /* the check of a run, */
    trip *glance_next;     /* and what is to be checked after it; NULL: nothing */
    session *runner;       /* the run, */
    session *talker;       /* and the chat */
    session *exporter;     /* the records that are written */
    session *reader;       /* the model of a dialog that is read */
    lab_model_fn model_fn;
    void *model_user;
    session *worker;       /* the files that are sent or written */
    session *asker;        /* (round 6a) the command that is asked, */
    asked *questions;      /* and those that wait for it, in their order */
    session *builder;      /* (round 6b) the text that is built */
    session *explorer;     /* (round 6c) the model that the network explorer reads, */
    unsigned explorer_gen; /* and how often one began or ended: what a delivery was for */
    session *left; /* those that were stopped, and may still run */
    kept_password *passwords;
    lab_refusals *refusals;
    int follow;
    wanted open;
    lab_status *shown; /* the last one delivered */
    lab_test_fn test_fn;
    void *test_user;
    lab_progress_fn progress_fn;
    lab_done_fn download_fn;
    void *download_user;
    lab_known_text known;
    lab_checked_fn checked_fn;
    void *checked_user;
    lab_progress_fn sent_fn;
    lab_made_fn made_fn;
    void *made_user;
    lab_startable_fn startable_fn;
    void *startable_user;
    lab_sending_fn sending_fn;
    lab_started_fn started_fn;
    void *started_user;
    lab_running_fn running_fn;
    lab_trained_fn trained_fn;
    void *trained_user;
    lab_startable_fn runnable_fn;
    void *runnable_user;
    lab_phase_fn phase_fn;
    lab_ran_fn ran_fn;
    void *ran_user;
    lab_talk_fn talk_fn;
    lab_ended_fn ended_fn;
    void *talk_user;
    lab_exported_fn exported_fn;
    void *exported_user;
    lab_sending_fn chore_fn;
    lab_chored_fn chored_fn;
    void *chored_user;
};

unsigned long long lab_clock(void) { return SDL_GetTicks(); }

/* ----------------------------------------------------------------- status */

static void status_free(lab_status *s) {
    if (!s) return;
    free(s->error);
    lab_devices_free(s->devices, s->device_count);
    lab_projects_free_all(s->projects, s->project_count);
    lab_profiles_free(s->profiles, s->profile_count);
    lab_let_go(s->profile);
    lab_let_go(s->default_profile);
    lab_live_let_go(&s->live);
    lab_deletion_let_go(&s->deletion);
    lab_details_free(s->details);
    lab_models_free(s->models);
    lab_model_free(s->model);
    lab_jobs_free(s->jobs);
    lab_job_details_free(s->job);
    lab_plan_free(s->plan);
    lab_site_free(s->site);
    free(s);
}

static lab_status *status_copy(const lab_status *s) {
    lab_status *c = lab_copy_of(s, sizeof *s);
    int texts;
    if (!c) return NULL;
    c->error = NULL;
    texts = lab_copy_text(&c->error, s->error);
    c->devices = lab_devices_copy(s->devices, s->device_count);
    if (!c->devices) c->device_count = 0;
    c->projects = lab_projects_copy_all(s->projects, s->project_count);
    c->profiles = lab_profiles_copy(s->profiles, s->profile_count);
    if (!c->profiles) c->profile_count = 0;
    c->profile = lab_hold(s->profile);
    c->default_profile = lab_hold(s->default_profile);
    lab_live_hold(&c->live);
    lab_deletion_hold(&c->deletion);
    c->details = s->details ? lab_details_copy(s->details) : NULL;
    c->models = s->models ? lab_models_copy(s->models) : NULL;
    c->model = s->model ? lab_model_copy(s->model) : NULL;
    c->jobs = s->jobs ? lab_jobs_copy(s->jobs) : NULL;
    c->job = s->job ? lab_job_details_copy(s->job) : NULL;
    c->plan = s->plan ? lab_plan_copy(s->plan) : NULL;
    c->site = s->site ? lab_site_copy(s->site) : NULL;
    if (texts && c->devices && c->projects && c->profiles && !c->details == !s->details && !c->models == !s->models &&
        !c->model == !s->model && !c->jobs == !s->jobs && !c->job == !s->job && !c->plan == !s->plan &&
        !c->site == !s->site)
        return c;
    status_free(c);
    return NULL;
}

/* -------------------------------------------------------- the passwords */

/* the one given for the profile; "": none */
static const char *password_for(const lab_backend *b, const char *profile) {
    const kept_password *k;
    for (k = b->passwords; k; k = k->next)
        if (!strcmp(k->profile, lab_or_none(profile))) return k->password;
    return "";
}

static void forget_password(lab_backend *b, const char *profile) {
    kept_password **at = &b->passwords, *k;
    while ((k = *at) != NULL && strcmp(k->profile, lab_or_none(profile))) at = &k->next;
    if (!k) return;
    *at = k->next;
    free(k->profile);
    lab_wipe_free(k->password);
    free(k);
}

/* (whole; without memory for it, it is asked for again) */
static void keep_password(lab_backend *b, const char *profile, const char *password) {
    kept_password *k = calloc(1, sizeof *k);
    if (k && lab_copy_text(&k->profile, lab_or_none(profile)) && lab_copy_text(&k->password, lab_or_none(password))) {
        forget_password(b, k->profile); /* (profile may be the name in the one that is forgotten) */
        k->next = b->passwords;
        b->passwords = k;
        return;
    }
    forget_password(b, profile);
    if (k) {
        free(k->profile);
        lab_wipe_free(k->password);
    }
    free(k);
}

/* the login is the same, on the same server */
static int same_login(const lab_profile_values *a, const lab_profile_values *b) {
    return !strcmp(a->host, b->host) && !strcmp(a->port, b->port) && !strcmp(lab_or_none(a->user), lab_or_none(b->user)) &&
           !strcmp(lab_or_none(a->password), lab_or_none(b->password));
}

/* A profile was saved: the password given for it stays only with the login it was for, also under another name. */
static void move_password(lab_backend *b, const lab_profile_values *was, const lab_profile_values *now) {
    char *password = NULL;
    int kept = lab_copy_text(&password, password_for(b, was->name));
    forget_password(b, was->name);
    forget_password(b, now->name);
    if (kept && password[0] && same_login(was, now)) keep_password(b, now->name, password);
    lab_wipe_free(password);
}

/* ------------------------------------------------------------- to the UI */

/* take the first out of a list; NULL: it is empty */
static pending *take(pending **list) {
    pending *x = *list;
    if (!x) return NULL;
    *list = x->next;
    x->next = NULL;
    return x;
}

/* put x, and what follows it, at the end of a list */
static void append(pending **list, pending *x) {
    while (*list) list = &(*list)->next;
    *list = x;
}

static pending *reversed(pending *list) {
    pending *out = NULL, *x;
    while ((x = take(&list)) != NULL) {
        x->next = out;
        out = x;
    }
    return out;
}

/* on the window's loop */
static void deliver(void *user) {
    lab_backend *b = user;
    session *n = b->now;
    lab_status *s;
    pending *made, *x;
    SDL_LockMutex(n->mutex);
    s = n->next;
    n->next = NULL;
    made = n->made;
    n->made = NULL;
    SDL_UnlockMutex(n->mutex);
    if (s && s->plan && s->plan->is_change) { /* only what changed: into the plan that the window has */
        lab_plan *base = b->shown ? b->shown->plan : NULL;
        if (base && !lab_plan_apply(base, s->plan)) {
            s->plan = base;
            b->shown->plan = NULL;
        } else { /* (it is not of that plan: the next status brings it whole) */
            lab_plan_free(s->plan);
            s->plan = NULL;
            status_free(s);
            s = NULL;
            SDL_LockMutex(n->mutex);
            n->want_whole = 1;
            SDL_UnlockMutex(n->mutex);
        }
    }
    if (s && s->ask_password) forget_password(b, s->profile); /* the one that was refused */
    if (s) { /* (else an earlier call took it, or another session posted this one) */
        int had_plan = b->shown && b->shown->plan && b->shown->plan->count;
        b->fn(s, b->user);
        status_free(b->shown);
        b->shown = s;
        if (had_plan && !(s->plan && s->plan->count)) { /* (the monitor's plan is left) */
            lab_give_back_memory();
            b->give_back = 1;
        } else if (b->give_back) {
            b->give_back = 0;
            lab_give_back_memory();
        }
    }
    while ((x = take(&made)) != NULL) {
        if (x->worked && x->change.kind == LAB_CHANGE_PASSWORD && b->shown && (!x->name[0] ||
            !strcmp(x->name, b->shown->user)) && !strcmp(b->shown->signed_in, "password"))
            keep_password(b, b->shown->profile, x->value);
        if (x->fn) x->fn(x->worked ? NULL : x->error ? x->error : "Out of memory", x->user);
        memset(x->value, 0, strlen(x->value)); /* (it may be a password) */
        free(x->error);
        free(x);
    }
    if (b->shown) memset(b->shown->secret, 0, sizeof b->shown->secret); /* (who asked for it has it) */
}

/* a copy of a login (NULL: none, or no memory), and one freed */
static lab_config *config_copy(const lab_config *c) {
    lab_config *x = c ? malloc(sizeof *x) : NULL;
    if (x && lab_config_copy(x, c)) {
        free(x);
        x = NULL;
    }
    return x;
}

static void config_free(lab_config *c) {
    if (c) lab_config_free(c);
    free(c);
}

static void writing_free(writing *w) {
    if (!w) return;
    lab_profile_values_free(&w->was);
    lab_profile_values_free(&w->now);
    lab_fault_free(&w->fault);
    lab_wipe_free(w->line); /* (it may have a token in it) */
    free(w->first);
    free(w);
}

/* The plan of a status that is not delivered yet takes in a newer one's change; 0: it is the newer's now, -1: no memory */
static int join_plans(lab_status *older, lab_status *newer) {
    lab_plan *was = older->plan;
    if (!was) return -1; /* (none: the status before it had none, and the thread sends it whole then) */
    if (was->is_change) return lab_plan_join(was, newer->plan);
    if (lab_plan_apply(was, newer->plan)) return -1;
    newer->plan = was;
    older->plan = NULL;
    return 0;
}

/* on the thread; once the session is stopped, the window is not touched. Of a plan that the window has, the status
 * brings only the stages that changed since (a plan of 129 stages is not copied for each look). */
static void show(session *n, lab_status *s) {
    lab_plan *own = s->plan, *part = NULL;
    lab_status *copy;
    int whole;
    SDL_LockMutex(n->mutex);
    whole = n->want_whole || !own || own->serial != n->plan_sent;
    n->want_whole = 0;
    SDL_UnlockMutex(n->mutex);
    if (!whole && (part = lab_plan_change(own)) == NULL) whole = 1;
    s->plan = part ? NULL : own;
    copy = status_copy(s);
    s->plan = own;
    if (!copy) { /* no memory: the next one, then, whole */
        lab_plan_free(part);
        n->plan_sent = 0;
        return;
    }
    if (part) copy->plan = part;
    else if (own) lab_plan_settle(own);
    n->plan_sent = own ? own->serial : 0;
    SDL_LockMutex(n->mutex);
    if (n->next && part && join_plans(n->next, copy)) { /* (the window takes the one before, and then a whole one) */
        status_free(copy);
        n->want_whole = 1;
        SDL_UnlockMutex(n->mutex);
        n->plan_sent = 0;
        return;
    }
    status_free(n->next);
    n->next = copy;
    append(&n->made, n->finished);
    n->finished = NULL;
    if (!n->stop) nodis_window_post(n->win, deliver, n->backend);
    SDL_UnlockMutex(n->mutex);
}

/* ------------------------------------------------------------- the thread */

/* when the jobs that the UI shows, but for Home's, are looked at next */
static unsigned long long next_watch(const session *n, const lab_status *s) {
    int is_one = s->job || s->plan;
    if (!lab_jobs_are_busy(s)) return NEVER;
    return lab_clock() + (unsigned long long)(is_one && n->job_ms > WATCH_MS ? WATCH_MS : n->job_ms);
}

static wake wait_for_anything(session *n, unsigned long long check, const lab_status *s, int busy) {
    int on_server = s->connection == LAB_CONNECTION_CONNECTED && !s->local;
    unsigned long long now = lab_clock(), jobs = busy ? now + (unsigned long long)n->job_ms : NEVER, until;
    unsigned long long watch = next_watch(n, s);
    wake w;
    SDL_LockMutex(n->mutex);
    for (;; now = lab_clock()) {
        if (n->look) jobs = now;
        n->look = 0;
        until = check;
        if (n->follow && on_server && jobs < until) until = jobs;
        if (on_server && watch < until) until = watch;
        if (n->stop) w = WAKE_STOP;
        else if (n->asked) w = n->asked;
        else if (n->changes) w = WAKE_ASKED;
        else if (n->list) w = WAKE_LIST;
        else if (n->opened && s->connection == LAB_CONNECTION_CONNECTED) w = WAKE_OPEN;
        else if (now >= until) w = until == check ? WAKE_CHECK : WAKE_JOBS;
        else {
            SDL_WaitConditionTimeout(n->changed, n->mutex,
                                     (Sint32)(until - now < LONGEST_WAIT_MS ? until - now : LONGEST_WAIT_MS));
            continue;
        }
        break;
    }
    if (w == n->asked) n->asked = WAKE_NOT;
    if (w == WAKE_LIST) n->list = 0;
    SDL_UnlockMutex(n->mutex);
    return w;
}

static void list_profiles(lab_status *s) {
    char *path = lab_config_path(), *first = lab_config_default();
    lab_profiles_free(s->profiles, s->profile_count);
    s->profiles = NULL;
    s->profile_count = path ? lab_config_profiles(path, &s->profiles) : 0;
    lab_held_set(&s->default_profile, lab_or_none(first));
    free(first);
    free(path);
}

/* Wait until something is to do; at the time `check` it is a check. busy: the jobs are looked at before. */
static wake wait_until(session *n, unsigned long long check, lab_status *s, int busy) {
    wake w;
    while ((w = wait_for_anything(n, check, s, busy)) == WAKE_LIST) {
        list_profiles(s);
        s->ask_password = 0; /* (the user was asked) */
        show(n, s);
    }
    return w;
}

/* why it is not connected, whole (without memory for it, nothing is said) */
/* ("": none) */
static void say_error(lab_status *s, const char *text) {
    if (text && *text) {
        lab_say(&s->error, "%s", text);
        return;
    }
    free(s->error);
    s->error = NULL;
}

static void checked(lab_status *s) {
    s->connection = LAB_CONNECTION_CONNECTED;
    free(s->error);
    s->error = NULL;
    s->retry_ms = 0;
}

/* where the password of a login comes from */
typedef enum password_source {
    PASSWORD_ELSEWHERE = 0, /* from where the profile says; or it is a login with a token */
    PASSWORD_GIVEN,         /* the user gave it for this run */
    PASSWORD_SAVED          /* the profile has it */
} password_source;

static lab_failure kind_of(const lab_server *v, const nmzp_error *e, password_source source) {
    if (e->code == NMZP_E_UNAUTHORIZED)
        return source == PASSWORD_SAVED ? LAB_FAILURE_SAVED_PASSWORD : LAB_FAILURE_REFUSED;
    if (e->code == NMZP_E_TOO_MANY_FAILURES) return LAB_FAILURE_REFUSED;
    if (e->code > 0) return LAB_FAILURE_ERROR;
    return v->answered ? LAB_FAILURE_NO_LOGIN : LAB_FAILURE_UNREACHED;
}

static void failed(lab_status *s, lab_failure failure, const nmzp_error *e, unsigned long long retry_ms) {
    s->connection = LAB_CONNECTION_NONE;
    s->failure = failure;
    lab_error_copy(e, &s->error);
    s->retry_ms = retry_ms;
}

/* The login must be another one, or must wait: a server that refused one refuses it again, and locks out who fails too
 * often (by default 20 times in 10 minutes from one address, all its users with it). So only the user has it tried
 * again. */
static int is_about_login(const lab_server *v, const nmzp_error *e) {
    return e->code == NMZP_E_UNAUTHORIZED || e->code == NMZP_E_TOO_MANY_FAILURES || v->needs_login;
}

/* how long to wait after a check that ended with e, when it is not about the login */
static unsigned long long pause_after(const session *n, const nmzp_error *e) {
    unsigned long long ms = (unsigned long long)n->check_ms, locked = (unsigned long long)e->retry_after_s * 1000;
    return ms > locked ? ms : locked;
}

/* what the UI wants changed next; NULL: nothing, or the session stops */
static pending *next_change(session *n) {
    pending *x;
    SDL_LockMutex(n->mutex);
    x = n->stop ? NULL : take(&n->changes);
    SDL_UnlockMutex(n->mutex);
    return x;
}

/* `project use` has remembered the project for the profile: from now on it is used. */
/* the command remembered it (client.state); Lab's own connection asks in it from now on too */
static void use_project(session *n, lab_server *v, pending *x) {
    n->used = 1;
    snprintf(n->project, sizeof n->project, "%s", x->change.name);
    if (v) lab_config_set(&v->project, x->change.name); /* (whole; without memory, the one before stays) */
}

/* The user's own password is another one now: it is that for all connections of this run. */
static void renew_password(session *n, lab_server *v, const lab_status *s, const lab_change *c) {
    if ((c->name[0] && strcmp(c->name, s->user)) || strcmp(s->signed_in, "password")) return;
    lab_server_renew(v, s->user, c->value);
    SDL_LockMutex(n->mutex); /* (whole: round 5c cut it at 511 bytes; without memory, the user is asked again) */
    lab_config_set(&n->password, c->value);
    if (n->errand.login) lab_config_set(&n->errand.login->password, c->value);
    SDL_UnlockMutex(n->mutex);
}

static void set_loaded(session *n, const char *name, const char *project) {
    snprintf(n->loaded, sizeof n->loaded, "%s", name);
    snprintf(n->loaded_in, sizeof n->loaded_in, "%s", project);
}

/* `name` is one of the names, one in each line (a delete's) */
static int is_named(const char *names, const char *name) {
    size_t n = strlen(name);
    while (n && *names) {
        size_t k = strcspn(names, "\n");
        if (k == n && !strncmp(names, name, n)) return 1;
        names += k + (names[k] != '\0');
    }
    return 0;
}

/* The loaded model goes with a change that is made, as the neuromz program's current one: a new name is its too, and
 * one that is deleted is not loaded any more. */
static void follow_change(session *n, const char *project, const lab_change *c) {
    size_t base = strlen(c->name);
    if (c->project[0] && strcmp(c->project, project)) return; /* (the loaded one is in the project in use) */
    if (c->kind == LAB_CHANGE_LOAD) set_loaded(n, c->name, project);
    if (c->kind == LAB_CHANGE_UNLOAD) set_loaded(n, "", "");
    if (c->kind == LAB_CHANGE_DELETE_MODEL && !c->flag && is_named(c->name, n->loaded)) set_loaded(n, "", "");
    if (c->kind == LAB_CHANGE_RENAME && !strncmp(n->loaded, c->name, base) && strchr("@", n->loaded[base])) {
        char name[sizeof n->loaded];
        snprintf(name, sizeof name, "%s%s", c->other, n->loaded + base);
        set_loaded(n, name, project);
    }
}

/* It is there no more when another project is in use, or when somebody else deleted it: the list of the models tells
 * that while it is read. */
static void check_loaded(session *n, lab_status *s) {
    const lab_models *m = s->models;
    size_t i = 0;
    if (s->connection == LAB_CONNECTION_CONNECTED && strcmp(n->loaded_in, s->role_project)) set_loaded(n, "", "");
    while (m && i < m->count && strcmp(m->all[i].name, n->loaded)) i++;
    if (m && !m->error && i == m->count) set_loaded(n, "", "");
    snprintf(s->loaded, sizeof s->loaded, "%s", n->loaded);
}

/* Make the change, by the neuromz program's command for it (v is NULL without a server). It is told with the next
 * status shown, never one from before. */
static void make_change(session *n, lab_server *v, lab_status *s, pending *x, nmzp_error *e) {
    lab_changed done = {0};
    lab_login l;
    char *password = NULL;
    int is_file = !v && s->local &&
                  (lab_change_is_of_file(x->change.kind) || lab_change_is_of_collection(x->change.kind));
    if (!is_file && !v && x->change.kind != LAB_CHANGE_UNLOAD) {
        x->worked = 0;
        lab_say(&x->error, "There is no connection to a server");
        append(&n->finished, x);
        return;
    }
    /* Lab's own connection first: a login that the server refuses is tried once (e tells the check that follows), and
     * the program is not sent to try it again */
    if (v && x->change.kind != LAB_CHANGE_UNLOAD && lab_server_connect(v, e)) {
        x->worked = 0;
        lab_error_copy(e, &x->error);
        append(&n->finished, x);
        return;
    }
    SDL_LockMutex(n->mutex); /* (the login's password: from where the profile says, or what the user gave) */
    if (n->errand.login) lab_copy_text(&password, n->errand.login->password); /* (without memory: none) */
    SDL_UnlockMutex(n->mutex);
    l.profile = lab_or_none(n->profile);
    l.password = lab_or_none(password);
    l.config = NULL;
    x->worked = x->change.kind == LAB_CHANGE_UNLOAD || !lab_change_run(&l, v ? v->project : "", is_file, &x->change,
                                                                         &done);
    lab_wipe_free(password);
    if (!x->worked) lab_say(&x->error, "%s", lab_or_none(done.error));
    free(done.error);
    if (is_file) {
        if (lab_change_deletes(x->change.kind)) lab_deletion_set(&s->deletion, &done.deletion); /* (round 6d) */
        lab_deletion_let_go(&done.deletion);
        append(&n->finished, x);
        return;
    }
    if (x->worked && x->change.kind == LAB_CHANGE_USE) use_project(n, v, x);
    if (x->worked) follow_change(n, s->role_project, &x->change);
    if (x->worked && x->change.kind == LAB_CHANGE_PASSWORD) renew_password(n, v, s, &x->change);
    if (x->worked && x->change.kind == LAB_CHANGE_PRUNE) s->pruned = done.pruned;
    if (x->worked && s->plan && (x->change.kind == LAB_CHANGE_PAUSE_BATCH || x->change.kind == LAB_CHANGE_RESUME_BATCH ||
                                 x->change.kind == LAB_CHANGE_PAUSE || x->change.kind == LAB_CHANGE_RESUME))
        s->plan->is_stale = 1; /* (its stages that wait changed too, and the look at it follows only the one that works) */
    if (x->worked && x->change.kind == LAB_CHANGE_CREATE_BATCH) memcpy(s->made, done.made, sizeof s->made);
    if (x->worked && x->change.kind == LAB_CHANGE_RELEASE) s->released = done.released;
    if (lab_change_deletes(x->change.kind)) lab_deletion_set(&s->deletion, &done.deletion); /* (also of one that failed) */
    lab_deletion_let_go(&done.deletion);
    if (x->worked && x->change.kind == LAB_CHANGE_CREATE_TOKEN) memcpy(s->secret, done.secret, sizeof s->secret);
    memset(done.secret, 0, sizeof done.secret);
    if (x->worked && x->change.kind == LAB_CHANGE_SET && s->model) { /* to read again */
        free(s->model->told);
        s->model->told = NULL;
    }
    append(&n->finished, x);
}

/* Make it, and all that were asked for together with it. Once the connection is lost, the rest are not tried. Returns
 * the last one. */
static pending *make_changes(session *n, lab_server *v, lab_status *s, pending *x, nmzp_error *e) {
    pending *next;
    make_change(n, v, s, x, e);
    while (x->goes_on && (next = next_change(n)) != NULL) {
        if (v && !lab_server_is_connected(v) && !x->worked) {
            lab_copy_text(&next->error, x->error);
            append(&n->finished, next);
        } else {
            make_change(n, v, s, next, e);
        }
        x = next;
    }
    return x;
}

/* A project was created: that went well if it is in the status, which the UI shows next. A login may create a project
 * without being a member of it, so that its server does not list it. */
static void look_for_project(pending *x, const lab_status *s) {
    const char *name = x->change.name;
    size_t i;
    for (i = 0; i < s->project_count && strcmp(s->projects[i].name, name); i++) {
    }
    if (s->connection != LAB_CONNECTION_CONNECTED)
        lab_say(&x->error, "%s is created, but then the connection failed: %s", name, lab_or_none(s->error));
    else
        lab_say(&x->error, "%s is created, but the server does not show it to %s with this login. An admin of the "
                           "server can change that", name, s->user);
    x->worked = s->connection == LAB_CONNECTION_CONNECTED && i < s->project_count;
}

/* It is the plan that is wanted, and a stage of it works: the look at the jobs follows it (its batch is not read
 * again here). */
static int is_followed(const lab_plan *p, const lab_jobs_wanted *of) {
    size_t i;
    if (!p || p->error || p->is_stale || strcmp(p->model, of->model) || strcmp(p->project, of->project) ||
        (of->batch[0] && strcmp(p->batch, of->batch)))
        return 0;
    for (i = 0; i < p->count; i++)
        if (!lab_job_has_ended(p->stages[i].job.state)) return 1;
    return 0;
}

/* Read the jobs that the UI shows, but for Home's. */
static int read_jobs(lab_server *v, const lab_jobs_wanted *w, lab_status *s, nmzp_error *e) {
    lab_jobs *jobs = NULL;
    lab_job_details *job = NULL;
    lab_plan *plan = NULL;
    lab_jobs_wanted of = *w;
    int keep;
    if (!of.project[0]) snprintf(of.project, sizeof of.project, "%s", s->role_project);
    keep = w->model[0] && is_followed(s->plan, &of);
    if ((w->list && lab_server_jobs(v, s->role_project, w->everywhere, &jobs, e)) ||
        (w->job[0] && lab_server_job(v, w->job, s->job, &job, e)) ||
        (w->model[0] && !keep && lab_server_plan(v, &of, s->plan, &plan, e))) {
        lab_jobs_free(jobs);
        lab_job_details_free(job);
        return -1;
    }
    if (!w->list && s->jobs && !strcmp(s->jobs->project, s->role_project) && s->jobs->is_everywhere == w->everywhere)
        jobs = s->jobs; /* (not shown now: the last one stays for when it is again) */
    else lab_jobs_free(s->jobs);
    lab_job_details_free(s->job);
    if (keep) plan = s->plan;
    else lab_plan_free(s->plan);
    s->jobs = jobs;
    s->job = job;
    s->plan = plan;
    return 0;
}

/* The models of the project in use, from all about it that was just read when that is the same project (not asked
 * again). 0 = they are in *out (NULL: it is another project, or it was refused) */
static int models_of_details(const lab_details *d, const char *project, lab_models **out, nmzp_error *e) {
    lab_models *m;
    *out = NULL;
    if (!d || d->error || strcmp(d->name, project)) return 0;
    if (!(m = calloc(1, sizeof *m))) return lab_no_memory(e);
    snprintf(m->project, sizeof m->project, "%s", project);
    if (d->model_count && !(m->all = lab_copy_of(d->models, d->model_count * sizeof *d->models))) {
        free(m);
        return lab_no_memory(e);
    }
    m->count = d->model_count;
    *out = m;
    return 0;
}

/* A model that is opened now shows at once, with what the list of models tells of it (its versions, its sizes), before
 * all about it is read: its structure and its settings (that the server reads from its whole file), and its jobs
 * (round 5e: the page showed nothing for seconds before). The window takes the status as it is, which stays the same. */
static void show_quickly(session *n, lab_status *s, lab_details *details, lab_models *models, const char *name) {
    lab_details *was_details = s->details;
    lab_models *was_models = s->models;
    lab_model *was = s->model, *quick;
    if (s->connection != LAB_CONNECTION_CONNECTED || s->plan || (was && !was->error && !strcmp(was->name, name)))
        return; /* (it shows already; a plan's status goes in parts, which this would mix up) */
    if (!(quick = lab_server_model_quick(models, name))) return; /* (not in the list: the server says why, next) */
    s->details = details;
    s->models = models;
    s->model = quick;
    show(n, s);
    s->details = was_details;
    s->models = was_models;
    s->model = was;
    lab_model_free(quick);
}

/* Read what the UI shows besides: all about the project that is open, the models, all about one of them, the jobs. */
static int read_open(session *n, lab_server *v, lab_status *s, nmzp_error *e) {
    wanted open = {0};
    lab_details *details = NULL;
    lab_models *models = NULL;
    lab_model *model = NULL;
    lab_site *site = NULL;
    int failed;
    SDL_LockMutex(n->mutex);
    open_copy(&open, &n->open);
    n->opened = 0;
    SDL_UnlockMutex(n->mutex);
    failed = (open.project[0] && lab_server_details(v, open.project, &details, e)) ||
             (open.models && models_of_details(details, s->role_project, &models, e)) ||
             (open.models && !models && lab_server_models(v, s->role_project, &models, e));
    if (!failed && open.models && lab_or_none(open.model)[0]) show_quickly(n, s, details, models, open.model);
    failed = failed ||
             (open.models && lab_or_none(open.model)[0] && lab_server_model(v, models, open.model, s->model, &model, e)) ||
             (open.site && lab_server_site(v, s, open.user, &site, e)) ||
             read_jobs(v, &open.jobs, s, e);
    open_let_go(&open);
    if (failed) {
        lab_details_free(details);
        lab_models_free(models);
        lab_model_free(model);
        lab_site_free(site);
        return -1;
    }
    lab_details_free(s->details);
    lab_models_free(s->models);
    lab_model_free(s->model);
    lab_site_free(s->site);
    s->site = site;
    s->details = details;
    s->models = models;
    s->model = model;
    return 0;
}

/* The same on this computer, where that is a model at most. */
static void read_here(session *n, const lab_config *c, lab_status *s) {
    wanted open = {0};
    char *path;
    SDL_LockMutex(n->mutex);
    open_copy(&open, &n->open);
    n->opened = 0;
    SDL_UnlockMutex(n->mutex);
    lab_model_free(s->model);
    lab_site_free(s->site);
    s->site = open.site ? lab_site_here(c, s) : NULL;
    path = open.models && lab_or_none(open.model)[0] ? lab_trainer_find(lab_or_none(open.folder), open.model) : NULL;
    s->model = path ? lab_model_of_file(path, open.model) : NULL;
    free(path);
    open_let_go(&open);
}

/* Look at the jobs that the UI shows. */
static int look_at_jobs(session *n, lab_server *v, lab_status *s, nmzp_error *e) {
    int follow;
    SDL_LockMutex(n->mutex);
    follow = n->follow;
    SDL_UnlockMutex(n->mutex);
    return (follow && lab_server_check_jobs(v, s, e)) || lab_server_follow_jobs(v, s, e) ? -1 : 0;
}

/* Check, look at the jobs or at what is open, or for this computer read its devices. *e: how the request before it
 * ended; when that was with a refused login, it is not sent again. */
static int look(session *n, const lab_config *c, lab_server *v, lab_status *s, wake why, nmzp_error *e) {
    if (e->code == NMZP_E_UNAUTHORIZED) return -1;
    nmzp_error_clear(e);
    if (why == WAKE_JOBS) return look_at_jobs(n, v, s, e);
    if (!s->local) return (why != WAKE_OPEN && lab_server_check(v, s, e)) || read_open(n, v, s, e) ? -1 : 0;
    if (why != WAKE_OPEN) lab_devices_read(c, s);
    read_here(n, c, s);
    return 0;
}

/* Get the password of c's user: from where the profile says, or else what the user gave. As lab_config_password. */
static int find_password(session *n, lab_config *c, password_source *source, char **why) {
    int is_renewed, failed = 0;
    const char *user = lab_or_none(c->user), *token = lab_or_none(c->token);
    free(*why);
    *why = NULL;
    SDL_LockMutex(n->mutex);
    /* (given, or changed, in this run) */
    is_renewed = !n->errand.test && user[0] && !token[0] && lab_or_none(n->password)[0];
    if (is_renewed) failed = lab_config_set(&c->password, n->password);
    SDL_UnlockMutex(n->mutex);
    if (is_renewed) {
        *source = PASSWORD_GIVEN;
        return failed ? lab_say(why, "out of memory"), -1 : 0;
    }
    /* (with a token, that is the login: the client library takes it first) */
    *source = user[0] && lab_or_none(c->password)[0] && !token[0] ? PASSWORD_SAVED : PASSWORD_ELSEWHERE;
    return user[0] ? lab_config_password(c, why) : 0;
}

/* The server refused what the user gave: it is not tried again. */
static void drop_password(session *n, lab_status *s) {
    SDL_LockMutex(n->mutex);
    lab_wipe_free(n->password);
    n->password = NULL;
    SDL_UnlockMutex(n->mutex);
    s->ask_password = 1;
}

/* Note how a check with c's login ended, at the time `when`. 1 = it is one that was refused, now or before. */
static int note_login(session *n, const lab_config *c, int failure, const nmzp_error *e, unsigned long long when) {
    char *error = NULL;
    int found;
    if (!failure) lab_refusals_remove(n->refusals, c);
    if (!failure) return 0;
    if (e->code != NMZP_E_UNAUTHORIZED) {
        found = lab_refusals_find(n->refusals, c, &when, &error);
        free(error);
        return found;
    }
    lab_error_copy(e, &error);
    lab_refusals_add(n->refusals, c, when, lab_or_none(error));
    free(error);
    return 1;
}

/* Check again and again, until it stops, or is asked while there is no connection. */
static wake run_checks(session *n, const lab_config *c, lab_server *v, lab_status *s, password_source source) {
    unsigned long long check = 0, pause;
    wake why = WAKE_CHECK;
    nmzp_error e = {0};
    int failure, refused;
    int busy = 0; /* a job was seen since the last check: a plan's next stage takes a moment to start */
    do {
        pending *x = next_change(n);
        int is_check; /* of everything */
        nmzp_error_clear(&e);
        if (x) x = make_changes(n, v, s, x, &e);
        if (x) why = WAKE_ASKED; /* the projects are looked at, too */
        is_check = why != WAKE_JOBS && why != WAKE_OPEN;
        failure = look(n, c, v, s, why, &e);
        s->last_checked = lab_clock();
        refused = note_login(n, c, failure, &e, s->last_checked);
        pause = refused || (failure && is_about_login(v, &e)) ? 0 : pause_after(n, &e); /* (0: only when asked) */
        if (failure && source == PASSWORD_GIVEN && e.code == NMZP_E_UNAUTHORIZED) drop_password(n, s);
        if (failure) failed(s, kind_of(v, &e, source), &e, pause);
        else checked(s);
        if (is_check || failure) check = pause ? lab_clock() + pause : NEVER;
        busy = s->running || (busy && !is_check);
        if (x && x->worked && x->change.kind == LAB_CHANGE_CREATE) look_for_project(x, s);
        check_loaded(n, s);
        show(n, s);
        memset(s->secret, 0, sizeof s->secret); /* (told once) */
        why = wait_until(n, check, s, busy);
    } while (why != WAKE_STOP &&
             ((why != WAKE_ASKED && why != WAKE_RETRY) || s->connection == LAB_CONNECTION_CONNECTED));
    nmzp_error_clear(&e);
    return why;
}

/* It cannot even try, or does not, for the status's reason since `when`: wait until it is asked to. */
static wake run_nothing(session *n, lab_status *s, lab_failure failure, unsigned long long when) {
    pending *x = next_change(n);
    s->connection = LAB_CONNECTION_NONE;
    s->failure = failure;
    s->last_checked = when;
    if (x) make_changes(n, NULL, s, x, NULL);
    show(n, s);
    return wait_until(n, NEVER, s, 0);
}

/* for a download, which connects by itself */
static void keep_login(session *n, const lab_config *c) {
    lab_config *copy = config_copy(c);
    SDL_LockMutex(n->mutex);
    config_free(n->errand.login);
    n->errand.login = copy;
    SDL_UnlockMutex(n->mutex);
}

static wake run_profile(session *n, lab_config *c, lab_status *s, wake why) {
    lab_server *v;
    unsigned long long when;
    password_source source;
    char *error = NULL; /* (the command layer's words, whole) */
    int missing;
    if (c->local) return run_checks(n, c, NULL, s, PASSWORD_ELSEWHERE);
    missing = find_password(n, c, &source, &error);
    say_error(s, error);
    free(error);
    s->ask_password = missing > 0;
    if (missing) return run_nothing(n, s, LAB_FAILURE_NO_LOGIN, lab_clock());
    if (why != WAKE_RETRY && lab_refusals_find(n->refusals, c, &when, &s->error))
        return run_nothing(n, s, source == PASSWORD_SAVED ? LAB_FAILURE_SAVED_PASSWORD : LAB_FAILURE_REFUSED, when);
    v = malloc(sizeof *v);
    if (!v) {
        say_error(s, "out of memory");
        return run_nothing(n, s, LAB_FAILURE_UNREACHED, lab_clock());
    }
    if (lab_server_init(v, c)) {
        free(v);
        say_error(s, "out of memory");
        return run_nothing(n, s, LAB_FAILURE_UNREACHED, lab_clock());
    }
    keep_login(n, c);
    why = run_checks(n, c, v, s, source);
    lab_server_close(v);
    free(v);
    return why;
}

/* on the thread of a test: how it ends, in words; 1 = it works */
static int try_once(session *n, lab_config *c, lab_server *v, lab_status *s, char **out) {
    nmzp_error e = {0};
    password_source source;
    char *why = NULL; /* (the command layer's words, whole) */
    int failure;
    if (c->local) {
        lab_say(out, "This computer: there is no server to connect to");
        return 1;
    }
    if (find_password(n, c, &source, &why)) {
        lab_say(out, "%s", lab_or_none(why));
        free(why);
        return 0;
    }
    free(why);
    if (lab_server_init_unsaved(v, c)) {
        lab_say(out, "Out of memory");
        return 0;
    }
    failure = lab_server_hello(v, s, &e);
    if (failure) lab_error_copy(&e, out);
    else lab_say(out, "It works: %s %s, as %s", s->server, s->version, s->user);
    nmzp_error_clear(&e);
    lab_server_close(v);
    return !failure;
}

/* The errand is done: call `deliver_it` on the window's loop. */
static void end_errand(session *n, int works, const char *outcome, nodis_post_fn deliver_it) {
    SDL_LockMutex(n->mutex);
    lab_say(&n->outcome, "%s", outcome);
    n->works = works;
    n->over = 1;
    if (!n->stop) nodis_window_post(n->win, deliver_it, n->backend);
    SDL_UnlockMutex(n->mutex);
}

static void deliver_test(void *user);

static void run_test(session *n) {
    char *out = NULL;
    lab_server *v = malloc(sizeof *v);
    lab_status *s = calloc(1, sizeof *s);
    int works = v && s && try_once(n, n->errand.test, v, s, &out);
    free(v);
    status_free(s);
    end_errand(n, works, out ? out : "Out of memory", deliver_test);
    free(out);
}

static void deliver_download(void *user);

/* on the thread of a download */
static int report(long long done, long long size, void *user) {
    session *n = user;
    int stop;
    SDL_LockMutex(n->mutex);
    n->done = done;
    n->size = size;
    stop = n->stop;
    if (!stop && lab_clock() >= n->reported + PROGRESS_MS) {
        n->reported = lab_clock();
        nodis_window_post(n->win, deliver_download, n->backend);
    }
    SDL_UnlockMutex(n->mutex);
    return stop;
}

static void run_download(session *n) {
    char *why = NULL;
    int works = !lab_download_run(n->errand.login, n->errand.download, report, n, &why);
    end_errand(n, works, works || why ? lab_or_none(why) : "Out of memory", deliver_download);
    free(why);
}

static void deliver_check(void *user);
static void deliver_made(void *user);

/* on the thread of an upload */
static int report_sent(const lab_sent *s, void *user) {
    session *n = user;
    int stop;
    long long size = s->state == LAB_SENT_ASKING ? 0 : s->size; /* (0: that is over) */
    SDL_LockMutex(n->mutex);
    n->done = s->done;
    n->size = size;
    stop = n->stop;
    if (!stop && (!size || lab_clock() >= n->reported + PROGRESS_MS)) {
        n->reported = lab_clock();
        nodis_window_post(n->win, deliver_made, n->backend);
    }
    SDL_UnlockMutex(n->mutex);
    return stop;
}

/* on the thread of an errand: the bytes that the layer reads or sends, as Lab tells them */
static void on_bytes(const nmzc_progress *p, void *user) {
    lab_sent s;
    if (lab_layer_sent(p, &s)) report_sent(&s, user);
}

/* the same: it shall stop */
static int is_stopped(void *user) {
    session *n = user;
    int stop;
    SDL_LockMutex(n->mutex);
    stop = n->stop || n->interrupt;
    SDL_UnlockMutex(n->mutex);
    return stop;
}

static void run_making(session *n) {
    making *m = n->errand.making;
    char *why = NULL;
    int works = 1;
    lab_layer_calls calls = {0};
    calls.user = n;
    calls.progress = on_bytes;
    calls.stop = is_stopped;
    if (m->is_check) lab_check_run(&m->wish, &m->known, &m->checked);
    else works = !lab_create_run(n->errand.login, lab_or_none(n->errand.login->project), &m->wish, &calls, m->name, &m->part,
                                    &m->explained, &why);
    end_errand(n, works, works || why ? lab_or_none(why) : "Out of memory", m->is_check ? deliver_check : deliver_made);
    free(why);
}

static void deliver_startable(void *user);
static void deliver_started(void *user);
static void deliver_trained(void *user);

/* on the thread of a training that a server gets */
static int report_sending(const lab_sent *s, void *user) {
    session *n = user;
    attempt *x = n->errand.attempt;
    int stop, is_other;
    SDL_LockMutex(n->mutex);
    is_other = s->state != x->sent_now.state;
    x->sent_now = *s;
    stop = n->stop;
    if (!stop && (is_other || lab_clock() >= n->reported + PROGRESS_MS)) {
        n->reported = lab_clock();
        nodis_window_post(n->win, deliver_started, n->backend);
    }
    SDL_UnlockMutex(n->mutex);
    return stop;
}

static void on_sending_bytes(const nmzc_progress *p, void *user) {
    lab_sent s;
    if (lab_layer_sent(p, &s)) report_sending(&s, user);
}

/* on the thread of a training here */
static int report_running(const lab_local_run *run, void *user) {
    session *n = user;
    lab_local_run *now = &n->errand.attempt->run_now;
    int stop, is_other;
    SDL_LockMutex(n->mutex);
    is_other = strcmp(lab_or_none(run->live.phase), lab_or_none(now->live.phase)) ||
               strcmp(lab_or_none(run->log), lab_or_none(now->log));
    if (lab_local_run_copy(now, run)) lab_live_set(&now->live, &run->live); /* (no memory for its log: the figures go) */
    stop = n->stop;
    if (!stop && (is_other || lab_clock() >= n->reported + PROGRESS_MS)) {
        n->reported = lab_clock();
        nodis_window_post(n->win, deliver_trained, n->backend);
    }
    stop = stop || n->halt;
    SDL_UnlockMutex(n->mutex);
    return stop;
}

static void run_attempt(session *n) {
    attempt *x = n->errand.attempt;
    char *why = NULL;
    int works = 1;
    if (x->kind == ATTEMPT_CHECK) {
        lab_training_check(x->wish, &x->checked);
        end_errand(n, 1, "", deliver_startable);
    } else if (x->kind == ATTEMPT_SUBMIT) {
        lab_layer_calls calls = {0};
        calls.user = n;
        calls.progress = on_sending_bytes;
        calls.stop = is_stopped;
        works = !lab_submit_run(n->errand.login, x->wish, &calls, &x->started, &x->part, &why);
        end_errand(n, works, works || why ? lab_or_none(why) : "Out of memory", deliver_started);
    } else {
        works = !lab_trainer_run(n->errand.login, x->wish, report_running, n, &x->run, &x->part, &why);
        end_errand(n, works, works || why ? lab_or_none(why) : "Out of memory", deliver_trained);
    }
    free(why);
}

static void deliver_runnable(void *user);
static void deliver_run(void *user);
static void deliver_talk(void *user);

/* On the thread of a run. All of it gets to the UI, however long it takes until the next report: what comes before the
 * UI has taken the last one goes with that. */
static int report_run(const char *phase, const char *piece, size_t n, void *user) {
    session *s = user;
    trip *x = s->errand.trip;
    int stop, is_other;
    SDL_LockMutex(s->mutex);
    is_other = phase && strcmp(phase, lab_or_none(x->phase));
    if (is_other) lab_say(&x->phase, "%s", phase);
    if (n) lab_text_add(&x->more, piece, n);
    stop = s->stop;
    if (!stop && (is_other || n) && !s->is_posted)
        s->is_posted = nodis_window_post(s->win, deliver_run, s->backend) == NODIS_OK;
    stop = stop || s->halt;
    SDL_UnlockMutex(s->mutex);
    return stop;
}

static talk_event *new_event(lab_talk what, const char *text, size_t n) {
    talk_event *v = calloc(1, sizeof *v);
    if (!v) return NULL;
    v->what = what;
    lab_text_add(&v->text, text, n);
    return v;
}

static void add_event(talk_event **list, talk_event *v) {
    while (*list) list = &(*list)->next;
    *list = v;
}

/* the first one, to free; NULL: there is none */
static talk_event *take_event(talk_event **list) {
    talk_event *v = *list;
    if (v) *list = v->next;
    return v;
}

static void event_free(talk_event *v) {
    lab_text_free(&v->text);
    free(v);
}

/* on the thread of a chat: wait for the user's next line */
static char *next_line(void *user) {
    session *n = user;
    talk_event *v;
    char *line = NULL;
    SDL_LockMutex(n->mutex);
    while (!n->stop && !n->errand.trip->said) SDL_WaitCondition(n->changed, n->mutex);
    v = n->stop ? NULL : take_event(&n->errand.trip->said);
    SDL_UnlockMutex(n->mutex);
    if (!v) return NULL;
    lab_copy_text(&line, lab_text_of(&v->text));
    event_free(v);
    return line;
}

static int report_talk(lab_talk what, const char *text, size_t size, void *user) {
    session *n = user;
    talk_event **last;
    int stop;
    SDL_LockMutex(n->mutex);
    for (last = &n->errand.trip->happened; *last && (*last)->next;) last = &(*last)->next;
    if (*last && what == LAB_TALK_PIECE && (*last)->what == what) lab_text_add(&(*last)->text, text, size);
    else add_event(last, new_event(what, text, size));
    stop = n->stop;
    if (!stop) nodis_window_post(n->win, deliver_talk, n->backend);
    SDL_UnlockMutex(n->mutex);
    return stop;
}

static void run_trip(session *n) {
    trip *x = n->errand.trip;
    char *why = NULL;
    lab_talker with;
    int works = 1;
    if (x->kind == TRIP_CHECK) {
        lab_running_check(x->wish, &x->checked);
        end_errand(n, 1, "", deliver_runnable);
    } else if (x->kind == TRIP_RUN) {
        works = !lab_runner_run(n->errand.login, x->wish, &n->interrupt, report_run, n, &x->result, &x->part, &why);
        end_errand(n, works, works || why ? lab_or_none(why) : "Out of memory", deliver_run);
    } else {
        with.next = next_line;
        with.tell = report_talk;
        with.user = n;
        works = !lab_talk_run(n->errand.login, x->wish, &with, &x->part, &why);
        end_errand(n, works, works || why ? lab_or_none(why) : "Out of memory", deliver_talk);
    }
    free(why);
}

/* 0 = ok; -1 = *why says why not (whole, to free; NULL: no memory to say it) */
static int save_password(const writing *w, char **why) {
    lab_profile_values was = {0}, now = {0};
    int failed = lab_profile_read(lab_or_none(w->was.name), &was, why);
    if (!failed && (lab_profile_values_copy(&now, &was) || lab_config_set(&now.password, w->now.password))) {
        lab_say(why, "out of memory");
        failed = -1;
    }
    if (!failed) failed = lab_profile_save(&was, &now, why);
    lab_profile_values_free(&was);
    lab_profile_values_free(&now);
    return failed;
}

static int write_it(writing *w, char **why) {
    switch (w->kind) {
    case WRITE_PROFILE: return lab_profile_save(&w->was, &w->now, why);
    case WRITE_PASSWORD: return save_password(w, why);
    case WRITE_CORRECTION: return lab_profile_correct(lab_or_none(w->was.name), &w->fault, lab_or_none(w->line), why);
    default:
        free(w->first);
        w->first = lab_config_default();
        return lab_profile_delete(lab_or_none(w->was.name), why);
    }
}

static void deliver_writing(void *user);

static void run_writing(session *n) {
    char *why = NULL; /* (whole: round 5c had 1200 bytes, which could cut the layer's words) */
    int works = !write_it(n->errand.writing, &why);
    end_errand(n, works, works ? "" : why ? why : "Out of memory", deliver_writing);
    free(why);
}

static void deliver_export(void *user);

static void run_export(session *n) {
    exporting *x = n->errand.exporting;
    char *why = NULL;
    int works = !lab_export_run(x->what, &x->text, &why);
    end_errand(n, works, works || why ? lab_or_none(why) : "Out of memory", deliver_export);
    free(why);
}

static void deliver_chore(void *user);

/* on the thread of a chore */
static int report_chore(const lab_sent *s, void *user) {
    session *n = user;
    chore *x = n->errand.chore;
    int stop, is_other;
    SDL_LockMutex(n->mutex);
    is_other = s->state != x->sent_now.state;
    x->sent_now = *s;
    stop = n->stop;
    if (!stop && (is_other || lab_clock() >= n->reported + PROGRESS_MS)) {
        n->reported = lab_clock();
        nodis_window_post(n->win, deliver_chore, n->backend);
    }
    SDL_UnlockMutex(n->mutex);
    return stop;
}

/* (round 6d, on the chore's thread) a collect job's chunks that are cut and its items that are added, as its status
 * says them (the program's line says its bytes): ", 120 chunks cut, 118 added" into x->told, at most every
 * ASK_JOB_MS; an older server does not say them, and it is not asked again */
#define ASK_JOB_MS 500
static void ask_collect(chore *x, const lab_config *login) {
    nmzp_error e = {0};
    nmzp_val *a = NULL;
    if (x->is_unasked || x->wish->kind != LAB_CHORE_COLLECT || lab_clock() < x->asked_at + ASK_JOB_MS) return;
    x->asked_at = lab_clock();
    if (!x->server) {
        x->server = calloc(1, sizeof *x->server);
        if (!x->server || lab_server_init(x->server, login) || lab_server_connect(x->server, &e)) {
            x->is_unasked = 1;
            nmzp_error_clear(&e);
            return;
        }
    }
    if (lab_server_ask_job(x->server, x->job, 0, &a, &e)) {
        nmzp_error_clear(&e); /* (the program says what is wrong with the job) */
        return;
    }
    if (!nmzp_get(a, "chunks")) x->is_unasked = 1;
    else {
        long long chunks = lab_get_int(a, "chunks", 0), added = lab_get_int(a, "added", 0);
        snprintf(x->told, sizeof x->told, ", %lld chunk%s cut, %lld added", chunks, chunks == 1 ? "" : "s", added);
    }
    nmzp_val_free(a);
}

/* the same, from the layer; (round 6d) and the work on the files: a server's job that is followed, with its state */
static void on_chore_bytes(const nmzc_progress *p, void *user) {
    session *n = user;
    chore *x = n->errand.chore;
    lab_sent s;
    if (lab_layer_sent(p, &s)) report_chore(&s, user);
    else if (lab_layer_working(p, &s)) {
        if (x->job[0]) { /* "job j4 running: bytes 12000/48000  25%, 120 chunks cut, 118 added" */
            lab_text line = {0};
            size_t k = strlen(x->state); /* (a text that begins with the state has it once: "preparing: ...") */
            int is_working = s.fraction >= 0; /* (its bytes: not while it prepares) */
            if (is_working) ask_collect(x, n->errand.login);
            else x->told[0] = '\0';
            if (k && !strncmp(s.working, x->state, k) && s.working[k] == ':')
                lab_text_say(&line, "job %s %s", x->job, s.working);
            else lab_text_say(&line, "job %s %s: %s%s", x->job, x->state, s.working, is_working ? x->told : "");
            snprintf(s.working, sizeof s.working, "%.*s", (int)(sizeof s.working - 1), lab_text_of(&line));
            lab_text_free(&line);
        }
        if (s.working[0]) report_chore(&s, user);
    }
}

static void on_chore_job(const char *job, const char *state, const char *waiting, void *user) {
    session *n = user;
    chore *x = n->errand.chore;
    lab_sent s;
    memset(&s, 0, sizeof s);
    snprintf(x->job, sizeof x->job, "%s", job ? job : "");
    snprintf(x->state, sizeof x->state, "%s", state ? state : "");
    s.state = LAB_SENT_WORKING;
    s.fraction = s.left_s = -1;
    snprintf(s.working, sizeof s.working, "job %s %s%s%s", x->job, x->state, waiting && *waiting ? ": " : "",
             waiting ? waiting : "");
    report_chore(&s, user);
}

static void run_chore(session *n) {
    chore *x = n->errand.chore;
    char *why = NULL;
    lab_layer_calls calls = {0};
    int works;
    calls.user = n;
    calls.progress = on_chore_bytes;
    calls.job = on_chore_job;
    calls.stop = is_stopped;
    calls.stop_flag = &n->interrupt; /* (round 6d: a collect job that is followed is left to go on) */
    works = !lab_chore_run(n->errand.login, x->wish, &calls, &x->done, &why);
    end_errand(n, works, works || why ? lab_or_none(why) : "Out of memory", deliver_chore);
    free(why);
}

static void deliver_reading(void *user);

static void run_reading(session *n) {
    reading *x = n->errand.reading;
    char *why = NULL;
    int works;
    if (x->is_file) {
        char *path = lab_trainer_find(x->where, x->name);
        x->model = path ? lab_model_of_file(path, x->name) : NULL;
        works = x->model && !x->model->error && lab_copy_text(&x->model->structure_path, path);
        free(path);
        if (x->model && x->model->error) lab_say(&why, "%s", x->model->error);
    } else {
        lab_server *v = malloc(sizeof *v);
        lab_models *all = NULL;
        nmzp_error e = {0};
        works = v != NULL;
        if (v) {
            works = !lab_server_init(v, n->errand.login);
            if (works) v->keep_structure = 1;
            works = works && !lab_server_connect(v, &e) && !lab_server_models(v, x->where[0] ? x->where : lab_or_none(n->errand.login->project), &all, &e) &&
                    !lab_server_model(v, all, x->name, NULL, &x->model, &e);
            if (!works) lab_error_copy(&e, &why);
            nmzp_error_clear(&e);
            lab_models_free(all);
            lab_server_close(v);
            free(v);
        }
    }
    end_errand(n, works, works || why ? lab_or_none(why) : "Out of memory", deliver_reading);
    free(why);
}

static void deliver_answer(void *user);

/* (round 6a) on its thread: the command, as one run of the program, by the profile's login or here */
static void run_question(session *n) {
    asked *x = n->errand.asked;
    const lab_question *q = x->q;
    const lab_config *c = n->errand.login;
    lab_login l;
    lab_layer_calls calls;
    char *path = NULL; /* the model's file here, whole */
    int works;
    memset(&calls, 0, sizeof calls);
    calls.stop_flag = &n->interrupt;
    calls.keeps_work_step = 1; /* (`vocab remove --yes` here: its counts, and not the save's) */
    l.profile = c->profile; /* (the profile in use, also on a server: round 6a had n->profile, "", the default one) */
    l.password = c->password;
    l.config = NULL;
    if (q->is_local && lab_or_none(q->model)[0] && (path = lab_trainer_find(lab_or_none(q->folder), q->model)) == NULL) {
        end_errand(n, 0, "Out of memory", deliver_answer);
        return;
    }
    if (q->is_local)
        works = !lab_layer_run_saving(&l, "", lab_or_none(path), q->saves ? path : NULL, q->count, q->words, &calls,
                                      &x->ran);
    else
        works = !lab_layer_run_saving(&l, lab_or_none(q->project)[0] ? q->project : lab_or_none(c->project),
                                      lab_or_none(q->model), NULL, q->count, q->words, &calls, &x->ran);
    free(path);
    end_errand(n, works, works ? "" : lab_text_of(&x->ran.error), deliver_answer);
}

static void deliver_built(void *user);

/* (round 6b) on its thread, under the mutex: what the steps have now goes to the UI */
static void take_steps(building *x, const nmzc_steps *st) {
    size_t n = 0, i, len = 0;
    const nmzc_unit *c = nmzc_steps_candidates(st, &n);
    const char *text = nmzc_steps_text(st, &len);
    lab_built_unit *next = calloc(n ? n : 1, sizeof *next);
    x->text.n = x->labels.n = 0;
    lab_text_add(&x->text, text ? text : "", len);
    for (i = 0; next && i < n; i++) {
        next[i].id = c[i].id;
        next[i].p = c[i].p;
        lab_text_add(&x->labels, c[i].label ? c[i].label : "", strlen(c[i].label ? c[i].label : "") + 1);
    }
    free(x->next);
    x->next = next;
    x->count = next ? n : 0;
    if (!next || x->labels.is_broken || x->text.is_broken) lab_text_say(&x->error, "Out of memory");
    x->chosen = nmzc_steps_count(st);
    x->tokens = nmzc_steps_tokens(st);
}

/* tell the UI: error "" = it worked */
static void tell_built(session *n, const nmzc_steps *st, const char *error, int is_over, const char *last) {
    building *x = n->errand.building;
    SDL_LockMutex(n->mutex);
    x->error.n = 0;
    if (error[0]) lab_text_say(&x->error, "%s", error);
    else if (st) take_steps(x, st);
    if (!error[0] && last) {
        x->last.n = 0;
        lab_text_say(&x->last, "%s", last);
    }
    x->is_over = is_over;
    x->has_news = 1;
    if (!n->stop) nodis_window_post(n->win, deliver_built, n->backend);
    SDL_UnlockMutex(n->mutex);
}

/* the label of the candidate id, as the steps have it now ("": not there) */
static const char *label_of(const nmzc_steps *st, int id, lab_text *out) {
    size_t n = 0, i;
    const nmzc_unit *c = nmzc_steps_candidates(st, &n);
    out->n = 0;
    lab_text_add(out, "", 0); /* (ended there) */
    for (i = 0; i < n; i++)
        if (c[i].id == id) lab_text_say(out, "%s", c[i].label ? c[i].label : "");
    return lab_text_of(out);
}

/* (round 6b) on its thread: the session of the layer that the text is built in, as long as the UI wants it */
static void run_building(session *n) {
    building *x = n->errand.building;
    const lab_question *q = x->q;
    const lab_config *c = n->errand.login;
    lab_login l;
    lab_layer_calls calls;
    lab_layer_session *ls = NULL;
    nmzc_steps *st = NULL;
    lab_text why = {0}, label = {0};
    char *path = NULL; /* the model's file here, whole */
    const char *model = lab_or_none(q->model);
    int is_stale = 0;
    memset(&calls, 0, sizeof calls);
    calls.stop_flag = &n->interrupt;
    l.profile = c->profile; /* (the profile in use: on a server the one that this login is of) */
    l.password = c->password;
    l.config = NULL;
    if (q->is_local && (path = lab_trainer_find(lab_or_none(q->folder), model)) == NULL)
        lab_text_say(&why, "Out of memory");
    else
        ls = lab_layer_open(&l, q->is_local ? "" : lab_or_none(q->project)[0] ? q->project : lab_or_none(c->project),
                            q->is_local ? path : model, &calls, &why);
    if (ls && nmzc_steps_start(lab_layer_ctx(ls), x->prime, x->top, &st)) lab_layer_failure(ls, &why);
    if (!ls || !st) {
        tell_built(n, NULL, why.n ? lab_text_of(&why) : "Out of memory", 1, NULL);
    } else {
        tell_built(n, st, "", 0, "");
        for (;;) {
            int want, reload, stop, failed = 0;
            long long value;
            SDL_LockMutex(n->mutex);
            while (!n->stop && !x->want && !x->reload) SDL_WaitCondition(n->changed, n->mutex);
            want = x->want;
            value = x->value;
            reload = x->reload;
            stop = n->stop;
            x->want = BUILD_NONE;
            x->reload = 0;
            SDL_UnlockMutex(n->mutex);
            if (stop) break;
            why.n = 0;
            if (reload) { /* (the layer refuses the next choice then, as the model is another one) */
                const char *words[2] = {"load", NULL};
                words[1] = q->is_local ? path : model;
                is_stale |= !lab_layer_again(ls, 2, words, &why);
                why.n = 0;
            }
            if (want == BUILD_CHOOSE) {
                label_of(st, (int)value, &label);
                failed = nmzc_steps_choose(st, (int)value);
            } else if (want == BUILD_TOP) {
                failed = nmzc_steps_top(st, value);
            } else {
                continue;
            }
            if (failed) lab_layer_failure(ls, &why);
            /* (the layer refused it because the model changed, by Lab here or elsewhere: each call after it is refused
             * too, so the text is built no further; another refusal, a timeout say, leaves it to try again) */
            if (failed && nmzc_steps_is_stale(st)) is_stale = 1;
            tell_built(n, st, failed ? why.n ? lab_text_of(&why) : "Out of memory" : "", failed && is_stale,
                       want == BUILD_CHOOSE ? lab_text_of(&label) : NULL);
            if (failed && is_stale) break;
        }
    }
    nmzc_steps_end(st);
    lab_layer_close(ls);
    lab_text_free(&why);
    lab_text_free(&label);
    free(path);
    end_errand(n, 1, "", deliver_built);
}

/* ------------------------------------------------- (round 6c) the network explorer, on its thread */

static void deliver_explored(void *user);

/* news for the UI, after what it was not told yet */
static void tell_explored(session *n, explore_news *w) {
    exploring *x = n->errand.exploring;
    explore_news **at;
    if (!w) return; /* (no memory for it: the UI's ask stays without an answer, as the thread's end tells it) */
    SDL_LockMutex(n->mutex);
    for (at = &x->news; *at; at = &(*at)->next) continue;
    *at = w;
    if (!n->stop) nodis_window_post(n->win, deliver_explored, n->backend);
    SDL_UnlockMutex(n->mutex);
}

static explore_news *new_news(int what, long long tag, int epoch, const char *error) {
    explore_news *w = calloc(1, sizeof *w);
    if (!w) return NULL;
    w->e.what = what;
    w->e.tag = tag;
    w->e.epoch = epoch;
    if (error && !lab_copy_text(&w->error, error)) w->error = NULL;
    w->e.error = error ? w->error ? w->error : "Out of memory" : NULL;
    return w;
}

/* the model's stages, or why there are none */
static explore_news *opened_news(const nmzc_explore *e, int epoch, const lab_text *why) {
    explore_news *w;
    int count = nmzc_explore_stage_count(e), i, ok = 1;
    if (!e) return new_news(LAB_EXPLORED_OPENED, 0, epoch, why->n ? lab_text_of(why) : "Out of memory");
    if (!(w = new_news(LAB_EXPLORED_OPENED, 0, epoch, NULL))) return NULL;
    w->stages = calloc(count > 0 ? (size_t)count : 1, sizeof *w->stages);
    for (i = 0; w->stages && ok && i < count; i++) {
        nmzc_stage st;
        lab_net_stage *to = &w->stages[i];
        if (nmzc_explore_stage(e, i, &st)) break;
        ok = lab_copy_text(&to->name, st.name ? st.name : "") &&
             (!st.activation || lab_copy_text(&to->activation, st.activation));
        to->layer = st.layer;
        to->source = st.source;
        to->units = st.units;
        to->inputs = st.inputs;
        to->links = st.links;
        to->kernel = st.kernel;
        to->has_bias = st.has_bias;
        to->has_values = st.has_values;
        w->e.stage_count = i + 1;
    }
    if (!w->stages || !ok) {
        explore_news_free(w);
        return new_news(LAB_EXPLORED_OPENED, 0, epoch, "Out of memory");
    }
    w->e.stages = w->stages;
    return w;
}

/* a * b, and 0 when it is more than a size holds */
static size_t times(size_t a, size_t b) { return b && a > (size_t)-1 / b ? 0 : a * b; }

static explore_news *read_weights(nmzc_explore *e, lab_layer_session *ls, const explore_ask *a, int epoch,
                                  lab_text *why) {
    explore_news *w = new_news(LAB_EXPLORED_WEIGHTS, a->tag, epoch, NULL);
    const lab_slice *sl = &a->slice;
    nmzc_stage st;
    long long in_from = sl->in_from, in_count = sl->in_count;
    size_t weights = 0, count = sl->count > 0 ? (size_t)sl->count : 0, all;
    if (!w) return NULL;
    w->e.slice = *sl;
    if (nmzc_explore_stage(e, sl->stage, &st)) {
        explore_news_free(w);
        return new_news(LAB_EXPLORED_WEIGHTS, a->tag, epoch, "The model has no such stage");
    }
    if (st.links == NMZC_LINKS_ONE_TO_ONE) {
        in_from = sl->from, in_count = sl->count; /* (its own neurons) */
        if (sl->in_count) weights = times(count, (size_t)st.kernel);
    } else if (st.links != NMZC_LINKS_NONE && sl->in_count > 0) {
        weights = times(times(count, (size_t)sl->in_count), (size_t)st.kernel);
        if (!weights && count) { /* (more than memory can be asked for) */
            explore_news_free(w);
            return new_news(LAB_EXPLORED_WEIGHTS, a->tag, epoch, "Out of memory");
        }
    } else if (sl->in_count <= 0) { /* the biases alone: any source neuron, which is not read */
        in_from = 0, in_count = st.inputs > 0 ? 1 : 0;
    }
    all = weights + count;
    w->e.numbers = malloc((all ? all : 1) * sizeof *w->e.numbers);
    if (!w->e.numbers || all < weights) {
        explore_news_free(w);
        return new_news(LAB_EXPLORED_WEIGHTS, a->tag, epoch, "Out of memory");
    }
    if (nmzc_explore_weights(e, sl->stage, sl->from, sl->count, in_from, in_count, weights ? w->e.numbers : NULL,
                             w->e.numbers + weights)) {
        why->n = 0;
        lab_layer_failure(ls, why);
        explore_news_free(w);
        return new_news(LAB_EXPLORED_WEIGHTS, a->tag, epoch, why->n ? lab_text_of(why) : "Out of memory");
    }
    w->e.number_count = all;
    w->e.weight_count = weights;
    return w;
}

static explore_news *read_values(nmzc_explore *e, lab_layer_session *ls, const explore_ask *a, int epoch,
                                 lab_text *why) {
    explore_news *w = new_news(LAB_EXPLORED_VALUES, a->tag, epoch, NULL);
    nmzc_stage_ask *asks = calloc(a->count > 0 ? (size_t)a->count : 1, sizeof *asks);
    const char *const *labels;
    size_t all = 0, at = 0, n = 0, i;
    int k, ok = w && asks;
    for (k = 0; ok && k < a->count; k++) all += 3 * (size_t)a->asks[k].count;
    if (ok) w->e.numbers = malloc((all ? all : 1) * sizeof *w->e.numbers);
    if (ok) w->asked = lab_copy_of(a->asks, (a->count > 0 ? (size_t)a->count : 1) * sizeof *w->asked);
    if (!ok || !w->e.numbers || !w->asked) {
        free(asks);
        explore_news_free(w);
        return new_news(LAB_EXPLORED_VALUES, a->tag, epoch, "Out of memory");
    }
    for (k = 0; k < a->count; k++) {
        size_t c = (size_t)a->asks[k].count;
        asks[k].stage = a->asks[k].stage;
        asks[k].from = a->asks[k].from;
        asks[k].count = a->asks[k].count;
        asks[k].input = w->e.numbers + at;
        asks[k].z = w->e.numbers + at + c;
        asks[k].a = w->e.numbers + at + 2 * c;
        at += 3 * c;
    }
    if (nmzc_explore_values(e, a->text, a->n, a->pos, asks, a->count)) {
        free(asks);
        why->n = 0;
        lab_layer_failure(ls, why);
        explore_news_free(w);
        return new_news(LAB_EXPLORED_VALUES, a->tag, epoch, why->n ? lab_text_of(why) : "Out of memory");
    }
    free(asks);
    labels = nmzc_explore_labels(e, &n);
    for (i = 0; labels && i < n; i++) lab_text_add(&w->labels, labels[i] ? labels[i] : "", strlen(labels[i] ? labels[i] : "") + 1);
    w->label_at = calloc(n ? n : 1, sizeof *w->label_at);
    if (!w->label_at || w->labels.is_broken) {
        explore_news_free(w);
        return new_news(LAB_EXPLORED_VALUES, a->tag, epoch, "Out of memory");
    }
    for (i = 0, at = 0; i < n; i++) {
        w->label_at[i] = w->labels.s + at;
        at += strlen(w->labels.s + at) + 1;
    }
    w->e.labels = (const char *const *)w->label_at;
    w->e.label_count = n;
    w->e.pos = nmzc_explore_pos(e);
    w->e.asked = w->asked;
    w->e.asked_count = a->count;
    w->e.number_count = all;
    return w;
}

/* the model: here its file, slice by slice; on a server the session's model there */
static nmzc_explore *open_explored(const lab_question *q, lab_layer_session *ls, const char *path, lab_text *why) {
    nmzc_explore *e = NULL;
    int failed = q->is_local ? nmzc_explore_open_file(lab_layer_ctx(ls), path, &e) : nmzc_explore_open(lab_layer_ctx(ls), &e);
    why->n = 0;
    if (failed) {
        lab_layer_failure(ls, why);
        return NULL;
    }
    /* (round 6c) a model file's whole net, loaded for a sentence's pass, is kept after it only while it fits in what
     * the explorer may hold (explore_memory_kb); a bigger one is loaded again for the next sentence */
    nmzc_explore_keep(e, (int64_t)lab_config_lab_number("explore_memory_kb", LAB_EXPLORE_MEMORY_KB) * 1024);
    return e;
}

/* (round 6c) on its thread: the session of the layer that the model is read in, as long as the UI wants it */
static void run_exploring(session *n) {
    exploring *x = n->errand.exploring;
    const lab_question *q = x->q;
    const lab_config *c = n->errand.login;
    lab_login l;
    lab_layer_calls calls;
    lab_layer_session *ls = NULL;
    nmzc_explore *e = NULL;
    lab_text why = {0};
    char *path = NULL; /* the model's file here, whole */
    int epoch = 1;
    memset(&calls, 0, sizeof calls);
    calls.stop_flag = &n->interrupt;
    l.profile = c->profile; /* (the profile in use: on a server the one that this login is of) */
    l.password = c->password;
    l.config = NULL;
    if (q->is_local && (path = lab_trainer_find(lab_or_none(q->folder), lab_or_none(q->model))) == NULL)
        lab_text_say(&why, "Out of memory");
    else /* (here without a model: the file is read by itself, not loaded whole) */
        ls = lab_layer_open(&l, q->is_local ? "" : lab_or_none(q->project)[0] ? q->project : lab_or_none(c->project),
                            q->is_local ? "" : lab_or_none(q->model), &calls, &why);
    if (ls) e = open_explored(q, ls, path, &why);
    tell_explored(n, opened_news(e, epoch, &why));
    while (e) {
        explore_ask *a = NULL;
        explore_news *w;
        int reopen, stop;
        SDL_LockMutex(n->mutex);
        while (!n->stop && !x->asks && !x->reopen) SDL_WaitCondition(n->changed, n->mutex);
        stop = n->stop;
        reopen = x->reopen;
        x->reopen = 0;
        if (!stop && !reopen && (a = x->asks) != NULL) x->asks = a->next;
        SDL_UnlockMutex(n->mutex);
        if (stop) break;
        if (a) {
            w = a->what == LAB_EXPLORED_WEIGHTS ? read_weights(e, ls, a, epoch, &why) : read_values(e, ls, a, epoch, &why);
            explore_ask_free(a);
            reopen = w && w->e.error && nmzc_explore_is_stale(e); /* (the model changed: each call after it is refused) */
            tell_explored(n, w);
        }
        if (reopen) { /* opened again, as it is now: what was still to do was for the one before */
            SDL_LockMutex(n->mutex);
            while ((a = x->asks) != NULL) {
                x->asks = a->next;
                explore_ask_free(a);
            }
            SDL_UnlockMutex(n->mutex);
            nmzc_explore_close(e);
            e = open_explored(q, ls, path, &why);
            tell_explored(n, opened_news(e, ++epoch, &why));
        }
    }
    nmzc_explore_close(e);
    lab_layer_close(ls);
    lab_text_free(&why);
    free(path);
    end_errand(n, 1, "", deliver_explored);
}

/* from the configuration on, for the reason `why` */
static wake run(session *n, lab_config *c, lab_status *s, wake why) {
    char *path = lab_config_path();
    lab_fault fault = {0};
    lab_message m = {NULL, &fault}; /* (its fault says it to the user) */
    unsigned mode;
    int broken;
    if (!path) {
        say_error(s, "out of memory");
        return run_nothing(n, s, LAB_FAILURE_SETTINGS, lab_clock());
    }
    if (lab_platform_open_to_others(path, &mode))
        fprintf(stderr,
                "neuromz-lab: warning: %s can be read by other users of this computer (mode %04o); it may hold "
                "tokens or passwords: chmod 600 %s\n",
                path, mode, path);
    list_profiles(s);
    broken = lab_config_read(path, lab_or_none(n->profile), c, &m);
    lab_message_give(&m, NULL, 0);
    free(path);
    lab_held_set(&s->profile, lab_or_none(c->profile));
    say_error(s, fault.why);
    lab_fault_free(&fault);
    if (broken) return run_nothing(n, s, LAB_FAILURE_SETTINGS, lab_clock());
    if (n->used && lab_config_set(&c->project, n->project)) {
        say_error(s, "out of memory");
        return run_nothing(n, s, LAB_FAILURE_SETTINGS, lab_clock());
    }
    s->connection = LAB_CONNECTION_CONNECTING;
    s->local = c->local;
    if (c->local) { /* (round 6a) all of it, here */
        static const lab_abilities all = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
        s->can = all;
    }
    snprintf(s->host, sizeof s->host, "%s", c->local ? LAB_THIS_COMPUTER : c->host);
    s->timeout_ms = c->reply_timeout_ms > 0 ? c->reply_timeout_ms : LAB_TIMEOUT_S * 1000LL;
    if (c->local) lab_platform_user(s->user, sizeof s->user);
    else snprintf(s->user, sizeof s->user, "%s", lab_or_none(c->user)); /* (the server names a token's) */
    show(n, s);
    return run_profile(n, c, s, why);
}

static void free_all(pending *list) {
    pending *x;
    while ((x = take(&list)) != NULL) {
        free(x->error);
        free(x);
    }
}

static void making_free(making *m) {
    if (!m) return;
    lab_text_free(&m->explained);
    lab_wish_free(&m->wish);
    lab_checked_free(&m->checked);
    lab_known_text_free(&m->known);
    free(m);
}

static void attempt_free(attempt *x) {
    if (!x) return;
    if (x->wish) lab_training_free(x->wish);
    free(x->wish);
    free(x->started.plan);
    lab_startable_free(&x->checked);
    lab_local_run_free(&x->run);
    lab_local_run_free(&x->run_now);
    free(x);
}

static void trip_free(trip *x) {
    talk_event *v;
    if (!x) return;
    if (x->wish) lab_running_free(x->wish);
    free(x->wish);
    lab_startable_free(&x->checked);
    lab_result_free(x->result);
    lab_text_free(&x->more);
    free(x->phase);
    while ((v = take_event(&x->said)) != NULL) event_free(v);
    while ((v = take_event(&x->happened)) != NULL) event_free(v);
    free(x);
}

static void exporting_free(exporting *x) {
    if (!x) return;
    lab_export_free(x->what);
    free(x->text);
    free(x);
}

static void chore_free(chore *x) {
    if (!x) return;
    if (x->server) lab_server_close(x->server);
    free(x->server);
    lab_chore_free(x->wish);
    free(x->done.text);
    free(x);
}

static void reading_free(reading *x) {
    if (!x) return;
    lab_model_free(x->model);
    free(x->where);
    free(x);
}

static void asked_free(asked *x) {
    if (!x) return;
    lab_question_free(x->q);
    lab_layer_ran_free(&x->ran);
    free(x);
}

static void building_free(building *x) {
    if (!x) return;
    lab_question_free(x->q);
    free(x->prime);
    lab_text_free(&x->error);
    lab_text_free(&x->text);
    lab_text_free(&x->labels);
    lab_text_free(&x->last);
    free(x->next);
    free(x);
}

static void explore_ask_free(explore_ask *a) {
    if (!a) return;
    free(a->text);
    free(a->asks);
    free(a);
}

static void stages_free(lab_net_stage *stages, int count) {
    int i;
    for (i = 0; stages && i < count; i++) {
        free(stages[i].name);
        free(stages[i].activation);
    }
    free(stages);
}

static void explore_news_free(explore_news *x) {
    if (!x) return;
    free(x->error);
    stages_free(x->stages, x->e.stage_count);
    free(x->asked);
    free(x->e.numbers);
    lab_text_free(&x->labels);
    free(x->label_at);
    free(x);
}

static void exploring_free(exploring *x) {
    if (!x) return;
    lab_question_free(x->q);
    while (x->asks) {
        explore_ask *a = x->asks;
        x->asks = a->next;
        explore_ask_free(a);
    }
    while (x->news) {
        explore_news *w = x->news;
        x->news = w->next;
        explore_news_free(w);
    }
    free(x);
}

static void errand_free(const errand *e) {
    exploring_free(e->exploring);
    building_free(e->building);
    asked_free(e->asked);
    reading_free(e->reading);
    chore_free(e->chore);
    exporting_free(e->exporting);
    trip_free(e->trip);
    making_free(e->making);
    attempt_free(e->attempt);
    config_free(e->test);
    free(e->download);
    config_free(e->login);
    writing_free(e->writing);
}

static void destroy(session *n) {
    free(n->outcome);
    status_free(n->next);
    free_all(n->changes);
    free_all(n->finished);
    free_all(n->made);
    errand_free(&n->errand);
    lab_refusals_free(n->refusals);
    SDL_DestroyCondition(n->changed);
    SDL_DestroyMutex(n->mutex);
    open_let_go(&n->open);
    free(n->profile);
    lab_wipe_free(n->password);
    free(n);
}

static void run_to_the_end(session *n) {
    lab_config *c = calloc(1, sizeof *c); /* (all 0: each run reads it again) */
    lab_status *s;
    wake why = WAKE_ASKED;
    unsigned long long last_checked = 0; /* (the profile stays the same) */
    while (c && why != WAKE_STOP && (s = calloc(1, sizeof *s)) != NULL) {
        s->last_checked = last_checked;
        why = run(n, c, s, why);
        last_checked = s->last_checked;
        status_free(s);
    }
    config_free(c);
}

static int SDLCALL thread_main(void *user) {
    session *n = user;
    int alone;
    if (n->errand.test) run_test(n);
    else if (n->errand.download) run_download(n);
    else if (n->errand.writing) run_writing(n);
    else if (n->errand.making) run_making(n);
    else if (n->errand.attempt) run_attempt(n);
    else if (n->errand.trip) run_trip(n);
    else if (n->errand.exporting) run_export(n);
    else if (n->errand.chore) run_chore(n);
    else if (n->errand.reading) run_reading(n);
    else if (n->errand.asked) run_question(n);
    else if (n->errand.building) run_building(n);
    else if (n->errand.exploring) run_exploring(n);
    else run_to_the_end(n);
    SDL_LockMutex(n->mutex);
    n->ended = 1;
    alone = n->alone;
    SDL_SignalCondition(n->changed);
    SDL_UnlockMutex(n->mutex);
    if (alone) destroy(n);
    return 0;
}

/* --------------------------------------------------------------- sessions */

/* Start one for a profile, or (not NULL) for an errand: what that needs is freed with the session, or when there is no
 * memory or thread for one. Then it returns NULL. */
static session *session_start(lab_backend *b, const char *profile, const errand *e) {
    session *n = calloc(1, sizeof *n);
    if (!n) {
        if (e) errand_free(e);
        return NULL;
    }
    if (e) n->errand = *e;
    n->refusals = lab_refusals_share(b->refusals);
    n->backend = b;
    n->win = b->win;
    n->check_ms = b->check_ms;
    n->job_ms = b->job_ms;
    n->follow = b->follow;
    open_copy(&n->open, &b->open);
    n->mutex = SDL_CreateMutex();
    n->changed = SDL_CreateCondition();
    if (lab_copy_text(&n->profile, lab_or_none(profile)) && lab_copy_text(&n->password, password_for(b, profile)) &&
        n->mutex && n->changed)
        n->thread = SDL_CreateThread(thread_main, "backend", n);
    if (n->thread) return n;
    destroy(n);
    return NULL;
}

/* From here on nothing of it reaches the UI. */
/* What waits for a server sees it within 100 ms. (The protocol's library takes such a flag only, as Ctrl+C sets it, and
 * reads it without a mutex: tests/helgrind.supp.) */
static void session_interrupt(session *n) { n->interrupt = 1; }

static void session_stop(session *n) {
    SDL_LockMutex(n->mutex);
    n->stop = 1;
    session_interrupt(n);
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

/* stop *which, if there is one, and free those before it that have ended by now */
static void leave(lab_backend *b, session **which) {
    session **at = &b->left, *n;
    while ((n = *at) != NULL) {
        if (has_ended(n)) {
            *at = n->before;
            session_free(n, 0);
        } else {
            at = &n->before;
        }
    }
    if (!*which) return;
    session_stop(*which);
    (*which)->before = b->left;
    b->left = *which;
    *which = NULL;
}

/* (round 6a) those that wait are not asked */
static void drop_questions(lab_backend *b) {
    asked *x;
    while ((x = b->questions) != NULL) {
        b->questions = x->next;
        asked_free(x);
    }
}

/* (round 6a) Another profile is used: what was asked of the one before is not done, and each asker is told so, after
 * all of them are let go of (an asker may ask anew). */
static void tell_dropped(lab_backend *b) {
    static const char why[] = "Another profile is used now: what was asked is not done";
    asked *list = b->questions, *x;
    lab_answer_fn fn = NULL;
    void *user = NULL;
    b->questions = NULL;
    if (b->asker && b->asker->errand.asked) {
        fn = b->asker->errand.asked->fn;
        user = b->asker->errand.asked->user;
        b->asker->errand.asked->fn = NULL;
    }
    leave(b, &b->asker);
    if (fn) fn(why, NULL, "", user);
    while ((x = list) != NULL) {
        list = x->next;
        if (x->fn) x->fn(why, NULL, "", x->user);
        asked_free(x);
    }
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
    b->refusals = lab_refusals_create();
    if (b->refusals && !lab_devices_init() && !lab_library_init()) b->now = session_start(b, "", NULL);
    if (b->now) return b;
    lab_refusals_free(b->refusals);
    free(b);
    return NULL;
}

/* What was asked for is written, however long that takes: the user saved it. */
static void finish_writing(lab_backend *b) {
    char *ignored = NULL;
    writing *w;
    if (b->writer) {
        session_stop(b->writer);
        SDL_WaitThread(b->writer->thread, NULL);
        destroy(b->writer);
    }
    while ((w = b->writings) != NULL) {
        b->writings = w->next;
        write_it(w, &ignored);
        writing_free(w);
    }
    free(ignored);
}

/* The same with the records of runs. */
static void finish_export(lab_backend *b) {
    if (!b->exporter) return;
    session_stop(b->exporter);
    SDL_WaitThread(b->exporter->thread, NULL);
    destroy(b->exporter);
    b->exporter = NULL;
}

/* A training that has begun saves the model: that is waited for. (While it reads its data nothing has changed yet.) */
static void finish_training(lab_backend *b) {
    session *n = b->trainer;
    int has_begun;
    if (!n) return;
    session_stop(n);
    SDL_LockMutex(n->mutex);
    has_begun = n->errand.attempt->run_now.live.epochs > 0;
    SDL_UnlockMutex(n->mutex);
    if (!has_begun) {
        leave(b, &b->trainer);
        return;
    }
    SDL_WaitThread(n->thread, NULL);
    destroy(n);
    b->trainer = NULL;
}

void lab_backend_stop(lab_backend *b) {
    unsigned long long end = lab_clock() + STOP_WAIT_MS;
    session *n;
    if (!b) return;
    leave(b, &b->now);
    leave(b, &b->test);
    leave(b, &b->download);
    leave(b, &b->check);
    leave(b, &b->maker);
    leave(b, &b->trial);
    leave(b, &b->sender);
    leave(b, &b->glance);
    leave(b, &b->runner);
    leave(b, &b->talker);
    leave(b, &b->worker);
    leave(b, &b->asker);
    leave(b, &b->builder);
    leave(b, &b->explorer);
    drop_questions(b);
    making_free(b->check_next);
    attempt_free(b->trial_next);
    trip_free(b->glance_next);
    finish_writing(b);
    finish_export(b);
    lab_backend_forget_model(b);
    finish_training(b);
    while ((n = b->left) != NULL) {
        b->left = n->before;
        session_free(n, end);
    }
    while (b->passwords) forget_password(b, b->passwords->profile);
    lab_refusals_free(b->refusals);
    status_free(b->shown);
    open_let_go(&b->open);
    lab_known_text_free(&b->known);
    free(b);
}

/* ------------------------------------------------------- what the UI asks */

int lab_backend_switch(lab_backend *b, const char *profile) {
    session *n = session_start(b, profile, NULL);
    if (!n) return -1;
    leave(b, &b->now);
    leave(b, &b->maker);
    leave(b, &b->sender);
    leave(b, &b->runner);
    leave(b, &b->talker);
    leave(b, &b->worker);
    b->now = n;
    tell_dropped(b); /* (round 6a: what was asked of the other profile is not done) */
    if (b->builder && b->builder->errand.building && b->builder->errand.building->fn) { /* (round 6b) */
        building *x = b->builder->errand.building;
        lab_built_fn fn = x->fn;
        void *user = x->user;
        lab_built none;
        memset(&none, 0, sizeof none);
        none.text = "";
        none.last = "";
        none.is_over = 1;
        x->fn = NULL;
        leave(b, &b->builder);
        fn("Another profile is used now: the text is not built on", &none, user);
    }
    if (b->explorer && b->explorer->errand.exploring && b->explorer->errand.exploring->fn) { /* (round 6c) */
        exploring *x = b->explorer->errand.exploring;
        lab_explored_fn fn = x->fn;
        void *user = x->user;
        lab_explored none;
        memset(&none, 0, sizeof none);
        none.error = "Another profile is used now: the model is not read on";
        x->fn = NULL;
        b->explorer_gen++;
        leave(b, &b->explorer);
        fn(&none, user);
    }
    return 0;
}

void lab_backend_refresh(lab_backend *b) {
    session *n = b->now;
    SDL_LockMutex(n->mutex);
    n->asked = WAKE_RETRY;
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

/* b->open is what is wanted now. */
static void read_soon(lab_backend *b) {
    session *n = b->now;
    SDL_LockMutex(n->mutex);
    open_copy(&n->open, &b->open);
    n->opened = 1;
    SDL_SignalCondition(n->changed);
    SDL_UnlockMutex(n->mutex);
}

void lab_backend_open_project(lab_backend *b, const char *name) {
    if (!strcmp(b->open.project, name)) return;
    snprintf(b->open.project, sizeof b->open.project, "%s", name);
    read_soon(b);
}

void lab_backend_open_models(lab_backend *b, int on, const char *model, const char *folder) {
    if (b->open.models == on && !strcmp(lab_or_none(b->open.model), model) && !strcmp(lab_or_none(b->open.folder), folder))
        return;
    b->open.models = on;
    lab_held_set(&b->open.folder, folder);
    lab_held_set(&b->open.model, model); /* (whole) */
    read_soon(b);
}

void lab_backend_open_site(lab_backend *b, int on, const char *user) {
    if (b->open.site == on && !strcmp(b->open.user, user)) return;
    b->open.site = on;
    snprintf(b->open.user, sizeof b->open.user, "%s", user);
    read_soon(b);
}

static int same_wish(const lab_jobs_wanted *a, const lab_jobs_wanted *b) {
    return a->list == b->list && a->everywhere == b->everywhere && !strcmp(a->job, b->job) &&
           !strcmp(a->model, b->model) && !strcmp(a->project, b->project) && !strcmp(a->batch, b->batch);
}

void lab_backend_open_jobs(lab_backend *b, const lab_jobs_wanted *w) {
    if (same_wish(&b->open.jobs, w)) return;
    b->open.jobs = *w;
    read_soon(b);
}

/* a text of a change, in the place that keeps it, *at: what follows it there */
static char *keep_text(char **at, const char *text) {
    char *place = *at;
    size_t n = strlen(text ? text : "") + 1;
    memcpy(place, text ? text : "", n);
    *at += n;
    return place;
}

/* (the room for a text of a change) */
static size_t room_of(const char *text) { return strlen(text ? text : "") + 1; }

void lab_backend_change_all(lab_backend *b, const lab_change *all, size_t count, lab_done_fn fn, void *user) {
    session *n = b->now;
    pending *list = NULL, *x;
    size_t i;
    for (i = 0; i < count && (x = calloc(1, sizeof *x + room_of(all[i].name) + room_of(all[i].other) +
                                             room_of(all[i].value) + room_of(all[i].project))) != NULL; i++) {
        char *at = x->texts;
        x->change = all[i];
        x->change.name = x->name = keep_text(&at, all[i].name);
        x->change.other = x->other = keep_text(&at, all[i].other);
        x->change.value = x->value = keep_text(&at, all[i].value);
        x->change.project = x->project = keep_text(&at, all[i].project);
        x->goes_on = i + 1 < count;
        x->fn = fn;
        x->user = user;
        x->next = list; /* (the last one first: that is quick) */
        list = x;
    }
    if (i < count) {
        free_all(list);
        for (i = 0; i < count; i++) fn("out of memory", user);
        return;
    }
    SDL_LockMutex(n->mutex);
    append(&n->changes, reversed(list));
    SDL_SignalCondition(n->changed);
    SDL_UnlockMutex(n->mutex);
}

void lab_backend_change(lab_backend *b, const lab_change *c, lab_done_fn fn, void *user) {
    lab_backend_change_all(b, c, 1, fn, user);
}

/* ------------------------------------------------------------- a download */

/* on the window's loop */
static void deliver_download(void *user) {
    lab_backend *b = user;
    session *n = b->download;
    char *why = NULL; /* (a copy: the session may go with leave) */
    long long done, size;
    int over, works;
    if (!n) return; /* it was stopped */
    SDL_LockMutex(n->mutex);
    done = n->done;
    size = n->size;
    over = n->over;
    works = n->works;
    lab_copy_text(&why, n->outcome);
    SDL_UnlockMutex(n->mutex);
    if (!over) {
        free(why);
        b->progress_fn(done, size, b->download_user);
        return;
    }
    leave(b, &b->download);
    b->download_fn(works ? NULL : why ? why : "Out of memory", b->download_user);
    free(why);
}

/* the login of the profile in use, for a connection beside its own, in the project in use; NULL: there is none */
static lab_config *copy_login(lab_backend *b) {
    lab_config *login;
    SDL_LockMutex(b->now->mutex);
    login = config_copy(b->now->errand.login);
    SDL_UnlockMutex(b->now->mutex);
    if (login && b->shown && lab_config_set(&login->project, b->shown->role_project)) {
        config_free(login);
        login = NULL; /* (no memory) */
    }
    return login;
}

/* Start the download of *what, in the place of one that runs. */
static void start_download(lab_backend *b, const lab_download *what, lab_progress_fn progress, lab_done_fn fn,
                           void *user) {
    const size_t n = strlen(lab_or_none(what->path)) + 1;
    lab_download *d = malloc(sizeof *d + n); /* (its path follows it, whole: it goes with it) */
    lab_config *login = copy_login(b);
    errand e = {0};
    lab_backend_stop_download(b);
    b->progress_fn = progress;
    b->download_fn = fn;
    b->download_user = user;
    if (d) {
        *d = *what;
        d->path = memcpy(d + 1, lab_or_none(what->path), n);
    }
    if (d && login) {
        e.download = d;
        e.login = login;
        b->download = session_start(b, "", &e);
    } else {
        free(d);
        config_free(login);
    }
    if (!b->download) fn("out of memory", user);
}

void lab_backend_download(lab_backend *b, const char *model, const char *path, int without_optimizer,
                          lab_progress_fn progress, lab_done_fn fn, void *user) {
    lab_download d = {0};
    snprintf(d.name, sizeof d.name, "%s", model);
    d.path = path; /* (the copy has it) */
    d.without_optimizer = without_optimizer;
    start_download(b, &d, progress, fn, user);
}

void lab_backend_save_output(lab_backend *b, const char *job, const char *path, lab_progress_fn progress,
                             lab_done_fn fn, void *user) {
    lab_download d = {0};
    snprintf(d.name, sizeof d.name, "%s", job);
    d.path = path; /* (the copy has it) */
    d.is_output = 1;
    start_download(b, &d, progress, fn, user);
}

void lab_backend_stop_download(lab_backend *b) { leave(b, &b->download); }

/* ------------------------------------------------------------ a new model */

/* a copy of the wish; NULL: no memory */
static making *new_making(const lab_wish *w, int is_check) {
    making *m = calloc(1, sizeof *m);
    if (!m) return NULL;
    m->is_check = is_check;
    lab_wish_copy(&m->wish, w);
    lab_command_read_texts(&m->wish.command);
    if (!m->wish.command.is_broken) return m;
    making_free(m);
    return NULL;
}

/* what a session was to make, with what came of it */
static making *take_making(session *n) {
    making *m;
    SDL_LockMutex(n->mutex);
    m = n->errand.making;
    n->errand.making = NULL;
    SDL_UnlockMutex(n->mutex);
    return m;
}

static void refuse_check(lab_backend *b) {
    lab_checked c = {0};
    c.part = LAB_PART_NONE;
    c.error = "Out of memory"; /* (static: it is not freed) */
    b->checked_fn(&c, b->checked_user);
}

/* Start with what waits. */
static void check_next(lab_backend *b) {
    errand e = {0};
    e.making = b->check_next;
    b->check_next = NULL;
    e.making->known = b->known; /* (its own now) */
    memset(&b->known, 0, sizeof b->known);
    b->check = session_start(b, "", &e);
    if (!b->check) refuse_check(b);
}

/* on the window's loop */
static void deliver_check(void *user) {
    lab_backend *b = user;
    session *n = b->check;
    making *m;
    int over;
    if (!n) return;
    SDL_LockMutex(n->mutex);
    over = n->over;
    SDL_UnlockMutex(n->mutex);
    if (!over) return;
    m = take_making(n);
    leave(b, &b->check);
    lab_known_text_free(&b->known);
    b->known = m->known; /* (the backend's again) */
    memset(&m->known, 0, sizeof m->known);
    if (b->check_next) check_next(b);
    else b->checked_fn(&m->checked, b->checked_user);
    making_free(m);
}

void lab_backend_check(lab_backend *b, const lab_wish *w, lab_checked_fn fn, void *user) {
    b->checked_fn = fn;
    b->checked_user = user;
    making_free(b->check_next);
    b->check_next = new_making(w, 1);
    if (!b->check_next) refuse_check(b);
    else if (!b->check) check_next(b);
}

/* on the window's loop */
static void deliver_made(void *user) {
    lab_backend *b = user;
    session *n = b->maker;
    char *why = NULL; /* (a copy: the session may go with leave) */
    long long done, size;
    int over, works;
    making *m;
    if (!n) return; /* another profile is used now */
    SDL_LockMutex(n->mutex);
    done = n->done;
    size = n->size;
    over = n->over;
    works = n->works;
    lab_copy_text(&why, n->outcome);
    SDL_UnlockMutex(n->mutex);
    if (!over) {
        free(why);
        b->sent_fn(done, size, b->made_user);
        return;
    }
    m = take_making(n);
    leave(b, &b->maker);
    b->made_fn(works ? NULL : why ? why : "Out of memory", m->part, m->name, lab_text_of(&m->explained), b->made_user);
    free(why);
    making_free(m);
}

void lab_backend_create(lab_backend *b, const lab_wish *w, lab_progress_fn progress, lab_made_fn fn, void *user) {
    lab_config *login = w->is_local ? calloc(1, sizeof *login) : copy_login(b);
    errand e = {0};
    leave(b, &b->maker);
    b->sent_fn = progress;
    b->made_fn = fn;
    b->made_user = user;
    if (!login) {
        fn("There is no connection to a server", LAB_PART_NONE, "", "", user);
        return;
    }
    e.login = login;
    e.making = new_making(w, 0);
    if (e.making) b->maker = session_start(b, "", &e);
    else config_free(login);
    if (!b->maker) fn("out of memory", LAB_PART_NONE, "", "", user);
}

/* ------------------------------------------------------------ a training */

/* with a copy of the wish; NULL: no memory */
static attempt *new_attempt(const lab_training *t, attempt_kind kind) {
    attempt *x = calloc(1, sizeof *x);
    if (!x) return NULL;
    x->kind = kind;
    x->wish = lab_training_copy(t);
    if (x->wish) return x;
    attempt_free(x);
    return NULL;
}

/* what a session was to do, with what came of it, when that has ended; else NULL */
static attempt *take_attempt(session *n) {
    attempt *x = NULL;
    SDL_LockMutex(n->mutex);
    if (n->over) {
        x = n->errand.attempt;
        n->errand.attempt = NULL;
    }
    SDL_UnlockMutex(n->mutex);
    return x;
}

static void refuse_trial(lab_backend *b) {
    lab_startable c = {0};
    c.part = LAB_PART_NONE;
    c.error = "Out of memory"; /* (static: it is not freed) */
    b->startable_fn(&c, b->startable_user);
}

/* Start with what waits. */
static void try_next(lab_backend *b) {
    errand e = {0};
    e.attempt = b->trial_next;
    b->trial_next = NULL;
    b->trial = session_start(b, "", &e);
    if (!b->trial) refuse_trial(b);
}

/* on the window's loop */
static void deliver_startable(void *user) {
    lab_backend *b = user;
    attempt *x = b->trial ? take_attempt(b->trial) : NULL;
    if (!x) return;
    leave(b, &b->trial);
    if (b->trial_next) try_next(b);
    else b->startable_fn(&x->checked, b->startable_user);
    attempt_free(x);
}

void lab_backend_check_training(lab_backend *b, const lab_training *t, lab_startable_fn fn, void *user) {
    b->startable_fn = fn;
    b->startable_user = user;
    attempt_free(b->trial_next);
    b->trial_next = new_attempt(t, ATTEMPT_CHECK);
    if (!b->trial_next) refuse_trial(b);
    else if (!b->trial) try_next(b);
}

/* Start one with this login (to free, NULL: there is none); NULL: there is no memory or thread for it. */
static session *start_attempt(lab_backend *b, const lab_training *t, attempt_kind kind, long long epochs,
                              lab_config *login) {
    errand e = {0};
    e.attempt = new_attempt(t, kind);
    e.login = login;
    if (e.attempt && login) {
        e.attempt->epochs = epochs;
        return session_start(b, "", &e);
    }
    errand_free(&e);
    return NULL;
}

/* on the window's loop */
static void deliver_started(void *user) {
    lab_backend *b = user;
    session *n = b->sender;
    attempt *x;
    lab_sent sent;
    if (!n) return; /* it was stopped */
    x = take_attempt(n);
    if (x) {
        char *why = NULL; /* (a copy: the session may go with leave) */
        int works = n->works;
        lab_copy_text(&why, n->outcome);
        leave(b, &b->sender);
        b->started_fn(works ? NULL : why ? why : "Out of memory", x->part, &x->started, b->started_user);
        free(why);
        attempt_free(x);
        return;
    }
    SDL_LockMutex(n->mutex);
    sent = n->errand.attempt->sent_now;
    SDL_UnlockMutex(n->mutex);
    b->sending_fn(&sent, b->started_user);
}

void lab_backend_start_training(lab_backend *b, const lab_training *t, long long epochs, lab_sending_fn progress,
                                lab_started_fn fn, void *user) {
    static const lab_started none;
    lab_config *login = copy_login(b);
    int has_login = login != NULL;
    leave(b, &b->sender);
    b->sending_fn = progress;
    b->started_fn = fn;
    b->started_user = user;
    b->sender = start_attempt(b, t, ATTEMPT_SUBMIT, epochs, login);
    if (!b->sender) fn(has_login ? "Out of memory" : "There is no connection to a server", LAB_PART_NONE, &none, user);
}

void lab_backend_stop_sending(lab_backend *b) { leave(b, &b->sender); }

/* on the window's loop */
static void deliver_trained(void *user) {
    lab_backend *b = user;
    session *n = b->trainer;
    lab_local_run run = {0};
    attempt *x;
    if (!n) return;
    x = take_attempt(n);
    if (x) {
        char *why = NULL; /* (a copy: the session may go with leave) */
        int works = n->works;
        lab_copy_text(&why, n->outcome);
        leave(b, &b->trainer);
        b->trained_fn(works ? NULL : why ? why : "Out of memory", x->part, &x->run, b->trained_user);
        free(why);
        attempt_free(x);
        return;
    }
    SDL_LockMutex(n->mutex);
    if (lab_local_run_copy(&run, &n->errand.attempt->run_now)) lab_live_set(&run.live, &n->errand.attempt->run_now.live);
    SDL_UnlockMutex(n->mutex);
    b->running_fn(&run, b->trained_user);
    lab_local_run_free(&run);
}

/* the preferences of the profile in use, for this computer */
static lab_config *copy_preferences(void) {
    char *path = lab_config_path();
    lab_message m = {NULL, NULL};
    lab_config *c = calloc(1, sizeof *c);
    if (c && (!path || lab_config_read(path, LAB_LOCAL_PROFILE, c, &m))) lab_config_free(c); /* (then the library's) */
    lab_message_give(&m, NULL, 0);
    free(path);
    return c;
}

void lab_backend_train_here(lab_backend *b, const lab_training *t, lab_running_fn progress, lab_trained_fn fn,
                            void *user) {
    static const lab_local_run none;
    if (b->trainer) {
        fn("Another model is trained here now", LAB_PART_NONE, &none, user);
        return;
    }
    b->running_fn = progress;
    b->trained_fn = fn;
    b->trained_user = user;
    b->trainer = start_attempt(b, t, ATTEMPT_RUN, 0, copy_preferences());
    if (!b->trainer) fn("Out of memory", LAB_PART_NONE, &none, user);
}

void lab_backend_end_training(lab_backend *b) {
    if (!b->trainer) return;
    SDL_LockMutex(b->trainer->mutex);
    b->trainer->halt = 1;
    SDL_UnlockMutex(b->trainer->mutex);
}

/* ---------------------------------------------------- a run, and a chat */

/* with a copy of the wish; NULL: no memory */
static trip *new_trip(const lab_running *r, trip_kind kind) {
    trip *x = calloc(1, sizeof *x);
    if (!x) return NULL;
    x->kind = kind;
    x->wish = lab_running_copy(r);
    if (x->wish) return x;
    trip_free(x);
    return NULL;
}

/* as take_attempt */
static trip *take_trip(session *n) {
    trip *x = NULL;
    SDL_LockMutex(n->mutex);
    if (n->over) {
        x = n->errand.trip;
        n->errand.trip = NULL;
    }
    SDL_UnlockMutex(n->mutex);
    return x;
}

static void refuse_glance(lab_backend *b) {
    lab_startable c = {0};
    c.part = LAB_PART_NONE;
    c.error = "Out of memory"; /* (static: it is not freed) */
    b->runnable_fn(&c, b->runnable_user);
}

/* Start with what waits. */
static void glance_next(lab_backend *b) {
    errand e = {0};
    e.trip = b->glance_next;
    b->glance_next = NULL;
    b->glance = session_start(b, "", &e);
    if (!b->glance) refuse_glance(b);
}

/* on the window's loop */
static void deliver_runnable(void *user) {
    lab_backend *b = user;
    trip *x = b->glance ? take_trip(b->glance) : NULL;
    if (!x) return;
    leave(b, &b->glance);
    if (b->glance_next) glance_next(b);
    else b->runnable_fn(&x->checked, b->runnable_user);
    trip_free(x);
}

void lab_backend_check_run(lab_backend *b, const lab_running *r, lab_startable_fn fn, void *user) {
    b->runnable_fn = fn;
    b->runnable_user = user;
    trip_free(b->glance_next);
    b->glance_next = new_trip(r, TRIP_CHECK);
    if (!b->glance_next) refuse_glance(b);
    else if (!b->glance) glance_next(b);
}

/* Start one; NULL: *why says why not. */
static session *start_trip(lab_backend *b, const lab_running *r, trip_kind kind, const char **why) {
    lab_config *login = r->base.is_local ? copy_preferences() : copy_login(b);
    errand e = {0};
    *why = login || r->base.is_local ? "Out of memory" : "There is no connection to a server";
    e.trip = new_trip(r, kind);
    e.login = login;
    if (e.trip && login) return session_start(b, "", &e);
    errand_free(&e);
    return NULL;
}

/* on the window's loop */
static void deliver_run(void *user) {
    lab_backend *b = user;
    session *n = b->runner;
    trip *x;
    lab_text more = {0};
    char *phase = NULL; /* (a copy, whole) */
    if (!n) return; /* another profile is used now */
    x = take_trip(n);
    if (x) {
        char *why = NULL; /* (a copy: the session may go with leave) */
        int works = n->works;
        lab_copy_text(&why, n->outcome);
        leave(b, &b->runner);
        b->ran_fn(works ? NULL : why ? why : "Out of memory", x->part, x->result, b->ran_user);
        free(why);
        trip_free(x);
        return;
    }
    SDL_LockMutex(n->mutex);
    if (!lab_copy_text(&phase, lab_or_none(n->errand.trip->phase))) phase = NULL;
    more = n->errand.trip->more;
    memset(&n->errand.trip->more, 0, sizeof more);
    n->is_posted = 0;
    SDL_UnlockMutex(n->mutex);
    b->phase_fn(lab_or_none(phase), lab_text_of(&more), b->ran_user);
    free(phase);
    lab_text_free(&more);
}

void lab_backend_run(lab_backend *b, const lab_running *r, lab_phase_fn progress, lab_ran_fn fn, void *user) {
    lab_result none = {0};
    const char *why;
    leave(b, &b->runner);
    b->phase_fn = progress;
    b->ran_fn = fn;
    b->ran_user = user;
    b->runner = start_trip(b, r, TRIP_RUN, &why);
    if (!b->runner) fn(why, LAB_PART_NONE, &none, user);
}

void lab_backend_end_run(lab_backend *b) {
    if (!b->runner) return;
    SDL_LockMutex(b->runner->mutex);
    b->runner->halt = 1;
    session_interrupt(b->runner);
    SDL_UnlockMutex(b->runner->mutex);
}

/* on the window's loop */
static void deliver_talk(void *user) {
    lab_backend *b = user;
    session *n = b->talker;
    talk_event *v, *all;
    trip *x;
    if (!n) return;
    SDL_LockMutex(n->mutex);
    all = n->errand.trip->happened;
    n->errand.trip->happened = NULL;
    SDL_UnlockMutex(n->mutex);
    while ((v = take_event(&all)) != NULL) {
        if (b->talker == n) b->talk_fn(v->what, lab_text_of(&v->text), b->talk_user); /* (that may end it) */
        event_free(v);
    }
    x = b->talker == n ? take_trip(n) : NULL;
    if (x) {
        char *why = NULL; /* (a copy: the session may go with leave) */
        int works = n->works;
        lab_copy_text(&why, n->outcome);
        leave(b, &b->talker);
        b->ended_fn(works ? NULL : why ? why : "Out of memory", x->part, b->talk_user);
        free(why);
        trip_free(x);
    }
}

void lab_backend_open_chat(lab_backend *b, const lab_running *r, lab_talk_fn told, lab_ended_fn ended, void *user) {
    const char *why;
    leave(b, &b->talker);
    b->talk_fn = told;
    b->ended_fn = ended;
    b->talk_user = user;
    b->talker = start_trip(b, r, TRIP_TALK, &why);
    if (!b->talker) ended(why, LAB_PART_NONE, user);
}

void lab_backend_say(lab_backend *b, const char *line) {
    session *n = b->talker;
    talk_event *v = n ? new_event(LAB_TALK_LINE, line, strlen(line)) : NULL;
    if (!v) return;
    SDL_LockMutex(n->mutex);
    if (n->errand.trip) add_event(&n->errand.trip->said, v);
    SDL_SignalCondition(n->changed);
    SDL_UnlockMutex(n->mutex);
}

int lab_backend_is_running(const lab_backend *b) { return b->runner != NULL; }
int lab_backend_is_chatting(const lab_backend *b) { return b->talker != NULL; }

void lab_backend_end_chat(lab_backend *b) { leave(b, &b->talker); }

/* the name of the profile in use; "" until it is known */
static const char *in_use(const lab_backend *b) {
    if (lab_or_none(b->now->profile)[0]) return b->now->profile;
    return b->shown ? lab_or_none(b->shown->profile) : "";
}

static int is_in_use(const lab_backend *b, const char *profile) { return *profile && !strcmp(profile, in_use(b)); }

void lab_backend_give_password(lab_backend *b, const char *password) {
    session *n = b->now;
    keep_password(b, in_use(b), password);
    SDL_LockMutex(n->mutex);
    lab_config_set(&n->password, password); /* (whole; without memory, it is asked for again) */
    n->asked = WAKE_RETRY;
    SDL_SignalCondition(n->changed);
    SDL_UnlockMutex(n->mutex);
}

/* ------------------------------------------------------ the test of a profile */

/* on the window's loop */
static void deliver_test(void *user) {
    lab_backend *b = user;
    session *n = b->test;
    char *text = NULL; /* (a copy: the session may go with leave) */
    int over, works;
    if (!n) return; /* it was cancelled */
    SDL_LockMutex(n->mutex);
    over = n->over;
    works = n->works;
    lab_copy_text(&text, n->outcome);
    SDL_UnlockMutex(n->mutex);
    if (!over) { /* (an older one posted this) */
        free(text);
        return;
    }
    leave(b, &b->test);
    b->test_fn(works, text ? text : "Out of memory", b->test_user);
    free(text);
}

void lab_backend_test_profile(lab_backend *b, const lab_profile_values *was, const lab_profile_values *now,
                              lab_test_fn fn, void *user) {
    lab_config *c = calloc(1, sizeof *c);
    char *err = NULL; /* (whole) */
    errand e = {0};
    lab_backend_cancel_test(b);
    b->test_fn = fn;
    b->test_user = user;
    if (c && lab_profile_config(was, now, c, &err)) {
        config_free(c);
        c = NULL;
    }
    e.test = c;
    if (c) b->test = session_start(b, lab_or_none(was->name), &e);
    if (!b->test) fn(0, err ? err : "out of memory", user);
    free(err);
}

void lab_backend_cancel_test(lab_backend *b) {
    if (b) leave(b, &b->test);
}

/* ----------------------------------------------------- the configuration */

/* The file has changed: what is in use is read again as the profile `next`, or else (NULL) only the list changes. */
static int after_change(lab_backend *b, const char *next, char **err) {
    session *n = b->now;
    if (next && lab_backend_switch(b, next)) {
        lab_say(err, "client.conf is changed, but there is no memory to connect");
        return -1;
    }
    if (next) return 0;
    SDL_LockMutex(n->mutex);
    n->list = 1;
    SDL_SignalCondition(n->changed);
    SDL_UnlockMutex(n->mutex);
    return 0;
}

static int is_other_login(const lab_profile_values *a, const lab_profile_values *b) {
    return strcmp(lab_or_none(a->token), lab_or_none(b->token)) || strcmp(lab_or_none(a->user), lab_or_none(b->user)) ||
           strcmp(lab_or_none(a->password), lab_or_none(b->password));
}

/* The user saved another login in the profile: it is tried, also if it was refused once. */
static void want_login(lab_backend *b, const char *profile) {
    char *path = lab_config_path();
    lab_message m = {NULL, NULL};
    lab_config c = {0};
    if (path && !lab_config_read(path, profile, &c, &m)) lab_refusals_remove(b->refusals, &c);
    lab_message_give(&m, NULL, 0);
    lab_config_free(&c);
    free(path);
}

/* What follows once it is written, on the window's loop. As after_change. */
static int follow_writing(lab_backend *b, const writing *w, char **err) {
    const char *name = lab_or_none(w->was.name), *now = lab_or_none(w->now.name);
    int stuck = b->shown && b->shown->connection == LAB_CONNECTION_NONE && b->shown->failure == LAB_FAILURE_SETTINGS;
    switch (w->kind) {
    case WRITE_PROFILE:
        move_password(b, &w->was, &w->now);
        if (is_other_login(&w->was, &w->now)) want_login(b, now);
        return after_change(b, is_in_use(b, name) ? now : NULL, err);
    case WRITE_CORRECTION:
        return after_change(b, stuck || is_in_use(b, name) ? lab_or_none(b->now->profile) : NULL, err);
    case WRITE_DELETION:
        forget_password(b, name);
        return after_change(b, !is_in_use(b, name) ? NULL : strcmp(name, lab_or_none(w->first)) ? name : "", err);
    default: return 0;
    }
}

/* Start with the next one, if none is written now. */
static void write_next(lab_backend *b) {
    while (!b->writer && b->writings) {
        writing *w = b->writings;
        lab_done_fn fn = w->fn;
        void *user = w->user;
        errand e = {0};
        b->writings = w->next;
        e.writing = w;
        b->writer = session_start(b, "", &e); /* (w is freed with it, or here when it cannot start) */
        if (!b->writer) fn("out of memory", user);
    }
}

/* on the window's loop */
static void deliver_writing(void *user) {
    lab_backend *b = user;
    session *n = b->writer;
    char *why = NULL; /* (whole: round 5c had 1200 bytes) */
    writing *w;
    int works;
    SDL_LockMutex(n->mutex);
    works = n->works;
    if (!lab_copy_text(&why, lab_or_none(n->outcome))) why = NULL;
    w = n->errand.writing;
    n->errand.writing = NULL;
    SDL_UnlockMutex(n->mutex);
    leave(b, &b->writer);
    if (works) works = !follow_writing(b, w, &why);
    w->fn(works ? NULL : why ? why : "Out of memory", w->user);
    free(why);
    writing_free(w);
    write_next(b);
}

/* one that is asked for about this profile; NULL: there is no memory, and that is said */
static writing *new_writing(writing_kind kind, const char *profile, lab_done_fn fn, void *user) {
    writing *w = calloc(1, sizeof *w);
    if (!w) {
        fn("out of memory", user);
        return NULL;
    }
    w->kind = kind;
    if (!lab_copy_text(&w->was.name, lab_or_none(profile))) {
        free(w);
        fn("out of memory", user);
        return NULL;
    }
    w->fn = fn;
    w->user = user;
    return w;
}

static void write_soon(lab_backend *b, writing *w) {
    writing **at = &b->writings;
    while (*at) at = &(*at)->next;
    *at = w;
    write_next(b);
}

void lab_backend_save_profile(lab_backend *b, const lab_profile_values *was, const lab_profile_values *now,
                              lab_done_fn fn, void *user) {
    writing *w = new_writing(WRITE_PROFILE, was->name, fn, user);
    if (!w) return;
    lab_profile_values_free(&w->was);
    if (lab_profile_values_copy(&w->was, was) || lab_profile_values_copy(&w->now, now)) {
        writing_free(w);
        fn("out of memory", user);
        return;
    }
    write_soon(b, w);
}

void lab_backend_delete_profile(lab_backend *b, const char *name, lab_done_fn fn, void *user) {
    writing *w = new_writing(WRITE_DELETION, name, fn, user);
    if (w) write_soon(b, w);
}

void lab_backend_correct_profile(lab_backend *b, const char *name, const lab_fault *fault, const char *line,
                                 lab_done_fn fn, void *user) {
    writing *w = new_writing(WRITE_CORRECTION, name, fn, user);
    if (!w) return;
    if (lab_fault_copy(&w->fault, fault) || !lab_copy_text(&w->line, lab_or_none(line))) { /* (whole) */
        writing_free(w);
        fn("out of memory", user);
        return;
    }
    write_soon(b, w);
}

void lab_backend_save_password(lab_backend *b, lab_done_fn fn, void *user) {
    writing *w = new_writing(WRITE_PASSWORD, in_use(b), fn, user);
    if (!w) return;
    if (!lab_copy_text(&w->now.password, password_for(b, in_use(b)))) { /* (whole) */
        writing_free(w);
        fn("out of memory", user);
        return;
    }
    write_soon(b, w);
}

/* ----------------------------------------------- files that are sent or written */

static int is_for_server(const lab_chore *x) { return x->kind != LAB_CHORE_PACK && !x->is_local; }

/* on the window's loop */
static void deliver_chore(void *user) {
    lab_backend *b = user;
    session *n = b->worker;
    char *why = NULL; /* (a copy: the session may go with leave) */
    lab_sent sent;
    chore *x = NULL;
    int works;
    if (!n) return; /* it was stopped */
    SDL_LockMutex(n->mutex);
    sent = n->errand.chore->sent_now;
    works = n->works;
    lab_copy_text(&why, n->outcome);
    if (n->over) {
        x = n->errand.chore;
        n->errand.chore = NULL;
    }
    SDL_UnlockMutex(n->mutex);
    if (!x) {
        free(why);
        b->chore_fn(&sent, b->chored_user);
        return;
    }
    leave(b, &b->worker);
    if (is_for_server(x->wish)) read_soon(b);
    b->chored_fn(works ? NULL : why ? why : "Out of memory", &x->done, b->chored_user);
    free(why);
    chore_free(x);
}

void lab_backend_do_chore(lab_backend *b, const lab_chore *x, lab_sending_fn progress, lab_chored_fn fn, void *user) {
    static const lab_chored nothing;
    errand e = {0};
    leave(b, &b->worker);
    b->chore_fn = progress;
    b->chored_fn = fn;
    b->chored_user = user;
    e.login = is_for_server(x) ? copy_login(b) : copy_preferences();
    if (!e.login) {
        fn(is_for_server(x) ? "There is no connection to a server" : "Out of memory", &nothing, user);
        return;
    }
    if (x->project[0] && lab_config_set(&e.login->project, x->project)) { /* (whole) */
        config_free(e.login);
        fn("Out of memory", &nothing, user);
        return;
    }
    e.chore = calloc(1, sizeof *e.chore);
    if (e.chore) e.chore->wish = lab_chore_copy(x);
    if (e.chore && e.chore->wish) b->worker = session_start(b, "", &e);
    else errand_free(&e);
    if (!b->worker) fn("Out of memory", &nothing, user);
}

void lab_backend_stop_chore(lab_backend *b) { leave(b, &b->worker); }

/* ------------------------------------------------------ the records of runs */

/* on the window's loop */
static void deliver_export(void *user) {
    lab_backend *b = user;
    session *n = b->exporter;
    int over;
    if (!n) return;
    SDL_LockMutex(n->mutex);
    over = n->over;
    SDL_UnlockMutex(n->mutex);
    if (!over) return;
    b->exporter = NULL;
    SDL_WaitThread(n->thread, NULL);
    b->exported_fn(n->works ? NULL : n->outcome ? n->outcome : "Out of memory", n->errand.exporting->text,
                   b->exported_user);
    destroy(n);
}

void lab_backend_export(lab_backend *b, lab_export *x, lab_exported_fn fn, void *user) {
    errand e = {0};
    finish_export(b);
    b->exported_fn = fn;
    b->exported_user = user;
    e.exporting = calloc(1, sizeof *e.exporting);
    if (e.exporting) e.exporting->what = x;
    else lab_export_free(x);
    b->exporter = e.exporting ? session_start(b, "", &e) : NULL;
    if (!b->exporter) fn("Out of memory", NULL, user);
}

/* ---------------------------------------------------- a model for a dialog */

/* on the window's loop */
static void deliver_reading(void *user) {
    lab_backend *b = user;
    session *n = b->reader;
    int over;
    if (!n) return;
    SDL_LockMutex(n->mutex);
    over = n->over;
    SDL_UnlockMutex(n->mutex);
    if (!over) return;
    b->reader = NULL;
    SDL_WaitThread(n->thread, NULL);
    b->model_fn(n->works ? n->errand.reading->model : NULL, n->works ? NULL : n->outcome ? n->outcome : "Out of memory",
                b->model_user);
    destroy(n);
}

void lab_backend_forget_model(lab_backend *b) {
    if (!b->reader) return;
    session_stop(b->reader);
    SDL_WaitThread(b->reader->thread, NULL);
    destroy(b->reader);
    b->reader = NULL;
}

void lab_backend_read_model(lab_backend *b, int is_file, const char *where, const char *name, lab_model_fn fn,
                            void *user) {
    errand e = {0};
    lab_backend_forget_model(b);
    b->model_fn = fn;
    b->model_user = user;
    e.reading = calloc(1, sizeof *e.reading);
    if (e.reading) {
        e.reading->is_file = is_file;
        snprintf(e.reading->name, sizeof e.reading->name, "%s", name);
        e.login = is_file ? NULL : copy_login(b);
        if ((!is_file && !e.login) || !lab_copy_text(&e.reading->where, where ? where : "")) {
            reading_free(e.reading);
            e.reading = NULL;
        }
    }
    b->reader = e.reading ? session_start(b, "", &e) : NULL;
    if (!b->reader) fn(NULL, "Out of memory", user);
}

/* ---------------------------------------------------------- (round 6a) questions */

static lab_config *copy_preferences(void);

/* the next one that waits, if none is asked now */
static void ask_next(lab_backend *b) {
    errand e = {0};
    asked *x;
    while (!b->asker && (x = b->questions) != NULL) {
        lab_answer_fn fn = x->fn;
        void *user = x->user;
        int has_login;
        b->questions = x->next;
        x->next = NULL;
        memset(&e, 0, sizeof e);
        if (b->now && !x->q->is_local) {
            SDL_LockMutex(b->now->mutex);
            has_login = b->now->errand.login != NULL;
            SDL_UnlockMutex(b->now->mutex);
        } else {
            has_login = x->q->is_local;
        }
        e.login = !has_login ? NULL : x->q->is_local ? copy_preferences() : copy_login(b);
        if (!e.login) {
            asked_free(x);
            if (fn) fn(has_login ? "Out of memory" : "There is no connection to a server", NULL, "", user);
            continue;
        }
        e.asked = x;
        b->asker = session_start(b, "", &e); /* (it frees x when it cannot start: no memory or thread for it) */
        if (!b->asker && fn) fn("Out of memory", NULL, "", user);
    }
}

/* on the window's loop */
static void deliver_answer(void *user) {
    lab_backend *b = user;
    session *n = b->asker;
    asked *x;
    int over;
    if (!n) return;
    SDL_LockMutex(n->mutex);
    over = n->over;
    SDL_UnlockMutex(n->mutex);
    if (!over) return;
    b->asker = NULL;
    SDL_WaitThread(n->thread, NULL);
    x = n->errand.asked;
    n->errand.asked = NULL;
    if (x && x->fn)
        x->fn(n->works ? NULL : n->outcome && n->outcome[0] ? n->outcome : "Out of memory", x->ran.step,
              lab_text_of(&x->ran.out), x->user);
    asked_free(x);
    destroy(n);
    ask_next(b);
}

void lab_backend_ask(lab_backend *b, const lab_question *q, lab_answer_fn fn, void *user) {
    asked *x = calloc(1, sizeof *x), **at = &b->questions;
    if (x) x->q = lab_question_copy(q);
    if (!x || !x->q) {
        free(x);
        fn("Out of memory", NULL, "", user);
        return;
    }
    x->fn = fn;
    x->user = user;
    while (*at) at = &(*at)->next;
    *at = x;
    ask_next(b);
}

void lab_backend_forget_questions(lab_backend *b, void *user) {
    asked *x;
    if (!b) return;
    for (x = b->questions; x; x = x->next)
        if (x->user == user) x->fn = NULL;
    if (b->asker && b->asker->errand.asked && b->asker->errand.asked->user == user) b->asker->errand.asked->fn = NULL;
}

int lab_backend_is_asking(const lab_backend *b, const void *user) {
    const asked *x;
    for (x = b->questions; x; x = x->next)
        if (x->user == user && x->fn) return 1;
    return b->asker && b->asker->errand.asked && b->asker->errand.asked->user == user && b->asker->errand.asked->fn;
}

/* ---------------------------------------------------- (round 6b) a text, built */

/* on the window's loop */
static void deliver_built(void *user) {
    lab_backend *b = user;
    session *n = b->builder;
    building *x;
    lab_built out;
    lab_built_unit *next = NULL;
    lab_text text = {0}, labels = {0}, last = {0}, error = {0};
    const char *label;
    size_t i;
    int news, over;
    if (!n) return;
    x = n->errand.building;
    memset(&out, 0, sizeof out);
    SDL_LockMutex(n->mutex);
    news = x->has_news;
    over = n->over;
    x->has_news = 0;
    if (news) { /* (copies: the thread goes on meanwhile) */
        lab_text_add(&text, lab_text_of(&x->text), x->text.n);
        lab_text_add(&labels, lab_text_of(&x->labels), x->labels.n);
        lab_text_add(&last, lab_text_of(&x->last), x->last.n);
        lab_text_add(&error, lab_text_of(&x->error), x->error.n);
        next = x->next ? lab_copy_of(x->next, (x->count ? x->count : 1) * sizeof *next) : calloc(1, sizeof *next);
        out.count = next ? x->count : 0;
        out.chosen = x->chosen;
        out.tokens = x->tokens;
        out.is_over = x->is_over || over;
    }
    SDL_UnlockMutex(n->mutex);
    if (over) { /* (it has ended: all it had is told now) */
        b->builder = NULL;
        SDL_WaitThread(n->thread, NULL);
        n->errand.building = NULL;
    }
    for (i = 0, label = labels.s ? labels.s : ""; next && i < out.count; i++) {
        next[i].label = label;
        label += strlen(label) + 1;
    }
    out.text = lab_text_of(&text);
    out.size = text.n;
    out.next = next;
    out.last = lab_text_of(&last);
    if (news && x->fn) {
        int broken = text.is_broken || labels.is_broken || last.is_broken || error.is_broken || !next;
        x->fn(broken ? "Out of memory" : error.n ? lab_text_of(&error) : NULL, &out, x->user);
    }
    if (over) {
        building_free(x);
        destroy(n);
    }
    free(next);
    lab_text_free(&text);
    lab_text_free(&labels);
    lab_text_free(&last);
    lab_text_free(&error);
}

void lab_backend_build(lab_backend *b, const lab_question *q, const char *prime, long long top, lab_built_fn fn,
                       void *user) {
    building *x = calloc(1, sizeof *x);
    errand e = {0};
    lab_built none;
    int has_login = q->is_local;
    memset(&none, 0, sizeof none);
    none.text = "";
    none.last = "";
    none.is_over = 1;
    lab_backend_build_end(b); /* (one at a time) */
    if (x) x->q = lab_question_copy(q);
    if (!x || !x->q || !lab_copy_text(&x->prime, lab_or_none(prime))) {
        building_free(x);
        fn("Out of memory", &none, user);
        return;
    }
    x->top = top;
    x->fn = fn;
    x->user = user;
    if (b->now && !q->is_local) {
        SDL_LockMutex(b->now->mutex);
        has_login = b->now->errand.login != NULL;
        SDL_UnlockMutex(b->now->mutex);
    }
    e.login = !has_login ? NULL : q->is_local ? copy_preferences() : copy_login(b);
    if (!e.login) {
        building_free(x);
        fn(has_login ? "Out of memory" : "There is no connection to a server", &none, user);
        return;
    }
    e.building = x;
    b->builder = session_start(b, "", &e); /* (it frees x when it cannot start) */
    if (!b->builder) fn("Out of memory", &none, user);
}

static void want_built(lab_backend *b, int want, long long value, int reload) {
    session *n = b->builder;
    if (!n) return;
    SDL_LockMutex(n->mutex);
    if (want) {
        n->errand.building->want = want;
        n->errand.building->value = value;
    }
    n->errand.building->reload |= reload;
    SDL_SignalCondition(n->changed);
    SDL_UnlockMutex(n->mutex);
}

void lab_backend_build_choose(lab_backend *b, int id) { want_built(b, BUILD_CHOOSE, id, 0); }

void lab_backend_build_top(lab_backend *b, long long top) { want_built(b, BUILD_TOP, top, 0); }

void lab_backend_build_changed(lab_backend *b) { want_built(b, BUILD_NONE, 0, 1); }

void lab_backend_build_end(lab_backend *b) {
    if (b->builder && b->builder->errand.building) b->builder->errand.building->fn = NULL;
    leave(b, &b->builder);
}

int lab_backend_is_building(const lab_backend *b) { return b->builder != NULL; }

/* --------------------------------------------------- (round 6c) the network explorer */

/* on the window's loop */
static void deliver_explored(void *user) {
    lab_backend *b = user;
    session *n = b->explorer;
    exploring *x;
    explore_news *list, *w;
    lab_explored_fn fn;
    void *fn_user;
    unsigned gen = b->explorer_gen;
    int over;
    if (!n) return;
    x = n->errand.exploring;
    SDL_LockMutex(n->mutex);
    list = x->news;
    x->news = NULL;
    over = n->over;
    SDL_UnlockMutex(n->mutex);
    if (over) { /* (it has ended: all it had is told now, and n is the UI's) */
        b->explorer = NULL;
        SDL_WaitThread(n->thread, NULL);
        n->errand.exploring = NULL;
    }
    fn = x->fn;
    fn_user = x->user;
    while ((w = list) != NULL) {
        list = w->next;
        if (fn && b->explorer_gen == gen) fn(&w->e, fn_user); /* (fn may end it, or begin another: then no more) */
        explore_news_free(w);
    }
    if (over) {
        exploring_free(x);
        destroy(n);
    }
}

void lab_backend_explore(lab_backend *b, const lab_question *q, lab_explored_fn fn, void *user) {
    exploring *x = calloc(1, sizeof *x);
    errand e = {0};
    lab_explored none;
    int has_login = q->is_local;
    memset(&none, 0, sizeof none);
    lab_backend_explore_end(b); /* (one at a time) */
    b->explorer_gen++;
    if (x) x->q = lab_question_copy(q);
    if (!x || !x->q) {
        exploring_free(x);
        none.error = "Out of memory";
        fn(&none, user);
        return;
    }
    x->fn = fn;
    x->user = user;
    if (b->now && !q->is_local) {
        SDL_LockMutex(b->now->mutex);
        has_login = b->now->errand.login != NULL;
        SDL_UnlockMutex(b->now->mutex);
    }
    e.login = !has_login ? NULL : q->is_local ? copy_preferences() : copy_login(b);
    if (!e.login) {
        exploring_free(x);
        none.error = has_login ? "Out of memory" : "There is no connection to a server";
        fn(&none, user);
        return;
    }
    e.exploring = x;
    b->explorer = session_start(b, "", &e); /* (it frees x when it cannot start) */
    if (!b->explorer) {
        none.error = "Out of memory";
        fn(&none, user);
    }
}

static int explore_push(lab_backend *b, explore_ask *a) {
    session *n = b->explorer;
    explore_ask **at;
    if (!n || !n->errand.exploring || !n->errand.exploring->fn) {
        explore_ask_free(a);
        return -1;
    }
    SDL_LockMutex(n->mutex);
    for (at = &n->errand.exploring->asks; *at; at = &(*at)->next) continue;
    *at = a;
    SDL_SignalCondition(n->changed);
    SDL_UnlockMutex(n->mutex);
    return 0;
}

int lab_backend_explore_weights(lab_backend *b, long long tag, const lab_slice *slice) {
    explore_ask *a = calloc(1, sizeof *a);
    if (!a) return -1;
    a->what = LAB_EXPLORED_WEIGHTS;
    a->tag = tag;
    a->slice = *slice;
    return explore_push(b, a);
}

int lab_backend_explore_values(lab_backend *b, long long tag, const char *text, size_t n, long long pos,
                               const lab_neurons *asks, int count) {
    explore_ask *a = calloc(1, sizeof *a);
    if (a) {
        a->what = LAB_EXPLORED_VALUES;
        a->tag = tag;
        a->pos = pos;
        a->n = n;
        a->count = count;
        a->text = malloc(n + 1);
        a->asks = lab_copy_of(asks, (count > 0 ? (size_t)count : 1) * sizeof *asks);
    }
    if (!a || !a->text || !a->asks) {
        explore_ask_free(a);
        return -1;
    }
    memcpy(a->text, text, n);
    a->text[n] = '\0';
    return explore_push(b, a);
}

int lab_backend_explore_forget(lab_backend *b, long long tag) {
    session *n = b->explorer;
    explore_ask **at, *a = NULL;
    if (!n || !n->errand.exploring) return 0;
    SDL_LockMutex(n->mutex);
    for (at = &n->errand.exploring->asks; *at && (*at)->tag != tag; at = &(*at)->next) continue;
    if ((a = *at) != NULL) *at = a->next;
    SDL_UnlockMutex(n->mutex);
    explore_ask_free(a);
    return a != NULL;
}

void lab_backend_explore_changed(lab_backend *b) {
    session *n = b->explorer;
    if (!n || !n->errand.exploring) return;
    SDL_LockMutex(n->mutex);
    n->errand.exploring->reopen = 1;
    SDL_SignalCondition(n->changed);
    SDL_UnlockMutex(n->mutex);
}

void lab_backend_explore_end(lab_backend *b) {
    if (b->explorer && b->explorer->errand.exploring) b->explorer->errand.exploring->fn = NULL;
    if (b->explorer) b->explorer_gen++;
    leave(b, &b->explorer);
}

int lab_backend_is_exploring(const lab_backend *b) { return b->explorer != NULL; }
