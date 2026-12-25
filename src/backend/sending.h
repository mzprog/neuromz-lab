/* sending.h — what a request has of the data, for a training and for a run, as the neuromz program sends it
 * (sending.c). */
#ifndef LAB_SENDING_H
#define LAB_SENDING_H

#include "order.h"
#include "server.h"
#include "upload.h"

/* The server knows all that the order asks for, but for what only `train` has. 0 = ok; -1 = *e: it is too old. */
int lab_check_order(lab_server *v, const lab_order *o, const lab_traits *t, nmzp_error *e);
/* Send what one source needs for such a model: a file, two of them, or nothing for the name of a dataset. *name gets
 * the dataset's. validates: "mnist" is its test set. 0 = ok; -1 = *e. */
int lab_send_data(lab_upload *u, const lab_traits *t, const char *spec, int validates, char *name, size_t n,
                  nmzp_error *e);
/* Count that with what may be sent. */
void lab_expect_data(lab_upload *u, const char *spec, int validates);
/* the columns, windows and images of the data */
void lab_put_selection(nmzp_mw *w, const lab_order *o, int is_diffusion);
/* where it is computed, and how: as asked for, else as the profile says */
void lab_put_device(nmzp_mw *w, const lab_server *v, const lab_config *c, const lab_order *o);
void lab_put_driver(nmzp_mw *w, const lab_server *v, const lab_config *c, const lab_order *o); /* (the last part) */
/* the batch of the queue, and the tags */
void lab_put_queue(nmzp_mw *w, const lab_order *o);

#endif /* LAB_SENDING_H */
