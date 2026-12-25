/* testing.c — what the tests share. */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
#include "testing.h"

#include <stdio.h>
#include <string.h>

#if !defined(_WIN32)
#include <sys/stat.h>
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
    if (value) CHECK(SDL_SetEnvironmentVariable(env, name, value, true));
    else CHECK(SDL_UnsetEnvironmentVariable(env, name));
}

SDL_Process *start_program(const char *const *args, const char *input, int want_output) {
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_Process *process;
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
