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

#include <SDL3/SDL.h>
#include <nmzp.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void take(lab_config *c, const nmzc_profile *p) {
    memset(c, 0, sizeof *c);
    snprintf(c->profile, sizeof c->profile, "%s", p->name[0] ? p->name : LAB_LOCAL_PROFILE);
    c->local = p->local;
    snprintf(c->host, sizeof c->host, "%s", p->host);
    c->port = p->port ? p->port : NMZP_DEFAULT_PORT;
    snprintf(c->token, sizeof c->token, "%s", p->token);
    snprintf(c->user, sizeof c->user, "%s", p->user);
    snprintf(c->password, sizeof c->password, "%s", p->password);
    snprintf(c->password_command, sizeof c->password_command, "%s", p->password_command);
    snprintf(c->password_env, sizeof c->password_env, "%s", p->password_env);
    snprintf(c->project, sizeof c->project, "%s", p->project);
    snprintf(c->save, sizeof c->save, "%s", p->save);
    snprintf(c->cpu_kernels, sizeof c->cpu_kernels, "%s", p->cpu_kernels);
    snprintf(c->gpu_driver, sizeof c->gpu_driver, "%s", p->gpu_driver);
    snprintf(c->cudnn_path, sizeof c->cudnn_path, "%s", p->cudnn_path);
    snprintf(c->cuda_module, sizeof c->cuda_module, "%s", p->cuda_module);
    snprintf(c->compress, sizeof c->compress, "%s", p->compress);
    snprintf(c->compress_level, sizeof c->compress_level, "%s", p->compress_level);
    c->reply_timeout_ms = p->reply_timeout_ms[0] ? strtoll(p->reply_timeout_ms, NULL, 10) : LAB_TIMEOUT_S * 1000LL;
}

static void give(lab_config *c, nmzc_profile *p) {
    memset(p, 0, sizeof *p);
    snprintf(p->name, sizeof p->name, "%s", c->profile);
    p->local = c->local;
    snprintf(p->host, sizeof p->host, "%s", c->host);
    p->port = c->port;
    snprintf(p->user, sizeof p->user, "%s", c->user);
    snprintf(p->password, sizeof p->password, "%s", c->password);
    snprintf(p->password_command, sizeof p->password_command, "%s", c->password_command);
    snprintf(p->password_env, sizeof p->password_env, "%s", c->password_env);
}

