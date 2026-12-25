/* shown.h — what the window shows, and that the neuromz program says the same (shown.c). For the tests that run
 * scenarios: the program is asked with the profile that the app uses. */
#ifndef LAB_SHOWN_H
#define LAB_SHOWN_H

#include "scenario.h"

/* -------------------------------------------------------------- the window */

/* the texts of n and of what is in it, each after a "|"; valid until the next call of these */
const char *texts(const nodis_node *n);
/* n shows this text, with others or not */
int has(const nodis_node *n, const char *want);
int in_window(const nodis_node *n);
int has_focus(const nodis_node *n);
/* the text that follows `name` in n ("" when there is none) */
void value_in(const nodis_node *n, const char *name, char *out, size_t size);
/* what is in a card of the Home page */
const nodis_node *card(lab_card_id id);

/* the connection's dots and its text in the status bar; the avatar and the first lines of its menu */
void check_connection(nodis_color color, const char *text);
void check_account(const char *letter, const char *account, const char *role);

/* n shows, and a layout has given it room */
int is_laid_out(const nodis_node *n);

/* ----------------------------------------------------------- the dialogs */

/* A question or a message of Nodis's is open, and can be answered with the keyboard. */
int is_asked(void);
void answer(int yes);
/* what it says */
const char *question(void);
int question_has(const char *want);

/* ---------------------------------------------- the project that is open */

/* a change has ended, and what the page says of it begins like this */
int outcome_is(const char *text);

/* ----------------------------------------------------- the neuromz program */

/* Run it with these arguments (NULL: no more), or with a whole list of them, the program's path first; it must go
 * well. The output is valid until the next call. */
const char *cli(const char *a, const char *b, const char *c, const char *d);
const char *cli_run(const char *const *args);
/* the same in the project `music` of the profile `gpu`, whatever is current */
const char *cli_in_music(const char *a, const char *b, const char *c, const char *d);
/* n is laid out, and a text of some words can be read in it */
int is_wide_enough(const nodis_node *n);
/* its last output has this text */
int cli_says(const char *want);
/* its last output, a job in JSON, has this number in its result */
int cli_has_result(const char *key, double value);
void cli_free(void);

/* the cards of a connected Home, against the program */
void check_server_cards(void); /* the server, the user, the storage, the limits */
void check_other_cards(void);  /* the projects, the devices, and how many jobs run */
void check_devices(void);      /* (also of this computer) */
/* The uptime goes on: ask Home and the program again; 1 = they say the same. */
int same_uptime(void);

#endif /* LAB_SHOWN_H */
