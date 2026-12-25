/* library.c — one thread at a time uses the NeuroMZ library for a model. */
#include "library.h"

#include <SDL3/SDL.h>

static SDL_Mutex *mutex; /* there until the program ends */

int lab_library_init(void) {
    if (!mutex) mutex = SDL_CreateMutex();
    return mutex ? 0 : -1;
}

void lab_library_lock(void) { SDL_LockMutex(mutex); }
void lab_library_unlock(void) { SDL_UnlockMutex(mutex); }
