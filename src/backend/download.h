/* download.h — a server's model into a file of this computer (download.c). */
#ifndef LAB_DOWNLOAD_H
#define LAB_DOWNLOAD_H

#include "config.h"

typedef struct lab_download {
    char model[130], path[1024];
    int without_optimizer; /* without the state that a later training continues from */
} lab_download;

/* How far it is, in bytes of this many; not 0: it shall stop. */
typedef int (*lab_download_fn)(long long done, long long size, void *user);

/* Download it over a connection of its own, as the neuromz program's `save`: into PATH.part, checked, and then PATH is
 * replaced. What a download that broke off or was stopped has written stays there, and the next one goes on from it.
 * 0 = ok; -1 = err says why not. */
int lab_download_run(const lab_config *c, const lab_download *d, lab_download_fn fn, void *user, char *err,
                     size_t errn);

#endif /* LAB_DOWNLOAD_H */
