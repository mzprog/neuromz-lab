/* settings_test.c — the Settings page and the dialog that asks for a password, as the user sees them: one scenario of
 * those at the end, as connect_test.
 *
 *   settings_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "backend/text.h"
#include "shown.h"

#include <SDL3/SDL_keycode.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <unistd.h>
#endif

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

static int file_has_password(void) {
    char *text = SDL_LoadFile(conf, NULL);
    int found = text && strstr(text, "password");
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

/* choose the last item of the avatar's menu, or the one that adds a profile: two before it */
static void from_menu(int adds) {
    click(app->topbar.avatar);
    press(SDLK_END);
    if (adds) press(SDLK_UP), press(SDLK_UP);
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

/* a question is open; its Cancel button has the focus */
static int asks(void) { return form()->agreed != NULL; }
static void escape(void) { press(SDLK_ESCAPE); }
static void agree(void) {
    check_yes();
    press(SDLK_TAB);
    press(SDLK_RETURN);
}

/* the project that `neuromz project use` remembers for the profiles */
static void write_state(const char *text) {
    char path[1024];
    in_dir(path, sizeof path, "client.state");
    CHECK(write_private(path, text) == 0);
}
static int state_is(const char *want) {
    char path[1024], *text;
    int same;
    in_dir(path, sizeof path, "client.state");
    text = SDL_LoadFile(path, NULL);
    same = text && same_text(text, want);
    SDL_free(text);
    return same;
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
static int is_local(void) { return !strcmp(lab_or_none(form()->was.name), "local"); }
static void at_local(void) {
    CHECK(says(form()->mode, "value", "local") && !in_window(form()->server) && !in_window(form()->sign_in));
    CHECK(file_is_as_before() && connected() && !strcmp(lab_or_none(app->status->profile), "gpu"));
    choose("gpu");
}
static int is_gpu(void) { return !strcmp(lab_or_none(form()->was.name), "gpu") && in_window(form()->server); }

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
    CHECK(same_text(app->status->role_project, "music"));
    check_connection(theme->success_text, "Connected · localhost");
    CHECK(shows_outcome("Saved") && says(form()->host, "value", "localhost"));
    CHECK(file_has("default = gpu\n[gpu]\nhost = localhost\nport = ") && file_has("\n# later\n[other]\nhost = far"));
    CHECK(has(form()->list, "|other|far.example") && has(app->topbar.profiles, "|other|"));
    cli("show", "server", NULL, NULL); /* the program reads the file too */
    CHECK(cli_says("localhost"));
    retype(form()->name, "main");
    click(form()->save);
}
static int is_renamed(void) { return connected() && !strcmp(lab_or_none(app->status->profile), "main"); }
static char kept_port[16]; /* (the profile's, while another is refused) */
static void at_renamed(void) {
    const char *port = "";
    CHECK(file_has("default = main\n[main]\nhost = localhost\n"));
    CHECK(state_is("other = x\nmain = music\n") && same_text(app->status->role_project, "music"));
    cli("project", "list", NULL, NULL);
    CHECK(cli_says("music"));
    CHECK(has(form()->list, "|main|localhost · current"));
    CHECK(has(app->topbar.role, " · main") && has(app->topbar.role, app->status->role));
    nodis_node_get_string(form()->port, "value", &port);
    snprintf(kept_port, sizeof kept_port, "%s", port);
    retype(form()->port, "0");
    click(form()->save);
    keep_file();
}
static int is_refused(void) { return shows_outcome("port is 1..65535"); }
static void at_refused(void) {
    CHECK(file_is_as_before() && has_color(app->topbar.dot, theme->success_text));
    /* what was typed is there still after another page */
    lab_app_show(app, LAB_PAGE_JOBS);
    from_menu(0);
}
/* A profile's name of any length is saved whole (round 5c: at most 63 bytes, as the command layer held it; a longer
 * one was refused). This one has 320. */
#define NAME_64 "a-profile-name-of-sixty-four-bytes-which-the-layer-once-cut-off."
#define NAME_LONG NAME_64 NAME_64 NAME_64 NAME_64 NAME_64
static void at_kept(void) {
    CHECK(says(form()->port, "value", "0") && strlen(NAME_64) == 64 && strlen(NAME_LONG) == 320);
    retype(form()->port, kept_port);
    retype(form()->name, NAME_LONG);
    click(form()->save);
}
static int is_renamed_long(void) { return connected() && !strcmp(lab_or_none(app->status->profile), NAME_LONG); }
static void at_renamed_long(void) {
    CHECK(file_has("default = " NAME_LONG "\n[" NAME_LONG "]\nhost = localhost\n"));
    CHECK(has(form()->list, "|" NAME_LONG "|localhost · current"));
    CHECK(!strcmp(lab_or_none(form()->was.name), NAME_LONG));
    close_window();
}

/* --------------------------------------------------- steps: a new profile */

static void add_profile(void) {
    keep_file();
    from_menu(1);
}
static int is_new(void) { return is_open() && !lab_or_none(form()->was.name)[0]; }
static void type_new(void) {
    static char port[16]; /* (typed after this returns) */
    snprintf(port, sizeof port, "%d", studio.port);
    CHECK(has(form()->list, "|New profile|not saved yet") && says(form()->mode, "value", "remote"));
    CHECK(has_focus(form()->name));
    type_text("studio");
    retype(form()->host, HOST);
    retype(form()->port, port);
    retype(form()->token.input, "wrong");
    click(form()->test);
}
/* HOST:PORT, as the program takes it */
static void retype_address(void) {
    static char address[40];
    snprintf(address, sizeof address, HOST ":%d", studio.port);
    retype(form()->host, address);
}
static int is_unauthorized(void) { return shows_outcome("the token is not valid"); }
static void at_unauthorized(void) {
    retype(form()->port, "1"); /* the one with the host counts */
    retype_address();
    CHECK(connected() && !strcmp(lab_or_none(app->status->profile), "gpu") && file_is_as_before());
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
    CHECK(connected() && !strcmp(lab_or_none(app->status->profile), "gpu")); /* it goes on with this one */
    CHECK(shows_outcome("Saved") && has(app->topbar.profiles, "|studio|" HOST " · server"));
    CHECK(file_has(kept) && file_has("\n[studio]\nhost = " HOST "\nport = "));
    lab_app_switch(app, "studio");
}
static int is_studio(void) { return connected() && !strcmp(lab_or_none(app->status->profile), "studio"); }
/* (the list is built anew for it) */
static int is_studio_shown(void) { return is_studio() && nodis_node_rect(nodis_node_first_child(form()->list)).w > 0; }
static void at_studio(void) {
    check_account("M", "mia@" HOST, "reader · studio");
    CHECK(has(form()->list, "|studio|" HOST " · current"));
    choose("local");
}
static void test_local(void) { click(form()->test); }
static int local_works(void) { return shows_outcome("This computer"); }

/* ------------------------------------------------------ steps: a password */

static lab_password *dialog(void) { return &app->password; }
static int is_asking(void) { return dialog()->dialog && !dialog()->waiting && nodis_node_rect(dialog()->input).w > 0; }
static int is_closed(void) { return !dialog()->dialog; }
static int is_wrong(void) { return is_asking() && texts(dialog()->error)[0]; }
static int is_boss(void) { return is_closed() && connected() && !strcmp(app->status->user, "boss"); }

static void type_wrong(void) {
    int hidden = 0;
    keep_file();
    CHECK(has(dialog()->dialog, "|Password|The password of boss on " HOST ", profile gpu|"));
    CHECK(has(dialog()->dialog, "|Save password|"));
    CHECK(nodis_node_get_bool(dialog()->input, "password", &hidden) == NODIS_OK && hidden);
    CHECK(not_connected() && strstr(status_error(), "no password for boss"));
    CHECK(has_focus(dialog()->input));
    type_text("wrong");
    press(SDLK_RETURN);
}
/* no file has it, and it is not tried again by itself */
static void at_wrong(void) {
    CHECK(has(dialog()->error, "|the user name or the password is not valid"));
    CHECK(app->status->retry_ms == 0 && file_is_as_before());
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
/* another name is not another login: the password goes on */
static void at_boss_still(void) {
    CHECK(file_is_as_before());
    open_settings();
}
static void rename_it(void) {
    retype(form()->name, "my gpu");
    click(form()->save);
}
static int is_my_gpu(void) { return is_boss() && !strcmp(lab_or_none(app->status->profile), "my gpu"); }
static void at_my_gpu(void) {
    CHECK(file_has("default = my gpu\n[my gpu]\n") && !file_has_password());
    retype(form()->host, "localhost"); /* this one is: it is asked for */
    press(SDLK_RETURN);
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

/* ------------------------------------------- steps: changes that are not saved */

static void change_and_leave(void) {
    retype(form()->host, "elsewhere");
    choose("local");
}
static int is_kept(void) { return !asks(); }
static void leave_again(void) {
    CHECK(is_gpu() && says(form()->host, "value", "elsewhere") && says(form()->title, "text", "gpu"));
    choose("local");
}
static void at_discarded(void) {
    CHECK(file_is_as_before());
    choose("gpu"); /* nothing is changed: no question */
}
static void change_login(void) {
    CHECK(!asks() && says(form()->host, "value", HOST));
    pick_next(form()->login);
}
static void add_after_login(void) { from_menu(1); }
static void at_new_form(void) {
    CHECK(has_focus(form()->name));
    CHECK(!asks() && says(form()->host, "value", "") && says(form()->login, "value", "token"));
    CHECK(nodis_node_state(form()->remove) & NODIS_STATE_DISABLED);
    type_text("x");
    click(form()->add);
}
static void at_no_answer(void) {
    CHECK(is_new() && says(form()->name, "value", "x"));
    lab_app_show(app, LAB_PAGE_JOBS); /* another page is no loss: it does not ask */
    from_menu(0);
}
static void at_same_form(void) {
    CHECK(!asks() && says(form()->name, "value", "x") && file_is_as_before());
    close_window();
}

/* ---------------------------- steps: another profile, while the form has changes (round 4c, item 11) */

static int is_switch_asked(void) { return app->form.dialog && nodis_node_rect(app->form.dialog).w > 0; }
static int is_switch_left(void) { return !app->form.dialog; }
static void edit_then_switch(void) {
    CHECK(is_gpu() && !lab_settings_is_changed(form()));
    retype(form()->host, "elsewhere");
}
static int is_edited(void) { return lab_settings_is_changed(form()); }
static void switch_to_local(void) { lab_app_switch(app, "local"); } /* (as the avatar's menu does, which Home opens) */
static void go_back(void) {
    CHECK(has(app->form.dialog, "|Save the changes in Settings?|The Settings form has changes that are not saved. "
                                "Save them or discard them before switching to local.|Discard|Go back|Save"));
    CHECK(has_focus(app->form.send));
    click(app->form.cancel);
}
static void at_gone_back(void) {
    CHECK(!strcmp(lab_or_none(app->status->profile), "gpu") && says(form()->host, "value", "elsewhere") && file_is_as_before());
    lab_app_switch(app, "local");
}
static void discard_then_switch(void) { click(app->form.other); }
static void at_discarded_then_switched(void) {
    CHECK(is_switch_left() && file_is_as_before() && !lab_settings_is_changed(form()));
    lab_app_switch(app, "gpu"); /* (nothing is changed: no question) */
}
static int is_back_on_gpu(void) { return !app->form.dialog && connected() && !strcmp(lab_or_none(app->status->profile), "gpu"); }
static void edit_to_save(void) {
    if (!is_gpu()) choose("gpu");
    retype(form()->host, "localhost"); /* (the same server: what is saved still works) */
}
static void save_then_switch(void) { click(app->form.send); }
static void at_saved_then_switched(void) {
    CHECK(is_switch_left() && file_has("host = localhost") && !lab_settings_is_changed(form()));
    CHECK(shows_outcome("Saved"));
    close_window();
}

/* ----------------------------------------------------- steps: a profile goes */

/* the default profile gpu, then studio; projects are remembered for both */
static void with_projects(void) {
    char text[1024];
    with_server();
    new_server(&studio);
    snprintf(text, sizeof text,
             "# mine\ndefault = gpu\n\n[gpu]\nhost = " HOST "\nport = %d\ntoken = " TOKEN "\n\n# the office\n[studio]\n"
             "host = " HOST "\nport = %d\ntoken = %s\n\n[local]\nmode = local\n", gpu.port, studio.port, studio.token);
    CHECK(write_private(conf, text) == 0);
    write_state("studio = chess\ngpu = music\n");
}
static void see_local(void) {
    CHECK(!(nodis_node_state(form()->remove) & NODIS_STATE_DISABLED));
    choose("local");
}
static void at_local_stays(void) {
    CHECK(nodis_node_state(form()->remove) & NODIS_STATE_DISABLED);
    choose("studio");
}
static int is_studio_form(void) { return !strcmp(lab_or_none(form()->was.name), "studio"); }
static void click_delete(void) { click(form()->remove); }
static void delete_after_all(void) {
    CHECK(file_is_as_before() && is_studio_form() && state_is("studio = chess\ngpu = music\n"));
    click(form()->remove);
}
/* another one than the one in use */
static int is_deleted(void) { return shows_outcome("studio is deleted") && app->status->profile_count == 2; }
static void at_deleted(void) {
    CHECK(connected() && !strcmp(lab_or_none(app->status->profile), "gpu") && !strcmp(lab_or_none(form()->was.name), "gpu"));
    CHECK(!has(form()->list, "|studio|") && !has(app->topbar.profiles, "|studio|"));
    CHECK(file_has("\n\n# the office\n\n[local]\nmode = local\n") && !file_has_password());
    CHECK(file_has("# mine\ndefault = gpu\n\n[gpu]\n") && state_is("gpu = music\n"));
    click(form()->remove);
}
/* the default one, in use: then the program uses this computer */
static void at_default_deleted(void) {
    const char *const args[] = {cli_program, "show", "device", NULL};
    CHECK(shows_outcome("gpu is deleted") && !strcmp(lab_or_none(form()->was.name), "local") && state_is(""));
    CHECK(has(form()->list, "|local|this computer · current") && !has(form()->list, "|gpu|"));
    cli_run(args);
    CHECK(cli_says("Device: cpu, ready"));
    close_window();
}

static void use_studio(void) { lab_app_switch(app, "studio"); }
static void at_studio_project(void) {
    CHECK(same_text(app->status->role_project, "chess"));
    open_settings();
}
/* one that was chosen by its name: the program says that it is not there */
static int is_missing(void) { return not_connected() && strstr(status_error(), "There is no profile studio"); }
static void at_missing(void) {
    const char *const args[] = {cli_program, "show", "device", "--profile", "studio", NULL};
    int code = 0;
    char *said = run_program(args, NULL, &code);
    CHECK(code == 2 && said && strstr(said, "error: --profile studio: no [studio] in "));
    SDL_free(said);
    CHECK(!strcmp(lab_or_none(form()->was.name), "gpu") && !has(form()->list, "current") && file_has("default = gpu"));
    lab_app_switch(app, "gpu");
}

/* -------------------------------------- steps: from Home, to correct what is wrong */

static nodis_node *correct(void) { return app->home.correct; }
static int is_wrong_now(void) { return not_connected() && in_window(correct()); }

static void with_wrong_password(void) {
    with_server();
    write_profile(gpu.port, "user = boss\npassword = old-one");
}
static void at_wrong_password(void) {
    keep_file();
    CHECK(has(app->home.problem, "|The saved password is wrong|the user name or the password is not valid"));
    CHECK(app->status->retry_ms == 0 && is_closed()); /* it is not tried again, and not asked for */
    click(correct());
}
static int is_in_password(void) { return is_open() && has_focus(form()->password.input); }
static void correct_password(void) {
    CHECK(!strcmp(lab_or_none(form()->was.name), "gpu") && says(form()->password.input, "value", "old-one"));
    CHECK(is_secret(&form()->password));
    retype(form()->password.input, PASSWORD);
    press(SDLK_RETURN);
}
static void at_corrected_password(void) {
    CHECK(file_has("user = boss\npassword = " PASSWORD "\n") && shows_outcome("Saved"));
    close_window();
}
/* the user has begun with something else: it is asked about first */
static void choose_local(void) { choose("local"); }
static void change_name(void) { retype(form()->name, "here"); }
static int is_here(void) {
    const char *name = "";
    nodis_node_get_string(form()->name, "value", &name);
    return !strcmp(name, "here");
}
static void leave_changed(void) { lab_app_show(app, LAB_PAGE_HOME); }
static int is_home(void) { return app->pages.current == LAB_PAGE_HOME && is_wrong_now(); }
static void click_correct(void) { click(correct()); }

/* A refused login is tried again only when the user wants it, whatever else happens. */
#define SHORT_MS 50 /* between two checks */
/* when the status was from that a step before saw (another status may get its address) */
static unsigned long long before;
static int has_new_status(void) { return app->status->last_checked != before; }
static Uint64 quiet_until;
static void wait_quietly(void) {
    before = app->status->last_checked;
    quiet_until = SDL_GetTicks() + 30 * SHORT_MS;
}
static int is_quiet(void) { return SDL_GetTicks() >= quiet_until; }
static int is_anew(void) { return is_wrong_now() && has_new_status(); }
static void check_failed(const char *title, const char *why, int times) {
    char want[200];
    snprintf(want, sizeof want, "|%s|%s", title, why);
    CHECK(same_text(texts(app->home.problem), want));
    CHECK(app->status->retry_ms == 0 && !strstr(texts(app->home.views[LAB_CONNECTION_NONE]), "Trying again"));
    CHECK(logins_refused(&gpu) == times);
}
static void check_refused(const char *title, int times) {
    check_failed(title, "the user name or the password is not valid", times);
}
static void check_wrong(int times) { check_refused("The saved password is wrong", times); }

static unsigned long long refused_at;
static void at_first(void) {
    check_wrong(1);
    refused_at = app->status->last_checked;
    wait_quietly();
}
static void after_first(void) {
    CHECK(!has_new_status());
    check_wrong(1);
    lab_app_switch(app, "local");
}
/* another profile and back: what is known shows, with the time it is from */
static int is_gpu_again(void) { return is_wrong_now() && !strcmp(lab_or_none(app->status->profile), "gpu"); }
static void at_gpu_again(void) {
    check_wrong(1);
    CHECK(app->status->last_checked == refused_at);
    before = app->status->last_checked;
    click(app->home.retry);
}
static void at_retried(void) {
    check_wrong(2);
    CHECK(app->status->last_checked > refused_at);
    wait_quietly();
}
static void after_retry(void) {
    CHECK(!has_new_status());
    check_wrong(2);
    open_settings();
}
static void rename_gpu(void) {
    retype(form()->name, "big"); /* not the password: it stays refused */
    press(SDLK_RETURN);
}
static int is_refused_now(void) { return not_connected() && app->status->failure == LAB_FAILURE_SAVED_PASSWORD; }
static int is_big(void) { return is_refused_now() && !strcmp(lab_or_none(app->status->profile), "big"); }
static void at_big(void) {
    check_wrong(2);
    retype(form()->password.input, PASSWORD);
    press(SDLK_RETURN);
}
static void at_boss_once(void) {
    CHECK(logins_refused(&gpu) == 2);
    close_window();
}

/* another wrong one, then the first again: the user saved it, so it is tried; and the server goes away meanwhile */
static void save_other(void) {
    check_wrong(1);
    before = app->status->last_checked;
    open_settings();
}
static void type_other(void) {
    retype(form()->password.input, "other");
    press(SDLK_RETURN);
}
static int is_refused_twice(void) { return is_refused_now() && logins_refused(&gpu) == 2; }
static void type_first(void) {
    retype(form()->password.input, "old-one");
    press(SDLK_RETURN);
}
static int is_refused_thrice(void) { return is_refused_now() && logins_refused(&gpu) == 3; }
static void retry_without_server(void) {
    check_wrong(3);
    stop_server(&gpu);
    lab_app_show(app, LAB_PAGE_HOME);
    lab_backend_refresh(app->backend);
}
static int is_unreached(void) { return not_connected() && app->status->failure == LAB_FAILURE_UNREACHED; }
static void server_returns(void) {
    CHECK(has(app->home.problem, "|Can't reach " HOST "|") && app->status->retry_ms == 0);
    start_server(&gpu);
    wait_quietly();
}
static void after_return(void) {
    CHECK(!has_new_status() && logins_refused(&gpu) == 3);
    click(app->home.retry);
}
static void at_fourth(void) {
    check_wrong(4);
    close_window();
}

/* one that a command prints, and one that is typed */
static void with_command(void) {
    with_server();
    write_profile(gpu.port, "user = boss\npassword_command = echo no");
}
static void at_command(void) {
    check_refused(HOST " refused the login", 1);
    wait_quietly();
}
static void after_command(void) {
    CHECK(!has_new_status());
    check_refused(HOST " refused the login", 1);
    write_profile(gpu.port, "user = boss\npassword_command = echo " PASSWORD);
    click(app->home.retry);
}
static void type_no(void) {
    type_text("no");
    press(SDLK_RETURN);
}
static void at_no(void) {
    CHECK(logins_refused(&gpu) == 1);
    wait_quietly();
}
static void type_no_again(void) {
    CHECK(!has_new_status() && logins_refused(&gpu) == 1);
    retype(dialog()->input, "no"); /* the user wants it */
    press(SDLK_RETURN);
}
static int is_no_again(void) { return is_wrong() && logins_refused(&gpu) == 2; }

/* the same with a token */
#define REFUSED HOST " refused the login"
static void check_token(int times) { check_failed(REFUSED, "the token is not valid", times); }
static void with_wrong_token(void) {
    with_server();
    write_profile(gpu.port, "token = old-one");
}
static int is_token_refused(void) { return not_connected() && app->status->failure == LAB_FAILURE_REFUSED; }
static void at_token_refused(void) {
    check_token(1);
    wait_quietly();
}
static void leave_token(void) {
    CHECK(!has_new_status());
    check_token(1);
    lab_app_switch(app, "local");
}
static void at_token_again(void) {
    check_token(1);
    CHECK(!has_new_status()); /* what is known, with the time it is from */
    click(app->home.retry);
}
static int is_token_anew(void) { return is_token_refused() && has_new_status(); }
static void at_token_retried(void) {
    check_token(2);
    wait_quietly();
}
static void after_token_retry(void) {
    CHECK(!has_new_status());
    check_token(2);
    open_settings();
}
static int is_big_token(void) { return is_token_refused() && !strcmp(lab_or_none(app->status->profile), "big"); }
static void save_other_token(void) {
    check_token(2);
    retype(form()->token.input, "other");
    press(SDLK_RETURN);
}
static int is_other_refused(void) { return is_token_refused() && logins_refused(&gpu) == 3; }
static void save_first_token(void) {
    retype(form()->token.input, "old-one"); /* the user wants it, though it was refused */
    press(SDLK_RETURN);
}
static int is_first_refused(void) { return is_token_refused() && logins_refused(&gpu) == 4; }
static void save_right_token(void) {
    check_token(4);
    retype(form()->token.input, TOKEN);
    press(SDLK_RETURN);
}
static int is_sam(void) { return connected() && !strcmp(app->status->user, "sam"); }
static void at_sam(void) {
    CHECK(logins_refused(&gpu) == 4);
    close_window();
}

/* A project is asked for as the connection is lost: its request signs in anew. When that is refused, it is one attempt,
 * not another one to check the connection. */
static int answered;
static void on_no_project(const char *error, void *user) {
    CHECK(error && strstr(error, "the token is not valid") && !user);
    answered = 1;
}
static void with_wrong_token_stopped(void) {
    with_wrong_token();
    stop_server(&gpu);
}
static void create_late(void) {
    static const lab_change create = {LAB_CHANGE_CREATE, "late", NULL, NULL, 0, 0, NULL};
    start_server(&gpu);
    lab_backend_change(app->backend, &create, on_no_project, NULL);
}
static int is_answered(void) { return answered && is_token_refused(); }

/* no server there: it is tried again and again, and found when it comes back, though nobody asks */
static int checks_seen;
static void with_stopped_server(void) {
    with_server();
    stop_server(&gpu);
}
static void at_unreached(void) {
    CHECK(app->status->retry_ms == SHORT_MS && has(app->home.again, "|Trying again every 1 s"));
    before = app->status->last_checked;
}
static int is_tried_often(void) {
    CHECK(!connected());
    if (is_unreached() && has_new_status()) {
        before = app->status->last_checked;
        checks_seen++;
    }
    return checks_seen >= 5;
}
static void bring_server(void) { start_server(&gpu); }

/* two profiles with a mistake each; that of the one in use keeps the whole file from being read */
#define BROKEN "token " TOKEN
static void with_broken(void) {
    char text[1024];
    with_server();
    snprintf(text, sizeof text,
             "# mine\ndefault = gpu\n[gpu]\nhost = " HOST "\nport = %d\n" BROKEN "\n[other]\nhost = far.example\n"
             "colour = red\nport = none\n", gpu.port);
    CHECK(write_private(conf, text) == 0);
}
static int shows_line(const char *want) {
    const char *line = "";
    nodis_node_get_string(form()->line.input, "value", &line);
    return in_window(form()->repair) && !strcmp(line, want);
}
static void at_broken(void) {
    keep_file();
    CHECK(has(app->home.problem, "|Your settings have a problem|A line in client.conf is not of the form"));
    click(correct());
}
static int is_in_line(void) { return is_open() && has_focus(form()->line.input); }
static void at_line(void) {
    CHECK(shows_line(BROKEN) && !in_window(form()->form) && is_secret(&form()->line));
    CHECK(has(form()->repair, "|A line in client.conf is not of the form: name = value|"));
    CHECK(!has(form()->list, "New profile"));
    retype(form()->line.input, "token: " TOKEN);
    press(SDLK_RETURN);
}
static int is_still_wrong(void) { return has(form()->line_outcome, "is not of the form"); }
static void at_still_wrong(void) {
    CHECK(file_is_as_before() && shows_line("token: " TOKEN) && not_connected());
    retype(form()->line.input, "token = " TOKEN);
    click(form()->save_line);
}
static void at_repaired(void) {
    CHECK(file_has("\n[gpu]\nhost = " HOST "\nport = "));
    CHECK(file_has("\ntoken = " TOKEN "\n[other]\nhost = far.example\n"));
    CHECK(in_window(form()->form) && !in_window(form()->repair) && !strcmp(lab_or_none(form()->was.name), "gpu"));
    CHECK(shows_outcome("Saved") && says(form()->token.input, "value", TOKEN));
    choose("other");
}
static int is_colour(void) { return shows_line("colour = red"); }
static const lab_status *unchanged; /* the status that has the change makes the list anew */
static void at_colour(void) {
    unchanged = app->status;
    CHECK(has(form()->repair, "|other|The profile other has a line for a setting that does not exist|"));
    click(form()->take_out);
}
static int is_port(void) { return shows_line("port = none") && app->status != unchanged; }
static void at_port(void) {
    CHECK(connected() && file_has("\n[other]\nhost = far.example\nport = none\n")); /* it goes on meanwhile */
    retype(form()->line.input, "port = 7");
    choose("gpu");
}
static void at_other_line(void) {
    CHECK(shows_line("port = 7") && !strcmp(lab_or_none(form()->was.name), "other"));
    click(form()->save_line);
}
static int is_other(void) { return in_window(form()->form) && !strcmp(lab_or_none(form()->was.name), "other"); }
static void at_other(void) {
    CHECK(says(form()->port, "value", "7") && shows_outcome("Saved"));
    close_window();
}

/* a profile without a host: it is the form that has it */
static void without_host(void) { CHECK(write_private(conf, "default = gpu\n[gpu]\nmode = remote\ntoken = x\n") == 0); }
static void at_no_host(void) {
    CHECK(has(app->home.problem, "|Your settings have a problem|The profile gpu has no host"));
    click(correct());
}
static void at_form_without_host(void) {
    CHECK(in_window(form()->form) && says(form()->host, "value", "") && shows_outcome("The profile gpu has no host"));
    close_window();
}

/* A busy disk: the program that is tested is linked with this one in the place of the system's. */
#define DISK_MS 1000
static int is_disk_busy;
#ifndef _WIN32
int fsync(int fd) {
    (void)fd;
    if (is_disk_busy) SDL_Delay(DISK_MS);
    return 0;
}
#endif

/* the window goes on while a profile is saved, and what is clicked then comes after that */
static void save_slowly(void) {
    is_disk_busy = 1;
    retype(form()->host, "localhost");
    press(SDLK_RETURN);
}
static int is_saving(void) { return form()->is_saving && shows_outcome("Saving…"); }
static void leave_while_saving(void) {
    measure_passes();
    CHECK(file_is_as_before());
    choose("local");
    click(app->sidemenu.toggle);
}
static int is_collapsed(void) { return app->sidemenu.collapsed; }
static void at_collapsed(void) {
    CHECK(form()->is_saving && file_is_as_before() && !strcmp(lab_or_none(form()->was.name), "gpu"));
}
/* (the list is built anew for it) */
static int is_local_shown(void) {
    return is_local() && nodis_node_rect(nodis_node_first_child(form()->list)).w > 0;
}
static void at_saved_slowly(void) {
    printf("the disk took %d ms, the longest pass of the window %.1f ms\n", DISK_MS, longest_pass_ms());
    CHECK(longest_pass_ms() < DISK_MS / 2.0);
    CHECK(file_has("[gpu]\nhost = localhost\n") && !asks());
    choose("gpu");
}
static void rename_slowly(void) {
    retype(form()->name, "main"); /* (two files are written) */
    click(form()->save);
}
static void type_while_saving(void) { retype(form()->port, "7"); }
static int is_saved(void) { return !form()->is_saving && !strcmp(lab_or_none(form()->was.name), "main"); }
static int is_saved_shown(void) {
    return is_saved() && nodis_node_rect(nodis_node_first_child(form()->list)).w > 0;
}
static void at_typed(void) {
    CHECK(shows_outcome("Saved") && says(form()->port, "value", "7") && state_is("other = x\nmain = music\n"));
    CHECK(file_has("default = main\n[main]\nhost = localhost\n") && says(form()->title, "text", "main"));
    choose("local"); /* what was typed meanwhile is not saved: it asks */
}
static void choose_main(void) { choose("main"); }
static int is_main(void) { return !strcmp(lab_or_none(form()->was.name), "main"); }
static int is_deleting(void) { return form()->is_saving && shows_outcome("Deleting…"); }
static void at_deleting(void) {
    CHECK(file_has("[main]"));
    measure_passes();
}
static int is_main_gone(void) { return shows_outcome("main is deleted"); }
static void at_main_gone(void) {
    CHECK(longest_pass_ms() < DISK_MS / 2.0 && !strcmp(lab_or_none(form()->was.name), "local") && state_is("other = x\n"));
    close_window();
}

/* the window is closed while a profile is saved: it is saved */
static void close_while_saving(void) {
    CHECK(file_is_as_before());
    close_window();
}

/* -------------------------------------------------------------- scenarios */

static void with_two(void) {
    with_server();
    new_server(&studio);
}
static void with_state(void) {
    with_server();
    write_state("gpu = music\nother = x\n");
}
static void with_user(void) {
    with_server();
    write_profile(gpu.port, "user = boss");
}

static const scenario scenarios[] = {
    {"edit", with_state, LONG_MS, LONG_MS,
     {{connected, open_settings}, {is_open, at_current}, {token_shows, at_token}, {is_local, at_local},
      {is_gpu, change_host}, {is_reconnected, at_reconnected}, {is_renamed, at_renamed}, {is_refused, at_refused},
      {is_open, at_kept}, {is_renamed_long, at_renamed_long}}},
    {"add", with_two, LONG_MS, LONG_MS,
     {{connected, add_profile}, {is_new, type_new}, {is_unauthorized, at_unauthorized}, {works, at_works},
      {is_listed, at_listed}, {is_studio_shown, at_studio}, {is_local, test_local}, {local_works, close_window}}},
    {"password", with_user, LONG_MS, LONG_MS,
     {{is_asking, type_wrong}, {is_wrong, type_right}, {is_boss, at_boss}, {is_this_computer, back_to_gpu},
      {is_boss, lose_server}, {not_connected, server_is_back}, {is_boss, at_boss_still}, {is_open, rename_it},
      {is_my_gpu, at_my_gpu}, {is_asking, close_window}}},
    {"save", with_user, LONG_MS, LONG_MS,
     {{is_asking, type_wrong}, {is_wrong, type_right_and_save}, {is_boss, at_saved}, {is_open, at_saved_form},
      {is_boss_again, clear_password}, {is_asking, at_cleared}}},
    {"cancel", with_user, LONG_MS, LONG_MS,
     {{is_asking, escape}, {is_left, at_left}, {is_asking, click_beside}, {is_left, retry}, {is_asking, close_window}}},
    {"login", with_server, LONG_MS, LONG_MS,
     {{connected, open_settings}, {is_open, to_password}, {has_account, test_without}, {lacks_password, test_with},
      {works, at_works_as_boss}, {is_boss, at_saved_login}}},
#ifndef _WIN32
    {"busy-disk", with_state, LONG_MS, LONG_MS,
     {{connected, open_settings}, {is_open, save_slowly}, {is_saving, leave_while_saving},
      {is_collapsed, at_collapsed}, {is_local_shown, at_saved_slowly}, {is_gpu, rename_slowly},
      {is_saving, type_while_saving}, {is_saved_shown, at_typed}, {asks, agree}, {is_local_shown, choose_main},
      {is_main, click_delete}, {asks, agree}, {is_deleting, at_deleting}, {is_main_gone, at_main_gone}}},
    {"close-saving", with_server, LONG_MS, LONG_MS,
     {{connected, open_settings}, {is_open, save_slowly}, {is_saving, close_while_saving}}},
#endif
    {"discard", with_server, LONG_MS, LONG_MS,
     {{connected, open_settings}, {is_open, change_and_leave}, {asks, escape}, {is_kept, leave_again}, {asks, agree},
      {is_local, at_discarded}, {is_gpu, change_login}, {has_account, add_after_login}, {asks, agree},
      {is_new, at_new_form}, {asks, escape}, {is_kept, at_no_answer}, {is_open, at_same_form}}},
    {"switch", with_server, LONG_MS, LONG_MS,
     {{connected, open_settings}, {is_open, edit_then_switch}, {is_edited, switch_to_local}, {is_switch_asked, go_back},
      {is_switch_left, at_gone_back}, {is_switch_asked, discard_then_switch}, {is_this_computer, at_discarded_then_switched},
      {is_back_on_gpu, edit_to_save}, {is_edited, switch_to_local}, {is_switch_asked, save_then_switch}, {is_this_computer, at_saved_then_switched}}},
    {"delete", with_projects, LONG_MS, LONG_MS,
     {{connected, open_settings}, {is_open, see_local}, {is_local, at_local_stays}, {is_studio_form, click_delete},
      {asks, escape}, {is_kept, delete_after_all}, {asks, agree}, {is_deleted, at_deleted}, {asks, agree},
      {is_this_computer, at_default_deleted}}},
    {"missing", with_projects, LONG_MS, LONG_MS,
     {{connected, use_studio}, {is_studio, at_studio_project}, {is_open, click_delete}, {asks, agree},
      {is_missing, at_missing}, {connected, close_window}}},
    {"wrong-password", with_wrong_password, LAB_CHECK_INTERVAL_MS, LONG_MS,
     {{is_wrong_now, at_wrong_password}, {is_in_password, correct_password}, {is_boss, at_corrected_password}}},
    {"refused", with_wrong_password, SHORT_MS, LONG_MS,
     {{is_wrong_now, at_first}, {is_quiet, after_first}, {is_this_computer, back_to_gpu},
      {is_gpu_again, at_gpu_again}, {is_anew, at_retried}, {is_quiet, after_retry}, {is_open, rename_gpu},
      {is_big, at_big}, {is_boss, at_boss_once}}},
    {"refused-again", with_wrong_password, SHORT_MS, LONG_MS,
     {{is_wrong_now, save_other}, {is_open, type_other}, {is_refused_twice, type_first},
      {is_refused_thrice, retry_without_server}, {is_unreached, server_returns}, {is_quiet, after_return},
      {is_anew, at_fourth}}},
    {"refused-command", with_command, SHORT_MS, LONG_MS,
     {{is_wrong_now, at_command}, {is_quiet, after_command}, {is_boss, close_window}}},
    {"refused-typed", with_user, SHORT_MS, LONG_MS,
     {{is_asking, type_no}, {is_wrong, at_no}, {is_quiet, type_no_again}, {is_no_again, close_window}}},
    {"refused-token", with_wrong_token, SHORT_MS, LONG_MS,
     {{is_token_refused, at_token_refused}, {is_quiet, leave_token}, {is_this_computer, back_to_gpu},
      {is_token_refused, at_token_again}, {is_token_anew, at_token_retried}, {is_quiet, after_token_retry},
      {is_open, rename_gpu}, {is_big_token, save_other_token}, {is_other_refused, save_first_token},
      {is_first_refused, save_right_token}, {is_sam, at_sam}}},
    {"refused-creating", with_wrong_token_stopped, LONG_MS, LONG_MS,
     {{is_unreached, create_late}, {is_answered, at_token_refused}, {is_quiet, close_window}}},
    {"unreached", with_stopped_server, SHORT_MS, LONG_MS,
     {{is_unreached, at_unreached}, {is_tried_often, bring_server}, {is_sam, close_window}}},
    {"wrong-ask", with_wrong_password, LONG_MS, LONG_MS,
     {{is_wrong_now, open_settings}, {is_open, choose_local}, {is_local, change_name}, {is_here, leave_changed},
      {is_home, click_correct}, {asks, agree}, {is_gpu, close_window}}},
    {"broken", with_broken, LONG_MS, LONG_MS,
     {{is_wrong_now, at_broken}, {is_in_line, at_line}, {is_still_wrong, at_still_wrong}, {connected, at_repaired},
      {is_colour, at_colour}, {is_port, at_port}, {asks, escape}, {is_kept, at_other_line}, {is_other, at_other}}},
    {"no-host", without_host, LONG_MS, LONG_MS,
     {{is_wrong_now, at_no_host}, {is_open, at_form_without_host}}},
    {"silent", with_silence, LONG_MS, LONG_MS,
     {{connecting, open_settings}, {is_open, test_silent}, {is_testing, change_while_testing},
      {is_cancelled, test_and_close}, {is_testing, close_window}}},
};

int main(int argc, char **argv) {
    int code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    if (argc > 1 && !strcmp(argv[1], "close-saving") && !file_has("[gpu]\nhost = localhost\n")) code = 1;
    cli_free();
    SDL_free(kept);
    return code;
}
