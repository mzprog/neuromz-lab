/* question.h — (round 6a) one of the neuromz program's commands that the UI asks for, and reads what it says: run by the
 * command layer as the program runs it, with the step object of `--json` for the UI (question.c). `tokenize`,
 * `show vocab --full`, `vocab remove`, `batch pause`, `status MODEL --export`, `project set`... */
#ifndef LAB_QUESTION_H
#define LAB_QUESTION_H

#include <stddef.h>

typedef struct lab_question {
    const char *const *words; /* the command, from its first word on */
    int count;
    const char *model;   /* -m: a model of the project, or here the file NAME(.nmz) in `folder`; NULL or "": none */
    const char *folder;  /* (here) where relative paths begin; NULL is "" */
    const char *project; /* on a server, the project ("" or NULL: the one in use) */
    int is_local;        /* it is done here, and not by a server */
    int saves;           /* here: the model is written to its file afterwards (the command changed it) */
} lab_question;

/* a copy of it that has its own texts, whole; NULL: no memory */
lab_question *lab_question_copy(const lab_question *q);
void lab_question_free(lab_question *q);

#endif /* LAB_QUESTION_H */
