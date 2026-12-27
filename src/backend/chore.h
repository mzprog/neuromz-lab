/* chore.h — something that is done once with files of this computer, beside all else: they are sent to the project in
 * use as datasets or as a model, a model of another program is imported, a CSV becomes a .nmzd (chore.c). */
#ifndef LAB_CHORE_H
#define LAB_CHORE_H

#include "command.h"
#include "config.h"
#include "training.h"

typedef enum lab_chore_kind {
    LAB_CHORE_DATASETS = 0, /* `datasets upload FILE...` */
    LAB_CHORE_MODEL,        /* `load FILE`: it becomes the server's model that is named after it */
    LAB_CHORE_IMPORT,       /* `import FILE|DIR [--name NAME] [--overwrite]`, or here `import FILE|DIR -o FILE` */
    LAB_CHORE_PACK          /* `pack FILE.csv` */
} lab_chore_kind;

typedef struct lab_chore {
    lab_chore_kind kind;
    char project[65];  /* of the server; "": the one in use */
    int is_local;      /* an import: here, and not by the server */
    lab_command files; /* what is read: for datasets as `train` takes them, else one */
    char format[8];    /* of the datasets: "csv", "nmzd", "text"; "": each by its file */
    int with_images;   /* the images that the CSV files name go with them, as for a model that reads images */
    char name[80];     /* of the model; "": after its file */
    int overwrite;     /* one of this name, or the file that is written */
    char path[1024];   /* the file that is written here */
    int header;        /* of the CSV: 1 or 0; -1: as it looks */
    char delimiter[8]; /* "": as it looks */
    char wide[400];    /* the columns that keep 64 bits: their names or numbers, "auto" or "digits"; "": none */
} lab_chore;

/* what came of it */
typedef struct lab_chored {
    char name[200]; /* of the dataset (when it is one) or the model */
    char *text;     /* what to tell: a line for each file; to free */
} lab_chored;

/* a copy of all of it, to free with lab_chore_free; NULL: no memory */
lab_chore *lab_chore_copy(const lab_chore *x);
void lab_chore_free(lab_chore *x);
/* The name that a model gets from its file's name, or its folder's, as the neuromz program gives it; "": none can be
 * made of it. is_import: the ending goes, whatever it is, but not a folder's. */
void lab_chore_model_name(const char *path, int is_import, char *out, size_t n);
/* Do it by the neuromz program's command for it, with this login (for a server, in x's project or else c's). calls
 * hear how far the files are, and may stop it. 0 = ok; -1 = err says why not (out->text has then what else there is to
 * tell). */
struct lab_layer_calls; /* (layer.h: only the backend sees the layer) */
int lab_chore_run(const lab_config *c, const lab_chore *x, const struct lab_layer_calls *calls, lab_chored *out, char *err,
                  size_t errn);

#endif /* LAB_CHORE_H */
