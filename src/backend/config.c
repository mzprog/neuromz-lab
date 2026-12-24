/* config.c — the client configuration. The format and its meaning are the neuromz program's (neuromz-cli,
 * src/remote_config.c), down to its messages: a file must mean the same to both. One key is Lab's own, for now:
 * "password". The program refuses a profile that has it.
 *
 *   default = gpu          the keys above the profiles: the default profile, and preferences
 *   [gpu]                  a profile: a server ...
 *   host = 10.0.0.2
 *   token = ...
 *   [local]                ... or this computer
 *   mode = local
 */
#include "config.h"

#include "conffile.h"
#include "platform.h"
#include "state.h"

#include <SDL3/SDL.h>
#include <neuromz.h>
#include <nmzp.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DEFAULT_PASSWORD_ENV "NEUROMZ_PASSWORD"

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
    KEY(password, 0, 1),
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

/* a key of the profile f is in, with this value, has a mistake: as the program says it, and in words */
static int bad_value(lab_message *m, const lab_conffile *f, const char *what, const char *in_words) {
    lab_fail_at(m, f, what);
    return lab_blame(m, f, "The %s of the profile %s is %s", f->key, f->section, in_words);
}

/* a key of the profile */
static int set_key(lab_config *c, const lab_conffile *f, const char *key, const char *value, lab_message *m) {
    if (!strcmp(key, "mode")) {
        if (!one_of(value, LAB_LOCAL_PROFILE, "remote"))
            return bad_value(m, f, "mode is local or remote", "neither local nor remote");
        c->local = !strcmp(value, LAB_LOCAL_PROFILE);
        return 0;
    }
    if (!strcmp(key, "host")) { /* (it says "remote" too) */
        if (nmzp_parse_hostport(value, c->host, sizeof c->host, &c->port))
            return bad_value(m, f, "host is HOST or HOST:PORT, not a URL (the server does not speak HTTP)",
                             "not the name or the address of a computer");
        c->local = 0;
        return 0;
    }
    if (!strcmp(key, "port")) {
        long port = atol(value);
        if (port < 1 || port > 65535) return bad_value(m, f, "port is 1..65535", "not a number from 1 to 65535");
        c->port = (int)port;
        return 0;
    }
    if (!strcmp(key, "user") && !nmzp_name_valid(value))
        return bad_value(m, f, "user is a name (A-Z a-z 0-9 . _ -)", "not a name that a user can have");
    if (!strcmp(key, "project") && !nmzp_name_valid(value))
        return bad_value(m, f, "project is a name (A-Z a-z 0-9 . _ -)", "not a name that a project can have");
    if (!strcmp(key, "save") && !one_of(value, "server", "client"))
        return bad_value(m, f, "save is server or client", "neither server nor client");
    if (set_text(c, key, value, 1)) return 0;
    lab_fail(m,
             "%s:%d: unknown key '%s' (mode, host, port, token, user, password_env, password_command, "
             "project, save)",
             f->path, f->number, key);
    return lab_blame(m, f, "The profile %s has a line for a setting that does not exist", f->section);
}

/* --------------------------------------------------------------- the file */

/* The next key of the file, whatever its section. 1 = there is one; 0 = the file has ended; -1 = it is not
 * well-formed. */
static int next_key(lab_conffile *f, lab_message *m) {
    lab_conf_item item;
    while ((item = lab_conf_next(f, m)) == LAB_CONF_SECTION) {
    }
    return item == LAB_CONF_KEY ? 1 : (int)item;
}

/* a key with a mistake is as one that is not there */
static void unset(lab_config *c, const char *key) {
    if (!strcmp(key, "host")) c->host[0] = '\0';
    if (!strcmp(key, "port")) c->port = 0;
}

/* Read the keys of the section `wanted` ("": those above the profiles, with the default profile's name into
 * c->profile). The whole file must be well-formed; loose: a key of the section may have a mistake. Returns how many
 * keys the section has, or -1. */
