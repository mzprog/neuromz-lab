/* projects_test.c — the Projects page: what it shows is what the neuromz program shows for the same server and user,
 * and what is done there is what the program's commands do. One scenario of those at the end, as connect_test.
 *
 *   projects_test SCENARIO NEUROMZ-SERVER NEUROMZ DIR     DIR: a folder for its files */
#include "format.h"
#include "shown.h"
#include "ui.h"

#include <SDL3/SDL_keycode.h>

#include <stdio.h>
#include <string.h>

#define LONG_MS 600000 /* an interval that does not come: what changes was asked for */
#define MANY 80
#define MODELS 1000

static lab_projects *page(void) { return &app->projects; }
static lab_project_view *one(void) { return &app->projects.one; }
static nodis_node *body(lab_project_card c) { return one()->cards[c].body; }
static int is_laid_out(const nodis_node *n) { return n && in_window(n) && nodis_node_rect(n).w > 0; }

/* ----------------------------------------------------------- the server */

static void add_dataset(const char *file, int rows) {
    char path[1024];
    write_table(file, rows, 0);
    in_dir(path, sizeof path, file);
    cli_in_music("datasets", "upload", path, NULL);
}

/* two datasets, a model and the job that trained it, and another user */
static void with_music(void) {
    const char *const create[] = {cli_program, "--profile", "gpu", "--project", "music", "new", "2", "3", "1",
                                  "--name", "xor", NULL};
    char songs[1024];
    const char *const train[] = {cli_program, "--profile", "gpu", "--project", "music", "-m", "xor", "train", songs,
                                 "--inputs", "0-1", "--targets", "2", "--epochs", "2", "--device", "cpu", NULL};
    const char *const bob[] = {"name", "bob", NULL};
    with_server();
    as_admin(&gpu, "users.create", bob, NULL, 0);
    in_dir(songs, sizeof songs, "songs.csv");
    add_dataset("songs.csv", 40);
    add_dataset("more-songs.csv", 4000);
    cli_run(create);
    cli_run(train);
}

/* so many that they do not fit in the window */
static void with_many(void) {
    char name[32];
    const char *const project[] = {"name", name, "owner", "sam", NULL};
    int i;
    with_server();
    for (i = 2; i < MANY; i++) {
        snprintf(name, sizeof name, "project-%02d", i);
        as_admin(&gpu, "projects.create", project, NULL, 0);
    }
}

#define ANN_TOKEN "ann-" TOKEN
#define READ_TOKEN "read-" TOKEN

/* ann reads in `music`, and one login of hers may do more elsewhere; rita's may only read */
static void with_ann(void) {
    static const char *const users[] = {"ann", "rita"};
    char text[1024];
    size_t i;
    gpu.others = "ann train " ANN_TOKEN "\nrita read " READ_TOKEN "\n";
    with_server();
    for (i = 0; i < COUNT(users); i++) {
        const char *const grant[] = {"name", "music", "user", users[i], "role", i ? "owner" : "reader", NULL};
        as_admin(&gpu, "projects.grant", grant, NULL, 0);
    }
    snprintf(text, sizeof text,
             "default = ann\n[ann]\nhost = " HOST "\nport = %d\ntoken = " ANN_TOKEN "\n"
             "[rita]\nhost = " HOST "\nport = %d\ntoken = " READ_TOKEN "\n", gpu.port, gpu.port);
    CHECK(write_private(conf, text) == 0);
}

/* the user is the server's admin */
static void with_admin(void) {
    with_server();
    set_variable("LAB_TEST_PASSWORD", PASSWORD);
    write_profile(gpu.port, "user = boss\npassword_env = LAB_TEST_PASSWORD");
}

/* a thousand models in a project */
static void with_models(void) {
    char name[64];
    int i;
    with_music();
    stop_server(&gpu);
    for (i = 1; i < MODELS; i++) {
        snprintf(name, sizeof name, "model-%04d", i);
        copy_stored("xor", name);
    }
    start_server(&gpu);
    write_profile(gpu.port, "token = " TOKEN);
}

/* client.state, to free with SDL_free; NULL: there is none */
static char *remembered(void) {
    char path[1024];
    in_dir(path, sizeof path, "client.state");
    return SDL_LoadFile(path, NULL);
}

/* The program's `project use NAME` leaves client.state as Lab did. */
static void check_remembered(const char *name, const char *want) {
    char *lab = remembered(), *program;
    CHECK(same_text(lab ? lab : "", want));
    cli("project", "use", name, NULL);
    program = remembered();
    CHECK(same_text(lab ? lab : "", program ? program : ""));
    SDL_free(lab);
    SDL_free(program);
}

