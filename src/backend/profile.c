/* profile.c — changes a profile in the client configuration. The file is the user's: only the values that changed are
 * replaced, in their lines; comments, the order, other keys and the kind of line ending stay. After each value the text
 * is read again as a profile is read, so what cannot be kept in the file is found before the file is written. */
#include "profile.h"

#include "platform.h"
#include "server.h"
#include "state.h"
#include "text.h"

#include <nmzp.h>

#include <SDL3/SDL.h>

#include <stdint.h>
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
    char *all = NULL; /* (whole: round 5c cut it at 1199 bytes) */
    int failed = lab_say(&all, "%s%s%s", at && e->text[at - 1] != '\n' ? e->eol : "", line, e->eol)
                     ? lab_fail(e->m, "out of memory")
                     : replace(e, at, 0, all);
    lab_wipe_free(all); /* (it may have a token in it) */
    return failed;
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
    char *line = NULL; /* (whole: round 5c cut it at 1099 bytes) */
    int failed;
    lab_conf_begin(&f, e->path, e->text);
    while ((item = lab_conf_next(&f, e->m)) > 0)
        if (!strcmp(f.section, profile)) at = f.next;
    lab_conf_end(&f);
    if (item) return -1;
    failed = lab_say(&line, "%s = %s", key, value) ? lab_fail(e->m, "out of memory") : insert_line(e, at, line);
    lab_wipe_free(line);
    return failed;
}

/* ---------------------------------------------------------- the values */

/* the text of a key's value, whole, to free (with lab_wipe_free: it may be a password); NULL: no memory */
static char *value_of(const lab_config *c, const char *key) {
    char *out = NULL;
    if (!strcmp(key, "host")) lab_say(&out, strchr(c->host, ':') ? "[%s]" : "%s", c->host);
    else if (!strcmp(key, "port")) lab_say(&out, "%d", c->port);
    else if (!strcmp(key, "mode")) lab_say(&out, "%s", c->local ? "local" : "remote");
    else if (!strcmp(key, "token")) lab_say(&out, "%s", lab_or_none(c->token));
    else if (!strcmp(key, "user")) lab_say(&out, "%s", lab_or_none(c->user));
    else lab_say(&out, "%s", lab_or_none(c->password));
    return out;
}

/* 1 = the text says the same as `want` for this key; 0; -1 */
static int says(const edit *e, const lab_config *want, const char *key) {
    lab_config is = {0};
    char *a, *b;
    int same;
    if (lab_config_read_loosely(e->path, e->text, lab_or_none(want->profile), &is, e->m) < 0) {
        lab_config_free(&is);
        return -1;
    }
    a = value_of(&is, key);
    b = value_of(want, key);
    same = a && b ? !strcmp(a, b) : lab_fail(e->m, "out of memory");
    lab_wipe_free(a);
    lab_wipe_free(b);
    lab_config_free(&is);
    return same;
}

/* Make the text say it: in the lines there are, or in a new one when there is none, or when a line after them has the
 * last word (a host says the port and the mode too). (Each value whole: round 5c cut one at 519 bytes.) */
