/* upload.h — files of this computer as datasets of a server, as the neuromz program sends them (upload.c). */
#ifndef LAB_UPLOAD_H
#define LAB_UPLOAD_H

#include "config.h"
#include "server.h"
#include "status.h"

/* It is told now and then; not 0: it shall stop. */
typedef int (*lab_sent_fn)(const lab_sent *s, void *user);

/* a dataset that a file is now */
typedef struct lab_sent_name {
    char name[200];
    char *file;
} lab_sent_name;

typedef struct lab_upload {
    lab_server *v;
    lab_sent_fn fn;
    void *user;
    int compress, level; /* as the profile says */
    lab_sent sent;       /* its count and size: of all files that may be sent */
    lab_sent_name *names;
    size_t name_count;
    int stopped;
    long long before;       /* the bytes of the files before this one, */
    long long moved;        /* and those that went over the connection, */
    unsigned long long sending_ms; /* in this time */
} lab_upload;

/* The server is connected. */
void lab_upload_init(lab_upload *u, lab_server *v, const lab_config *c, lab_sent_fn fn, void *user);
void lab_upload_free(lab_upload *u);
/* Count a file with those that may be sent. */
void lab_upload_expect(lab_upload *u, const char *path);

/* Send a file as a dataset of this format, if the server does not have these bytes; *name gets the dataset's name.
 * labels: the dataset with the labels of these images, or NULL. When the connection is lost, it is made again, and the
 * upload goes on where it was. 0 = ok; -1 = *e says why not. */
int lab_upload_file(lab_upload *u, const char *path, const char *format, const char *labels, char *name, size_t n,
                    nmzp_error *e);
/* The same for the CSV of a model that reads or draws images: its images go before it. */
int lab_upload_images(lab_upload *u, const char *path, char *name, size_t n, nmzp_error *e);
/* Send a model file (`load FILE`) as the model `name`. *was_there: the server has just this file under that name, and
 * nothing is sent. overwrite: it may take the place of another one. save: where it is kept, as the profile says. */
int lab_upload_model(lab_upload *u, const char *path, const char *name, int overwrite, const char *save,
                     int *was_there, nmzp_error *e);
/* Send one of the files that an import reads, for the model `name`, but for what the server holds of it. */
int lab_upload_part(lab_upload *u, const char *path, const char *name, char hex[65], long long *size, nmzp_error *e);
/* Tell how far it is; 1 = it shall stop, and *e says so. */
int lab_upload_tell(lab_upload *u, lab_sent_state state, nmzp_error *e);
/* A server's message with the files in the place of the datasets that they are there. */
void lab_upload_name_files(const lab_upload *u, char *text, size_t n);

#endif /* LAB_UPLOAD_H */