/* ------------------------------------------------------------------ steps */

static void go_to_page(void) { click(app->sidemenu.entries[LAB_PAGE_PROJECTS].button); }
static int is_list(void) { return is_laid_out(page()->new_project); }
static nodis_node *row(const char *name) {
    nodis_node *n = lab_rows_find(&page()->list.rows, name);
    CHECK(n != NULL);
    return n;
}
/* all about this one shows */
static int is_open(const char *name) {
    return !strcmp(one()->name, name) && is_laid_out(one()->cards[LAB_PROJECT_ABOUT].panel);
}
static int is_music(void) { return is_open("music"); }
static void open_music(void) { click(row("music")); }
static void go_back(void) { click(one()->back); }

/* a question is open: its texts and its buttons (Nodis's: a panel over all else, with Cancel and OK at its end) */
static int agree_asked;
static int is_asked(void) { return one()->agreed && agree_asked++ > 2; }
static void answer(int yes) {
    agree_asked = 0;
    if (yes) press(SDLK_TAB); /* (Cancel has the focus) */
    press(SDLK_RETURN);
}
static void agree(void) { answer(1); }

/* what the open question says; only the window knows */
static int outcome_is(const char *text) {
    const char *shown = "";
    nodis_node_get_string(one()->outcome, "text", &shown);
    return !one()->waiting && !one()->agreed && !strncmp(shown, text, strlen(text)) && shown[0];
}
static int has_outcome(void) { return outcome_is(""); }

/* ------------------------------------------------------- steps: the list */

/* each project with its size, and which is current, as `project list` says */
static void check_list(void) {
    const lab_status *s = app->status;
    nodis_node *n = nodis_node_first_child(page()->list.rows.box);
    char want[200], size[48];
    size_t i;
    cli("project", "list", NULL, NULL);
    CHECK(nodis_node_child_count(page()->list.rows.box) == s->project_count);
    for (i = 0; i < s->project_count && n; i++, n = nodis_node_next_sibling(n)) {
        const lab_project *p = &s->projects[i];
        lab_format_bytes(p->usage, size, sizeof size);
        snprintf(want, sizeof want, "|%s%s|%s", p->name, strcmp(p->name, s->role_project) ? "" : "|current", size);
        CHECK(same_text(texts(n), want));
        snprintf(want, sizeof want, "%s%-20s owner %-14s %-10s", p->is_default ? "*" : " ", p->name, p->owner, size);
        CHECK(cli_says(want));
    }
}
static void at_list(void) {
    CHECK(!in_window(page()->use_default) && !in_window(page()->missing) && !in_window(page()->notice));
    check_list();
    click(page()->new_project);
}
static int is_dialog(void) { return app->form.dialog && nodis_node_rect(app->form.dialog).w > 0; }
static void type_new(void) {
    CHECK(app->form.count == 1); /* (sam is no admin: the project is sam's) */
    type_text("a-project-with-a-name-that-is-as-long-as-a-name-of-one-can-be-1x");
    press(SDLK_RETURN);
}
static int is_created(void) { return !app->form.dialog && app->status->project_count == 3; }
static void at_created(void) {
    check_list();
    close_window();
}

/* --------------------------------------------------- steps: the keyboard */

