/* profile_test.c — changes of a profile in the client configuration, on sample files: what the file is afterwards, to
 * the last character, and that the neuromz program takes the new values.
 *
 *   profile_test NEUROMZ DIR     the program that reads the files too; a folder for them */
#include "backend/profile.h"
#include "testing.h"

#include <stdio.h>
#include <string.h>

#if !defined(_WIN32)
#include <sys/stat.h>
#include <unistd.h>
#endif

static const char *program;
static char conf[1024], state[1024];

/* what the user changes in the form; NULL: nothing there */
typedef struct sample {
    const char *what, *text; /* (NULL: there is no file) */
    const char *profile;     /* "": a new one */
    const char *mode, *name, *host, *port, *token, *user, *password;
    const char *want;  /* the file afterwards, or: */
    const char *error; /* it is refused with this in the message, and the file stays */
    const char *says;  /* "HOST:PORT": what the program says of the profile then; NULL: it is not asked */
    const char *state, *want_state; /* client.state before and afterwards; NULL: there is none */
    const char *project;            /* the project that the program uses then; NULL: the user's default one */
} sample;

/* a profile that is deleted */
typedef struct removal {
    const char *what, *text, *profile, *want, *error, *state, *want_state;
    int was_default; /* without --profile the program uses this computer then */
} removal;

/* a faulty line that is corrected, or ("") taken out */
typedef struct correction {
    const char *what, *text, *profile, *why, *line, *want;
    const char *error; /* it is refused with this, and the file stays */
} correction;

#define NOT_KEPT "cannot be kept in client.conf"
#define NAME_63 "a-profile-name-of-sixty-three-bytes-which-the-layer-still-holds"

