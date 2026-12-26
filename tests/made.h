/* made.h — what the tests of the Train and the Run page have in common (made.c). */
#ifndef LAB_MADE_H
#define LAB_MADE_H

#include "shown.h"

/* text with `to` for each `from`; valid until the next call */
const char *with(const char *text, const char *from, const char *to);
/* Give a shell the command that a page shows, but for this program. *code: how it ended. What it says is valid until
 * the next call. */
const char *in_shell(const char *command, int *code);

/* a file in the test's folder */
void write_file(const char *name, const char *text);
/* images.csv there: twelve images, picture-0.png and so on, with a text for each */
void write_images(void);
/* ten digits of 4 x 4, as the files of MNIST */
void write_digits(void);
/* letters.txt: a vocabulary of printable ASCII, the line break, and three letters that are more than a byte */
void write_letters(void);
/* a table of 500000 rows there: more than the system takes at once from who sends, also compressed */
void write_large_table(const char *name);
/* tiny-gpt2 there: a checkpoint of the shape of GPT-2, of a few kilobytes, as the neuromz program's tests have it */
void write_checkpoint(void);
/* that file's path for its name; another argument as it is */
const char *in_test_folder(const char *arg);
/* `new` with these (NULL: no more), in the project `music` */
void make_model(const char *name, const char *const *model);

#endif /* LAB_MADE_H */
