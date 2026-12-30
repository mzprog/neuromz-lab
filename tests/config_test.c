/* config_test.c — the reader of the client configuration, against sample files: what it reads from each, and that the
 * neuromz program reads the same from it, but for a password. And what is said of names.
 *
 *   config_test NEUROMZ DIR     the program to compare with; a folder for the files
 *
 * The program tells what it read in the errors of a command for a server that is not there: every host here is this
 * computer, on ports where nothing listens (or a name that never exists). */
#include "backend/backend.h"
#include "backend/config.h"
#include "backend/name.h"
#include "backend/platform.h"
#include "backend/text.h"
#include "testing.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *program;
static char conf[1024], state[1024];

/* a file, and what must be read from it */
typedef struct sample {
    const char *what, *text;
    const char *profile; /* the one asked for, --profile's; NULL: none, so the default one */
    const char *error; /* after the path if it begins with ":", before it if it ends with " ", or whole */
    lab_config want;   /* (port 0: the default one) */
    const char *state, *project_variable; /* client.state and NEUROMZ_PROJECT, when they are there */
} sample;

#define LONG_40 "0123456789012345678901234567890123456789"
#define LONG_320 LONG_40 LONG_40 LONG_40 LONG_40 LONG_40 LONG_40 LONG_40 LONG_40

