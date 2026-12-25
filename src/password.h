/* password.h — the dialog that asks for the password of the profile in use (password.c). */
#ifndef LAB_PASSWORD_H
#define LAB_PASSWORD_H

#include "backend/status.h"

#include <nodis/nodis.h>

struct lab_app;

typedef struct lab_password {
    struct lab_app *app;
    nodis_node *dialog; /* NULL: it is not open */
    nodis_node *input, *save, *error, *cancel, *connect;
    int waiting;   /* for the server's answer, or until it is saved: until then it stays open */
    int is_saving; /* the server took it */
} lab_password;

/* Follow the connection: open the dialog when a password is asked for, and close it when it was right. */
void lab_password_show(lab_password *p, struct lab_app *app, const lab_status *s);

#endif /* LAB_PASSWORD_H */
