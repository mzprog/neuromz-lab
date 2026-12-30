/* subject.h — the model that the Train or the Run page is about: how it is chosen, among the models of the project in
 * use and their versions or as a file of this computer; what is known of it; and the way back (subject.c). */
#ifndef LAB_SUBJECT_H
#define LAB_SUBJECT_H

#include "backend/status.h"
#include "backend/training.h"
#include "chooser.h"
#include "entry.h"
#include "pages.h"

struct lab_app;

typedef struct lab_subject {
    struct lab_app *app;
    lab_page page;       /* that it is on */
    nodis_node *way;     /* the way back: "Models › xor › Train", with these two buttons */
    nodis_node *back, *to_model; /* (the second one while a model is chosen) */
    lab_entry model, version, file; /* the last one on this computer, in place of the other two */
    lab_chooser models, versions;
    /* The user chose another one: what is known is about that already. */
    void (*changed)(void *user);
    /* What an empty field stands for has to be shown again; m NULL: the model is not known. */
    void (*defaults)(const lab_model *m, void *user);
    void *user;

    char *chosen;         /* NAME or NAME@LABEL, whole (round 5d: char[LAB_NAME_SIZE], which cut a longer one); NULL or "":
                           * the loaded one */
    char *current;        /* that one, or the path of the file: what is known is about it */
    const char *profile; /* held (lab_hold; round 5c: 63 bytes) */
    char project[LAB_NAME_SIZE];
    int is_local;
    lab_command datasets;    /* those of the project, */
    int knows_datasets;      /* if they are known */
    lab_traits traits;       /* the model's, */
    int knows_model;         /* if they are known, */
    char *refusal;           /* or why the server does not tell them, whole; NULL: it does not refuse */
} lab_subject;

/* The way back goes into the page's head, and the fields into this row of them. */
void lab_subject_build(lab_subject *x, struct lab_app *app, lab_page page, nodis_node *head, nodis_node *fields);
/* Free what is not in the tree now: before the window. */
void lab_subject_free(lab_subject *x);

int lab_subject_is_connected(const lab_subject *x);
/* the one that it is: NAME or NAME@LABEL, or the path of a file, whole, to free; "": none is chosen; NULL: there is no
 * memory for it */
char *lab_subject_name(const lab_subject *x);
/* the model that it needs to know, whole, and the folder of its file (both held: lab_hold; the caller lets go of them) */
void lab_subject_wants(const lab_subject *x, const char **model, const char **folder);
/* the project's model of this name, as the server lists it; NULL: there is none, or it is not known */
const lab_stored *lab_subject_find(const lab_subject *x, const char *name);
/* What the backend checks a command with: all but the command. */
void lab_subject_read(const lab_subject *x, lab_training *t);
/* a path that depends on the folder where the program runs */
int lab_subject_is_relative(const lab_subject *x, const char *text);
/* The program's whole command, to free, and what to write over it into *title (whole, to free; what it had is freed;
 * title NULL: not wanted): `is_relative` adds the folder it holds in. */
char *lab_subject_command(const lab_subject *x, const char *word, const lab_command *c, int is_relative, char **title);

/* Another profile or project is used than before, with other models. */
int lab_subject_is_other(const lab_subject *x, const lab_status *s);
/* Then nothing is known any more. */
void lab_subject_forget(lab_subject *x, const lab_status *s);
/* Learn what the status tells while the page shows. What is new is a sum of: */
#define LAB_SUBJECT_MODEL 1
#define LAB_SUBJECT_DATASETS 2
int lab_subject_learn(lab_subject *x, const lab_status *s);
/* It is this model now (NAME, NAME@LABEL, or the path of a file); "": it stays as it is. */
void lab_subject_choose(lab_subject *x, const char *model);

#endif /* LAB_SUBJECT_H */
