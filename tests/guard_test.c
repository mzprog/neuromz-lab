/* guard_test.c — the guard of the tests (testing.c) refuses while a test runs, as CMakeLists.txt's guard tests say:
 *   write    a client configuration with a profile on the production server, through the tests' own helper;
 *   layer    a command of the layer, with a configuration that names a host no test may reach, written and set past
 *            the helpers (as Lab or a careless test would);
 *   connect  Lab's own connection to such a host.
 * Each must end with the guard's refusal, before anything is sent: the test passes on the guard's words. The command
 * and the connection go to forbidden.invalid, a name that is never a host, so a guard that failed reaches nothing. */
#include "testing.h"

#include "backend/config.h"
#include "backend/layer.h"
#include "backend/server.h"

#include <stdio.h>
#include <string.h>

#define NO_HOST "forbidden.invalid" /* (one of LAB_TEST_FORBIDDEN_HOSTS) */

int main(int argc, char **argv) {
    char conf[1100];
    const char *mode = argc > 2 ? argv[1] : "";
    if (argc < 3) {
        fprintf(stderr, "usage: guard_test write|layer|connect FOLDER\n");
        return 1;
    }
    SDL_CreateDirectory(argv[2]);
    snprintf(conf, sizeof conf, "%s/client.conf", argv[2]);
    if (!strcmp(mode, "write")) {
        write_private(conf, "default = gpu\n[gpu]\nhost = 192.168.100.26\nport = 6769\n");
    } else if (!strcmp(mode, "layer")) {
        static const char text[] = "default = t\n[t]\nhost = " NO_HOST "\nport = 1\n";
        const char *const words[] = {"models", "list"};
        lab_login login = {"t", NULL, NULL};
        lab_layer_ran ran;
        if (!SDL_SaveFile(conf, text, strlen(text)) ||
            !SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "NEUROMZ_CLIENT_CONFIG", conf, true)) {
            fprintf(stderr, "FAIL: cannot write %s\n", conf);
            return 1;
        }
        lab_layer_run_words(&login, "", "", 2, words, NULL, &ran);
        lab_layer_ran_free(&ran);
    } else if (!strcmp(mode, "connect")) {
        lab_config c;
        lab_server v;
        nmzp_error e;
        memset(&c, 0, sizeof c);
        snprintf(c.profile, sizeof c.profile, "t");
        snprintf(c.host, sizeof c.host, NO_HOST);
        c.port = 1;
        lab_server_init(&v, &c);
        lab_server_connect(&v, &e);
        lab_server_close(&v);
    } else {
        fprintf(stderr, "usage: guard_test write|layer|connect FOLDER\n");
        return 1;
    }
    fprintf(stderr, "FAIL: the guard let %s past it\n", mode);
    return 1;
}
