/* talkview.h — a chat with a model: what was said, and the line in which the user writes (talkview.c). */
#ifndef LAB_TALKVIEW_H
#define LAB_TALKVIEW_H

#include "backend/json.h"
#include "backend/running.h"
#include "backend/text.h"
#include "card.h"

typedef struct lab_talkview {
    lab_card card;
    nodis_window *win;
    nodis_node *anew, *end;     /* in its head, while it is open */
    nodis_node *scroll, *said;  /* one under the other */
    nodis_node *hint;           /* while nothing was said */
    nodis_node *answer, *busy;  /* the answer that comes now, or the wait for it */
    nodis_node *input, *send;
    lab_text piece;             /* what that answer has so far */
    lab_text all;               /* the whole conversation, as a text, */
    lab_json lines, messages;   /* and in JSON the lines of the user, and all of it; whole once it is over */
    void (*spoken)(const char *line, void *user); /* the user sent a line, */
    void (*ended)(void *user);                    /* or ends the chat */
    void *user;
    int is_open, waits;         /* the chat; for an answer, */
    int is_heard;               /* which the model has begun with */
    int may_send;
} lab_talkview;

/* Make it; its card is not in the tree yet. */
void lab_talkview_build(lab_talkview *v, nodis_window *win);
/* Free what is not in the tree now: before the window. */
void lab_talkview_free(lab_talkview *v);
/* A line can be sent, when no answer is on its way. */
void lab_talkview_allow(lab_talkview *v, int may_send);
/* A chat begins: nothing was said yet. */
void lab_talkview_begin(lab_talkview *v);
/* A line of the user went to the model. */
void lab_talkview_wait(lab_talkview *v);
void lab_talkview_tell(lab_talkview *v, lab_talk what, const char *text);
/* It is over; what was said stays. */
void lab_talkview_finish(lab_talkview *v);

#endif /* LAB_TALKVIEW_H */
