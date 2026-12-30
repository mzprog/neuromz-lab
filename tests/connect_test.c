/* connect_test.c — the app and its connection: one scenario of those at the end, with a neuromz-server of its own on
 * a free port of this computer, or without one.
 *
 *   connect_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "shown.h"

#include "ui.h"

#include <nmzp.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#include <windows.h>
#else
#include <signal.h>
#include <unistd.h>
#endif

#define INTERVAL_MS 300 /* between two checks of the connection */
#define TIMEOUT_MS (LAB_TIMEOUT_S * 1000)

/* ----------------------------------------------------------------- checks */

/* how many seconds ago the tooltip says that it was checked (-1: it does not), and what is under that */
static int checked_ago(const char **under) {
    const char *text = "";
    int seconds = -1, end = 0;
    nodis_node_get_string(app->statusbar.connection, "tooltip", &text);
    if (sscanf(text, "Checked %d s ago%n", &seconds, &end) != 1 || !end) return -1;
    *under = text + end;
    return seconds;
}

/* there is an error with this in it, and the tooltip shows it under the time of the check */
static void check_error(const char *text) {
    const char *under = "";
    const char *error = status_error();
    CHECK(checked_ago(&under) >= 0 && under[0] == '\n' && same_text(under + 1, error));
    CHECK(error[0] && strstr(error, text) != NULL);
    if (!strstr(error, text)) fprintf(stderr, "  the error is \"%s\"\n", error);
}

static void check_cpu(void) {
    const lab_status *s = app->status;
    CHECK(s->device_count == 2);
    CHECK(same_text(s->devices[0].name, "cpu") && s->devices[0].ready && s->devices[0].description[0]);
    CHECK(same_text(s->devices[1].name, "cuda") && (s->devices[1].ready || s->devices[1].reason[0]));
    CHECK(s->default_device[0]);
}

/* what the server says to sam */
static void check_server(void) {
    const lab_status *s = app->status;
    size_t i;
    int epochs = 0;
    check_connection(theme->success_text, "Connected · " HOST);
    check_account("S", "sam@" HOST, "trainer · gpu");
    CHECK(same_text(s->server, "neuromz-server") && s->version[0]);
    CHECK(same_text(s->user, "sam") && same_text(s->role_project, "default"));
    CHECK(s->uptime_s >= 0 && s->uptime_s < 60);
    CHECK(s->storage_used == 0);
    for (i = 0; i < s->limit_count; i++) epochs |= !strcmp(s->limits[i].name, "max_epochs") && s->limits[i].value == 77;
    CHECK(epochs);
    CHECK(s->project_count == 2);
    if (s->project_count == 2) {
        CHECK(same_text(s->projects[0].name, "default") && s->projects[0].is_default);
        CHECK(same_text(s->projects[1].name, "music") && same_text(s->projects[1].owner, "sam"));
    }
    check_cpu();
}

/* the neuromz program says this too, with the same configuration */
static void check_cli(const char *command, const char *what, const char *want) {
    const char *const args[] = {cli_program, command, what, "--full", NULL};
    int code = -1;
    char *said = run_program(args, NULL, &code);
    CHECK(code == 0 && said && strstr(said, want));
    if (!said || !strstr(said, want))
        fprintf(stderr, "  the program says: %s\n  expected: %s\n", said ? said : "", want);
    SDL_free(said);
}

static void check_as_cli(void) {
    const lab_status *s = app->status;
    char want[512 + 2 * LAB_NAME_SIZE];
    size_t i;
    snprintf(want, sizeof want, "%s %s (", s->server, s->version);
    check_cli("show", "server", want);
    snprintf(want, sizeof want, "You: %s (", s->user);
    check_cli("show", "server", want);
    snprintf(want, sizeof want, "; %s in %s", s->role, s->role_project);
    check_cli("show", "server", want);
    for (i = 0; i < s->project_count; i++) {
        snprintf(want, sizeof want, "%s%-20s owner %-14s", s->projects[i].is_default ? "*" : " ", s->projects[i].name,
                 s->projects[i].owner[0] ? s->projects[i].owner : "-");
        check_cli("project", "list", want);
    }
    for (i = 0; i < s->device_count; i++) {
        const lab_device *d = &s->devices[i];
        snprintf(want, sizeof want, "  %-6s %s%s", d->name, d->ready ? "ready: " : "not usable: ",
                 d->ready ? d->description : d->reason);
        check_cli("show", "device", want);
    }
}