static nodis_node *at; /* the row that Tab should be on */
static int tabs, spaced;
static void start_tabbing(void) {
    CHECK(app->status->project_count == MANY);
    lab_rows_focus(&page()->list.rows, "default");
    at = nodis_node_first_child(page()->list.rows.box);
}
/* the row is all in what the list shows */
static int in_view(const nodis_node *n) {
    nodis_rect r = nodis_node_rect(n), view = nodis_node_rect(page()->list_view);
    return r.h > 0 && r.y >= view.y - 1 && r.y + r.h <= view.y + view.h + 1;
}
/* Tab goes to each row in turn, and brings it into view */
static int all_tabbed(void) {
    static int laid_out;
    if (laid_out++ % 3) return 0;
    CHECK(has_focus(at) && in_view(at));
    if (!nodis_node_next_sibling(at)) return 1;
    at = nodis_node_next_sibling(at);
    tabs++;
    press(SDLK_TAB);
    return 0;
}
static double offset(void) {
    double y = 0;
    nodis_node_get_number(page()->list_view, "offset_y", &y);
    return y;
}
static void at_last(void) {
    CHECK(tabs == MANY - 1 && offset() > 0);
    press(SDLK_HOME);
}
static int is_at_top(void) { return offset() == 0; }
static void page_down(void) { press(SDLK_PAGEDOWN); }
static int is_a_page_down(void) {
    return offset() == nodis_node_rect(page()->list_view).h - 24;
}
static void press_enter(void) {
    CHECK(has_focus(at)); /* (scrolling leaves it) */
    press(SDLK_RETURN);
}
static int is_last_open(void) { return is_open("project-79"); }
static void at_opened(void) {
    CHECK(has_focus(one()->back));
    press(SDLK_SPACE); /* "All projects" */
}
static void at_list_again(void) {
    CHECK(has_focus(row("project-79")) && in_view(row("project-79")));
    CHECK(!strcmp(one()->name, "") && !in_window(one()->view));
    if (spaced++) close_window();
    else press(SDLK_SPACE); /* opens it, as Enter does */
}
/* a status in between leaves the focus where it is, also when a project is added before it */
static void add_before(void) {
    const char *const project[] = {"name", "another", "owner", "sam", NULL};
    as_admin(&gpu, "projects.create", project, NULL, 0);
    lab_backend_refresh(app->backend);
}
static int is_added(void) { return app->status->project_count == MANY + 1; }
static void at_added(void) {
    CHECK(has_focus(row("project-79")));
    press(SDLK_SPACE);
}

/* --------------------------------------------------- steps: all about one */

/* the value of a name in a card, and the program says `want` with it */
static void check_line(lab_project_card c, const char *name, const char *want) {
    char value[200], text[400];
    value_in(body(c), name, value, sizeof value);
    snprintf(text, sizeof text, want, value);
    CHECK(value[0] && cli_says(text));
}

static void check_stored(lab_project_card c, const char *command) {
    const lab_details *d = app->status->details;
    const lab_stored *all = c == LAB_PROJECT_MODELS ? d->models : d->datasets;
    size_t count = c == LAB_PROJECT_MODELS ? d->model_count : d->dataset_count, i;
    char want[600], size[48], when[32];
    cli_in_music(command, "list", NULL, NULL);
    snprintf(want, sizeof want, " (%d):", (int)count);
    CHECK(cli_says(" in music on ") && cli_says(want));
    for (i = 0; i < count; i++) {
        const lab_stored *x = &all[i];
        lab_format_bytes(x->size, size, sizeof size);
        lab_format_time(x->changed, when, sizeof when);
        snprintf(want, sizeof want, "|%s|%s|", x->name, size);
        CHECK(has(body(c), want));
        if (c == LAB_PROJECT_MODELS)
            snprintf(want, sizeof want, "  %-28s %-7s v%-4lld %-10s %-14s %s", x->name, x->kind, x->version, size,
                     x->owner, when);
        else snprintf(want, sizeof want, "  %-28s %-10s %-10s %-14s %s", x->name, x->kind, size, x->owner, when);
        CHECK(cli_says(want));
        snprintf(want, sizeof want, "%s · %s · %s", x->kind, x->owner, when);
        CHECK(has(body(c), want));
        if (x->made_by[0]) {
            snprintf(want, sizeof want, "made by %s", x->made_by);
            CHECK(has(body(c), want) && cli_says(want));
        }
    }
}

static void check_settings(void) {
    const lab_details *d = app->status->details;
    char want[300];
    size_t i;
    cli_in_music("settings", "show", NULL, NULL);
    CHECK(d->setting_count == 9);
    for (i = 0; i < d->setting_count; i++) {
        const lab_setting *x = &d->settings[i];
        char value[80], shown[200];
        const char *label = lab_format_setting(x->name, x->value, value, sizeof value);
        snprintf(want, sizeof want, "  %-24s %s", x->name, x->value);
        CHECK(cli_says(want) && cli_says(x->source));
        value_in(body(LAB_PROJECT_SETTINGS), label, shown, sizeof shown);
        CHECK(!strncmp(shown, value, strlen(value)));
    }
    CHECK(has(body(LAB_PROJECT_SETTINGS), "|Epochs of a job|77 · the server|"));
    CHECK(has(body(LAB_PROJECT_SETTINGS), "|Project storage|50 MiB · this project|"));
    CHECK(has(body(LAB_PROJECT_SETTINGS), "|Datasets are deleted|never · the server|"));
}

static void limit_music(void) {
    const char *const quota[] = {"project", "music", "key", "quota_mb", NULL};
    as_admin(&gpu, "settings.set", quota, "value", 50);
    open_music();
}