static int put(edit *e, const lab_config *want, const char *key) {
    const char *profile = lab_or_none(want->profile);
    char *value = NULL, *host = NULL;
    int so = says(e, want, key), failed = -1;
    if (so) return so < 0 ? -1 : 0;
    value = value_of(want, key);
    host = value_of(want, "host");
    if (!value || !host) {
        lab_fail(e->m, "out of memory");
    } else if ((strcmp(key, "port") || !set_lines(e, profile, "host", host)) && /* (it may be HOST:PORT) */
               !set_lines(e, profile, key, value)) {
        so = says(e, want, key);
        if (!so && *value && !add_line(e, profile, key, value)) so = says(e, want, key);
        if (so) failed = so < 0 ? -1 : 0;
        else lab_fail(e->m, "this %s cannot be kept in client.conf: a value there has no \" #\" in it, and no space at "
                            "its ends", key);
    }
    lab_wipe_free(value);
    lab_wipe_free(host);
    return failed;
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

/* *out: now, if it is not was; -1 = no memory */
static int copy(lab_message *m, char **out, const char *was, const char *now) {
    if (!strcmp(lab_or_none(was), lab_or_none(now))) return 0;
    return lab_config_set(out, now) ? lab_fail(m, "out of memory") : 0;
}

/* Take what changed from was to now into c, if it can be. */
static int take_changes(lab_config *c, const lab_profile_values *was, const lab_profile_values *now, lab_message *m) {
    const char *name = lab_or_none(now->name);
    if (has_control_character(now->host) || has_control_character(lab_or_none(now->token)) ||
        has_control_character(lab_or_none(now->password)))
        return lab_fail(m, "a value is one line of text");
    if ((!name[0] || strcmp(lab_or_none(was->name), name)) && check_name(name, m)) return -1;
    if (strcmp(was->port, now->port)) {
        int64_t port = now->port[0] ? strtoll(now->port, NULL, 10) : NMZP_DEFAULT_PORT; /* (as atol did; 64 bits) */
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
    if (copy(m, &c->token, was->token, now->token) || copy(m, &c->user, was->user, now->user) ||
        copy(m, &c->password, was->password, now->password))
        return -1;
    if (lab_or_none(c->user)[0] && !nmzp_name_valid(c->user)) return lab_fail(m, "user is a name (A-Z a-z 0-9 . _ -)");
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
    char *header = NULL; /* (whole: round 5c cut it at 79 bytes) */
    int failed;
    if (e->text[0] && insert_line(e, strlen(e->text), "")) return -1;
    failed = lab_say(&header, "[%s]", profile) ? lab_fail(e->m, "out of memory") : insert_line(e, strlen(e->text), header);
    free(header);
    if (failed) return -1;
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
    const char *was_name = lab_or_none(was->name), *now_name = lab_or_none(now->name);
    lab_config want = {0};
    size_t i;
    int there = has_section(e, was_name), taken = strcmp(was_name, now_name) ? has_section(e, now_name) : 0;
    int failed = -1;
    if (there < 0 || taken < 0) return -1;
    if (taken) return lab_fail(e->m, "there is a profile %s already", now_name);
    if (lab_config_read_loosely(e->path, e->text, there ? was_name : "", &want, e->m) >= 0 &&
        !take_changes(&want, there ? was : &nothing, now, e->m) &&
        !(was_name[0] && strcmp(was_name, now_name) &&
          (rename_default(e, was_name, now_name) || rename_section(e, was_name, now_name))) &&
        !(!there && add_section(e, now_name, now->local))) {
        if (lab_config_set(&want.profile, now_name)) lab_fail(e->m, "out of memory");
        /* (a new host alone would say it too, and leave a line that says the contrary) */
        else if (!(was->local != now->local && set_lines(e, now_name, "mode", now->local ? "local" : "remote"))) {
            for (i = 0; i < sizeof keys / sizeof keys[0] && !put(e, &want, keys[i]); i++) {
            }
            if (i == sizeof keys / sizeof keys[0]) failed = 0;
        }
    }
    lab_config_free(&want);
    return failed;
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

/* What failed is said in words, if it is a fault of the file; the fault's texts are freed. Returns failed. */
static int in_words(int failed, lab_message *m) {
    if (failed && lab_or_none(m->fault->why)[0]) lab_say(&m->text, "%s", m->fault->why); /* (whole) */
    lab_fault_free(m->fault);
    return failed;
}

int lab_profile_fault(const char *name, lab_fault *fault) {
    char *path = lab_config_path(), *text;
    lab_message m = {NULL, fault};
    lab_config c = {0};
    int failed;
    lab_fault_free(fault);
    if (!path) return lab_blame(&m, NULL, "Out of memory") != 0;
    text = SDL_LoadFile(path, NULL);
    if (*name) failed = lab_config_read_text(path, text, name, &c, &m);
    else failed = lab_config_read_loosely(path, text ? text : "", name, &c, &m) < 0;
    SDL_free(text);
    lab_config_free(&c);
    free(path);
    return lab_message_give(&m, NULL, failed != 0); /* (only the fault is wanted) */
}

/* the text of the file at path with another line in the place of the faulty one, to free; NULL: it cannot be */
static char *corrected(const char *path, const char *name, const lab_fault *fault, const char *line, lab_message *m) {
    char *text = load(path, m);
    const char *was = lab_or_none(fault->text);
    lab_fault now = {0};
    lab_message then = {NULL, &now}; /* (only its fault is wanted: its text is freed) */
    lab_config c = {0};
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
    if (f.number != fault->line || strlen(was) != n || strncmp(e.text + f.at, was, n)) {
        lab_fail(m, "client.conf has changed meanwhile: open this profile again");
    } else if (has_control_character(line)) {
        lab_fail(m, "a value is one line of text");
    } else if (!*line && was[strspn(was, " \t")] == '[') {
        lab_fail(m, "This line begins a profile: without it, what is under it would go to the profile above");
    } else if (!replace(&e, f.at, *line ? n : f.next - f.at, line)) {
        int still = *line && lab_config_read_text(path, e.text, name, &c, &then) && now.line == fault->line;
        lab_config_free(&c);
        lab_message_give(&then, NULL, 0);
        if (!still) {
            lab_fault_free(&now);
            return e.text;
        }
        lab_fail(m, "%s", lab_or_none(now.why)); /* (it is still the one) */
    }
    lab_fault_free(&now);
    SDL_free(e.text);
    return NULL;
}

int lab_profile_correct(const char *name, const lab_fault *fault, const char *line, char **err) {
    lab_message m = {NULL, NULL};
    char *path = lab_config_path();
    int failed = path ? keep(path, corrected(path, name, fault, line, &m), "", "", &m) : lab_fail(&m, "out of memory");
    free(path);
    return lab_message_give(&m, err, failed);
}

void lab_profile_values_free(lab_profile_values *v) {
    free(v->name);
    lab_wipe_free(v->token);
    free(v->user);
    lab_wipe_free(v->password);
    memset(v, 0, sizeof *v);
}

int lab_profile_values_copy(lab_profile_values *to, const lab_profile_values *from) {
    *to = *from;
    to->name = to->token = to->user = to->password = NULL;
    if (lab_copy_text(&to->name, from->name) && lab_copy_text(&to->token, from->token) &&
        lab_copy_text(&to->user, from->user) && lab_copy_text(&to->password, from->password))
        return 0;
    lab_profile_values_free(to);
    return -1;
}

int lab_profile_values_same(const lab_profile_values *a, const lab_profile_values *b) {
    return a->local == b->local && a->has_source == b->has_source && !strcmp(a->host, b->host) &&
           !strcmp(a->port, b->port) && !strcmp(lab_or_none(a->name), lab_or_none(b->name)) &&
           !strcmp(lab_or_none(a->token), lab_or_none(b->token)) && !strcmp(lab_or_none(a->user), lab_or_none(b->user)) &&
           !strcmp(lab_or_none(a->password), lab_or_none(b->password));
}

static int read_values(const char *name, lab_profile_values *v, lab_message *m) {
    char *path = lab_config_path(), *text, *host = NULL, *port = NULL;
    lab_config c = {0};
    int found;
    lab_profile_values_free(v);
    if (!path) return lab_fail(m, "out of memory");
    text = load(path, m);
    found = text ? lab_config_read_loosely(path, text, name, &c, m) : -1;
    SDL_free(text);
    free(path);
    if (in_words(found < 0, m)) {
        lab_config_free(&c);
        return -1;
    }
    v->local = c.local;
    host = value_of(&c, "host");
    port = c.port ? value_of(&c, "port") : NULL;
    snprintf(v->host, sizeof v->host, "%s", lab_or_none(host)); /* (c's host fits: a DNS name, in [ ]) */
    snprintf(v->port, sizeof v->port, "%s", lab_or_none(port)); /* (1..65535) */
    free(host);
    free(port);
    v->has_source = lab_or_none(c.password_command)[0] || lab_or_none(c.password_env)[0];
    found = !lab_copy_text(&v->name, name) || !lab_copy_text(&v->token, lab_or_none(c.token)) ||
            !lab_copy_text(&v->user, lab_or_none(c.user)) || !lab_copy_text(&v->password, lab_or_none(c.password));
    lab_config_free(&c);
    if (!found) return 0;
    lab_profile_values_free(v);
    return lab_fail(m, "out of memory");
}

int lab_profile_read(const char *name, lab_profile_values *v, char **err) {
    lab_fault fault = {0};
    lab_message m = {NULL, &fault};
    int failed = read_values(name, v, &m);
    lab_fault_free(&fault);
    return lab_message_give(&m, err, failed);
}

int lab_profile_save(const lab_profile_values *was, const lab_profile_values *now, char **err) {
    lab_fault fault = {0};
    lab_message m = {NULL, &fault};
    char *path = lab_config_path();
    int failed = path ? keep(path, changed(path, was, now, &m), lab_or_none(was->name), lab_or_none(now->name), &m)
                      : lab_fail(&m, "out of memory");
    free(path);
    return lab_message_give(&m, err, in_words(failed, &m));
}

int lab_profile_delete(const char *name, char **err) {
    lab_fault fault = {0};
    lab_message m = {NULL, &fault};
    char *path;
    int failed;
    if (!strcmp(name, LAB_LOCAL_PROFILE)) return lab_message_give(&m, err, lab_fail(&m, "the profile %s is always there", name));
    path = lab_config_path();
    failed = path ? keep(path, without(path, name, &m), name, "", &m) : lab_fail(&m, "out of memory");
    free(path);
    return lab_message_give(&m, err, in_words(failed, &m));
}

int lab_profile_config(const lab_profile_values *was, const lab_profile_values *now, lab_config *c, char **err) {
    lab_fault fault = {0};
    lab_message m = {NULL, &fault};
    char *path = lab_config_path(), *text;
    int failed;
    if (!path) {
        lab_config_free(c);
        return lab_message_give(&m, err, lab_fail(&m, "out of memory"));
    }
    text = changed(path, was, now, &m);
    failed = !text || lab_config_read_text(path, text, lab_or_none(now->name), c, &m);
    SDL_free(text);
    free(path);
    return lab_message_give(&m, err, in_words(failed ? -1 : 0, &m));
}
