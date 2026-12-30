/* config.c — the client configuration, read by the command layer (neuromz-client) as the neuromz program reads it:
 * the same file means the same to both, with the same messages. Lab has no reader of its own; this only puts what
 * the layer read into Lab's own words and structures.
 *
 *   default = gpu          the keys above the profiles: the default profile, and preferences
 *   [gpu]                  a profile: a server ...
 *   host = 10.0.0.2
 *   token = ...
 *   [local]                ... or this computer
 *   mode = local
 */
#include "config.h"

#include "backend.h"
#include "conffile.h"
#include "layer.h"
#include "server.h"

#include <SDL3/SDL.h>
#include <nmzp.h>

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void lab_wipe_free(char *text) {
    if (text) {
        volatile char *v = text;
        size_t i, n = strlen(text);
        for (i = 0; i < n; i++) v[i] = 0;
    }
    free(text);
}

int lab_config_set(char **field, const char *text) {
    char *copy = NULL;
    if (!lab_copy_text(&copy, lab_or_none(text))) return -1;
    lab_wipe_free(*field); /* (it may be a password) */
    *field = copy;
    return 0;
}

/* (its texts, by their place in it) */
#define TEXTS(c) {&(c)->profile, &(c)->token, &(c)->user, &(c)->password, &(c)->password_command, &(c)->password_env, \
                  &(c)->project, &(c)->cudnn_path, &(c)->cuda_module}

void lab_config_free(lab_config *c) {
    char **all[] = TEXTS(c);
    size_t i;
    for (i = 0; i < sizeof all / sizeof *all; i++) lab_wipe_free(*all[i]);
    memset(c, 0, sizeof *c);
}

int lab_config_copy(lab_config *to, const lab_config *from) {
    char **all[] = TEXTS(to);
    size_t i;
    int failed = 0;
    *to = *from;
    for (i = 0; i < sizeof all / sizeof *all; i++) {
        const char *text = *all[i];
        *all[i] = NULL;
        if (!failed && text && !lab_copy_text(all[i], text)) failed = 1;
    }
    if (!failed) return 0;
    lab_config_free(to);
    return -1;
}

/* c: what the layer read (c's texts are freed first); 0 = ok, -1 = no memory */
static int take(lab_config *c, const nmzc_profile *p) {
    const char *name = lab_or_none(p->name);
    lab_config_free(c);
    c->local = p->local;
    snprintf(c->host, sizeof c->host, "%s", lab_or_none(p->host)); /* (it fits: the layer took it) */
    c->port = p->port ? p->port : NMZP_DEFAULT_PORT;
    snprintf(c->save, sizeof c->save, "%s", lab_or_none(p->save));
    snprintf(c->cpu_kernels, sizeof c->cpu_kernels, "%s", lab_or_none(p->cpu_kernels));
    snprintf(c->gpu_driver, sizeof c->gpu_driver, "%s", lab_or_none(p->gpu_driver));
    snprintf(c->compress, sizeof c->compress, "%s", lab_or_none(p->compress));
    snprintf(c->compress_level, sizeof c->compress_level, "%s", lab_or_none(p->compress_level));
    c->reply_timeout_ms = lab_or_none(p->reply_timeout_ms)[0] ? strtoll(p->reply_timeout_ms, NULL, 10)
                                                               : LAB_TIMEOUT_S * 1000LL;
    if (lab_config_set(&c->profile, name[0] ? name : LAB_LOCAL_PROFILE) || lab_config_set(&c->token, p->token) ||
        lab_config_set(&c->user, p->user) || lab_config_set(&c->password, p->password) ||
        lab_config_set(&c->password_command, p->password_command) || lab_config_set(&c->password_env, p->password_env) ||
        lab_config_set(&c->project, p->project) || lab_config_set(&c->cudnn_path, p->cudnn_path) ||
        lab_config_set(&c->cuda_module, p->cuda_module)) {
        lab_config_free(c);
        return -1;
    }
    return 0;
}

/* p: what the layer gets a password with, from c (its own copies, which nmzc_profile_free frees); 0 = ok, -1 = no
 * memory */
static int give(const lab_config *c, nmzc_profile *p) {
    memset(p, 0, sizeof *p);
    p->local = c->local;
    p->port = c->port;
    if (lab_config_set(&p->name, c->profile) || lab_config_set(&p->host, c->host) ||
        lab_config_set(&p->user, c->user) || lab_config_set(&p->password, c->password) ||
        lab_config_set(&p->password_command, c->password_command) || lab_config_set(&p->password_env, c->password_env))
        return -1;
    return 0;
}

/* the profile that the line read last is in ("": above the profiles) */
static const char *section_of(const nmzc_conf_line *l) { return lab_or_none(l->profile); }

