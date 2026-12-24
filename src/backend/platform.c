/* platform.c — what differs between systems, done as the neuromz program does it. */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
#include "platform.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* a variable's value, or `otherwise` when it is not set or empty */
static const char *env_or(const char *name, const char *otherwise) {
    const char *v = SDL_getenv(name); /* (UTF-8 on Windows too) */
    return v && *v ? v : otherwise;
}

#if defined(_WIN32)

void lab_platform_config_path(char *out, size_t n) {
    snprintf(out, n, "%s\\NeuroMZ\\client.conf", env_or("APPDATA", "."));
}

void lab_platform_user(char *out, size_t n) { snprintf(out, n, "%s", env_or("USERNAME", "")); }

int lab_platform_open_to_others(const char *path, unsigned *mode) {
    (void)path;
    *mode = 0;
    return 0;
}

static FILE *open_command(const char *command) {
    /* cmd.exe drops the first and the last quote of a line with more than two: one more pair around it */
    size_t size = strlen(command) + 3;
    char *quoted = malloc(size);
    FILE *p;
    if (!quoted) return NULL;
    snprintf(quoted, size, "\"%s\"", command);
    p = _popen(quoted, "r");
    free(quoted);
    return p;
}

#define close_command _pclose

#else

void lab_platform_config_path(char *out, size_t n) {
    const char *xdg = env_or("XDG_CONFIG_HOME", NULL);
    if (xdg) snprintf(out, n, "%s/neuromz/client.conf", xdg);
    else snprintf(out, n, "%s/.config/neuromz/client.conf", env_or("HOME", "."));
}

void lab_platform_user(char *out, size_t n) { snprintf(out, n, "%s", env_or("USER", env_or("LOGNAME", ""))); }

int lab_platform_open_to_others(const char *path, unsigned *mode) {
    struct stat st;
    *mode = 0;
    if (stat(path, &st)) return 0;
    *mode = (unsigned)(st.st_mode & 0777);
    return (st.st_mode & 077) != 0;
}

static FILE *open_command(const char *command) { return popen(command, "r"); }

#define close_command pclose

#endif

int lab_platform_command_line(const char *command, char *out, size_t n) {
    FILE *p = open_command(command);
    out[0] = '\0';
    if (!p) return -1;
    if (!fgets(out, (int)n, p)) out[0] = '\0';
    while (fgetc(p) != EOF) { /* the rest is not wanted, but the command must finish */
    }
    out[strcspn(out, "\r\n")] = '\0';
    return close_command(p) == 0 ? 0 : -1;
}