static const sample samples[] = {
    {.what = "comments, the order and other keys stay",
     .text = "# my servers\ndefault = gpu  # the big one\ncompress = no\n\n; two\n[gpu]\n  host = 127.0.0.1 # home\n"
             "port=1\ntoken = old # from the admin\nsave = server\n\n# mine\nproject = music\n\n[b]\ntoken = old\n",
     .profile = "gpu", .host = "127.0.0.2", .port = "2", .token = "new#1",
     .want = "# my servers\ndefault = gpu  # the big one\ncompress = no\n\n; two\n[gpu]\n  host = 127.0.0.2 # home\n"
             "port=2\ntoken = new#1 # from the admin\nsave = server\n\n# mine\nproject = music\n\n[b]\ntoken = old\n",
     .says = "127.0.0.2:2", .project = "music"},
    {.what = "a key that nobody knows stays, and a mistake elsewhere",
     .text = "[a]\nhost = 127.0.0.1:1\ncolour = red\n[b]\nport = none\n", .profile = "a", .token = "x",
     .want = "[a]\nhost = 127.0.0.1:1\ncolour = red\ntoken = x\n[b]\nport = none\n"},
    {.what = "nothing changes", .text = "[a]\nport = 7\nhost=127.0.0.1:1\ntoken =x\nuser = sam\n", .profile = "a",
     .want = "[a]\nport = 7\nhost=127.0.0.1:1\ntoken =x\nuser = sam\n"},
    {.what = "a byte order mark, CRLF, no newline at the end",
     .text = "\xEF\xBB\xBF[a]\r\nhost = 127.0.0.1", .profile = "a", .port = "2",
     .want = "\xEF\xBB\xBF[a]\r\nhost = 127.0.0.1\r\nport = 2\r\n", .says = "127.0.0.1:2"},
    {.what = "a port that is in the host", .text = "[a]\nhost = 127.0.0.1:1 # x\nsave = server\n", .profile = "a",
     .port = "2", .want = "[a]\nhost = 127.0.0.1 # x\nsave = server\nport = 2\n", .says = "127.0.0.1:2"},
    {.what = "another host, with the port that was in it", .text = "[a]\nhost = 127.0.0.1:1\n", .profile = "a",
     .host = "127.0.0.2", .want = "[a]\nhost = 127.0.0.2\nport = 1\n", .says = "127.0.0.2:1"},
    {.what = "a section in two parts, a key twice",
     .text = "[a]\nhost = 127.0.0.1\nport = 1\n[b]\nmode = local\n[a]\nport = 2\n\n# end\n", .profile = "a",
     .port = "3", .token = "x",
     .want = "[a]\nhost = 127.0.0.1\nport = 3\n[b]\nmode = local\n[a]\nport = 3\ntoken = x\n\n# end\n",
     .says = "127.0.0.1:3"},
    {.what = "a port with a mistake", .text = "[a]\nhost = 127.0.0.1\nport = none\n", .profile = "a", .port = "2",
     .want = "[a]\nhost = 127.0.0.1\nport = 2\n", .says = "127.0.0.1:2"},
    {.what = "an IPv6 address", .text = "[a]\nhost = 127.0.0.1\nport = 1\n", .profile = "a", .host = "[::1]",
     .want = "[a]\nhost = [::1]\nport = 1\n", .says = "::1:1"},
    {.what = "from a token to a password", .text = "[a]\nhost = h\ntoken = x # old\nsave = server\n", .profile = "a",
     .token = "", .user = "sam", .password = "a b;c=d",
     .want = "[a]\nhost = h\nsave = server\nuser = sam\npassword = a b;c=d\n"},
    {.what = "from a password to a token", .text = "[a]\nhost = 127.0.0.1:1\nuser = sam\npassword = x\n",
     .profile = "a", .token = "y", .user = "", .password = "", .want = "[a]\nhost = 127.0.0.1:1\ntoken = y\n",
     .says = "127.0.0.1:1"},
    {.what = "to this computer", .text = "[a]\nhost = h\nmode = remote\n", .profile = "a", .mode = "local",
     .want = "[a]\nhost = h\nmode = local\n"},
    {.what = "to this computer, the mode before the host", .text = "[a]\nmode = remote\nhost = h\n", .profile = "a",
     .mode = "local", .want = "[a]\nmode = local\nhost = h\nmode = local\n"},
    {.what = "from this computer", .text = "[a]\nmode = local\n", .profile = "a", .mode = "remote",
     .host = "127.0.0.1", .port = "1", .want = "[a]\nmode = remote\nhost = 127.0.0.1\nport = 1\n",
     .says = "127.0.0.1:1"},
    {.what = "another name, of the default profile",
     .text = "default = a # me\n[a]\nhost = 127.0.0.1:1\n[b]\n[a] # 2\n",
     .profile = "a", .name = "gpu", .want = "default = gpu # me\n[gpu]\nhost = 127.0.0.1:1\n[b]\n[gpu] # 2\n",
     .says = "127.0.0.1:1"},
    {.what = "another name, with the project remembered for it",
     .text = "default = b\n[a]\nhost = 127.0.0.1:1\n[b]\nmode = local\n", .profile = "a", .name = "c",
     .want = "default = b\n[c]\nhost = 127.0.0.1:1\n[b]\nmode = local\n", .says = "127.0.0.1:1",
     .state = "a = old\nb = chess\na = music\nab = x\nc = left\n- = y", /* (left of another c) */
     .want_state = "b = chess\nab = x\n- = y\nc = music\n", .project = "music"},
    {.what = "another name, and a project left of another profile with that name",
     .text = "[a]\nhost = 127.0.0.1:1\n", .profile = "a", .name = "c", .want = "[c]\nhost = 127.0.0.1:1\n",
     .says = "127.0.0.1:1", .state = "c = left\nb = chess\n", .want_state = "b = chess\n"},
    {.what = "the name stays, and so does the project", .text = "[a]\nhost = 127.0.0.1:1\n", .profile = "a",
     .port = "2", .want = "[a]\nhost = 127.0.0.1\nport = 2\n", .says = "127.0.0.1:2", .state = "b=x\na=music",
     .want_state = "b=x\na=music", .project = "music"},
    {.what = "a name with spaces and more", .text = "default = a\n[a]\nhost = 127.0.0.1:1\n", .profile = "a",
     .name = "my gpu; 1/\xC3\xA9", .want = "default = my gpu; 1/\xC3\xA9\n[my gpu; 1/\xC3\xA9]\nhost = 127.0.0.1:1\n",
     .says = "127.0.0.1:1", .state = "a = music\n", .want_state = "my gpu; 1/\xC3\xA9 = music\n", .project = "music"},
    {.what = "a host with its port", .text = "[a]\nhost = h\nport = 1\n", .profile = "a", .host = "127.0.0.1:2",
     .want = "[a]\nhost = 127.0.0.1\nport = 2\n", .says = "127.0.0.1:2"},
    {.what = "an IPv6 address with its port", .text = "[a]\nhost = h\n", .profile = "a", .host = "[::1]:2",
     .want = "[a]\nhost = [::1]\nport = 2\n", .says = "::1:2"},
    {.what = "a port with more after it", .text = "[a]\nhost = 127.0.0.1\n", .profile = "a", .port = "7x",
     .want = "[a]\nhost = 127.0.0.1\nport = 7\n", .says = "127.0.0.1:7"},
    {.what = "a new profile", .text = "default = a\n[a]\nmode = local", .profile = "", .name = "new",
     .mode = "remote", .host = "127.0.0.1", .port = "1", .token = "x",
     .want = "default = a\n[a]\nmode = local\n\n[new]\nhost = 127.0.0.1\nport = 1\ntoken = x\n",
     .says = "127.0.0.1:1"},
    {.what = "a new one for this computer, and no file", .text = NULL, .profile = "", .name = "laptop",
     .want = "[laptop]\nmode = local\n"},
    {.what = "`local`, which was not in the file", .text = "[a]\nhost = h\n", .profile = "local",
     .want = "[a]\nhost = h\n\n[local]\nmode = local\n"},

    {.what = "a port", .text = "[a]\nhost = h\n", .profile = "a", .port = "70000", .error = "port is 1..65535"},
    {.what = "a port that is no number", .text = "[a]\nhost = h\n", .profile = "a", .port = "x", .error = "port is"},
    {.what = "a URL", .text = "[a]\nhost = h\n", .profile = "a", .host = "http://h", .error = "not a URL"},
    {.what = "a port in the host that is none", .text = "[a]\nhost = h\n", .profile = "a", .host = "h:0",
     .error = "host is HOST or HOST:PORT"},
    {.what = "no host", .text = "[a]\nhost = h\n", .profile = "a", .host = "", .error = "has no host"},
    {.what = "a name", .text = "[a]\nhost = h\n", .profile = "a", .name = "b]c", .error = "has a name, with no",
     .state = "a = music\n", .want_state = "a = music\n"},
    {.what = "a name that client.state cannot hold", .text = "[a]\nhost = h\n", .profile = "a", .name = "b=c",
     .error = "has a name, with no"},
    {.what = "a name with a space at its end", .text = "[a]\nhost = h\n", .profile = "a", .name = "b ",
     .error = "no space at its ends"},
    {.what = "a name with a comment", .text = "[a]\nhost = h\n", .profile = "a", .name = "b #1",
     .error = "has a name, with no"},
    {.what = "no name", .text = "", .profile = "", .mode = "remote", .host = "h", .error = "has a name, with no"},
    {.what = "a name of 63 bytes, the most that the layer holds", .text = "[a]\nhost = 127.0.0.1\nport = 1\n",
     .profile = "a", .name = NAME_63, .want = "[" NAME_63 "]\nhost = 127.0.0.1\nport = 1\n", .says = "127.0.0.1:1"},
    {.what = "a name that is taken", .text = "[a]\nhost = h\n[b]\n", .profile = "a", .name = "b",
     .error = "there is a profile b already"},
    {.what = "a user", .text = "[a]\nhost = h\n", .profile = "a", .user = "a b", .error = "user is a name"},
    {.what = "a token with a comment", .text = "[a]\nhost = h\ntoken = x\n", .profile = "a", .token = "a #b",
     .error = "this token " NOT_KEPT},
    {.what = "a password with a space at its end", .text = "[a]\nhost = h\nuser = u\n", .profile = "a",
     .password = "a ", .error = "this password " NOT_KEPT},
    {.what = "two lines", .text = "[a]\nhost = h\n", .profile = "a", .token = "x\nhost = evil",
     .error = "one line of text"},
    {.what = "a file that is broken", .text = "[a]\nhost = h\nnonsense\n", .profile = "", .name = "b",
     .error = "not of the form: name = value"},
};

