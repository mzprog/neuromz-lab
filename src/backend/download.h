/* download.h — a server's model, or the output of a job, into a file of this computer (download.c). */
#ifndef LAB_DOWNLOAD_H
#define LAB_DOWNLOAD_H

#include "config.h"

typedef struct lab_download {
    char name[LAB_NAME_SIZE];
    const char *path;      /* whole (the backend's copy has it after itself) */
    int is_output;         /* the name is a job's: its rows, and not a model */
    int without_optimizer; /* without the state that a later training continues from */
} lab_download;

/* How far it is, in bytes of this many; not 0: it shall stop. */
typedef int (*lab_download_fn)(long long done, long long size, void *user);

/* Download it over a connection of its own, as the neuromz program's `save` and `jobs output --out`: into
 * PATH.part, checked, and then PATH is replaced. What a download that broke off or was stopped has written stays there,
 * and the next one goes on from it. 0 = ok; -1 = *err says why not (whole, to free). */
int lab_download_run(const lab_config *c, const lab_download *d, lab_download_fn fn, void *user, char **err);

#endif /* LAB_DOWNLOAD_H */
