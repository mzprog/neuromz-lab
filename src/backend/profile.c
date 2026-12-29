/* profile.c — changes a profile in the client configuration. The file is the user's: only the values that changed are
 * replaced, in their lines; comments, the order, other keys and the kind of line ending stay. After each value the text
 * is read again as a profile is read, so what cannot be kept in the file is found before the file is written. */
#include "profile.h"

#include "platform.h"
#include "state.h"

#include <nmzp.h>

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the file's text, while it is changed */
typedef struct edit {
    const char *path;
    char *text;
    const char *eol;
    lab_message *m;
} edit;

/* ----------------------------------------------------------- the text */

/* Put `with` in the place of n bytes. */
static int replace(edit *e, size_t at, size_t n, const char *with) {
    size_t rest = strlen(e->text + at + n) + 1, length = strlen(with);
    char *text = SDL_malloc(at + length + rest);
    if (!text) return lab_fail(e->m, "out of memory");
    memcpy(text, e->text, at);
    memcpy(text + at, with, length);
    memcpy(text + at + length, e->text + at + n, rest);
    SDL_free(e->text);
    e->text = text;
    return 0;
}

/* Put a line after the one that ends before `at`; the text's last line may have no end. */
static int insert_line(edit *e, size_t at, const char *line) {
    char all[1200];
    snprintf(all, sizeof all, "%s%s%s", at && e->text[at - 1] != '\n' ? e->eol : "", line, e->eol);
    return replace(e, at, 0, all);
}

/* The next line that is a [profile]'s header (key NULL) or a key in its section. 1 = there is one; 0; -1. */
static int find(lab_conffile *f, const char *profile, const char *key, lab_message *m) {
    lab_conf_item item;
    while ((item = lab_conf_next(f, m)) > 0) {
        if (strcmp(f->section, profile)) continue;
        if (key ? item == LAB_CONF_KEY && !strcmp(f->key, key) : item == LAB_CONF_SECTION) return 1;
    }
    return (int)item;
}

/* the same for the one after n others, from the text's beginning */
static int find_after(const edit *e, lab_conffile *f, const char *profile, const char *key, size_t n) {
    int found;
    lab_conf_begin(f, e->path, e->text);
    do found = find(f, profile, key, e->m);
    while (found > 0 && n--);
    return found;
}

/* Give the value to every line of the key, or take the lines out for "". */
static int set_lines(edit *e, const char *profile, const char *key, const char *value) {
    lab_conffile f = {0};
    size_t done = 0;
    int found;
    while ((found = find_after(e, &f, profile, key, done)) > 0) {
        if (*value) done++;
        if (*value ? replace(e, f.at + (size_t)(f.value - f.line), strlen(f.value), value)
                   : replace(e, f.at, f.next - f.at, "")) {
            lab_conf_end(&f);
            return -1;
        }
    }
    lab_conf_end(&f);
    return found;
}

/* a new line at the end of the profile's section */
static int add_line(edit *e, const char *profile, const char *key, const char *value) {
    lab_conffile f = {0};
    lab_conf_item item;
    size_t at = 0;
    char line[1100];
    lab_conf_begin(&f, e->path, e->text);
    while ((item = lab_conf_next(&f, e->m)) > 0)
        if (!strcmp(f.section, profile)) at = f.next;
    lab_conf_end(&f);
    if (item) return -1;
    snprintf(line, sizeof line, "%s = %s", key, value);
    return insert_line(e, at, line);
}

/* ---------------------------------------------------------- the values */

/* the text of a key's value */
static void value_of(const lab_config *c, const char *key, char *out, size_t n) {
    if (!strcmp(key, "host")) snprintf(out, n, strchr(c->host, ':') ? "[%s]" : "%s", c->host);
    else if (!strcmp(key, "port")) snprintf(out, n, "%d", c->port);
    else if (!strcmp(key, "mode")) snprintf(out, n, "%s", c->local ? "local" : "remote");
    else if (!strcmp(key, "token")) snprintf(out, n, "%s", c->token);
    else if (!strcmp(key, "user")) snprintf(out, n, "%s", c->user);
    else snprintf(out, n, "%s", c->password);
}

