/* layerform.h — the layers of a new model, to add, to edit, to move, to repeat and to delete (layerform.c). */
#ifndef LAB_LAYERFORM_H
#define LAB_LAYERFORM_H

#include "card.h"
#include "entry.h"
#include "spec.h"

struct lab_layerform;

/* the layers in one place of the model */
typedef struct lab_layerlist {
    struct lab_layerform *form;
    lab_layers_at at;
    lab_card card;
    nodis_node *rows;  /* for each layer a node: its button, and under it what is wrong, and the form if it is chosen */
    nodis_node *add, *menu;
} lab_layerlist;

typedef struct lab_layerform {
    nodis_window *win;
    lab_spec *spec;
    lab_layerlist lists[LAB_LAYERS_AT_COUNT];
    lab_layers_at at;    /* the chosen layer: the list, */
    size_t chosen;       /* and its place there, */
    int is_chosen;       /* if there is one */
    int adds_inside;     /* the open menu adds to it, not after it */
    lab_field number;    /* the first of its fields */
    lab_entry entries[1 + LAB_LAYER_FIELDS];
    int entry_count;
    nodis_node *up, *down, *times, *repeat, *inside, *remove; /* its buttons */
    int faulty;          /* the layer that something is wrong with, counted over all lists; -1: none */
    char *why;           /* why, whole (round 5c: char[1000]); NULL: nothing */
    int64_t vocabulary[LAB_MODEL_KIND_COUNT]; /* the outputs that the last model of the kind needed, for a new one */
    lab_entry_fn changed;
    void *user;
} lab_layerform;

/* Make the lists: one or three of them show in parent. changed(user) is called after each change of the user's. */
void lab_layerform_build(lab_layerform *f, nodis_node *parent, nodis_window *win, lab_spec *spec, lab_entry_fn changed,
                         void *user);
/* Free what is not in the tree now: before the window. */
void lab_layerform_free(lab_layerform *f);
/* The model is another one: show its layers, none of them chosen. */
void lab_layerform_reset(lab_layerform *f);
/* Say what is wrong with a layer, counted over all lists; layer -1: with none. */
void lab_layerform_say(lab_layerform *f, int layer, const char *why);
/* what a layer is called, counted over all lists: "Layer 2 of the image" */
void lab_layerform_name(const lab_layerform *f, int layer, char *out, size_t n);
/* A text model needs so many outputs: its output layer gets them, if it had as many as the last one needed. 1 = it did,
 * and the model is another one now. */
int lab_layerform_follow(lab_layerform *f, int64_t outputs);
/* The model is valid: its output layer has as many as it needs. */
void lab_layerform_learn(lab_layerform *f);

#endif /* LAB_LAYERFORM_H */