static const sample samples[] = {
    {.what = "a server by default, and this computer",
     .text = "default = gpu\n\n[gpu]\nhost = 127.0.0.1\nport = 1\ntoken = nmz_sample\nsave = server\n\n"
             "[local]\nmode = local\n",
     .want = {.profile = "gpu", .host = "127.0.0.1", .port = 1, .token = "nmz_sample", .save = "server"}},
    {.what = "this computer by default",
     .text = "default = local\n[gpu]\nhost = 127.0.0.1\nport = 1\n[local]\nmode = local\n",
     .want = {.profile = "local", .local = 1}},
    {.what = "this computer by another name",
     .text = "default = laptop\n[laptop]\nmode = local\n",
     .want = {.profile = "laptop", .local = 1}},
    {.what = "no default", .text = "[gpu]\nhost = 127.0.0.1:1\n", .want = {.profile = "local", .local = 1}},
    {.what = "a default that is not there",
     .text = "default = other\n[gpu]\nhost = 127.0.0.1:1\n",
     .want = {.profile = "local", .local = 1}},
    {.what = "an empty file", .text = "", .want = {.profile = "local", .local = 1}},
    {.what = "no file", .text = NULL, .want = {.profile = "local", .local = 1}},
    {.what = "comments, spaces, a byte order mark, CRLF; no newline at the end",
     .text = "\xEF\xBB\xBF  default=gpu # the server\r\n; a comment\r\n# another\r\n\t[gpu]\r\n"
             "  host\t=  127.0.0.1:2  \r\ntoken = a#b # c\r\nmode = remote",
     .want = {.profile = "gpu", .host = "127.0.0.1", .port = 2, .token = "a#b"}},
    {.what = "the default port",
     .text = "default = far\n[far]\nhost = nowhere.invalid\n",
     .want = {.profile = "far", .host = "nowhere.invalid"}},
    {.what = "an IPv6 address",
     .text = "default = six\n[six]\nhost = [::1]:1\n",
     .want = {.profile = "six", .host = "::1", .port = 1}},
    {.what = "a section in two parts, the later value wins",
     .text = "default = b\ndefault = a\n[a]\nhost = 127.0.0.1:1\n[b]\nhost = 127.0.0.1:3\n[a]\nport = 2\n",
     .want = {.profile = "a", .host = "127.0.0.1", .port = 2}},
    {.what = "a host after mode = local",
     .text = "default = a\n[a]\nmode = local\nhost = 127.0.0.1:1\n",
     .want = {.profile = "a", .host = "127.0.0.1", .port = 1}},
    {.what = "mode = local after a host",
     .text = "default = a\n[a]\nhost = 127.0.0.1:1\nmode = local\n",
     .want = {.profile = "a", .local = 1}}, /* (as the program: this computer, and no server) */
    {.what = "a user, a password from a command, a project",
     .text = "default = a\n[a]\nhost = 127.0.0.1:1\nuser = sam\npassword_command = echo secret\n"
             "project = music\nsave = client\n",
     .want = {.profile = "a", .host = "127.0.0.1", .port = 1, .user = "sam", .password_command = "echo secret",
              .project = "music", .save = "client"}},
    {.what = "the preferences: a profile's win over those above, cuda_module is only above",
     .text = "default = a\ncpu_kernels = fast\ngpu_driver = cudnn\ncudnn_path = /x\ncuda_module = /y\ncompress = no\n"
             "compress_level = 3\nsomething = else\n[a]\nhost = 127.0.0.1:1\ncpu_kernels = reference\n"
             "compress_level = 19\n",
     .want = {.profile = "a", .host = "127.0.0.1", .port = 1, .cpu_kernels = "reference", .gpu_driver = "cudnn",
              .cudnn_path = "/x", .cuda_module = "/y", .compress = "no", .compress_level = "19"}},
    {.what = "a remembered project wins over the profile's",
     .text = "default = a\n[a]\nhost = 127.0.0.1:1\nproject = music\n",
     .state = "b = other\na = chess\n",
     .want = {.profile = "a", .host = "127.0.0.1", .port = 1, .project = "chess"}},
    {.what = "the variable's project wins over both",
     .text = "default = a\n[a]\nhost = 127.0.0.1:1\nproject = music\n",
     .state = "a = chess\n", .project_variable = "speech",
     .want = {.profile = "a", .host = "127.0.0.1", .port = 1, .project = "speech"}},
    {.what = "a mistake in a profile that is not used",
     .text = "default = local\n[a]\nport = none\ncolour = red\n[local]\nmode = local\n",
     .want = {.profile = "local", .local = 1}},

    {.what = "a profile by its name",
     .text = "default = a\ncpu_kernels = fast\n[a]\nhost = 127.0.0.1:1\n[b]\nhost = 127.0.0.1:2\n"
             "cpu_kernels = reference\n",
     .profile = "b", .state = "a = chess\nb = music\n",
     .want = {.profile = "b", .host = "127.0.0.1", .port = 2, .cpu_kernels = "reference", .project = "music"}},
    {.what = "this computer, which no profile names", .text = "default = a\n[a]\nhost = 127.0.0.1:1\n",
     .profile = "local", .want = {.profile = "local", .local = 1}},
    {.what = "a profile that is not there", .text = "default = a\n[a]\nhost = 127.0.0.1:1\n[b]\n", .profile = "b",
     .error = "--profile b: no [b] in "},

    {.what = "no =", .text = "default = a\n[a]\nhost\n", .error = ":3: expected KEY = VALUE"},
    {.what = "no = in a profile that is not used",
     .text = "default = a\n[a]\nmode = local\n[b]\nhost\n", .error = ":5: expected KEY = VALUE"},
    {.what = "no ]", .text = "default = a\n[a\nmode = local\n", .error = ":2: a bad [profile] line"},
    /* (a name of any length: round 5c's layer held 63 bytes, and a longer one was a bad line) */
    {.what = "a long name", .text = "default = " LONG_320 "\n[" LONG_320 "]\nmode = local\n",
     .want = {.profile = LONG_320, .local = 1}},
    {.what = "a mode", .text = "default = a\n[a]\nmode = far\n", .error = ":3: mode is local or remote"},
    {.what = "a URL", .text = "default = a\n[a]\nhost = http://127.0.0.1\n",
     .error = ":3: host is HOST or HOST:PORT, not a URL (the server does not speak HTTP)"},
    {.what = "a port", .text = "default = a\n[a]\nhost = 127.0.0.1\nport = 70000\n", .error = ":4: port is 1..65535"},
    {.what = "a user's name", .text = "default = a\n[a]\nuser = a b\n",
     .error = ":3: user is a name (A-Z a-z 0-9 . _ -)"},
    {.what = "a project's name", .text = "default = a\n[a]\nproject = a/b\n",
     .error = ":3: project is a name (A-Z a-z 0-9 . _ -)"},
    {.what = "save", .text = "default = a\n[a]\nsave = here\n", .error = ":3: save is server or client"},
    {.what = "an unknown key", .text = "default = a\n[a]\ncolour = red\n",
     .error = ":3: unknown key 'colour' (mode, host, port, token, user, password, password_env, password_command, project, "
              "save)"},
    {.what = "cuda_module in a profile", .text = "default = a\n[a]\ncuda_module = /y\n",
     .error = ":3: unknown key 'cuda_module' (mode, host, port, token, user, password, password_env, password_command, project, "
              "save)"},
    {.what = "no host", .text = "default = a\n[a]\ntoken = x\nmode = remote\n", .error = "the profile a has no host"},
    {.what = "compress", .text = "compress = maybe\n", .error = "client.conf: compress is yes or no, not 'maybe'"},
    {.what = "compress_level", .text = "compress_level = 20\n",
     .error = "client.conf: compress_level is 1..19, not '20'"},
    {.what = "the variable's project", .text = "", .project_variable = "a b",
     .error = "the project 'a b' (NEUROMZ_PROJECT) is not a valid name"},
};

