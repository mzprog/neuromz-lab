/* result.c — what came of a run. */
#include "running.h"

#include <stdlib.h>
#include <string.h>

void lab_result_clear(lab_result *r) {
    size_t i;
    for (i = 0; i < r->file_count; i++) free(r->files[i].bytes);
    free(r->text);
    free(r->notes);
    free(r->files);
    free(r->numbers);
    free(r->confusion);
    free(r->class_names);
    free(r->given);
    free(r->output);
    free(r->table);
    memset(r, 0, sizeof *r);
}

void lab_result_free(lab_result *r) {
    if (!r) return;
    lab_result_clear(r);
    free(r);
}
