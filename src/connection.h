/* connection.h — the state of the connection to a server, and its colour (connection.c). */
#ifndef LAB_CONNECTION_H
#define LAB_CONNECTION_H

#include <nodis/nodis.h>

typedef enum lab_connection {
    LAB_CONNECTION_NONE = 0,   /* not connected */
    LAB_CONNECTION_CONNECTING, /* being made */
    LAB_CONNECTION_CONNECTED,
    LAB_CONNECTION_COUNT
} lab_connection;

/* red, amber or green, from the theme */
nodis_color lab_connection_color(const nodis_theme *t, lab_connection c);

#endif /* LAB_CONNECTION_H */
