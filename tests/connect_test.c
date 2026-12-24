/* connect_test.c — the app and its connection: one scenario of those at the end, with a neuromz-server of its own on
 * a free port of this computer, or without one.
 *
 *   connect_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files
 *
 * A scenario is a list of steps, run on the app's loop: wait until something is so, then check, and do the next
 * thing. All the while the time between two passes of the loop is measured: the window must not freeze. */
#include "app.h"
#include "testing.h"

#include <nmzp.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INTERVAL_MS 300 /* between two checks of the connection */
#define TIMEOUT_MS 10000 /* the backend's, for the server's answers */
#define MAX_PASS_MS 1500 /* a pass of the loop, on a busy computer */
#define PORT_WAIT_MS 30000

#define HOST "127.0.0.1"
#define TOKEN "lab-test-token-0123456789abcdef"
#define PASSWORD "a password for the test"

static const char *server_program, *cli_program, *dir;
static char conf[1024];
static lab_app *app;
static const nodis_theme *theme;

/* ------------------------------------------------------------- the server */

static SDL_Process *server;
static int port;

static void in_dir(char *out, size_t n, const char *name) { snprintf(out, n, "%s/%s", dir, name); }

/* its configuration, all in the test's folder; one user with a token, an admin with a password */
static void prepare_server(void) {
    char path[1024], text[8192];
    const char *args[] = {server_program, "--config", path, "--create-admin", "boss", NULL};
    char *said;
    int code = -1;
    snprintf(text, sizeof text,
             "[auth]\nmode = users\npassword_iterations = 4096\n"
             "accounts_file = %s/accounts.json\ntokens_file = %s/tokens\n"
             "[storage]\nmodels_dir = %s/models\ndatasets_dir = %s/datasets\n[jobs]\ndir = %s/jobs\n"
             "[limits]\nmax_epochs = 77\n[logging]\nfile = %s/server.log\naudit_file = %s/audit.log\n",
             dir, dir, dir, dir, dir, dir, dir);
    in_dir(path, sizeof path, "tokens");
    CHECK(write_private(path, "sam train " TOKEN "\n") == 0);
    in_dir(path, sizeof path, "server.conf");
    CHECK(write_private(path, text) == 0);
    said = run_program(args, PASSWORD "\n", &code);
    CHECK(code == 0);
    if (code) fprintf(stderr, "  %s\n", said ? said : "");
    SDL_free(said);
}

/* start it, on the port it had before, if any */
static void start_server(void) {
    char config[1024], port_file[1024], number[16];
    const char *const args[] = {server_program, "--config", config, "--port", number, "--port-file", port_file, NULL};
    Uint64 end = SDL_GetTicks() + PORT_WAIT_MS;
    in_dir(config, sizeof config, "server.conf");
    in_dir(port_file, sizeof port_file, "port");
    SDL_RemovePath(port_file);
    snprintf(number, sizeof number, "%d", port);
    port = 0;
    server = start_program(args, NULL, 0);
    while (server && !port && SDL_GetTicks() < end && !SDL_WaitProcess(server, false, NULL)) {
        char *text = SDL_LoadFile(port_file, NULL);
        port = text ? atoi(text) : 0;
        SDL_free(text);
        SDL_Delay(20);
    }
    CHECK(port > 0 && port != NMZP_DEFAULT_PORT);
}

static void stop_server(void) {
    if (!server) return;
    SDL_KillProcess(server, false);
    CHECK(SDL_WaitProcess(server, true, NULL));
    SDL_DestroyProcess(server);
    server = NULL;
}

/* a second project of sam's, made by the admin */
static void add_project(void) {
    nmzp_client *c = malloc(sizeof *c);
    nmzp_error e;
    nmzp_buf b;
    nmzp_mw w;
    CHECK(c != NULL);
    if (!c) return;
    nmzp_client_init(c, HOST, port, NULL);
    nmzp_client_login(c, "boss", PASSWORD);
    nmzp_buf_init(&b);
    nmzp_mw_init(&w, &b);
    nmzp_mw_map(&w);
    nmzp_mw_kstr(&w, "op", "projects.create");
    nmzp_mw_kstr(&w, "name", "music");
    nmzp_mw_kstr(&w, "owner", "sam");
    nmzp_mw_end_map(&w);
    CHECK(nmzp_call(c, &b, NULL, &e) == 0);
    nmzp_buf_free(&b);
    nmzp_client_close(c);
    free(c);
}

