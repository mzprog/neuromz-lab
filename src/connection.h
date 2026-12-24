/* connection.h — how the connection to the server shows: its colour and its texts (connection.c). */
#ifndef LAB_CONNECTION_H
#define LAB_CONNECTION_H

#include "backend/status.h"

#include <nodis/nodis.h>

/* red, amber or green, from the theme */
nodis_color lab_connection_color(const nodis_theme *t, lab_connection c);
/* "Connected · host" */
void lab_connection_text(const lab_status *s, char *out, size_t n);
/* why it is not connected, as a title over the status's error */
void lab_connection_problem(const lab_status *s, char *out, size_t n);
/* how long ago it was checked, at the time `now` (lab_clock's), and under it the error, if there is one */
void lab_connection_tooltip(const lab_status *s, unsigned long long now, char *out, size_t n);

#endif /* LAB_CONNECTION_H */
