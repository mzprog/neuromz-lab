/* settings_test.c — the Settings page and the dialog that asks for a password, as the user sees them: one scenario of
 * those at the end, as connect_test.
 *
 *   settings_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "shown.h"

#include <SDL3/SDL_keycode.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LONG_MS 600000 /* an interval that does not come */

static lab_settings *form(void) { return &app->settings; }

/* ------------------------------------------------------------ what is there */

static int file_has(const char *want) {
    char *text = SDL_LoadFile(conf, NULL);
    int found = text && strstr(text, want);
    if (!found) fprintf(stderr, "  \"%s\" is not in the file\n", want);
    SDL_free(text);
    return found;
}

static char *kept; /* the file, as it was */
static void keep_file(void) {
    SDL_free(kept);
    kept = SDL_LoadFile(conf, NULL);
}
static int file_is_as_before(void) {
    char *text = SDL_LoadFile(conf, NULL);
    int same = text && kept && !strcmp(text, kept);
    SDL_free(text);
    return same;
}

static int shows_outcome(const char *want) { return strstr(texts(form()->outcome), want) != NULL; }
static int is_secret(const lab_secret *x) {
    int hidden = 0;
    nodis_node_get_bool(x->input, "password", &hidden);
    return hidden && says(x->show, "text", "Show");
}

/* ------------------------------------------------------- what the user does */

/* put another text in an input */
static void retype(const nodis_node *input, const char *text) {
    const char *old = "";
    size_t i;
    nodis_node_get_string(input, "value", &old);
    click(input);
    press(SDLK_END);
    for (i = strlen(old); i; i--) press(SDLK_BACKSPACE);
    type_text(text);
}

/* choose the last item of the avatar's menu, or the one before it */
static void from_menu(int before_last) {
    click(app->topbar.avatar);
    press(SDLK_END);
    if (before_last) press(SDLK_UP);
    press(SDLK_RETURN);
}

/* click a profile in the list */
static void choose(const char *name) {
    nodis_node *n;
    for (n = nodis_node_first_child(form()->list); n; n = nodis_node_next_sibling(n)) {
        const char *text = "";
        nodis_node_get_string(nodis_node_first_child(n), "text", &text);
        if (strcmp(text, name)) continue;
        click(n);
        return;
    }
    CHECK(!"the profile is in the list");
}

/* the option after the one chosen */
static void pick_next(const nodis_node *dropdown) {
    click(dropdown);
    press(SDLK_DOWN);
    press(SDLK_RETURN);
}

/* -------------------------------------------------------- steps: editing */

static void open_settings(void) {
    keep_file();
    from_menu(0);
}
static int is_open(void) { return app->pages.current == LAB_PAGE_SETTINGS; }

/* the profile in use, with its token hidden; the port shows here only */
static void at_current(void) {
    char port[16];
    snprintf(port, sizeof port, "%d", gpu.port);
    CHECK(same_text(texts(form()->list), "|gpu|" HOST " · current|local|this computer"));
    CHECK(says(form()->title, "text", "gpu") && says(form()->name, "value", "gpu"));
    CHECK(says(form()->mode, "value", "remote") && says(form()->host, "value", HOST));
    CHECK(says(form()->port, "value", port) && says(form()->login, "value", "token"));
    CHECK(says(form()->token.input, "value", TOKEN) && is_secret(&form()->token));
    CHECK(!in_window(form()->account));
    click(form()->token.show);
}
static int token_shows(void) { return !strcmp(texts(form()->token.show), "|Hide"); }
static void at_token(void) {
    int hidden = 1;
    CHECK(nodis_node_get_bool(form()->token.input, "password", &hidden) == NODIS_OK && !hidden);
    CHECK(says(form()->token.input, "value", TOKEN));
    choose("local");
}
static int is_local(void) { return !strcmp(form()->was.name, "local"); }
static void at_local(void) {
    CHECK(says(form()->mode, "value", "local") && !in_window(form()->server) && !in_window(form()->sign_in));
    CHECK(file_is_as_before() && connected() && !strcmp(app->status->profile, "gpu"));
    choose("gpu");
}
static int is_gpu(void) { return !strcmp(form()->was.name, "gpu") && in_window(form()->server); }

