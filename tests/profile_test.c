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
static char conf[1024];

/* what the user changes in the form; NULL: nothing there */
typedef struct sample {
    const char *what, *text; /* (NULL: there is no file) */
    const char *profile;     /* "": a new one */
    const char *mode, *name, *host, *port, *token, *user, *password;
    const char *want;  /* the file afterwards, or: */
    const char *error; /* it is refused with this in the message, and the file stays */
    const char *says;  /* "HOST:PORT": what the program says of the profile then; NULL: it is not asked */
} sample;

#define NOT_KEPT "cannot be kept in client.conf"

static const sample samples[] = {
    {.what = "comments, the order and other keys stay",
     .text = "# my servers\ndefault = gpu  # the big one\ncompress = no\n\n; two\n[gpu]\n  host = 127.0.0.1 # home\n"
             "port=1\ntoken = old # from the admin\nsave = server\n\n# mine\nproject = music\n\n[b]\ntoken = old\n",
     .profile = "gpu", .host = "127.0.0.2", .port = "2", .token = "new#1",
     .want = "# my servers\ndefault = gpu  # the big one\ncompress = no\n\n; two\n[gpu]\n  host = 127.0.0.2 # home\n"
             "port=2\ntoken = new#1 # from the admin\nsave = server\n\n# mine\nproject = music\n\n[b]\ntoken = old\n",
     .says = "127.0.0.2:2"},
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
    {.what = "a new profile", .text = "default = a\n[a]\nmode = local", .profile = "", .name = "new",
     .mode = "remote", .host = "127.0.0.1", .port = "1", .token = "x",
     .want = "default = a\n[a]\nmode = local\n\n[new]\nhost = 127.0.0.1\nport = 1\ntoken = x\n",
     .says = "127.0.0.1:1"},
    {.what = "a new one for this computer, and no file", .text = NULL, .profile = "", .name = "laptop",
     .want = "[laptop]\nmode = local\n"},
    {.what = "`local`, which was not in the file", .text = "[a]\nhost = h\n", .profile = "local",
     .want = "[a]\nhost = h\n\n[local]\nmode = local\n"},

    {.what = "a port", .text = "[a]\nhost = h\n", .profile = "a", .port = "70000", .error = "port is 1..65535"},
    {.what = "a port with a letter", .text = "[a]\nhost = h\n", .profile = "a", .port = "7o", .error = "port is 1.."},
    {.what = "a URL", .text = "[a]\nhost = h\n", .profile = "a", .host = "http://h", .error = "not a URL"},
    {.what = "a port in the host", .text = "[a]\nhost = h\n", .profile = "a", .host = "h:1", .error = "without a port"},
    {.what = "no host", .text = "[a]\nhost = h\n", .profile = "a", .host = "", .error = "has no host"},
    {.what = "a name", .text = "[a]\nhost = h\n", .profile = "a", .name = "b]c", .error = "name is a name"},
    {.what = "no name", .text = "", .profile = "", .mode = "remote", .host = "h", .error = "name is a name"},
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
     .error = ":3: expected KEY = VALUE"},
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

/* the file is this now */
static void check_file(const char *want) {
    char *text = SDL_LoadFile(conf, NULL);
    CHECK(want ? same_text(text, want) : !text);
    SDL_free(text);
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

/* the program tries this address for the profile: nothing listens there */
static void check_program(const char *profile, const char *address) {
    const char *const args[] = {program, "--verbose", "show", "device", "--profile", profile, NULL};
    char want[400];
    int code = 0;
    char *said = run_program(args, NULL, &code);
    snprintf(want, sizeof want, "error: server %s (profile %s", address, profile);
    CHECK(code == 1 && said && strstr(said, want));
    if (said && !strstr(said, want)) fprintf(stderr, "  the program says: %s\n  expected: %s\n", said, want);
    SDL_free(said);
}

static void check_sample(const sample *s) {
    lab_profile_values was, now;
    lab_config c;
    char err[1200] = "";
    SDL_RemovePath(conf);
    if (s->text) CHECK(write_private(conf, s->text) == 0);
    if (lab_profile_read(s->profile, &was, err, sizeof err)) memset(&was, 0, sizeof was); /* (it is broken) */
    now = was;
    change(s, &now);
    if (s->error) {
        CHECK(lab_profile_save(&was, &now, err, sizeof err) == -1 && strstr(err, s->error));
        if (!strstr(err, s->error)) fprintf(stderr, "  the error is \"%s\"\n", err);
        check_file(s->text);
        return;
    }
    if (lab_profile_config(&was, &now, &c, err, sizeof err)) CHECK(strstr(s->text, "colour")); /* the one mistake */
    else CHECK(same_text(c.profile, now.name) && same_text(c.token, now.token) && same_text(c.password, now.password));
    check_file(s->text); /* (it only says how it would be) */
    err[0] = '\0';
    CHECK(lab_profile_save(&was, &now, err, sizeof err) == 0 && same_text(err, ""));
    check_file(s->want);
    check_again(&now);
    if (s->says) check_program(now.name, s->says);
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
    CHECK(SDL_CreateDirectory(argv[2]));
    set_variable("NEUROMZ_CLIENT_CONFIG", conf);
    set_variable("NEUROMZ_PROJECT", NULL);
    for (i = 0; i < COUNT(samples); i++) {
        printf("%s\n", samples[i].what);
        fflush(stdout);
        check_sample(&samples[i]);
    }
    check_meanwhile();
#if !defined(_WIN32)
    check_permissions(argv[2]);
#endif
    return checks_done("profile");
}
