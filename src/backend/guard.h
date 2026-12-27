/* guard.h — what the tests watch: before Lab reads a profile to reach a server (a command of the layer, or its own
 * connection), the guard that a test program sets is told the client configuration, the home folder and the host
 * (NULL: not known there). It ends the program when it refuses them; Lab itself sets none. */
#ifndef LAB_GUARD_H
#define LAB_GUARD_H

typedef void (*lab_guard_fn)(const char *config, const char *home, const char *host);
extern lab_guard_fn lab_guard;

#endif /* LAB_GUARD_H */
