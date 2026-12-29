#include "register.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/lexer.h"
#include "fetch.h"
#include "json.h"
#include "purr/sha256.h"
#include "say.h"
#include "sys.h"

#define PUBLISHER "PURR_CONSENSUS_PUBLISHER_TOKEN"
#define SITE "https://purrnet.dev/api"

enum {
    LEAST_PLAYERS = 2, MOST_PLAYERS = 64, // What a Consensus room takes
    TOKEN_SIZE = 80,       // Its prefix, 64 hex digits and the zero, with room to tell a longer one
    SITE_SIZE = 512,
    ANSWER_SIZE = 1 << 16, // purrnet.dev's answers are a few hundred bytes
};

typedef struct registration {
    char build[65];
    char players[16]; // As the folder or --players says it
    unsigned most;
    const char *project;
    const char *platform; // NULL where the build is of none, an editor's Play
    char token[TOKEN_SIZE];
    bool publisher; // Whose the token is: a project's publisher, or somebody signed in
    char site[SITE_SIZE];
    bool local; // A test's server on this machine, the only one asked without https
    // The game's folder and what its build was given (purr replay), for the file its matches are watched with
    const char *replay;
    const char **replay_args;
    int replay_arg_count;
} registration;

typedef struct answer {
    int code;    // HTTP's, 0 without one
    int problem; // curl's exit code, -1 where it couldn't start
    char *body;
} answer;

// ---------------------------------------------------------------------------
// The token: from purr's environment or its input, checked before it goes anywhere, and said nowhere

static char taken[TOKEN_SIZE];

// The compiler may drop a memset of what nothing reads again
static void forget(void *data, const size_t size)
{
    volatile char *at = data;
    for (size_t i = 0; i < size; i++) at[i] = 0;
}

void purr_register_take_token(void)
{
    const char *token = sys_env(PUBLISHER);
    if (!token) return;
    snprintf(taken, sizeof taken, "%s", token);
    sys_unset_env(PUBLISHER);
}

// The first line of purr's input, without the spaces around it. No buffer of stdio's keeps a copy.
static void read_token(char out[TOKEN_SIZE])
{
    setvbuf(stdin, NULL, _IONBF, 0);
    size_t n = 0;
    for (int c; (c = getchar()) != EOF && c != '\n';) {
        if ((c == ' ' || c == '\t' || c == '\r') && n == 0) continue;
        if (n + 1 < TOKEN_SIZE) out[n++] = (char)c;
    }
    while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == '\t' || out[n - 1] == '\r')) n--;
    out[n] = '\0';
}

static bool is_key(const char *key, const char *prefix)
{
    const size_t n = strlen(prefix);
    return key && strncmp(key, prefix, n) == 0 && strlen(key) == n + 64 && strspn(key + n, "0123456789abcdef") == 64;
}

// What could be somebody's token, whole or not, which no message repeats. A project's key is public.
static bool is_secret(const char *text)
{
    return strncmp(text, "pk_pub_", 7) != 0
        && (strncmp(text, "pk_", 3) == 0 || strncmp(text, "pes_", 4) == 0 || strncmp(text, "pcp_", 4) == 0);
}

// ---------------------------------------------------------------------------
// What purr answers: a word of register.h's list, which is the message's code to the program that ran it, and what to do

static int refused(const char *word, const char *sentence)
{
    say_refused(word, "%s", sentence);
    return 1;
}

// The build is registered and its rooms open: only watching its matches waits
static int unwatched(const char *why)
{
    say_refused("replay", "The build is registered, but its matches can't be watched on purrnet.dev yet. %s", why);
    return 1;
}

static const char *problem_of(const int curl)
{
    switch (curl) {
    case 5: return "its proxy's address wasn't found";
    case 6: return "its address wasn't found";
    case 7: return "nothing answered there";
    case 28: return "it took too long";
    case 35: return "no secure connection could be made";
    case 60: return "its certificate isn't one this machine trusts";
    default: return "the connection broke";
    }
}

static int offline(const registration *r, const answer *a, const char *to)
{
    if (a->problem < 0) return refused("offline", "Couldn't start curl, which comes with Windows 10 and later, macOS and most Linux systems. Install it and try again.");
    say_refused("offline", "Couldn't reach %s to %s: %s (curl's error %d). Check the connection and try again.",
                r->local ? r->site : "purrnet.dev", to, problem_of(a->problem), a->problem);
    return 1;
}

