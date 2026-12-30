/* testing.c — what the tests share. */
#if !defined(_WIN32)
#define _XOPEN_SOURCE 700 /* (realpath) */
#endif
#include "testing.h"

#include "backend/guard.h"
#include "backend/layer.h"

#include <neuromz_client.h>
#include <nmzp.h>

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(_WIN32)
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>
#else
#include <windows.h>
#endif

/* ----------------------------------------------------------------- the guard */
/* No test may reach the user's own client configuration, or a server that the test did not start itself. Before
 * main() a test program refuses to start unless NEUROMZ_CLIENT_CONFIG and HOME are inside the temporary folder, and
 * XDG_CONFIG_HOME (which Lab and the layer read first) is not set or is there too. While it runs, the variables it
 * sets, every command of the layer, every connection (of the layer, and the tests' own) and every program it starts
 * are watched: a connection may go only to this computer (127.0.0.1, ::1, localhost), on the port of a server that
 * the test started (allow_port). A refusal ends the program with exit code 2 and a line that begins "guard: refuses". */

static char temp_root[1100], own_home[1100], own_config[1200];
static int *ports;           /* the ports of the servers that the test started, */
static size_t port_count;    /* so many */
static char **server_programs; /* the programs that are servers: they connect to none */
static size_t server_program_count;

static void refuse(const char *what, const char *format, ...) {
    va_list args;
    fprintf(stderr, "guard: refuses %s: ", what);
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fprintf(stderr, "\n");
    fflush(stderr);
    exit(2);
}

void allow_port(int port) {
    int *more = realloc(ports, (port_count + 1) * sizeof *more);
    if (!more) refuse("to go on", "there is no memory for the list of the test's servers");
    ports = more;
    ports[port_count++] = port;
}

void guard_server_program(const char *path) {
    char **more = realloc(server_programs, (server_program_count + 1) * sizeof *more);
    if (!more || !(more[server_program_count] = SDL_strdup(path)))
        refuse("to go on", "there is no memory for the list of the server programs");
    server_programs = more;
    server_program_count++;
}

static int is_loopback(const char *host) {
    return !SDL_strcasecmp(host, "127.0.0.1") || !SDL_strcasecmp(host, "localhost") || !strcmp(host, "::1") ||
           !strcmp(host, "[::1]");
}

void check_connect(const char *host, int port) {
    size_t i;
    for (i = 0; i < port_count && ports[i] != port; i++) {
    }
    if (!host || !is_loopback(host) || i == port_count)
        refuse("to connect", "%s port %d is not a server that this test started", host ? host : "(no host)", port);
}

#if !defined(_WIN32)
/* a then b into out; a path too long for it is refused (it cannot be checked) */
static void join_into(char *out, size_t n, const char *a, const char *b) {
    size_t na = strlen(a), nb = strlen(b);
    if (na + nb >= n) refuse("to go on", "a path is too long to be checked: %s%s", a, b);
    memcpy(out, a, na);
    memcpy(out + na, b, nb + 1);
}
#endif

/* the path whole, with what is there of it resolved (links too): a file that is not there yet is in its folder */
static void resolve(const char *path, char *out, size_t n) {
#if defined(_WIN32)
    if (!_fullpath(out, path, n)) snprintf(out, n, "%s", path);
#else
    char part[4200], rest[4200] = "", joined[4200], here[2000];
    if (path[0] == '/' || !getcwd(here, sizeof here)) snprintf(part, sizeof part, "%.2000s", path);
    else snprintf(part, sizeof part, "%s/%.2000s", here, path);
    for (;;) {
        char *got = realpath(part, NULL), *slash;
        if (got) {
            join_into(out, n, got, rest);
            free(got);
            return;
        }
        if ((slash = strrchr(part, '/')) == NULL || slash == part) { /* nothing of it is there */
            join_into(out, n, part, rest);
            return;
        }
        snprintf(joined, sizeof joined, "%.2000s%.2000s", slash, rest);
        snprintf(rest, sizeof rest, "%s", joined);
        *slash = '\0';
    }
#endif
}

/* path is root or in it */
static int is_in(const char *path, const char *root) {
    char whole[1100];
    size_t n = strlen(root);
    resolve(path, whole, sizeof whole);
    return n && !strncmp(whole, root, n) && (!whole[n] || whole[n] == '/' || whole[n] == '\\');
}

