/* state.h — client.state, beside the client configuration: the project that `neuromz project use` remembers for each
 * profile, as "PROFILE = PROJECT" lines (state.c). */
#ifndef LAB_STATE_H
#define LAB_STATE_H

#include "conffile.h"

#include <stddef.h>

/* The project remembered for a profile of the configuration at `conf`; out stays as it is when there is none. */
void lab_state_project(const char *conf, const char *profile, char *out, size_t n);
/* What is remembered for the profile `was` is remembered for `now` instead, or ("") for none any more; every other
 * line stays. 0 = ok; -1 = the file stays as it is. */
int lab_state_move(const char *conf, const char *was, const char *now, lab_message *m);
/* Remember this project for the profile, or ("") none any more, as `neuromz project use` does. As lab_state_move. */
int lab_state_remember(const char *conf, const char *profile, const char *project, lab_message *m);

#endif /* LAB_STATE_H */
