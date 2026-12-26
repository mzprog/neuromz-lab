/* made.c — what the tests of the Train and the Run page have in common: files to work with, models, and the command
 * that a page shows, in a shell. */
#include "made.h"

#include <stdio.h>
#include <string.h>

const char *with(const char *text, const char *from, const char *to) {
    static char out[8192];
    size_t n = 0;
    while (*text && n + 200 < sizeof out) {
        if (!strncmp(text, from, strlen(from))) {
            n += (size_t)snprintf(out + n, sizeof out - n, "%s", to);
            text += strlen(from);
        } else out[n++] = *text++;
    }
    out[n] = '\0';
    return out;
}

const char *in_shell(const char *command, int *code) {
    static char *said;
    char line[9000];
    const char *const args[] = {"sh", "-c", line, NULL};
    CHECK(!strncmp(command, "neuromz ", 8));
    snprintf(line, sizeof line, "'%s' %s", cli_program, command + 8);
    SDL_free(said);
    said = run_program(args, "", code);
    return said ? said : "";
}

void write_file(const char *name, const char *text) {
    char path[1024];
    in_dir(path, sizeof path, name);
    CHECK(write_private(path, text) == 0);
}

void write_images(void) {
    char path[1024], name[40], text[600] = "image,text\n";
    int i;
    for (i = 0; i < 12; i++) {
        SDL_Surface *s = SDL_CreateSurface(6, 5, SDL_PIXELFORMAT_RGB24);
        CHECK(s && SDL_FillSurfaceRect(s, NULL, SDL_MapSurfaceRGB(s, (Uint8)(20 * i), 90, (Uint8)(230 - 20 * i))));
        snprintf(name, sizeof name, "picture-%d.png", i);
        in_dir(path, sizeof path, name);
        CHECK(SDL_SavePNG(s, path));
        SDL_DestroySurface(s);
        snprintf(text + strlen(text), sizeof text - strlen(text), "%s,%s\n", name, i & 1 ? "odd" : "even");
    }
    write_file("images.csv", text);
}

void write_digits(void) {
    static const unsigned char images[16] = {0, 0, 8, 3, 0, 0, 0, 10, 0, 0, 0, 4, 0, 0, 0, 4};
    static const unsigned char labels[8] = {0, 0, 8, 1, 0, 0, 0, 10};
    unsigned char a[16 + 160], b[8 + 10];
    char path[1024];
    int i;
    memcpy(a, images, sizeof images);
    memcpy(b, labels, sizeof labels);
    for (i = 0; i < 160; i++) a[16 + i] = (unsigned char)(i * 37);
    for (i = 0; i < 10; i++) b[8 + i] = (unsigned char)i;
    in_dir(path, sizeof path, "train-images-idx3-ubyte");
    CHECK(SDL_SaveFile(path, a, sizeof a));
    in_dir(path, sizeof path, "train-labels-idx1-ubyte");
    CHECK(SDL_SaveFile(path, b, sizeof b));
}

void write_letters(void) {
    char text[200];
    int i;
    for (i = 0; i < 95; i++) text[i] = (char)(' ' + i);
    snprintf(text + i, sizeof text - 95, "\n\xc3\xa9\xe6\x97\xa5\xf0\x9f\x98\x80");
    write_file("letters.txt", text);
}

const char *in_test_folder(const char *arg) {
    static char path[1024];
    if (strcmp(arg, "letters.txt")) return arg;
    in_dir(path, sizeof path, arg);
    return path;
}

void make_model(const char *name, const char *const *model) {
    const char *args[20] = {"new"};
    size_t i = 1;
    while (*model) args[i++] = in_test_folder(*model++);
    args[i++] = "--name";
    args[i++] = name;
    args[i] = NULL;
    run_in_music(args);
}
