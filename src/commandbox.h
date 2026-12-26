/* commandbox.h — the neuromz program's command for what a page's form has, under the form (commandbox.c). */
#ifndef LAB_COMMANDBOX_H
#define LAB_COMMANDBOX_H

#include <nodis/nodis.h>

typedef struct lab_command_box {
    nodis_window *win;
    nodis_node *box, *title, *text;
    nodis_node *foot;             /* it is the first in the page's foot; */
    nodis_node *content, *before; /* in a low page, here in what scrolls (NULL: at its end) */
    char *line;
    double width, most;           /* of the text; and how high it gets in the foot */
    int is_low;
} lab_command_box;

/* Make it for this page: it is in its foot already. */
void lab_command_box_build(lab_command_box *b, nodis_window *win, nodis_node *page, nodis_node *foot,
                           nodis_node *content, nodis_node *before);
void lab_command_box_free(lab_command_box *b);
/* Show this command; NULL: there was no memory for it. */
void lab_command_box_show(lab_command_box *b, const char *line);

#endif /* LAB_COMMANDBOX_H */
