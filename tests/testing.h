/* testing.h — what the tests share: checks, the input a user would give, files and programs (testing.c). */
#ifndef LAB_TESTING_H
#define LAB_TESTING_H

#include <SDL3/SDL.h>
#include <nodis/nodis.h>

#define COUNT(a) (sizeof(a) / sizeof(a)[0])

/* ---------------------------------------------------------------- checks */

#define CHECK(cond) check_at((cond) != 0, #cond, __FILE__, __LINE__)
void check_at(int ok, const char *what, const char *file, int line);
/* print the counts; the exit code of the test */
int checks_done(const char *test);

/* n's string prop is `want` */
int says(const nodis_node *n, const char *key, const char *want);
/* n's background is `want` */
int has_color(const nodis_node *n, nodis_color want);
/* the texts are equal (when not, both are printed) */
int same_text(const char *got, const char *want);

/* ----------------------------------------------------------------- input */

/* to the middle of n (the dummy driver's display has the scale 1: a node's pixels are the mouse's) */
void mouse_to(const nodis_node *n);
void click(const nodis_node *n);
/* the same at a place in the window, so many times, with keys held down (SDL_KMOD_CTRL...) until the next click */
void click_at(float x, float y, int clicks, SDL_Keymod keys);
void click_with(const nodis_node *n, SDL_Keymod keys);
/* turn the mouse's wheel over it: so many steps up, or (< 0) down */
void turn_wheel(const nodis_node *n, float steps);
void press(SDL_Keycode key);
void press_with(SDL_Keycode key, SDL_Keymod keys);
/* type a text (the string stays the caller's until the loop has read it) */
void type_text(const char *text);
void resize_window(int width, int height);
void close_window(void);

/* ---------------------------------------------------- files and programs */

/* The guard (testing.c): this port is a server's that the test started, and a connection to it on this computer may
 * be made; a program at this path is a server, which connects to none; a connection that the test makes itself is
 * refused (the program ends) unless it is to such a server. */
void allow_port(int port);
void guard_server_program(const char *path);
void check_connect(const char *host, int port);
/* write a text file that only its user may read; 0 = ok */
int write_private(const char *path, const char *text);
/* set (or with NULL unset) a variable, for this test and the programs it starts */
void set_variable(const char *name, const char *value);
/* Start a program that reads `input` (NULL: nothing). Its output is for SDL_ReadProcess, or goes nowhere. */
SDL_Process *start_program(const char *const *args, const char *input, int want_output);
/* Run a program to its end. Returns all it printed, to free with SDL_free (NULL: it did not run). */
char *run_program(const char *const *args, const char *input, int *exit_code);

#endif /* LAB_TESTING_H */
