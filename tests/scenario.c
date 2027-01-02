/* scenario.c — the app with servers: neuromz-servers of the test's own on free ports of this computer. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L /* (clock_gettime, the processor time of a thread) */
#endif
#include "scenario.h"

#include "ui.h"

#include <nmzp.h>
#ifdef _WIN32
#include <winsock2.h>
#else
#include <sys/socket.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PORT_WAIT_MS 30000 /* a start that takes longer is told */

lab_app *app;
const nodis_theme *theme;
const char *cli_program;
char conf[1024];
static const char *server_program, *dir;

/* ------------------------------------------------------------ the servers */

test_server gpu = {"gpu", "users", "sam", "train", TOKEN, "music", 77, 0, NULL, NULL, 0, NULL};
test_server studio = {"studio", "users", "mia", "read", "studio-" TOKEN, "chess", 33, 0, NULL, NULL, 0, NULL};
static test_server *const servers[] = {&gpu, &studio};

void in_dir(char *out, size_t n, const char *name) { snprintf(out, n, "%s/%s", dir, name); }

/* the path of one of the server's files */
static void in_folder(const test_server *v, char *out, size_t n, const char *name) {
    snprintf(out, n, "%s/%s/%s", dir, v->folder, name);
}

/* its configuration, all in its folder; one user with a token, an admin with a password */
static void prepare_server(const test_server *v) {
    char path[1024], own[900], text[8192];
    const char *args[] = {server_program, "--config", path, "--create-admin", "boss", NULL};
    char *said;
    int code = -1;
    in_dir(own, sizeof own, v->folder);
    CHECK(SDL_CreateDirectory(own));
    snprintf(text, sizeof text, "%s %s %s\n%s", v->user, v->scope, v->token, v->others ? v->others : "");
    in_folder(v, path, sizeof path, "tokens");
    CHECK(write_private(path, text) == 0);
    snprintf(text, sizeof text,
             "[auth]\nmode = %s\npassword_iterations = 4096\n"
             "accounts_file = %s/accounts.json\ntokens_file = %s/tokens\n"
             "[storage]\nmodels_dir = %s/models\ndatasets_dir = %s/datasets\n[jobs]\ndir = %s/jobs\n"
             "max_concurrent = %d\n[limits]\nmax_epochs = %d\n%s"
             "[logging]\nfile = %s/server.log\naudit_file = %s/audit.log\n",
             v->mode, own, own, own, own, own, v->max_running ? v->max_running : 2, v->max_epochs,
             v->more ? v->more : "", own, own);
    in_folder(v, path, sizeof path, "server.conf");
    CHECK(write_private(path, text) == 0);
    said = run_program(args, PASSWORD "\n", &code);
    CHECK(code == 0);
    if (code) fprintf(stderr, "  %s\n", said ? said : "");
    SDL_free(said);
}

/* The port that the server writes into its file once it listens (a line: "PORT\n"); 0: not yet, or not whole yet. */
static int read_port(const char *port_file) {
    size_t n = 0;
    char *text = SDL_LoadFile(port_file, &n);
    int port = text && n && text[n - 1] == '\n' ? atoi(text) : 0;
    SDL_free(text);
    return port;
}

/* It is waited for until it listens, or has ended: however long it takes to start, with what is beside it on the
 * computer (round 5c: items-select-pages failed under load, its server with thousands of files given 30 s). The test's
 * own time limit (ctest's) is the bound. A server that has ended is a failure, with its exit code and its log. */
void start_server(test_server *v) {
    char config[1024], port_file[1024], log[1024], number[16];
    const char *const args[] = {server_program, "--config", config, "--port", number, "--port-file", port_file, NULL};
    Uint64 began = SDL_GetTicks();
    int code = 0, has_ended = 0;
    in_folder(v, config, sizeof config, "server.conf");
    in_folder(v, port_file, sizeof port_file, "port");
    SDL_RemovePath(port_file);
    snprintf(number, sizeof number, "%d", v->port);
    v->port = 0;
    v->process = start_program(args, NULL, 0);
    while (v->process && !v->port && !(has_ended = SDL_WaitProcess(v->process, false, &code))) {
        v->port = read_port(port_file);
        if (!v->port) SDL_Delay(20);
    }
    if (!v->port && v->process) v->port = read_port(port_file); /* (it wrote it, and ended) */
    if (SDL_GetTicks() - began > PORT_WAIT_MS)
        printf("the server %s took %d ms to start\n", v->folder, (int)(SDL_GetTicks() - began));
    if (has_ended) {
        char *said;
        in_folder(v, log, sizeof log, "server.log");
        said = SDL_LoadFile(log, NULL);
        fprintf(stderr, "  the server %s ended with exit code %d before it listened; its log:\n%s\n", v->folder, code,
                said ? said : "(none)");
        SDL_free(said);
        CHECK(!"the server ends before it listens");
    }
    CHECK(v->port > 0 && v->port != NMZP_DEFAULT_PORT);
    if (v->port > 0) allow_port(v->port);
}

