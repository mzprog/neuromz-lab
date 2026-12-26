/* sourcelist.h — a list of data in a form: a line for each file, pattern, folder or dataset of the server
 * (sourcelist.c). */
#ifndef LAB_SOURCELIST_H
#define LAB_SOURCELIST_H

#include "backend/command.h"
#include "chooser.h"

#include <nodis/nodis.h>

typedef struct lab_sourcelist lab_sourcelist;

typedef struct lab_sourcerow {
    lab_sourcelist *list;
    nodis_node *view, *input, *remove, *problem;
} lab_sourcerow;

struct lab_sourcelist {
    nodis_window *win;
    nodis_node *view, *rows, *empty;
    nodis_node *add_files, *add_name;
    lab_chooser datasets; /* while the server has some */
    lab_sourcerow **all;
    size_t count, room, most;
    const char *nothing; /* what holds while it is empty */
    const char *hint;   /* in an empty line */
    void (*changed)(void *user);
    void *user;
};

/* Make it in parent. most: so many lines at most. nothing: what holds while there is none. */
void lab_sourcelist_build(lab_sourcelist *l, nodis_node *parent, nodis_window *win, const char *nothing,
                          const char *hint, size_t most, void (*changed)(void *user), void *user);
/* Free what is not in the tree now: before the window. */
void lab_sourcelist_free(lab_sourcelist *l);
/* what it has, in this command (which is empty): "" for an empty line */
void lab_sourcelist_read(const lab_sourcelist *l, lab_command *c);
void lab_sourcelist_add(lab_sourcelist *l, const char *text);
void lab_sourcelist_clear(lab_sourcelist *l);
/* Offer the datasets of the server, by these names (they are copied). */
void lab_sourcelist_offer(lab_sourcelist *l, const lab_command *names);
/* Whether files of this computer can be chosen: a user who only reads cannot send any. */
void lab_sourcelist_allow_files(lab_sourcelist *l, int allowed);
/* Let it be changed, or not. */
void lab_sourcelist_enable(lab_sourcelist *l, int enabled);
/* Say what is wrong with the i-th, or (LAB_SOURCES_NONE) that there is none; every other one is right. */
#define LAB_SOURCES_NONE (-1)
void lab_sourcelist_say(lab_sourcelist *l, int i, const char *problem);

#endif /* LAB_SOURCELIST_H */
