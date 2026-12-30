/* serverforms.h — the dialogs of the Server page: a new user, a new password, a new token, and that token when it is
 * made (serverforms.c). */
#ifndef LAB_SERVERFORMS_H
#define LAB_SERVERFORMS_H

#include "changer.h"

/* It must stay for as long as a dialog of it is open. */
typedef struct lab_server_forms {
    lab_changer *changer;
    char user[LAB_NAME_SIZE];       /* whose password it is, or whose token */
    int is_own;          /* that is the user themself */
    char *text;          /* what is said when it is done, whole; NULL: nothing (or no memory) */
    nodis_node *secret;  /* the dialog with the new token; NULL: it is closed */
    nodis_node *copied;  /* in it: what came of its Copy button */
    char token[512];     /* the new token, as the status had it (the command layer's room for one) */
} lab_server_forms;

/* user create */
void lab_new_user_open(lab_server_forms *x, lab_changer *changer);
/* Free what it says: before the window. */
void lab_server_forms_free(lab_server_forms *x);
/* user passwd NAME */
void lab_new_password_open(lab_server_forms *x, lab_changer *changer, const char *user);
/* token create */
void lab_new_token_open(lab_server_forms *x, lab_changer *changer);

#endif /* LAB_SERVERFORMS_H */