/* 1 = the text says the same as `want` for this key */
static int says(const edit *e, const lab_config *want, const char *key) {
    lab_config is;
    char a[520], b[520];
    if (lab_config_read_loosely(e->path, e->text, want->profile, &is, e->m) < 0) return -1;
    value_of(&is, key, a, sizeof a);
    value_of(want, key, b, sizeof b);
    return !strcmp(a, b);
}

/* Make the text say it: in the lines there are, or in a new one when there is none, or when a line after them has the
 * last word (a host says the port and the mode too). */
static int put(edit *e, const lab_config *want, const char *key) {
    char value[520], host[300];
    int so = says(e, want, key);
    if (so) return so < 0 ? -1 : 0;
    value_of(want, key, value, sizeof value);
    value_of(want, "host", host, sizeof host);
    if (!strcmp(key, "port") && set_lines(e, want->profile, "host", host)) return -1; /* (it may be HOST:PORT) */
    if (set_lines(e, want->profile, key, value)) return -1;
    so = says(e, want, key);
    if (!so && *value) {
        if (add_line(e, want->profile, key, value)) return -1;
        so = says(e, want, key);
    }
    if (so) return so < 0 ? -1 : 0;
    return lab_fail(e->m, "this %s cannot be kept in client.conf: a value there has no \" #\" in it, and no space at "
                          "its ends", key);
}

static int has_control_character(const char *s) {
    for (; *s; s++)
        if ((unsigned char)*s < ' ') return 1;
    return 0;
}

/* The program takes any name, but the file and client.state must have room for it as it is. */
static int check_name(const char *name, lab_message *m) {
    size_t n = strlen(name);
    if (n && name[0] != ' ' && name[n - 1] != ' ' && !strpbrk(name, "]=") && !strstr(name, " #") &&
        !has_control_character(name))
        return 0;
    return lab_fail(m, "a profile has a name, with no \"]\", \"=\" or \" #\" in it, and no space at its ends");
}

static void copy(char *out, size_t n, const char *was, const char *now) {
    if (strcmp(was, now)) snprintf(out, n, "%s", now);
}

/* Take what changed from was to now into c, if it can be. */
static int take_changes(lab_config *c, const lab_profile_values *was, const lab_profile_values *now, lab_message *m) {
    if (has_control_character(now->host) || has_control_character(now->token) || has_control_character(now->password))
        return lab_fail(m, "a value is one line of text");
    if ((!now->name[0] || strcmp(was->name, now->name)) && check_name(now->name, m)) return -1;
    if (strcmp(was->port, now->port)) {
        long port = now->port[0] ? atol(now->port) : NMZP_DEFAULT_PORT;
        if (port < 1 || port > 65535) return lab_fail(m, "port is 1..65535");
        c->port = (int)port;
    }
    c->local = was->local == now->local ? c->local : now->local;
    if (strcmp(was->host, now->host)) {
        const char *colon = strrchr(now->host, ':');
        int port = 0;
        if (!now->host[0]) c->host[0] = '\0';
        else if (nmzp_parse_hostport(now->host, c->host, sizeof c->host, &port))
            return lab_fail(m, "host is HOST or HOST:PORT, not a URL (the server does not speak HTTP)");
        if (colon && !strchr(colon, ']')) c->port = port; /* (not a colon of an address in [ ]) */
    }
    if (!c->local && !c->host[0]) return lab_fail(m, "the profile has no host");
    copy(c->token, sizeof c->token, was->token, now->token);
    copy(c->user, sizeof c->user, was->user, now->user);
    copy(c->password, sizeof c->password, was->password, now->password);
    if (c->user[0] && !nmzp_name_valid(c->user)) return lab_fail(m, "user is a name (A-Z a-z 0-9 . _ -)");
    return 0;
}