/* the server that a host as it is written names, with this port when it has none */
static void check_written(const char *written, int port) {
    char host[300];
    int p = port;
    const char *colon = written[0] == '[' ? strstr(written, "]:") : strchr(written, ':');
    if (nmzp_parse_hostport(written, host, sizeof host, &p)) return; /* (the program refuses it: it connects nowhere) */
    if (!colon || (written[0] != '[' && strchr(colon + 1, ':'))) p = port; /* (it names no port: an IPv6 address) */
    if (p < 1 || p > 65535) return; /* (the program refuses it) */
    check_connect(host, p);
}

/* The client programs that a test starts: the server they would reach, by --host, or by the profile that they use
 * (--profile, or the default one) of the configuration at config. */
static void check_program_server(const char *const *args, const char *config) {
    char profile[200] = "";
    size_t i;
    for (i = 1; args[i]; i++) {
        if (!strcmp(args[i], "--host") && args[i + 1]) {
            check_written(args[i + 1], NMZP_DEFAULT_PORT);
            return; /* (no profile then) */
        }
        if (!strncmp(args[i], "--host=", 7)) {
            check_written(args[i] + 7, NMZP_DEFAULT_PORT);
            return;
        }
        if (!strcmp(args[i], "--profile") && args[i + 1]) snprintf(profile, sizeof profile, "%s", args[i + 1]);
        if (!strncmp(args[i], "--profile=", 10)) snprintf(profile, sizeof profile, "%s", args[i] + 10);
    }
    { /* the profile, read by the layer's reader, as the program reads it: one that it refuses connects nowhere */
        lab_reader *r = lab_reader_open(config);
        nmzc_profile p = {0};
        int64_t line = 0;
        int failed = !r || nmzc_profile_read(lab_reader_ctx(r), profile, &p, NULL, &line);
        lab_reader_close(r);
        if (!failed && !p.local) check_connect(p.host, p.port);
        nmzc_profile_free(&p); /* (a password: wiped) */
    }
}

/* a configuration, a home folder and XDG_CONFIG_HOME that a test may use: never the user's own; the variable not
 * set, or in the temporary folder */
static void check_paths(const char *what, const char *config, const char *home, const char *xdg) {
    char whole[1100];
    if (config && config[0] && own_config[0] && is_in(config, own_config))
        refuse(what, "%s is the user's own client configuration", config);
    if (home && home[0] && own_home[0]) {
        resolve(home, whole, sizeof whole);
        if (!strcmp(whole, own_home) || is_in(own_config, whole))
            refuse(what, "HOME (%s) is the user's own home folder", home);
    }
    if (xdg && xdg[0] && !is_in(xdg, temp_root))
        refuse(what, "XDG_CONFIG_HOME (%s) is not inside the temporary folder %s", xdg, temp_root);
}

static void watch(const char *config, const char *home, const char *host, int port) {
    check_paths("the command", config, home, SDL_getenv("XDG_CONFIG_HOME"));
    if (host) check_connect(host, port);
}

static void temp_folder(void) {
#if defined(_WIN32)
    const char *t = getenv("TEMP") && getenv("TEMP")[0] ? getenv("TEMP") : getenv("TMP");
#else
    const char *t = getenv("TMPDIR") && getenv("TMPDIR")[0] ? getenv("TMPDIR") : "/tmp";
#endif
    if (!t || !t[0]) refuse("to start", "there is no temporary folder (TMPDIR, TEMP)");
    resolve(t, temp_root, sizeof temp_root);
}

static void guard_at_start(void) {
    const char *config = getenv("NEUROMZ_CLIENT_CONFIG"), *home = getenv("HOME");
#if !defined(_WIN32)
    const struct passwd *me = getpwuid(getuid());
    if (me && me->pw_dir && me->pw_dir[0]) resolve(me->pw_dir, own_home, sizeof own_home);
#else
    if (getenv("USERPROFILE")) resolve(getenv("USERPROFILE"), own_home, sizeof own_home);
#endif
    if (own_home[0]) snprintf(own_config, sizeof own_config, "%s/.config/neuromz", own_home);
    temp_folder();
    if (!config || !config[0]) refuse("to start", "NEUROMZ_CLIENT_CONFIG is not set: it must name a file in %s", temp_root);
    if (!is_in(config, temp_root))
        refuse("to start", "NEUROMZ_CLIENT_CONFIG (%s) is not inside the temporary folder %s", config, temp_root);
    if (!home || !home[0]) refuse("to start", "HOME is not set: it must be a folder in %s", temp_root);
    if (!is_in(home, temp_root)) refuse("to start", "HOME (%s) is not inside the temporary folder %s", home, temp_root);
    check_paths("to start", config, home, getenv("XDG_CONFIG_HOME"));
    lab_guard = watch;
#if defined(_WIN32)
    { /* the programs that it starts are in its job, which ends with it: no server of it is left (Linux: child.c) */
        HANDLE job = CreateJobObjectW(NULL, NULL);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;
        memset(&limits, 0, sizeof limits);
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits) ||
            !AssignProcessToJobObject(job, GetCurrentProcess()))
            fprintf(stderr, "note: the test's servers may outlive it (no job object: error %lu)\n", GetLastError());
    } /* (the handle stays open until the test ends) */