// ---------------------------------------------------------------------------
// The request, by curl. What it asks with is curl's input: any program of the machine can read another's arguments.

// Adds `name = "value"` to curl's config
static bool put(char *config, const char *name, const char *value)
{
    size_t n = strlen(config);
    n += (size_t)snprintf(config + n, SYS_FED_MOST - n, "%s = \"", name);
    for (; *value && n + 5 < SYS_FED_MOST; value++) {
        if (*value == '"' || *value == '\\') config[n++] = '\\';
        config[n++] = *value;
    }
    if (*value || n + 3 >= SYS_FED_MOST) return false;
    memcpy(config + n, "\"\n", 3);
    return true;
}

static bool put_header(char *config, const char *name, const char *value)
{
    char line[256];
    return (size_t)snprintf(line, sizeof line, "%s: %s", name, value) < sizeof line && put(config, "header", line);
}

// Finds the code in what curl's `include` gives, each answer's head before its body, and leaves the body alone. The code
// comes first, so a body too long to keep can't take it along. A 1xx is said before the answer that counts.
static void read_answer(answer *a)
{
    char *at = a->body;
    do {
        const char *code = strncmp(at, "HTTP/", 5) == 0 ? strchr(at, ' ') : NULL;
        a->code = code ? atoi(code + 1) : 0;
        char *end = strstr(at, "\r\n\r\n");
        at = end ? end + 4 : at + strlen(at);
    } while (a->code >= 100 && a->code < 200);
    memmove(a->body, at, strlen(at) + 1);
}

// Asks `path` of the site with `more` of curl's config, which it forgets. No redirect is followed, so the token goes to
// the address asked for and nowhere else, over https, but for a server on this machine.
static answer ask(const registration *r, const char *path, const char *seconds, const char *folder, char *more)
{
    answer a = {.problem = 2, .body = malloc(ANSWER_SIZE)};
    char *config = calloc(1, SYS_FED_MOST + 1);
    if (!a.body || !config) abort();
    a.body[0] = '\0';
    char url[SITE_SIZE + 64], bearer[TOKEN_SIZE + 8];
    snprintf(url, sizeof url, "%s%s", r->site, path);
    snprintf(bearer, sizeof bearer, "Bearer %s", r->token);
    bool ok = put(config, "url", url) && put(config, "proto", r->local ? "=http,https" : "=https") && put(config, "max-redirs", "0")
        && put(config, "max-time", seconds) && put(config, "connect-timeout", "10") && put(config, "user-agent", "purr/" PURR_VERSION)
        && put_header(config, "Authorization", bearer) && put(config, "header", "Expect:")
        && (!r->local || put(config, "noproxy", "*"));
    const char *const plain = "silent\ngloboff\ninclude\nsuppress-connect-headers\nrequest = \"POST\"\n";
    if (ok && strlen(config) + strlen(plain) + strlen(more) < SYS_FED_MOST) {
        strcat(config, plain);
        strcat(config, more);
        // -q first: the person's own .curlrc can't follow a redirect or write what is sent into a file
        const char *const argv[] = {sys_tool("curl"), "-q", "-K", "-", NULL};
        a.problem = sys_capture_fed(argv, folder, config, a.body, ANSWER_SIZE);
    }
    forget(config, SYS_FED_MOST);
    forget(bearer, sizeof bearer);
    forget(more, strlen(more));
    free(config);
    if (a.problem == 0) read_answer(&a);
    return a;
}

// ...and watching them works too: what waits is only what purrnet.dev does with the source of the match, so it's no
// failure of the command
static void unsourced(const char *why)
{
    say_warning("The build is registered and its matches can be watched, but purrnet.dev has no copy of the code they run, so it "
                "can't hotfix a match that breaks. %s", why);
}

// ---------------------------------------------------------------------------
// The file a match is watched with, and the source it's made of (purr replay --source)

typedef struct replay_offer {
    char token[65];
    int64_t limit;
} replay_offer;

typedef struct upload_kind {
    const char *format, *name; // purrnet.dev's word for it, and the file's name here
    const char *what, *fix;    // What's in it, and what makes it smaller
} upload_kind;