static int read_section(lab_config *c, const char *path, const char *text, const char *wanted, int loose,
                        lab_message *m) {
    char ignored[64];
    lab_message quiet = {ignored, sizeof ignored, NULL};
    lab_conffile f;
    int found = 0, more;
    lab_conf_begin(&f, path, text);
    while ((more = next_key(&f, m)) > 0) {
        if (strcmp(f.section, wanted)) continue;
        found++;
        if (*wanted) {
            if (!set_key(c, &f, f.key, f.value, loose ? &quiet : m)) continue;
            if (!loose) return -1;
            unset(c, f.key);
        } else if (!strcmp(f.key, "default")) {
            snprintf(c->profile, sizeof c->profile, "%s", f.value);
        } else {
            set_text(c, f.key, f.value, 0); /* (any other key is not looked at) */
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
static int read_text(lab_config *c, const char *path, const char *text, const char *wanted, lab_message *m) {
    char name[sizeof c->profile];
    int found = read_section(c, path, text, "", 0, m);
    if (*wanted) snprintf(c->profile, sizeof c->profile, "%s", wanted);
    if (found >= 0 && c->profile[0]) {
        memcpy(name, c->profile, sizeof name);
        found = read_section(c, path, text, name, 0, m);
    }
    if (found == 0) c->profile[0] = '\0';
    return found < 0 ? -1 : 0;
}

/* a preference has this mistake: the last line with it, above the profiles or in the one that is read, says so */
static int bad_preference(const lab_config *c, const char *path, const char *text, const char *key,
                          const char *in_words, lab_message *m) {
    char ignored[64];
    lab_message quiet = {ignored, sizeof ignored, NULL};
    lab_conffile f, last = {0};
    lab_conf_begin(&f, path, text);
    while (next_key(&f, &quiet) > 0)
        if (!strcmp(f.key, key) && (!f.section[0] || !strcmp(f.section, c->profile))) last = f;
    return lab_blame(m, &last, "The setting %s in client.conf is %s", key, in_words);
}

/* the values that the program checks when it starts, whatever the profile */
static int check_preferences(const lab_config *c, const char *path, const char *text, lab_message *m) {
    nmz_cpu_kernels kernels;
    nmz_gpu_driver driver;
    char *end;
    long level;
    if (c->cpu_kernels[0] && nmz_cpu_kernels_parse(c->cpu_kernels, &kernels) != NMZ_OK) {
        lab_fail(m, "client.conf: %s", nmz_last_error());
        return bad_preference(c, path, text, "cpu_kernels", "none of its possible values", m);
    }
    if (c->gpu_driver[0] && nmz_gpu_driver_parse(c->gpu_driver, &driver) != NMZ_OK) {
        lab_fail(m, "client.conf: %s", nmz_last_error());
        return bad_preference(c, path, text, "gpu_driver", "none of its possible values", m);
    }
    if (c->compress[0] && !one_of(c->compress, "yes", "no")) {
        lab_fail(m, "client.conf: compress is yes or no, not '%s'", c->compress);
        return bad_preference(c, path, text, "compress", "neither yes nor no", m);
    }
    errno = 0;
    level = strtol(c->compress_level, &end, 10);
    if (c->compress_level[0] && (*end || errno || level < 1 || level > 19)) {
        lab_fail(m, "client.conf: compress_level is 1..19, not '%s'", c->compress_level);
        return bad_preference(c, path, text, "compress_level", "not a number from 1 to 19", m);
    }
    return 0;
}

void lab_config_path(char *out, size_t n) {
    const char *file = SDL_getenv("NEUROMZ_CLIENT_CONFIG");
    if (file && *file) snprintf(out, n, "%s", file);
    else lab_platform_config_path(out, n);
}

int lab_config_read_text(const char *path, const char *text, const char *profile, lab_config *c, lab_message *m) {
    const char *project = SDL_getenv("NEUROMZ_PROJECT");
    clear(c);
    if (text && read_text(c, path, text, profile, m)) return -1;
    if (!c->profile[0] && *profile && strcmp(profile, LAB_LOCAL_PROFILE)) {
        snprintf(c->profile, sizeof c->profile, "%s", profile);
        if (!text) lab_fail(m, "no client configuration at %s", path);
        else lab_fail(m, "no [%s] in %s", profile, path);
        return lab_blame(m, NULL, "There is no profile %s", profile);
    }
    lab_state_project(path, c->profile[0] ? c->profile : "-", c->project, sizeof c->project); /* (`project use`) */
    if (project && *project) snprintf(c->project, sizeof c->project, "%s", project);
    if (c->project[0] && !nmzp_name_valid(c->project)) {
        lab_fail(m, "the project '%s' (NEUROMZ_PROJECT) is not a valid name", c->project);
        return lab_blame(m, NULL, "The variable NEUROMZ_PROJECT is not a name that a project can have");
    }
    if (!c->local && !c->host[0]) {
        lab_fail(m, "the profile %s has no host", c->profile);
        return lab_blame(m, NULL, "The profile %s has no host", c->profile);
    }
    if (!c->profile[0]) snprintf(c->profile, sizeof c->profile, LAB_LOCAL_PROFILE);
    return check_preferences(c, path, text, m);
}

int lab_config_read(const char *path, const char *profile, lab_config *c, lab_message *m) {
    char *text = SDL_LoadFile(path, NULL);
    int failed = lab_config_read_text(path, text, profile, c, m);
    SDL_free(text);
    return failed;
}

void lab_config_default(char *out, size_t n) {
    char path[1024], ignored[64];
    lab_message m = {ignored, sizeof ignored, NULL};
    lab_config c;
    lab_config_path(path, sizeof path);
    lab_config_read(path, "", &c, &m);
    snprintf(out, n, "%s", c.profile);
}

int lab_config_read_loosely(const char *path, const char *text, const char *profile, lab_config *c, lab_message *m) {
    int found;
    clear(c);
    found = read_section(c, path, text, profile, 1, m);
    snprintf(c->profile, sizeof c->profile, "%s", profile);
    return found;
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
    lab_message m = {ignored, sizeof ignored, NULL};
    lab_config c;
    if (!more) return -1;
    *list = more;
    p = &more[(*n)++];
    memset(p, 0, sizeof *p);
    snprintf(p->name, sizeof p->name, "%s", name);
    clear(&c);
    if (read_section(&c, "", text, name, 0, &m) < 0) return 0;
    p->local = c.local;
    snprintf(p->host, sizeof p->host, "%s", c.local ? LAB_THIS_COMPUTER : c.host);
    return 0;
}

size_t lab_config_profiles(const char *path, lab_profile **out) {
    char *text = SDL_LoadFile(path, NULL), ignored[64];
    lab_message m = {ignored, sizeof ignored, NULL};
    lab_conffile f;
    char first[64] = ""; /* the default one */
    size_t n = 0;
    int more;
    *out = NULL;
    lab_conf_begin(&f, path, text ? text : "");
    while ((more = next_key(&f, &m)) > 0) {
        if (!f.section[0] && !strcmp(f.key, "default")) snprintf(first, sizeof first, "%s", f.value);
        if (f.section[0] && !has_profile(*out, n, f.section) && (more = add_profile(out, &n, f.section, text)) != 0)
            break;
    }
    if (!more && !has_profile(*out, n, first) && !has_profile(*out, n, LAB_LOCAL_PROFILE))
        more = add_profile(out, &n, LAB_LOCAL_PROFILE, "");
    SDL_free(text);
    if (!more) return n;
    free(*out);
    *out = NULL;
    return 0;
}

/* ----------------------------------------------------------- the password */

int lab_config_password(lab_config *c, char *err, size_t errn) {
    lab_message m = {err, errn, NULL};
    const char *value;
    if (c->password[0]) return 0;
    if (c->password_command[0]) {
        if (!lab_platform_command_line(c->password_command, c->password, sizeof c->password) && c->password[0])
            return 0;
        return lab_fail(&m, "password_command (%s) failed or printed nothing", c->password_command);
    }
    value = SDL_getenv(c->password_env[0] ? c->password_env : DEFAULT_PASSWORD_ENV);
    snprintf(c->password, sizeof c->password, "%s", value ? value : "");
    if (c->password[0]) return 0;
    lab_fail(&m, "no password for %s", c->user);
    return 1;
}
