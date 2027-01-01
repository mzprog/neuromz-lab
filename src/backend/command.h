/* command.h — the arguments of the neuromz program's `new`, each with the part of the form that it comes from
 * (command.c). */
#ifndef LAB_COMMAND_H
#define LAB_COMMAND_H

#include <stddef.h>

/* The parts: a layer is its number from 0 on, in the order of the command; an option LAB_PART_OPTION and its number. */
#define LAB_PART_NONE (-1)
#define LAB_PART_SIZE (-2)  /* the numbers of an input, or the steps of a text */
#define LAB_PART_IMAGE (-3) /* the shape of the image beside a text */
#define LAB_PART_NAME (-4)  /* the model's name */
#define LAB_PART_OPTION 100000

typedef struct lab_command {
    char **args;
    int *parts;
    size_t count, room;
    int is_broken; /* there was no memory for all of it */
} lab_command;

/* Add an argument (a copy of it). A command that is all 0 is empty. */
void lab_command_add(lab_command *c, const char *text, int part);
/* Copy the arguments that `keep` wants (NULL: all) behind those of *to. */
typedef int (*lab_keep_fn)(const lab_command *c, size_t i, void *user);
void lab_command_copy(lab_command *to, const lab_command *from, lab_keep_fn keep, void *user);
/* Put another text in the place of the i-th. */
void lab_command_replace(lab_command *c, size_t i, const char *text);
/* where this argument is; c->count: nowhere */
size_t lab_command_find(const lab_command *c, const char *text);
/* Read the escapes in the texts that a model writes, as the neuromz program does with a command that is typed: until
 * then they are as the user wrote them. */
void lab_command_read_texts(lab_command *c);
/* the same with one text, in its place (the layer's reading, nmzc_text_unescape); 0: no memory, and it is as it was */
int lab_text_unescape(char *text);
/* (round 6c) a text that the user typed, as the neuromz program reads it (`\n` a line break, `\\` a backslash: the
 * layer's nmzc_text_unescape), malloc'd (*n, if not NULL: its bytes); NULL: no memory */
char *lab_typed_text(const char *typed, size_t *n);
/* It is empty then. */
void lab_command_free(lab_command *c);

/* a model to make, as `new ... --name NAME [--overwrite]` */
typedef struct lab_wish {
    lab_command command; /* the rest of it */
    char *name;          /* whole, as it was typed; NULL or "": none was given */
    int overwrite;
    int is_local;        /* a file of this computer, NAME.nmz in this folder, where relative paths begin, too */
    char *folder;        /* (NULL is "") */
} lab_wish;

/* a copy of all of it; its command may be broken (and is, when there is no memory for the rest) */
void lab_wish_copy(lab_wish *to, const lab_wish *from);
/* the same of texts: a copy of each; its command is broken when there is no memory for one */
void lab_wish_set(lab_wish *w, const char *name, const char *folder);
/* It is empty then. */
void lab_wish_free(lab_wish *w);

#endif /* LAB_COMMAND_H */
