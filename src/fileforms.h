/* fileforms.h — the dialogs for files of this computer: they are uploaded as datasets or as a model, a model of another
 * program is imported, a CSV is packed (fileforms.c). */
#ifndef LAB_FILEFORMS_H
#define LAB_FILEFORMS_H

#include "backend/chore.h"

struct lab_app;

/* who opened one */
typedef struct lab_fileform {
    struct lab_app *app;
    char project[LAB_NAME_SIZE]; /* where the files go; "": to the one in use */
    /* It went well: `text` says so. (Not when it was closed before that.) */
    void (*done)(void *user, const lab_chored *out, const char *text);
    void *user;
    char *written; /* the file that it has written here, whole; NULL: none yet */
    int is_import;
} lab_fileform;

typedef enum lab_fileform_kind {
    LAB_FILEFORM_DATASETS = 0,
    LAB_FILEFORM_MODEL,
    LAB_FILEFORM_IMPORT,      /* by the server */
    LAB_FILEFORM_IMPORT_HERE, /* into a file */
    LAB_FILEFORM_PACK,
    LAB_FILEFORM_COUNT
} lab_fileform_kind;

/* (x stays where it is while the dialog is open.) */
void lab_fileform_open(lab_fileform *x, lab_fileform_kind kind);
void lab_fileform_free(lab_fileform *x);

#endif /* LAB_FILEFORMS_H */
