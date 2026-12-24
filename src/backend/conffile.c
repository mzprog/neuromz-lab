/* conffile.c — the format of the client configuration, as the neuromz program reads it (neuromz-cli,
 * src/remote_config.c), down to its messages. */
#include "conffile.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

int lab_fail(lab_message *m, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(m->text, m->size, fmt, ap);
    va_end(ap);
    return -1;
}

int lab_fail_at(lab_message *m, const lab_conffile *f, const char *what) {
    return lab_fail(m, "%s:%d: %s", f->path, f->number, what);
}

size_t lab_conf_length(const lab_conffile *f) {
    size_t n = f->next - f->at;
    while (n && strchr("\r\n", f->text[f->at + n - 1])) n--;
    return n;
}

int lab_blame(lab_message *m, const lab_conffile *f, const char *fmt, ...) {
    lab_fault *fault = m->fault;
    va_list ap;
    if (!fault) return -1;
    fault->line = f ? f->number : 0;
    snprintf(fault->text, sizeof fault->text, "%.*s", f ? (int)lab_conf_length(f) : 0, f ? f->text + f->at : "");
    va_start(ap, fmt);
    vsnprintf(fault->why, sizeof fault->why, fmt, ap);
    va_end(ap);
    return -1;
}

static char *trim(char *s) {
    char *end;
    while (*s == ' ' || *s == '\t') s++;
    end = s + strlen(s);
    while (end > s && strchr(" \t\r\n", end[-1])) *--end = '\0';
    return s;
}

void lab_conf_begin(lab_conffile *f, const char *path, const char *text) {
    memset(f, 0, sizeof *f);
    f->path = path;
    f->text = text;
}

char *lab_conf_line(lab_conffile *f) {
    const char *from = f->text + f->next;
    size_t n = 0;
    char *s;
    if (!*from) return NULL;
    while (from[n] && n < sizeof f->line - 1 && (!n || from[n - 1] != '\n')) n++;
    memcpy(f->line, from, n);
    f->line[n] = '\0';
    f->at = f->next;
    f->next += n;
    f->number++;
    s = trim(f->line);
    if (f->number == 1 && !strncmp(s, "\xEF\xBB\xBF", 3)) s += 3; /* a UTF-8 byte order mark */
    return s;
}

int lab_conf_split(lab_conffile *f, char *line) {
    char *eq = strchr(line, '=');
    if (!eq) return -1;
    *eq = '\0';
    f->key = trim(line);
    f->value = trim(eq + 1);
    return 0;
}

lab_conf_item lab_conf_next(lab_conffile *f, lab_message *m) {
    char *s, *comment;
    while ((s = lab_conf_line(f)) != NULL) {
        if (!*s || *s == '#' || *s == ';') continue;
        if (*s == '[') {
            char *close = strchr(s, ']');
            if (!close || (size_t)(close - s - 1) >= sizeof f->section) {
                lab_fail_at(m, f, "a bad [profile] line");
                lab_blame(m, f, "A line in client.conf does not name a profile as it should: [name]");
                return LAB_CONF_BROKEN;
            }
            *close = '\0';
            memcpy(f->section, s + 1, (size_t)(close - s));
            f->value = s + 1;
            return LAB_CONF_SECTION;
        }
        if (lab_conf_split(f, s)) {
            lab_fail_at(m, f, "expected KEY = VALUE");
            lab_blame(m, f, "A line in client.conf is not of the form: name = value");
            return LAB_CONF_BROKEN;
        }
        if ((comment = strstr(f->value, " #")) != NULL) {
            *comment = '\0';
            f->value = trim(f->value);
        }
        return LAB_CONF_KEY;
    }
    return LAB_CONF_END;
}