static const removal removals[] = {
    {.what = "delete: one in the middle", .profile = "b",
     .text = "default = a # me\n\n# one\n[a]\nhost = h\n\n[b] # two\nhost = i\n\n# and\ntoken = x\n# token = y\n\n"
             "# later\n\n# three\n[c]\nmode = local\n",
     .want = "default = a # me\n\n# one\n[a]\nhost = h\n\n# later\n\n# three\n[c]\nmode = local\n",
     .state = "a = x\nb = music\nc = y\n", .want_state = "a = x\nc = y\n"},
    {.what = "delete: the default one, the last in the file", .profile = "a", .was_default = 1,
     .text = "compress = no\ndefault = a\n[b]\nhost = h\n\n[a]\nhost = i", .want = "compress = no\n[b]\nhost = h\n",
     .state = "a = music", .want_state = ""},
    {.what = "delete: one in two parts, CRLF", .profile = "a", .was_default = 1,
     .text = "default = b\r\ndefault = a\r\n[a]\r\nhost = h\r\n# b's\r\n[b]\r\nhost = i\r\n\r\n[a]\r\nport = 1\r\n",
     .want = "# b's\r\n[b]\r\nhost = i\r\n"},
    {.what = "delete: the only one", .text = "[a]\nhost = h\n", .profile = "a", .want = "", .was_default = 1},
    {.what = "delete: one with a mistake", .text = "[a]\ncolour = red\n[b]\nhost = h\n", .profile = "a",
     .want = "[b]\nhost = h\n", .was_default = 1},
    {.what = "delete: local", .text = "[a]\nhost = h\n[local]\nmode = local\n", .profile = "local",
     .error = "local is always there", .state = "local = x\n", .want_state = "local = x\n"},
    {.what = "delete: from a file that is broken", .text = "[a]\nhost = h\nnonsense\n", .profile = "a",
     .error = "not of the form: name = value", .state = "a = x\n", .want_state = "a = x\n"},
};

