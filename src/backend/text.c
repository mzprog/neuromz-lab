/* text.c — a text that grows. */
#include "text.h"

#include <SDL3/SDL_atomic.h>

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

int lab_vsay(char **out, const char *format, va_list args) {
    va_list again;
    char *text;
    int n;
    free(*out);
    *out = NULL;
    va_copy(again, args);
    n = vsnprintf(NULL, 0, format, again);
    va_end(again);
    if (n < 0 || (text = malloc((size_t)n + 1)) == NULL) return -1;
    vsnprintf(text, (size_t)n + 1, format, args);
    *out = text;
    return 0;
}

int lab_say(char **out, const char *format, ...) {
    va_list args;
    int failed;
    va_start(args, format);
    failed = lab_vsay(out, format, args);
    va_end(args);
    return failed;
}

const char *lab_or_none(const char *s) { return s ? s : ""; }

/* (few: what the jobs of a session have) */
typedef struct kept {
    struct kept *next;
    char s[]; /* (a flexible array member) */
} kept;
static kept *kept_texts; /* until the program ends */
static SDL_SpinLock kept_lock;

const char *lab_lasting(const char *s) {
    kept *k;
    size_t n;
    if (!s || !*s) return "";
    SDL_LockSpinlock(&kept_lock);
    for (k = kept_texts; k && strcmp(k->s, s); k = k->next) {
    }
    n = strlen(s);
    if (!k && (k = malloc(sizeof *k + n + 1)) != NULL) {
        memcpy(k->s, s, n + 1);
        k->next = kept_texts;
        kept_texts = k;
    }
    SDL_UnlockSpinlock(&kept_lock);
    return k ? k->s : "";
}