/* Meanwhile somebody else changes the file: that stays. Then the same server by its other name. */
static void change_host(void) {
    char text[1024];
    CHECK(is_secret(&form()->token));
    snprintf(text, sizeof text, "%s\n# later\n[other]\nhost = far.example\n", kept);
    CHECK(write_private(conf, text) == 0);
    retype(form()->host, "localhost");
    press(SDLK_RETURN);
}
static int is_reconnected(void) { return connected() && !strcmp(app->status->host, "localhost"); }
static void at_reconnected(void) {
    check_connection(theme->success, "Connected · localhost");
    CHECK(shows_outcome("Saved") && says(form()->host, "value", "localhost"));
    CHECK(file_has("default = gpu\n[gpu]\nhost = localhost\nport = ") && file_has("\n# later\n[other]\nhost = far"));
    CHECK(has(form()->list, "|other|far.example") && has(app->topbar.profiles, "|other|"));
    cli("show", "server", NULL, NULL); /* the program reads the file too */
    CHECK(cli_says("localhost"));
    retype(form()->name, "main");
    click(form()->save);
}
static int is_renamed(void) { return connected() && !strcmp(app->status->profile, "main"); }
static void at_renamed(void) {
    CHECK(file_has("default = main\n[main]\nhost = localhost\n"));
    CHECK(has(form()->list, "|main|localhost · current") && has(app->topbar.role, "trainer · main"));
    retype(form()->port, "0");
    click(form()->save);
    keep_file();
}
static int is_refused(void) { return shows_outcome("port is 1..65535"); }
static void at_refused(void) {
    CHECK(file_is_as_before() && has_color(app->topbar.dot, theme->success));
    /* what was typed is there still after another page */
    lab_app_show(app, LAB_PAGE_JOBS);
    from_menu(0);
}
static void at_kept(void) {
    CHECK(says(form()->port, "value", "0"));
    close_window();
}

/* --------------------------------------------------- steps: a new profile */

static void add_profile(void) {
    keep_file();
    from_menu(1);
}
static int is_new(void) { return is_open() && !form()->was.name[0]; }
static void type_new(void) {
    static char port[16]; /* (typed after this returns) */
    snprintf(port, sizeof port, "%d", studio.port);
    CHECK(has(form()->list, "|New profile|not saved yet") && says(form()->mode, "value", "remote"));
    retype(form()->name, "studio");
    retype(form()->host, HOST);
    retype(form()->port, port);
    retype(form()->token.input, "wrong");
    click(form()->test);
}
static int is_unauthorized(void) { return shows_outcome("unauthorized: "); }
static void at_unauthorized(void) {
    CHECK(connected() && !strcmp(app->status->profile, "gpu") && file_is_as_before());
    CHECK(!(nodis_node_state(form()->test) & NODIS_STATE_DISABLED));
    retype(form()->token.input, studio.token);
    click(form()->test);
}
static int works(void) { return shows_outcome("It works: neuromz-server "); }
static void at_works(void) {
    CHECK(shows_outcome(", as mia") && file_is_as_before() && app->status->profile_count == 2);
    click(form()->save);
}
static int is_listed(void) { return app->status->profile_count == 3; }
static void at_listed(void) {
    CHECK(connected() && !strcmp(app->status->profile, "gpu")); /* it goes on with this one */
    CHECK(shows_outcome("Saved") && has(app->topbar.profiles, "|studio|" HOST " · server"));
    CHECK(file_has(kept) && file_has("\n[studio]\nhost = " HOST "\nport = "));
    lab_app_switch(app, "studio");
}
static int is_studio(void) { return connected() && !strcmp(app->status->profile, "studio"); }
static void at_studio(void) {
    check_account("M", "mia@" HOST, "reader · studio");
    CHECK(has(form()->list, "|studio|" HOST " · current"));
    choose("local");
}
static void test_local(void) { click(form()->test); }
static int local_works(void) { return shows_outcome("This computer"); }

