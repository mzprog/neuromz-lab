/* waited.h — a plan that runs, as Lab shows it and as the neuromz program's `jobs wait` does at the same time
 * (waited.c). */
#ifndef LAB_WAITED_H
#define LAB_WAITED_H

#include <nodis/nodis.h>

/* Train the model `slow` in a plan of three stages, in the project in use. */
void start_plan(void);
/* `jobs wait slow`; it has ended; all that it said */
void start_waiting(void);
int has_waited(void);
const char *waited_text(void);
/* Keep what lab_live_show shows there of the plan now. */
void note_live(const nodis_node *body);
/* What was kept is what `jobs wait` said. */
void compare_with_wait(void);

#endif /* LAB_WAITED_H */
