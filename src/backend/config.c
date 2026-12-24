/* config.c — the client configuration. The format and its meaning are the neuromz program's (neuromz-cli,
 * src/remote_config.c), down to its messages: a file must mean the same to both.
 *
 *   default = gpu          the keys above the profiles: the default profile, and preferences
 *   [gpu]                  a profile: a server ...
 *   host = 10.0.0.2
 *   token = ...
 *   [local]                ... or this computer
 *   mode = local
 */
#include "config.h"

#include "platform.h"

#include <SDL3/SDL.h>
#include <neuromz.h>
#include <nmzp.h>

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LOCAL "local"
#define DEFAULT_PASSWORD_ENV "NEUROMZ_PASSWORD"

/* ------------------------------------------------------------------ lines */

/* a file being read, line by line; a line longer than the buffer comes in pieces, as with fgets */
typedef struct lines {
    const char *path;
    const char *next; /* the rest of the text */
    int number;       /* of the line read last */
    char line[1024];
} lines;

static char *trim(char *s) {
    char *end;
    while (*s == ' ' || *s == '\t') s++;
    end = s + strlen(s);
    while (end > s && strchr(" \t\r\n", end[-1])) *--end = '\0';
    return s;
}

/* the next line, trimmed; NULL at the end */
static char *next_line(lines *l) {
    size_t n = 0;
    char *s;
    if (!*l->next) return NULL;
    while (l->next[n] && n < sizeof l->line - 1 && (!n || l->next[n - 1] != '\n')) n++;
    memcpy(l->line, l->next, n);
    l->line[n] = '\0';
    l->next += n;
    l->number++;
    s = trim(l->line);
    if (l->number == 1 && !strncmp(s, "\xEF\xBB\xBF", 3)) s += 3; /* a UTF-8 byte order mark */
    return s;
}

/* "KEY = VALUE" taken apart; 0 = ok, -1 = it has no "=" */
static int split(char *line, char **key, char **value) {
    char *eq = strchr(line, '=');
    if (!eq) return -1;
    *eq = '\0';
    *key = trim(line);
    *value = trim(eq + 1);
    return 0;
}

/* ----------------------------------------------------------------- errors */

typedef struct message {
    char *text;
    size_t size;
} message;

static int fail(message *m, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(m->text, m->size, fmt, ap);
    va_end(ap);
    return -1;
}

static int fail_at(message *m, const lines *l, const char *what) {
    return fail(m, "%s:%d: %s", l->path, l->number, what);
}

/* ------------------------------------------------------------------- keys */

/* the keys whose text is kept as it is */
typedef struct text_key {
    const char *name;
    size_t at, size;
    int above, in_profile; /* where it may be */
} text_key;