void stop_server(test_server *v) {
    if (!v->process) return;
    SDL_KillProcess(v->process, false);
    CHECK(SDL_WaitProcess(v->process, true, NULL));
    SDL_DestroyProcess(v->process);
    v->process = NULL;
}

void as_admin(const test_server *v, const char *op, const char *const *args, const char *number, long long value) {
    nmzp_client *c = malloc(sizeof *c);
    nmzp_error e = {0};
    nmzp_buf b;
    nmzp_mw w;
    int failed;
    CHECK(c != NULL);
    if (!c) return;
    check_connect(HOST, v->port);
    nmzp_client_init(c, HOST, v->port, NULL);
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
    if (failed) fprintf(stderr, "  %s: %s\n", op, nmzp_error_message(&e));
    nmzp_buf_free(&b);
    nmzp_error_clear(&e);
    nmzp_client_free(c);
    free(c);
}

int server_has(const test_server *v, const char *capability) {
    nmzp_client *c = malloc(sizeof *c);
    nmzp_error e = {0};
    int has;
    CHECK(c != NULL);
    if (!c) return 0;
    check_connect(HOST, v->port);
    nmzp_client_init(c, HOST, v->port, NULL);
    nmzp_client_login(c, "boss", PASSWORD);
    CHECK(nmzp_client_connect(c, &e) == 0);
    has = nmzp_client_has(c, capability);
    printf("the server %s %s\n", has ? "has" : "does not have", capability);
    nmzp_error_clear(&e);
    nmzp_client_free(c);
    free(c);
    return has;
}

int reads_wide_sizes(const test_server *v) { return server_has(v, "wide-sizes"); }

void as_admin_count(const test_server *v, const char *op, const char *key, const char *format, int count,
                    const char *const *args) {
    nmzp_client *c = malloc(sizeof *c);
    nmzp_error e = {0};
    int i, failed = 0;
    CHECK(c != NULL);
    if (!c) return;
    check_connect(HOST, v->port);
    nmzp_client_init(c, HOST, v->port, NULL);
    nmzp_client_login(c, "boss", PASSWORD);
    for (i = 1; i <= count && !failed; i++) {
        char value[200];
        const char *const *a;
        nmzp_buf b;
        nmzp_mw w;
        snprintf(value, sizeof value, format, i);
        nmzp_buf_init(&b);
        nmzp_mw_init(&w, &b);
        nmzp_mw_map(&w);
        nmzp_mw_kstr(&w, "op", op);
        nmzp_mw_kstr(&w, key, value);
        for (a = args; *a; a += 2) nmzp_mw_kstr(&w, a[0], a[1]);
        nmzp_mw_end_map(&w);
        failed = nmzp_call(c, &b, NULL, &e);
        if (failed) fprintf(stderr, "  %s %s: %s\n", op, value, nmzp_error_message(&e));
        nmzp_buf_free(&b);
    }
    CHECK(!failed);
    nmzp_error_clear(&e);
    nmzp_client_free(c);
    free(c);
}

void new_server(test_server *v) {
    const char *const project[] = {"name", v->project, "owner", v->user, NULL};
    prepare_server(v);
    start_server(v);
    as_admin(v, "projects.create", project, NULL, 0);
}