static const upload_kind replay_kind = {"wasm-v1", "replay.prw", "the match with the assets it reads", "Read smaller assets in simulated code"};
static const upload_kind source_kind = {"source-v1", "replay.prs", "the game's code as Purr with the files it names", "Make the biggest of those files smaller"};

static bool is_true(const json *object, const char *key)
{
    const json *value = json_get(object, key);
    return value && value->kind == JSON_TRUE;
}

static bool is_text(const json *object, const char *key, const char *text)
{
    const char *value = json_str(json_get(object, key));
    return value && strcmp(value, text) == 0;
}

// Whether purrnet.dev wants the build's file. An answer without all of an offer is none: it has the file already, or
// takes none now.
static bool offered_file(const json *said, const registration *r, const upload_kind *kind, replay_offer *out)
{
    const char *token = json_str(json_get(said, "uploadToken"));
    const json *limit = json_get(said, "uploadLimit");
    if (!is_key(token, "") || !limit || limit->kind != JSON_NUMBER || !(limit->number >= 1 && limit->number <= 4e9)
        || !r->platform || !is_text(said, "platform", r->platform) || !is_text(said, "format", kind->format)) return false;
    snprintf(out->token, sizeof out->token, "%s", token);
    out->limit = (int64_t)limit->number;
    return true;
}

static bool offered(const json *said, const registration *r, replay_offer *out)
{
    return is_true(said, "independentReplay") && is_true(said, "uploadsAvailable") && offered_file(said, r, &replay_kind, out);
}

// Builds what's wanted of the two with a purr of its own (purr replay), as its words are this one's to give, and never the
// token's. False where `file` was and couldn't be; `source` can fail alone, and then there's none.
static bool build_replay(const registration *r, const char *file, const char *source)
{
    char *purr = sys_exe_path();
    const char **argv = malloc((size_t)(r->replay_arg_count + 10) * sizeof *argv);
    if (!argv) abort();
    int n = 0;
    argv[n++] = purr;
    argv[n++] = "replay";
    argv[n++] = r->replay;
    argv[n++] = "--simulation";
    argv[n++] = r->build;
    if (file) {
        argv[n++] = "-o";
        argv[n++] = file;
    }
    if (source) {
        argv[n++] = "--source";
        argv[n++] = source;
    }
    for (int i = 0; i < r->replay_arg_count; i++) argv[n++] = r->replay_args[i];
    argv[n] = NULL;
    int code = -1;
    char *said = NULL;
    sys_process *build = sys_start_kept(argv);
    if (build) sys_wait_any(&build, 1, &code, &said);
    const bool built = code == 0 || !file || (source && sys_exists(file));
    if (code != 0) {
        if (built) unsourced("purr couldn't put that code together. Fix what it says and build the game again:");
        else unwatched("purr couldn't build the file they're watched with. Fix what it says and build the game again:");
        for (size_t n = said ? strlen(said) : 0; n && (said[n - 1] == '\n' || said[n - 1] == '\r');) said[--n] = '\0';
        say_note("%s", said ? said : "purr couldn't start itself");
    }
    free(said);
    free(argv);
    free(purr);
    return built;
}

// Sends the file of its kind in `work`, as the offer it was made for takes it. False with why in `why`.
static bool send_file(const registration *r, const replay_offer *offer, const upload_kind *kind, const char *work, char *why, const size_t why_size)
{
    char *file = path_join(work, kind->name), *data = NULL;
    const int64_t bytes = sys_file_size(file);
    size_t size = 0;
    if (bytes <= offer->limit) data = sys_read_file(file, &size);
    free(file);
    if (bytes > offer->limit) {
        snprintf(why, why_size, "The file for it, %s, is %.1f MB, and purrnet.dev takes %.1f MB. %s.", kind->what, (double)bytes / 1048576.0,
                 (double)offer->limit / 1048576.0, kind->fix);
        return false;
    }
    if (!data) {
        snprintf(why, why_size, "purr couldn't read the file it built for it. Build the game again.");
        return false;
    }
    uint8_t hash[32];
    char digest[65], from[32];
    purr_sha256_of(data, size, hash);
    free(data);
    for (int i = 0; i < 32; i++) snprintf(digest + 2 * i, 3, "%02x", hash[i]);
    snprintf(from, sizeof from, "@%s", kind->name);
    char *more = calloc(1, SYS_FED_MOST + 1);
    if (!more) abort();
    // The file is named from its own folder: curl reads its config in the system's own code page
    if (!put_header(more, "Content-Type", "application/octet-stream") || !put_header(more, "project_key", r->project)
        || !put_header(more, "build", r->build) || !put_header(more, "x-purr-platform", r->platform)
        || !put_header(more, "x-purr-format", kind->format) || !put_header(more, "x-purr-upload", offer->token)
        || !put_header(more, "x-purr-sha256", digest) || !put(more, "data-binary", from)) abort();
    const answer a = ask(r, "/editor/consensus/player", "90", work, more);
    free(more);
    const bool sent = (a.code == 201 && strcmp(a.body, digest) == 0) || a.code == 409; // Another machine that built the same game sent it first
    if (!sent && a.code == 413) snprintf(why, why_size, "purrnet.dev said its file is too big. %s and build again.", kind->fix);
    else if (!sent && a.code) snprintf(why, why_size, "purrnet.dev didn't take the file for it (HTTP %d). Build again to send it.", a.code);
    else if (!sent) snprintf(why, why_size, "Couldn't send the file for it: %s (curl's error %d). Check the connection and build again.",
                             problem_of(a.problem), a.problem);
    free(a.body);
    return sent;
}

