/* spec.h — a new model as the user writes it in the form: its kind, its input, its layers and the options, and the
 * command `new` of the neuromz program that says the same (spec.c). What there is to choose is in tables, which the
 * form is made of: every layer and every option that the command takes. */
#ifndef LAB_SPEC_H
#define LAB_SPEC_H

#include "backend/command.h"
#include "backend/text.h"

#include <stddef.h>

/* the kinds of models, as `help new` lists them */
typedef enum lab_model_kind {
    LAB_MODEL_NUMBERS = 0,
    LAB_MODEL_IMAGE,
    LAB_MODEL_SERIES,
    LAB_MODEL_TEXT,
    LAB_MODEL_JOIN,      /* an image and a text, joined: it writes text */
    LAB_MODEL_DIFFUSION, /* the same, and it draws */
    LAB_MODEL_KIND_COUNT
} lab_model_kind;

/* where layers are, in the order of the command */
typedef enum lab_layers_at {
    LAB_LAYERS_IMAGE = 0, /* the image's, before the join */
    LAB_LAYERS_TEXT,      /* the text's */
    LAB_LAYERS_MAIN,      /* all of them, or those after the join */
    LAB_LAYERS_AT_COUNT
} lab_layers_at;

/* ------------------------------------------------------------- the tables */

typedef enum lab_field_type {
    LAB_FIELD_END = 0, /* there are no more */
    LAB_FIELD_TEXT,
    LAB_FIELD_CHOICE,
    LAB_FIELD_FLAG,
    LAB_FIELD_FILE,    /* the path of a file, */
    LAB_FIELD_SAVE,    /* and of one that is written */
    LAB_FIELD_LINES    /* several texts, one in each line */
} lab_field_type;

/* one of a choice. (With value NULL there are no more.) */
typedef struct lab_choice {
    const char *value, *text;
    const char *more;    /* a further value that belongs to it, by its name; NULL: none does */
    const char *written; /* what is before that in the command */
} lab_choice;

typedef struct lab_field {
    lab_field_type type;
    const char *key;     /* as in the command: "k" of k=3, "--lr"; "": the value stands alone */
    const char *label;
    const char *hint;    /* what holds when it is empty, or how it is written */
    const lab_choice *choices;
    const char *initial; /* what a new layer has there; NULL: nothing */
    const char *group;   /* an option: under which it shows */
    unsigned kinds;      /* an option: the models that take it, a bit for each */
} lab_field;

#define LAB_LAYER_FIELDS 6

typedef enum lab_layer_kind {
    LAB_LAYER_DENSE = 0,
    LAB_LAYER_CONV,
    LAB_LAYER_POOL,
    LAB_LAYER_PATCH,
    LAB_LAYER_PROJ,
    LAB_LAYER_EMBED,
    LAB_LAYER_BLOCK,
    LAB_LAYER_RNN,
    LAB_LAYER_LSTM,
    LAB_LAYER_GRU,
    LAB_LAYER_BN,
    LAB_LAYER_DROPOUT,
    LAB_LAYER_RES,
    LAB_LAYER_LAST,
    LAB_LAYER_MEAN,
    LAB_LAYER_UNPATCH,
    LAB_LAYER_OUT,       /* of text */
    LAB_LAYER_IMAGE_OUT,
    LAB_LAYER_KIND_COUNT
} lab_layer_kind;

typedef struct lab_layer_type {
    const char *name;
    const char *tag;     /* the word after its number: "conv"; "" for a dense layer and a block */
    const char *number;  /* what that number is; NULL: it has none (res) */
    lab_field fields[LAB_LAYER_FIELDS + 1];
    unsigned kinds[LAB_LAYERS_AT_COUNT]; /* the models that take it there, a bit for each */
} lab_layer_type;

extern const lab_layer_type lab_layer_types[LAB_LAYER_KIND_COUNT];
extern const lab_field lab_options[]; /* to one of type LAB_FIELD_END */
#define LAB_OPTION_COUNT 43

/* "Numbers", ...; what its input is: "Image, as CHANNELSxHEIGHTxWIDTH" */
const char *lab_model_kind_name(lab_model_kind kind);
const char *lab_model_input_name(lab_model_kind kind);
int lab_model_has_join(lab_model_kind kind);

/* ----------------------------------------------------------- what is written */

/* a field's: a flag has "1" or "" */
typedef struct lab_value {
    const char *text, *more; /* held (lab_hold): whole, of any length; NULL is "" (round 5c: 31 and 23 bytes) */
} lab_value;

/* an option's: whole, as it was typed or read (lab_option_value_set); NULL: "" */
typedef struct lab_option_value {
    char *text, *more;
} lab_option_value;

