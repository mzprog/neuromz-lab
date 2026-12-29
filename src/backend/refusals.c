/* refusals.c — the logins that a server refused: a list in memory, never in a file. */
#include "refusals.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct refusal {
    struct refusal *next;
    lab_config login;
    unsigned long long when;
    char *error; /* whole, never NULL */
} refusal;

struct lab_refusals {
    SDL_Mutex *mutex; /* guards the rest */
    int owners;
    refusal *first;
};

lab_refusals *lab_refusals_create(void) {
    lab_refusals *r = calloc(1, sizeof *r);
    if (!r) return NULL;
    r->owners = 1;
    r->mutex = SDL_CreateMutex();
    if (r->mutex) return r;
    free(r);
    return NULL;
}

lab_refusals *lab_refusals_share(lab_refusals *r) {
    SDL_LockMutex(r->mutex);
    r->owners++;
    SDL_UnlockMutex(r->mutex);
    return r;
}

void lab_refusals_free(lab_refusals *r) {
    refusal *k;
    int owners;
    if (!r) return;
    SDL_LockMutex(r->mutex);
    owners = --r->owners;
    SDL_UnlockMutex(r->mutex);
    if (owners) return;
    while ((k = r->first) != NULL) {
        r->first = k->next;
        free(k->error);
        free(k);
    }
    SDL_DestroyMutex(r->mutex);
    free(r);
}

/* (a token is taken first) */
static int is_same(const lab_config *a, const lab_config *b) {
    if (strcmp(a->host, b->host) || a->port != b->port || strcmp(a->token, b->token)) return 0;
    return a->token[0] || (!strcmp(a->user, b->user) && !strcmp(a->password, b->password));
}

/* where the list has this login, or its end */
static refusal **place_of(lab_refusals *r, const lab_config *c) {
    refusal **at = &r->first;
    while (*at && !is_same(&(*at)->login, c)) at = &(*at)->next;
    return at;
}

int lab_refusals_find(lab_refusals *r, const lab_config *c, unsigned long long *when, char **error) {
    const refusal *k;
    SDL_LockMutex(r->mutex);
    k = *place_of(r, c);
    if (k) {
        *when = k->when;
        free(*error);
        *error = malloc(strlen(k->error) + 1);
        if (*error) memcpy(*error, k->error, strlen(k->error) + 1);
    }
    SDL_UnlockMutex(r->mutex);
    return k != NULL;
}

void lab_refusals_add(lab_refusals *r, const lab_config *c, unsigned long long when, const char *error) {
    refusal **at, *k;
    char *text = malloc(strlen(error) + 1);
    if (!text) return; /* (without memory it is not kept: then it may be tried again) */
    memcpy(text, error, strlen(error) + 1);
    SDL_LockMutex(r->mutex);
    at = place_of(r, c);
    if (!*at) *at = calloc(1, sizeof **at);
    k = *at;
    if (k) {
        k->login = *c;
        k->when = when;
        free(k->error);
        k->error = text;
        text = NULL;
    }
    SDL_UnlockMutex(r->mutex);
    free(text);
}

void lab_refusals_remove(lab_refusals *r, const lab_config *c) {
    refusal **at, *k;
    SDL_LockMutex(r->mutex);
    at = place_of(r, c);
    k = *at;
    if (k) *at = k->next;
    SDL_UnlockMutex(r->mutex);
    if (k) free(k->error);
    free(k);
}
