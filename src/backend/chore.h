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
    LAB_CHORE_PACK,         /* `pack FILE.csv` */
    LAB_CHORE_COLLECT       /* (round 6d) `collections add NAME --file FILE... [--chunk N] [--overlap N]`: the files
                               are cut into chunks, and each becomes an item; on a server its collect job does that, and
                               is followed to its end. Here NAME is the collection's file, and `model` the model's */
} lab_chore_kind;

typedef struct lab_chore {
    lab_chore_kind kind;
    char project[LAB_NAME_SIZE];  /* of the server; "": the one in use */
    int is_local;      /* an import: here, and not by the server */
    lab_command files; /* what is read: for datasets as `train` takes them, else one */
    char format[8];    /* of the datasets: "csv", "nmzd", "text"; "": each by its file */
    int with_images;   /* the images that the CSV files name go with them, as for a model that reads images */
    const char *name;  /* of the model, whole as it was typed; NULL or "": after its file */
    int overwrite;     /* one of this name, or the file that is written */
    const char *path;  /* the file that is written here; NULL: none */
    int header;        /* of the CSV: 1 or 0; -1: as it looks */
    char delimiter[8]; /* "": as it looks */
    const char *wide;  /* the columns that keep 64 bits: their names or numbers, "auto" or "digits"; NULL or "": none */
    const char *model; /* (round 6d) here, the file of the collection's model; NULL or "": none */
    long long chunk, overlap; /* (round 6d) of a collection's files, in tokens; 0: the settings' (the server's, or
                                 here client.conf's collections.chunk_tokens and collections.chunk_overlap) */
} lab_chore; /* (its texts are the asker's: a copy has its own, whole, and "" for NULL) */

/* what came of it */
typedef struct lab_chored {
    char name[LAB_NAME_SIZE]; /* of the dataset (when it is one) or the model */
    char *text;     /* what to tell: a line for each file; to free */
    long long added; /* (round 6d) the items that the files of a collection became */
} lab_chored;

/* a copy of all of it, to free with lab_chore_free; NULL: no memory */
lab_chore *lab_chore_copy(const lab_chore *x);
void lab_chore_free(lab_chore *x);
/* The name that a model gets from its file's name, or its folder's, as the neuromz program gives it; "": none can be
 * made of it. is_import: the ending goes, whatever it is, but not a folder's. */
void lab_chore_model_name(const char *path, int is_import, char *out, size_t n);
/* Do it by the neuromz program's command for it, with this login (for a server, in x's project or else c's). calls
 * hear how far the files are, and may stop it. 0 = ok; -1 = *err says why not (whole, to free) (out->text has then what else there is to
 * tell). */
struct lab_layer_calls; /* (layer.h: only the backend sees the layer) */
int lab_chore_run(const lab_config *c, const lab_chore *x, const struct lab_layer_calls *calls, lab_chored *out, char **err);

#endif /* LAB_CHORE_H */
