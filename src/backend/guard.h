/* guard.h — what the tests watch: before Lab's layer reads the client configuration for a command, and before it
 * connects to a server, the guard that a test program sets is told the configuration, the home folder, and the server
 * (host NULL: none yet). It ends the program when it refuses them; Lab itself sets none. */
#ifndef LAB_GUARD_H
#define LAB_GUARD_H

typedef void (*lab_guard_fn)(const char *config, const char *home, const char *host, int port);
extern lab_guard_fn lab_guard;

#endif /* LAB_GUARD_H */
