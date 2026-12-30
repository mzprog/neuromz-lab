/* deletion.h — what a delete of models, saved versions or datasets lists and deletes, from the neuromz program's step
 * (deletion.c): `models delete`, `datasets delete` and `datasets truncate` with --dry-run, or with --yes (round 5e). */
#ifndef LAB_DELETION_H
#define LAB_DELETION_H

#include "change.h"
#include "jsonread.h"
#include "status.h"

/* *out: what the step says (all 0, but is_known, when it says nothing: the command failed before its list). Its texts
 * are held: lab_deletion_let_go ends that. */
void lab_deletion_read(const json *step, lab_change_kind kind, int is_dry, lab_deletion *out);
/* a copy holds its texts again, and lets go of them */
void lab_deletion_hold(lab_deletion *d);
void lab_deletion_let_go(lab_deletion *d);
/* *to is a copy of *from now, and lets go of what it had */
void lab_deletion_set(lab_deletion *to, const lab_deletion *from);

/* bytes in words, with the sign of a delete that frees less than nothing: "-1.5 KiB" */
void lab_deletion_bytes(long long bytes, char *out, size_t n);

#endif /* LAB_DELETION_H */