/* ------------------------------------------------------------------ steps */

static Uint64 noted; /* a time */

static int note_reached(void) { return SDL_GetTicks() >= noted; }
static void look_again_in(Uint64 ms) { noted = SDL_GetTicks() + ms; }

static void hover_connection(void) {
    check_server();
    check_as_cli();
    mouse_to(app->statusbar.connection);
}
static int tooltip_is_fresh(void) {
    return (nodis_node_state(app->statusbar.connection) & NODIS_STATE_HOVER) != 0;
}
static void lose_server(void) {
    const char *under = "";
    CHECK(checked_ago(&under) == 0 && !under[0]);
    stop_server(&gpu);
}
static void at_lost(void) {
    CHECK(SDL_GetTicks() - step_since < TIMEOUT_MS);
    check_connection(theme->danger_text, "Not connected · " HOST);
    check_account("S", "sam@" HOST, "trainer · gpu"); /* (who it was) */
    check_error(status_error()[0] ? status_error() : "-"); /* the server's goodbye, or that there is none */
}
/* the mouse is over it still: the seconds go on, and it is checked again meanwhile */
static int gone(void) {
    return not_connected() && strstr(status_error(), "cannot connect") != NULL;
}
static void at_gone(void) {
    char want[100];
    check_connection(theme->danger_text, "Not connected · " HOST);
    snprintf(want, sizeof want, "cannot connect to " HOST ":%d: ", gpu.port); /* (A3: with its port, as the program) */
    check_error(want);
    CHECK(app->status->failure == LAB_FAILURE_UNREACHED);
    start_server(&gpu);
}
static void at_back(void) {
    check_server();
    close_window();
}

static void at_password(void) {
    check_connection(theme->success_text, "Connected · " HOST);
    CHECK(says(app->topbar.avatar, "text", "B") && says(app->topbar.account, "text", "boss@" HOST));
    CHECK(app->status->project_count == 2);
    close_window();
}

static unsigned long long refused_at;
static void at_refused(void) {
    check_connection(theme->danger_text, "Not connected · " HOST);
    check_account("?", HOST, "gpu");
    check_error("the token is not valid");
    CHECK(app->status->failure == LAB_FAILURE_REFUSED);
    refused_at = app->status->last_checked;
    mouse_to(app->statusbar.connection);
    look_again_in(4 * INTERVAL_MS);
}
static void at_refused_still(void) {
    const char *under = "";
    CHECK(app->status->last_checked == refused_at && app->status->retry_ms == 0); /* it is not tried again */
    CHECK(checked_ago(&under) >= 1 && strstr(under, "the token is not valid")); /* it counts, with the error under it */
    lab_backend_refresh(app->backend); /* now it is, as the user wants it */
}
/* the time of the check before stays until the new one has ended */
static int is_new_refusal(void) {
    const char *under;
    CHECK(checked_ago(&under) >= 0);
    return not_connected() && app->status->last_checked > refused_at;
}
static void at_refused_again(void) {
    check_error("the token is not valid");
    CHECK(app->status->last_checked > refused_at);
    close_window();
}

static void at_silent(void) {
    check_connection(theme->warning_text, "Connecting · " HOST);
    CHECK(says(app->statusbar.connection, "tooltip", "Never checked"));
    look_again_in(0); /* (the time it started) */
    click(app->sidemenu.entries[LAB_PAGE_JOBS].button);
}
static int at_jobs(void) { return app->pages.current == LAB_PAGE_JOBS; }
static void on_jobs(void) { CHECK(connecting()); } /* (the window goes on meanwhile) */
static void at_timeout(void) {
    CHECK(SDL_GetTicks() - noted < TIMEOUT_MS + MAX_PASS_MS);
    check_connection(theme->danger_text, "Not connected · " HOST);
    check_error("sent no greeting within 10 s");
    CHECK(app->status->failure == LAB_FAILURE_UNREACHED);
    close_window();
}