#endif
}

/* before main(), in every program of the tests */
#if defined(_MSC_VER)
#pragma section(".CRT$XCU", read)
extern void (*lab_guard_start)(void);
__declspec(allocate(".CRT$XCU")) void (*lab_guard_start)(void) = guard_at_start;
#pragma comment(linker, "/include:lab_guard_start")
#elif defined(__GNUC__) || defined(__clang__)
__attribute__((constructor)) static void guard_starts(void) { guard_at_start(); }
#else
#error "a compiler that runs the guard before main()"
#endif

/* ----------------------------------------------------------------- checks */

static int checks, failures;

void check_at(int ok, const char *what, const char *file, int line) {
    checks++;
    if (ok) return;
    fprintf(stderr, "%s:%d: FAIL: %s\n", file, line, what);
    failures++;
}

int checks_done(const char *test) {
    printf("%s: %d checks, %d failed\n", test, checks, failures);
    return failures != 0;
}

int same_text(const char *got, const char *want) {
    if (got && strcmp(got, want) == 0) return 1;
    fprintf(stderr, "  got \"%s\", expected \"%s\"\n", got ? got : "(not set)", want);
    return 0;
}

int says(const nodis_node *n, const char *key, const char *want) {
    const char *s = NULL;
    return nodis_node_get_string(n, key, &s) == NODIS_OK && same_text(s, want);
}

int has_color(const nodis_node *n, nodis_color want) {
    nodis_color c = {0, 0, 0, 0};
    return nodis_node_get_color(n, "background", &c) == NODIS_OK && memcmp(&c, &want, sizeof c) == 0;
}

/* ------------------------------------------------------------------ input */

static SDL_WindowID window_id(void) {
    SDL_Window **all = SDL_GetWindows(NULL);
    SDL_WindowID id = all && all[0] ? SDL_GetWindowID(all[0]) : 0;
    SDL_free(all);
    return id;
}

static void move_to(float x, float y) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.windowID = window_id();
    e.motion.x = x, e.motion.y = y;
    CHECK(SDL_PushEvent(&e));
}

void mouse_to(const nodis_node *n) {
    nodis_rect r = nodis_node_rect(n);
    move_to(r.x + r.w / 2, r.y + r.h / 2);
}

void click_at(float x, float y, int clicks, SDL_Keymod keys) {
    SDL_Event e;
    int i;
    SDL_SetModState(keys);
    move_to(x, y);
    for (i = 0; i < 2 * clicks; i++) { /* down, and up */
        SDL_zero(e);
        e.type = i % 2 ? SDL_EVENT_MOUSE_BUTTON_UP : SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.windowID = window_id();
        e.button.button = SDL_BUTTON_LEFT;
        e.button.down = i % 2 == 0;
        e.button.clicks = (Uint8)(i / 2 + 1);
        e.button.x = x, e.button.y = y;
        CHECK(SDL_PushEvent(&e));
    }
}

void click_with(const nodis_node *n, SDL_Keymod keys) {
    nodis_rect r = nodis_node_rect(n);
    CHECK(r.w > 0 && r.h > 0); /* (else it is not laid out, and the click goes elsewhere) */
    click_at(r.x + r.w / 2, r.y + r.h / 2, 1, keys);
}

void click(const nodis_node *n) { click_with(n, SDL_KMOD_NONE); }

void turn_wheel(const nodis_node *n, float steps) {
    nodis_rect r = nodis_node_rect(n);
    SDL_Event e;
    mouse_to(n);
    SDL_zero(e);
    e.type = SDL_EVENT_MOUSE_WHEEL;
    e.wheel.windowID = window_id();
    e.wheel.y = steps;
    e.wheel.mouse_x = r.x + r.w / 2, e.wheel.mouse_y = r.y + r.h / 2;
    CHECK(SDL_PushEvent(&e));
}