/* what the program says of the file, which begins like this when it read what c says */
static void check_program(const char *profile, const lab_config *c, const char *error) {
    const char *const args[] = {program, "--verbose", "show", "device", profile ? "--profile" : NULL, profile, NULL};
    char want[2048];
    int code = 0;
    char *said;
    if (!error && !c->local) return; /* (it would connect: to no server that the test started) */
    said = run_program(args, NULL, &code);
    if (error) {
        CHECK(said && strncmp(said, "error: ", strlen("error: ")) == 0);
        snprintf(want, sizeof want, "%s\n", error);
    } else if (c->local) {
        snprintf(want, sizeof want, "Device: cpu, ready");
    } else {
        const char *user = c->user ? c->user : "", *project = c->project ? c->project : "";
        snprintf(want, sizeof want, "error: server %s:%d (profile %s)%s%s%s%s: cannot connect", c->host, c->port,
                 c->profile, user[0] ? ", user " : "", user, project[0] ? ", project " : "", project);
    }
    CHECK(said && strstr(said, want));
    if (said && !strstr(said, want)) fprintf(stderr, "  the program says: %s\n  expected: %s\n", said, want);
    CHECK(code == (error ? 2 : c->local ? 0 : 1));
    SDL_free(said);
}

/* the same in words: nothing of the file's path, nor of the program's words; and the line, if it is about one */
static void check_words(const lab_fault *fault, const sample *s) {
    const char *line = s->text;
    int i;
    CHECK(fault->why && fault->why[0] && !strstr(fault->why, conf));
    CHECK(!strstr(fault->why, "KEY") && !strstr(fault->why, "client.conf:"));
    CHECK(s->error[0] != ':' || fault->line == atoi(s->error + 1));
    if (!fault->line) return;
    for (i = 1; i < fault->line; i++) line = strchr(line, '\n') + 1;
    CHECK(fault->text && fault->text[0] && !strncmp(line, fault->text, strlen(fault->text)));
    if (!fault->text) return;
    CHECK(strchr("\r\n", line[strlen(fault->text)]) != NULL);
}

/* a text of c, as the test's want has it (NULL there: "") */
static int is_text(const char *got, const char *want) { return same_text(got ? got : "", want ? want : ""); }