static void at_music(void) {
    char when[32], want[200];
    CHECK(says(one()->title, "text", "music") && !texts(one()->marks)[0] && in_window(one()->use));
    cli("project", "show", "music", NULL);
    check_line(LAB_PROJECT_ABOUT, "Stored", " owner sam            %s ");
    check_line(LAB_PROJECT_ABOUT, "Owner", "  music                owner %s ");
    check_line(LAB_PROJECT_ABOUT, "Your role", " sam (%s)");
    lab_format_time(app->status->details->created, when, sizeof when);
    snprintf(want, sizeof want, "|Created|%s", when);
    CHECK(strlen(when) == 16 && has(body(LAB_PROJECT_ABOUT), want));
    CHECK(has(one()->cards[LAB_PROJECT_MEMBERS].panel, "|Members (1)|sam|owner|"));
    CHECK(app->status->details->model_count == 1 && app->status->details->dataset_count == 2);
    check_stored(LAB_PROJECT_MODELS, "models");
    check_stored(LAB_PROJECT_DATASETS, "datasets");
    cli_in_music("jobs", "list", NULL, NULL);
    CHECK(has(one()->cards[LAB_PROJECT_JOBS].panel, "|Jobs (1)|xor|succeeded|"));
    snprintf(want, sizeof want, "  %-7s %-10s %-11s", app->status->details->jobs[0].id, "train", "succeeded");
    CHECK(cli_says(want) && cli_says("(1 in all"));
    check_settings();
    close_window();
}

/* --------------------------------------------- steps: the current project */

static int home_says(const char *text) { return strstr(texts(app->home.cards[LAB_CARD_PROJECTS].panel), text) != NULL; }

static void use_it(void) {
    CHECK(home_says("|default|current|") && !home_says("|music|current|"));
    click(one()->use);
}
static void at_used(void) {
    CHECK(has(one()->outcome, "|music is the current project now") && has(one()->marks, "|current"));
    CHECK(!in_window(one()->use) && home_says("|music|current|") && !home_says("|default|current|"));
    check_remembered("music", "gpu = music\n");
    CHECK(strstr(cli("project", "show", NULL, NULL), "  music  ")); /* (the program works in it, too) */
    CHECK(says(app->topbar.role, "text", "owner · gpu"));
    /* it stays when the connection is made anew */
    stop_server(&gpu);
    lab_backend_refresh(app->backend);
}
static int is_message(void) { return not_connected() && is_laid_out(page()->message.retry); }
static void at_message(void) {
    CHECK(has(page()->message.view, "|Can't reach " HOST "|cannot connect to " HOST));
    CHECK(!in_window(one()->view) && !in_window(page()->list_view));
    start_server(&gpu);
    click(page()->message.retry);
}
static int is_back(void) { return connected() && is_music(); }
static void at_back(void) {
    CHECK(!strcmp(app->status->role_project, "music") && has(one()->marks, "|current"));
    go_back();
}
static int offers_default(void) { return is_list() && is_laid_out(page()->use_default); }
static void use_default(void) {
    CHECK(has(page()->list.rows.box, "|music|current|"));
    click(page()->use_default);
}
static int has_notice(void) { return is_laid_out(page()->notice); }
static void at_default(void) {
    CHECK(has(page()->notice, "|Your default project is the current one now"));
    CHECK(!in_window(page()->use_default) && has(page()->list.rows.box, "|default|current|"));
    check_remembered("-", "");
    /* one that is gone meanwhile is refused, and nothing is remembered */
    open_music();
}
static void delete_first(void) {
    const char *const project[] = {"name", "music", NULL};
    as_admin(&gpu, "projects.delete", project, NULL, 0);
    click(one()->use);
}
static void at_gone(void) {
    char *state = remembered();
    CHECK(same_text(state ? state : "", ""));
    SDL_free(state);
    CHECK(has(one()->outcome, "|no project named 'music' (or not yours)") && !in_window(one()->cards[0].panel));
    CHECK(!strcmp(app->status->role_project, "default"));
    close_window();
}

/* ---------------------------------------------------------- steps: delete */

static int exists(const char *name) {
    char want[100];
    snprintf(want, sizeof want, "%-20s owner ", name);
    return strstr(cli("project", "list", NULL, NULL), want) != NULL;
}

/* the texts of the question that is open */
static const char *question(void) {
    nodis_node *n = nodis_window_focused(app->win); /* (Cancel) */
    while (n && nodis_node_parent(n)) n = nodis_node_parent(n);
    return texts(n);
}
static int question_has(const char *want) {
    if (strstr(question(), want)) return 1;
    fprintf(stderr, "  the question is \"%s\", expected \"%s\"\n", question(), want);
    return 0;
}

