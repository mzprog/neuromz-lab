/* states.c — what the state of a job means. */
#include "states.h"

#include <string.h>

static int is_one_of(const char *state, const char *const *states) {
    while (*states && strcmp(*states, state)) states++;
    return *states != NULL;
}

int lab_job_waits(const char *state) {
    static const char *const waiting[] = {"queued", "held", NULL};
    return is_one_of(state, waiting);
}

int lab_job_works(const char *state) {
    static const char *const working[] = {"preparing", "running", "cancelling", NULL};
    return is_one_of(state, working);
}

int lab_job_has_ended(const char *state) {
    static const char *const ended[] = {"succeeded", "failed", "cancelled", "interrupted", NULL};
    return is_one_of(state, ended);
}
