/* scenario.c — the app with a server: a neuromz-server of the test's own on a free port of this computer. */
#include "scenario.h"

#include <nmzp.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PORT_WAIT_MS 30000

lab_app *app;
const nodis_theme *theme;
const char *cli_program;
char conf[1024];
static const char *server_program, *dir;

/* ------------------------------------------------------------- the server */

static SDL_Process *server;
int port;

void in_dir(char *out, size_t n, const char *name) { snprintf(out, n, "%s/%s", dir, name); }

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
void start_server(void) {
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

void stop_server(void) {
    if (!server) return;
    SDL_KillProcess(server, false);
    CHECK(SDL_WaitProcess(server, true, NULL));
    SDL_DestroyProcess(server);
    server = NULL;
}

void as_admin(const char *op, const char *const *args, const char *number, long long value) {
    nmzp_client *c = malloc(sizeof *c);
    nmzp_error e;
    nmzp_buf b;
    nmzp_mw w;
    int failed;
    CHECK(c != NULL);
    if (!c) return;
    nmzp_client_init(c, HOST, port, NULL);
    nmzp_client_login(c, "boss", PASSWORD);
    nmzp_buf_init(&b);
    nmzp_mw_init(&w, &b);
    nmzp_mw_map(&w);
    nmzp_mw_kstr(&w, "op", op);
    for (; *args; args += 2) nmzp_mw_kstr(&w, args[0], args[1]);
    if (number) nmzp_mw_kint(&w, number, value);
    nmzp_mw_end_map(&w);
    failed = nmzp_call(c, &b, NULL, &e);
    CHECK(!failed);
    if (failed) fprintf(stderr, "  %s: %s\n", op, e.message);
    nmzp_buf_free(&b);
    nmzp_client_close(c);
    free(c);
}

/* the profile `gpu` of the client configuration, with this login */
void write_profile(const char *login) {
    char text[1024];
    snprintf(text, sizeof text,
             "default = gpu\n[gpu]\nhost = " HOST "\nport = %d\n%s\nsave = server\n[local]\nmode = local\n",
             port, login);
    CHECK(write_private(conf, text) == 0);
}

/* ---------------------------------------------------- servers that are not */

static nmzp_socket listener = NMZP_NO_SOCKET;

/* a port that takes connections and says nothing */
void listen_silently(void) {
    char err[200];
    listener = nmzp_listen(HOST, 0, 1, &port, err, sizeof err);
    CHECK(listener != NMZP_NO_SOCKET);
    write_profile("token = " TOKEN);
}

/* ------------------------------------------------------------ preparations */

void with_server(void) {
    static const char *const music[] = {"name", "music", "owner", "sam", NULL}; /* a second project of sam's */
    prepare_server();
    start_server();
    as_admin("projects.create", music, NULL, 0);
    write_profile("token = " TOKEN);
}

void with_local(void) {
    set_variable("USER", "sam");
    set_variable("USERNAME", "sam");
    CHECK(write_private(conf, "default = local\n[local]\nmode = local\n") == 0);
}

/* --------------------------------------------------------------- the steps */

static int is(lab_connection c) { return app->status && app->status->connection == c; }
int connecting(void) { return is(LAB_CONNECTION_CONNECTING); }
int connected(void) { return is(LAB_CONNECTION_CONNECTED); }
int not_connected(void) { return is(LAB_CONNECTION_NONE); }

static const step the_end, *next;
static Uint64 last_pass, longest_pass;
static int steps_done;
static int was_so; /* what the step waits for was so at the last pass; since then the window laid it out and drew it */
Uint64 step_since;

/* the number of the server's port is in a text of n or of what is in it */
static int shows_port(const nodis_node *n) {
    static const char *const keys[] = {"text", "title", "tooltip", "value", "placeholder"};
    char number[16];
    size_t i;
    nodis_node *k;
    snprintf(number, sizeof number, "%d", port);
    for (i = 0; port && i < COUNT(keys); i++) {
        const char *text, *at;
        if (nodis_node_get_string(n, keys[i], &text) != NODIS_OK) continue;
        for (at = text; (at = strstr(at, number)) != NULL; at++) {
            if (at > text && (at[-1] == '.' || SDL_isdigit((unsigned char)at[-1]))) continue; /* (0.12543) */
            fprintf(stderr, "  the port shows: \"%s\"\n", text);
            return 1;
        }
    }
    for (k = nodis_node_first_child((nodis_node *)n); k; k = nodis_node_next_sibling(k))
        if (shows_port(k)) return 1;
    return 0;
}

static void on_pass(void *user) {
    Uint64 now = SDL_GetTicks();
    (void)user;
    if (now - last_pass > longest_pass) longest_pass = now - last_pass;
    CHECK(!shows_port(nodis_window_root(app->win)));
    if (next->until) {
        int so = next->until();
        if (so && !was_so) {
            was_so = 1;
        } else if (so) {
            next->then();
            next++;
            steps_done++;
            was_so = 0;
            step_since = SDL_GetTicks();
        } else if (now - step_since > STEP_WAIT_MS) {
            CHECK(!"the next step comes in time");
            fprintf(stderr, "  %d steps were done\n", steps_done);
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
    step_since = last_pass = SDL_GetTicks();
    CHECK(nodis_window_post(app->win, on_pass, NULL) == NODIS_OK);
    CHECK(lab_app_connect(app, s->check_ms, s->job_ms) == NODIS_OK);
    CHECK(lab_app_run(app) == NODIS_OK);
    CHECK(!next->until); /* it ended by the last step */
    closing = SDL_GetTicks();
    lab_app_free(app);
    closing = SDL_GetTicks() - closing;
    printf("%s: the longest pass took %d ms, closing %d ms\n", s->name, (int)longest_pass, (int)closing);
    CHECK(longest_pass < MAX_PASS_MS);
    CHECK(closing < MAX_PASS_MS);
}

int run_scenario(int argc, char **argv, const scenario *all, size_t n) {
    size_t i;
    if (argc != 5) {
        fprintf(stderr, "usage: %s SCENARIO NEUROMZ-SERVER NEUROMZ DIR\n", argv[0]);
        return 2;
    }
    server_program = argv[2];
    cli_program = argv[3];
    dir = argv[4];
    in_dir(conf, sizeof conf, "client.conf");
    CHECK(SDL_CreateDirectory(dir));
    set_variable("NEUROMZ_CLIENT_CONFIG", conf);
    set_variable("NEUROMZ_PROJECT", NULL);
    for (i = 0; i < n && strcmp(all[i].name, argv[1]); i++) {
    }
    CHECK(i < n);
    if (i < n) {
        all[i].prepare();
        run(&all[i]);
    }
    stop_server();
    if (listener != NMZP_NO_SOCKET) nmzp_close(listener);
    SDL_Quit();
    return checks_done(argv[1]);
}
