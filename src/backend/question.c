/* question.c — (round 6a) a command that the UI asks for: its copy. It is run in backend.c. */
#include "question.h"

#include "text.h"

#include <stdlib.h>
#include <string.h>

lab_question *lab_question_copy(const lab_question *q) {
    lab_question *c = calloc(1, sizeof *c);
    char **words = calloc((size_t)(q->count > 0 ? q->count : 0) + 1, sizeof *words);
    char *model = NULL, *folder = NULL, *project = NULL;
    int i, ok = c && words;
    for (i = 0; ok && i < q->count; i++) ok = lab_copy_text(&words[i], q->words[i] ? q->words[i] : "");
    ok = ok && lab_copy_text(&model, lab_or_none(q->model)) && lab_copy_text(&folder, lab_or_none(q->folder)) &&
         lab_copy_text(&project, lab_or_none(q->project));
    if (!ok) {
        for (i = 0; words && i < q->count; i++) free(words[i]);
        free(words);
        free(model);
        free(folder);
        free(project);
        free(c);
        return NULL;
    }
    *c = *q;
    c->words = (const char *const *)words;
    c->model = model;
    c->folder = folder;
    c->project = project;
    return c;
}

void lab_question_free(lab_question *q) {
    int i;
    if (!q) return;
    for (i = 0; i < q->count; i++) free((char *)q->words[i]);
    free((void *)q->words);
    free((char *)q->model);
    free((char *)q->folder);
    free((char *)q->project);
    free(q);
}