/* the line of the last `key` above the profiles or in this one (0: none) */
static int64_t last_line(const char *text, const char *key, const char *profile) {
    nmzc_conf_line l;
    int kind;
    int64_t line = 0;
    memset(&l, 0, sizeof l);
    l.text = text ? text : "";
    while ((kind = nmzc_conf_line_next(&l)) != NMZC_CONF_END)
        if (kind == NMZC_CONF_KEY && !strcmp(l.key, key) && (!section_of(&l)[0] || !strcmp(section_of(&l), profile)))
            line = l.number;
    nmzc_conf_line_free(&l); /* (it may stop at a broken line) */
    return line;
}

/* What the layer says of a line, in Lab's words for a user who never saw the file. */
typedef struct words {
    const char *says;  /* how the layer's message begins (after "PATH:LINE: "), */
    const char *words; /* and Lab's words (%s: the profile) */
} words;
static const words k_words[] = {
    {"mode is local or remote", "The mode of the profile %s is neither local nor remote"},
    {"host is HOST or HOST:PORT", "The host of the profile %s is not the name or the address of a computer"},
    {"port is 1..65535", "The port of the profile %s is not a number from 1 to 65535"},
    {"user is a name", "The user of the profile %s is not a name that a user can have"},
    {"project is a name", "The project of the profile %s is not a name that a project can have"},
    {"save is server or client", "The save of the profile %s is neither server nor client"},
    {"unknown key", "The profile %s has a line for a setting that does not exist"},
    {"a bad [profile] line", "A line in client.conf does not name a profile as it should: [name]"},
    {"expected KEY = VALUE", "A line in client.conf is not of the form: name = value"},
};
/* ... and of a preference, on the last line that sets it */
static const words k_preferences[] = {
    {"cpu_kernels", "none of its possible values"},
    {"gpu_driver", "none of its possible values"},
    {"compress_level", "not a number from 1 to 19"},
    {"compress", "neither yes nor no"},
    {"reply_timeout_ms", "not a whole number of milliseconds, 1 or more"},
};

/* the line of the file, as it is written, whole, to free (NULL: none, or no memory) */
static char *line_text(const char *text, int64_t line) {
    nmzc_conf_line l;
    char *out = NULL;
    memset(&l, 0, sizeof l);
    l.text = text;
    while (l.number < line && nmzc_conf_line_next(&l) != NMZC_CONF_END) {
    }
    if (l.number == line) {
        size_t k = l.next - l.at;
        while (k && strchr("\r\n", text[l.at + k - 1])) k--;
        if ((out = malloc(k + 1)) != NULL) {
            memcpy(out, text + l.at, k);
            out[k] = '\0';
        }
    }
    nmzc_conf_line_free(&l); /* (it stops before the end) */
    return out;
}

/* what is wrong: the layer's message as it is, and for the user Lab's words and the line they are about */
static int blame(lab_message *m, const char *path, const char *text, const char *profile, const char *message,
                 int64_t line) {
    char *lead = NULL;
    const char *said = message;
    lab_fault *f = m->fault;
    size_t i;
    lab_fail(m, "%s", message);
    if (!f) return -1;
    lab_fault_free(f);
    if (line && !lab_say(&lead, "%s:%" PRId64 ": ", path, line) && !strncmp(message, lead, strlen(lead)))
        said = message + strlen(lead);
    free(lead);
    lab_say(&f->why, "%s", said); /* (else the layer's own words; each whole) */
    for (i = 0; line && i < sizeof k_words / sizeof k_words[0]; i++)
        if (!strncmp(said, k_words[i].says, strlen(k_words[i].says))) lab_say(&f->why, k_words[i].words, profile);
    if (!line && strstr(message, " has no host")) lab_say(&f->why, "The profile %s has no host", profile);
    if (!line && strstr(message, "(NEUROMZ_PROJECT) is not a valid name"))
        lab_say(&f->why, "The variable NEUROMZ_PROJECT is not a name that a project can have");
    if (!line && (strstr(message, ": no [") || strstr(message, ": no client configuration at ")))
        lab_say(&f->why, "There is no profile %s", profile);
    for (i = 0; !line && !strncmp(message, "client.conf: ", 13) && i < sizeof k_preferences / sizeof k_preferences[0]; i++)
        if (strstr(message, k_preferences[i].says) && (line = last_line(text, k_preferences[i].says, profile)) > 0) {
            lab_say(&f->why, "The setting %s in client.conf is %s", k_preferences[i].says, k_preferences[i].words);
            break;
        }
    f->line = line;
    if (line && text) f->text = line_text(text, line);
    return -1;
}