static void check_sample(const sample *s) {
    lab_config c = {0};
    lab_fault fault = {0};
    char want[2400];
    lab_message m = {NULL, &fault}; /* (its text whole: round 5c, char err[1200]) */
    int broken;
    SDL_RemovePath(conf);
    SDL_RemovePath(state);
    if (s->text) CHECK(write_private(conf, s->text) == 0);
    if (s->state) CHECK(write_private(state, s->state) == 0);
    set_variable("NEUROMZ_PROJECT", s->project_variable);
    broken = lab_config_read(conf, s->profile ? s->profile : "", &c, &m);
    CHECK((broken != 0) == (s->error != NULL));
    if (s->error) {
        snprintf(want, sizeof want, "%s%s%s", s->error[0] == ':' ? conf : "", s->error,
                 s->error[strlen(s->error) - 1] == ' ' ? conf : "");
        CHECK(is_text(m.text, want));
        check_words(&fault, s);
    } else {
        CHECK(!m.text && !fault.why);
        CHECK(is_text(c.profile, s->want.profile));
        CHECK(c.local == s->want.local);
        CHECK(same_text(c.host, s->want.host));
        CHECK(c.port == (s->want.port ? s->want.port : 6769));
        CHECK(is_text(c.token, s->want.token));
        CHECK(is_text(c.user, s->want.user));
        CHECK(is_text(c.password_command, s->want.password_command));
        CHECK(is_text(c.password_env, s->want.password_env));
        CHECK(is_text(c.project, s->want.project));
        CHECK(same_text(c.save, s->want.save));
        CHECK(same_text(c.cpu_kernels, s->want.cpu_kernels));
        CHECK(same_text(c.gpu_driver, s->want.gpu_driver));
        CHECK(is_text(c.cudnn_path, s->want.cudnn_path));
        CHECK(is_text(c.cuda_module, s->want.cuda_module));
        CHECK(same_text(c.compress, s->want.compress));
        CHECK(same_text(c.compress_level, s->want.compress_level));
    }
    check_program(s->profile, &c, broken ? (m.text ? m.text : "") : NULL);
    lab_config_free(&c);
    lab_fault_free(&fault);
    lab_message_give(&m, NULL, 0);
}

/* the profiles in the file's order: "name host" (or "name local") for each, joined by ", " */
static const struct {
    const char *what, *text, *want;
} lists[] = {
    {"three", "default = c\n[c]\nhost = 127.0.0.1\nport = 7001\n[a]\nmode = local\n[b]\nhost = far.example:7002\n",
     "c 127.0.0.1, a local, b far.example"},
    {"a section in two parts, an empty one", "default = a\n[a]\nport = 1\n[none]\n[b]\nmode = local\n[a]\nhost = h\n",
     "a h, b local"},
    {"no default: this computer is in use", "[a]\nhost = h\n", "a h, local local"},
    {"the same, and it is in the file", "[local]\nmode = local\n[a]\nhost = h\n", "local local, a h"},
    {"a default that is not there", "default = z\n[a]\nhost = h\n", "a h, local local"},
    {"a mistake in one", "default = a\n[a]\nhost = h\n[b]\nhost = h\ncolour = red\n[c]\nhost = i\n", "a h, b , c i"},
    {"an empty file", "", "local local"},
    {"no file", NULL, "local local"},
    {"a file that is broken", "default = a\n[a]\nhost = h\n[b\n", ""},
};

static void check_list(const char *text, const char *want) {
    lab_profile *all;
    size_t n, i;
    char got[512] = "";
    SDL_RemovePath(conf);
    if (text) CHECK(write_private(conf, text) == 0);
    n = lab_config_profiles(conf, &all);
    for (i = 0; i < n; i++) {
        size_t used = strlen(got);
        CHECK(!all[i].local || same_text(all[i].host, LAB_THIS_COMPUTER));
        snprintf(got + used, sizeof got - used, "%s%s %s", i ? ", " : "", all[i].name,
                 all[i].local ? "local" : all[i].host);
    }
    CHECK(same_text(got, want));
    lab_profiles_free(all, n);
}

/* NEUROMZ_CLIENT_CONFIG, else the system's place */
static void check_path(void) {
    char *path, xdg[1024], want[1100];
    const char *temp = SDL_getenv("TMPDIR") && SDL_getenv("TMPDIR")[0] ? SDL_getenv("TMPDIR") : "/tmp";
    path = lab_config_path();
    CHECK(same_text(path, conf));
    free(path);
#if !defined(_WIN32)
    snprintf(xdg, sizeof xdg, "%s/neuromz-lab-xdg", temp); /* (the guard takes none outside the temporary folder) */
    snprintf(want, sizeof want, "%s/neuromz/client.conf", xdg);
    set_variable("NEUROMZ_CLIENT_CONFIG", NULL);
    set_variable("XDG_CONFIG_HOME", xdg);
    path = lab_config_path();
    CHECK(same_text(path, want));
    free(path);
    set_variable("XDG_CONFIG_HOME", NULL);
    set_variable("HOME", "/home/sam");
    path = lab_config_path();
    CHECK(same_text(path, "/home/sam/.config/neuromz/client.conf"));
    free(path);
#endif
}