static void edit(char *out, size_t n, const char *text) {
    if (text) snprintf(out, n, "%s", text);
}

static void change(const sample *s, lab_profile_values *v) {
    edit(v->name, sizeof v->name, s->name);
    edit(v->host, sizeof v->host, s->host);
    edit(v->port, sizeof v->port, s->port);
    edit(v->token, sizeof v->token, s->token);
    edit(v->user, sizeof v->user, s->user);
    edit(v->password, sizeof v->password, s->password);
    if (s->mode) v->local = !strcmp(s->mode, "local");
}

/* a file is this now */
static void check_text(const char *path, const char *want) {
    char *text = SDL_LoadFile(path, NULL);
    CHECK(want ? text && same_text(text, want) : !text);
    SDL_free(text);
}
static void check_file(const char *want) { check_text(conf, want); }

static void write_files(const char *text, const char *remembered) {
    SDL_RemovePath(conf);
    SDL_RemovePath(state);
    if (text) CHECK(write_private(conf, text) == 0);
    if (remembered) CHECK(write_private(state, remembered) == 0);
}

/* The form gets what was saved, and the file does not change when it is saved again. */
static void check_again(const lab_profile_values *now) {
    lab_profile_values v;
    char err[1200] = "", *text = SDL_LoadFile(conf, NULL);
    CHECK(lab_profile_read(now->name, &v, err, sizeof err) == 0);
    CHECK(same_text(v.name, now->name) && v.local == now->local && same_text(v.host, now->host));
    CHECK(same_text(v.port, now->port) && same_text(v.token, now->token));
    CHECK(same_text(v.user, now->user) && same_text(v.password, now->password));
    CHECK(lab_profile_save(&v, &v, err, sizeof err) == 0);
    check_file(text);
    SDL_free(text);
}

/* the program reads this address and project for the profile, by the layer's reader that it reads with */
static void check_program(const char *profile, const char *address, const char *project) {
    char said[400], ignored[200];
    lab_message m = {ignored, sizeof ignored, NULL};
    lab_config c;
    int failed = lab_config_read(conf, profile, &c, &m);
    snprintf(said, sizeof said, "%s:%d", c.host, c.port);
    CHECK(!failed && same_text(said, address) && same_text(c.project, project ? project : ""));
    if (failed || strcmp(said, address)) fprintf(stderr, "  the program reads: %s (%s)\n  expected: %s\n", said, ignored, address);
}