long long lab_config_lab_number(const char *key, long long otherwise) {
    char *path = lab_config_path(), *text, *end;
    nmzc_conf_line read;
    long long value = otherwise;
    int kind;
    text = path ? SDL_LoadFile(path, NULL) : NULL;
    free(path);
    if (!text) return otherwise;
    memset(&read, 0, sizeof read);
    read.text = text;
    while ((kind = nmzc_conf_line_next(&read)) != NMZC_CONF_END && kind != NMZC_CONF_SECTION)
        if (kind == NMZC_CONF_KEY && !strcmp(read.key, key)) {
            long long v = strtoll(read.value, &end, 10);
            value = *read.value && !*end && v >= 1 ? v : otherwise;
        }
    nmzc_conf_line_free(&read); /* (it stops at the first profile) */
    SDL_free(text);
    return value;
}

char *lab_config_path(void) {
    lab_reader *r = lab_reader_open(NULL);
    char *path = r ? nmzc_client_config_path(lab_reader_ctx(r)) : NULL;
    lab_reader_close(r);
    return path;
}

/* c's texts are freed first: c is all 0, or what one of these read */
int lab_config_read_text(const char *path, const char *text, const char *profile, lab_config *c, lab_message *m) {
    lab_reader *r = lab_reader_open(path);
    nmzc_profile p;
    char *message = NULL;
    int64_t line = 0;
    int failed;
    lab_config_free(c);
    if (!r) return lab_fail(m, "out of memory");
    memset(&p, 0, sizeof p);
    failed = nmzc_profile_read_text(lab_reader_ctx(r), path, text, profile, &p, &message, &line);
    lab_reader_close(r);
    if (take(c, &p)) {
        nmzc_profile_free(&p); /* (a password: wiped) */
        free(message);
        return lab_fail(m, "out of memory");
    }
    nmzc_profile_free(&p);
    if (failed && profile && *profile) lab_config_set(&c->profile, profile);
    else if (failed) { /* the default one's name, for the words */
        nmzc_conf_line l;
        memset(&l, 0, sizeof l);
        l.text = text ? text : "";
        while (nmzc_conf_line_next(&l) > NMZC_CONF_END)
            if (l.key && !section_of(&l)[0] && !strcmp(l.key, "default")) lab_config_set(&c->profile, l.value);
        nmzc_conf_line_free(&l); /* (it may stop at a broken line) */
    }
    if (failed) failed = blame(m, path, text, lab_or_none(c->profile), message ? message : "out of memory", line);
    free(message);
    return failed;
}

int lab_config_read(const char *path, const char *profile, lab_config *c, lab_message *m) {
    char *text = SDL_LoadFile(path, NULL);
    int failed = lab_config_read_text(path, text, profile, c, m);
    SDL_free(text);
    return failed;
}

char *lab_config_default(void) {
    char *path = lab_config_path(), *name = NULL;
    lab_message m = {NULL, NULL};
    lab_config c = {0};
    if (path) lab_config_read(path, "", &c, &m);
    lab_message_give(&m, NULL, 0);
    if (path && !lab_copy_text(&name, lab_or_none(c.profile))) name = NULL;
    lab_config_free(&c);
    free(path);
    return name;
}

/* ----------------------------------------------------------- loosely */

