/* sources.h — what the neuromz program's `train` takes as data: files, patterns, lists, folders, and the names that
 * stand for data sets (sources.c). */
#ifndef LAB_SOURCES_H
#define LAB_SOURCES_H

#include <stddef.h>

typedef struct lab_sources {
    char **all;  /* files, or names */
    int *parts;  /* of the form that each comes from */
    size_t count, room;
} lab_sources;

/* Add what one of them names: a file, a pattern ("day*.csv"), "@LIST" for the lines of a file, a folder for its files,
 * or a name as it is. 0 = ok; -1 = why says why not. */
int lab_sources_add(lab_sources *s, const char *spec, int part, char *why, size_t n);
/* Add one file, or a name as it is; of a pattern and a folder nothing is read. */
int lab_sources_name(lab_sources *s, const char *spec, int part, char *why, size_t n);
void lab_sources_free(lab_sources *s);

/* the last part of a path */
const char *lab_source_file_name(const char *path);
/* by its name */
int lab_source_is_csv(const char *path);
/* the version of a .nmzd file; 0: it is none */
int lab_source_nmzd(const char *path);
int lab_source_is_file(const char *path);

/* what a name stands for besides a file */
typedef enum lab_source_kind {
    LAB_SOURCE_FILE = 0,
    LAB_SOURCE_IDX,    /* images and their labels, each a file: "mnist", or the images' */
    LAB_SOURCE_CIFAR   /* "cifar10" */
} lab_source_kind;

lab_source_kind lab_source_kind_of(const char *spec);
/* The two files of the first of these. `validates`: "mnist" is its test set then. 0 = both are there; -1 = why says
 * which is not. */
int lab_source_idx(const char *spec, int validates, char *images, char *labels, size_t each, char *why, size_t n);
/* the files of the second (up to 5); returns how many; 0 = why says which is not there */
int lab_source_cifar(const char *spec, int validates, char paths[5][1024], char *why, size_t n);

#endif /* LAB_SOURCES_H */