typedef struct lab_spec_layer {
    lab_layer_kind kind;
    int depth;       /* how many res( … ) it is in: their layers follow them */
    const char *number; /* held (lab_hold), whole; NULL is "" (round 5c: 23 digits, and a longer one was cut) */
    lab_value values[LAB_LAYER_FIELDS];
} lab_spec_layer;

typedef struct lab_spec_layers {
    lab_spec_layer *all;
    size_t count, room;
} lab_spec_layers;

/* a kind of model keeps what was written while another is chosen */
typedef struct lab_spec_body {
    const char *size;  /* the input: "2", "1x28x28", "64x4", or a text's length (held: lab_hold; NULL is "") */
    const char *image; /* the shape of the image beside a text (the same; round 5c: both kept 31 characters) */
    int image_first; /* before the text */
    lab_spec_layers layers[LAB_LAYERS_AT_COUNT];
} lab_spec_body;

typedef struct lab_spec {
    lab_model_kind kind;
    lab_spec_body bodies[LAB_MODEL_KIND_COUNT];
    lab_option_value options[LAB_OPTION_COUNT]; /* in the order of lab_options */
    int lacks_bpe_rules; /* (round 6a) a server without vocab-review: --digits ... --require are not offered, nor sent */
} lab_spec;

/* Fill it with a small model of each kind. 0 = ok; -1 = there is no memory (it can be freed then). */
int lab_spec_init(lab_spec *s);
void lab_spec_free(lab_spec *s);

/* The command that the model is made with, without its name; its layers are counted over all lists. */
void lab_spec_command(const lab_spec *s, lab_command *c);
/* Take the model that a command says in the place of what is there. 0 = ok; -1 = why says what it has that is not
 * known here, and nothing has changed. */
int lab_spec_read(lab_spec *s, const lab_command *c, char **why);
/* a layer as the command has it: "8:conv:k=3"; "res(" (into out, whole; out->is_broken: no memory) */
void lab_spec_write_layer(const lab_spec_layer *x, lab_text *out);
/* The command as a line for the neuromz program, "new 2 4 1 --name xor", as its own prompt takes it, and a shell, too,
 * after "neuromz". To free; NULL when there is no memory. */
char *lab_spec_line(const lab_wish *w);
/* A word of such a line, with a space before it, and in quotes if it needs them; returns where it ends. It takes up to
 * five times its length, and 4 characters. */
char *lab_write_word(char *out, const char *word);

/* What is empty and must not be, or is no number where one belongs: that is said here in fewer words than by the
 * library. 0 = nothing; -1 = why says it about *part. */
int lab_spec_problem(const lab_spec *s, int *part, char **why);

/* A layer of this kind may be there, so many res( … ) deep. */
int lab_layer_fits(const lab_spec *s, lab_layers_at at, lab_layer_kind kind, int depth);
/* The option is one of this kind of model. */
/* (round 6a) one of the options of a BPE vocabulary, that the model has only with --bpe N */
int lab_option_needs_bpe(size_t option);
int lab_option_fits(const lab_spec *s, size_t option);
/* the name of an option without its dashes, which is also that of a model's setting: "lr", "shuffle" */
const char *lab_option_name(size_t option);
/* What a field's value is in the command, whole, to free; "": nothing; NULL: no memory. */
char *lab_option_written(const lab_field *f, const lab_option_value *v);
/* It has these now, whole. 0 = ok; -1 = no memory, and it is as it was. */
int lab_option_value_set(lab_option_value *v, const char *text, const char *more);
void lab_option_values_free(lab_option_value *all, size_t count); /* (they are NULL then) */

/* ------------------------------------------------------- changing the layers */

lab_spec_layers *lab_spec_layers_at(lab_spec *s, lab_layers_at at);
/* how many layers there are from i on that belong to it: itself, and what is in it */
size_t lab_layers_span(const lab_spec_layers *l, size_t i);
/* A new layer of this kind at the place i, so deep. It gets the number of the one before it, which is what most need.
 * These return 0 = ok; -1 = there is no memory, and nothing has changed. */
int lab_layers_insert(lab_spec_layers *l, size_t i, lab_layer_kind kind, int depth);
/* `times` of them in the place of one, with what is in it */
int lab_layers_repeat(lab_spec_layers *l, size_t i, size_t times);
void lab_layers_remove(lab_spec_layers *l, size_t i);
/* Move the one at *i, with what is in it, by one place up (-1) or down (1): over the next layer, or into a res( … )
 * that is there, or out of the one that it is in. 1 = *i is its place now; 0 = it is the first, or the last. */
int lab_layers_move(lab_spec_layers *l, size_t *i, int by);

#endif /* LAB_SPEC_H */