/* -------------------------------------------------------- the profile */

/* 1 = the text has a section of this name; 0; -1 */
static int has_section(const edit *e, const char *profile) {
    lab_conffile f = {0};
    int found = *profile ? find_after(e, &f, profile, NULL, 0) : 0;
    lab_conf_end(&f);
    return found;
}

/* the same name in `default`, if it is there */
static int rename_default(edit *e, const char *was, const char *now) {
    lab_conffile f = {0};
    size_t n;
    int found;
    for (n = 0; (found = find_after(e, &f, "", "default", n)) > 0; n++)
        if (!strcmp(f.value, was) && replace(e, f.at + (size_t)(f.value - f.line), strlen(was), now)) {
            found = -1;
            break;
        }
    lab_conf_end(&f);
    return found;
}

/* another name for a section, in all its parts */
static int rename_section(edit *e, const char *was, const char *now) {
    lab_conffile f = {0};
    int found;
    while ((found = find_after(e, &f, was, NULL, 0)) > 0)
        if (replace(e, f.at + (size_t)(f.value - f.line), strlen(was), now)) {
            found = -1;
            break;
        }
    lab_conf_end(&f);
    return found;
}

/* (a section without a key is no profile: one for this computer says so) */
static int add_section(edit *e, const char *profile, int local) {
    char header[80];
    if (e->text[0] && insert_line(e, strlen(e->text), "")) return -1;
    snprintf(header, sizeof header, "[%s]", profile);
    if (insert_line(e, strlen(e->text), header)) return -1;
    return local ? add_line(e, profile, "mode", "local") : 0;
}

/* 1 = it is the one that `default` names, by its last line; 0; -1 */
static int is_default(const edit *e, const char *profile) {
    lab_conffile f = {0};
    int found, is = 0;
    lab_conf_begin(&f, e->path, e->text);
    while ((found = find(&f, "", "default", e->m)) > 0) is = !strcmp(f.value, profile);
    lab_conf_end(&f);
    return found ? found : is;
}

/* Where the section ends whose header f has read: after its last key, with the comments right under that. But comments
 * right above the next header are about what follows. */
static size_t end_of_section(lab_conffile *f) {
    size_t keys = f->next, end = f->next;
    int under = 1; /* nothing but comments since the last key */
    const char *s;
    while ((s = lab_conf_line(f)) != NULL && *s != '[') {
        if (!*s) under = 0;
        else if (*s != '#' && *s != ';') keys = end = f->next, under = 1;
        else if (under) end = f->next;
    }
    return s && under ? keys : end;
}

/* the end of the last line before `at` that is not empty */
static size_t before_empty_lines(const char *text, size_t at) {
    while (at && strchr(" \t\r\n", text[at - 1])) at--;
    return at ? at + strcspn(text + at, "\n") + 1 : 0;
}

/* Take a section out, in all its parts, with the empty lines above them. */
static int remove_section(edit *e, const char *profile) {
    lab_conffile f = {0};
    int found;
    while ((found = find_after(e, &f, profile, NULL, 0)) > 0) {
        size_t at = before_empty_lines(e->text, f.at);
        if (replace(e, at, end_of_section(&f) - at, "")) {
            found = -1;
            break;
        }
    }
    lab_conf_end(&f);
    return found;
}