static void check_sample(const sample *s) {
    lab_profile_values was, now;
    lab_config c;
    char err[1200] = "";
    write_files(s->text, s->state);
    if (lab_profile_read(s->profile, &was, err, sizeof err)) memset(&was, 0, sizeof was); /* (it is broken) */
    now = was;
    change(s, &now);
    if (s->error) {
        CHECK(lab_profile_save(&was, &now, err, sizeof err) == -1 && strstr(err, s->error));
        if (!strstr(err, s->error)) fprintf(stderr, "  the error is \"%s\"\n", err);
        check_file(s->text);
        check_text(state, s->state);
        return;
    }
    if (lab_profile_config(&was, &now, &c, err, sizeof err)) CHECK(strstr(s->text, "colour")); /* the one mistake */
    else CHECK(same_text(c.profile, now.name) && same_text(c.token, now.token) && same_text(c.password, now.password));
    check_file(s->text); /* (it only says how it would be) */
    check_text(state, s->state);
    err[0] = '\0';
    CHECK(lab_profile_save(&was, &now, err, sizeof err) == 0 && same_text(err, ""));
    check_file(s->want);
    check_text(state, s->want_state);
    if (lab_profile_read(now.name, &was, err, sizeof err) == 0 && s->host) { /* (a port has its own field) */
        memcpy(now.host, was.host, sizeof now.host);
        memcpy(now.port, was.port, sizeof now.port);
    }
    if (s->port) edit(now.port, sizeof now.port, was.port); /* (as the program understands it) */
    check_again(&now);
    if (s->says) check_program(now.name, s->says, s->project);
}

/* Lab's --profile NAME ("": none) and the program's say the same: this computer, or that there is no such profile. */
static void check_missing(const char *profile) {
    const char *const args[] = {program, "show", "device", *profile ? "--profile" : NULL, profile, NULL};
    char err[1200] = "", want[1400];
    lab_config c;
    int code = 0, failed;
    lab_message m = {err, sizeof err, NULL};
    char *said = run_program(args, NULL, &code);
    failed = lab_config_read(conf, profile, &c, &m);
    if (*profile) {
        snprintf(want, sizeof want, "error: %s\n", err); /* (the layer's words: the program's) */
        CHECK(failed && code == 2 && said && same_text(said, want));
    } else {
        CHECK(!failed && c.local && same_text(c.profile, "local"));
        CHECK(code == 0 && said && strstr(said, "Device: cpu, ready"));
    }
    SDL_free(said);
}

static void check_removal(const removal *r) {
    char err[1200] = "";
    int refused;
    write_files(r->text, r->state);
    refused = lab_profile_delete(r->profile, err, sizeof err) != 0;
    CHECK(refused == (r->error != NULL) && strstr(err, r->error ? r->error : ""));
    check_file(r->error ? r->text : r->want);
    check_text(state, r->want_state);
    if (refused) return;
    check_missing(r->profile);
    if (r->was_default) check_missing("");
}

static const correction corrections[] = {
    {"a line without a =", "default = a\n[a]\nhost = h\ntoken secret\n# end\n", "a", "not of the form: name = value",
     "token = secret", "default = a\n[a]\nhost = h\ntoken = secret\n# end\n", NULL},
    {"the same, for a new profile, with CRLF and no newline at the end", "[a]\r\nhost", "", "name = value", "host = h",
     "[a]\r\nhost = h", NULL},
    {"it is still wrong", "[a]\nhost = h\nport = none\n", "a", "The port of the profile a is not a number from 1 to",
     "port = 70000", NULL, "The port of the profile a is not a number"},
    {"it is wrong in another way", "[a]\nhost = h\nport = none\n", "a", "The port of", "port 7", NULL, "name = value"},
    {"two lines", "[a]\nhost = h\nport = none\n", "a", "The port of", "port = 1\ntoken = x", NULL, "one line"},
    {"there is another mistake after it", "[a]\nport = none\nsave = here\n", "a", "The port of", "port = 1",
     "[a]\nport = 1\nsave = here\n", NULL},
    {"a setting that is not there, taken out", "[a]\nhost = h\ncolour = red\nport = 1\n", "a",
     "The profile a has a line for a setting that does not exist", "", "[a]\nhost = h\nport = 1\n", NULL},
    {"a name without its ]", "[b]\nhost = h\n[a\ntoken = x\n", "", "[name]", "[a]", "[b]\nhost = h\n[a]\ntoken = x\n",
     NULL},
    {"the same, taken out", "[b]\nhost = h\n  [a\ntoken = x\n", "", "[name]", "", NULL, "the profile above"},
    {"a setting above the profiles", "compress = maybe\n[a]\nhost = h\n", "a", "The setting compress in client.conf is",
     "compress = no", "compress = no\n[a]\nhost = h\n", NULL},
    {"the last one of two counts", "cpu_kernels = fast\n[a]\nhost = h\ncpu_kernels = x\n", "a",
     "The setting cpu_kernels", "", "cpu_kernels = fast\n[a]\nhost = h\n", NULL},
};