/* the line of the last `key` above the profiles or in this one (0: none) */
static int last_line(const char *text, const char *key, const char *profile) {
    nmzc_conf_line l;
    int kind, line = 0;
    memset(&l, 0, sizeof l);
    l.text = text ? text : "";
    while ((kind = nmzc_conf_line_next(&l)) != NMZC_CONF_END)
        if (kind == NMZC_CONF_KEY && !strcmp(l.key, key) && (!l.section[0] || !strcmp(l.section, profile)))
            line = l.number;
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

/* the line of the file, as it is written */
static void line_text(const char *text, int line, char *out, size_t n) {
    nmzc_conf_line l;
    memset(&l, 0, sizeof l);
    l.text = text;
    out[0] = '\0';
    while (l.number < line && nmzc_conf_line_next(&l) != NMZC_CONF_END) {
    }
    if (l.number == line) {
        size_t k = l.next - l.at;
        while (k && strchr("\r\n", text[l.at + k - 1])) k--;
        snprintf(out, n, "%.*s", (int)k, text + l.at);
    }
    nmzc_conf_line_free(&l); /* (it stops before the end) */
}

/* what is wrong: the layer's message as it is, and for the user Lab's words and the line they are about */
static int blame(lab_message *m, const char *path, const char *text, const char *profile, const char *message,
                 int line) {
    char lead[1100];
    const char *said = message;
    lab_fault *f = m->fault;
    size_t i;
    lab_fail(m, "%s", message);
    if (!f) return -1;
    memset(f, 0, sizeof *f);
    snprintf(lead, sizeof lead, "%s:%d: ", path, line);
    if (line && !strncmp(message, lead, strlen(lead))) said = message + strlen(lead);
    snprintf(f->why, sizeof f->why, "%s", said); /* (else the layer's own words) */
    for (i = 0; line && i < sizeof k_words / sizeof k_words[0]; i++)
        if (!strncmp(said, k_words[i].says, strlen(k_words[i].says))) snprintf(f->why, sizeof f->why, k_words[i].words, profile);
    if (!line && strstr(message, " has no host")) snprintf(f->why, sizeof f->why, "The profile %s has no host", profile);
    if (!line && strstr(message, "(NEUROMZ_PROJECT) is not a valid name"))
        snprintf(f->why, sizeof f->why, "The variable NEUROMZ_PROJECT is not a name that a project can have");
    if (!line && (strstr(message, ": no [") || strstr(message, ": no client configuration at ")))
        snprintf(f->why, sizeof f->why, "There is no profile %s", profile);
    for (i = 0; !line && !strncmp(message, "client.conf: ", 13) && i < sizeof k_preferences / sizeof k_preferences[0]; i++)
        if (strstr(message, k_preferences[i].says) && (line = last_line(text, k_preferences[i].says, profile)) > 0) {
            snprintf(f->why, sizeof f->why, "The setting %s in client.conf is %s", k_preferences[i].says,
                     k_preferences[i].words);
            break;
        }
    f->line = line;
    if (line && text) line_text(text, line, f->text, sizeof f->text);
    return -1;
}

long long lab_config_lab_number(const char *key, long long otherwise) {
    char path[1100], *text, *end;
    nmzc_conf_line read;
    long long value = otherwise;
    int kind;
    lab_config_path(path, sizeof path);
    text = SDL_LoadFile(path, NULL);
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

void lab_config_path(char *out, size_t n) {
    lab_reader *r = lab_reader_open(NULL);
    if (r) nmzc_client_config_path(lab_reader_ctx(r), out, n);
    else snprintf(out, n, "client.conf");
    lab_reader_close(r);
}

int lab_config_read_text(const char *path, const char *text, const char *profile, lab_config *c, lab_message *m) {
    lab_reader *r = lab_reader_open(path);
    nmzc_profile p;
    char message[1200];
    int line = 0, failed;
    memset(c, 0, sizeof *c);
    if (!r) return lab_fail(m, "out of memory");
    failed = nmzc_profile_read_text(lab_reader_ctx(r), path, text, profile, &p, message, sizeof message, &line);
    lab_reader_close(r);
    take(c, &p);
    if (failed && profile && *profile) snprintf(c->profile, sizeof c->profile, "%s", profile);
    else if (failed) { /* the default one's name, for the words */
        nmzc_conf_line l;
        memset(&l, 0, sizeof l);
        l.text = text ? text : "";
        while (nmzc_conf_line_next(&l) > NMZC_CONF_END)
            if (l.key && !l.section[0] && !strcmp(l.key, "default")) snprintf(c->profile, sizeof c->profile, "%s", l.value);
        nmzc_conf_line_free(&l); /* (it may stop at a broken line) */
    }
    memset(&p, 0, sizeof p); /* (a password) */
    return failed ? blame(m, path, text, c->profile, message, line) : 0;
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

/* ----------------------------------------------------------- loosely */

/* a key with a mistake is as one that is not there (a port: 0) */
static void set_loosely(lab_config *c, const char *key, const char *value) {
    long port;
    if (!strcmp(key, "mode")) {
        if (!strcmp(value, "local") || !strcmp(value, "remote")) c->local = !strcmp(value, "local");
    } else if (!strcmp(key, "host")) {
        if (nmzp_parse_hostport(value, c->host, sizeof c->host, &c->port)) c->host[0] = '\0';
        else c->local = 0;
    } else if (!strcmp(key, "port")) {
        port = atol(value);
        c->port = port >= 1 && port <= 65535 ? (int)port : 0;
    } else {
#define TEXT(name)                                                       \
    if (!strcmp(key, #name)) snprintf(c->name, sizeof c->name, "%s", value)
        TEXT(token);
        TEXT(user);
        TEXT(password);
        TEXT(password_env);
        TEXT(password_command);
        TEXT(project);
        TEXT(save);
        TEXT(cpu_kernels);
        TEXT(gpu_driver);
        TEXT(cudnn_path);
        TEXT(compress);
        TEXT(compress_level);
#undef TEXT
    }
}

int lab_config_read_loosely(const char *path, const char *text, const char *profile, lab_config *c, lab_message *m) {
    nmzc_conf_line l;
    int kind, found = 0;
    memset(c, 0, sizeof *c);
    c->local = 1;
    c->port = NMZP_DEFAULT_PORT;
    snprintf(c->profile, sizeof c->profile, "%s", profile);
    memset(&l, 0, sizeof l);
    l.text = text ? text : "";
    while ((kind = nmzc_conf_line_next(&l)) != NMZC_CONF_END) {
        if (kind == NMZC_CONF_BROKEN) {
            char message[1200];
            snprintf(message, sizeof message, "%s:%d: %s", path, l.number, l.problem);
            nmzc_conf_line_free(&l);
            return blame(m, path, text, profile, message, l.number);
        }
        if (kind != NMZC_CONF_KEY || strcmp(l.section, profile)) continue;
        found++;
        set_loosely(c, l.key, l.value);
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
    char ignored[64];
    lab_fault fault;
    lab_message m = {ignored, sizeof ignored, &fault};
    lab_config c;
    if (!more) return -1;
    *list = more;
    p = &more[(*n)++];
    memset(p, 0, sizeof *p);
    snprintf(p->name, sizeof p->name, "%s", name);
    if (lab_config_read_text(path, text, name, &c, &m)) { /* (what is wrong elsewhere leaves its host as it is) */
        if (fault.line) return 0;
        lab_config_read_loosely(path, text, name, &c, &m);
    }
    p->local = c.local;
    snprintf(p->host, sizeof p->host, "%s", c.local ? LAB_THIS_COMPUTER : c.host);
    return 0;
}

size_t lab_config_profiles(const char *path, lab_profile **out) {
    char *text = SDL_LoadFile(path, NULL), first[64] = "";
    nmzc_conf_line l;
    size_t n = 0;
    int kind, more = 0;
    *out = NULL;
    memset(&l, 0, sizeof l);
    l.text = text ? text : "";
    while (!more && (kind = nmzc_conf_line_next(&l)) != NMZC_CONF_END) {
        if (kind == NMZC_CONF_BROKEN) more = 1;
        else if (kind == NMZC_CONF_KEY && !l.section[0] && !strcmp(l.key, "default"))
            snprintf(first, sizeof first, "%s", l.value);
        else if (kind == NMZC_CONF_KEY && !has_profile(*out, n, l.section) && l.section[0])
            more = add_profile(out, &n, l.section, path, text);
    }
    nmzc_conf_line_free(&l); /* (it may stop before the end) */
    if (!more && !has_profile(*out, n, first) && !has_profile(*out, n, LAB_LOCAL_PROFILE))
        more = add_profile(out, &n, LAB_LOCAL_PROFILE, path, "");
    SDL_free(text);
    if (!more) return n;
    free(*out);
    *out = NULL;
    return 0;
}

/* ----------------------------------------------------------- the password */

int lab_config_password(lab_config *c, char *err, size_t errn) {
    lab_reader *r = lab_reader_open(NULL);
    nmzc_profile p;
    int rc;
    if (!r) {
        snprintf(err, errn, "out of memory");
        return -1;
    }
    give(c, &p);
    rc = nmzc_profile_password(lab_reader_ctx(r), &p, err, errn);
    lab_reader_close(r);
    snprintf(c->password, sizeof c->password, "%s", p.password);
    memset(&p, 0, sizeof p);
    return rc;
}