/* Copy the files of something that the project `music` of `gpu` has, in this folder of the server's. */
static void copy_files(const char *folder, const char *const *ends, const char *from, const char *to) {
    char a[1024], b[1024], name[300];
    size_t i;
    for (i = 0; i < 2; i++) {
        snprintf(name, sizeof name, "%s/.projects/music/%s%s", folder, from, ends[i]);
        in_folder(&gpu, a, sizeof a, name);
        snprintf(name, sizeof name, "%s/.projects/music/%s%s", folder, to, ends[i]);
        in_folder(&gpu, b, sizeof b, name);
        CHECK(SDL_CopyFile(a, b));
    }
}
void copy_stored(const char *from, const char *to) {
    static const char *const ends[] = {".nmz", ".meta.json"};
    copy_files("models", ends, from, to);
}
void copy_dataset(const char *from, const char *to) {
    static const char *const ends[] = {".data", ".meta.json"};
    copy_files("datasets", ends, from, to);
}
char *load_job(int number) {
    char path[1024], name[64];
    snprintf(name, sizeof name, "jobs/j%d.json", number);
    in_folder(&gpu, path, sizeof path, name);
    return SDL_LoadFile(path, NULL);
}
/* (a server of NeuroMZ 2.3 has "writes" after the id: how often it was written) */
static char *load_first_job(void) {
    static const char first[] = "{\"id\":\"j1\",";
    char *job = load_job(1);
    CHECK(job && !strncmp(job, first, strlen(first)) && strstr(job, "\"type\":\"train\",\"seq\":1,\"project\":"));
    return job;
}
/* `rest` is what j1 has after those three */
static void write_job(int number, const char *rest) {
    char path[1024], name[64], *copy = NULL;
    SDL_asprintf(&copy, "{\"id\":\"j%d\",\"type\":\"train\",\"seq\":%d,%s", number, number, rest);
    snprintf(name, sizeof name, "jobs/j%d.json", number);
    in_folder(&gpu, path, sizeof path, name);
    CHECK(copy && write_private(path, copy) == 0);
    SDL_free(copy);
}
static const char *after_number(const char *job) { return strstr(job, "\"project\":"); }

void copy_first_job(int number) {
    char *job = load_first_job();
    write_job(number, after_number(job));
    SDL_free(job);
}

/* job with this in it (it is there once) as that: to free with SDL_free; job is freed */
static char *replaced(char *job, const char *old, const char *now) {
    char *at = strstr(job, old), *copy;
    size_t n = strlen(job) + strlen(now) + 1;
    CHECK(at != NULL);
    if (!at) return job;
    *at = '\0';
    copy = SDL_malloc(n);
    snprintf(copy, n, "%s%s%s", job, now, at + strlen(old));
    SDL_free(job);
    return copy;
}

/* Its request has the stage: a map (in MessagePack, as hex digits), which gets one entry more. */
void copy_first_job_as_stage(int number, const char *batch, int k, int n, const char *state) {
    static const char request[] = "\"request_mp\":\"8";
    char *job = load_first_job(), old[40], now[100], *r = strstr(job, request);
    unsigned entries = 0;
    CHECK(r && sscanf(r + strlen(request), "%1x", &entries) == 1 && entries < 15);
    snprintf(old, sizeof old, "%s%x", request, entries);
    snprintf(now, sizeof now, "%s%x", request, entries + 1);
    job = replaced(job, old, now);
    snprintf(now, sizeof now, "a5737461676582a16b%02xa16e%02x\"}", k, n);
    job = replaced(job, "\"}", now); /* (at the end) */
    snprintf(now, sizeof now, "\"batch\":\"%s\"", batch);
    job = replaced(job, "\"batch\":\"\"", now);
    snprintf(now, sizeof now, "\"state\":\"%s\"", state);
    job = replaced(job, "\"state\":\"succeeded\"", now);
    write_job(number, after_number(job));
    SDL_free(job);
}

/* ---------------------------------------------------- servers that are not */

int silent_port;
static nmzp_socket listener = NMZP_NO_SOCKET;
static SDL_Thread *slow, *relays[16]; /* relay_all, and a relay for each connection */
static SDL_AtomicInt is_over;
int upload_ms;

void open_silent_port(void) {
    char err[200];
    listener = nmzp_listen(HOST, 0, 1, &silent_port, err, sizeof err);
    CHECK(listener != NMZP_NO_SOCKET);
    if (listener != NMZP_NO_SOCKET) allow_port(silent_port);
}

int closed_port(void) {
    char err[200];
    int port = 0;
    nmzp_socket s = nmzp_listen(HOST, 0, 1, &port, err, sizeof err);
    CHECK(s != NMZP_NO_SOCKET);
    if (s == NMZP_NO_SOCKET) return 1;
    nmzp_close(s);
    allow_port(port);
    return port;
}

/* What comes from one socket, to the other; a piece takes each_ms, and a full one full_ms more. 0 = one of them is
 * closed. */
