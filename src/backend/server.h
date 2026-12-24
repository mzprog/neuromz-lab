/* server.h — a NeuroMZ server, over the NeuroMZ protocol (server.c). */
#ifndef LAB_SERVER_H
#define LAB_SERVER_H

#include "config.h"
#include "status.h"

#include <nmzp.h>

#include <signal.h>

typedef struct lab_server {
    nmzp_client client;
    char project[65]; /* the profile's ("": the user's default) */
    int known;        /* the status has what this session's server says */
    char session[32];
} lab_server;

/* Prepare the connection that the configuration describes; nothing is sent yet. *stop turning non-zero ends the
 * waits for the server. 0 = ok; -1 = err says why not (no password). */
int lab_server_init(lab_server *v, const lab_config *c, const volatile sig_atomic_t *stop, char *err, size_t errn);
void lab_server_close(lab_server *v);
/* Ask the server whether it is there, connecting if need be. After a new connection, ask it for everything that is
 * in the status. 0 = it answered; -1 = *e says why not. */
int lab_server_check(lab_server *v, lab_status *s, nmzp_error *e);

#endif /* LAB_SERVER_H */
