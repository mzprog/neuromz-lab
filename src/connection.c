/* connection.c — the colour and the texts of each state of the connection. */
#include "connection.h"

#include "ui.h"

#include <stdio.h>

nodis_color lab_connection_color(const nodis_theme *t, lab_connection c) {
    const nodis_color colors[LAB_CONNECTION_COUNT] = {
        [LAB_CONNECTION_NONE] = t->danger_text,
        [LAB_CONNECTION_CONNECTING] = t->warning_text,
        [LAB_CONNECTION_CONNECTED] = t->success_text,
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

void lab_connection_problem(const lab_status *s, char *out, size_t n) {
    static const char *const words[LAB_FAILURE_COUNT] = {
        [LAB_FAILURE_UNREACHED] = "Can't reach %s",
        [LAB_FAILURE_ERROR] = "%s is not available",
        [LAB_FAILURE_NO_LOGIN] = "Can't sign in to %s",
        [LAB_FAILURE_REFUSED] = "%s refused the login",
        [LAB_FAILURE_SAVED_PASSWORD] = "The saved password is wrong",
        [LAB_FAILURE_SETTINGS] = "Your settings have a problem",
    };
    snprintf(out, n, words[s->failure], s->host);
}

void lab_connection_tooltip(const lab_status *s, unsigned long long now, char *out, size_t n) {
    int used = s->last_checked ? snprintf(out, n, "Checked %llu s ago", (now - s->last_checked) / 1000)
                               : snprintf(out, n, "Never checked");
    if (s->error && used >= 0 && (size_t)used < n) snprintf(out + used, n - (size_t)used, "\n%s", s->error);
}