static void make_empty(void) {
    cli("project", "create", "an-empty-one", NULL);
    lab_backend_refresh(app->backend);
}
static int has_empty(void) { return app->status->project_count == 3; }
static void open_empty(void) { click(row("an-empty-one")); }
static int is_empty_open(void) { return is_open("an-empty-one"); }
static void click_delete(void) { click(one()->remove); }
static void refuse(void) {
    CHECK(question_has("|Delete the project an-empty-one?|It is empty. This cannot be undone.|Cancel|Delete"));
    answer(0);
}
static int is_not_asked(void) { return !one()->agreed; }
static void at_kept(void) {
    /* something is in it since: then the server does not delete it, and says why; the page shows what is there */
    char path[1024];
    const char *const upload[] = {cli_program, "--profile", "gpu", "--project", "an-empty-one", "datasets", "upload",
                                  path, NULL};
    CHECK(exists("an-empty-one") && !one()->waiting);
    in_dir(path, sizeof path, "songs.csv");
    cli_run(upload);
    click_delete();
}
static void at_refused(void) {
    CHECK(same_text(texts(one()->outcome), "|project 'an-empty-one' holds models or datasets"));
    CHECK(has(one()->cards[LAB_PROJECT_DATASETS].panel, "|Datasets (1)|songs") && exists("an-empty-one"));
    click_delete();
}
/* the user goes on meanwhile: Home has a dialog open when the project is gone */
static void agree_all(void) {
    CHECK(question_has("|Delete the project an-empty-one?|All that is in it is deleted too: 1 dataset, "));
    CHECK(question_has("This cannot be undone.|Cancel|Delete"));
    answer(1);
}
static int goes_on(void) { /* (at once: the server is quick) */
    if (one()->waiting && !one()->agreed && app->pages.current == LAB_PAGE_PROJECTS) {
        lab_app_show(app, LAB_PAGE_HOME);
        lab_new_project_open(app);
    }
    return app->pages.current == LAB_PAGE_HOME;
}
static void look(void) {}
static int is_deleted_meanwhile(void) { return !one()->name[0] && is_dialog(); }
static void go_and_see(void) {
    CHECK(has_focus(app->form.fields[0]) && app->pages.current == LAB_PAGE_HOME);
    press(SDLK_ESCAPE);
    lab_app_show(app, LAB_PAGE_PROJECTS);
}
static int is_deleted(void) { return is_list() && has_notice(); }
static void at_deleted(void) {
    CHECK(has(page()->notice, "|an-empty-one is deleted") && app->status->project_count == 2);
    CHECK(!exists("an-empty-one"));
    check_list();
    open_music();
}
static void click_use(void) { click(one()->use); }

/* the current project, with a model and datasets in it */
static void at_current(void) {
    CHECK(has(one()->outcome, "|music is the current project now"));
    click_delete();
}
static void agree_music(void) {
    CHECK(question_has("|Delete the project music?|All that is in it is deleted too: 1 model, 2 datasets, 1 job, "));
    answer(1);
}
static void at_none(void) {
    /* the program goes on working in a project that is not there, until another is used; so does Lab, and says it */
    char *state = remembered();
    CHECK(same_text(state ? state : "", "gpu = music\n"));
    SDL_free(state);
    CHECK(!exists("music") && has(page()->notice, "|music is deleted"));
    CHECK(in_window(page()->missing) && has(page()->missing, "|The current project, music, does not exist"));
    CHECK(in_window(page()->use_default) && !strstr(texts(page()->list.rows.box), "current"));
    click(page()->use_default);
}
static int is_default(void) { return !strcmp(app->status->role_project, "default") && !in_window(page()->missing); }
static void open_default(void) { click(row("default")); }
static int is_default_open(void) { return is_open("default"); }
static void at_default_project(void) { /* (no user can delete it: so it is not offered) */
    CHECK(has(one()->marks, "|current|your default") && !in_window(one()->remove) && exists("default"));
    close_window();
}

/* --------------------------------------------------------- steps: members */