/* the profile `gpu` of the client configuration, with this login */
static void write_profile(const char *login) {
    char text[1024];
    snprintf(text, sizeof text,
             "default = gpu\n[gpu]\nhost = " HOST "\nport = %d\n%s\nsave = server\n[local]\nmode = local\n",
             port, login);
    CHECK(write_private(conf, text) == 0);
}

/* ---------------------------------------------------- servers that are not */

static nmzp_socket listener = NMZP_NO_SOCKET, callers[64];
static int caller_count;

/* a port that takes connections and says nothing */
static void listen_silently(void) {
    char err[200];
    listener = nmzp_listen(HOST, 0, 1, &port, err, sizeof err);
    CHECK(listener != NMZP_NO_SOCKET);
    write_profile("token = " TOKEN);
}

/* one that does not even take them: its queue is full */
static void listen_full(void) {
    char err[200];
    nmzp_socket s;
    listen_silently();
    while (caller_count < (int)COUNT(callers) && (s = nmzp_connect(HOST, port, 200, err, sizeof err)) != NMZP_NO_SOCKET)
        callers[caller_count++] = s;
    CHECK(caller_count < (int)COUNT(callers));
}

/* ----------------------------------------------------------------- checks */

static int is(lab_connection c) { return app->status && app->status->connection == c; }
static int connecting(void) { return is(LAB_CONNECTION_CONNECTING); }
static int connected(void) { return is(LAB_CONNECTION_CONNECTED); }
static int not_connected(void) { return is(LAB_CONNECTION_NONE); }

static void check_connection(nodis_color color, const char *text) {
    CHECK(has_color(app->topbar.dot, color));
    CHECK(has_color(app->statusbar.dot, color));
    CHECK(says(app->statusbar.text, "text", text));
}

static void check_account(const char *letter, const char *account, const char *role) {
    CHECK(says(app->topbar.avatar, "text", letter));
    CHECK(says(app->topbar.account, "text", account));
    CHECK(says(app->topbar.role, "text", role));
}

/* there is an error with this in it, and the tooltip shows it */
static void check_error(const char *text) {
    CHECK(app->status->error[0] && strstr(app->status->error, text) != NULL);
    if (!strstr(app->status->error, text)) fprintf(stderr, "  the error is \"%s\"\n", app->status->error);
    CHECK(says(app->statusbar.connection, "tooltip", app->status->error));
}

static void check_cpu(void) {
    const lab_status *s = app->status;
    CHECK(s->device_count == 2);
    CHECK(same_text(s->devices[0].name, "cpu") && s->devices[0].ready && s->devices[0].description[0]);
    CHECK(same_text(s->devices[1].name, "cuda") && (s->devices[1].ready || s->devices[1].reason[0]));
    CHECK(s->default_device[0]);
}

/* what the server says to sam */
static void check_server(void) {
    const lab_status *s = app->status;
    size_t i;
    int epochs = 0;
    check_connection(theme->success, "Connected · " HOST);
    check_account("S", "sam@" HOST, "trainer · gpu");
    CHECK(same_text(s->server, "neuromz-server") && s->version[0]);
    CHECK(same_text(s->user, "sam") && same_text(s->role_project, "default"));
    CHECK(s->uptime_s >= 0 && s->uptime_s < 60);
    CHECK(s->storage_used == 0);
    for (i = 0; i < s->limit_count; i++) epochs |= !strcmp(s->limits[i].name, "max_epochs") && s->limits[i].value == 77;
    CHECK(epochs);
    CHECK(s->project_count == 2);
    if (s->project_count == 2) {
        CHECK(same_text(s->projects[0].name, "default") && s->projects[0].is_default);
        CHECK(same_text(s->projects[1].name, "music") && same_text(s->projects[1].owner, "sam"));
    }
    check_cpu();
}

/* the neuromz program says this too, with the same configuration */
static void check_cli(const char *command, const char *what, const char *want) {
    const char *const args[] = {cli_program, command, what, "--full", NULL};
    int code = -1;
    char *said = run_program(args, NULL, &code);
    CHECK(code == 0 && said && strstr(said, want));
    if (!said || !strstr(said, want))
        fprintf(stderr, "  the program says: %s\n  expected: %s\n", said ? said : "", want);
    SDL_free(said);
}