// Builds and sends what purrnet.dev offered to take: the replay file, its source, or both (NULL for not). Without its
// source a replay file is as good; without the file there's nothing to keep a source beside.
static int send_replay(const registration *r, const replay_offer *offer, const replay_offer *source_offer)
{
    char *work = fetch_work_folder(), *file = path_join(work, replay_kind.name), *source = path_join(work, source_kind.name), why[256];
    int result = 1;
    if (!build_replay(r, offer ? file : NULL, source_offer ? source : NULL)) goto done;
    if (offer && !send_file(r, offer, &replay_kind, work, why, sizeof why)) {
        unwatched(why);
        goto done;
    }
    result = 0;
    if (source_offer && sys_exists(source) && !send_file(r, source_offer, &source_kind, work, why, sizeof why)) unsourced(why);
done:
    sys_remove_tree(work);
    free(source);
    free(file);
    free(work);
    return result;
}

// ---------------------------------------------------------------------------
// The registration

static int registered(const registration *r, const answer *a)
{
    json *said = json_parse(a->body, strlen(a->body));
    const json *players = json_get(said, "maxPlayers");
    replay_offer offer, source;
    int result = 0;
    if (!is_text(said, "build", r->build) || !players || players->kind != JSON_NUMBER || players->number != (double)r->most) {
        result = refused("answer", "purrnet.dev answered without the registered build. Try again in a moment.");
    } else if (r->replay) {
        const bool file = offered(said, r, &offer), code = offered_file(json_get(said, "source"), r, &source_kind, &source);
        json_release();
        if (file || code) result = send_replay(r, file ? &offer : NULL, code ? &source : NULL);
        forget(&offer, sizeof offer);
        forget(&source, sizeof source);
        return result;
    }
    json_release();
    return result;
}

static int register_build(const registration *r)
{
    char *more = calloc(1, SYS_FED_MOST + 1), body[256];
    if (!more) abort();
    snprintf(body, sizeof body, "{\"projectKey\":\"%s\",\"build\":\"%s\",\"maxPlayers\":%u}", r->project, r->build, r->most);
    if (!put_header(more, "Content-Type", "application/json") || !put_header(more, "Accept", "application/json")
        || (r->platform && !put_header(more, "x-purr-platform", r->platform))
        || (r->replay && (!put_header(more, "x-purr-replay-accept", replay_kind.format) || !put_header(more, "x-purr-source-accept", source_kind.format)))
        || !put(more, "data-raw", body)) abort();
    answer a = ask(r, "/editor/consensus/builds", "15", NULL, more);
    free(more);
    int result = 1;
    switch (a.code) {
    case 0: result = offline(r, &a, "register the build"); break;
    case 200: result = registered(r, &a); break;
    case 401:
        if (r->publisher) refused("publisher", "purrnet.dev didn't accept " PUBLISHER ". Check that the token wasn't revoked.");
        else refused("sign-in", "purrnet.dev didn't accept the sign-in. Sign in to PurrNet again, then register the build again.");
        break;
    case 403:
        say_refused("access", "Check that %s can register builds for this project and that the project has relay access.",
                    r->publisher ? "the publisher token" : "the signed-in account");
        break;
    case 409:
        say_refused("limit", "purrnet.dev has this very build with another number of players than %u. Change the most players or "
                    "anything the match simulates, and build the game again.", r->most);
        break;
    case 429: refused("wait", "Too many builds were registered in a short time. Wait a minute and try again."); break;
    default:
        if (a.code >= 500) say_refused("answer", "purrnet.dev answered HTTP %d. Try again in a moment.", a.code);
        else if (a.code >= 400) say_refused("answer", "purrnet.dev answered HTTP %d, so it doesn't know what this Cheetah asks. Update Cheetah and try again.", a.code);
        else say_refused("answer", "purrnet.dev answered with another address (HTTP %d), and a sign-in goes to its own alone. Update Cheetah, or "
                         "correct PURRNET_API where it's set.", a.code);
        break;
    }
    forget(a.body, strlen(a.body));
    free(a.body);
    return result;
}