/* ------------------------------------------------------ steps: a password */

static lab_password *dialog(void) { return &app->password; }
static int is_asked(void) { return dialog()->dialog && !dialog()->waiting && nodis_node_rect(dialog()->input).w > 0; }
static int is_closed(void) { return !dialog()->dialog; }
static int is_wrong(void) { return is_asked() && texts(dialog()->error)[0]; }
static int is_boss(void) { return is_closed() && connected() && !strcmp(app->status->user, "boss"); }

static void type_wrong(void) {
    int hidden = 0;
    keep_file();
    CHECK(has(dialog()->dialog, "|Password|The password of boss on " HOST ", profile gpu|"));
    CHECK(has(dialog()->dialog, "|Save password|"));
    CHECK(nodis_node_get_bool(dialog()->input, "password", &hidden) == NODIS_OK && hidden);
    CHECK(not_connected() && strstr(app->status->error, "no password for boss"));
    type_text("wrong"); /* (the input has the focus) */
    press(SDLK_RETURN);
}
/* no file has it, and it is not tried again by itself */
static void at_wrong(void) {
    CHECK(has(dialog()->error, "|unauthorized: ") && app->status->retry_ms == 0 && file_is_as_before());
}
static void type_right(void) {
    at_wrong();
    retype(dialog()->input, PASSWORD);
    click(dialog()->connect);
}
static void type_right_and_save(void) {
    at_wrong();
    press(SDLK_TAB); /* from the input to the checkbox */
    press(SDLK_SPACE);
    retype(dialog()->input, PASSWORD);
    press(SDLK_RETURN);
}

/* it is kept for this run: asked for no more, after another profile and after the server was away */
static void at_boss(void) {
    CHECK(file_is_as_before() && !strstr(kept, "password"));
    lab_app_switch(app, "local");
}
static int is_this_computer(void) { return connected() && app->status->local; }
static void back_to_gpu(void) { lab_app_switch(app, "gpu"); }
static void lose_server(void) {
    stop_server(&gpu);
    lab_backend_refresh(app->backend);
}
static void server_is_back(void) {
    CHECK(is_closed());
    start_server(&gpu);
    lab_backend_refresh(app->backend);
}
static void at_boss_still(void) {
    CHECK(file_is_as_before());
    close_window();
}

/* saved: the profile has it, and nothing else in the file changed */
static void at_saved(void) {
    char want[2048];
    const char *end = strstr(kept, "save = server\n") + strlen("save = server\n");
    snprintf(want, sizeof want, "%.*spassword = " PASSWORD "\n%s", (int)(end - kept), kept, end);
    CHECK(file_has(want));
    open_settings();
}
static void at_saved_form(void) {
    CHECK(says(form()->login, "value", "password") && says(form()->user, "value", "boss"));
    CHECK(says(form()->password.input, "value", PASSWORD) && is_secret(&form()->password));
    CHECK(in_window(form()->account) && !in_window(form()->token.field));
    lab_app_switch(app, "gpu"); /* from the file now */
}
static int is_boss_again(void) { return is_boss() && app->status->last_checked > step_since; }
/* the file as it was when the test began: nothing but the password came and went */
static int file_is_without_password(void) {
    char *text = SDL_LoadFile(conf, NULL);
    int without = text && !strstr(text, "password") && strstr(text, "user = boss\nsave = server\n[local]\n");
    SDL_free(text);
    return without;
}
static void clear_password(void) {
    retype(form()->password.input, "");
    click(form()->save);
}
static void at_cleared(void) {
    CHECK(file_is_without_password()); /* so it is asked for again */
    close_window();
}

