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

/* The held texts, by their hash: each is there once, with how many hold it. */
typedef struct held {
    struct held *next; /* in its bucket */
    size_t hash, holders;
    char s[]; /* (a flexible array member) */
} held;
static held **buckets; /* (as many as `bucket_count`, a power of 2) */
static size_t bucket_count, held_count;
static SDL_SpinLock held_lock;

static size_t hash_of(const char *s) {
    size_t h = (size_t)14695981039346656037ull; /* FNV-1a */
    for (; *s; s++) h = (h ^ (unsigned char)*s) * (size_t)1099511628211ull;
    return h;
}

/* (twice as many buckets once there are as many texts: none when there is no memory, which only makes it slower) */
static void grow_buckets(void) {
    size_t count = bucket_count ? 2 * bucket_count : 64, i;
    held **more = calloc(count, sizeof *more);
    if (!more) return;
    for (i = 0; i < bucket_count; i++) {
        held *h = buckets[i], *next;
        for (; h; h = next) {
            next = h->next;
            h->next = more[h->hash & (count - 1)];
            more[h->hash & (count - 1)] = h;
        }
    }
    free(buckets);
    buckets = more;
    bucket_count = count;
}

static held *find_held(const char *s, size_t hash) {
    held *h = bucket_count ? buckets[hash & (bucket_count - 1)] : NULL;
    while (h && (h->hash != hash || strcmp(h->s, s))) h = h->next;
    return h;
}

const char *lab_hold(const char *s) {
    size_t hash, n;
    held *h;
    if (!s || !*s) return "";
    hash = hash_of(s);
    SDL_LockSpinlock(&held_lock);
    h = find_held(s, hash);
    if (h) h->holders++;
    else if (held_count >= bucket_count) grow_buckets();
    n = strlen(s);
    if (!h && bucket_count && (h = malloc(sizeof *h + n + 1)) != NULL) {
        memcpy(h->s, s, n + 1);
        h->hash = hash;
        h->holders = 1;
        h->next = buckets[hash & (bucket_count - 1)];
        buckets[hash & (bucket_count - 1)] = h;
        held_count++;
    }
    SDL_UnlockSpinlock(&held_lock);
    return h ? h->s : "";
}

void lab_let_go(const char *s) {
    held **at, *h;
    size_t hash;
    if (!s || !*s) return;
    hash = hash_of(s);
    SDL_LockSpinlock(&held_lock);
    for (at = bucket_count ? &buckets[hash & (bucket_count - 1)] : NULL; at && *at && (*at)->s != s;)
        at = &(*at)->next;
    h = at ? *at : NULL; /* (none: a text that is not held, as "" or a fixed word, is not) */
    if (h && !--h->holders) {
        *at = h->next;
        held_count--;
        free(h);
    }
    SDL_UnlockSpinlock(&held_lock);
}

void lab_held_set(const char **slot, const char *s) {
    const char *was = *slot;
    *slot = lab_hold(s); /* (first: s may be what it has) */
    lab_let_go(was);
}

size_t lab_held_count(void) {
    size_t n;
    SDL_LockSpinlock(&held_lock);
    n = held_count;
    SDL_UnlockSpinlock(&held_lock);
    return n;
}

/* (here since round 5d: they were in server.c, which the readers of client.conf do not need) */
void *lab_copy_of(const void *p, size_t bytes) {
    void *copy = malloc(bytes ? bytes : 1);
    if (copy && bytes) memcpy(copy, p, bytes);
    return copy;
}

int lab_copy_text(char **out, const char *text) {
    *out = text ? lab_copy_of(text, strlen(text) + 1) : NULL;
    return !text || *out;
}

char **lab_texts_copy(char *const *all, size_t count) {
    char **c;
    size_t i;
    if (!all || !count || (c = calloc(count, sizeof *c)) == NULL) return NULL;
    for (i = 0; i < count; i++)
        if (!lab_copy_text(&c[i], all[i])) {
            lab_texts_free(c, count);
            return NULL;
        }
    return c;
}

void lab_texts_free(char **all, size_t count) {
    size_t i;
    for (i = 0; all && i < count; i++) free(all[i]);
    free(all);
}