static void check_correction(const correction *r) {
    char err[1200] = "";
    lab_fault fault;
    int refused;
    write_files(r->text, NULL);
    CHECK(lab_profile_fault(r->profile, &fault) && fault.line && strstr(fault.why, r->why));
    if (!strstr(fault.why, r->why)) fprintf(stderr, "  it says: %s\n", fault.why);
    refused = lab_profile_correct(r->profile, &fault, r->line, err, sizeof err) != 0;
    CHECK(refused == (r->error != NULL) && strstr(err, r->error ? r->error : ""));
    if (refused != (r->error != NULL)) fprintf(stderr, "  the error is \"%s\"\n", err);
    check_file(r->error ? r->text : r->want);
}

/* what is wrong, but not in a line; and nothing wrong */
static void check_faults(void) {
    char err[1200] = "";
    lab_fault fault;
    write_files("[a]\nmode = remote\ntoken = x\n[b]\nhost = h\n[c]\nport = none\n", NULL);
    CHECK(lab_profile_fault("a", &fault) && !fault.line && same_text(fault.why, "The profile a has no host"));
    CHECK(lab_profile_fault("d", &fault) && !fault.line && same_text(fault.why, "There is no profile d"));
    CHECK(!lab_profile_fault("b", &fault) && !fault.why[0]);
    CHECK(!lab_profile_fault("", &fault) && !fault.why[0]); /* (c can be read) */
    CHECK(lab_profile_fault("c", &fault) && fault.line == 7);
    CHECK(write_private(conf, "# new\n[c]\nport = none\n") == 0); /* the line is elsewhere now */
    CHECK(lab_profile_correct("c", &fault, "port = 1", err, sizeof err) == -1 && strstr(err, "has changed meanwhile"));
    check_file("# new\n[c]\nport = none\n");
    write_files(NULL, NULL);
    CHECK(!lab_profile_fault("", &fault));
}

/* The file is another one by the time it is saved: what others did stays, in the profile too. */
static void check_meanwhile(void) {
    lab_profile_values was, now;
    char err[1200] = "";
    CHECK(write_private(conf, "[a]\nhost = h\nport = 1\ntoken = x\n") == 0);
    CHECK(lab_profile_read("a", &was, err, sizeof err) == 0);
    now = was;
    edit(now.port, sizeof now.port, "2");
    CHECK(write_private(conf, "default = b\n[b]\nhost = i\n# moved\n[a]\nhost = j\ntoken = y\nport = 1\n") == 0);
    CHECK(lab_profile_save(&was, &now, err, sizeof err) == 0);
    check_file("default = b\n[b]\nhost = i\n# moved\n[a]\nhost = j\ntoken = y\nport = 2\n");
    CHECK(write_private(conf, "[b]\nhost = i\n") == 0); /* it was removed: it comes back whole */
    CHECK(lab_profile_save(&was, &now, err, sizeof err) == 0);
    check_file("[b]\nhost = i\n\n[a]\nhost = h\nport = 2\ntoken = x\n");
}

#if !defined(_WIN32)
static void check_mode(const char *path, unsigned want) {
    struct stat st;
    CHECK(lstat(path, &st) == 0 && (st.st_mode & 0777) == want && S_ISREG(st.st_mode));
}

