/* conffile.c — the format of the client configuration, as the neuromz program reads it (neuromz-cli,
 * src/remote_config.c), down to its messages. */
#include "conffile.h"

#include "server.h"
#include "text.h"

#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int lab_fail(lab_message *m, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    lab_vsay(&m->text, fmt, ap); /* (whole: without memory, nothing is said) */
    va_end(ap);
    return -1;
}

int lab_message_give(lab_message *m, char **out, int failed) {
    if (out && failed) {
        free(*out);
        *out = m->text;
    } else {
        free(m->text);
    }
    m->text = NULL;
    return failed;
}

int lab_fail_at(lab_message *m, const lab_conffile *f, const char *what) {
    return lab_fail(m, "%s:%" PRId64 ": %s", f->path, f->number, what);
}

size_t lab_conf_length(const lab_conffile *f) {
    size_t n = f->next - f->at;
    while (n && strchr("\r\n", f->text[f->at + n - 1])) n--;
    return n;
}

int lab_blame(lab_message *m, const lab_conffile *f, const char *fmt, ...) {
    lab_fault *fault = m->fault;
    size_t n = f ? lab_conf_length(f) : 0;
    va_list ap;
    if (!fault) return -1;
    lab_fault_free(fault);
    fault->line = f ? f->number : 0;
    if ((fault->text = malloc(n + 1)) != NULL) { /* (whole; without memory, the line is not said) */
        memcpy(fault->text, f ? f->text + f->at : "", n);
        fault->text[n] = '\0';
    }
    va_start(ap, fmt);
    lab_vsay(&fault->why, fmt, ap);
    va_end(ap);
    return -1;
}

void lab_fault_free(lab_fault *f) {
    free(f->text);
    free(f->why);
    memset(f, 0, sizeof *f);
}

int lab_fault_copy(lab_fault *to, const lab_fault *from) {
    memset(to, 0, sizeof *to);
    to->line = from->line;
    if (lab_copy_text(&to->text, from->text) && lab_copy_text(&to->why, from->why)) return 0;
    lab_fault_free(to);
    return -1;
}

void lab_conf_begin(lab_conffile *f, const char *path, const char *text) {
    lab_conf_end(f); /* (what it read before) */
    memset(f, 0, sizeof *f);
    f->path = path;
    f->text = text;
    f->read.text = text;
}

/* the layer's line, into f */
static int next(lab_conffile *f) {
    f->kind = nmzc_conf_line_next(&f->read);
    f->at = f->read.at;
    f->next = f->read.next;
    f->number = f->read.number;
    f->section = f->read.profile ? f->read.profile : "";
    f->line = f->read.whole; /* (the layer's) */
    f->key = f->read.key;
    f->value = f->read.value;
    return f->kind;
}

void lab_conf_end(lab_conffile *f) { nmzc_conf_line_free(&f->read); }

char *lab_conf_line(lab_conffile *f) { return next(f) == NMZC_CONF_END ? NULL : f->read.trimmed; }

int lab_conf_split(lab_conffile *f, char *line) {
    (void)line; /* (the layer has split it) */
    return f->kind == NMZC_CONF_KEY ? 0 : -1;
}

lab_conf_item lab_conf_next(lab_conffile *f, lab_message *m) {
    int kind;
    while ((kind = next(f)) == NMZC_CONF_OTHER) {
    }
    if (kind == NMZC_CONF_BROKEN) {
        lab_fail_at(m, f, f->read.problem);
        lab_blame(m, f, "%s",
                  f->read.problem[0] == 'a' ? "A line in client.conf does not name a profile as it should: [name]"
                                            : "A line in client.conf is not of the form: name = value");
        return LAB_CONF_BROKEN;
    }
    return kind == NMZC_CONF_SECTION ? LAB_CONF_SECTION : kind == NMZC_CONF_KEY ? LAB_CONF_KEY : LAB_CONF_END;
}