static int pass_on(nmzp_socket from, nmzp_socket to, int each_ms, int full_ms) {
    char bytes[65536];
    long n = nmzp_recv(from, bytes, sizeof bytes, 1);
    if (n == -2) return 1; /* (nothing came) */
    if (n > 0) SDL_Delay((Uint32)(each_ms + full_ms * n / (long)sizeof bytes));
    return n > 0 && !nmzp_send_all(to, bytes, (size_t)n);
}

/* one connection to the server `gpu`, by a slow way */
static int SDLCALL relay(void *user) {
    char err[200];
    nmzp_socket *client = user, server;
    check_connect(HOST, gpu.port);
    server = nmzp_connect(HOST, gpu.port, PORT_WAIT_MS, err, sizeof err);
    while (pass_on(*client, server, 0, upload_ms) && pass_on(server, *client, SLOW_MS, 0)) {
    }
    nmzp_close(*client);
    nmzp_close(server);
    return 0;
}
/* all of them, until the test is over */
static int SDLCALL relay_all(void *user) {
    static nmzp_socket clients[COUNT(relays)];
    size_t i = 0;
    (void)user;
    while (i < COUNT(relays) && !SDL_GetAtomicInt(&is_over)) {
        int timed_out;
        char peer[80];
        clients[i] = nmzp_accept(listener, 200, &timed_out, peer, sizeof peer);
        if (clients[i] == NMZP_NO_SOCKET) continue;
        relays[i] = SDL_CreateThread(relay, "relay", &clients[i]);
        i++;
    }
    return 0;
}

void write_table(const char *name, int rows, int first) {
    char path[1024], *text = SDL_malloc((size_t)rows * 12 + 16);
    size_t n;
    int i;
    n = (size_t)sprintf(text, "a,b,y\n");
    for (i = first; i < first + rows; i++)
        n += (size_t)sprintf(text + n, "%d,%d,%d\n", i & 1, i >> 1 & 1, (i ^ i >> 1) & 1);
    in_dir(path, sizeof path, name);
    CHECK(write_private(path, text) == 0);
    SDL_free(text);
}

/* ------------------------------------------------------------ preparations */

int logins_refused(const test_server *v) {
    char path[1024], *text;
    const char *at;
    int n = 0;
    in_folder(v, path, sizeof path, "audit.log");
    text = SDL_LoadFile(path, NULL);
    CHECK(text != NULL);
    for (at = text; at && (at = strstr(at, "login_failed")) != NULL; at++) n++;
    SDL_free(text);
    return n;
}

int requests_of(const test_server *v, const char *op) {
    char path[1024], *text, want[80];
    const char *at;
    int n = 0;
    in_folder(v, path, sizeof path, "server.log");
    snprintf(want, sizeof want, " op=%s ", op);
    text = SDL_LoadFile(path, NULL);
    CHECK(text != NULL);
    for (at = text; at && (at = strstr(at, want)) != NULL; at++) n++;
    SDL_free(text);
    return n;
}

void write_profile(int port, const char *login) {
    char text[1024];
    snprintf(text, sizeof text,
             "default = gpu\n[gpu]\nhost = " HOST "\nport = %d\n%s\nsave = server\n[local]\nmode = local\n",
             port, login);
    CHECK(write_private(conf, text) == 0);
}

int server_knows(const char *section, const char *key) {
    const char *const args[] = {server_program, "--example-config", NULL};
    char *said = run_program(args, NULL, NULL), line[200];
    int knows = 0;
    snprintf(line, sizeof line, "[%s]", section);
    knows = said && strstr(said, line) && strstr(strstr(said, line), key);
    SDL_free(said);
    return knows;
}

void with_server(void) {
    new_server(&gpu);
    write_profile(gpu.port, "token = " TOKEN);
}

void go_by_relay(void) {
    const int bytes = 65536; /* the system would take many MiB at once, which then count as sent */
    open_silent_port();
    CHECK(setsockopt(listener, SOL_SOCKET, SO_RCVBUF, (const char *)&bytes, sizeof bytes) == 0);
    write_profile(silent_port, "token = " TOKEN);
    slow = SDL_CreateThread(relay_all, "relays", NULL);
    CHECK(slow != NULL);
}

void with_slow_server(void) {
    new_server(&gpu);
    go_by_relay();
}

