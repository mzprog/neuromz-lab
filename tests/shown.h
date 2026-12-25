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
/* The page that shows has the part at its top that stays, as every page: from one side to the other, with a line of a
 * pixel in the theme's border colour under it, and right under that what scrolls. */
void check_page_top(void);

/* ----------------------------------------------------------- the dialogs */

/* A question or a message of Nodis's is open, and can be answered with the keyboard. */
int is_asked(void);
void answer(int yes);
/* what it says */
const char *question(void);
int question_has(const char *want);

/* ------------------------------------------------------------ the changes */

/* no change or question is open, and what the page says of the last one begins like this */
int outcome_of(const lab_changer *c, const char *text);
/* the same of the project that is open */
int outcome_is(const char *text);

/* ------------------------------------------------------------- the tables */

/* a row that is there, by the name of what it is about, and the i-th part of it */
nodis_node *row_in(const lab_table *t, const char *name);
nodis_node *part_in(const lab_table *t, const char *name, size_t i);
/* the names of its rows, each after a space; valid until the next call */
const char *rows_in(const lab_table *t);
/* Give it the focus and press a key. (A row may be further down than the window shows.) */
void activate(nodis_node *n, SDL_Keycode key);
/* Select these (NULL: no more), one after the other; are_selected() is 1 when they are. The names must stay. */
void select_these(lab_table *t, const char *const *names);
int are_selected(void);
/* Type into its search field, over what it has. */
void search_in(lab_table *t, const char *text);
/* Choose this in a dropdown, with the keyboard. */
void choose_in(nodis_node *dropdown, const char *text);
/* the title of a column, with the arrow of the order */
int is_title(const lab_table *t, size_t column, const char *title);
int total_has(const lab_table *t, const char *text); /* as "|2 of 3 models" */
int page_is(const lab_table *t, const char *text);   /* as "Page 1 of 20" */

/* Open the menu of a row; it is open; what it offers; choose this. */
void open_menu(lab_items *x, const char *name);
int is_menu(void);
const char *menu_texts(void);
void pick(const char *text);
/* the texts of the buttons for the selected ones, those that are there, and one of them */
const char *bulk_texts(const lab_items *x);
nodis_node *bulk_button(const lab_items *x, lab_change_kind change);

/* --------------------------------- how long a pass of the window's loop takes */

/* something to do, the i-th time: there, and (i is odd) back */
typedef struct act {
    const char *what;
    void (*act)(int i);
} act;
/* Do each a few times, and say how long its longest pass took: it must be smooth. (What the computer does besides
 * makes a pass longer now and then, so the best time counts.) 1 = all are done. */
int all_done(const act *acts, size_t count);

/* ----------------------------------------------------- the neuromz program */

/* Run it with these arguments (NULL: no more), or with a whole list of them, the program's path first; it must go
 * well. The output is valid until the next call. */
const char *cli(const char *a, const char *b, const char *c, const char *d);
const char *cli_run(const char *const *args);
/* the arguments of a command (NULL: no more) in the project `music` of the profile `gpu`, whatever is current */
void run_in_music(const char *const *more);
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