void press_with(SDL_Keycode key, SDL_Keymod keys) {
    SDL_Event e;
    int down;
    for (down = 1; down >= 0; down--) {
        SDL_zero(e);
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.windowID = window_id();
        e.key.key = key;
        e.key.mod = keys;
        e.key.down = down != 0;
        CHECK(SDL_PushEvent(&e));
    }
}

void press(SDL_Keycode key) { press_with(key, SDL_KMOD_NONE); }

void type_text(const char *text) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.windowID = window_id();
    e.text.text = text;
    CHECK(SDL_PushEvent(&e));
}

void resize_window(int width, int height) { CHECK(SDL_SetWindowSize(SDL_GetWindowFromID(window_id()), width, height)); }

void close_window(void) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    e.window.windowID = window_id();
    CHECK(SDL_PushEvent(&e));
}

/* ----------------------------------------------------- files and programs */

int write_private(const char *path, const char *text) {
    if (!SDL_SaveFile(path, text, strlen(text))) return -1;
#if !defined(_WIN32)
    if (chmod(path, 0600)) return -1;
#endif
    return 0;
}

void set_variable(const char *name, const char *value) {
    SDL_Environment *env = SDL_GetEnvironment();
    if (value && !strcmp(name, "NEUROMZ_CLIENT_CONFIG"))
        check_paths("to set it", value, SDL_getenv("HOME"), SDL_getenv("XDG_CONFIG_HOME"));
    if (value && !strcmp(name, "HOME"))
        check_paths("to set it", SDL_getenv("NEUROMZ_CLIENT_CONFIG"), value, SDL_getenv("XDG_CONFIG_HOME"));
    if (value && !strcmp(name, "XDG_CONFIG_HOME"))
        check_paths("to set it", SDL_getenv("NEUROMZ_CLIENT_CONFIG"), SDL_getenv("HOME"), value);
    if (value) CHECK(SDL_SetEnvironmentVariable(env, name, value, true));
    else CHECK(SDL_UnsetEnvironmentVariable(env, name));
}

SDL_Process *start_program(const char *const *args, const char *input, int want_output) {
    SDL_PropertiesID p;
    SDL_Process *process;
    const char *config = SDL_getenv("NEUROMZ_CLIENT_CONFIG");
    size_t i;
    /* (again: what the program will read, and the server it will reach) */
    check_paths("to start a program", config, SDL_getenv("HOME"), SDL_getenv("XDG_CONFIG_HOME"));
    for (i = 0; i < server_program_count && strcmp(server_programs[i], args[0]); i++) {
    }
    if (i == server_program_count) check_program_server(args, config);
#if defined(LAB_TEST_CHILD)
    char parent[24];
    const char **wrapped = NULL;
    if (i < server_program_count) { /* a server: it dies with the test, however that ends (child.c) */
        size_t n = 0;
        while (args[n]) n++;
        wrapped = malloc((n + 3) * sizeof *wrapped);
        if (!wrapped) refuse("to go on", "there is no memory to start %s", args[0]);
        snprintf(parent, sizeof parent, "%ld", (long)getpid());
        wrapped[0] = LAB_TEST_CHILD;
        wrapped[1] = parent;
        memcpy(wrapped + 2, args, (n + 1) * sizeof *wrapped);
        args = wrapped;
    }
#endif
    p = SDL_CreateProperties();
    SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)args);
    SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, SDL_GetEnvironment());
    SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER,
                          input ? SDL_PROCESS_STDIO_APP : SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER,
                          want_output ? SDL_PROCESS_STDIO_APP : SDL_PROCESS_STDIO_NULL);
    SDL_SetBooleanProperty(p, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    process = SDL_CreateProcessWithProperties(p);
    SDL_DestroyProperties(p);
    if (process && input) {
        SDL_IOStream *in = SDL_GetProcessInput(process);
        CHECK(SDL_WriteIO(in, input, strlen(input)) == strlen(input));
        SDL_CloseIO(in);
    }
    if (!process) fprintf(stderr, "  %s does not start: %s\n", args[0], SDL_GetError());
#if defined(LAB_TEST_CHILD)
    free((void *)wrapped);
#endif
    return process;
}

char *run_program(const char *const *args, const char *input, int *exit_code) {
    SDL_Process *process = start_program(args, input, 1);
    char *output;
    if (!process) return NULL;
    output = SDL_ReadProcess(process, NULL, exit_code);
    SDL_DestroyProcess(process);
    return output;
}