static int change(edit *e, const lab_profile_values *was, const lab_profile_values *now) {
    static const char *const keys[] = {"host", "port", "mode", "token", "user", "password"}; /* (a new one's order) */
    static const lab_profile_values nothing = {.local = 1};
    lab_config want;
    size_t i;
    int there = has_section(e, was->name), taken = strcmp(was->name, now->name) ? has_section(e, now->name) : 0;
    if (there < 0 || taken < 0) return -1;
    if (taken) return lab_fail(e->m, "there is a profile %s already", now->name);
    if (lab_config_read_loosely(e->path, e->text, there ? was->name : "", &want, e->m) < 0) return -1;
    if (take_changes(&want, there ? was : &nothing, now, e->m)) return -1;
    if (was->name[0] && strcmp(was->name, now->name) &&
        (rename_default(e, was->name, now->name) || rename_section(e, was->name, now->name)))
        return -1;
    if (!there && add_section(e, now->name, now->local)) return -1;
    snprintf(want.profile, sizeof want.profile, "%s", now->name);
    /* (a new host alone would say it too, and leave a line that says the contrary) */
    if (was->local != now->local && set_lines(e, now->name, "mode", now->local ? "local" : "remote")) return -1;
    for (i = 0; i < sizeof keys / sizeof keys[0]; i++)
        if (put(e, &want, keys[i])) return -1;
    return 0;
}

/* the file's text, to free; "" when there is no file; NULL: it cannot be read */
static char *load(const char *path, lab_message *m) {
    size_t n = 0; /* (SDL's messages have the path in them) */
    char *text = SDL_LoadFile(path, &n);
    if (text && strlen(text) == n) return text;
    if (!text && !SDL_GetPathInfo(path, NULL)) return SDL_strdup("");
    lab_fail(m, "client.conf cannot be read%s", text ? ": it is not a text" : "");
    SDL_free(text);
    return NULL;
}

static edit begin(const char *path, char *text, lab_message *m) {
    edit e = {path, text, strstr(text, "\r\n") ? "\r\n" : "\n", m};
    return e;
}

/* the text of the file at path with the changes, to free; NULL: it cannot be */
static char *changed(const char *path, const lab_profile_values *was, const lab_profile_values *now, lab_message *m) {
    char *text = load(path, m);
    edit e;
    if (!text) return NULL;
    e = begin(path, text, m);
    if (!change(&e, was, now)) return e.text;
    SDL_free(e.text);
    return NULL;
}

/* the same without the profile */
static char *without(const char *path, const char *profile, lab_message *m) {
    char *text = load(path, m);
    edit e;
    int is;
    if (!text) return NULL;
    e = begin(path, text, m);
    is = is_default(&e, profile);
    if (is >= 0 && (!is || !set_lines(&e, "", "default", "")) && !remove_section(&e, profile)) return e.text;
    SDL_free(e.text);
    return NULL;
}

/* Write the text (which is freed), and give what is remembered for the profile `was` to `now`: both, or neither. */
static int keep(const char *path, char *text, const char *was, const char *now, lab_message *m) {
    char *before = text ? load(path, m) : NULL;
    int failed = !before;
    if (before && lab_platform_replace_file(path, text, 0))
        failed = lab_fail(m, "client.conf cannot be written: %s", SDL_GetError());
    if (!failed && *was && strcmp(was, now) && lab_state_move(path, was, now, m)) {
        failed = 1;
        lab_platform_replace_file(path, before, 0);
    }
    SDL_free(before);
    SDL_free(text);
    return failed ? -1 : 0;
}

/* What failed is said in words, if it is a fault of the file. Returns failed. */
static int in_words(int failed, const lab_message *m) {
    if (failed && m->fault->why[0]) snprintf(m->text, m->size, "%s", m->fault->why);
    return failed;
}

int lab_profile_fault(const char *name, lab_fault *fault) {
    char path[1024], ignored[64], *text;
    lab_message m = {ignored, sizeof ignored, fault};
    lab_config c;
    int failed;
    memset(fault, 0, sizeof *fault);
    lab_config_path(path, sizeof path);
    text = SDL_LoadFile(path, NULL);
    if (*name) failed = lab_config_read_text(path, text, name, &c, &m);
    else failed = lab_config_read_loosely(path, text ? text : "", name, &c, &m) < 0;
    SDL_free(text);
    return failed != 0;
}