static void at_local(void) {
    check_connection(theme->success_text, "Connected · this computer");
    check_account("S", "this computer", "local · local");
    check_cpu();
    CHECK(app->status->project_count == 0);
    close_window();
}

static void at_broken(void) {
    check_connection(theme->danger_text, "Not connected");
    check_account("?", "Not connected", "gpu"); /* (the name was read before the mistake) */
    check_error("A line in client.conf is not of the form: name = value");
    CHECK(app->status->failure == LAB_FAILURE_SETTINGS);
    close_window();
}

/* -------------------------------------------------------------- scenarios */

/* one that does not even take them: its queue is full */
static nmzp_socket callers[64];
static int caller_count;
static void listen_full(void) {
    char err[200];
    nmzp_socket s;
    with_silence();
    check_connect(HOST, silent_port);
    while (caller_count < (int)COUNT(callers) &&
           (s = nmzp_connect(HOST, silent_port, 200, err, sizeof err)) != NMZP_NO_SOCKET)
        callers[caller_count++] = s;
    CHECK(caller_count < (int)COUNT(callers));
}

static void with_password(void) {
    with_server();
    write_profile(gpu.port, "user = boss\npassword_command = echo " PASSWORD);
}
static void with_wrong_token(void) {
    with_server();
    write_profile(gpu.port, "token = not-the-token");
}
static void with_broken(void) { CHECK(write_private(conf, "default = gpu\nhost\n") == 0); }

/* the test ends as no test should: ends_test sees that its server stops all the same */
static void crash(void) {
    fflush(stderr);
    abort();
}
static void killed(void) {
    fflush(stderr);
#if defined(_WIN32)
    TerminateProcess(GetCurrentProcess(), 9);
#else
    kill(getpid(), SIGKILL);
#endif
}

static const scenario scenarios[] = {
    {"server", with_server, INTERVAL_MS, INTERVAL_MS,
     {{connected, hover_connection}, {tooltip_is_fresh, lose_server}, {not_connected, at_lost},
      {gone, at_gone}, {connected, at_back}}},
    {"password", with_password, INTERVAL_MS, INTERVAL_MS, {{connected, at_password}}},
    {"refused", with_wrong_token, INTERVAL_MS, INTERVAL_MS,
     {{not_connected, at_refused}, {note_reached, at_refused_still},
      {is_new_refusal, at_refused_again}}},
    {"silent", with_silence, INTERVAL_MS, INTERVAL_MS,
     {{connecting, at_silent}, {at_jobs, on_jobs}, {not_connected, at_timeout}}},
    {"close", with_silence, INTERVAL_MS, INTERVAL_MS, {{connecting, close_window}}},
    {"close-unanswered", listen_full, INTERVAL_MS, INTERVAL_MS, {{connecting, close_window}}},
    {"local", with_local, INTERVAL_MS, INTERVAL_MS, {{connected, at_local}}},
    {"broken", with_broken, INTERVAL_MS, INTERVAL_MS, {{not_connected, at_broken}}},
    {"crash", with_server, INTERVAL_MS, INTERVAL_MS, {{connected, crash}}},
    {"killed", with_server, INTERVAL_MS, INTERVAL_MS, {{connected, killed}}},
};

/* how long ago the check was, in whole seconds, and the error under it */
static void check_tooltip(void) {
    lab_status s = {.connection = LAB_CONNECTION_CONNECTED, .last_checked = 1000};
    char text[64];
    lab_connection_tooltip(&s, 13900, text, sizeof text);
    CHECK(same_text(text, "Checked 12 s ago"));
    s.connection = LAB_CONNECTION_NONE;
    s.error = "it is off";
    lab_connection_tooltip(&s, 13900, text, sizeof text);
    CHECK(same_text(text, "Checked 12 s ago\nit is off"));
    s.error = NULL, s.last_checked = 0;
    lab_connection_tooltip(&s, 13900, text, sizeof text);
    CHECK(same_text(text, "Never checked"));
}

int main(int argc, char **argv) {
    int code, k;
    check_tooltip();
    code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    for (k = 0; k < caller_count; k++) nmzp_close(callers[k]);
    return code;
}