static void click_give(void) { click(one()->give); }
static void type_nobody(void) {
    CHECK(has(one()->outcome, "|Type the name of a user first"));
    click(one()->user);
    type_text("nobody");
    press(SDLK_RETURN);
}
static int is_unknown(void) { return outcome_is("no user named"); }
static void type_bob(void) {
    CHECK(!strstr(cli("project", "show", "music", NULL), "bob"));
    lab_str(one()->user, "value", "");
    lab_str(one()->role, "value", "trainer");
    click(one()->user);
    type_text("bob");
    press(SDLK_RETURN);
}
static int are_changed(void) { return outcome_is("The members are changed"); }
static void at_granted(void) {
    CHECK(has(one()->cards[LAB_PROJECT_MEMBERS].panel, "|Members (2)|sam|owner|bob|trainer|Remove|"));
    CHECK(says(one()->user, "value", ""));
    cli("project", "show", "music", NULL);
    CHECK(cli_says("sam (owner), bob (trainer)"));
    /* the program takes it back and gives another role: the page follows */
    cli_in_music("revoke", "bob", NULL, NULL);
    cli_in_music("grant", "bob", "reader", NULL);
    lab_backend_refresh(app->backend);
}
static int is_reader(void) { return strstr(texts(body(LAB_PROJECT_MEMBERS)), "|bob|reader|Remove") != NULL; }
static void click_remove(void) {
    nodis_node *bob = nodis_node_last_child(body(LAB_PROJECT_MEMBERS));
    click(nodis_node_last_child(bob));
}
static void agree_revoke(void) {
    CHECK(question_has("|Remove bob from music?|bob has no role in the project then. Their jobs and models stay."));
    answer(1);
}
static void at_revoked(void) {
    CHECK(has(one()->cards[LAB_PROJECT_MEMBERS].panel, "|Members (1)|sam|owner|"));
    CHECK(!strstr(cli("project", "show", "music", NULL), "bob"));
    close_window();
}
/* give an empty name: the outcome of before is not it */
static void at_members(void) {
    CHECK(says(one()->role, "value", "reader"));
    click_give();
}

/* ----------------------------------------------------------- steps: Home */

static nodis_node *home_row(size_t i) {
    nodis_node *n = nodis_node_first_child(app->home.projects.rows.box);
    while (i--) n = nodis_node_next_sibling(n);
    return n;
}
static void click_in_home(void) {
    CHECK(app->pages.current == LAB_PAGE_HOME && has(home_row(1), "|music|"));
    click(home_row(1));
}
static void at_from_home(void) {
    CHECK(app->pages.current == LAB_PAGE_PROJECTS && has_focus(one()->back));
    CHECK(has(one()->cards[LAB_PROJECT_DATASETS].panel, "|Datasets (2)|"));
    lab_app_show(app, LAB_PAGE_HOME);
    lab_rows_focus(&app->home.projects.rows, "default");
    press(SDLK_RETURN);
}
static void at_default_open(void) {
    CHECK(app->pages.current == LAB_PAGE_PROJECTS && has(one()->marks, "|current|your default"));
    CHECK(has(body(LAB_PROJECT_MODELS), "|No models") && has(body(LAB_PROJECT_JOBS), "|No jobs"));
    /* a profile of another server, or none, closes it */
    lab_app_switch(app, "local");
}
static int is_local(void) { return connected() && app->status->local && is_laid_out(page()->message.view); }
static void at_switched(void) {
    CHECK(!one()->name[0]);
    lab_app_switch(app, "gpu");
}

/* ------------------------------------------------- steps: this computer */

static void at_local(void) {
    const char *const args[] = {cli_program, "project", "list", NULL};
    int code = 0;
    char *said = run_program(args, NULL, &code);
    CHECK(code == 1 && said && strstr(said, "is a neuromz-server's command; this is local mode"));
    SDL_free(said);
    CHECK(has(page()->message.view, "|This computer has no projects|Projects are on a server. To see them, switch to a "
                               "profile that has one.|Switch profile"));
    CHECK(!in_window(page()->message.retry) && !in_window(page()->list_view));
    close_window();
}

/* ------------------------------------------------- steps: another's project */