/* the text of the file at path with another line in the place of the faulty one, to free; NULL: it cannot be */
static char *corrected(const char *path, const char *name, const lab_fault *fault, const char *line, lab_message *m) {
    char *text = load(path, m), ignored[64];
    lab_fault now = {0};
    lab_message then = {ignored, sizeof ignored, &now};
    lab_config c;
    lab_conffile f = {0};
    edit e;
    size_t n;
    if (!text) return NULL;
    e = begin(path, text, m);
    lab_conf_begin(&f, path, e.text);
    while (f.number < fault->line && lab_conf_line(&f)) {
    }
    n = lab_conf_length(&f);
    lab_conf_end(&f); /* (f's numbers are kept) */
    if (f.number != fault->line || strlen(fault->text) != n || strncmp(e.text + f.at, fault->text, n)) {
        lab_fail(m, "client.conf has changed meanwhile: open this profile again");
    } else if (has_control_character(line)) {
        lab_fail(m, "a value is one line of text");
    } else if (!*line && fault->text[strspn(fault->text, " \t")] == '[') {
        lab_fail(m, "This line begins a profile: without it, what is under it would go to the profile above");
    } else if (!replace(&e, f.at, *line ? n : f.next - f.at, line)) {
        if (!*line || !lab_config_read_text(path, e.text, name, &c, &then) || now.line != fault->line) return e.text;
        lab_fail(m, "%s", now.why); /* (it is still the one) */
    }
    SDL_free(e.text);
    return NULL;
}

int lab_profile_correct(const char *name, const lab_fault *fault, const char *line, char *err, size_t errn) {
    lab_message m = {err, errn, NULL};
    char path[1024];
    lab_config_path(path, sizeof path);
    return keep(path, corrected(path, name, fault, line, &m), "", "", &m);
}

int lab_profile_read(const char *name, lab_profile_values *v, char *err, size_t errn) {
    lab_fault fault = {0};
    lab_message m = {err, errn, &fault};
    char path[1024], *text;
    lab_config c;
    int found;
    memset(v, 0, sizeof *v);
    lab_config_path(path, sizeof path);
    if (!(text = load(path, &m))) return -1;
    found = lab_config_read_loosely(path, text, name, &c, &m);
    SDL_free(text);
    if (in_words(found < 0, &m)) return -1;
    snprintf(v->name, sizeof v->name, "%s", name);
    v->local = c.local;
    value_of(&c, "host", v->host, sizeof v->host);
    if (c.port) value_of(&c, "port", v->port, sizeof v->port);
    snprintf(v->token, sizeof v->token, "%s", c.token);
    snprintf(v->user, sizeof v->user, "%s", c.user);
    snprintf(v->password, sizeof v->password, "%s", c.password);
    v->has_source = c.password_command[0] || c.password_env[0];
    return 0;
}

int lab_profile_save(const lab_profile_values *was, const lab_profile_values *now, char *err, size_t errn) {
    lab_fault fault = {0};
    lab_message m = {err, errn, &fault};
    char path[1024];
    lab_config_path(path, sizeof path);
    return in_words(keep(path, changed(path, was, now, &m), was->name, now->name, &m), &m);
}

int lab_profile_delete(const char *name, char *err, size_t errn) {
    lab_fault fault = {0};
    lab_message m = {err, errn, &fault};
    char path[1024];
    if (!strcmp(name, LAB_LOCAL_PROFILE)) return lab_fail(&m, "the profile %s is always there", name);
    lab_config_path(path, sizeof path);
    return in_words(keep(path, without(path, name, &m), name, "", &m), &m);
}

int lab_profile_config(const lab_profile_values *was, const lab_profile_values *now, lab_config *c, char *err,
                       size_t errn) {
    lab_fault fault = {0};
    lab_message m = {err, errn, &fault};
    char path[1024], *text;
    int failed;
    lab_config_path(path, sizeof path);
    text = changed(path, was, now, &m);
    failed = !text || lab_config_read_text(path, text, now->name, c, &m);
    SDL_free(text);
    return in_words(failed ? -1 : 0, &m);
}
