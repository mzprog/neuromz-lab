/* runpage.h — what the tests of the Run page have in common: what a user does there, and what it says (runpage.c). */
#ifndef LAB_RUNPAGE_H
#define LAB_RUNPAGE_H

#include "made.h"

typedef enum what {
    END = 0,
    WAY,     /* the radio with this name */
    GIVEN,   /* the text or the numbers */
    DATA,    /* a file of the test's folder, by its name; "=x": x as it is */
    DATASET, /* chosen from the server's */
    TYPE,    /* into the field with this name; one that is a path: of a file in the test's folder, as "%/x" always is */
    CHOOSE,  /* in the dropdown with this name */
    MORE,    /* into the field beside a choice */
    TICK     /* the checkbox */
} what;

typedef struct deed {
    what what;
    const char *where, *value;
} deed;

#define DEEDS(name, ...) static const deed name[] = {__VA_ARGS__, {END, NULL, NULL}}
/* what `new` gets for a model */
#define MODEL(name, ...) static const char *const name[] = {__VA_ARGS__, "--seed", "3", NULL}

lab_run_page *page(void);
lab_entry *field_of(const char *name);
/* Do them, one after the other, each when the window has shown what the one before did. */
void start_deeds(const deed *all);
int are_deeds_done(void);
int is_checked(void);
/* they are done, and the form is checked since */
int is_done(void);
int may_run(void);
void copy_command(void);
void press_run(void);
int is_running(void);
int is_over(void);
/* the newest result */
const lab_outcome *last(void);
/* the form is as at first */
void clear_form(void);
/* a table, rows of numbers, a text, images and a vocabulary, in the test's folder */
void with_files(void);
nodis_node *button_of(nodis_node *row, const char *text);

/* the form is wrong with these */
typedef struct mistake {
    const char *model;
    const deed *deeds;
    const char *field;  /* it is said beside this one: "given", "data", or a field's name */
    const char *why;    /* it begins or goes on like this */
    int is_only_here;   /* the program is not asked */
} mistake;

/* what is said beside it, where the user sees it */
const char *said_beside(const char *field);

#endif /* LAB_RUNPAGE_H */