static void escape(void) { press(SDLK_ESCAPE); }
static int is_left(void) { return is_closed() && in_window(app->home.retry); }
static void at_left(void) {
    CHECK(not_connected() && has(app->home.problem, "|no password for boss"));
    click(app->home.retry);
}
/* a press beside the dialog */
static void click_beside(void) { click(app->topbar.bar); }
static void retry(void) {
    CHECK(not_connected());
    click(app->home.retry);
}

/* the login with a password in the form, tested before it is saved */
static void to_password(void) { pick_next(form()->login); }
static int has_account(void) { return in_window(form()->account); }
static void test_without(void) {
    CHECK(!in_window(form()->token.field));
    retype(form()->user, "boss");
    click(form()->test);
}
static int lacks_password(void) { return shows_outcome("no password for boss"); }
static void test_with(void) {
    CHECK(is_closed()); /* a test asks for nothing */
    retype(form()->password.input, PASSWORD);
    click(form()->test);
}
static void at_works_as_boss(void) {
    CHECK(shows_outcome(", as boss") && file_is_as_before());
    click(form()->save);
}
static void at_saved_login(void) {
    CHECK(file_has("user = boss\npassword = " PASSWORD "\n") && !strstr(texts(form()->outcome), "error"));
    close_window();
}

/* ----------------------------------------- steps: a server that says nothing */

static void test_silent(void) { click(form()->test); }
static int is_testing(void) { return shows_outcome("Connecting…"); }
static void change_while_testing(void) {
    CHECK(nodis_node_state(form()->test) & NODIS_STATE_DISABLED);
    retype(form()->token.input, "other"); /* the test is about something else now */
}
static int is_cancelled(void) { return !texts(form()->outcome)[0]; }
static void test_and_close(void) {
    CHECK(!(nodis_node_state(form()->test) & NODIS_STATE_DISABLED));
    click(form()->test);
}

/* -------------------------------------------------------------- scenarios */

static void with_two(void) {
    with_server();
    new_server(&studio);
}
static void with_user(void) {
    with_server();
    write_profile(gpu.port, "user = boss");
}

static const scenario scenarios[] = {
    {"edit", with_server, LONG_MS, LONG_MS,
     {{connected, open_settings}, {is_open, at_current}, {token_shows, at_token}, {is_local, at_local},
      {is_gpu, change_host}, {is_reconnected, at_reconnected}, {is_renamed, at_renamed}, {is_refused, at_refused},
      {is_open, at_kept}}},
    {"add", with_two, LONG_MS, LONG_MS,
     {{connected, add_profile}, {is_new, type_new}, {is_unauthorized, at_unauthorized}, {works, at_works},
      {is_listed, at_listed}, {is_studio, at_studio}, {is_local, test_local}, {local_works, close_window}}},
    {"password", with_user, LONG_MS, LONG_MS,
     {{is_asked, type_wrong}, {is_wrong, type_right}, {is_boss, at_boss}, {is_this_computer, back_to_gpu},
      {is_boss, lose_server}, {not_connected, server_is_back}, {is_boss, at_boss_still}}},
    {"save", with_user, LONG_MS, LONG_MS,
     {{is_asked, type_wrong}, {is_wrong, type_right_and_save}, {is_boss, at_saved}, {is_open, at_saved_form},
      {is_boss_again, clear_password}, {is_asked, at_cleared}}},
    {"cancel", with_user, LONG_MS, LONG_MS,
     {{is_asked, escape}, {is_left, at_left}, {is_asked, click_beside}, {is_left, retry}, {is_asked, close_window}}},
    {"login", with_server, LONG_MS, LONG_MS,
     {{connected, open_settings}, {is_open, to_password}, {has_account, test_without}, {lacks_password, test_with},
      {works, at_works_as_boss}, {is_boss, at_saved_login}}},
    {"silent", with_silence, LONG_MS, LONG_MS,
     {{connecting, open_settings}, {is_open, test_silent}, {is_testing, change_while_testing},
      {is_cancelled, test_and_close}, {is_testing, close_window}}},
};

int main(int argc, char **argv) {
    int code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    cli_free();
    SDL_free(kept);
    return code;
}
