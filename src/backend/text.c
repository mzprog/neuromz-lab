/* text.c — a text that grows. */
#include "text.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void lab_text_add(lab_text *t, const char *s, size_t n) {
    if (t->n + n + 1 > t->room) {
        size_t room = 2 * (t->n + n) + 64;
        char *more = realloc(t->s, room);
        if (!more) {
            t->is_broken = 1;
            return;
        }
        t->s = more;
        t->room = room;
    }
    if (n) memcpy(t->s + t->n, s, n);
    t->n += n;
    t->s[t->n] = '\0';
}

void lab_text_say(lab_text *t, const char *format, ...) {
    char some[2000], *all = some;
    va_list args;
    int n;
    va_start(args, format);
    n = vsnprintf(some, sizeof some, format, args);
    va_end(args);
    if (n < 0) return;
    if ((size_t)n >= sizeof some) {
        all = malloc((size_t)n + 1);
        if (!all) {
            t->is_broken = 1;
            return;
        }
        va_start(args, format);
        vsnprintf(all, (size_t)n + 1, format, args);
        va_end(args);
    }
    lab_text_add(t, all, (size_t)n);
    if (all != some) free(all);
}

const char *lab_text_of(const lab_text *t) { return t->s ? t->s : ""; }

void lab_text_free(lab_text *t) {
    free(t->s);
    memset(t, 0, sizeof *t);
}