static void check_as_cli(void) {
    const lab_status *s = app->status;
    char want[512];
    size_t i;
    snprintf(want, sizeof want, "%s %s (", s->server, s->version);
    check_cli("show", "server", want);
    snprintf(want, sizeof want, "You: %s (", s->user);
    check_cli("show", "server", want);
    snprintf(want, sizeof want, "; %s in %s", s->role, s->role_project);
    check_cli("show", "server", want);
    for (i = 0; i < s->project_count; i++) {
        snprintf(want, sizeof want, "%s%-20s owner %-14s", s->projects[i].is_default ? "*" : " ", s->projects[i].name,
                 s->projects[i].owner[0] ? s->projects[i].owner : "-");
        check_cli("project", "list", want);
    }
    for (i = 0; i < s->device_count; i++) {
        const lab_device *d = &s->devices[i];
        snprintf(want, sizeof want, "  %-6s %s%s", d->name, d->ready ? "ready: " : "not usable: ",
                 d->ready ? d->description : d->reason);
        check_cli("show", "device", want);
    }
}

/* ------------------------------------------------------------------ steps */

static Uint64 last_pass, step_since, noted; /* times */

static int note_reached(void) { return SDL_GetTicks() >= noted; }
static void look_again_in(Uint64 ms) { noted = SDL_GetTicks() + ms; }

static void hover_connection(void) {
    check_server();
    check_as_cli();
    mouse_to(app->statusbar.connection);
}
static int tooltip_is_fresh(void) {
    return (nodis_node_state(app->statusbar.connection) & NODIS_STATE_HOVER) != 0;
}
static void lose_server(void) {
    CHECK(says(app->statusbar.connection, "tooltip", "Checked 0 s ago"));
    stop_server();
}
static void at_lost(void) {
    CHECK(SDL_GetTicks() - step_since < TIMEOUT_MS);
    check_connection(theme->danger, "Not connected · " HOST);
    check_account("S", "sam@" HOST, "trainer · gpu"); /* (who it was) */
    check_error(app->status->error); /* the server's goodbye, or that there is none */
}
static int gone(void) { return not_connected() && strstr(app->status->error, "cannot connect") != NULL; }
static void at_gone(void) {
    check_connection(theme->danger, "Not connected · " HOST);
    check_error("cannot connect to " HOST);
    start_server();
}
static void at_back(void) {
    check_server();
    close_window();
}

static void at_password(void) {
    check_connection(theme->success, "Connected · " HOST);
    CHECK(says(app->topbar.avatar, "text", "B") && says(app->topbar.account, "text", "boss@" HOST));
    CHECK(app->status->project_count == 2);
    close_window();
}

static const lab_status *refusal;
static void at_refused(void) {
    check_connection(theme->danger, "Not connected · " HOST);
    check_account("?", HOST, "gpu");
    check_error("unauthorized: ");
    refusal = app->status;
    look_again_in(4 * INTERVAL_MS);
}
static void at_refused_still(void) {
    CHECK(app->status == refusal); /* it was not tried again so soon */
    close_window();
}

static void at_silent(void) {
    check_connection(theme->warning, "Connecting · " HOST);
    CHECK(says(app->statusbar.connection, "tooltip", "Never checked"));
    click(app->sidemenu.entries[LAB_PAGE_JOBS].button);
}
static int at_jobs(void) { return app->pages.current == LAB_PAGE_JOBS; }
static void on_jobs(void) { CHECK(connecting()); } /* (the window goes on meanwhile) */
static void at_timeout(void) {
    CHECK(SDL_GetTicks() - noted < TIMEOUT_MS + MAX_PASS_MS);
    check_connection(theme->danger, "Not connected · " HOST);
    check_error("sent no greeting within 10 s");
    close_window();
}

static void at_local(void) {
    const char *user = SDL_getenv("USER");
    char account[256];
    snprintf(account, sizeof account, "%s@this computer", user);
    check_connection(theme->success, "Connected · this computer");
    check_account("S", account, "local");
    check_cpu();
    CHECK(app->status->project_count == 0);
    close_window();
}

static void at_broken(void) {
    char want[1200];
    snprintf(want, sizeof want, "%s:2: expected KEY = VALUE", conf);
    check_connection(theme->danger, "Not connected");
    check_account("?", "Not connected", "No profile");
    CHECK(says(app->statusbar.connection, "tooltip", want));
    close_window();
}

/* -------------------------------------------------------------- scenarios */