/* a key with a mistake is as one that is not there (a port: 0); -1 = no memory */
static int set_loosely(lab_config *c, const char *key, const char *value) {
    int64_t port;
    if (!strcmp(key, "mode")) {
        if (!strcmp(value, "local") || !strcmp(value, "remote")) c->local = !strcmp(value, "local");
    } else if (!strcmp(key, "host")) {
        if (nmzp_parse_hostport(value, c->host, sizeof c->host, &c->port)) c->host[0] = '\0';
        else c->local = 0;
    } else if (!strcmp(key, "port")) {
        char *end;
        port = strtoll(value, &end, 10); /* (64 bits: a long is 32 on Windows) */
        c->port = *value && !*end && port >= 1 && port <= 65535 ? (int)port : 0; /* (round 5c: atol, "12x" was 12) */
    } else {
#define TEXT(name)                                                       \
    if (!strcmp(key, #name)) return lab_config_set(&c->name, value) /* (whole) */
#define WORD(name)                                                       \
    if (!strcmp(key, #name)) snprintf(c->name, sizeof c->name, "%s", strlen(value) < sizeof c->name ? value : "")
        TEXT(token);
        TEXT(user);
        TEXT(password);
        TEXT(password_env);
        TEXT(password_command);
        TEXT(project);
        TEXT(cudnn_path);
        TEXT(cuda_module);
        WORD(save); /* (a word that does not fit is none of the words: as one that is not there) */
        WORD(cpu_kernels);
        WORD(gpu_driver);
        WORD(compress);
        WORD(compress_level);
#undef TEXT
#undef WORD
    }
    return 0;
}

int lab_config_read_loosely(const char *path, const char *text, const char *profile, lab_config *c, lab_message *m) {
    nmzc_conf_line l;
    int kind, found = 0;
    lab_config_free(c);
    c->local = 1;
    c->port = NMZP_DEFAULT_PORT;
    if (lab_config_set(&c->profile, profile)) return lab_fail(m, "out of memory");
    memset(&l, 0, sizeof l);
    l.text = text ? text : "";
    while ((kind = nmzc_conf_line_next(&l)) != NMZC_CONF_END) {
        if (kind == NMZC_CONF_BROKEN) {
            char *message = NULL;
            int64_t line = l.number;
            int failed = lab_say(&message, "%s:%" PRId64 ": %s", path, line, l.problem);
            nmzc_conf_line_free(&l);
            failed = failed ? lab_fail(m, "out of memory") : blame(m, path, text, profile, message, line);
            free(message);
            return failed;
        }
        if (kind != NMZC_CONF_KEY || strcmp(section_of(&l), profile)) continue;
        found++;
        if (set_loosely(c, l.key, l.value)) {
            nmzc_conf_line_free(&l);
            return lab_fail(m, "out of memory");
        }
    }
    return found;
}

/* ----------------------------------------------------------- the profiles */

static int has_profile(const lab_profile *list, size_t n, const char *name) {
    while (n--)
        if (!strcmp(list[n].name, name)) return 1;
    return 0;
}

/* add one to the list, with the host it has (none when a line of it is wrong); 0 = ok, -1 = no memory */
static int add_profile(lab_profile **list, size_t *n, const char *name, const char *path, const char *text) {
    lab_profile *more = realloc(*list, (*n + 1) * sizeof *more), *p;
    lab_fault fault = {0};
    lab_message m = {NULL, &fault}; /* (only its fault is wanted) */
    lab_config c = {0};
    if (!more) return -1;
    *list = more;
    p = &more[(*n)++];
    memset(p, 0, sizeof *p);
    p->name = lab_hold(name); /* (whole) */
    if (lab_config_read_text(path, text, name, &c, &m)) { /* (what is wrong elsewhere leaves its host as it is) */
        if (!fault.line) lab_config_read_loosely(path, text, name, &c, &m);
        else lab_config_free(&c);
    }
    p->local = c.local;
    snprintf(p->host, sizeof p->host, "%s", fault.line ? "" : c.local ? LAB_THIS_COMPUTER : c.host);
    lab_config_free(&c);
    lab_fault_free(&fault);
    lab_message_give(&m, NULL, 0);
    return 0;
}

size_t lab_config_profiles(const char *path, lab_profile **out) {
    char *text = SDL_LoadFile(path, NULL), *first = NULL; /* (whole) */
    nmzc_conf_line l;
    size_t n = 0;
    int kind, more = 0;
    *out = NULL;
    memset(&l, 0, sizeof l);
    l.text = text ? text : "";
    while (!more && (kind = nmzc_conf_line_next(&l)) != NMZC_CONF_END) {
        if (kind == NMZC_CONF_BROKEN) more = 1;
        else if (kind == NMZC_CONF_KEY && !section_of(&l)[0] && !strcmp(l.key, "default"))
            more = lab_say(&first, "%s", l.value);
        else if (kind == NMZC_CONF_KEY && !has_profile(*out, n, section_of(&l)) && section_of(&l)[0])
            more = add_profile(out, &n, section_of(&l), path, text);
    }
    nmzc_conf_line_free(&l); /* (it may stop before the end) */
    if (!more && !has_profile(*out, n, lab_or_none(first)) && !has_profile(*out, n, LAB_LOCAL_PROFILE))
        more = add_profile(out, &n, LAB_LOCAL_PROFILE, path, "");
    SDL_free(text);
    free(first);
    if (!more) return n;
    lab_profiles_free(*out, n);
    *out = NULL;
    return 0;
}

void lab_profiles_free(lab_profile *all, size_t count) {
    size_t i;
    for (i = 0; all && i < count; i++) lab_let_go(all[i].name);
    free(all);
}

lab_profile *lab_profiles_copy(const lab_profile *all, size_t count) {
    lab_profile *c = lab_copy_of(all, count * sizeof *all);
    size_t i;
    for (i = 0; c && i < count; i++) c[i].name = lab_hold(all[i].name);
    return c;
}

/* ----------------------------------------------------------- the password */

int lab_config_password(lab_config *c, char **why) {
    lab_reader *r = lab_reader_open(NULL);
    nmzc_profile p;
    int rc = -1;
    free(*why);
    *why = NULL;
    if (r && !give(c, &p)) {
        rc = nmzc_profile_password(lab_reader_ctx(r), &p, why); /* (*why whole, the layer's) */
        if (lab_config_set(&c->password, p.password)) rc = -1;
    } else {
        memset(&p, 0, sizeof p);
    }
    nmzc_profile_free(&p); /* (the password wiped) */
    lab_reader_close(r);
    if (rc && !*why) lab_say(why, "out of memory");
    return rc;
}