/* Lab and the program read it, by the same reader: a saved password is the profile's user's (the program's own tests
 * sign in with one). */
static void check_saved_password(void) {
    static const char text[] = "default = a\n[a]\nhost = 127.0.0.1:1\nuser = sam\npassword = a b;c # mine\n"
                               "password_command = exit 3\n[b]\nhost = 127.0.0.1:1\n";
    lab_config c = {0};
    char *why = NULL;
    lab_message m = {NULL, NULL};
    set_variable("NEUROMZ_PROJECT", NULL);
    CHECK(write_private(conf, text) == 0);
    CHECK(lab_config_read(conf, "", &c, &m) == 0 && same_text(c.password, "a b;c"));
    CHECK(lab_config_password(&c, &why) == 0 && same_text(c.password, "a b;c") && !why);
    CHECK(lab_config_read(conf, "b", &c, &m) == 0 && (!c.password || !c.password[0]));
    lab_config_free(&c);
    lab_message_give(&m, NULL, 0);
}

/* Lab's own keys before the profiles: the budgets of the command check (the program passes over them) */
static void check_lab_numbers(void) {
    static const struct {
        const char *text;
        long long want;
    } cases[] = {
        {"check_memory_mb = 64\n[a]\nhost = h\n", 64},
        {"check_memory_mb = 64 # small\n", 64},
        {"[a]\ncheck_memory_mb = 9\n", 512},      /* (in a profile: not Lab's) */
        {"check_memory_mb = 0\n", 512},            /* (from 1 on) */
        {"check_memory_mb = many\n", 512},
        {"", 512},
        {"check_memory_mb = 1\ncheck_memory_mb = 2048\n", 2048}, /* (the last one) */
    };
    size_t i;
    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        CHECK(write_private(conf, cases[i].text) == 0);
        CHECK(lab_config_lab_number("check_memory_mb", 512) == cases[i].want);
    }
    SDL_RemovePath(conf);
    CHECK(lab_config_lab_number("check_memory_mb", 512) == 512); /* (no file) */
}

/* the settings that were fixed numbers in Lab: each has its old value when it is not there, and is read when it is */
static void check_lab_settings(void) {
    static const struct {
        const char *key;
        long long otherwise;
    } keys[] = {
        {"check_interval_ms", LAB_CHECK_INTERVAL_MS}, {"job_interval_ms", LAB_JOB_INTERVAL_MS},
        {"job_output_bytes", LAB_JOB_OUTPUT_BYTES},   {"local_log_bytes", LAB_LOCAL_LOG_BYTES},
        {"most_results", LAB_MOST_RESULTS},
    };
    char text[200];
    size_t i;
    for (i = 0; i < COUNT(keys); i++) {
        CHECK(write_private(conf, "[a]\nhost = h\n") == 0);
        CHECK(lab_config_lab_number(keys[i].key, keys[i].otherwise) == keys[i].otherwise);
        snprintf(text, sizeof text, "%s = 123456\n[a]\nhost = h\n%s = 7\n", keys[i].key, keys[i].key);
        CHECK(write_private(conf, text) == 0);
        CHECK(lab_config_lab_number(keys[i].key, keys[i].otherwise) == 123456);
    }
    CHECK(LAB_CHECK_INTERVAL_MS == 30000 && LAB_JOB_INTERVAL_MS == 5000 && LAB_JOB_OUTPUT_BYTES == 262144 &&
          LAB_LOCAL_LOG_BYTES == 4000 && LAB_MOST_RESULTS == 40); /* (as before they were settings) */
    SDL_RemovePath(conf);
}

/* n bytes of letters (to free) */
static char *letters(size_t n, char first) {
    char *s = malloc(n + 1);
    size_t i;
    if (!s) return NULL;
    for (i = 0; i < n; i++) s[i] = (char)(first + (char)(i % 26));
    s[n] = '\0';
    return s;
}

/* the same, without saying what either is (a token, a password: never in the test's output) */
static int is_secret_text(const char *got, const char *want) { return got && want && !strcmp(got, want); }

/* Every text of a profile whole, past the arrays that round 5c had for them (profile[64], token[512], user[65],
 * password[512], password_command[512], password_env[64], cudnn_path[1024], cuda_module[1024]): read, listed,
 * copied, and a password that its command prints. */