/* Both files change, or neither. The one with the projects gets private, as when the program writes it. */
static void check_both(void) {
    lab_profile_values was, now;
    char err[1200] = "";
    write_files("[a]\nhost = h\n", "a = music\n");
    CHECK(lab_profile_read("a", &was, err, sizeof err) == 0);
    now = was;
    edit(now.name, sizeof now.name, "b");
    CHECK(chmod(state, 0400) == 0);
    if (geteuid()) {
        CHECK(lab_profile_save(&was, &now, err, sizeof err) == -1 && strstr(err, "client.state cannot be written"));
        CHECK(lab_profile_delete("a", err, sizeof err) == -1);
        check_file("[a]\nhost = h\n");
        check_text(state, "a = music\n");
    }
    CHECK(chmod(state, 0644) == 0 && chmod(conf, 0400) == 0);
    if (geteuid()) CHECK(lab_profile_delete("a", err, sizeof err) == -1 && strstr(err, "client.conf cannot be"));
    check_text(state, "a = music\n");
    CHECK(chmod(conf, 0640) == 0 && lab_profile_save(&was, &now, err, sizeof err) == 0);
    check_text(state, "b = music\n");
    check_mode(state, 0600);
    check_mode(conf, 0640);
    write_files(NULL, NULL);
}

/* Who may read the file stays; a link stays a link; a file that is read-only is not written. */
static void check_permissions(const char *dir) {
    lab_profile_values was, now;
    char err[1200] = "", folder[1100], file[1200];
    struct stat st;
    int count = 0;
    char **all;
    CHECK(write_private(conf, "[a]\nhost = h\n") == 0 && chmod(conf, 0640) == 0);
    CHECK(lab_profile_read("a", &was, err, sizeof err) == 0);
    now = was;
    edit(now.host, sizeof now.host, "i");
    CHECK(lab_profile_save(&was, &now, err, sizeof err) == 0);
    check_mode(conf, 0640);
    CHECK(chmod(conf, 0400) == 0);
    if (geteuid()) CHECK(lab_profile_save(&now, &was, err, sizeof err) == -1 && strstr(err, "cannot be written"));
    check_file("[a]\nhost = i\n");

    snprintf(file, sizeof file, "%s/real.conf", dir);
    CHECK(rename(conf, file) == 0 && chmod(file, 0600) == 0 && symlink("real.conf", conf) == 0);
    CHECK(lab_profile_save(&now, &was, err, sizeof err) == 0);
    check_file("[a]\nhost = h\n");
    CHECK(lstat(conf, &st) == 0 && S_ISLNK(st.st_mode));
    check_mode(file, 0600);

    snprintf(folder, sizeof folder, "%s/new", dir); /* neither the file nor its folder is there */
    snprintf(file, sizeof file, "%s/client.conf", folder);
    set_variable("NEUROMZ_CLIENT_CONFIG", file);
    memset(&was, 0, sizeof was);
    CHECK(lab_profile_save(&was, &now, err, sizeof err) == 0);
    check_mode(file, 0600);
    all = SDL_GlobDirectory(folder, NULL, 0, &count);
    CHECK(count == 1); /* nothing else is left there */
    SDL_free(all);
}
#endif

int main(int argc, char **argv) {
    size_t i;
    if (argc != 3) {
        fprintf(stderr, "usage: profile_test NEUROMZ DIR\n");
        return 2;
    }
    program = argv[1];
    snprintf(conf, sizeof conf, "%s/client.conf", argv[2]);
    snprintf(state, sizeof state, "%s/client.state", argv[2]);
    CHECK(SDL_CreateDirectory(argv[2]));
    set_variable("NEUROMZ_CLIENT_CONFIG", conf);
    set_variable("NEUROMZ_PROJECT", NULL);
    for (i = 0; i < COUNT(samples); i++) {
        printf("%s\n", samples[i].what);
        fflush(stdout);
        check_sample(&samples[i]);
    }
    for (i = 0; i < COUNT(removals); i++) {
        printf("%s\n", removals[i].what);
        fflush(stdout);
        check_removal(&removals[i]);
    }
    for (i = 0; i < COUNT(corrections); i++) {
        printf("%s\n", corrections[i].what);
        fflush(stdout);
        check_correction(&corrections[i]);
    }
    check_faults();
    write_files(NULL, NULL);
    check_meanwhile();
#if !defined(_WIN32)
    check_both();
    check_permissions(argv[2]);
#endif
    return checks_done("profile");
}