void with_silence(void) {
    open_silent_port();
    write_profile(silent_port, "token = " TOKEN);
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

const char *status_error(void) { return app->status && app->status->error ? app->status->error : ""; }

static const step *next;
static Uint64 last_pass, longest_pass; /* ns */
static Uint64 last_waited, longest_measured, longest_wall;
static Uint64 last_worked, longest_worked;
static int steps_done;
#define DIRTY_PASSES 20 /* (round 6d) passes with a tree that is not laid out yet, one after the other */
static int dirty_passes;
static int was_so; /* what the step waits for was so at the last pass; since then the window laid it out and drew it */
Uint64 step_since;

/* the number is in the text, as one of its own */
static int has_number(const char *text, int number) {
    char digits[16];
    const char *at;
    snprintf(digits, sizeof digits, "%d", number);
    for (at = text; number && (at = strstr(at, digits)) != NULL; at++) /* a whole number (not 0.12543, not 4214157) */
        if ((at == text || (at[-1] != '.' && !SDL_isdigit((unsigned char)at[-1]))) &&
            !SDL_isdigit((unsigned char)at[strlen(digits)]))
            return 1;
    return 0;
}

/* The number is there only as the port of an address, HOST:PORT: so a server is named as the neuromz program names it,
 * and Lab shows it as it does (round 5d: "Imported ... on server HOST:PORT", "cannot connect to HOST:PORT"). */
static int is_only_address(const char *text, int port) {
    char digits[16];
    const char *at;
    snprintf(digits, sizeof digits, "%d", port);
    for (at = text; (at = strstr(at, digits)) != NULL; at++) {
        if (at != text && (at[-1] == '.' || SDL_isdigit((unsigned char)at[-1]))) continue; /* (not this number) */
        if (at == text || at[-1] != ':' || SDL_isdigit((unsigned char)at[strlen(digits)])) return 0;
    }
    return 1;
}

static int is_inside(const nodis_node *n, const nodis_node *outer) {
    while (n && n != outer) n = nodis_node_parent((nodis_node *)n);
    return n != NULL;
}

/* the user chooses a file here, or is told where it is */
static int is_about_file(const nodis_node *n) {
    const lab_newmodel *p = &app->new_model;
    const nodis_node *in = nodis_node_parent((nodis_node *)n);
    if (n == p->folder.control || n == p->options[0].control || n == p->outcome || n == p->options[0].problem ||
        n == p->name.problem || (in && nodis_node_parent((nodis_node *)in) == app->models.one.lines))
        return 1;
    if (is_inside(n, app->models.one.colls.body) || is_inside(n, app->projects.one.colls.body) ||
        n == app->models.one.build.used)
        return 1; /* (round 6d: the folder of the collections, the files their items came from) */
    if (is_inside(n, app->pages.pages[LAB_PAGE_TRAIN]) || is_inside(n, app->pages.pages[LAB_PAGE_RUN]) ||
        n == app->jobs.plan.told_text)
        return 1;
    return n == app->models.one.changer.outcome || n == app->models.changer.outcome ||
           n == app->jobs.one.changer.outcome ||
           (app->form.dialog && is_inside(n, app->form.dialog));
}

/* The protocol's words about a size that the server cannot read name it by its HOST:PORT, and Lab shows them as they
 * are (round 5c). */
static int is_protocol_words(const char *text, int port) {
    char cannot[64], takes[64]; /* (a size past 2^31 - 1, PROTOCOL.md §4.5; more than 1.2 took, §2) */
    snprintf(cannot, sizeof cannot, "which the server at 127.0.0.1:%d (", port);
    snprintf(takes, sizeof takes, "more than the server at 127.0.0.1:%d (", port);
    return (strstr(text, cannot) &&
            strstr(text, "cannot read: the server does not have the capability wide-sizes")) ||
           (strstr(text, takes) && strstr(text, "): the server does not have the capability no-fixed-limits"));
}

/* A text of n or of what is in it has the number of a server's port, but for the fields where the user sets it, or
 * the protocol's words that name it, or an address HOST:PORT, or the path of the client configuration, or what only
 * its reader calls things. */
static int shows_internals(const nodis_node *n) {
    static const char *const keys[] = {"text", "title", "tooltip", "value", "placeholder"};
    size_t i;
    nodis_node *k;
    if (n == app->settings.port || n == app->settings.host) return 0;
    for (i = 0; i < COUNT(keys); i++) {
        const char *text;
        if (nodis_node_get_string(n, keys[i], &text) != NODIS_OK) continue;
        if ((has_number(text, gpu.port) && !is_protocol_words(text, gpu.port) && !is_only_address(text, gpu.port)) ||
            (has_number(text, studio.port) && !is_only_address(text, studio.port)) ||
            (has_number(text, silent_port) && !is_only_address(text, silent_port)) ||
            (strstr(text, dir) && !is_about_file(n)) || strstr(text, "client.conf:") || strstr(text, "KEY")) {
            fprintf(stderr, "  this shows: \"%s\"\n", text);
            return 1;
        }
    }
    for (k = nodis_node_first_child((nodis_node *)n); k; k = nodis_node_next_sibling(k))
        if (shows_internals(k)) return 1;
    return 0;
}

void measure_passes(void) { longest_measured = longest_wall = longest_worked = 0; }
double longest_pass_ms(void) { return (double)longest_measured / 1e6; }
double longest_wall_ms(void) { return (double)longest_wall / 1e6; }
double longest_work_ms(void) { return (double)longest_worked / 1e6; }
static Uint64 worked_ns(void);
double work_ms(void) { return (double)worked_ns() / 1e6; }

/* How long this thread has waited, ready, for a processor that other programs had, in ns (Linux; elsewhere 0). A pass
 * is measured without it: what a busy computer does besides is not what Lab does (round 5a: models-many failed in a
 * parallel run, a 9.5 ms pass taking 50 ms). What it waits for otherwise (a lock, a file) is still measured. */
static Uint64 waited_ns(void) {
#if defined(__linux__)
    unsigned long long ran = 0, waited = 0;
    FILE *f = fopen("/proc/thread-self/schedstat", "r");
    if (!f) return 0;
    if (fscanf(f, "%llu %llu", &ran, &waited) != 2) waited = 0;
    fclose(f);
    return (Uint64)waited;
#else
    return 0;
#endif
}

/* The processor time of this thread, in ns: what it worked. Where that is not known, the time on the clock without
 * what it waited for a processor. */
static Uint64 worked_ns(void) {
#if defined(CLOCK_THREAD_CPUTIME_ID)
    struct timespec t;
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t) == 0) return (Uint64)t.tv_sec * 1000000000u + (Uint64)t.tv_nsec;
#endif
    return SDL_GetTicksNS() - waited_ns();
}