static void check_long_texts(void) {
    char *name = letters(300, 'a'), *token = letters(5000, 'a'), *user = letters(300, 'a'),
         *password = letters(3000, 'A'), *variable = letters(200, 'A'), *project = letters(300, 'a'), /* (a name: a to z) */
         *cudnn = letters(2000, 'c'), *cuda = letters(2000, 'd'), *text = NULL,
         *printed = letters(2000, 'a'); /* (a to z: no character of the shell's) */
    lab_config c = {0}, copy = {0};
    lab_profile *all = NULL;
    lab_message m = {NULL, NULL};
    char *why = NULL;
    size_t n, i;
    CHECK(name && token && user && password && variable && project && cudnn && cuda && printed);
    if (!name || !token || !user || !password || !variable || !project || !cudnn || !cuda || !printed) return;
    set_variable("NEUROMZ_PROJECT", NULL);
    SDL_RemovePath(state);
    CHECK(!lab_say(&text,
                   "default = %s\ncuda_module = /%s\n[%s]\nhost = 127.0.0.1:1\ntoken = %s\nuser = %s\npassword = %s\n"
                   "password_command = echo %s\npassword_env = %s\nproject = %s\ncudnn_path = /%s\n",
                   name, cuda, name, token, user, password, printed, variable, project, cudnn)); /* (cuda_module: above) */
    CHECK(text && write_private(conf, text) == 0);
    CHECK(lab_config_read(conf, "", &c, &m) == 0 && !m.text);
    CHECK(c.profile && strlen(c.profile) == 300 && same_text(c.profile, name));
    CHECK(c.token && strlen(c.token) == 5000 && is_secret_text(c.token, token));
    CHECK(c.user && strlen(c.user) == 300 && same_text(c.user, user));
    CHECK(c.password && strlen(c.password) == 3000 && is_secret_text(c.password, password));
    CHECK(c.password_command && strlen(c.password_command) == 2005 && !strncmp(c.password_command, "echo ", 5));
    CHECK(c.password_env && same_text(c.password_env, variable));
    CHECK(c.project && same_text(c.project, project));
    CHECK(c.cudnn_path && strlen(c.cudnn_path) == 2001 && !strcmp(c.cudnn_path + 1, cudnn));
    CHECK(c.cuda_module && strlen(c.cuda_module) == 2001 && !strcmp(c.cuda_module + 1, cuda));
    CHECK(lab_config_copy(&copy, &c) == 0 && copy.token != c.token && is_secret_text(copy.token, c.token) &&
          is_secret_text(copy.password, c.password) && same_text(copy.profile, c.profile) &&
          same_text(copy.cuda_module, c.cuda_module));
    lab_config_free(&copy);
    CHECK(!copy.token && !copy.profile); /* (all 0) */
    n = lab_config_profiles(conf, &all);
    for (i = 0; i < n && strcmp(all[i].name, name); i++) {
    }
    CHECK(i < n); /* (whole: round 5c's list cut it at 63) */
    lab_profiles_free(all, n);
    CHECK(!lab_config_set(&c.password, "")); /* the one that its command prints, whole (the layer's was 511 bytes) */
    CHECK(lab_config_password(&c, &why) == 0 && !why);
    CHECK(c.password && strlen(c.password) == 2000 && is_secret_text(c.password, printed));
    lab_config_free(&c);
    SDL_RemovePath(conf);
    free(why);
    free(text);
    free(name);
    free(token);
    free(user);
    free(password);
    free(variable);
    free(project);
    free(cudnn);
    free(cuda);
    free(printed);
}

static void check_password(void) {
    lab_config c = {0};
    char *why = NULL;
    CHECK(!lab_config_set(&c.user, "sam") && !lab_config_set(&c.password_env, "LAB_TEST_PASSWORD"));
    set_variable("LAB_TEST_PASSWORD", "from the variable");
    CHECK(lab_config_password(&c, &why) == 0 && same_text(c.password, "from the variable"));
    set_variable("LAB_TEST_PASSWORD", NULL);
    CHECK(!lab_config_set(&c.password, ""));
    CHECK(lab_config_password(&c, &why) == 1 && same_text(why, "no password for sam"));
    CHECK(!lab_config_set(&c.password_command, "echo printed"));
    CHECK(lab_config_password(&c, &why) == 0 && same_text(c.password, "printed"));
    CHECK(!lab_config_set(&c.password, "") && !lab_config_set(&c.password_command, "exit 3"));
    CHECK(lab_config_password(&c, &why) == -1);
    CHECK(same_text(why, "password_command (exit 3) failed or printed nothing"));
    free(why);
    lab_config_free(&c);
}

