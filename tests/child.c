/* child.c — how the tests start their servers on Linux: a server dies with the test that started it, however the test
 * ends (it crashes, or it is killed), so none is left running.
 *
 *   lab_test_child PARENT-PID PROGRAM ARGS...
 *
 * asks the system to end it (SIGTERM, as stop_server does) when its parent ends, then becomes PROGRAM. A parent that
 * is gone already ends it at once. (On Windows the tests' job object does the same: testing.c.) */
#if defined(__linux__)
#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <unistd.h>

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: lab_test_child PARENT-PID PROGRAM ARGS...\n");
        return 2;
    }
    if (prctl(PR_SET_PDEATHSIG, SIGTERM) != 0) {
        fprintf(stderr, "lab_test_child: cannot be ended with its parent: %s\n", strerror(errno));
        return 2;
    }
    if ((long)getppid() != atol(argv[1])) return 2; /* (the test is gone already) */
    execv(argv[2], argv + 2);
    fprintf(stderr, "lab_test_child: cannot start %s: %s\n", argv[2], strerror(errno));
    return 127;
}
#else
int main(void) { return 2; } /* (not used there) */
#endif