#define KEY(name, above, in_profile) \
    {#name, offsetof(lab_config, name), sizeof((lab_config *)0)->name, above, in_profile}
static const text_key text_keys[] = {
    KEY(cpu_kernels, 1, 1),
    KEY(gpu_driver, 1, 1),
    KEY(cudnn_path, 1, 1),
    KEY(cuda_module, 1, 0),
    KEY(compress, 1, 1),
    KEY(compress_level, 1, 1),
    KEY(token, 0, 1),
    KEY(user, 0, 1),
    KEY(password_env, 0, 1),
    KEY(password_command, 0, 1),
    KEY(project, 0, 1),
    KEY(save, 0, 1),
};

/* 1 = it was one of them */
static int set_text(lab_config *c, const char *key, const char *value, int in_profile) {
    size_t i;
    for (i = 0; i < sizeof text_keys / sizeof text_keys[0]; i++) {
        const text_key *k = &text_keys[i];
        if (strcmp(k->name, key) || !(in_profile ? k->in_profile : k->above)) continue;
        snprintf((char *)c + k->at, k->size, "%s", value);
        return 1;
    }
    return 0;
}

static int one_of(const char *s, const char *a, const char *b) { return !strcmp(s, a) || !strcmp(s, b); }

/* a key of the profile */
static int set_key(lab_config *c, const lines *l, const char *key, const char *value, message *m) {
    if (!strcmp(key, "mode")) {
        if (!one_of(value, LOCAL, "remote")) return fail_at(m, l, "mode is local or remote");
        c->local = !strcmp(value, LOCAL);
        return 0;
    }
    if (!strcmp(key, "host")) { /* (it says "remote" too) */
        if (nmzp_parse_hostport(value, c->host, sizeof c->host, &c->port))
            return fail_at(m, l, "host is HOST or HOST:PORT, not a URL (the server does not speak HTTP)");
        c->local = 0;
        return 0;
    }
    if (!strcmp(key, "port")) {
        long port = atol(value);
        if (port < 1 || port > 65535) return fail_at(m, l, "port is 1..65535");
        c->port = (int)port;
        return 0;
    }
    if (!strcmp(key, "user") && !nmzp_name_valid(value))
        return fail_at(m, l, "user is a name (A-Z a-z 0-9 . _ -)");
    if (!strcmp(key, "project") && !nmzp_name_valid(value))
        return fail_at(m, l, "project is a name (A-Z a-z 0-9 . _ -)");
    if (!strcmp(key, "password")) return fail_at(m, l, "a password is never kept in client.conf");
    if (!strcmp(key, "save") && !one_of(value, "server", "client")) return fail_at(m, l, "save is server or client");
    if (set_text(c, key, value, 1)) return 0;
    return fail(m,
                "%s:%d: unknown key '%s' (mode, host, port, token, user, password_env, password_command, project, "
                "save)",
                l->path, l->number, key);
}

/* --------------------------------------------------------------- the file */

/* The next key of the file and its value, with the section it is in ("": above the profiles; at first it is "").
 * 1 = there is one; 0 = the file has ended; -1 = it is not well-formed. */
static int next_key(lines *l, char section[64], char **key, char **value, message *m) {
    char *s, *comment;
    while ((s = next_line(l)) != NULL) {
        if (!*s || *s == '#' || *s == ';') continue;
        if (*s == '[') {
            char *close = strchr(s, ']');
            if (!close || close - s - 1 >= 64) return fail_at(m, l, "a bad [profile] line");
            *close = '\0';
            snprintf(section, 64, "%s", s + 1);
            continue;
        }
        if (split(s, key, value)) return fail_at(m, l, "expected KEY = VALUE");
        if ((comment = strstr(*value, " #")) != NULL) {
            *comment = '\0';
            *value = trim(*value);
        }
        return 1;
    }
    return 0;
}

/* Read the keys of the section `wanted` ("": those above the profiles, with the default profile's name into
 * c->profile). The whole file must be well-formed. Returns how many keys the section has, or -1. */
static int read_section(lab_config *c, const char *path, const char *text, const char *wanted, message *m) {
    lines l = {.path = path, .next = text};
    char section[64] = "", *key, *value;
    int found = 0, more;
    while ((more = next_key(&l, section, &key, &value, m)) > 0) {
        if (strcmp(section, wanted)) continue;
        found++;
        if (*wanted) {
            if (set_key(c, &l, key, value, m)) return -1;
        } else if (!strcmp(key, "default")) {
            snprintf(c->profile, sizeof c->profile, "%s", value);
        } else {
            set_text(c, key, value, 0); /* (any other key is not looked at) */
        }
    }
    return more ? -1 : found;
}

/* what a profile is before its keys are read */
static void clear(lab_config *c) {
    memset(c, 0, sizeof *c);
    c->local = 1;
    c->port = NMZP_DEFAULT_PORT;
}

/* the profile `wanted`, or for "" the default one, into c; c->profile is "" when there is no such profile */
static int read_text(lab_config *c, const char *path, const char *text, const char *wanted, message *m) {
    char name[sizeof c->profile];
    int found = read_section(c, path, text, "", m);
    if (*wanted) snprintf(c->profile, sizeof c->profile, "%s", wanted);
    if (found >= 0 && c->profile[0]) {
        memcpy(name, c->profile, sizeof name);
        found = read_section(c, path, text, name, m);
    }
    if (found == 0) c->profile[0] = '\0';
    return found < 0 ? -1 : 0;
}

/* The project `neuromz project use` remembers for the profile: "PROFILE = PROJECT" lines in client.state, beside
 * the configuration. */
static void remembered_project(lab_config *c, const char *path) {
    char state[1100], *text, *s, *key, *value;
    const char *slash = strrchr(path, '/');
    lines l = {0};
    if (!slash) slash = strrchr(path, '\\');
    snprintf(state, sizeof state, "%.*sclient.state", slash ? (int)(slash - path + 1) : 0, path);
    if (!(text = SDL_LoadFile(state, NULL))) return;
    l.path = state, l.next = text;
    while ((s = next_line(&l)) != NULL)
        if (!split(s, &key, &value) && !strcmp(key, c->profile[0] ? c->profile : "-") && nmzp_name_valid(value))
            snprintf(c->project, sizeof c->project, "%s", value);
    SDL_free(text);
}

/* the values that the program checks when it starts, whatever the profile */
static int check_preferences(const lab_config *c, message *m) {
    nmz_cpu_kernels kernels;
    nmz_gpu_driver driver;
    char *end;
    long level;
    if (c->cpu_kernels[0] && nmz_cpu_kernels_parse(c->cpu_kernels, &kernels) != NMZ_OK)
        return fail(m, "client.conf: %s", nmz_last_error());
    if (c->gpu_driver[0] && nmz_gpu_driver_parse(c->gpu_driver, &driver) != NMZ_OK)
        return fail(m, "client.conf: %s", nmz_last_error());
    if (c->compress[0] && !one_of(c->compress, "yes", "no"))
        return fail(m, "client.conf: compress is yes or no, not '%s'", c->compress);
    errno = 0;
    level = strtol(c->compress_level, &end, 10);
    if (c->compress_level[0] && (*end || errno || level < 1 || level > 19))
        return fail(m, "client.conf: compress_level is 1..19, not '%s'", c->compress_level);
    return 0;
}

void lab_config_path(char *out, size_t n) {
    const char *file = SDL_getenv("NEUROMZ_CLIENT_CONFIG");
    if (file && *file) snprintf(out, n, "%s", file);
    else lab_platform_config_path(out, n);
}

int lab_config_read(const char *path, const char *profile, lab_config *c, char *err, size_t errn) {
    const char *project = SDL_getenv("NEUROMZ_PROJECT");
    char *text = SDL_LoadFile(path, NULL);
    message m = {err, errn};
    int broken, there = text != NULL;
    clear(c);
    broken = there && read_text(c, path, text, profile, &m);
    SDL_free(text);
    if (broken) return -1;
    if (!c->profile[0] && *profile && strcmp(profile, LOCAL)) {
        snprintf(c->profile, sizeof c->profile, "%s", profile);
        if (!there) return fail(&m, "no client configuration at %s", path);
        return fail(&m, "no [%s] in %s", profile, path);
    }
    remembered_project(c, path);
    if (project && *project) snprintf(c->project, sizeof c->project, "%s", project);
    if (c->project[0] && !nmzp_name_valid(c->project))
        return fail(&m, "the project '%s' (NEUROMZ_PROJECT) is not a valid name", c->project);
    if (!c->local && !c->host[0]) return fail(&m, "the profile %s has no host", c->profile);
    if (!c->profile[0]) snprintf(c->profile, sizeof c->profile, LOCAL);
    return check_preferences(c, &m);
}

static int has_profile(const lab_profile *list, size_t n, const char *name) {
    while (n--)
        if (!strcmp(list[n].name, name)) return 1;
    return 0;
}

/* add one to the list, with the host it has in the text; 0 = ok, -1 = no memory */
static int add_profile(lab_profile **list, size_t *n, const char *name, const char *text) {
    lab_profile *more = realloc(*list, (*n + 1) * sizeof *more), *p;
    char ignored[64];
    message m = {ignored, sizeof ignored};
    lab_config c;
    if (!more) return -1;
    *list = more;
    p = &more[(*n)++];
    memset(p, 0, sizeof *p);
    snprintf(p->name, sizeof p->name, "%s", name);
    clear(&c);
    if (read_section(&c, "", text, name, &m) < 0) return 0;
    p->local = c.local;
    snprintf(p->host, sizeof p->host, "%s", c.local ? LAB_THIS_COMPUTER : c.host);
    return 0;
}

size_t lab_config_profiles(const char *path, lab_profile **out) {
    char *text = SDL_LoadFile(path, NULL), section[64] = "", *key, *value, ignored[64];
    message m = {ignored, sizeof ignored};
    lines l = {.path = path, .next = text ? text : ""};
    char first[64] = ""; /* the default one */
    size_t n = 0;
    int more;
    *out = NULL;
    while ((more = next_key(&l, section, &key, &value, &m)) > 0) {
        if (!section[0] && !strcmp(key, "default")) snprintf(first, sizeof first, "%s", value);
        if (section[0] && !has_profile(*out, n, section) && (more = add_profile(out, &n, section, text)) != 0) break;
    }
    if (!more && !has_profile(*out, n, first) && !has_profile(*out, n, LOCAL))
        more = add_profile(out, &n, LOCAL, "");
    SDL_free(text);
    if (!more) return n;
    free(*out);
    *out = NULL;
    return 0;
}

/* ----------------------------------------------------------- the password */

int lab_config_password(const lab_config *c, char *out, size_t n, char *err, size_t errn) {
    message m = {err, errn};
    const char *name = c->password_env[0] ? c->password_env : DEFAULT_PASSWORD_ENV, *value;
    if (c->password_command[0]) {
        if (lab_platform_command_line(c->password_command, out, n) || !out[0])
            return fail(&m, "password_command (%s) failed or printed nothing", c->password_command);
        return 0;
    }
    value = SDL_getenv(name);
    snprintf(out, n, "%s", value ? value : "");
    if (!out[0])
        return fail(&m, "no password for %s: set password_command or password_env in the profile, or the variable %s",
                    c->user, name);
    return 0;
}
