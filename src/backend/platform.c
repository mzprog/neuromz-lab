/* platform.c — what differs between systems, done as the neuromz program does it. */
#if !defined(_WIN32)
#define _XOPEN_SOURCE 700
#endif
#include "platform.h"

#include "text.h"

#include <SDL3/SDL.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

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

int lab_platform_replace_file(const char *path, const char *text, int is_private) {
    (void)is_private;
    lab_platform_clear_why();
    if (SDL_SaveFile(path, text, strlen(text))) return 0;
    SDL_SetError("%s", lab_platform_why()); /* (SDL's message has the path in it) */
    return -1;
}

int lab_platform_temporary_file(const void *data, size_t size, char *path, size_t n) { /* (the folder is the user's) */
    snprintf(path, n, "%s\\neuromz-lab-%08x%08x.tmp", env_or("TEMP", "."), (unsigned)SDL_rand_bits(),
             (unsigned)SDL_GetTicksNS());
    lab_platform_clear_why();
    if (SDL_SaveFile(path, data, size)) return 0;
    SDL_SetError("%s", lab_platform_why());
    return -1;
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

static int write_all(int fd, const char *data, size_t left) {
    while (left) {
        ssize_t n = write(fd, data, left);
        if (n < 0 && errno != EINTR) return -1;
        if (n > 0) data += n, left -= (size_t)n;
    }
    return 0;
}

/* the owner and the mode of the file that it will replace */
static int look_as(int fd, const struct stat *st, int is_private) {
    struct stat own;
    if (fstat(fd, &own)) return -1;
    if ((own.st_uid != st->st_uid || own.st_gid != st->st_gid) && fchown(fd, st->st_uid, st->st_gid)) return -1;
    return fchmod(fd, is_private ? 0600 : st->st_mode & 07777);
}

/* A new file beside it takes its place: nobody reads half of it, and it is not lost when the disk is full. */
static int replace_file(const char *path, const char *text, int is_private) {
    size_t size = strlen(path) + 8;
    char *beside = malloc(size);
    struct stat st;
    int fd, failed = 1, there = !stat(path, &st), error;
    if (!beside) return -1;
    snprintf(beside, size, "%s.XXXXXX", path);
    fd = (there && access(path, W_OK)) ? -1 : mkstemp(beside); /* (it is the user's alone) */
    if (fd >= 0) {
        failed = (there && look_as(fd, &st, is_private)) || write_all(fd, text, strlen(text)) || fsync(fd);
        error = errno;
        if (close(fd) && !failed) failed = 1, error = errno;
        if (!failed && rename(beside, path)) failed = 1, error = errno;
        if (failed) unlink(beside);
        errno = error;
    }
    free(beside);
    return failed ? -1 : 0;
}

int lab_platform_replace_file(const char *path, const char *text, int is_private) {
    char *file = realpath(path, NULL); /* what a link leads to; NULL: there is no file */
    int failed;
    if (!file && strrchr(path, '/')) {
        char *folder = SDL_strndup(path, (size_t)(strrchr(path, '/') - path));
        if (folder && *folder) SDL_CreateDirectory(folder);
        SDL_free(folder);
    }
    errno = 0;
    failed = replace_file(file ? file : path, text, is_private);
    if (failed) SDL_SetError("%s", lab_platform_why());
    free(file);
    return failed;
}

int lab_platform_temporary_file(const void *data, size_t size, char *path, size_t n) {
    int fd, failed;
    snprintf(path, n, "%s/neuromz-lab-XXXXXX", env_or("TMPDIR", "/tmp"));
    errno = 0;
    fd = mkstemp(path);
    failed = fd < 0 || write_all(fd, data, size);
    if (failed) SDL_SetError("%s", lab_platform_why());
    if (fd >= 0) close(fd);
    if (failed && fd >= 0) unlink(path);
    return failed ? -1 : 0;
}

static FILE *open_command(const char *command) { return popen(command, "r"); }

#define close_command pclose

#endif

/* ------------------------------------------------ why a file could not be used */

void lab_platform_clear_why(void) {
    errno = 0;
#if defined(_WIN32)
    SetLastError(0);
#endif
}

const char *lab_platform_why(void) {
    int e = errno;
#if defined(_WIN32)
    switch (GetLastError()) { /* (SDL uses the system's calls there, which do not set errno) */
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND: return "it, or its folder, is not there";
    case ERROR_ACCESS_DENIED: return "Lab may not use it there";
    case ERROR_SHARING_VIOLATION: return "another program is using it";
    case ERROR_WRITE_PROTECT: return "the disk can only be read";
    case ERROR_DISK_FULL:
    case ERROR_HANDLE_DISK_FULL: return "the disk is full";
    case ERROR_FILENAME_EXCED_RANGE: return "its name is too long";
    default: break;
    }
#endif
    switch (e) {
    case ENOENT:
    case ENOTDIR: return "it, or its folder, is not there";
    case EACCES:
    case EPERM: return "Lab may not use it there";
    case ENOSPC: return "the disk is full";
#if defined(EDQUOT)
    case EDQUOT: return "the user's part of the disk is full";
#endif
#if defined(EROFS)
    case EROFS: return "the disk can only be read";
#endif
    case EISDIR: return "it is a folder";
    case ENAMETOOLONG: return "its name is too long";
    case EMFILE:
    case ENFILE: return "too many files are open";
    case EIO: return "the disk could not be read or written";
    case ENOMEM: return "out of memory";
    default: return "the system did not let it be done";
    }
}

/* it says itself where it starts */
static int is_absolute(const char *path) {
#if defined(_WIN32)
    return path[0] == '\\' || path[0] == '/' || (path[0] && path[1] == ':');
#else
    return path[0] == '/';
#endif
}

FILE *lab_platform_open(const char *path, const char *mode) {
#if defined(_WIN32)
    wchar_t *wide = (wchar_t *)SDL_iconv_string("UTF-16LE", "UTF-8", path, strlen(path) + 1), how[8] = {0};
    FILE *f = NULL;
    size_t i;
    for (i = 0; mode[i] && i < 7; i++) how[i] = (wchar_t)mode[i];
    if (wide) f = _wfopen(wide, how);
    SDL_free(wide);
    return f;
#else
    return fopen(path, mode);
#endif
}

char *lab_platform_resolve(const char *path, const char *folder) {
#if defined(_WIN32)
    const char *home = env_or("USERPROFILE", "");
    int is_home = path[0] == '~' && (path[1] == '/' || path[1] == '\\');
#else
    const char *home = env_or("HOME", "");
    int is_home = path[0] == '~' && path[1] == '/';
#endif
    char *out = NULL;
    int failed;
    if (is_home && *home) failed = lab_say(&out, "%s%s", home, path + 1);
    else if (!folder || !*folder || is_absolute(path)) failed = lab_say(&out, "%s", path);
    else failed = lab_say(&out, "%s/%s", folder, path);
    return failed ? NULL : out;
}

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
