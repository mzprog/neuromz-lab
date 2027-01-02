/* scenario.h — the app with servers, for the tests that need them (scenario.c).
 *
 * A scenario is a list of steps, run on the app's loop: wait until something is so, then check, and do the next
 * thing. All the while the time between two passes of the loop is measured: the window must not freeze. And the
 * servers' ports must not show. */
#ifndef LAB_SCENARIO_H
#define LAB_SCENARIO_H

#include "app.h"
#include "testing.h"

#define MAX_PASS_MS 1500 /* a pass of the loop, on a busy computer */
#define STEP_WAIT_MS 180000 /* (a step may train, on a busy computer) */

#define SLOW_MS 20
#define HOST "127.0.0.1"
#define TOKEN "lab-test-token-0123456789abcdef"
#define PASSWORD "a password for the test"

extern lab_app *app;
extern const nodis_theme *theme;
extern const char *cli_program;
extern char conf[1024]; /* the client configuration */

/* ------------------------------------------------------------ the servers */

/* one with a user, who has a token and two projects, and with the admin boss, who has PASSWORD */
typedef struct test_server {
    const char *folder; /* in the test's: its files */
    const char *mode;   /* [auth] mode */
    const char *user, *scope, *token, *project; /* (the second one: the first is `default`) */
    int max_epochs;
    int max_running; /* jobs at the same time; 0: as many as a server lets by itself */
    const char *others; /* more users, as the server's tokens file has them: "NAME SCOPE TOKEN\n"; NULL: none */
    const char *more; /* more of its configuration, after the maximum of epochs; NULL: nothing */
    int port; /* 0: none yet */
    SDL_Process *process;
} test_server;

extern test_server gpu, studio;
/* (round 6d) The server program has this key in this section of its configuration (its --example-config): an older
 * one refuses a configuration with a key that it does not know. */
int server_knows(const char *section, const char *key);
extern int silent_port; /* listen_silently's */
extern int upload_ms;   /* with_slow_server: so long takes each piece that is sent to it, too; 0 at first */

/* the path of a file in the test's folder */
void in_dir(char *out, size_t n, const char *name);
/* make its files, start it, and create the project */
void new_server(test_server *v);
/* start it, on the port it had before, if any */
void start_server(test_server *v);
void stop_server(test_server *v);
/* how many logins it has refused since it was made, as its audit log says */
int logins_refused(const test_server *v);
/* the requests of op that the server has logged (its log: one line for each request it answered) */
int requests_of(const test_server *v, const char *op);
/* The file of a job of `gpu`, to free with SDL_free; NULL: there is no job of this number. */
char *load_job(int number);
/* Copy a model of the project `music` of `gpu`, in the server's folder: it must be stopped. (So a thousand models are
 * there in a moment.) */
void copy_stored(const char *from, const char *to);
/* The same with a dataset, and with the job j1: another one that ended as it, with this number. */
void copy_dataset(const char *from, const char *to);
void copy_first_job(int number);
/* The same, as the k-th stage of n in the plan of this batch (n < 128), which ended in this state. */
void copy_first_job_as_stage(int number, const char *batch, int k, int n, const char *state);
/* a request by the admin: op, its arguments (names and texts in turn, then NULL), and a number if it has one */
void as_admin(const test_server *v, const char *op, const char *const *args, const char *number, long long value);
/* count requests op on one connection, the i-th with key = format of i (1 to count) and args */
void as_admin_count(const test_server *v, const char *op, const char *key, const char *format, int count,
                    const char *const *args);
/* It reads sizes of data past 2^31 - 1 (it has the capability wide-sizes, PROTOCOL.md §4.5): a server of NeuroMZ 2.3 or
 * later, and not one before (the tests also run with a neuromz-server of round 4a in the place of the one built here). */
int reads_wide_sizes(const test_server *v);
/* the server has this capability (PROTOCOL.md's: "no-fixed-limits", ...) */
int server_has(const test_server *v, const char *capability);
/* a port that takes connections and says nothing */
void open_silent_port(void);
/* a port of this test where nothing listens (it listened there, and stopped): a server that cannot be reached */
int closed_port(void);
/* the client configuration: the profile `gpu`, on this port and with this login, by default; and this computer */
void write_profile(int port, const char *login);

/* a table to train on, in the test's folder: a, b and a xor b, from row `first` of an endless one */
void write_table(const char *name, int rows, int first);

/* ------------------------------------------------------------ preparations */

/* the server `gpu` */
void with_server(void);
/* the same, but each answer takes SLOW_MS */
void with_slow_server(void);
/* the way to it is so from now on */
void go_by_relay(void);
/* a server that takes connections and says nothing */
void with_silence(void);
/* the profile is this computer, and the user sam */
void with_local(void);

/* ------------------------------------------------------------------ steps */

int connecting(void);
int connected(void);
int not_connected(void);
/* why the app is not connected, as the status says it: "" when it says nothing */
const char *status_error(void);

typedef struct step {
    int (*until)(void);
    void (*then)(void);
} step;

typedef struct scenario {
    const char *name;
    void (*prepare)(void);
    int check_ms, job_ms; /* the backend's intervals */
    step steps[32]; /* (the last one empty) */
} scenario;

extern Uint64 step_since; /* when the step before ended */

/* The longest pass of the window's loop from now on, in ms; longest_pass_ms() says it. */
void measure_passes(void);
double longest_pass_ms(void);
double longest_wall_ms(void); /* the same with the time other programs had the processor */
/* What the window's thread worked in its longest pass since: its processor time (Linux, macOS; elsewhere as
 * longest_pass_ms). Neither what other programs do nor what it waits for (a lock that another thread of Lab holds,
 * while that thread waits for a processor) is in it. */
double longest_work_ms(void);
double work_ms(void); /* all that it has worked */
/* Ask the server a few times again, each when the answer before shows; then a step's `until` is so. refresh_ms: the
 * longest pass of the best of them. (What the computer does besides makes a pass longer now and then.) */
void start_refreshes(void);
int are_refreshed(void);
double refresh_ms(void);
/* What a pass may take: only an optimized build is measured, without tools that slow it down. */
#ifdef NDEBUG
#define SMOOTH_MS 50
#else
#define SMOOTH_MS MAX_PASS_MS
#endif

/* Run the scenario that the arguments name: SCENARIO NEUROMZ-SERVER NEUROMZ DIR, with DIR a folder for its files.
 * Returns the test's exit code. */
int run_scenario(int argc, char **argv, const scenario *all, size_t n);

#endif /* LAB_SCENARIO_H */
