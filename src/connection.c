/* connection.c — the colour of each state of the connection. */
#include "connection.h"

nodis_color lab_connection_color(const nodis_theme *t, lab_connection c) {
    const nodis_color colors[LAB_CONNECTION_COUNT] = {
        [LAB_CONNECTION_NONE] = t->danger,
        [LAB_CONNECTION_CONNECTING] = t->warning,
        [LAB_CONNECTION_CONNECTED] = t->success,
    };
    return colors[c];
}