static int refreshes;
static double best_ms;
static unsigned long long refreshed; /* the check that was shown when the last one was asked for */

void start_refreshes(void) {
    best_ms = 1e9;
    refreshes = 0;
}
int are_refreshed(void) {
    if (refreshes && app->status->last_checked == refreshed) return 0;
    if (refreshes && refreshes <= 5) best_ms = SDL_min(best_ms, longest_pass_ms());
    if (refreshes++ >= 5) return 1;
    refreshed = app->status->last_checked;
    measure_passes();
    lab_backend_refresh(app->backend);
    return 0;
}
double refresh_ms(void) { return best_ms; }

/* What waits for the server shows that it does, and nothing else does; what is loading is not there yet. */
static void check_spinners(void) {
    const lab_changer *const changers[] = {&app->projects.one.changer, &app->models.changer, &app->models.one.changer,
                                           &app->jobs.changer, &app->jobs.one.changer};
    const nodis_node *const views[][2] = {{app->projects.one.loading, app->projects.one.known},
                                          {app->models.loading, app->models.known},
                                          {app->models.one.loading, app->models.one.known},
                                          {app->jobs.loading, app->jobs.known},
                                          {app->jobs.one.loading, app->jobs.one.known},
                                          {app->jobs.plan.loading, app->jobs.plan.known}};
    size_t i;
    for (i = 0; i < COUNT(changers); i++)
        CHECK((nodis_node_parent(changers[i]->busy) != NULL) == (changers[i]->waiting != 0));
    for (i = 0; i < COUNT(views); i++)
        CHECK(!nodis_node_parent((nodis_node *)views[i][0]) || !nodis_node_parent((nodis_node *)views[i][1]));
}

