/* result.c — what came of a run. */
#include "running.h"

#include <stdlib.h>

void lab_result_free(lab_result *r) {
    if (!r) return;
    free(r->text);
    free(r->notes);
    free(r->files);
    free(r->numbers);
    free(r->confusion);
    free(r->class_names);
    free(r);
}
