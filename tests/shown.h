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
/* It is in the window, and some of it is where the window shows it (within each scroll that it is in). */
int is_seen(const nodis_node *n);
/* a spinner that is seen (what says that something is going on), or NULL */
const nodis_node *shown_spinner(void);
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
/* The button that says yes is red when it says "Delete", and only then. (`answer` checks it, too.) */
void check_yes(void);
int question_has(const char *want);
/* (round 5e) A delete's question, from what the program's --dry-run listed: its title, and after it the space that it
 * frees as the server tells it ("Frees …"), or, from a server before 2.3 (no delete-preview), the size it lists and that
 * the server cannot tell what it frees. */
int delete_asked(const char *title);
/* the server lists what a delete takes along and frees (delete-preview): then the question says it, too */
int has_preview(void);

/* ------------------------------------------------------ what a job is doing */

/* n shows this state as it looks everywhere: the word has the state's color, what follows it has not, and one that runs
 * has a small dot. For the row of a table: what is behind it is lighter while the job runs, and only then. */
void check_state(const nodis_node *n, const char *state);
void check_state_row(const lab_table *t, const char *name, const char *state);
/* The view is loading: a spinner with this text is there, and what it shows is not. */
int is_loading(const nodis_node *loading, const nodis_node *known, const char *text);

/* ------------------------------------------------------------ the changes */

/* no change or question is open, and what the page says of the last one begins like this */
int outcome_of(const lab_changer *c, const char *text);
/* the same of the project that is open */
int outcome_is(const char *text);

/* ------------------------------------------------------------- the tables */

/* A row that is there, by the name of what it is about, and what is in it for a column of the kind (or for
 * LAB_TABLE_CHECKBOX, LAB_TABLE_MENU): a button, a text or a checkbox, or NULL when that is empty. */
nodis_node *row_in(const lab_table *t, const char *name);
nodis_node *part_in(const lab_table *t, const char *name, int column);
/* the names of its rows, from the first on, each after a space, and how many there are; and of those that Nodis shows
 * as selected; valid until the next call of these */
const char *rows_in(const lab_table *t);
size_t row_count(const lab_table *t);
const char *selected_in(const lab_table *t);
/* the rows are laid out, and are about what the page has now */
int are_rows_shown(const lab_table *t);
/* the current row is about this, and the table has the focus */
int is_current(const lab_table *t, const char *name);
nodis_node *header_of(const lab_table *t);
nodis_node *title_of(const lab_table *t, size_t column); /* its cell in the header */
/* a cell, in the header or in a row, of a column that is hidden: it has the place that it had last */
int is_hidden_cell(nodis_node *n);
/* A table is as high as its header and its rows, and the columns that show fill its width; so it has nothing to
 * scroll. */
void check_fit(nodis_node *table);
/* Those that show are the ones that it is wide enough for, and none is narrower than it must be. */
void check_columns_shown(const lab_table *t);
/* Click the title of a column; it is sorted by it, and its title has the arrow for that. */
void sort_by(const lab_table *t, size_t column);
int is_sorted_by(const lab_table *t, size_t column, int is_descending);
/* Give it the focus and press a key. (A row may be further down than the window shows.) */
void activate(nodis_node *n, SDL_Keycode key);
/* Select these (NULL: no more), one after the other; are_selected() is 1 when they are. The names must stay. */
void select_these(lab_table *t, const char *const *names);
int are_selected(void);
/* Type into its search field, over what it has. */
void search_in(lab_table *t, const char *text);
/* Choose this in a dropdown, with the keyboard. */
void choose_in(nodis_node *dropdown, const char *text);
/* Write this in an input, over what it has. */
void write_in(nodis_node *input, const char *text);
/* Copy all of a text view, as the user does: it is in `copied` when is_text_copied says so, a few passes after. */
void copy_text(nodis_node *view);
int is_text_copied(void);
extern char copied[4096];
/* its total is this, as "|2 of 3 models", and its rows show */
int total_has(const lab_table *t, const char *text);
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
/* Do each a few times, and say how long its longest pass took: it must be smooth. What is measured is what the
 * window's thread works (longest_work_ms), in times of a reference that it works just before the act: a busy computer
 * makes both slower (round 5c: jobs-many measured 54.8 ms for "another page of Lab" beside other tests, 23.5 ms alone).
 * A window that freezes is still found on the clock (MAX_PASS_MS). The best time counts. 1 = all are done. */
int all_done(const act *acts, size_t count);
/* An act that makes a pass slow: the window's thread works twice as much in it as a smooth pass may. Its pass must not
 * be smooth: the measure sees a page that is slow, however busy the computer is. */
void slow_pass(int i);

/* ----------------------------------------------------- the neuromz program */

/* Run it with these arguments (NULL: no more), or with a whole list of them, the program's path first; it must go
 * well. The output is valid until the next call. */
const char *cli(const char *a, const char *b, const char *c, const char *d);
const char *cli_run(const char *const *args);
/* (round 6b) the same, with this input (the lines that it reads) */
const char *cli_run_input(const char *const *args, const char *input);
/* the arguments of a command (NULL: no more) in the project `music` of the profile `gpu`, whatever is current */
void run_in_music(const char *const *more);
/* the same in the project `music` of the profile `gpu`, whatever is current */
const char *cli_in_music(const char *a, const char *b, const char *c, const char *d);
/* The program downloads a model of `music` into a file of the test's folder; two files there are the same, to the last
 * bit; and two models are. */
void save_model(const char *model, const char *file);
int same_files(const char *a, const char *b);
int same_models(const char *a, const char *b);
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