static int has_owner(const char *name, const char *owner) {
    char want[200];
    snprintf(want, sizeof want, "%-20s owner %-14s", name, owner);
    return strstr(cli("project", "list", NULL, NULL), want) != NULL;
}
static void click_new(void) { click(page()->new_project); }
static void type_nobodys(void) {
    CHECK(app->form.count == 2 && says(app->form.fields[1], "placeholder", "Owner (you, when it is empty)"));
    type_text("for-sam");
    press(SDLK_TAB);
    type_text("nobody");
    press(SDLK_RETURN);
}
static int is_no_user(void) { return !app->form.is_waiting && strstr(texts(app->form.note), "nobody") != NULL; }
static void type_sam(void) {
    lab_str(app->form.fields[1], "value", "");
    lab_focus(app->form.fields[1]);
    type_text("sam");
    press(SDLK_RETURN);
}
static int is_made(void) { return !app->form.dialog && lab_rows_find(&page()->list.rows, "for-sam"); }
static void at_sams(void) {
    const char *const same[] = {cli_program, "--profile", "gpu", "project", "create", "by-program", "--owner", "sam",
                                NULL};
    cli_run(same);
    CHECK(has_owner("for-sam", "sam") && has_owner("by-program", "sam"));
    click_new();
}
static void type_own(void) {
    type_text("for-me");
    press(SDLK_RETURN);
}
static int is_own_made(void) { return !app->form.dialog && lab_rows_find(&page()->list.rows, "for-me"); }
static void open_sams(void) {
    CHECK(has_owner("for-me", "boss"));
    click(row("for-sam"));
}
static int is_sams(void) { return is_open("for-sam"); }
/* an admin may do all that its owner may */
static void at_sams_open(void) {
    CHECK(in_window(one()->use) && in_window(one()->remove) && in_window(one()->form) && in_window(one()->limits.view));
    close_window();
}

/* ---------------------------------------------------------- steps: limits */

/* what is in force, and what sets it, as Lab and the program say it */
static int is_limit(const char *key, const char *value, const char *source) {
    char want[200], shown[200], label[200];
    const char *name = lab_format_setting(key, value, label, sizeof label);
    snprintf(want, sizeof want, "  %-24s %s", key, value);
    value_in(body(LAB_PROJECT_SETTINGS), name, shown, sizeof shown);
    snprintf(label + strlen(label), sizeof label - strlen(label), " · %s", source);
    cli_in_music("settings", "show", NULL, NULL);
    return same_text(shown, label) && cli_says(want);
}
static void set_limit(const char *key, const char *value) {
    lab_str(one()->limits.key, "value", key);
    lab_setform_reset(&one()->limits);
    lab_str(one()->limits.value, "value", value);
    lab_focus(one()->limits.value);
    press(SDLK_RETURN);
}
static void at_limits(void) {
    CHECK(in_window(one()->limits.view) && nodis_node_child_count(one()->limits.key) == 9);
    CHECK(is_limit("max_epochs", "77", "the server") && is_wide_enough(one()->limits.value));
    set_limit("max_epochs", "many");
}
static int is_limit_refused(void) { return outcome_is("max_epochs"); }
static void set_epochs(void) { set_limit("max_epochs", "5"); }
static int is_limit_set(void) { return outcome_is("The limit is changed"); }
static void at_epochs(void) {
    CHECK(is_limit("max_epochs", "5", "this project"));
    lab_project_view_open(one(), "");
    lab_projects_open(page(), "music");
}
static void set_quota(void) { set_limit("quota_mb", "50"); }
static void at_quota(void) {
    CHECK(is_limit("quota_mb", "50", "this project"));
    CHECK(says(one()->limits.value, "value", "50") && has(one()->limits.hint, "|In MiB: a whole number, or unlimited"));
    lab_str(one()->outcome, "text", "");
    set_limit("quota_mb", "unlimited");
}
static void at_unlimited(void) {
    CHECK(is_limit("quota_mb", "0", "this project"));
    lab_str(one()->outcome, "text", "");
    set_limit("model_retention", "downloaded,ttl:72");
}
static void at_retention(void) {
    CHECK(is_limit("model_retention", "downloaded,ttl:72", "this project"));
    lab_str(one()->outcome, "text", "");
    lab_focus(one()->limits.inherit);
    press(SDLK_RETURN);
}
static void at_inherited(void) {
    CHECK(is_limit("model_retention", "keep", "the server"));
    close_window();
}

/* ------------------------------------------------- steps: what one may do */

static void check_reader(void) {
    CHECK(in_window(one()->back) && in_window(one()->use) && !in_window(one()->remove) && !in_window(one()->form));
    CHECK(!in_window(one()->limits.view) && !strstr(texts(body(LAB_PROJECT_MEMBERS)), "Remove"));
}
static void at_ann(void) {
    CHECK(in_window(page()->new_project) && app->form.count == 0);
    open_music();
}
static void at_ann_reads(void) {
    const char *const args[] = {cli_program, "settings", "set", "max_epochs", "5", "--project", "music", NULL};
    int code = 0;
    char *said = run_program(args, NULL, &code);
    CHECK(code != 0 && said && strstr(said, "forbidden")); /* (what is not offered is refused, indeed) */
    SDL_free(said);
    check_reader();
    lab_app_switch(app, "rita");
}
static int is_rita(void) { return connected() && !strcmp(app->status->user, "rita") && is_laid_out(page()->list_view); }
static void at_rita(void) {
    CHECK(!in_window(page()->new_project)); /* (her login only reads) */
    open_music();
}
static void at_rita_reads(void) {
    check_reader(); /* (though she owns it) */
    lab_app_show(app, LAB_PAGE_HOME);
}
static int is_home(void) { return is_laid_out(app->home.projects.rows.box); }
static void at_rita_home(void) {
    CHECK(!in_window(app->home.new_project));
    close_window();
}

