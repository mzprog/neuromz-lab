/* backend.h — the side of the app that talks to NeuroMZ (backend.c). It reads the client configuration, connects to
 * the default profile's server (or uses this computer) on a thread of its own, and checks the connection. The UI
 * knows only what is here and in status.h. */
#ifndef LAB_BACKEND_H
#define LAB_BACKEND_H

#include "status.h"

#include <nodis/nodis.h>

#define LAB_CHECK_INTERVAL_MS 30000

typedef struct lab_backend lab_backend;

/* Gets each new status on the window's loop. *s is valid until the next call, or lab_backend_stop. */
typedef void (*lab_status_fn)(const lab_status *s, void *user);

/* Start: connect, then check every interval_ms. NULL when there is no memory or thread for it. */
lab_backend *lab_backend_start(nodis_window *win, int interval_ms, lab_status_fn fn, void *user);
/* Stop and free it, before its window is freed (NULL is allowed). It takes a moment at most: an attempt to connect
 * that cannot be stopped ends by itself, without the window. */
void lab_backend_stop(lab_backend *b);

/* milliseconds, for lab_status's last_checked */
unsigned long long lab_clock(void);

#endif /* LAB_BACKEND_H */
