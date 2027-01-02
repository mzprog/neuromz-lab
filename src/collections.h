/* collections.h — (round 6d) the collections of a project on a server (capability collections), or those of a folder
 * on this computer (the files NAME.nmzc): texts and their vectors, made by one model, searched by meaning
 * (collections.c). A table of them, with what can be done with each, a button that creates one, and a search box
 * that shows the nearest items with their scores. Each is the neuromz program's command, run by its command layer:
 * `collections list`, `collections create NAME`, `collections add NAME TEXT`, `collections add NAME --file FILE...`
 * (with its progress, as an upload's: the server's collect job is followed to its end), `collections remove NAME
 * ID...` or `--source FILE`, `collections delete NAME` (the server's list first, with what it frees, as for
 * datasets) and `search NAME TEXT --k N [--exact]`. What the user may not do is not offered: reading lists and
 * searches, training adds, creates and removes, and a delete is the collection's owner's, the project's owner's or an
 * admin's. */
#ifndef LAB_COLLECTIONS_H
#define LAB_COLLECTIONS_H

#include "backend/status.h"
#include "changer.h"
#include "deleting.h"
#include "fileforms.h"
#include "table.h"

#include <nodis/nodis.h>

struct lab_app;
struct json;

/* one collection, as `collections list` tells it: its texts whole */
typedef struct lab_coll {
    char *name;     /* here: the file's name without .nmzc */
    char *model;    /* that made its vectors: searched and added to by it alone */
    char *owner;    /* ("" here) */
    char *file;     /* here: the file, whole; "" on a server */
    long long model_version, model_now; /* the version of the model that made the vectors, and its version now */
    long long dim, items, removed, size, index_size, sources, created, changed;
    int indexed;    /* it has an HNSW index: a search goes through it, unless it is exact */
} lab_coll;

/* one that a search found */
typedef struct lab_hit {
    long long id, start, end, line;
    double score;           /* its cosine similarity to the text, -1 to 1 */
    char *text, *source;    /* whole; source "" for a text that was added alone */
} lab_hit;

typedef struct lab_colls {
    struct lab_app *app;
    lab_changer *changer;   /* the page's: it says what became of a change */
    nodis_node *body;       /* all of it, in the page's tab, */
    nodis_node *tab;        /* which has its title with their count: "Collections (3)" */
    nodis_node *bar, *create, *refresh; /* Create… while the user may */
    nodis_node *about;      /* what the list is, or why it is not there */
    lab_table table;
    nodis_node *menu;       /* that of a row */
    nodis_node *finder;     /* the search */
    nodis_node *which, *query, *k, *exact, *go, *found;
    lab_table hits_table;

    lab_coll *all;          /* the list, as it came last */
    size_t count;
    int is_known;           /* it came once */
    char *error;            /* why it did not come the last time; NULL: it did */
    lab_hit *hits;          /* what the last search found, */
    size_t hit_count;
    char *searched;         /* in this collection (NULL: none yet) */

    int is_local;           /* the files of a folder, and not a project's */
    char project[LAB_NAME_SIZE]; /* on a server: whose they are */
    char *folder;           /* here: where they are, whole (NULL: none) */
    char *model;            /* here: the model that the page is about, the file NAME.nmz in the folder (NULL: none):
                               one that is created is made by it */
    char role[32];          /* the user's role in the project */
    int is_reading, is_searching;
    unsigned long long read_at; /* the check of the connection (lab_status's last_checked) that the list is of */
    long long asked_for;        /* (round 6d) the sum of the sizes listed for which the usage was asked again; -1: none */
    char name[LAB_NAME_SIZE];  /* the collection that a menu or a dialog is about */
    lab_deleting deleting;
    lab_fileform files;
} lab_colls;

/* Build it in `parent` (a tab). */
void lab_colls_build(lab_colls *x, struct lab_app *app, lab_changer *changer, nodis_node *parent,
                     const nodis_theme *t);
/* Free it, and what is not in the tree now: before the window (after the backend). */
void lab_colls_free(lab_colls *x);
/* the collections of this project on the server ("": none), or here of this folder, where `model` (NAME.nmz, or
 * NULL) makes those that are created: what was known of others goes */
void lab_colls_open_project(lab_colls *x, const char *project);
void lab_colls_open_folder(lab_colls *x, const char *folder, const char *model);
/* With each status, while it is in front: the list is read again after each check, and the buttons follow the role. */
void lab_colls_show(lab_colls *x, const lab_status *s, const char *role);
/* read the list now */
void lab_colls_refresh(lab_colls *x);
/* Something can be changed now, or not. */
void lab_colls_enable(lab_colls *x, int enabled);
/* The server has collections and the user may read in the project (role), or it is this computer. */
int lab_colls_may(const lab_status *s, const char *role);

/* ---- what the model page's context picker shares (buildview.c) */

/* the collections of `step` (the step of `collections list`), into *out and *count; -1: no memory */
int lab_colls_read(const struct json *step, lab_coll **out, size_t *count);
void lab_colls_free_all(lab_coll *all, size_t count);
/* the words of `collections list`, for a question: here of the folder; *count gets how many */
const char *const *lab_colls_list_words(int is_local, const char *folder, int *count);
/* A collection's name for the program: on a server its name, here its file. */
const char *lab_coll_word(const lab_coll *c, int is_local);
/* the name of the model that made it: here the name of its file (NAME of NAME.nmz), which the collection records */
void lab_coll_model_name(const lab_coll *c, char *out, size_t n);
/* a source as it is shown: here without the folder of the collections when it is in it (the program records the
 * whole path); a part of source */
const char *lab_coll_source_shown(const char *source, const char *folder);
/* it is this model's (MODEL, a version of it MODEL@LABEL, or here the file's NAME) */
int lab_coll_is_of(const lab_coll *c, const char *model);

#endif /* LAB_COLLECTIONS_H */