// ---------------------------------------------------------------------------
// What is registered

static bool is_build(const char *text)
{
    return is_key(text, "");
}

// The line after `at`'s, its own ended there without its line break; NULL after the last
static char *line_after(char *at)
{
    char *end = strchr(at, '\n');
    if (end) *end = '\0';
    const size_t n = strlen(at);
    if (n > 0 && at[n - 1] == '\r') at[n - 1] = '\0';
    return end ? end + 1 : NULL;
}

// What purr web's game.js says at the start of a line: `    simulation: "<id>",` and `    players: <n>,`
static void page_says(const char *js, const char *name, char *out, const size_t size)
{
    char line[32];
    const size_t n = (size_t)snprintf(line, sizeof line, "\n    %s: ", name);
    const char *at = strstr(js, line);
    if (!at) return;
    at += n;
    if (*at == '"') at++;
    snprintf(out, size, "%.*s", (int)strcspn(at, "\",\r\n"), at);
}

// Which build is in `folder`, and for how many: what purr wrote beside it, as long as it is of the library that's there
static bool read_folder(registration *r, const char *folder)
{
    char *file = path_join(folder, "player.simulation"), *made = path_join(folder, "made-by"), *js = path_join(folder, "game.js");
    char *text = sys_read_file(file, NULL), *by = sys_read_file(made, NULL), *page = text ? NULL : sys_read_file(js, NULL);
    bool ok = false;
    if (text && by) {
        char *players = line_after(text), *whose = players ? line_after(players) : NULL;
        if (whose) line_after(whose);
        line_after(by);
        ok = whose && *whose && strcmp(whose, by) == 0;
        if (ok) {
            snprintf(r->build, sizeof r->build, "%s", text);
            snprintf(r->players, sizeof r->players, "%s", players);
        }
    } else if (page) {
        page_says(page, "simulation", r->build, sizeof r->build);
        page_says(page, "players", r->players, sizeof r->players);
        ok = true;
    }
    free(text);
    free(by);
    free(page);
    free(file);
    free(made);
    free(js);
    return ok && is_build(r->build) && r->players[0] && strspn(r->players, "0123456789") == strlen(r->players);
}