/* --------------------------------------------- steps: a thousand models */

static int are_all_there(void) { return is_music() && lab_rows_done(&one()->models); }
static void at_models(void) {
    CHECK(nodis_node_child_count(one()->models.box) == MODELS);
    CHECK(has(one()->cards[LAB_PROJECT_MODELS].title, "|Models (1000)"));
    start_refreshes();
}
static void at_refreshed(void) {
    printf("%d models in a project: the longest pass is %.1f ms at a refresh\n", MODELS, refresh_ms());
    CHECK(refresh_ms() < SMOOTH_MS);
    close_window();
}

/* -------------------------------------------------------------- scenarios */

static const scenario scenarios[] = {
    {"list", with_server, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, at_list}, {is_dialog, type_new}, {is_created, at_created}}},
    {"keyboard", with_many, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, start_tabbing}, {all_tabbed, at_last}, {is_at_top, page_down},
      {is_a_page_down, press_enter}, {is_last_open, at_opened}, {is_list, at_list_again}, {is_last_open, at_opened},
      {is_list, add_before}, {is_added, at_added}, {is_last_open, at_opened}, {is_list, at_list_again}}},
    {"details", with_music, LONG_MS, LONG_MS, {{connected, go_to_page}, {is_list, limit_music}, {is_music, at_music}}},
    {"use", with_server, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_music}, {is_music, use_it}, {has_outcome, at_used},
      {is_message, at_message}, {is_back, at_back}, {offers_default, use_default}, {has_notice, at_default},
      {is_music, delete_first}, {has_outcome, at_gone}}},
    {"delete", with_music, LONG_MS, LONG_MS,
     {{connected, make_empty}, {has_empty, go_to_page}, {is_list, open_empty}, {is_empty_open, click_delete},
      {is_asked, refuse}, {is_not_asked, at_kept}, {is_asked, agree}, {has_outcome, at_refused}, {is_asked, agree_all},
      {goes_on, look}, {is_deleted_meanwhile, go_and_see}, {is_deleted, at_deleted}, {is_music, close_window}}},
    {"delete-current", with_music, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_music}, {is_music, click_use}, {has_outcome, at_current},
      {is_asked, agree_music}, {is_deleted, at_none}, {is_default, open_default},
      {is_default_open, at_default_project}}},
    {"members", with_music, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_music}, {is_music, at_members}, {has_outcome, type_nobody},
      {is_unknown, type_bob}, {are_changed, at_granted}, {is_reader, click_remove}, {is_asked, agree_revoke},
      {are_changed, at_revoked}}},
    {"home", with_music, LONG_MS, LONG_MS,
     {{connected, click_in_home}, {is_music, at_from_home}, {is_default_open, at_default_open},
      {is_local, at_switched}, {is_list, close_window}}},
    {"owner", with_admin, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, click_new}, {is_dialog, type_nobodys}, {is_no_user, type_sam},
      {is_made, at_sams}, {is_dialog, type_own}, {is_own_made, open_sams}, {is_sams, at_sams_open}}},
    {"limits", with_server, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_music}, {is_music, at_limits}, {is_limit_refused, set_epochs},
      {is_limit_set, at_epochs}, {is_music, set_quota}, {is_limit_set, at_quota}, {is_limit_set, at_unlimited},
      {is_limit_set, at_retention}, {is_limit_set, at_inherited}}},
    {"rights", with_ann, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, at_ann}, {is_music, at_ann_reads}, {is_rita, at_rita},
      {is_music, at_rita_reads}, {is_home, at_rita_home}}},
    {"many", with_models, LONG_MS, LONG_MS,
     {{connected, go_to_page}, {is_list, open_music}, {are_all_there, at_models}, {are_refreshed, at_refreshed}}},
    {"local", with_local, LONG_MS, LONG_MS, {{connected, go_to_page}, {is_local, at_local}}},
};

int main(int argc, char **argv) {
    int code = run_scenario(argc, argv, scenarios, COUNT(scenarios));
    cli_free();
    return code;
}
