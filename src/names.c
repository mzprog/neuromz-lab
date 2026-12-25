/* names.c — a set of names. */
#include "names.h"

#include <stdlib.h>
#include <string.h>

/* where it is, or belongs; 1 = it is there */
static int find(const lab_names *s, const char *name, size_t *at) {
    size_t from = 0, to = s->count;
    while (from < to) {
        size_t middle = from + (to - from) / 2;
        int order = strcmp(s->all[middle], name);
        if (!order) {
            *at = middle;
            return 1;
        }
        if (order < 0) from = middle + 1;
        else to = middle;
    }
    *at = from;
    return 0;
}

int lab_names_has(const lab_names *s, const char *name) {
    size_t at;
    return find(s, name, &at);
}

static int make_room(lab_names *s) {
    size_t room = s->room ? 2 * s->room : 16;
    char **more;
    if (s->count < s->room) return 1;
    more = realloc(s->all, room * sizeof *more);
    if (!more) return 0;
    s->all = more;
    s->room = room;
    return 1;
}

static void put_in(lab_names *s, size_t at, const char *name) {
    size_t bytes = strlen(name) + 1;
    char *copy = make_room(s) ? malloc(bytes) : NULL;
    if (!copy) return;
    memcpy(copy, name, bytes);
    memmove(&s->all[at + 1], &s->all[at], (s->count - at) * sizeof *s->all);
    s->all[at] = copy;
    s->count++;
}

static void take_out(lab_names *s, size_t at) {
    free(s->all[at]);
    s->count--;
    memmove(&s->all[at], &s->all[at + 1], (s->count - at) * sizeof *s->all);
}

void lab_names_set(lab_names *s, const char *name, int in) {
    size_t at;
    int is_in = find(s, name, &at);
    if (in && !is_in) put_in(s, at, name);
    if (!in && is_in) take_out(s, at);
}

void lab_names_clear(lab_names *s) {
    while (s->count) free(s->all[--s->count]);
    free(s->all);
    memset(s, 0, sizeof *s);
}