static void with_server(void) {
    prepare_server();
    start_server();
    add_project();
    write_profile("token = " TOKEN);
}
static void with_password(void) {
    with_server();
    write_profile("user = boss\npassword_command = echo " PASSWORD);
}
static void with_wrong_token(void) {
    with_server();
    write_profile("token = not-the-token");
}
static void with_local(void) {
    set_variable("USER", "sam");
    set_variable("USERNAME", "sam");
    CHECK(write_private(conf, "default = local\n[local]\nmode = local\n") == 0);
}
static void with_broken(void) { CHECK(write_private(conf, "default = gpu\nhost\n") == 0); }

typedef struct step {
    int (*until)(void);
    void (*then)(void);
} step;

typedef struct scenario {
    const char *name;
    void (*prepare)(void);
    step steps[6]; /* (the last one empty) */
} scenario;

static const scenario scenarios[] = {
    {"server", with_server,
     {{connected, hover_connection}, {tooltip_is_fresh, lose_server}, {not_connected, at_lost},
      {gone, at_gone}, {connected, at_back}}},
    {"password", with_password, {{connected, at_password}}},
    {"refused", with_wrong_token, {{not_connected, at_refused}, {note_reached, at_refused_still}}},
    {"silent", listen_silently, {{connecting, at_silent}, {at_jobs, on_jobs}, {not_connected, at_timeout}}},
    {"close", listen_silently, {{connecting, close_window}}},
    {"close-unanswered", listen_full, {{connecting, close_window}}},
    {"local", with_local, {{connected, at_local}}},
    {"broken", with_broken, {{not_connected, at_broken}}},
};

static const step the_end, *next;
static Uint64 longest_pass;

static void on_pass(void *user) {
    Uint64 now = SDL_GetTicks();
    (void)user;
    if (now - last_pass > longest_pass) longest_pass = now - last_pass;
    if (next->until) {
        if (next->until()) {
            next->then();
            next++;
            step_since = SDL_GetTicks();
        } else if (now - step_since > PORT_WAIT_MS) {
            CHECK(!"the next step comes in time");
            next = &the_end;
            close_window();
        }
    }
    SDL_Delay(5);
    last_pass = SDL_GetTicks(); /* (without what the step itself did: it starts and stops servers) */
    CHECK(nodis_window_post(app->win, on_pass, NULL) == NODIS_OK);
}

static void run(const scenario *s) {
    Uint64 closing;
    CHECK(lab_app_create(&app) == NODIS_OK);
    if (!app) return;
    theme = nodis_window_theme(app->win);
    next = s->steps;
    noted = step_since = last_pass = SDL_GetTicks();
    CHECK(nodis_window_post(app->win, on_pass, NULL) == NODIS_OK);
    CHECK(lab_app_connect(app, INTERVAL_MS) == NODIS_OK);
    CHECK(lab_app_run(app) == NODIS_OK);
    CHECK(!next->until); /* it ended by the last step */
    closing = SDL_GetTicks();
    lab_app_free(app);
    closing = SDL_GetTicks() - closing;
    printf("%s: the longest pass took %d ms, closing %d ms\n", s->name, (int)longest_pass, (int)closing);
    CHECK(longest_pass < MAX_PASS_MS);
    CHECK(closing < MAX_PASS_MS);
}

/* how long ago the check was, in whole seconds */
static void check_tooltip(void) {
    const lab_status s = {.connection = LAB_CONNECTION_CONNECTED, .last_checked = 1000};
    char text[64];
    lab_connection_tooltip(&s, 13900, text, sizeof text);
    CHECK(same_text(text, "Checked 12 s ago"));
}

int main(int argc, char **argv) {
    size_t i;
    int k;
    if (argc != 5) {
        fprintf(stderr, "usage: connect_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR\n");
        return 2;
    }
    server_program = argv[2];
    cli_program = argv[3];
    dir = argv[4];
    in_dir(conf, sizeof conf, "client.conf");
    CHECK(SDL_CreateDirectory(dir));
    set_variable("NEUROMZ_CLIENT_CONFIG", conf);
    set_variable("NEUROMZ_PROJECT", NULL);
    check_tooltip();
    for (i = 0; i < COUNT(scenarios) && strcmp(scenarios[i].name, argv[1]); i++) {
    }
    CHECK(i < COUNT(scenarios));
    if (i < COUNT(scenarios)) {
        scenarios[i].prepare();
        run(&scenarios[i]);
    }
    stop_server();
    for (k = 0; k < caller_count; k++) nmzp_close(callers[k]);
    if (listener != NMZP_NO_SOCKET) nmzp_close(listener);
    SDL_Quit();
    return checks_done(argv[1]);
}