// The address purrnet.dev's API is at: PURRNET_API's for a test's server. False for one a token must not go to.
static bool read_site(registration *r)
{
    const char *said = sys_env("PURRNET_API");
    if ((size_t)snprintf(r->site, sizeof r->site, "%s", said ? said : SITE) >= sizeof r->site) return false;
    size_t n = strlen(r->site);
    while (n > 0 && r->site[n - 1] == '/') r->site[--n] = '\0';
    // No user name, query or fragment, any of which could make another host look like this one
    if (strspn(r->site, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789:/.-_~[]") != n) return false;
    const bool secure = strncmp(r->site, "https://", 8) == 0;
    if (!secure && strncmp(r->site, "http://", 7) != 0) return false;
    const char *host = r->site + (secure ? 8 : 7);
    static const char *const here[] = {"127.0.0.1", "localhost", "[::1]"};
    for (size_t i = 0; i < sizeof here / sizeof here[0]; i++) {
        const size_t length = strlen(here[i]);
        if (strncmp(host, here[i], length) == 0 && (host[length] == ':' || host[length] == '/' || !host[length])) r->local = true;
    }
    return *host && *host != '/' && (secure || r->local);
}

static int usage(const char *what)
{
    say_error("%s; see `purr help register`", what);
    return 2;
}

static bool project_ok(const char *project)
{
    if (is_key(project, "pk_pub_")) return true;
    refused("project", "Consensus needs a PurrNet project's public key, pk_pub_ and 64 letters and digits. Copy it from the "
                       "project's page on purrnet.dev.");
    return false;
}

bool purr_register_can(const char *project, const bool fed)
{
    if (!project_ok(project)) return false;
    if (fed || taken[0]) return true;
    refused("sign-in", "--project registers the build with your PurrNet project, which needs its publisher token. Create one on the "
                       "project's Relay page on purrnet.dev, set " PUBLISHER " to it and build again.");
    return false;
}

// The system a build is for, as --platform says it
static const char *platform_of(const build_options *opts)
{
    if (opts->web) return "web";
    if (opts->android) return "android";
    if (opts->ios) return "ios";
    if (opts->linux_target) return "linux";
#if defined(_WIN32)
    return "windows";
#elif defined(__APPLE__)
    return "macos";
#else
    return "linux";
#endif
}

int purr_register_built(const build_options *opts, const char *project, const bool fed)
{
    // What `purr register` is given by hand, so there's one way a build is registered
    const char **argv = malloc((size_t)(2 * opts->define_count + 16) * sizeof *argv);
    if (!argv) abort();
    int n = 0;
    argv[n++] = "purr";
    argv[n++] = "register";
    argv[n++] = opts->output;
    argv[n++] = "--project";
    argv[n++] = project;
    argv[n++] = "--platform";
    argv[n++] = platform_of(opts);
    argv[n++] = "--replay";
    argv[n++] = opts->folder;
    if (opts->unity_assets) {
        argv[n++] = "--assets";
        argv[n++] = opts->unity_assets;
    }
    if (opts->project_packages) {
        argv[n++] = "--project-packages";
        argv[n++] = opts->project_packages;
    }
    for (int i = 0; i < opts->define_count; i++) {
        argv[n++] = "--define";
        argv[n++] = opts->defines[i];
    }
    if (opts->dev) argv[n++] = "--dev";
    if (fed) argv[n++] = "--token-stdin";
    const int code = purr_register(n, (char **)argv);
    free(argv);
    return code;
}

int purr_register(const int argc, char **argv)
{
    registration r = {0};
    const char *built = NULL;
    bool fed = false, no_replay = false;
    int result = 2;
    static const char *const platforms[] = {"windows", "macos", "linux", "web", "android", "ios"};
    r.replay_args = malloc((size_t)argc * sizeof *r.replay_args);
    if (!r.replay_args) abort();
    for (int i = 2; i < argc; i++) {
        const char *a = argv[i];
        // The project's key is whatever comes next: one that isn't there yet, or isn't a key, is one of the answers
        const bool names = strcmp(a, "--project") == 0;
        const char *value = i + 1 < argc && (names || (argv[i + 1][0] && argv[i + 1][0] != '-')) ? argv[i + 1] : NULL;
        if (is_secret(a) || (value && !names && is_secret(value))) { // An account's key as the project's is a wrong project
            usage("a token is never an argument, where every program on this machine can read it. Give it on purr's input "
                  "with --token-stdin, or in " PUBLISHER);
            goto done;
        }
        const bool takes = names || strcmp(a, "--platform") == 0 || strcmp(a, "--players") == 0
            || strcmp(a, "--replay") == 0 || strcmp(a, "--assets") == 0 || strcmp(a, "--project-packages") == 0 || strcmp(a, "--define") == 0;
        if (takes && !value) {
            say_error("%s needs a value; see `purr help register`", a);
            goto done;
        }
        if (strcmp(a, "--token-stdin") == 0) fed = true;
        else if (strcmp(a, "--no-replay") == 0) no_replay = true;
        else if (strcmp(a, "--dev") == 0) r.replay_args[r.replay_arg_count++] = a;
        else if (names) {
            r.project = value;
            i++;
        } else if (strcmp(a, "--platform") == 0) {
            for (size_t p = 0; p < sizeof platforms / sizeof platforms[0]; p++) {
                if (strcmp(value, platforms[p]) == 0) r.platform = platforms[p];
            }
            if (!r.platform) {
                usage("--platform takes windows, macos, linux, web, android or ios");
                goto done;
            }
            i++;
        } else if (strcmp(a, "--players") == 0) {
            if (strspn(value, "0123456789") != strlen(value) || strlen(value) >= sizeof r.players) {
                usage("--players takes the most players the build has, like `--players 8`");
                goto done;
            }
            snprintf(r.players, sizeof r.players, "%s", value);
            i++;
        } else if (strcmp(a, "--replay") == 0) {
            r.replay = value;
            i++;
        } else if (takes) {
            if (strcmp(a, "--define") == 0 && !lex_define_ok(value)) {
                usage("--define takes a symbol, like `--define FAST`, or one with a value, like `--define SIDE=500`");
                goto done;
            }
            r.replay_args[r.replay_arg_count++] = a;
            r.replay_args[r.replay_arg_count++] = value;
            i++;
        } else if (a[0] == '-' || !a[0]) {
            say_error("register doesn't take '%.*s'; see `purr help register`", (int)strcspn(a, "="), a); // Not what's after it
            goto done;
        } else if (built) {
            usage("register takes one built folder or build ID");
            goto done;
        } else built = a;
    }
    if (!built) {
        usage("register needs a built game's folder, or a build's ID, 64 hex digits");
        goto done;
    }
    const bool id = is_build(built);
    if (id && !r.players[0]) {
        usage("a build ID needs --players, the most players the build has");
        goto done;
    }
    if (!id && r.players[0]) {
        usage("--players goes with a build ID. A built folder says how many players it has");
        goto done;
    }
    if (r.replay && no_replay) {
        usage("--replay sends the file the build's matches are checked and watched with, and --no-replay doesn't. Remove one of them");
        goto done;
    }
    if (r.replay_arg_count && !r.replay) {
        usage("--assets, --project-packages, --define and --dev go with --replay, the game's folder");
        goto done;
    }
    if (!r.platform && (!id || r.replay)) {
        usage("register needs --platform, the system the game was built for");
        goto done;
    }
    // Rooms open without the file, so its lack would show only once a match can't be checked
    if (!id && !r.replay && !no_replay) {
        usage("a built game is registered with the file its matches are checked and watched with. Add `--replay <game folder>`, "
              "with the --assets, --project-packages, --define and --dev of the game's build, or --no-replay to go without");
        goto done;
    }

    result = 1;
    if (id) snprintf(r.build, sizeof r.build, "%s", built);
    else if (!read_folder(&r, built)) {
        say_refused("build", "%s doesn't say which build is in it. Build the game again.", built);
        goto done;
    }
    if (!project_ok(r.project)) goto done;
    r.most = strlen(r.players) < 6 ? (unsigned)atoi(r.players) : 99999u;
    if (r.most < LEAST_PLAYERS || r.most > MOST_PLAYERS) {
        say_refused("players", "Consensus takes %d to %d players, and this build is for %s. Set its most players to a number from %d to "
                    "%d and build again.", LEAST_PLAYERS, MOST_PLAYERS, r.players, LEAST_PLAYERS, MOST_PLAYERS);
        goto done;
    }
    if (!read_site(&r)) {
        refused("address", "PURRNET_API isn't an address purr sends a sign-in to: https, or a server on this machine (127.0.0.1). "
                           "Correct it, or unset it for purrnet.dev.");
        goto done;
    }
    if (fed) read_token(r.token);
    else memcpy(r.token, taken, sizeof r.token);
    r.publisher = !fed || strncmp(r.token, "pcp_", 4) == 0;
    if (!r.token[0]) {
        refused("sign-in", "Nobody is signed in to PurrNet. Sign in, or on a build machine set " PUBLISHER " to the project's "
                           "publisher token, then register the build again.");
        goto done;
    }
    if (r.publisher ? !is_key(r.token, "pcp_") : !is_key(r.token, "pk_") && !is_key(r.token, "pes_")) {
        if (r.publisher) refused("publisher", PUBLISHER " isn't a publisher token, pcp_ and 64 letters and digits. Copy it from the "
                                              "project's Relay page on purrnet.dev again.");
        else refused("sign-in", "What was given isn't a PurrNet sign-in. Sign in to PurrNet again, then register the build again.");
        goto done;
    }
    if (r.publisher && !r.platform) {
        result = usage("a publisher token registers a build for a system: give --platform");
        goto done;
    }
    result = register_build(&r);
done:
    forget(r.token, sizeof r.token);
    forget(taken, sizeof taken);
    free(r.replay_args);
    return result;
}
