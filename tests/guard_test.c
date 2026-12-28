/* guard_test.c — the guard of the tests (testing.c) refuses while a test runs, as CMakeLists.txt's guard tests say:
 *   layer    a command of the layer, with a configuration whose profile is on a port of this computer that the test
 *            did not start, written and set past the helpers (as Lab or a careless test would);
 *   host     a command of the layer with --host on such a port;
 *   program  the neuromz program, started with such a profile;
 *   xdg      XDG_CONFIG_HOME set outside the temporary folder.
 * Each must end with the guard's refusal, before anything is sent: the test passes on the guard's words. Port 1 of
 * this computer is the one that no test starts (it is a system's, which no test may open). */
#include "testing.h"

#include "backend/layer.h"

#include <stdio.h>
#include <string.h>

#define NOT_STARTED "127.0.0.1\nport = 1\n"

static void layer_words(const char *const *words, int n) {
    lab_login login = {"t", NULL, NULL};
    lab_layer_ran ran;
    lab_layer_run_words(&login, "", "", n, words, NULL, &ran);
    lab_layer_ran_free(&ran);
}

int main(int argc, char **argv) {
    char conf[1100];
    static const char text[] = "default = t\n[t]\nhost = " NOT_STARTED "token = guard-test\n";
    const char *mode = argc > 3 ? argv[1] : "";
    if (argc < 4) {
        fprintf(stderr, "usage: guard_test layer|host|program|xdg FOLDER CLI\n");
        return 1;
    }
    SDL_CreateDirectory(argv[2]);
    snprintf(conf, sizeof conf, "%s/client.conf", argv[2]);
    if (!SDL_SaveFile(conf, text, strlen(text)) ||
        !SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "NEUROMZ_CLIENT_CONFIG", conf, true)) {
        fprintf(stderr, "FAIL: cannot write %s\n", conf);
        return 1;
    }
    if (!strcmp(mode, "layer")) {
        const char *const words[] = {"models", "list"};
        layer_words(words, 2);
    } else if (!strcmp(mode, "host")) {
        const char *const words[] = {"--host", "127.0.0.1:1", "--token", "guard-test", "models", "list"};
        lab_login login = {"local", NULL, NULL};
        lab_layer_ran ran;
        lab_layer_run_words(&login, "", "", 6, words, NULL, &ran);
        lab_layer_ran_free(&ran);
    } else if (!strcmp(mode, "program")) {
        const char *const args[] = {argv[3], "models", "list", NULL};
        int code;
        SDL_free(run_program(args, NULL, &code));
    } else if (!strcmp(mode, "xdg")) {
        set_variable("XDG_CONFIG_HOME", argv[3]);
    } else {
        fprintf(stderr, "usage: guard_test layer|host|program|xdg FOLDER CLI\n");
        return 1;
    }
    fprintf(stderr, "FAIL: the guard let %s past it\n", mode);
    return 1;
}
