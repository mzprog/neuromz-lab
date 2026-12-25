/* library.c — one thread at a time uses the NeuroMZ library for a model. */
#include "library.h"

#include <SDL3/SDL.h>

static SDL_Mutex *mutex; /* there until the program ends */
static SDL_AtomicInt waiting; /* the threads that want it */

int lab_library_init(void) {
    if (!mutex) mutex = SDL_CreateMutex();
    return mutex ? 0 : -1;
}

void lab_library_lock(void) {
    SDL_AddAtomicInt(&waiting, 1);
    SDL_LockMutex(mutex);
    SDL_AddAtomicInt(&waiting, -1);
}

void lab_library_unlock(void) { SDL_UnlockMutex(mutex); }

void lab_library_yield(void) {
    while (SDL_GetAtomicInt(&waiting)) {
        SDL_UnlockMutex(mutex);
        SDL_Delay(1); /* (one that waits takes it) */
        SDL_LockMutex(mutex);
    }
}