/* what is wrong with a name, in words; a name has any length (NeuroMZ 2.3: it was 1 to 64 characters) */
static void check_names(void) {
#define TEXT_64 LONG_40 "012345678901234567890123"
#define TEXT_320 TEXT_64 TEXT_64 TEXT_64 TEXT_64 TEXT_64
    static const struct {
        const char *name, *why; /* NULL: nothing */
    } names[] = {
        {"Test-project", NULL},
        {"a", NULL},
        {"7.b_C-", NULL},
        {"console", NULL},
        {TEXT_64, NULL},
        {"", "The name is empty"},
        {"Test project", "A name cannot have a space in it"},
        {" x", "A name cannot have a space in it"},
        {"caf\xc3\xa9s", "A name cannot have \xc3\xa9 in it"},
        {"a/b c", "A name cannot have / in it"},
        {TEXT_64 "x", NULL},
        {TEXT_320 TEXT_320 TEXT_320 TEXT_320, NULL},
        {TEXT_320 " x", "A name cannot have a space in it"},
        {".hidden", "A name begins with a letter or a digit"},
        {"-x", "A name begins with a letter or a digit"},
        {"v1.", "A name cannot end with a dot"},
        {"Con.txt", "Windows keeps this name for a device, so no server takes it"},
        {"lpt1", "Windows keeps this name for a device, so no server takes it"},
    };
    size_t i;
    for (i = 0; i < COUNT(names); i++) {
        char *why = NULL; /* (whole) */
        CHECK(lab_name_problem(names[i].name, &why) == (names[i].why != NULL));
        CHECK(same_text(why ? why : "", names[i].why ? names[i].why : ""));
        free(why);
    }
}

/* why a file could not be used, in Lab's own words, not SDL's (round 4c, item 13) */
static void check_file_words(const char *dir) {
    char path[1100], bad[1100];
    lab_platform_clear_why();
    snprintf(path, sizeof path, "%s/no-folder/rows.csv", dir);
    CHECK(!SDL_LoadFile(path, NULL) && same_text(lab_platform_why(), "it, or its folder, is not there"));
    snprintf(bad, sizeof bad, "%s/a-file", dir); /* (a folder that is a file) */
    CHECK(SDL_SaveFile(bad, "x", 1));
    snprintf(path, sizeof path, "%s/a-file/client.conf", dir);
    CHECK(lab_platform_replace_file(path, "x\n", 0) == -1);
    CHECK(same_text(SDL_GetError(), "it, or its folder, is not there"));
    lab_platform_clear_why();
    CHECK(same_text(lab_platform_why(), "the system did not let it be done"));
}

int main(int argc, char **argv) {
    size_t i;
    if (argc != 3) {
        fprintf(stderr, "usage: config_test NEUROMZ DIR\n");
        return 2;
    }
    program = argv[1];
    snprintf(conf, sizeof conf, "%s/client.conf", argv[2]);
    snprintf(state, sizeof state, "%s/client.state", argv[2]);
    CHECK(SDL_CreateDirectory(argv[2]));
    set_variable("NEUROMZ_CLIENT_CONFIG", conf);
    for (i = 0; i < COUNT(samples); i++) {
        printf("%s\n", samples[i].what);
        fflush(stdout);
        check_sample(&samples[i]);
    }
    for (i = 0; i < COUNT(lists); i++) {
        printf("a list: %s\n", lists[i].what);
        fflush(stdout);
        check_list(lists[i].text, lists[i].want);
    }
    check_password();
    check_long_texts();
    check_saved_password();
    check_lab_numbers();
    check_lab_settings();
    check_path();
    check_names();
    check_file_words(argv[2]);
    return checks_done("config");
}
