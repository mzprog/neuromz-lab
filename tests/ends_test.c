/* ends_test.c — a test that ends as none should (it crashes, or it is killed) leaves no server of its own running:
 *
 *   ends_test crash|killed CONNECT-TEST NEUROMZ-SERVER NEUROMZ DIR
 *
 * runs connect_test's scenario of that name in DIR/inner, which starts its server and then crashes or is killed, and
 * then waits until the server's port (its port file in DIR/inner/gpu) answers no more. A server left running is
 * stopped here (on Linux: found by its configuration's path), and the test fails. */
#if !defined(_WIN32)
#define _XOPEN_SOURCE 700
#endif
#include "testing.h"

#include <nmzp.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#include <winsock2.h>
#else
#include <arpa/inet.h>
#include <dirent.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#define STOP_MS 15000 /* the longest a server may take to stop once its test is gone */

/* something listens on 127.0.0.1:port */
static int answers(int port) {
    struct sockaddr_in a;
    nmzp_socket s = socket(AF_INET, SOCK_STREAM, 0);
    int is = 0;
    if (s == NMZP_NO_SOCKET) return 0;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons((unsigned short)port);
    a.sin_addr.s_addr = htonl(0x7f000001);
    check_connect("127.0.0.1", port);
    is = connect(s, (const struct sockaddr *)&a, sizeof a) == 0;
    nmzp_close(s);
    return is;
}

/* a server that was left: stopped (its command line names its configuration, which is the test's own) */
static void stop_left(const char *config) {
#if defined(__linux__)
    DIR *d = opendir("/proc");
    struct dirent *e;
    while (d && (e = readdir(d)) != NULL) {
        char path[300], line[4096];
        FILE *f;
        size_t n, i;
        int pid = atoi(e->d_name);
        if (pid <= 0) continue;
        snprintf(path, sizeof path, "/proc/%d/cmdline", pid);
        if (!(f = fopen(path, "rb"))) continue;
        n = fread(line, 1, sizeof line - 1, f);
        fclose(f);
        for (i = 0; i < n; i++)
            if (!line[i]) line[i] = ' ';
        line[n] = '\0';
        if (strstr(line, config)) {
            fprintf(stderr, "  stopping the server that was left: %d\n", pid);
            kill(pid, SIGTERM);
        }
    }
    if (d) closedir(d);
#else
    fprintf(stderr, "  a server is left: its configuration is %s\n", config);
#endif
}

int main(int argc, char **argv) {
    char inner[1100], port_file[1200], config[1200], *text;
    int code = 0, port;
    Uint64 end;
    if (argc != 6) {
        fprintf(stderr, "usage: ends_test crash|killed CONNECT-TEST NEUROMZ-SERVER NEUROMZ DIR\n");
        return 2;
    }
    snprintf(inner, sizeof inner, "%s/inner", argv[5]);
    snprintf(port_file, sizeof port_file, "%s/gpu/port", inner);
    snprintf(config, sizeof config, "%s/gpu/server.conf", inner);
    SDL_CreateDirectory(argv[5]);
    {
        const char *const args[] = {argv[2], argv[1], argv[3], argv[4], inner, NULL};
        SDL_free(run_program(args, NULL, &code));
    }
    CHECK(code != 0); /* (it crashed, or was killed) */
    text = SDL_LoadFile(port_file, NULL);
    port = text ? atoi(text) : 0;
    SDL_free(text);
    CHECK(port > 0);
    if (port <= 0) return checks_done(argv[1]);
    allow_port(port);
    end = SDL_GetTicks() + STOP_MS;
    while (answers(port) && SDL_GetTicks() < end) SDL_Delay(100);
    CHECK(!answers(port));
    if (answers(port)) stop_left(config);
    return checks_done(argv[1]);
}
