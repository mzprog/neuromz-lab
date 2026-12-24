/* scenario.h — the app with a server, for the tests that need one (scenario.c).
 *
 * A scenario is a list of steps, run on the app's loop: wait until something is so, then check, and do the next
 * thing. All the while the time between two passes of the loop is measured: the window must not freeze. And the
 * server's port must not show. */
#ifndef LAB_SCENARIO_H
#define LAB_SCENARIO_H

#include "app.h"
#include "testing.h"

#define MAX_PASS_MS 1500 /* a pass of the loop, on a busy computer */
#define STEP_WAIT_MS 90000 /* (a step may train, on a busy computer) */

#define HOST "127.0.0.1"
#define TOKEN "lab-test-token-0123456789abcdef"
#define PASSWORD "a password for the test"

extern lab_app *app;
extern const nodis_theme *theme;
extern const char *cli_program;
extern char conf[1024]; /* the client configuration */

/* ------------------------------------------------------------- the server */

extern int port; /* its port; 0: none yet */

/* the path of a file in the test's folder */
void in_dir(char *out, size_t n, const char *name);
/* start it, on the port it had before, if any */
void start_server(void);
void stop_server(void);
/* a request by the admin: op, its arguments (names and texts in turn, then NULL), and a number if it has one */
void as_admin(const char *op, const char *const *args, const char *number, long long value);
/* the profile `gpu` of the client configuration, with this login */
void write_profile(const char *login);
/* a port that takes connections and says nothing */
void listen_silently(void);

/* ------------------------------------------------------------ preparations */

/* a server with the user sam, who has a token and two projects */
void with_server(void);
/* the profile is this computer, and the user sam */
void with_local(void);

/* ------------------------------------------------------------------ steps */

int connecting(void);
int connected(void);
int not_connected(void);

typedef struct step {
    int (*until)(void);
    void (*then)(void);
} step;

typedef struct scenario {
    const char *name;
    void (*prepare)(void);
    int check_ms, job_ms; /* the backend's intervals */
    step steps[12]; /* (the last one empty) */
} scenario;

extern Uint64 step_since; /* when the step before ended */

/* Run the scenario that the arguments name: SCENARIO NEUROMZ-SERVER NEUROMZ DIR, with DIR a folder for its files.
 * Returns the test's exit code. */
int run_scenario(int argc, char **argv, const scenario *all, size_t n);

#endif /* LAB_SCENARIO_H */
