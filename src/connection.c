/* connection.c — the colour and the texts of each state of the connection. */
#include "connection.h"

#include <stdio.h>

nodis_color lab_connection_color(const nodis_theme *t, lab_connection c) {
    const nodis_color colors[LAB_CONNECTION_COUNT] = {
        [LAB_CONNECTION_NONE] = t->danger,
        [LAB_CONNECTION_CONNECTING] = t->warning,
        [LAB_CONNECTION_CONNECTED] = t->success,
    };
    return colors[c];
}

void lab_connection_text(const lab_status *s, char *out, size_t n) {
    static const char *const words[LAB_CONNECTION_COUNT] = {
        [LAB_CONNECTION_NONE] = "Not connected",
        [LAB_CONNECTION_CONNECTING] = "Connecting",
        [LAB_CONNECTION_CONNECTED] = "Connected",
    };
    snprintf(out, n, "%s%s%s", words[s->connection], s->host[0] ? " · " : "", s->host);
}

void lab_connection_tooltip(const lab_status *s, unsigned long long now, char *out, size_t n) {
    if (s->error[0]) snprintf(out, n, "%s", s->error);
    else if (s->last_checked) snprintf(out, n, "Checked %llu s ago", (now - s->last_checked) / 1000);
    else snprintf(out, n, "Never checked");
}