static void on_pass(void *user) {
    Uint64 now = SDL_GetTicks(), pass = SDL_GetTicksNS() - last_pass, waited = waited_ns() - last_waited;
    Uint64 lab = pass > waited ? pass - waited : 0, worked = worked_ns() - last_worked;
    (void)user;
    if (pass > longest_pass) longest_pass = pass;
    if (pass > longest_wall) longest_wall = pass;
    if (lab > longest_measured) longest_measured = lab;
    if (worked > longest_worked) longest_worked = worked;
    CHECK(!shows_internals(nodis_window_root(app->win)));
    check_spinners();
    if (next->until) {
        /* (round 6d) The window runs the callbacks posted to it, and its events, one after the other, and lays out
         * only after all of them: a reply of the backend posted just before this pass changed the tree, and what it
         * placed keeps the place that it had before (size-models failed under load: a "Grow…" button that had come
         * back still had its place of the page before). A step goes on when the tree is laid out as it is; while
         * something changes it in every pass (a text that streams), after DIRTY_PASSES passes as it is. */
        int is_laid = !nodis_node_dirty(nodis_window_root(app->win));
        int so = next->until();
        dirty_passes = is_laid ? 0 : dirty_passes + 1;
        if (so && was_so && (is_laid || dirty_passes > DIRTY_PASSES)) {
            next->then();
            next++;
            steps_done++;
            was_so = 0;
            step_since = SDL_GetTicks();
        } else if (now - step_since > STEP_WAIT_MS) {
            CHECK(!"the next step comes in time");
            close_window();
            return;
        } else if (so) {
            was_so = 1;
        }
    }
    SDL_Delay(5);
    last_waited = waited_ns();
    last_worked = worked_ns();
    last_pass = SDL_GetTicksNS(); /* (without what the step itself did: it starts and stops servers) */
    CHECK(nodis_window_post(app->win, on_pass, NULL) == NODIS_OK);
}

static void run(const scenario *s) {
    Uint64 closing;
    CHECK(lab_app_create(&app) == NODIS_OK);
    if (!app) return;
    resize_window(1280, 800); /* (at first it is no larger than the display, and the dummy one is small) */
    theme = nodis_window_theme(app->win);
    next = s->steps;
    step_since = SDL_GetTicks();
    last_waited = waited_ns();
    last_worked = worked_ns();
    last_pass = SDL_GetTicksNS();
    CHECK(nodis_window_post(app->win, on_pass, NULL) == NODIS_OK);
    CHECK(lab_app_connect(app, s->check_ms, s->job_ms) == NODIS_OK);
    CHECK(lab_app_run(app) == NODIS_OK);
    if (lab_failed() != NODIS_OK) fprintf(stderr, "  %s\n", lab_failed_message());
    CHECK(!next->until); /* it ended by the last step */
    if (next->until) fprintf(stderr, "  %d steps were done\n", steps_done);
    closing = SDL_GetTicks();
    lab_app_free(app);
    closing = SDL_GetTicks() - closing;
    printf("%s: the longest pass took %d ms, closing %d ms\n", s->name, (int)(longest_pass / 1000000), (int)closing);
    CHECK(longest_pass / 1000000 < MAX_PASS_MS);
    CHECK(closing < MAX_PASS_MS);
}

int run_scenario(int argc, char **argv, const scenario *all, size_t n) {
    size_t i;
    if (argc != 5) {
        fprintf(stderr, "usage: %s SCENARIO NEUROMZ-SERVER NEUROMZ DIR\n", argv[0]);
        return 2;
    }
    server_program = argv[2];
    guard_server_program(server_program);
    cli_program = argv[3];
    dir = argv[4];
    in_dir(conf, sizeof conf, "client.conf");
    CHECK(SDL_CreateDirectory(dir));
    set_variable("NEUROMZ_CLIENT_CONFIG", conf);
    set_variable("HOME", dir); /* (nothing goes to the user's own folders, as Downloads) */
    set_variable("NEUROMZ_PROJECT", NULL);
    set_variable("NEUROMZ_PASSWORD", NULL);
    for (i = 0; i < n && strcmp(all[i].name, argv[1]); i++) {
    }
    CHECK(i < n);
    if (i < n) {
        all[i].prepare();
        run(&all[i]);
    }
    SDL_SetAtomicInt(&is_over, 1);
    SDL_WaitThread(slow, NULL);
    for (i = 0; i < COUNT(relays); i++) SDL_WaitThread(relays[i], NULL);
    for (i = 0; i < COUNT(servers); i++) stop_server(servers[i]);
    if (listener != NMZP_NO_SOCKET) nmzp_close(listener);
    return checks_done(argv[1]); /* (without SDL_Quit, as the program: a thread may still wait for a server) */
}
