// The language server, driven with JSON-RPC messages as an editor sends them.
// In test documents, `$` marks the cursor.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <sys/utime.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>
#endif

#include "assets.h"
#include "folders.h"
#include "json.h"
#include "model_metadata.h"
#include "../../tests/fbx_metadata_fixture.h"
#include "packages.h"
#include "sha256.h"
#include "purr_test.h"
#include "server.h"
#include "unity_names.h"

static lsp_server server;
static char *sent[16];
static int sent_count;

static void clear_sent(void)
{
    for (int i = 0; i < sent_count; i++) free(sent[i]);
    sent_count = 0;
}

static void capture(void *user, const char *message, const size_t len)
{
    (void)user;
    if (sent_count == 16) return;
    char *copy = malloc(len + 1);
    memcpy(copy, message, len);
    copy[len] = '\0';
    sent[sent_count++] = copy;
}

static void handle(const char *message)
{
    lsp_handle(&server, message, strlen(message));
}

static const char *last_sent(void)
{
    return sent_count > 0 ? sent[sent_count - 1] : "";
}

static bool has(const char *haystack, const char *needle)
{
    return strstr(haystack, needle) != NULL;
}

// An editor like VS Code: it applies edits that create files.
#define EDITOR_CAPABILITIES                                                                                        \
    "{\"capabilities\":{\"workspace\":{\"workspaceEdit\":{\"documentChanges\":true,"                                \
    "\"resourceOperations\":[\"create\",\"rename\",\"delete\"]}}}}"

static void start_with(const char *params)
{
    clear_sent();
    lsp_free(&server);
    lsp_init(&server, capture, NULL);
    char message[512];
    snprintf(message, sizeof message, "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":%s}", params);
    handle(message);
}

static void start(void)
{
    start_with(EDITOR_CAPABILITIES);
}

// Opens `text` as the document, first removing the `$` that marks the cursor.
static int cursor_line;
static int cursor_character;

// Documents are written with the cursor as `$`; `$$` is a `$` of the text,
// as in $$"score {score}".
static void open_document(const char *marked)
{
    char text[8192];
    size_t n = 0;
    int line = 0;
    int character = 0;
    cursor_line = cursor_character = -1;
    for (const char *p = marked; *p && n + 1 < sizeof text; p++) {
        if (*p == '$' && p[1] != '$') {
            cursor_line = line;
            cursor_character = character;
            continue;
        }
        if (*p == '$') p++;
        text[n++] = *p;
        if (*p == '\n') {
            line++;
            character = 0;
        } else {
            character++;
        }
    }
    text[n] = '\0';

    jbuf b = {0};
    jb_put(&b, "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didOpen\",\"params\":{\"textDocument\":"
               "{\"uri\":\"file:///test.purr\",\"languageId\":\"purr\",\"version\":1,\"text\":");
    jb_string(&b, text);
    jb_put(&b, "}}}");
    clear_sent();
    handle(b.data);
    jb_free(&b);
}

// Sends a request at the cursor, with `extra` params (JSON members, or ""), and returns the reply.
static const char *request_with(const char *method, const char *extra)
{
    char message[1024];
    snprintf(message, sizeof message,
             "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"%s\",\"params\":{\"textDocument\":{\"uri\":\"file:///test.purr\"},"
             "\"position\":{\"line\":%d,\"character\":%d}%s%s}}",
             method, cursor_line, cursor_character, extra[0] ? "," : "", extra);
    clear_sent();
    handle(message);
    return last_sent();
}

static const char *request(const char *method)
{
    return request_with(method, "");
}

// How many times `needle` appears.
static int count(const char *haystack, const char *needle)
{
    int n = 0;
    for (const char *p = strstr(haystack, needle); p; p = strstr(p + 1, needle)) n++;
    return n;
}

static size_t offset_of(const char *text, const int line, const int character)
{
    size_t i = 0;
    for (int l = 0; l < line && text[i]; i++) {
        if (text[i] == '\n') l++;
    }
    return i + (size_t)character;
}

static int edit_order(const void *a, const void *b)
{
    const json *x = *(const json *const *)a;
    const json *y = *(const json *const *)b;
    const int lx = json_int(json_path(x, "range", "start", "line", NULL), 0);
    const int ly = json_int(json_path(y, "range", "start", "line", NULL), 0);
    if (lx != ly) return ly - lx;
    return json_int(json_path(y, "range", "start", "character", NULL), 0)
         - json_int(json_path(x, "range", "start", "character", NULL), 0);
}

// Applies the TextEdit[] in `edits` to `text` (ASCII), last edit first.
static void apply_edits(char *text, const size_t cap, const json *edits)
{
    json *sorted[256];
    int n = 0;
    for (int i = 0; i < edits->count && n < 256; i++) sorted[n++] = edits->items[i];
    qsort(sorted, (size_t)n, sizeof sorted[0], edit_order);
    for (int i = 0; i < n; i++) {
        const json *range = json_get(sorted[i], "range");
        const size_t start = offset_of(text, json_int(json_path(range, "start", "line", NULL), 0),
                                       json_int(json_path(range, "start", "character", NULL), 0));
        const size_t end = offset_of(text, json_int(json_path(range, "end", "line", NULL), 0),
                                     json_int(json_path(range, "end", "character", NULL), 0));
        const json *replacement = json_get(sorted[i], "newText");
        const size_t len = strlen(text);
        if (len - (end - start) + replacement->string_len >= cap) return;
        memmove(text + start + replacement->string_len, text + end, len - end + 1);
        memcpy(text + start, replacement->string, replacement->string_len);
    }
}

// The document after applying the edits in the last reply's result (or at `path` inside it).
static char applied[8192];

static const char *apply_reply(const char *original, const char *path)
{
    size_t n = 0;
    for (const char *p = original; *p && n + 1 < sizeof applied; p++) {
        if (*p == '$' && p[1] != '$') continue;
        if (*p == '$') p++;
        applied[n++] = *p;
    }
    applied[n] = '\0';
    const json *reply = json_parse(last_sent(), strlen(last_sent()));
    const json *edits = json_get(reply, "result");
    if (path) edits = json_path(edits, "changes", path, NULL);
    if (edits && edits->kind == JSON_ARRAY) apply_edits(applied, sizeof applied, edits);
    json_release();
    return applied;
}

static const char *complete(const char *marked)
{
    open_document(marked);
    return request("textDocument/completion");
}

// `"label":"name"` appears in a completion list.
static bool offers(const char *reply, const char *label)
{
    char needle[128];
    snprintf(needle, sizeof needle, "\"label\":\"%s\"", label);
    return has(reply, needle);
}

// A semantic token's absolute position, decoded from LSP's relative data.
static bool token_is(const char *reply, const int line, const int col, const int type, const int mods)
{
    const json *data = json_path(json_parse(reply, strlen(reply)), "result", "data", NULL);
    bool found = false;
    int at_line = 0, at_col = 0;
    for (int i = 0; data && i + 4 < data->count; i += 5) {
        const int delta = json_int(data->items[i], 0);
        at_line += delta;
        at_col = (delta ? 0 : at_col) + json_int(data->items[i + 1], 0);
        if (at_line == line && at_col == col) {
            found = json_int(data->items[i + 3], -1) == type && json_int(data->items[i + 4], -1) == mods;
            break;
        }
    }
    json_release();
    return found;
}

#define GAME_TYPES                                                             \
    "component Body\n"                                                         \
    "{\n"                                                                      \
    "    float2 position;\n"                                                   \
    "    float radius = 10;\n"                                                 \
    "}\n"                                                                      \
    "\n"                                                                       \
    "singleton Arena\n"                                                        \
    "{\n"                                                                      \
    "    float2 halfSize = float2(400, 225);\n"                                \
    "}\n"                                                                      \
    "\n"                                                                       \
    "input PlayerInput\n"                                                      \
    "{\n"                                                                      \
    "    float2 move;\n"                                                       \
    "    bool fire;\n"                                                         \
    "}\n"                                                                      \
    "\n"                                                                       \
    "scene Main { }\n"                                                         \
    "event(EarlySpawned) Setup(with Main)\n"                                   \
    "{\n"                                                                      \
    "    Spawn(Body, Owner);\n"                                                \
    "}\n"

PURR_TEST(lsp_initialize_advertises_features)
{
    start();
    const char *reply = last_sent();
    PURR_CHECK(has(reply, "\"id\":1"));
    PURR_CHECK(has(reply, "\"completionProvider\""));
    PURR_CHECK(has(reply, "\"hoverProvider\":true"));
    PURR_CHECK(has(reply, "\"tokenTypes\":[\"namespace\""));
}

PURR_TEST(lsp_diagnostics)
{
    start();
    open_document(GAME_TYPES);
    PURR_CHECK(has(last_sent(), "\"method\":\"textDocument/publishDiagnostics\""));
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    open_document(GAME_TYPES "system Move(mut Body body)\n{\n    body.pos = 1;\n}\n");
    PURR_CHECK(has(last_sent(), "Body has no field 'pos'"));
    PURR_CHECK(has(last_sent(), "\"range\":{\"start\":{\"line\":24,\"character\":9},\"end\":{\"line\":24,\"character\":12}}"));
    PURR_CHECK(has(last_sent(), "\"severity\":1"));
}

// Functions that share a name, where only one is given something: which one a call means takes a check of its own to find
// out, and what's said and known is of the one after it
PURR_TEST(lsp_calls_of_overloads_that_are_given_things)
{
#define SAYS                                                                                                       \
    "scene Main { }\ncomponent Unit { int hp; }\nint Say(string a) { return 3; }\n"                                \
    "int Say(int a) given (mut Unit unit) { unit.hp += a; return a; }\nint Greet() { return Say(\"x\"); }\n"
    start();
    open_document(SAYS "system Tick(Time time) { if (time.tick == Greet()) Debug.Log(\"three\"); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    open_document(SAYS "system Tick(Time time) { if (time.tick == Gr$eet()) Debug.Log(3 + Say(1)); }\n");
    PURR_CHECK(has(sent[0], "this needs the Unit of the entity it is of, and 'Tick' runs for no entity"));
    PURR_CHECK(!has(sent[0], "'Greet'"));
    PURR_CHECK(has(request("textDocument/hover"), "int Greet()"));
#undef SAYS
}

PURR_TEST(lsp_diagnostics_keep_going_after_syntax_errors)
{
    start();
    open_document(GAME_TYPES "system Move(mut Body body)\n{\n    body.position = ;\n    var x = 1 +;\n    body.radius = true;\n}\n");
    const char *reply = last_sent();
    PURR_CHECK(has(reply, "expected an expression, found ';'"));
    PURR_CHECK(has(reply, "\"line\":24"));
    PURR_CHECK(has(reply, "can't assign bool to float"));
}

PURR_TEST(lsp_complete_fields_after_dot)
{
    start();
    const char *reply = complete(GAME_TYPES "system Move(mut Body body)\n{\n    body.$\n}\n");
    PURR_CHECK(offers(reply, "position"));
    PURR_CHECK(offers(reply, "radius"));
    PURR_CHECK(!offers(reply, "halfSize"));
}

PURR_TEST(lsp_complete_chains_and_swizzles)
{
    start();
    const char *reply = complete(GAME_TYPES "system Move(mut Body body)\n{\n    var p = body.position.$\n}\n");
    PURR_CHECK(offers(reply, "x"));
    PURR_CHECK(offers(reply, "y"));
    PURR_CHECK(!offers(reply, "z"));
    PURR_CHECK(offers(reply, "xy") == false);
}

PURR_TEST(lsp_complete_input_edges)
{
    start();
    const char *reply = complete(GAME_TYPES "system Fire(PlayerInput input)\n{\n    if (input.fire.$) return;\n}\n");
    PURR_CHECK(offers(reply, "down"));
    PURR_CHECK(offers(reply, "up"));
}

PURR_TEST(lsp_borrowed_input_in_helpers)
{
    start();
    PURR_CHECK(offers(complete("input Keys { bool jump; }\nscene Main { }\nbool Pressed($) { return false; }\n"), "Keys"));
    PURR_CHECK(!offers(complete("input Keys { bool jump; }\nscene Main { }\nasync void Read($) { }\n"), "Keys"));
    PURR_CHECK(!offers(complete("input Keys { bool jump; }\nscene Main { }\nvoid Read(mut $) { }\n"), "Keys"));
    PURR_CHECK(!offers(complete("input Keys { bool jump; }\nscene Main { }\nvoid Read(out $) { }\n"), "Keys"));
    PURR_CHECK(!offers(complete("input Keys { bool jump; }\nscene Main { }\nextern bool Read($);\n"), "Keys"));
    const char *edges = complete("struct Buttons { bool fire; }\ninput Keys { Buttons buttons; }\nscene Main { }\n"
                                 "bool Pressed(Keys input) { return input.buttons.fire.$; }\n");
    PURR_CHECK(offers(edges, "down") && offers(edges, "up"));
    open_document("input Keys { bool jump; }\nscene Main { }\n"
                  "bool Pressed(Keys con$trols) { return controls.jump.down; }\n"
                  "system Check(Keys input) { if (Pressed(input)) Debug.Log(\"jump\"); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "Read-only input passed in by the caller"));
    PURR_CHECK(has(request("textDocument/hover"), "the current and previous tick"));
}

PURR_TEST(lsp_borrowed_asset_collections_in_helpers)
{
    start();
    open_document("scene Main { }\nint Count(List<Animation> val$ues) { return values.count; }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "List<Animation> values"));
    PURR_CHECK(!has(request("textDocument/hover"), "Read-only asset collection borrowed"));
    PURR_CHECK(offers(complete("scene Main { }\nint Count(List<Mesh<Vertex>> values) { return values.$; }\n"), "count"));
    PURR_CHECK(offers(complete("scene Main { }\nint Count(Map<string, Animation> values) { return values.$; }\n"), "TryGet"));
}

// Inside Sanitize, the input's fields are in scope; this machine's devices aren't.
PURR_TEST(lsp_sanitize)
{
    start();
    static const char program[] = "input PlayerInput\n{\n    float move;\n\n    Sample() { }\n\n"
                                  "    Sanitize()\n    {\n        move = Math.Clamp($, -1, 1);\n    }\n}\n"
                                  "scene Main { }\n";
    const char *reply = complete(program);
    PURR_CHECK(offers(reply, "move"));
    PURR_CHECK(!offers(reply, "Devices"));

    open_document("input PlayerInput\n{\n    float move;\n    Sani$tize() { move = Math.Clamp(move, -1, 1); }\n}\n"
         "scene Main { }\n");
    PURR_CHECK(has(sent[0], "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "Runs on every input before the simulation reads it"));

    open_document("input PlayerInput\n{\n    bool jump;\n    Sam$ple(Devices devices) { jump = devices.keyboard.space.pressed; }\n}\n"
         "scene Main { }\n");
    PURR_CHECK(has(sent[0], "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "Builds the player's input from this machine's `Devices`"));
}

static const char *format_reply(const char *text);
static const char *request_at(const char *uri, const char *method, int line, int character, const char *extra);

PURR_TEST(lsp_input_prediction)
{
    start();
    const char *fields = complete("local singleton Menu { bool open; }\ninput Keys\n{\n"
                                  "    [DontExtrapolate] bool jump;\n    float move;\n"
                                  "    Sample(Menu menu) { jump = menu.open; }\n"
                                  "    Extrapolate()\n    {\n        mut var amount = move;\n        amount = $\n    }\n}\nscene Main { }\n");
    PURR_CHECK(offers(fields, "jump") && offers(fields, "move") && offers(fields, "amount"));
    PURR_CHECK(!offers(fields, "menu") && !offers(fields, "Devices"));
    PURR_CHECK(offers(complete("input Keys\n{\n    [$] bool jump;\n}\nscene Main { }\n"), "DontExtrapolate"));
    PURR_CHECK(offers(complete("input Keys\n{\n    [$] float2 look;\n}\nscene Main { }\n"), "Accumulate"));
    PURR_CHECK(!offers(complete("input Keys\n{\n    bool jump;\n    Extrapolate($) { }\n}\nscene Main { }\n"), "Devices"));
    PURR_CHECK(!offers(complete("input Keys\n{\n    int luck;\n    Extrapolate() { luck = Random.$; }\n}\nscene Main { }\n"), "NextInt"));
    open_document("float Fade(float value) { return value * 0.5; }\n"
                  "input Keys\n{\n    [DontExtrapolate] bool jump;\n    float move;\n"
                  "    Extra$polate() { jump = false; move = Fade(move); }\n}\nscene Main { }\n");
    PURR_CHECK(has(sent[0], "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "Adjusts the previous input when a client guesses a future tick"));
    PURR_CHECK(has(request("textDocument/documentSymbol"), "\"name\":\"Extrapolate\",\"detail\":\"Extrapolate()\",\"kind\":6"));
    const char *implementation = request_at("file:///test.purr", "textDocument/implementation", 1, 7, "");
    PURR_CHECK(has(implementation, "\"line\":5,\"character\":4"));
    const char *hierarchy = request("textDocument/prepareCallHierarchy");
    PURR_CHECK(has(hierarchy, "\"name\":\"Extrapolate\""));
    open_document("input Keys\n{\n    [Dont$Extrapolate] bool jump;\n}\nscene Main { }\n");
    PURR_CHECK(has(request("textDocument/hover"), "declared default on guessed ticks"));
    open_document("input Keys\n{\n    [Accu$mulate] float2 look;\n}\nscene Main { }\n");
    PURR_CHECK(has(request("textDocument/hover"), "until a tick takes it"));
}

PURR_TEST(lsp_tracked_transform)
{
    start();
    PURR_CHECK(offers(complete("input Rig\n{\n    [$] TrackedTransform head;\n}\nscene Main { }\n"), "Precision"));
    PURR_CHECK(offers(complete("input Rig\n{\n    TrackedTransform head;\n}\nscene Main { }\n"
                               "[Tick]\nsystem Go(Rig rig) { var at = rig.head.$; }\n"), "rotation"));
    PURR_CHECK(offers(complete("input Rig\n{\n    Track$\n}\nscene Main { }\n"), "TrackedTransform"));
    open_document("input Rig\n{\n    [Preci$sion(0.001)] TrackedTransform head;\n}\nscene Main { }\n");
    PURR_CHECK(has(sent[0], "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "metres a step"));
    open_document("input Rig\n{\n    Tracked$Transform head;\n}\nscene Main { }\n");
    PURR_CHECK(has(request("textDocument/hover"), "a headset, a hand"));
}

// Response builders are temporary; repeated requests keep the same JSON,
// and later requests must still be able to read the existing analysis.
static void check_repeat_at(const char *uri, const char *method, const int line, const int character, const char *extra)
{
    jbuf expected = {0};
    jb_put(&expected, request_at(uri, method, line, character, extra));
    for (int i = 0; i < 3; i++) {
        PURR_CHECK(strcmp(expected.data, request_at(uri, method, line, character, extra)) == 0);
    }
    jb_free(&expected);
}

static void check_repeat_lenses(const char *uri)
{
    check_repeat_at(uri, "textDocument/codeLens", 0, 0, "");
}
static const char *actions_at(int line);

// [Clamp], [Min] and [Max] on input fields: completion, and formatting.
PURR_TEST(lsp_field_attributes)
{
    start();
    const char *names = complete("input PlayerInput\n{\n    [$] float move;\n}\nscene Main { }\n");
    PURR_CHECK(offers(names, "Clamp") && offers(names, "Min") && offers(names, "Max") && offers(names, "Absolute"));
    PURR_CHECK(!offers(names, "Before"));
    const char *roles = complete("component Body\n{\n    [$] float2 position;\n}\nscene Main { }\n");
    PURR_CHECK(offers(roles, "Position") && offers(roles, "Rotation"));
    const char *bounds = complete("input PlayerInput\n{\n    [Clamp(float2(0, 0), $)] float2 aim;\n}\nscene Main { }\n");
    PURR_CHECK(offers(bounds, "Math") && offers(bounds, "float2"));

    static const char messy[] = "input PlayerInput\n{\n[Clamp(-1,1)]float move;\n    [Min(0),Max(3)]   int gear;\n}\n"
                                "scene Main { }\n";
    static const char expected[] = "input PlayerInput\n{\n    [Clamp(-1, 1)] float move;\n    [Min(0), Max(3)] int gear;\n}\n"
                                   "scene Main { }\n";
    open_document(messy);
    PURR_CHECK(has(sent[0], "\"diagnostics\":[]"));
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
}

PURR_TEST(lsp_complete_builtin_owners)
{
    start();
    const char *math = complete(GAME_TYPES "system S(mut Body body)\n{\n    body.radius = Math.$\n}\n");
    PURR_CHECK(offers(math, "Sin"));
    PURR_CHECK(offers(math, "PI"));
    PURR_CHECK(offers(math, "Normalize"));
    PURR_CHECK(!offers(math, "NormalizeSafe"));

    PURR_CHECK(has(math, "Clamp(${1:x}, ${2:a}, ${3:b})"));

    const char *debug = complete(GAME_TYPES "view V(Body body)\n{\n    Debug.$\n}\n");
    PURR_CHECK(offers(debug, "Log") && offers(debug, "Assert"));
    PURR_CHECK(has(debug, "Log(${1:text})"));
    PURR_CHECK(!offers(debug, "Sin"));

    const char *color = complete(GAME_TYPES "extern void Show(float2 center, float radius, Color color);\n"
                                            "view V(Body body)\n{\n    Show(body.position, 1, Color.$);\n}\n");
    PURR_CHECK(offers(color, "red"));
}

PURR_TEST(lsp_complete_in_systems_and_views)
{
    start();
    const char *system = complete(GAME_TYPES "system S(mut Body body)\n{\n    $\n}\n");
    PURR_CHECK(offers(system, "Spawn"));
    const char *view = complete(GAME_TYPES "view V(Body body)\n{\n    $\n}\n");
    PURR_CHECK(offers(view, "Body"));
}

PURR_TEST(lsp_complete_io_in_local_code)
{
    start();
    const char *reply = complete("local scene Main { }\nlocal event(EarlySpawned) Setup(with Main) { $ }\n");
    PURR_CHECK(offers(reply, "File") && offers(reply, "Directory") && offers(reply, "Application") && offers(reply, "Path"));
    reply = complete("scene Main { }\nevent(EarlySpawned) Setup(with Main) { $ }\n");
    PURR_CHECK(!offers(reply, "File") && !offers(reply, "Directory") && !offers(reply, "Application"));
    PURR_CHECK(offers(reply, "Path"));
    reply = complete("local scene Main { }\nlocal event(EarlySpawned) Setup(with Main) { File.$ }\n");
    PURR_CHECK(offers(reply, "ReadAllText") && offers(reply, "ReadAllBytes") && offers(reply, "WriteAllBytes"));
    PURR_CHECK(has(reply, "List<byte>"));
    PURR_CHECK(has(reply, "fails IOError"));
    reply = complete("local scene Main { }\nlocal event(EarlySpawned) Setup(with Main) { Application.$ }\n");
    PURR_CHECK(offers(reply, "persistentDataPath") && offers(reply, "temporaryCachePath"));
}

PURR_TEST(lsp_complete_names_in_scope)
{
    start();
    const char *reply = complete(GAME_TYPES "system S(Time time, mut Body body)\n{\n    var speed = 2.0;\n"
                                            "    if (true)\n    {\n        var inner = 1;\n    }\n    body.radius = $\n}\n");
    PURR_CHECK(offers(reply, "speed"));
    PURR_CHECK(offers(reply, "time"));
    PURR_CHECK(offers(reply, "body"));
    PURR_CHECK(!offers(reply, "inner"));
    PURR_CHECK(offers(reply, "float3"));
    PURR_CHECK(offers(reply, "Math"));
}

PURR_TEST(lsp_complete_in_constructor)
{
    start();
    const char *devices = complete("input PlayerInput\n{\n    float2 move;\n\n    Sample(Devices devices)\n    {\n"
                                   "        var keys = devices.$\n    }\n}\nscene Main { }\n");
    PURR_CHECK(offers(devices, "keyboard"));
    PURR_CHECK(offers(devices, "gamepad"));

    const char *keys = complete("input PlayerInput\n{\n    float2 move;\n\n    Sample(Devices devices)\n    {\n"
                                "        var keys = devices.keyboard;\n        if (keys.$\n    }\n}\nscene Main { }\n");
    PURR_CHECK(offers(keys, "space"));
    PURR_CHECK(offers(keys, "leftShift"));

    const char *params = complete("local singleton Menu { bool open; }\ninput PlayerInput\n{\n    float2 move;\n\n"
                                  "    Sample($)\n    {\n    }\n}\nscene Main { }\n");
    PURR_CHECK(offers(params, "Menu"));
    PURR_CHECK(offers(params, "Devices"));
    const char *names = complete("input PlayerInput\n{\n    float2 move;\n\n    Sample(Devices devices)\n    {\n        move = $\n"
                                 "    }\n}\nscene Main { }\n");
    PURR_CHECK(offers(names, "devices") && !offers(names, "Devices"));

    const char *view = complete("scene Main { }\nview Pause(Devices devices)\n{\n    if (devices.keyboard.$\n}\n");
    PURR_CHECK(offers(view, "escape"));
    PURR_CHECK(offers(view, "text"));
    PURR_CHECK(!offers(complete("scene Main { }\nview Pause()\n{\n    var keys = Devices.$\n}\n"), "keyboard"));
    PURR_CHECK(offers(complete("scene Main { }\nint Typed(Keyboard keys)\n{\n    return keys.$\n}\n"), "text"));
    PURR_CHECK(!offers(complete("input PlayerInput\n{\n    float2 move;\n\n    Sample(Devices devices)\n    {\n"
                                "        if (devices.keyboard.$\n    }\n}\nscene Main { }\n"),
                       "text"));
    PURR_CHECK(!offers(complete("scene Main { }\ncomponent Body { float x; }\n"
                                "system Move(Devices devices, mut Body body)\n{\n    body.x += devices.keyboard.$\n}\n"),
                       "text"));
    PURR_CHECK(offers(complete("scene Main { }\nview Chat(Devices devices)\n{\n    var n = devices.keyboard.text.$\n}\n"), "length"));
    open_document("scene Main { }\nlocal singleton Chat { string line; }\n"
                  "view Type(Devices devices, mut Chat chat)\n{\n    chat.line += devices.keyboard.te$xt;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *typed = request("textDocument/hover");
    PURR_CHECK(has(typed, "string text"));
    PURR_CHECK(has(typed, "The text typed or pasted since the last frame"));
    const char *system = complete("scene Main { }\ncomponent Body { float x; }\n"
                                  "system Move(Devices devices, mut Body body)\n{\n    body.x += devices.gamepad.$\n}\n");
    PURR_CHECK(offers(system, "leftStick"));
    const char *header = complete("scene Main { }\ncomponent Body { float x; }\nsystem Move($)\n{\n}\n");
    PURR_CHECK(offers(header, "Devices"));
}

PURR_TEST(lsp_complete_declarations_and_headers)
{
    start();
    const char *top = complete(GAME_TYPES "\n$");
    PURR_CHECK(offers(top, "component"));
    PURR_CHECK(offers(top, "view"));

    const char *header = complete(GAME_TYPES "system S($)\n{\n}\n");
    PURR_CHECK(offers(header, "mut"));
    PURR_CHECK(offers(header, "without"));
    PURR_CHECK(offers(header, "Body"));
    PURR_CHECK(offers(header, "Arena"));
    PURR_CHECK(offers(header, "PlayerInput"));

    const char *filter = complete(GAME_TYPES "system S(with $)\n{\n}\n");
    PURR_CHECK(offers(filter, "Body"));
    PURR_CHECK(!offers(filter, "Arena"));

    const char *name = complete(GAME_TYPES "system S(PlayerInput $)\n{\n}\n");
    PURR_CHECK(offers(name, "playerInput"));
}

PURR_TEST(lsp_complete_literal_fields)
{
    start();
    const char *reply = complete(GAME_TYPES "system S()\n{\n    Spawn(Body { $ });\n}\n");
    PURR_CHECK(offers(reply, "position"));
    PURR_CHECK(offers(reply, "radius"));
}

// What a function's or method's parameter can be, not an input's Sample's.
PURR_TEST(lsp_complete_routine_params)
{
    start();
#define TYPES "struct Stats { float health; }\nlocal singleton Menu { bool open; }\n" GAME_TYPES
    const char *function = complete(TYPES "void Heal($)\n{\n}\n");
    PURR_CHECK(offers(function, "mut") && offers(function, "int") && offers(function, "bool") && offers(function, "string"));
    PURR_CHECK(offers(function, "List") && offers(function, "Entity") && offers(function, "Stats") && offers(function, "Body"));
    PURR_CHECK(offers(function, "Action") && offers(function, "Keyboard"));
    PURR_CHECK(offers(function, "Menu") && offers(function, "Arena") && offers(function, "Session"));
    PURR_CHECK(!offers(function, "Grid2"));
    const char *after_mut = complete(TYPES "void Heal(mut $)\n{\n}\n");
    PURR_CHECK(offers(after_mut, "Stats") && offers(after_mut, "float2") && !offers(after_mut, "mut"));
    PURR_CHECK(!offers(after_mut, "Action"));
    PURR_CHECK(offers(after_mut, "Menu") && offers(after_mut, "Arena") && offers(after_mut, "Session"));
    PURR_CHECK(offers(complete(TYPES "async void Load(Stats s, $)\n{\n}\n"), "Arena"));
    PURR_CHECK(offers(complete(TYPES "void Heal(Stats $)\n{\n}\n"), "stats"));
#undef TYPES

    const char *method = complete("singleton Arena { int size; }\nlocal singleton Menu { bool open; }\n"
                                  "struct Stats\n{\n    float health;\n    bool Near($) { return true; }\n}\nscene Main { }\n");
    PURR_CHECK(offers(method, "mut") && offers(method, "bool") && offers(method, "string") && offers(method, "Entity"));
    PURR_CHECK(!offers(method, "Math") && !offers(method, "Action"));
    PURR_CHECK(offers(method, "Arena") && offers(method, "Menu") && offers(method, "Session"));
    PURR_CHECK(offers(complete("struct Stats\n{\n    float health;\n    mut void Set(mut $) { }\n}\nscene Main { }\n"), "float"));
    PURR_CHECK(offers(complete("local singleton Menu { bool open; }\ninput I\n{\n    bool fire;\n    Sample($) { }\n}\n"
                               "scene Main { }\n"),
                      "Menu"));
    PURR_CHECK(!offers(complete("local singleton Menu { bool open; }\ninput I\n{\n    bool fire;\n    Sanitize($) { }\n}\n"
                                "scene Main { }\n"),
                       "Menu"));
}

// Locals in bodies without braces: an else if's, a loop's, and its variable.
PURR_TEST(lsp_complete_locals_in_braceless_bodies)
{
    start();
    PURR_CHECK(offers(complete("scene Main { }\nsystem S()\n{\n    var a = 1;\n    if (a > 1) { }\n"
                               "    else if (a > 0)\n    {\n        var inner = 2;\n        var x = $\n    }\n}\n"),
                      "inner"));
#define PARTS "struct Part { float size; }\ncomponent Kit { List<Part> parts; }\nscene Main { }\nvoid Use(float size) { }\n"
    PURR_CHECK(offers(complete(PARTS "system S(Kit kit)\n{\n    foreach (var p in kit.parts) Use(p.$size);\n}\n"), "size"));
    PURR_CHECK(offers(complete(PARTS "system S(Kit kit)\n{\n    foreach (var p in kit.parts) Use(p.$)\n}\n"), "size"));
    PURR_CHECK(offers(complete(PARTS "system S(Kit kit)\n{\n    foreach (var p in kit.parts) Use($);\n}\n"), "p"));
    PURR_CHECK(offers(complete(PARTS "system S(Kit kit)\n{\n    for (var i = 0; i < 3; i++) Use($);\n}\n"), "i"));
    PURR_CHECK(offers(complete("singleton F { Grid2<int> cells; }\nscene Main { }\nvoid Use(int2 p) { }\n"
                               "system S(mut F f)\n{\n    parallel (var at in f.cells) Use($);\n}\n"),
                      "at"));
    PURR_CHECK(!offers(complete(PARTS "system S(Kit kit)\n{\n    foreach (var p in kit.parts) Use(1);\n    var x = $\n}\n"), "p"));
#undef PARTS
}

// The types a local can be, where a statement starts.
PURR_TEST(lsp_complete_statement_types)
{
    start();
    const char *system = complete("scene Main { }\nsystem S()\n{\n    $\n}\n");
    PURR_CHECK(offers(system, "bool") && offers(system, "string") && offers(system, "Entity") && offers(system, "List"));
    PURR_CHECK(!offers(system, "Grid2") && !offers(system, "LocalEntity"));
    PURR_CHECK(offers(complete("scene Main { }\nview V()\n{\n    $\n}\n"), "LocalEntity"));
    const char *value = complete("scene Main { }\nsystem S()\n{\n    var x = $\n}\n");
    PURR_CHECK(offers(value, "float3") && !offers(value, "bool") && !offers(value, "List"));
    const char *after_mut = complete("scene Main { }\nsystem S()\n{\n    mut $\n}\n");
    PURR_CHECK(offers(after_mut, "var") && offers(after_mut, "int") && offers(after_mut, "string"));
}

// Completion in the rest of the places that had none.
PURR_TEST(lsp_complete_more_places)
{
    start();
    const char *constant = complete("struct Stats { int armor; }\nenum Page { Title }\nconst $\nscene Main { }\n");
    PURR_CHECK(offers(constant, "int") && offers(constant, "string") && offers(constant, "Stats") && offers(constant, "Page"));
    PURR_CHECK(!offers(constant, "Entity") && !offers(constant, "List"));
    const char *error = complete("enum ParseError { Empty }\nint Parse(string t) fails $\nscene Main { }\n");
    PURR_CHECK(offers(error, "ParseError"));
    PURR_CHECK(offers(complete("enum E { A }\nstruct S\n{\n    int x;\n    int Get() fails $\n}\nscene Main { }\n"), "E"));

    const char *members = complete("const int FIRST = 3;\nconst float HALF = 0.5;\nenum Page\n{\n    Title,\n    $\n}\nscene Main { }\n");
    PURR_CHECK(!offers(members, "float3") && !offers(members, "Math") && !offers(members, "FIRST"));
    const char *value = complete("const int FIRST = 3;\nconst float HALF = 0.5;\nenum Page : byte\n{\n    Title = $\n}\nscene Main { }\n");
    PURR_CHECK(offers(value, "FIRST") && !offers(value, "HALF") && !offers(value, "float3"));

    PURR_CHECK(offers(complete("scene Main { }\nsystem S()\n{\n    foreach (var x $\n}\n"), "in"));
    PURR_CHECK(offers(complete("scene Main { }\nsystem S()\n{\n    foreach (var x i$\n}\n"), "in"));
#define FIELD "singleton F { Grid2<int> cells; }\nscene Main { }\n"
    const char *parallel = complete(FIELD "system S(mut F f)\n{\n    parallel (var at in f.cells $\n}\n");
    PURR_CHECK(offers(parallel, "by") && offers(parallel, "offset"));
    const char *offset = complete(FIELD "system S(mut F f)\n{\n    parallel (var at in f.cells by 2 $\n}\n");
    PURR_CHECK(!offers(offset, "by") && offers(offset, "offset"));
    PURR_CHECK(!offers(complete(FIELD "system S(mut F f)\n{\n    parallel (var at in f.cells by $\n}\n"), "offset"));
#undef FIELD

    PURR_CHECK(offers(complete("singleton F { Grid2<int> cells = $ }\nscene Main { }\n"), "Grid2"));
    PURR_CHECK(!offers(complete("singleton F { int cells = $ }\nscene Main { }\n"), "Grid2"));
    PURR_CHECK(!offers(complete("struct S\n{\n    $\n}\nscene Main { }\n"), "Grid2"));
}

// Pure functions: hover says what the checker worked out, and why not when it isn't
PURR_TEST(lsp_pure_functions)
{
    start();
    open_document(GAME_TYPES "float Area(Body body)\n{\n    return body.radius * body.radius * 3.14;\n}\n"
                             "system Grow(mut Body body)\n{\n    body.radius = Ar$ea(body) + Area(body);\n}\n");
    const char *pure = request("textDocument/hover");
    PURR_CHECK(has(pure, "float Area(Body body)"));
    PURR_CHECK(has(pure, "Pure: its result depends only on its arguments"));

    open_document(GAME_TYPES "cached float Area(Body body)\n{\n    return body.radius * body.radius * 3.14;\n}\n"
                             "system Grow(mut Body body)\n{\n    body.radius = Ar$ea(body);\n}\n");
    const char *cached = request("textDocument/hover");
    PURR_CHECK(has(cached, "cached float Area(Body body)"));
    PURR_CHECK(has(cached, "Pure and cached"));

    open_document(GAME_TYPES "int Roll(int sides)\n{\n    return Random.NextInt(sides);\n}\n"
                             "int Twice(int sides)\n{\n    return Roll(sides) * 2;\n}\n"
                             "system Grow(mut Body body)\n{\n    body.radius = Tw$ice(6);\n}\n");
    const char *impure = request("textDocument/hover");
    PURR_CHECK(has(impure, "Not pure: it calls 'Roll', which isn't pure"));

    // On a cached function that isn't pure, the error says what makes it so, and the hover too
    open_document(GAME_TYPES "cached int Ro$ll(int sides)\n{\n    return Random.NextInt(sides);\n}\n");
    PURR_CHECK(has(last_sent(), "'Roll' is cached, but it isn't pure: it rolls with Random"));
    const char *refused = request("textDocument/hover");
    PURR_CHECK(has(refused, "Not pure: it rolls with Random"));

    // The word still names a parameter or a local, and is offered where a declaration starts
    open_document(GAME_TYPES "float Half(float cached)\n{\n    return cached * 0.5;\n}\n"
                             "system Grow(mut Body body)\n{\n    var cached = Half(body.radius);\n    body.radius = cac$hed;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "cached"));
}

PURR_TEST(lsp_hover)
{
    start();
    open_document(GAME_TYPES "system Move(mut Body body)\n{\n    body$.radius = 1;\n}\n");
    const char *param = request("textDocument/hover");
    PURR_CHECK(has(param, "mut Body body"));

    open_document(GAME_TYPES "system Move(mut B$ody body)\n{\n}\n");
    const char *type = request("textDocument/hover");
    PURR_CHECK(has(type, "component Body"));
    PURR_CHECK(has(type, "float radius = 10;"));
    check_repeat_at("file:///test.purr", "textDocument/hover", cursor_line, cursor_character, "");
    PURR_CHECK(count(request_with("textDocument/references", "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 3);

    open_document(GAME_TYPES "view V(Body body)\n{\n    Debug.Lo$g($$\"at {body.position}\");\n}\n");
    const char *function = request("textDocument/hover");
    PURR_CHECK(has(function, "Debug.Log(string text)"));
    PURR_CHECK(has(function, "Logs a line."));

    open_document(GAME_TYPES "view V(Body body)\n{\n    Debug.Assert(Math.Per$lin(body.position) < 2);\n}\n");
    const char *noise = request("textDocument/hover");
    PURR_CHECK(has(noise, "Math.Perlin(float2 point, int seed = 0) -> float"));
    PURR_CHECK(has(noise, "Smooth Perlin noise from -1 to 1"));

    open_document(GAME_TYPES "system Move(mut Body body)\n{\n    body.position = Math.Nor$malize(body.position);\n}\n");
    const char *normalize = request("textDocument/hover");
    PURR_CHECK(has(normalize, "Math.Normalize(float2 vector)"));
    PURR_CHECK(has(normalize, "or zero if it is too short"));
    PURR_CHECK(has(normalize, "or the identity if it is too short"));

    open_document(GAME_TYPES "system Move(mut Body body, Time time)\n{\n    body.radius = time.t$ * time.tickRate;\n}\n");
    const char *seconds = request("textDocument/hover");
    PURR_CHECK(has(seconds, "float t") && has(seconds, "The seconds since the match started: `tick * dt`"));
    const char *time = complete(GAME_TYPES "system Move(mut Body body, Time time)\n{\n    body.radius = time.$\n}\n");
    PURR_CHECK(offers(time, "dt") && offers(time, "tick") && offers(time, "t") && offers(time, "tickRate"));
    PURR_CHECK(has(time, "The ticks in a second") && has(time, "The length of a tick in seconds"));
}

PURR_TEST(lsp_definition)
{
    start();
    open_document(GAME_TYPES "system Move(mut Body body)\n{\n    bo$dy.radius = 1;\n}\n");
    const char *param = request("textDocument/definition");
    PURR_CHECK(has(param, "\"range\":{\"start\":{\"line\":22,\"character\":21}"));

    open_document(GAME_TYPES "system Move(mut Body body)\n{\n    body.rad$ius = 1;\n}\n");
    const char *field = request("textDocument/definition");
    PURR_CHECK(has(field, "\"range\":{\"start\":{\"line\":3,\"character\":10}"));
}

// The line a definition reply points at, read from the file it names ("" if none).
static const char *definition_line(void)
{
    static char text[512];
    text[0] = '\0';
    const json *reply = json_parse(last_sent(), strlen(last_sent()));
    const char *uri = json_str(json_path(reply, "result", "uri", NULL));
    const int line = json_int(json_path(reply, "result", "range", "start", "line", NULL), -1);
    if (uri && strncmp(uri, "file://", 7) == 0 && line >= 0) {
        const char *encoded = uri + 7;
        if (encoded[0] == '/' && encoded[2] == ':') encoded++; // file:///D:/... on Windows
        // A space in it is %20 (a checkout under "PurrNet Org")
        char path[1024];
        size_t n = 0;
        for (; *encoded && n + 1 < sizeof path; encoded++) {
            if (encoded[0] == '%' && encoded[1] && encoded[2]) {
                const char hex[3] = {encoded[1], encoded[2], 0};
                path[n++] = (char)strtol(hex, NULL, 16);
                encoded += 2;
            } else path[n++] = *encoded;
        }
        path[n] = '\0';
        FILE *f = fopen(path, "rb");
        for (int l = 0; f && l <= line && fgets(text, sizeof text, f); l++) {
        }
        if (f) fclose(f);
    }
    json_release();
    return text;
}

static const char *c_definition(const char *marked)
{
    open_document(marked);
    request("textDocument/definition");
    return definition_line();
}

// Mesh data: the built-in Vertex and Vertex3 in literals and as parameter types, and lists of them passed to C.
PURR_TEST(lsp_meshes)
{
    start();
#define MESH_TYPES                                                                 \
    "scene Main { }\n"                                                             \
    "extern void Paint(List<Vertex> corners, List<int> faces, Color tint);\n"      \
    "local singleton Art\n{\n    Grid2<Color> pixels = Grid2(4, 4);\n    List<Vertex> corners;\n}\n"
    open_document(MESH_TYPES "view V(mut Art art)\n{\n    art.corners.Add(Vertex { position = float2(1, 2) });\n"
                             "    var far = Vertex3 { position = float3(1, 2, 3) };\n"
                             "    Paint(art.corners, [0, 0, 0], Color.red);\n"
                             "    Debug.Log($$\"{far.position} {art.pixels.size}\");\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    const char *corner = complete(MESH_TYPES "view V(Art art)\n{\n    var v = Vertex { $ };\n}\n");
    PURR_CHECK(offers(corner, "position") && offers(corner, "uv") && offers(corner, "color"));
    const char *corner3 = complete(MESH_TYPES "view V(Art art)\n{\n    var v = Vertex3 { $ };\n}\n");
    PURR_CHECK(offers(corner3, "position") && offers(corner3, "uv") && offers(corner3, "color"));
    const char *param = complete(MESH_TYPES "extern void Trace($);\n");
    PURR_CHECK(offers(param, "Vertex") && offers(param, "Vertex3"));
    const char *purr_param = complete(MESH_TYPES "void Trace($) { }\n");
    PURR_CHECK(offers(purr_param, "Vertex") && offers(purr_param, "Vertex3"));

    open_document(MESH_TYPES "view V(Art art)\n{\n    Pa$int(art.corners, [0, 1, 2], Color.red);\n}\n");
    const char *paint = request("textDocument/hover");
    PURR_CHECK(has(paint, "extern void Paint(List<Vertex> corners, List<int> faces, Color tint)"));
    PURR_CHECK(has(paint, "C function `Paint`, defined in the game's C files or libraries."));
    open_document(MESH_TYPES "view V(Art art)\n{\n    Paint(art.corners, $\n}\n");
    const char *faces = request("textDocument/signatureHelp");
    PURR_CHECK(has(faces, "\"label\":\"extern void Paint(List<Vertex> corners, List<int> faces, Color tint)\""));
    PURR_CHECK(has(faces, "\"activeSignature\":0,\"activeParameter\":1"));
    PURR_CHECK(has(faces, "{\"label\":[40,55]}"));
    open_document(MESH_TYPES "view V(Art art)\n{\n    Paint(art.corners, [0, 1, 2], $\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "\"activeSignature\":0,\"activeParameter\":2"));
    open_document(MESH_TYPES "view V(Art art)\n{\n    Paint([Vertex { position = float2(1, 2) }], $\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "\"activeSignature\":0,\"activeParameter\":1"));
    open_document(MESH_TYPES "view V(Art art)\n{\n    Paint($\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "\"activeSignature\":0,\"activeParameter\":0"));
#undef MESH_TYPES
}

// Levels of detail: [LOD] before a mesh asset, and [BlendShapes] and [Parts] beside it.
PURR_TEST(lsp_levels_of_detail)
{
    start();
    const char *offered = complete("[$] asset Mesh<Vertex3> rock = \"art/rock.glb\";\nscene Main { }\n");
    PURR_CHECK(offers(offered, "LOD") && offers(offered, "BlendShapes") && offers(offered, "Parts"));
    open_document("[LO$D] component Rock { float3 position; }\nscene Main { }\n");
    PURR_CHECK(has(last_sent(), "LOD only works on a mesh asset, not 'Rock'"));
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "[LOD]") && has(hover, "(levels of detail) when the game is built"));
    PURR_CHECK(has(hover, "[LOD(2)]") && has(hover, "multiplies the error allowed"));
    open_document("[Lod] component Rock { float3 position; }\nscene Main { }\n");
    PURR_CHECK(has(last_sent(), "unknown attribute 'Lod'") && has(last_sent(), "did you mean 'LOD'?"));
    // [BlendShapes], beside them: offered, explained, refused off an asset, suggested for a misspelling.
    open_document("[BlendSha$pes(\"jaw*\")] component Face { float x; }\nscene Main { }\n");
    PURR_CHECK(has(last_sent(), "BlendShapes only works on a SkinnedMesh asset"));
    hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "[BlendShapes(") && has(hover, "`*` is any text") && has(hover, "keeps none"));
    open_document("[BlendShape(\"jaw*\")] component Face { float x; }\nscene Main { }\n");
    PURR_CHECK(has(last_sent(), "did you mean 'BlendShapes'?"));
    // [Parts] the same way
    open_document("[Par$ts(\"Body*\")] component Body { float x; }\nscene Main { }\n");
    PURR_CHECK(has(last_sent(), "Parts only works on a SkinnedMesh asset"));
    hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "[Parts(") && has(hover, "node with a mesh") && has(hover, "every bone is"));
    open_document("[Part(\"Body*\")] component Body { float x; }\nscene Main { }\n");
    PURR_CHECK(has(last_sent(), "did you mean 'Parts'?"));
}

// Calls listed with commas before one block: one to a line, each starting where the first does, the brace under them.
PURR_TEST(lsp_format_stacked_calls)
{
    start();
    static const char messy[] = "scene Main { }\nview V()\n{\nShow.Faded(Mode.Add), Show.Tinted(Color.red),\n"
                                "        Show.Clipped(Rect(0, 0, 4, 4)) {\nShow.Box(float2(0, 0), float2(1, 1), Color.red);\n}\n"
                                "    Menu.Area(Side.Middle),\nMenu.Disabled(true)\n{\nMenu.Label(\"a\");\n}\n}\n";
    static const char expected[] = "scene Main { }\nview V()\n{\n    Show.Faded(Mode.Add),\n    Show.Tinted(Color.red),\n"
                                   "    Show.Clipped(Rect(0, 0, 4, 4))\n    {\n"
                                   "        Show.Box(float2(0, 0), float2(1, 1), Color.red);\n    }\n"
                                   "    Menu.Area(Side.Middle),\n    Menu.Disabled(true)\n    {\n"
                                   "        Menu.Label(\"a\");\n    }\n}\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
    PURR_CHECK(has(format_reply(expected), "\"result\":[]"));
    static const char others[] = "scene Main { }\ncomponent Body { float2 position; float radius; }\nevent(EarlySpawned) Setup(with Main)\n{\n"
                                 "    Spawn(Body { position = float2(1, 2), radius = Math.Abs(1) });\n"
                                 "    var far = Math.Max(Math.Abs(1),\n        2);\n}\n";
    PURR_CHECK(has(format_reply(others), "\"result\":[]"));
}

// Color.none, the color that stands for one left out.
PURR_TEST(lsp_color_none)
{
    start();
#define COLOR_VIEW(body) "scene Main { }\nview V()\n{\n" body "\n}\n"
    PURR_CHECK(offers(complete(COLOR_VIEW("    var c = Color.$")), "none"));
    open_document(COLOR_VIEW("    var c = Color.no$ne;"));
    PURR_CHECK(has(request("textDocument/hover"), "Use it where a color is optional"));
#undef COLOR_VIEW
}

static const char *hover_at(const int line, const int character)
{
    return request_at("file:///test.purr", "textDocument/hover", line, character, "");
}

static const char *rename_at(const int line, const int character, const char *name)
{
    char extra[96];
    snprintf(extra, sizeof extra, "\"newName\":\"%s\"", name);
    return request_at("file:///test.purr", "textDocument/rename", line, character, extra);
}

// `frag` and `vert` name parameters and locals like any other word.
PURR_TEST(lsp_frag_and_vert_as_names)
{
    start();
    open_document("scene Main { }\nint Twice(int frag)\n{\n    var vert = frag * 2;\n    return vert;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(hover_at(1, 15), "int frag") && has(hover_at(3, 9), "int vert"));
}

// Whether the diagnostics just published have one over `length` characters
// from (line, character), with LSP severity (error 1, warning 2, information 3), that starts with `message`.
static bool diagnosed(const int line, const int character, const int length, const int severity, const char *message)
{
    char start[512];
    snprintf(start, sizeof start,
             "{\"range\":{\"start\":{\"line\":%d,\"character\":%d},\"end\":{\"line\":%d,\"character\":%d}},\"severity\":%d,"
             "\"source\":\"purrc\",\"message\":\"%s",
             line, character, line, character + length, severity, message);
    return has(last_sent(), start);
}

// The type of what's at the cursor, and an event's or the input's code.
PURR_TEST(lsp_type_definition_and_implementation)
{
    start();
    open_document(GAME_TYPES "system Move(mut Body body)\n{\n    bo$dy.radius = 1;\n}\n");
    PURR_CHECK(has(request("textDocument/typeDefinition"), "\"range\":{\"start\":{\"line\":0,\"character\":10}"));
    open_document("struct Part { float size; }\ncomponent Kit { List<Part> parts; }\nscene Main { }\n"
                  "system S(Kit kit)\n{\n    var n = kit.pa$rts.count;\n}\n");
    PURR_CHECK(has(request("textDocument/typeDefinition"), "\"range\":{\"start\":{\"line\":0,\"character\":7}"));
    open_document(GAME_TYPES "system Move(mut Body body)\n{\n    body.rad$ius = 1;\n}\n");
    PURR_CHECK(has(request("textDocument/typeDefinition"), "\"result\":null"));

    open_document(GAME_TYPES "event Hit\n{\n    int damage = 1;\n}\n\nsystem Strike(with Body)\n{\n"
                  "    this.Send(Hit { damage = 2 });\n}\n\nevent(Hit hit) TakeHit(mut Body body)\n{\n"
                  "    body.radius -= hit.damage;\n}\n\nevent(EarlySpawned) Grow(mut Body body)\n{\n    body.radius += 1;\n}\n");
    const char *handlers = request_at("file:///test.purr", "textDocument/implementation", 22, 7, "");
    PURR_CHECK(has(handlers, "\"range\":{\"start\":{\"line\":32,\"character\":15}"));
    const char *spawned = request_at("file:///test.purr", "textDocument/implementation", 37, 8, "");
    PURR_CHECK(has(spawned, "{\"line\":18,\"character\":20}") && has(spawned, "{\"line\":37,\"character\":20}"));
    open_document(GAME_TYPES "event Hit\n{\n    int damage = 1;\n}\n\nsystem Strike(with Body)\n{\n"
                  "    this.Send(Hit { damage = 2 });\n}\n\nevent(Hit hit) TakeHit(mut Body body)\n{\n"
                  "    body.radius -= hit.damge;\n}\n");
    PURR_CHECK(has(last_sent(), "\"severity\":1"));
    const char *broken = request_at("file:///test.purr", "textDocument/implementation", 22, 7, "");
    PURR_CHECK(has(broken, "\"range\":{\"start\":{\"line\":32,\"character\":15}"));
    open_document("input Ke$ys\n{\n    bool fire;\n    Sample() { }\n    Sanitize() { }\n}\nscene Main { }\n");
    const char *input = request("textDocument/implementation");
    PURR_CHECK(has(input, "{\"start\":{\"line\":3,\"character\":4},\"end\":{\"line\":3,\"character\":10}}"));
    PURR_CHECK(has(input, "{\"start\":{\"line\":4,\"character\":4},\"end\":{\"line\":4,\"character\":12}}"));
}

#define CALLS                                                                                                     \
    "struct Stats\n{\n    float health = 100;\n    mut void Hurt(float amount) { health -= amount; }\n}\n"    \
    "component Unit { Stats stats; }\n"                                                                           \
    "float Heal(mut Stats stats, float amount)\n{\n    stats.Hurt(-amount);\n    return stats.health;\n}\n"        \
    "scene Main { }\n"                                                                                            \
    "system Fight(mut Unit unit)\n{\n    Heal(unit.stats, 1);\n    Heal(unit.stats, 2);\n    unit.stats.Hurt(1);\n}\n"

// Who calls a function, and what a system calls.
PURR_TEST(lsp_call_hierarchy)
{
    start();
    open_document(CALLS);
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 0, 0, ""), "\"result\":null"));
    const char *item = request_at("file:///test.purr", "textDocument/prepareCallHierarchy", 15, 5, "");
    PURR_CHECK(has(item, "{\"name\":\"Heal\",\"kind\":12,\"detail\":\"float Heal(mut Stats stats, float amount)\""));
    PURR_CHECK(has(item, "\"selectionRange\":{\"start\":{\"line\":6,\"character\":6},\"end\":{\"line\":6,\"character\":10}}"));

    clear_sent();
    handle("{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"callHierarchy/incomingCalls\",\"params\":{\"item\":{\"name\":\"Heal\","
           "\"kind\":12,\"uri\":\"file:///test.purr\",\"range\":{\"start\":{\"line\":6,\"character\":0},\"end\":"
           "{\"line\":10,\"character\":1}},\"selectionRange\":{\"start\":{\"line\":6,\"character\":6},\"end\":"
           "{\"line\":6,\"character\":10}}}}}");
    PURR_CHECK(has(last_sent(), "{\"from\":{\"name\":\"Fight\",\"kind\":12"));
    PURR_CHECK(count(last_sent(), "\"from\":") == 1 && count(last_sent(), "\"character\":4},\"end\":{\"line\":") == 2);

    clear_sent();
    handle("{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"callHierarchy/outgoingCalls\",\"params\":{\"item\":{\"name\":\"Fight\","
           "\"kind\":12,\"uri\":\"file:///test.purr\",\"range\":{\"start\":{\"line\":12,\"character\":0},\"end\":"
           "{\"line\":17,\"character\":1}},\"selectionRange\":{\"start\":{\"line\":12,\"character\":7},\"end\":"
           "{\"line\":12,\"character\":12}}}}}");
    PURR_CHECK(has(last_sent(), "{\"to\":{\"name\":\"Heal\"") && has(last_sent(), "{\"to\":{\"name\":\"Hurt\",\"kind\":6"));
    PURR_CHECK(count(last_sent(), "\"to\":") == 2);
    check_repeat_at("file:///test.purr", "textDocument/prepareCallHierarchy", 15, 5, "");
    check_repeat_at("file:///test.purr", "callHierarchy/incomingCalls", 6, 6,
                    "\"item\":{\"uri\":\"file:///test.purr\",\"selectionRange\":{\"start\":{\"line\":6,\"character\":6}}}");
    check_repeat_at("file:///test.purr", "callHierarchy/outgoingCalls", 12, 7,
                    "\"item\":{\"uri\":\"file:///test.purr\",\"selectionRange\":{\"start\":{\"line\":12,\"character\":7}}}");
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 6, 6, ""), "float Heal(mut Stats stats, float amount)"));
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 6, 6,
                                "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 3);

    open_document("float Twice(float x) { return x * 2; }\ninput Keys\n{\n    float aim;\n    Sample() { aim = Twice(1); }\n}\n"
                  "scene Main { }\n");
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/prepareCallHierarchy", 4, 5, ""), "{\"name\":\"Sample\",\"kind\":6"));
    clear_sent();
    handle("{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"callHierarchy/incomingCalls\",\"params\":{\"item\":{\"name\":\"Twice\","
           "\"kind\":12,\"uri\":\"file:///test.purr\",\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":"
           "{\"line\":0,\"character\":38}},\"selectionRange\":{\"start\":{\"line\":0,\"character\":6},\"end\":"
           "{\"line\":0,\"character\":11}}}}}");
    PURR_CHECK(has(last_sent(), "{\"from\":{\"name\":\"Sample\",\"kind\":6,\"detail\":\"input Keys\""));
}

// Built-ins lead to their C definitions in the engine headers.
PURR_TEST(lsp_definition_in_c)
{
    start();
#define IN_SYSTEM(code) GAME_TYPES "system S(mut Body body, Time time)\n{\n    " code "\n}\n"
#define IN_VIEW(code) GAME_TYPES "view V(Body body)\n{\n    " code "\n}\n"
    PURR_CHECK(has(c_definition(IN_VIEW("Debug.Log($$\"{body.radius} {Color.r$ed}\");")), "#define PURR_COLOR_RED"));
    PURR_CHECK(has(c_definition(IN_SYSTEM("body.radius = Ma$th.Sin(body.radius);")), "#pragma once"));
    PURR_CHECK(has(c_definition(IN_SYSTEM("body.radius = Math.S$in(body.radius);")), "purr_sin_f("));
    PURR_CHECK(has(c_definition(IN_SYSTEM("body.position = Math.S$in(body.position);")), "PURR_MAP1(float, f, sin, f)"));
    PURR_CHECK(has(c_definition(IN_SYSTEM("body.position = Math.Nor$malize(body.position);")), "purr_normalize_f##N("));
    PURR_CHECK(has(c_definition(IN_SYSTEM("body.radius = Math.D$ot(float3(1), float3(2));")), "purr_dot_f3("));
    PURR_CHECK(has(c_definition(IN_SYSTEM("body.radius = Math.P$I;")), "#define PURR_PI_F"));
    PURR_CHECK(has(c_definition(IN_SYSTEM("var q = quaternion.ident$ity;")), "purr_identity_q(void)"));
    PURR_CHECK(has(c_definition(IN_SYSTEM("flo$at3 v = float3(1);")), "typedef struct purr_float3"));
    PURR_CHECK(has(c_definition(IN_SYSTEM("body.radius = body.position.x$;")), "typedef struct purr_float2 { float x"));
    PURR_CHECK(has(c_definition(IN_SYSTEM("var c = Color.red.g$;")), "float r, g, b, a;"));
    PURR_CHECK(strcmp(c_definition(GAME_TYPES "system S(Ti$me time) { }\n"), "") == 0);

    // This machine's files and paths are purr/io.h's: an owner leads to the header, a function to its declaration there
    PURR_CHECK(has(c_definition(IN_SYSTEM("body.radius = Ma$th.Sin(body.radius);")), "#pragma once"));
    PURR_CHECK(has(last_sent(), "/purr/math.h\""));
    PURR_CHECK(has(c_definition(IN_VIEW("if (Fi$le.Exists(\"a.txt\")) Debug.Log($$\"{body.radius}\");")), "#pragma once"));
    PURR_CHECK(has(last_sent(), "/purr/io.h\""));
    PURR_CHECK(has(c_definition(IN_VIEW("if (File.Exi$sts(\"a.txt\")) Debug.Log($$\"{body.radius}\");")), "purr_file_exists("));
    PURR_CHECK(has(last_sent(), "/purr/io.h\""));
    PURR_CHECK(has(c_definition(IN_VIEW("Debug.Log($$\"{body.radius}\" + Pa$th.GetFileName(\"a/b.txt\"));")), "#pragma once"));
    PURR_CHECK(has(last_sent(), "/purr/io.h\""));
    PURR_CHECK(has(c_definition(IN_VIEW("Debug.Log($$\"{body.radius}\" + Path.GetFile$Name(\"a/b.txt\"));")), "purr_path_get_file_name("));

    static const char constructor[] = "input PlayerInput\n{\n    bool fire;\n\n    Sample(Devices devices)\n    {\n"
                                      "        var keys = devices.key$board;\n        fire = keys.space.pressed;\n    }\n}\n"
                                      "scene Main { }\n";
    PURR_CHECK(has(c_definition(constructor), "purr_keyboard keyboard;"));
    static const char key[] = "input PlayerInput\n{\n    bool fire;\n\n    Sample(Devices devices)\n    {\n"
                              "        var keys = devices.keyboard;\n        fire = keys.spa$ce.pressed;\n    }\n}\n"
                              "scene Main { }\n";
    PURR_CHECK(has(c_definition(key), "X(space)"));
    static const char button[] = "input PlayerInput\n{\n    bool fire;\n\n    Sample(Devices devices)\n    {\n"
                                 "        fire = devices.mouse.left.pre$ssed;\n    }\n}\nscene Main { }\n";
    PURR_CHECK(has(c_definition(button), "bool pressed;"));
    static const char devices[] = "input PlayerInput\n{\n    bool fire;\n\n    Sample(Devi$ces devices)\n    {\n"
                                  "        fire = devices.mouse.left.pressed;\n    }\n}\nscene Main { }\n";
    PURR_CHECK(has(c_definition(devices), "typedef struct purr_devices"));
#undef IN_SYSTEM
#undef IN_VIEW
}

PURR_TEST(lsp_symbols)
{
    start();
    open_document(GAME_TYPES "view DrawBodies(Body body) { }\n");
    const char *reply = request("textDocument/documentSymbol");
    PURR_CHECK(has(reply, "\"name\":\"Body\""));
    PURR_CHECK(has(reply, "\"name\":\"radius\""));
    PURR_CHECK(has(reply, "\"name\":\"DrawBodies\",\"detail\":\"view\""));
    check_repeat_at("file:///test.purr", "textDocument/documentSymbol", 0, 0, "");
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 0, 10, ""), "component Body"));
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 0, 10,
                                "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 3);
}

PURR_TEST(lsp_semantic_tokens)
{
    start();
    open_document(GAME_TYPES);
    const char *reply = request("textDocument/semanticTokens/full");
    // `Body` on line 0, column 10: a struct (2), declared (1).
    PURR_CHECK(has(reply, "\"data\":[0,10,4,2,1,"));
    check_repeat_at("file:///test.purr", "textDocument/semanticTokens/full", 0, 0, "");
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 0, 10, ""), "component Body"));
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 0, 10,
                                "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 2);

    // Columns count UTF-16 units: `é` is two bytes but one unit.
    open_document("/* \xC3\xA9 */ component Body { float x; }\nscene Main { }\n");
    PURR_CHECK(has(request("textDocument/semanticTokens/full"), "\"data\":[0,18,4,2,1,"));

    // Built-in value types are keywords (11), like C#'s float: `float3` 7 columns after `Body`.
    open_document("component Body { float3 p; }\nscene Main { }\n");
    PURR_CHECK(has(request("textDocument/semanticTokens/full"), "\"data\":[0,10,4,2,1,0,7,6,11,0,"));
    // Sample and Sanitize are keywords too, and attributes decorators (12).
    open_document("input PlayerInput\n{\n    [Clamp(-1, 1)] float move;\n    Sample() { }\n}\nscene Main { }\n");
    const char *input = request("textDocument/semanticTokens/full");
    PURR_CHECK(has(input, "2,5,5,12,0,")); // Clamp: line +2, column 5
    PURR_CHECK(has(input, "1,4,6,11,0,")); // Sample: line +1, column 4
}

#define EVENTS                                                                 \
    GAME_TYPES                                                                 \
    "event Hit\n"                                                              \
    "{\n"                                                                      \
    "    int damage = 1;\n"                                                    \
    "}\n"                                                                      \
    "\n"                                                                       \
    "system Strike(with Body)\n"                                              \
    "{\n"                                                                      \
    "    this.Send(Hit { damage = 2 });\n"                                     \
    "}\n"                                                                      \
    "\n"                                                                       \
    "event(Hit hit) TakeHit(mut Body body)\n"                                  \
    "{\n"                                                                      \
    "    body.radius -= hit.damage;\n"                                         \
    "}\n"                                                                      \
    "\n"                                                                       \
    "event(EarlySpawned) Grow(mut Body body)\n"                                \
    "{\n"                                                                      \
    "    body.radius += 1;\n"                                                  \
    "}\n"

PURR_TEST(lsp_events)
{
    start();
    open_document(EVENTS);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    open_document(GAME_TYPES "event Hit { int damage; }\nsystem S(with Body) { this.Send(Hit); }\n"
                  "event(Hit hit) Take$Hit(mut Body body) { body.radius -= hit.damage; }\n");
    const char *handler = request("textDocument/hover");
    PURR_CHECK(has(handler, "event(Hit hit) TakeHit(mut Body body)"));
    PURR_CHECK(has(handler, "Runs when a `Hit` is sent to an entity that matches its parameters"));

    open_document(GAME_TYPES "event(EarlySpawn$ed) Grow(mut Body body) { body.radius += 1; }\n");
    PURR_CHECK(has(request("textDocument/hover"), "Sent to each entity when it's spawned"));

    open_document(GAME_TYPES "event Hit { int damage; }\nsystem S(with Body) { this.Send(Hit); }\n"
                  "event(Hit hit) TakeHit(mut Body body) { body.radius -= h$it.damage; }\n");
    PURR_CHECK(has(request("textDocument/hover"), "The event being handled"));

    const char *top = complete(GAME_TYPES "\n$");
    PURR_CHECK(offers(top, "event"));
    PURR_CHECK(offers(top, "event handler"));
    const char *trigger = complete(GAME_TYPES "event Hit { int damage; }\nevent($)\n");
    PURR_CHECK(offers(trigger, "Hit"));
    PURR_CHECK(offers(trigger, "EarlySpawned"));
    PURR_CHECK(!offers(trigger, "Devices"));
    const char *params = complete(GAME_TYPES "event Hit { int damage; }\nevent(Hit hit) TakeHit($)\n{\n}\n");
    PURR_CHECK(offers(params, "mut"));
    PURR_CHECK(offers(params, "Body"));
    const char *fields = complete(GAME_TYPES "event Hit { int damage; }\nevent(Hit hit) TakeHit(mut Body body)\n{\n"
                                  "    body.radius -= hit.$\n}\n");
    PURR_CHECK(offers(fields, "damage"));
    const char *send = complete(GAME_TYPES "event Hit { int damage; }\nsystem S(with Body)\n{\n    this.$\n}\n");
    PURR_CHECK(offers(send, "Send"));
    const char *literal = complete(GAME_TYPES "event Hit { int damage; }\nsystem S(with Body)\n{\n    this.Send(Hit { $ });\n}\n");
    PURR_CHECK(offers(literal, "damage"));

    // The outline: events are events (24), and handlers say what they are.
    open_document(EVENTS);
    const char *symbols = request("textDocument/documentSymbol");
    PURR_CHECK(has(symbols, "\"name\":\"Hit\",\"detail\":\"event\",\"kind\":24"));
    PURR_CHECK(has(symbols, "\"name\":\"TakeHit\",\"detail\":\"event handler\""));
}

PURR_TEST(lsp_local_state)
{
    start();
    static const char game[] = GAME_TYPES
        "component Spark { int framesLeft = 2; }\n"
        "local singleton Menu { bool open; }\n"
        "view Trail(with Body, mut Menu menu) { local Spawn(Spark); menu.open = true; }\n"
        "view Fade(mut local Spark spark) { spark.framesLeft -= 1; if (spark.framesLeft < 0) this.Destroy(); }\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    open_document(GAME_TYPES "component Sp$ark { int framesLeft = 2; }\nview Fade(mut local Spark spark) { spark.framesLeft -= 1; }\n");
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "component Spark"));
    PURR_CHECK(has(hover, "component Spark"));

    const char *spawn = complete(GAME_TYPES "component Spark { int framesLeft = 2; }\nview Trail(Body body)\n{\n    $\n}\n");
    PURR_CHECK(offers(spawn, "local Spawn"));
    PURR_CHECK(offers(spawn, "Spark"));
    PURR_CHECK(offers(spawn, "Body"));
    const char *entity = complete(GAME_TYPES "component Spark { int framesLeft = 2; }\n"
                                  "view Fade(local Spark spark)\n{\n    this.$\n}\n");
    PURR_CHECK(offers(entity, "Destroy"));
    PURR_CHECK(offers(complete(GAME_TYPES "\n$"), "component"));

    open_document(game);
    PURR_CHECK(has(request("textDocument/documentSymbol"), "\"name\":\"Spark\",\"detail\":\"component\""));
}

PURR_TEST(lsp_shared_component_placement_and_parenting)
{
    start();
    open_document("component Marker { LocalEntity Self() { return th$is; } }\n"
                  "scene Main { }\nview Setup() { local Spawn(Marker); }\nview Show(local Marker marker) { _ = marker.Self(); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "LocalEntity this"));
    const char *methods = complete("scene Main { }\nview Show(local Transform transform)\n{\n"
                                  "    Debug.Log($$\"{transform.localPosition}\"); this.$\n}\n");
    PURR_CHECK(offers(methods, "SetParent"));
    open_document("scene Main { }\nview Show(local Transform transform)\n{\n"
                  "    Debug.Log($$\"{transform.localPosition}\"); this.SetParent($);\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "LocalEntity parent"));
    const char *world = complete("scene Main { }\nview Show(local Transform transform, World world)\n{\n"
                                "    Debug.Log($$\"{transform.localPosition}\"); world.$\n}\n");
    PURR_CHECK(offers(world, "Parent") && offers(world, "LocalToWorld"));
    open_document("component Marker { int value; }\nscene Main { }\n"
                  "event(EarlySpawned) Setup(with Main) { Spawn(Marker); }\n"
                  "view SetupLocal() { local Spawn(Marker); }\n"
                  "view Show(local Mar$ker marker) { Debug.Log($$\"{marker.value}\"); }\n");
    const char *rename = request_with("textDocument/rename", "\"newName\":\"Shared\"");
    PURR_CHECK(count(rename, "\"newText\":\"Shared\"") == 4);
}

// A command is one declaration, called as a function is: what it's called with, its name, what its code takes.
#define COMMAND_GAME                                                                             \
    GAME_TYPES                                                                                   \
    "command(float amount, int times = 1) Bump(Owner owner, mut Body body, PlayerID sender)\n" \
    "{\n"                                                                                        \
    "    if (sender != owner.player) return;\n"                                                  \
    "    body.radius += amount * times;\n"                                                       \
    "}\n"                                                                                        \
    "command(string text) Say(PlayerID sender) { Debug.Log(text); }\n"

#define COMMAND_CALLS                \
    "view Menu(with Body)\n"         \
    "{\n"                            \
    "    this.Bump(2);\n"            \
    "    Bump(1, times: 3);\n"       \
    "    Say(\"hi\");\n"             \
    "}\n"                            \
    "system Grow(with Body) { Bump(0.5); }\n"

static void check_reference_lenses(const char *uri);

PURR_TEST(lsp_commands)
{
    start();
    static const char game[] = COMMAND_GAME COMMAND_CALLS;
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    // One symbol, with what it's called with
    const char *symbols = request("textDocument/documentSymbol");
    PURR_CHECK(has(symbols, "\"name\":\"Bump\",\"detail\":\"command\""));
    PURR_CHECK(count(symbols, "\"name\":\"Bump\"") == 1 && count(symbols, "\"name\":\"Say\"") == 1);
    PURR_CHECK(!has(symbols, "command handler") && !has(symbols, "purr_payload"));
    PURR_CHECK(has(symbols, "\"name\":\"amount\",\"detail\":\"float\"") && has(symbols, "\"name\":\"times\",\"detail\":\"int\""));
    PURR_CHECK(count(request_with("workspace/symbol", "\"query\":\"Bump\""), "\"name\":\"Bump\"") == 1);
    // Its header, where it's declared and where it's called
    static const char header[] = "command(float amount, int times = 1) Bump(Owner owner, mut Body body, PlayerID sender)";
    PURR_CHECK(has(hover_at(22, 39), header));
    PURR_CHECK(has(hover_at(22, 39), "entity.Bump(float amount, int times = 1)"));
    PURR_CHECK(has(hover_at(30, 10), header) && has(hover_at(31, 5), header) && has(hover_at(34, 26), header));
    PURR_CHECK(has(hover_at(27, 22), "command(string text) Say(PlayerID sender)"));
    PURR_CHECK(has(hover_at(22, 83), "verified by the connection"));
    PURR_CHECK(has(hover_at(24, 10), "verified by the connection"));
    // What it's called with: where it's declared, in its code, and by name at a call
    PURR_CHECK(has(hover_at(22, 16), "float amount") && has(hover_at(22, 16), "An argument of the command `Bump`"));
    PURR_CHECK(has(hover_at(25, 21), "float amount") && has(hover_at(25, 21), "An argument of the command `Bump`"));
    PURR_CHECK(has(hover_at(31, 14), "int times = 1") && has(hover_at(31, 14), "or leave it out for its default"));
    PURR_CHECK(has(hover_at(25, 29), "int times = 1"));
    // Definitions
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/definition", 30, 10, ""), "\"start\":{\"line\":22,\"character\":37}"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/definition", 31, 14, ""), "\"start\":{\"line\":22,\"character\":26}"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/definition", 25, 21, ""), "\"start\":{\"line\":22,\"character\":14}"));
    // Every use: its declaration and its three calls; a value's declaration, use and name
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 22, 39,
                                "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 4);
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 31, 14,
                                "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 3);
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/documentHighlight", 30, 10, ""), "\"range\"") == 4);
    // Renames
    request_at("file:///test.purr", "textDocument/rename", 31, 5, "\"newName\":\"Nudge\"");
    const char *renamed = apply_reply(game, "file:///test.purr");
    PURR_CHECK(count(renamed, "Nudge") == 4 && !has(renamed, "Bump"));
    PURR_CHECK(has(renamed, "int times = 1) Nudge(Owner owner") && has(renamed, "this.Nudge(2)"));
    request_at("file:///test.purr", "textDocument/rename", 25, 29, "\"newName\":\"count\"");
    renamed = apply_reply(game, "file:///test.purr");
    PURR_CHECK(has(renamed, "int count = 1) Bump") && has(renamed, "amount * count;") && has(renamed, "Bump(1, count: 3)"));
    PURR_CHECK(!has(renamed, "times"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/rename", 22, 16, "\"newName\":\"body\""), "'body' is already declared"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/rename", 22, 16, "\"newName\":\"times\""), "'times' is already declared"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/rename", 22, 68, "\"newName\":\"amount\""), "'amount' is already declared"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/rename", 22, 39, "\"newName\":\"Say\""), "'Say' is already declared"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/rename", 22, 39, "\"newName\":\"Menu\""), "'Menu' is already declared"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/rename", 22, 39, "\"newName\":\"Body\""), "'Body' is already declared"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/rename", 28, 6, "\"newName\":\"Bump\""), "'Bump' is already declared"));
    // Highlighting: a function's name, and values that read as read-only parameters
    const char *tokens = request("textDocument/semanticTokens/full");
    PURR_CHECK(token_is(tokens, 22, 37, 9, 1) && token_is(tokens, 30, 9, 9, 0) && token_is(tokens, 31, 4, 9, 0));
    PURR_CHECK(token_is(tokens, 22, 14, 5, 3) && token_is(tokens, 25, 19, 5, 2) && token_is(tokens, 31, 12, 5, 2));
    // A literal argument's value, by its name; one written with its name says it already
    const char *hints = request_at("file:///test.purr", "textDocument/inlayHint", 0, 0,
                                   "\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":50,\"character\":0}}");
    PURR_CHECK(has(hints, "{\"position\":{\"line\":30,\"character\":14},\"label\":\"amount:\""));
    PURR_CHECK(has(hints, "{\"position\":{\"line\":31,\"character\":9},\"label\":\"amount:\""));
    PURR_CHECK(has(hints, "{\"position\":{\"line\":32,\"character\":8},\"label\":\"text:\""));
    PURR_CHECK(count(hints, "\"label\":\"times:\"") == 0);
    // Its lenses: the references of the one name, and what its code reaches
    const char *lenses = request("textDocument/codeLens");
    PURR_CHECK(has(lenses, "\"title\":\"3 references\"") && has(lenses, "\"title\":\"1 reference\""));
    check_reference_lenses("file:///test.purr");
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/prepareCallHierarchy", 22, 39, ""), header));

    // What it's called with: values' types, never a command or an event
    const char *values = complete(GAME_TYPES "struct Order { int item; }\nevent Hit { }\n"
                                             "command(string text) Say(PlayerID sender) { }\ncommand($)\n");
    PURR_CHECK(offers(values, "float") && offers(values, "string") && offers(values, "Order") && offers(values, "Entity"));
    PURR_CHECK(!offers(values, "Say") && !offers(values, "Hit") && !offers(values, "EarlySpawned") && !offers(values, "mut"));
    PURR_CHECK(!offers(values, "PlayerID sender") && !offers(values, "verified") && !offers(values, "Body"));
    PURR_CHECK(offers(complete(GAME_TYPES "command(int slot, $)\n"), "float"));
    PURR_CHECK(offers(complete(GAME_TYPES "command(Entity $)\n"), "entity"));
    const char *fallback = complete(GAME_TYPES "const int FIRST = 1;\ncommand(int slot = $)\n");
    PURR_CHECK(offers(fallback, "FIRST") && offers(fallback, "Math") && !offers(fallback, "string"));
    const char *bounds = complete(GAME_TYPES "command([$] int slot) Pick(PlayerID sender) { }\n");
    PURR_CHECK(offers(bounds, "Clamp") && offers(bounds, "Min"));
    PURR_CHECK(offers(complete(GAME_TYPES "command([Clamp(0, $)] int slot) Pick(PlayerID sender) { }\n"), "Math"));
    // What its code takes: a handler's parameters, and the sender once
    const char *takes = complete(GAME_TYPES "command([Clamp(0, 3)] int slot = int(1)) Pick($)\n{\n}\n");
    PURR_CHECK(offers(takes, "PlayerID sender") && offers(takes, "Body") && offers(takes, "Arena") && offers(takes, "mut"));
    PURR_CHECK(offers(takes, "with") && offers(takes, "query") && offers(takes, "World") && !offers(takes, "int"));
    const char *more = complete(GAME_TYPES "command(int slot) Pick(PlayerID sender, $)\n{\n}\n");
    PURR_CHECK(offers(more, "Body") && !offers(more, "PlayerID sender"));
    PURR_CHECK(offers(complete(GAME_TYPES "command(int slot)\n    Pick(mut Body body, $)\n{\n}\n"), "PlayerID sender"));
    PURR_CHECK(!offers(complete(GAME_TYPES "system Pick($)\n{\n}\n"), "PlayerID sender"));
    PURR_CHECK(!offers(complete(GAME_TYPES "event Hit { }\nevent(Hit hit) Pick($)\n{\n}\n"), "PlayerID sender"));
    // In its code: its values by name, and no name for its payload
    const char *inside = complete(COMMAND_GAME "command(float2 at) Drop(PlayerID sender)\n{\n    $\n}\n");
    PURR_CHECK(offers(inside, "at") && offers(inside, "sender") && offers(inside, "Say") && !offers(inside, "purr_payload"));
    PURR_CHECK(offers(complete(COMMAND_GAME "command(float2 at) Drop(PlayerID sender)\n{\n    var x = at.$\n}\n"), "x"));
    // Calls: on an entity, those whose code runs for one; where a statement starts, every one
    const char *entity = complete(COMMAND_GAME "view Menu(with Body) { this.$ }\n");
    PURR_CHECK(offers(entity, "Bump") && has(entity, "\"detail\":\"Bump(float amount, int times = 1)\""));
    PURR_CHECK(has(entity, "\"insertText\":\"Bump($1)\""));
    PURR_CHECK(!offers(entity, "Say") && !offers(entity, "Send") && !offers(entity, "Destroy"));
    const char *match_entity = complete(COMMAND_GAME "system Tick(with Body) { this.$ }\n");
    PURR_CHECK(offers(match_entity, "Bump") && offers(match_entity, "Destroy") && !offers(match_entity, "Say"));
    const char *local = complete(COMMAND_GAME "view Menu(with Body)\n{\n    $\n}\n");
    PURR_CHECK(offers(local, "Bump") && offers(local, "Say") && has(local, "\"detail\":\"Say(string text)\""));
    PURR_CHECK(has(local, "for this machine's player") && !offers(local, "purr_payload"));
    const char *match = complete(COMMAND_GAME "system Tick()\n{\n    $\n}\n");
    PURR_CHECK(offers(match, "Say") && has(match, "with no player and no network"));
    PURR_CHECK(offers(complete(COMMAND_GAME "void Ask()\n{\n    $\n}\n"), "Say"));
    const char *names = complete(COMMAND_GAME "view Menu(with Body) { Bump(1, $); }\n");
    PURR_CHECK(offers(names, "times:") && !offers(names, "amount:"));
    PURR_CHECK(offers(complete(COMMAND_GAME "view Menu(with Body) { this.Bump($); }\n"), "amount:"));
    // No value is written as a literal of it
    PURR_CHECK(!offers(complete(COMMAND_GAME "view Menu(with Body) { Send(Bump { $ }); }\n"), "amount"));
    // A call names its command alone: one in a namespace the file doesn't use isn't offered
    const char *unnamed = complete("namespace Shop { command() Open(PlayerID sender) { } }\nscene Main { }\nview Menu()\n{\n    $\n}\n");
    PURR_CHECK(!offers(unnamed, "Open") && !offers(unnamed, "Shop.Open"));
    PURR_CHECK(offers(complete("using Shop;\nnamespace Shop { command() Open(PlayerID sender) { } }\nscene Main { }\n"
                               "view Menu()\n{\n    $\n}\n"), "Open"));
    // Its code is its one handler: no order names it
    const char *order = complete(COMMAND_GAME "[After($)]\nsystem Late() { }\n");
    PURR_CHECK(offers(order, "Setup") && !offers(order, "Bump") && !offers(order, "Say"));
    // The entity its code runs for
    open_document(COMMAND_GAME "command() Shrink(mut Body body, with ownership) { body.radius = 0; th$is.Destroy(); }\n"
                               "view Menu(with Body) { Shrink(); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "The entity the command `Shrink` runs for"));
    // Signature help
    open_document(COMMAND_GAME "view Menu(with Body) { Bump(1, $); }\n");
    const char *help = request("textDocument/signatureHelp");
    PURR_CHECK(has(help, "\"label\":\"Bump(float amount, int times = 1)\"") && has(help, "\"activeParameter\":1"));
    open_document(COMMAND_GAME "view Menu(with Body) { this.Bump(times: $); }\n");
    help = request("textDocument/signatureHelp");
    PURR_CHECK(has(help, "\"label\":\"Bump(float amount, int times = 1)\"") && has(help, "\"activeParameter\":1"));
    open_document(COMMAND_GAME "view Menu(with Body) { this.Bump($); }\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "\"activeParameter\":0"));
    // Declarations: one snippet
    const char *top = complete(GAME_TYPES "\n$");
    PURR_CHECK(offers(top, "command") && !offers(top, "command handler"));
    PURR_CHECK(has(top, "command(${1:int value}) ${2:Name}(${3:PlayerID sender})\\n{\\n    $0\\n}"));
    const char *replaceable = complete(GAME_TYPES "\nvirtual $");
    PURR_CHECK(offers(replaceable, "command") && !offers(replaceable, "command handler"));

    // Formatting: a name under what it's called with continues the header, and stays as it is formatted again
    static const char messy[] = "component Body { float radius; }\nscene Main { }\n"
                                "event(EarlySpawned) Setup(with Main) { Spawn(Body, Owner); }\n"
                                "command(float amount,int times=1)\nBump(Owner owner,mut Body body,PlayerID sender){\n"
                                "if (sender != owner.player) return;\nbody.radius += amount*times;\n}\n"
                                "command ( ) Reset(mut Body body,with ownership){body.radius = 0;}\n"
                                "view Menu(with Body)\n{\nthis.Bump(2,times:3);\nReset( );\n}\n";
    static const char expected[] = "component Body { float radius; }\nscene Main { }\n"
                                   "event(EarlySpawned) Setup(with Main) { Spawn(Body, Owner); }\n"
                                   "command(float amount, int times = 1)\n    Bump(Owner owner, mut Body body, PlayerID sender)\n{\n"
                                   "    if (sender != owner.player) return;\n    body.radius += amount * times;\n}\n"
                                   "command() Reset(mut Body body, with ownership) { body.radius = 0; }\n"
                                   "view Menu(with Body)\n{\n    this.Bump(2, times: 3);\n    Reset();\n}\n";
    open_document(messy);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
    PURR_CHECK(has(format_reply(expected), "\"result\":[]"));
    PURR_CHECK(has(request("textDocument/foldingRange"), "\"startLine\":3,\"endLine\":7"));
}

// `local` before a field of a match component or singleton: this machine's, outside the match.
#define LOCAL_FIELDS                                                           \
    "component Box\n"                                                          \
    "{\n"                                                                      \
    "    float3 pos;\n"                                                        \
    "    local List<int> verts;\n"                                             \
    "    local int bakes = 0;\n"                                               \
    "}\n"                                                                      \
    "singleton Arena\n"                                                        \
    "{\n"                                                                      \
    "    float size;\n"                                                        \
    "    local int painted;\n"                                                 \
    "}\n"                                                                      \
    "scene Main { }\n"                                                         \
    "event(EarlySpawned) Setup(with Main) { Spawn(Box); }\n"

// The first code action of the last reply, applied to `original`.
static const char *apply_first_action(const char *original)
{
    static char text[8192];
    snprintf(text, sizeof text, "%s", original);
    const json *reply = json_parse(last_sent(), strlen(last_sent()));
    const json *result = json_get(reply, "result");
    const json *edits = result && result->kind == JSON_ARRAY && result->count > 0
                            ? json_path(result->items[0], "edit", "changes", "file:///test.purr", NULL)
                            : NULL;
    if (edits) apply_edits(text, sizeof text, edits);
    json_release();
    return text;
}

PURR_TEST(lsp_local_fields)
{
    start();
    static const char game[] = LOCAL_FIELDS
        "void Bake(mut Box box) { box.verts.Add(1); box.bakes += 1; }\n"
        "view Show(mut Box box, mut Arena arena) { if (box.verts.count == 0) Bake(box); arena.painted += 1; }\n"
        "local event(Forgotten) Free(Box box) { Debug.Log($$\"{box.bakes}\"); }\n"
        "system Slide(mut Box box) { box.pos.x += 1; }\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    if (!has(last_sent(), "\"diagnostics\":[]")) printf("%s\n", last_sent());

    open_document(LOCAL_FIELDS "view Show(mut Box box) { box.ba$kes += 1; }\n");
    const char *use = request("textDocument/hover");
    PURR_CHECK(has(use, "local int bakes = 0"));
    PURR_CHECK(has(use, "Local field of component `Box`. It exists only on this machine"));
    open_document("component Box\n{\n    float3 pos;\n    local List<int> ve$rts;\n}\nscene Main { }\n");
    PURR_CHECK(has(request("textDocument/hover"), "local List<int> verts"));
    open_document(LOCAL_FIELDS "view Show(mut B$ox box) { box.bakes += 1; }\n");
    const char *type = request("textDocument/hover");
    PURR_CHECK(has(type, "    float3 pos;") && has(type, "    local List<int> verts;") && has(type, "    local int bakes = 0;"));
    open_document(LOCAL_FIELDS "local event(Forgo$tten) Free(Box box) { }\n");
    PURR_CHECK(has(request("textDocument/hover"), "local fields are about to go"));

    const char *view = complete(LOCAL_FIELDS "view Show(mut Box box)\n{\n    box.$\n}\n");
    PURR_CHECK(offers(view, "pos") && offers(view, "verts") && offers(view, "bakes"));
    PURR_CHECK(has(view, "\"detail\":\"local List<int>\""));
    const char *singleton = complete(LOCAL_FIELDS "view Paint(mut Arena arena)\n{\n    arena.$\n}\n");
    PURR_CHECK(offers(singleton, "size") && offers(singleton, "painted"));
    const char *function = complete(LOCAL_FIELDS "void Bake(mut Box box)\n{\n    box.$\n}\n");
    PURR_CHECK(offers(function, "verts"));
    const char *handler = complete(LOCAL_FIELDS "local event(Forgotten) Free(Box box)\n{\n    box.$\n}\n");
    PURR_CHECK(offers(handler, "bakes"));
    const char *system = complete(LOCAL_FIELDS "system Slide(mut Box box)\n{\n    box.$\n}\n");
    PURR_CHECK(offers(system, "pos") && !offers(system, "verts") && !offers(system, "bakes"));
    const char *chain = complete(LOCAL_FIELDS "view Show(Box box)\n{\n    var n = box.verts.$\n}\n");
    PURR_CHECK(offers(chain, "count"));
    const char *literal = complete(LOCAL_FIELDS "system Reset(mut Box box)\n{\n    box = Box { $ };\n}\n");
    PURR_CHECK(offers(literal, "pos") && !offers(literal, "verts"));
    PURR_CHECK(offers(complete(LOCAL_FIELDS "local event($)\n"), "Forgotten"));

    open_document(LOCAL_FIELDS "void Bake(mut Box box) { box.bakes += 1; }\nview Show(mut Box box) { box.ba$kes += 1; Bake(box); }\n");
    PURR_CHECK(has(request("textDocument/definition"), "\"start\":{\"line\":4,\"character\":14}"));
    PURR_CHECK(count(request_with("textDocument/references", "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 3);
    PURR_CHECK(has(request_with("textDocument/rename", "\"newName\":\"pos\""), "already"));

    // The outline, and highlighting: `local` is a modifier (16) of the property (7)
    open_document(game);
    const char *symbols = request("textDocument/documentSymbol");
    PURR_CHECK(has(symbols, "\"name\":\"verts\",\"detail\":\"local List<int>\""));
    PURR_CHECK(has(symbols, "\"name\":\"pos\",\"detail\":\"float3\""));
    open_document("component Box\n{\n    float3 pos;\n    local int bakes;\n}\nscene Main { }\n");
    const char *tokens = request("textDocument/semanticTokens/full");
    PURR_CHECK(has(tokens, "0,7,3,7,1,"));  // pos, after its type: declared (1)
    PURR_CHECK(has(tokens, "0,4,5,7,17,")); // bakes, after its type: declared and local (16)
    open_document(LOCAL_FIELDS "view Show(mut Box box) { box.bakes += 1; box.pos.x; }\n");
    PURR_CHECK(has(request("textDocument/semanticTokens/full"), ",5,7,16,")); // Where it's used: local

    open_document(LOCAL_FIELDS "system Slide(mut Box box) { box.bakes += 1; }\n");
    PURR_CHECK(has(last_sent(), "so the match can't use it"));
    open_document(LOCAL_FIELDS "view Show(mut Box box) { box.bakes += 1; box.pos.x = 0; }\n");
    PURR_CHECK(has(last_sent(), "a view can't change the match, and 'pos' is a match field of 'Box'"));

    static const char read_only[] = LOCAL_FIELDS "view Show(Box box) { box.bakes += 1; }\n";
    open_document(read_only);
    PURR_CHECK(has(last_sent(), "'box' is read-only"));
    PURR_CHECK(has(actions_at(13), "Declare 'box' as mut"));
    PURR_CHECK(has(apply_first_action(read_only), "view Show(mut Box box) { box.bakes += 1; }"));
    static const char unused[] = LOCAL_FIELDS "view Show(mut Box box) { if (box.bakes > 0) Debug.Log(\"baked\"); }\n";
    open_document(unused);
    PURR_CHECK(has(last_sent(), "'box' is 'mut' but never written"));
    PURR_CHECK(has(actions_at(13), "Remove 'mut' from 'box'"));
    PURR_CHECK(has(apply_first_action(unused), "view Show(Box box) { if"));
    static const char twice[] = "local singleton Spark\n{\n    float2 position;\n    local int frames;\n}\nscene Main { }\n";
    open_document(twice);
    PURR_CHECK(has(last_sent(), "'Spark' is already local, so its fields are too"));
    PURR_CHECK(has(actions_at(3), "Remove 'local'"));
    PURR_CHECK(has(apply_first_action(twice), "{\n    float2 position;\n    int frames;\n}"));

    static const char messy[] = "component Box\n{\nfloat3 pos;\n  local   List<int>  verts ;\nlocal int bakes=0;\n}\nscene Main { }\n";
    static const char tidy[] = "component Box\n{\n    float3 pos;\n    local List<int> verts;\n    local int bakes = 0;\n}\nscene Main { }\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, tidy) == 0);
    if (strcmp(formatted, tidy) != 0) printf("--- got:\n%s---\n", formatted);
}



// A data type is an enum of its rows inside, whose member 0 is none: the outline, hover and
// completion show it as written, its fields and its rows, and never that member, which no code can write.
#define DATA_TYPE "data Item { int price; string title = \"none\"; }\n"
#define DATA_ROWS "data Item Sword { price = 3, title = \"Sword\" }\ndata Item Shield { price = 5 }\n"
#define DATA_REST "singleton Shop { Item picked; int paid; }\nscene Main { }\n"
PURR_TEST(lsp_data_rows)
{
    start();
    open_document(DATA_TYPE DATA_ROWS DATA_REST "system Buy(mut Shop shop) { shop.picked = Item.Sword; shop.paid += shop.picked.price; }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *symbols = request("textDocument/documentSymbol");
    PURR_CHECK(has(symbols, "\"name\":\"Item\",\"detail\":\"data\",\"kind\":23"));
    PURR_CHECK(has(symbols, "\"name\":\"price\",\"detail\":\"int\",\"kind\":8"));
    PURR_CHECK(has(symbols, "\"name\":\"Sword\",\"detail\":\"data Item\",\"kind\":14"));
    PURR_CHECK(has(symbols, "\"name\":\"Shield\",\"detail\":\"data Item\",\"kind\":14"));
    PURR_CHECK(!has(symbols, "no Item"));

    open_document("data It$em { int price; string title = \"none\"; }\n" DATA_ROWS DATA_REST);
    const char *type = request("textDocument/hover");
    PURR_CHECK(has(type, "data Item\\n{\\n    int price;\\n    string title = \\\"none\\\";\\n}"));
    PURR_CHECK(has(type, "with 2 constant rows built into the game (`Item.Sword`, `Item.Shield`)"));
    PURR_CHECK(!has(type, "enum") && !has(type, "no Item"));

    open_document(DATA_TYPE "data Item Sw$ord { price = 3, title = \"Sword\" }\ndata Item Shield { price = 5 }\n" DATA_REST);
    PURR_CHECK(has(request("textDocument/hover"), "data Item Sword { price = 3, title = \\\"Sword\\\" }"));
    open_document(DATA_TYPE DATA_ROWS DATA_REST "system Buy(mut Shop shop) { shop.picked = Item.Sh$ield; }\n");
    const char *row = request("textDocument/hover");
    PURR_CHECK(has(row, "data Item Shield { price = 5 }") && has(row, "A row of data type `Item`"));

    const char *rows = complete(DATA_TYPE DATA_ROWS DATA_REST "system Buy(mut Shop shop) { shop.picked = Item.$ }\n");
    PURR_CHECK(offers(rows, "Sword") && offers(rows, "Shield"));
    PURR_CHECK(!offers(rows, "no Item"));
    const char *fields = complete(DATA_TYPE DATA_ROWS DATA_REST "system Buy(mut Shop shop) { shop.paid += shop.picked.$ }\n");
    PURR_CHECK(offers(fields, "price") && offers(fields, "title"));
    const char *values = complete(DATA_TYPE "data Item Sword { price = 3, $ }\n" DATA_REST);
    PURR_CHECK(offers(values, "title") && !offers(values, "price") && !offers(values, "int"));
    PURR_CHECK(offers(complete(DATA_TYPE DATA_ROWS DATA_REST "da$"), "data"));
}


PURR_TEST(lsp_enums_and_switch)
{
    start();
    static const char game[] = "enum Phase { Warmup, Playing = 5 }\nsingleton Match { Phase phase; int n; }\nscene Main { }\n"
                               "system S(mut Match match)\n{\n    switch (match.phase)\n    {\n        case Phase.Warmup:\n"
                               "            match.n = 1;\n            break;\n        default:\n            break;\n    }\n}\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    open_document("enum Pha$se { Warmup, Playing = 5 }\nscene Main { }\n");
    const char *type = request("textDocument/hover");
    PURR_CHECK(has(type, "enum Phase"));
    PURR_CHECK(has(type, "Playing = 5,"));

    open_document("enum Phase { Warmup, Playing = 5 }\nsingleton Match { Phase phase; }\nscene Main { }\n"
                  "system S(mut Match match) { match.phase = Phase.Play$ing; }\n");
    PURR_CHECK(has(request("textDocument/hover"), "Phase.Playing = 5"));

    const char *members = complete("enum Phase { Warmup, Playing = 5 }\nsingleton Match { Phase phase; }\nscene Main { }\n"
                                   "system S(mut Match match)\n{\n    match.phase = Phase.$\n}\n");
    PURR_CHECK(offers(members, "Warmup"));
    PURR_CHECK(offers(members, "Playing"));

    open_document(game);
    const char *symbols = request("textDocument/documentSymbol");
    PURR_CHECK(has(symbols, "\"name\":\"Phase\",\"detail\":\"enum\",\"kind\":10"));
    PURR_CHECK(has(symbols, "\"name\":\"Playing\",\"detail\":\"5\",\"kind\":22"));
}

// A switch on an enum completes by its members, and whole cases where one can start.
PURR_TEST(lsp_enum_assignment_completion_and_shorthand)
{
    start();
#define ENUM_SOURCE "enum ZombieState { Idle, Run, Jump }\n" \
                    "enum Other { Idle }\nsingleton Zombie { ZombieState state; }\nscene Main { }\n"
    const char *reply = complete(ENUM_SOURCE "system Animate(mut Zombie zombie) { zombie.state = $; }\n");
    PURR_CHECK(has(reply, "\"label\":\"ZombieState\",\"kind\":13,\"detail\":\"enum (expected type)\",\"sortText\":\"000\",\"preselect\":true"));
    PURR_CHECK(offers(reply, "ZombieState.Idle") && offers(reply, "ZombieState.Run"));
    PURR_CHECK(count(reply, "\"preselect\":true") == 1);
    check_repeat_at("file:///test.purr", "textDocument/completion", cursor_line, cursor_character, "");
    reply = complete(ENUM_SOURCE "system Animate(mut Zombie zombie) { switch (zombie.state) { case ZombieState.Jump: zombie.state = $; break; } }\n");
    PURR_CHECK(has(reply, "\"label\":\"ZombieState\",\"kind\":13,\"detail\":\"enum (expected type)\",\"sortText\":\"000\",\"preselect\":true"));
    reply = complete(ENUM_SOURCE "system Animate(mut Zombie zombie) { zombie.state = .$; }\n");
    PURR_CHECK(offers(reply, "Idle") && offers(reply, "Run") && offers(reply, "Jump"));
    PURR_CHECK(count(reply, "\"label\"") == 3);
    reply = complete(ENUM_SOURCE "system Animate(mut Zombie zombie) { zombie.state = .Ru$; }\n");
    PURR_CHECK(offers(reply, "Run") && count(reply, "\"label\"") == 3);
    reply = complete(ENUM_SOURCE "ZombieState Next() { return .$; }\n");
    PURR_CHECK(offers(reply, "Run") && count(reply, "\"label\"") == 3);
    reply = complete(ENUM_SOURCE "view V() { ZombieState state = .$; Debug.Log(state); }\n");
    PURR_CHECK(offers(reply, "Run") && count(reply, "\"label\"") == 3);
    reply = complete(ENUM_SOURCE "system Animate(mut Zombie zombie) { switch (zombie.state) { case .$: break; } }\n");
    PURR_CHECK(offers(reply, "Run") && count(reply, "\"label\"") == 3);
    reply = complete(ENUM_SOURCE "system Animate(mut Zombie zombie) { switch (zombie.state) { case .Idle: break; case .$: break; } }\n");
    PURR_CHECK(has(reply, "\"label\":\"Run\",\"kind\":20,\"sortText\":\"00001\",\"preselect\":true"));
    reply = complete(ENUM_SOURCE "system Animate(mut Zombie zombie) { if (zombie.state == .$) Debug.Log(1); }\n");
    PURR_CHECK(offers(reply, "Run") && count(reply, "\"label\"") == 3);
    reply = complete(ENUM_SOURCE "ZombieState Pick(ZombieState state) { return state; }\nview V() { Debug.Log(Pick(.$)); }\n");
    PURR_CHECK(offers(reply, "Run") && count(reply, "\"label\"") == 3);
    reply = complete(ENUM_SOURCE "ZombieState Pick(ZombieState state) { return state; }\nview V() { Debug.Log(Pick(state: .$)); }\n");
    PURR_CHECK(offers(reply, "Run") && count(reply, "\"label\"") == 3);
    reply = complete(ENUM_SOURCE "HumanoidBoneStatus Status(HumanoidRig rig) { return rig.GetStatus(.$); }\n");
    PURR_CHECK(offers(reply, "Hips") && offers(reply, "LeftHand") && count(reply, "\"label\"") == 55);
    reply = complete(ENUM_SOURCE "void Add(mut List<ZombieState> states) { states.Add(.$); }\n");
    PURR_CHECK(offers(reply, "Run") && count(reply, "\"label\"") == 3);
    open_document(ENUM_SOURCE "HumanoidBoneStatus Status(HumanoidRig rig) { return rig.GetStatus(.Head); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    reply = complete(ENUM_SOURCE "view V() { int n = $; Debug.Log(n); }\n");
    PURR_CHECK(!has(reply, "\"preselect\":true"));
    open_document(ENUM_SOURCE "system Animate(mut Zombie zombie) { zombie.state = .Id$le; }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    reply = request("textDocument/hover");
    PURR_CHECK(has(reply, "ZombieState.Idle"));
    reply = request_with("textDocument/rename", "\"newName\":\"Rest\"");
    const char *renamed = apply_reply(ENUM_SOURCE "system Animate(mut Zombie zombie) { zombie.state = .Idle; }\n", "file:///test.purr");
    PURR_CHECK(has(renamed, "ZombieState { Rest, Run, Jump }") && has(renamed, "zombie.state = .Rest;"));
    PURR_CHECK(has(renamed, "Other { Idle }"));
    const char *original = ENUM_SOURCE "system Animate(mut Zombie zombie)\n{\n    zombie.state = .Idle;\n}\n";
    format_reply(original);
    const char *formatted = apply_reply(original, NULL);
    PURR_CHECK(has(formatted, "zombie.state = .Idle;"));
    PURR_CHECK(has(format_reply(formatted), "\"result\":[]"));
    reply = complete("=.$");
    PURR_CHECK(has(reply, "\"items\":[]"));
    clear_sent();
    lsp_free(&server);
#undef ENUM_SOURCE
}

PURR_TEST(lsp_switch_cases_complete_enum_members)
{
    start();
#define ZOMBIES "enum ZombieState { None, Idle, Run, Jump }\nsingleton Zombie { ZombieState state; int n; }\nscene Main { }\n"                \
                "ZombieState Next(ZombieState state) { return state; }\n"
#define ZOMBIE_SWITCH "system Animate(mut Zombie zombie)\n{\n    switch (zombie.state)\n    {\n"
    const char *labels = complete(ZOMBIES ZOMBIE_SWITCH "        case $\n        case ZombieState.Jump: zombie.n = 2; break;\n"
                                  "        case ZombieState.Idle:\n        default:\n            break;\n    }\n}\n");
    PURR_CHECK(has(labels, "{\"label\":\"ZombieState.None\",\"kind\":20,\"sortText\":\"00000\",\"preselect\":true,\"detail\":\"0\"}"));
    PURR_CHECK(has(labels, "{\"label\":\"ZombieState.Run\",\"kind\":20,\"sortText\":\"00002\",\"detail\":\"2\"}"));
    PURR_CHECK(has(labels, "{\"label\":\"ZombieState.Jump\",\"kind\":20,\"sortText\":\"10003\",\"detail\":\"3, which a case has\"}"));
    PURR_CHECK(has(labels, "{\"label\":\"ZombieState.Idle\",\"kind\":20,\"sortText\":\"10001\""));
    PURR_CHECK(count(labels, "\"label\"") == 4 && count(labels, "\"preselect\"") == 1);
    check_repeat_at("file:///test.purr", "textDocument/completion", cursor_line, cursor_character, "");
    PURR_CHECK(count(complete(ZOMBIES ZOMBIE_SWITCH "        case Ru$\n        case ZombieState.Jump: break;\n    }\n}\n"),
                     "\"label\"") == 4);
    const char *members = complete(ZOMBIES ZOMBIE_SWITCH "        case ZombieState.$\n        case ZombieState.Jump: break;\n    }\n}\n");
    PURR_CHECK(offers(members, "Run") && offers(members, "Jump") && count(members, "\"label\"") == 4);
    const char *chosen = complete(ZOMBIES "system Animate(mut Zombie zombie)\n{\n"
                                  "    switch (zombie.n > 0 ? zombie.state : ZombieState.Idle)\n    {\n"
                                  "        case ZombieState.Idle:\n            break;\n        $\n    }\n}\n");
    PURR_CHECK(offers(chosen, "case ZombieState.Run:") && !offers(chosen, "case ZombieState.Idle:"));
    PURR_CHECK(offers(complete(ZOMBIES "system Animate(mut Zombie zombie)\n{\n    switch (Next(zombie.state))\n    {\n"
                               "        case $:\n            break;\n    }\n}\n"), "ZombieState.Run"));
    PURR_CHECK(offers(complete(ZOMBIES "system Animate(mut Zombie zombie)\n{\n    var state = zombie.state;\n    switch (state)\n    {\n"
                               "        case $\n    }\n}\n"), "ZombieState.Run"));
    PURR_CHECK(offers(complete("namespace Game.Dead;\nenum Kind { Walker, Runner }\n" "component Body { Kind kind; }\n"
                               "scene Main { }\nsystem S(mut Body body)\n{\n    switch (body.kind)\n    {\n        case $\n    }\n}\n"),
                      "Kind.Walker"));

    const char *starts = complete(ZOMBIES ZOMBIE_SWITCH "        case ZombieState.Jump: zombie.n = 2; break;\n        $\n"
                                  "        case ZombieState.Idle:\n        default:\n            break;\n    }\n}\n");
    PURR_CHECK(offers(starts, "case") && offers(starts, "default") && offers(starts, "zombie"));
    PURR_CHECK(has(starts, "{\"label\":\"case ZombieState.Run:\",\"kind\":20,\"sortText\":\"case 0002\",\"detail\":\"2\"}"));
    PURR_CHECK(offers(starts, "case ZombieState.None:") && !offers(starts, "case ZombieState.Jump:")
               && !offers(starts, "case ZombieState.Idle:") && !has(starts, "\"preselect\""));
    const char *after = complete(ZOMBIES ZOMBIE_SWITCH "        case ZombieState.Idle:\n        $\n    }\n}\n");
    PURR_CHECK(offers(after, "case") && offers(after, "break") && offers(after, "if") && offers(after, "case ZombieState.Run:"));
    PURR_CHECK(offers(complete(ZOMBIES ZOMBIE_SWITCH "        default:\n            $\n    }\n}\n"), "break"));
    const char *choice = complete(ZOMBIES ZOMBIE_SWITCH "        case ZombieState.Idle:\n            zombie.n = zombie.n > 0 ? 1 : $\n"
                                  "    }\n}\n");
    PURR_CHECK(!offers(choice, "break") && !offers(choice, "case ZombieState.Run:") && offers(choice, "zombie"));
    const char *inner = complete(ZOMBIES ZOMBIE_SWITCH "        case ZombieState.Idle:\n        {\n            $\n        }\n    }\n}\n");
    PURR_CHECK(offers(inner, "break") && !offers(inner, "case ZombieState.Run:"));

    const char *number = complete(ZOMBIES "system Animate(mut Zombie zombie)\n{\n    switch (zombie.n)\n    {\n        case $\n    }\n}\n");
    PURR_CHECK(offers(number, "zombie") && !offers(number, "ZombieState.Run"));
    const char *number_start = complete(ZOMBIES "system Animate(mut Zombie zombie)\n{\n    switch (zombie.n)\n    {\n"
                                        "        case 1:\n            $\n    }\n}\n");
    PURR_CHECK(offers(number_start, "break") && !has(number_start, "\"label\":\"case "));

    open_document(ZOMBIES ZOMBIE_SWITCH "        case ZombieState.Run: zombie.n = 1; break;\n        case ZombieState.Jump: zombie.n = 2; break;\n"
                  "        case ZombieState.Idle:\n        case ZombieState.None:\n        default:\n            break;\n    }\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
#undef ZOMBIE_SWITCH
#undef ZOMBIES
}

// An enum's name converts an int, Phase(5): there the name is the enum.
PURR_TEST(lsp_enum_conversion)
{
    start();
#define PHASES "enum Phase { Warmup, Playing = 5 }\nsingleton Match { Phase phase; int n; }\nscene Main { }\n"
    static const char game[] = PHASES "system S(mut Match match)\n{\n    match.phase = Pha$se(match.n);\n}\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "enum Phase"));
    PURR_CHECK(has(hover, "`Phase(number)` converts a number to `Phase`"));
    PURR_CHECK(!has(hover, "low 8 bits"));
    PURR_CHECK(has(request("textDocument/definition"), "\"start\":{\"line\":0,\"character\":5}"));
    PURR_CHECK(count(request_with("textDocument/references", "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 3);
    request_with("textDocument/rename", "\"newName\":\"Stage\"");
    const char *renamed = apply_reply(game, "file:///test.purr");
    PURR_CHECK(has(renamed, "enum Stage") && has(renamed, "Stage phase;") && has(renamed, "match.phase = Stage(match.n);"));

    open_document(PHASES "system S(mut Match match)\n{\n    match.phase = Phase($\n}\n");
    const char *signature = request("textDocument/signatureHelp");
    PURR_CHECK(has(signature, "Phase(int number)"));
    PURR_CHECK(has(signature, "A number no member has stays as it is"));
    PURR_CHECK(offers(complete(PHASES "system S(mut Match match)\n{\n    match.phase = $\n}\n"), "Phase"));

    open_document(PHASES "system S(mut Match match)\n{\n    match.phase = Phase(5);\n}\n");
    const char *hints = request_at("file:///test.purr", "textDocument/inlayHint", 0, 0,
                                   "\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":30,\"character\":0}}");
    PURR_CHECK(has(hints, "{\"position\":{\"line\":5,\"character\":24},\"label\":\"number:\",\"kind\":2"));

    open_document(PHASES "system S(mut Match match)\n{\n    match.phase = Pha$se(1.5);\n}\n");
    PURR_CHECK(has(last_sent(), "Phase(...) converts an int, not float"));
    PURR_CHECK(has(request("textDocument/hover"), "enum Phase"));
    PURR_CHECK(has(request("textDocument/definition"), "\"start\":{\"line\":0,\"character\":5}"));

    open_document("enum Voxel : byte { Air, Stone }\nsingleton Terrain { Voxel under; int n; }\nscene Main { }\n"
                  "system S(mut Terrain terrain)\n{\n    terrain.under = Vox$el(terrain.n);\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "its low 8 bits"));

    static const char qualified[] = "namespace Combat;\nenum Phase { Warmup, Playing }\nsingleton Match { Phase phase; int n; }\n"
                                 "scene Main { }\nsystem S(mut Match match)\n{\n    match.phase = Combat.Pha$se(match.n);\n}\n";
    open_document(qualified);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "enum Phase"));
    PURR_CHECK(has(request("textDocument/definition"), "\"start\":{\"line\":1,\"character\":5}"));
    request_with("textDocument/rename", "\"newName\":\"Stage\"");
    renamed = apply_reply(qualified, "file:///test.purr");
    PURR_CHECK(has(renamed, "enum Stage") && has(renamed, "match.phase = Combat.Stage(match.n);"));
    open_document("namespace Combat;\nenum Phase { Warmup, Playing }\nsingleton Match { Phase phase; int n; }\n"
                  "scene Main { }\nsystem S(mut Match match)\n{\n    match.phase = Combat.Phase($\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "Phase(int number)"));

    open_document(PHASES "system S(World world, mut Match match)\n{\n    match.n = int(world.Ge$t<Phase>(default));\n}\n");
    PURR_CHECK(has(last_sent(), "'Phase' is an enum"));
    PURR_CHECK(!has(request("textDocument/hover"), "`Phase(number)`"));
    PURR_CHECK(has(request_with("textDocument/rename", "\"newName\":\"Stage\""), "\"error\""));
#undef PHASES
}

PURR_TEST(lsp_enum_count_and_cast_diagnostic)
{
    start();
#define COUNT_GAME "enum Direction { North, East = 10, Count = 10 }\nsingleton Match { int n; }\nscene Main { }\n"
    const char *completion = complete(COUNT_GAME "system S(mut Match match) { match.n = Direction.$; }\n");
    PURR_CHECK(offers(completion, "Count"));
    PURR_CHECK(offers(completion, "Count()"));
    PURR_CHECK(has(completion, "Count() -> int"));
    open_document(COUNT_GAME "system S(mut Match match) { match.n = Direction.Co$unt(); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "Direction.Count() -> int"));
    PURR_CHECK(has(hover, "A constant: 3"));
    PURR_CHECK(has(hover, "ones that share a value"));
    open_document(COUNT_GAME "system S(mut Match match) { match.n = Direction.Count($); }\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "Direction.Count() -> int"));
    open_document(COUNT_GAME "int Number(Direction direction) { return direction.Count($); }\n");
    PURR_CHECK(!has(request("textDocument/signatureHelp"), "Direction.Count() -> int"));

    static const char qualified[] = "namespace Game;\nenum Direction { North, East }\n"
                                    "singleton Match { int n; }\nscene Main { }\n"
                                    "system S(mut Match match) { match.n = Game.Direc$tion.Count(); }\n";
    open_document(qualified);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/definition"), "\"start\":{\"line\":1,\"character\":5}"));
    request_with("textDocument/rename", "\"newName\":\"Heading\"");
    PURR_CHECK(has(apply_reply(qualified, "file:///test.purr"), "Game.Heading.Count()"));

    open_document(COUNT_GAME "int Number(Direction direction) { return (int)direct$ion; }\n");
    PURR_CHECK(has(last_sent(), "Purr has no '(int)value' cast"));
    PURR_CHECK(has(last_sent(), "write 'int(direction)'"));
    open_document(COUNT_GAME "int Number(int value) { mut int n = (value) - 1; int[2] values = [n, value];"
                             " return ((values)[0]) + (n)++; }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
#undef COUNT_GAME
}

PURR_TEST(lsp_enum_values_and_order)
{
    start();
#define VALUES_GAME "enum Direction { North, East = 10, South }\nsingleton Match { int n; Direction d; }\nscene Main { }\n"
    const char *completion = complete(VALUES_GAME "system S(mut Match match) { match.n = Direction.$; }\n");
    PURR_CHECK(offers(completion, "Values()"));
    PURR_CHECK(has(completion, "Values() -> array"));
    open_document(VALUES_GAME "system S(mut Match match)\n{\n    foreach (var d in Direction.Val$ues())\n"
                              "    {\n        if (d > match.d && d <= .South) match.n++;\n    }\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "Direction.Values() -> Direction[3]"));
    PURR_CHECK(has(hover, "declared member once, in order") || has(hover, "declared member once, in order"));
    open_document(VALUES_GAME "system S(mut Match match) { var all = Direction.Values($); }\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "Direction.Values() -> Direction[3]"));
#undef VALUES_GAME
}

PURR_TEST(lsp_scheduling_phases)
{
    start();
    static const char declarations[] = "enum Phases { Setup = 30, Objects = 2, UI = 10 }\n"
                                       "const int OFFSET = 4;\nconst float SCALE = 0.5;\n"
                                       "scene Main { }\nview Existing() { }\n";
    char text[2048];

    snprintf(text, sizeof text, "%s[$]\nview V() { }\n", declarations);
    PURR_CHECK(offers(complete(text), "Stage"));
    snprintf(text, sizeof text, "%s[Stage($)]\nview V() { }\n", declarations);
    const char *completion = complete(text);
    PURR_CHECK(offers(completion, "Phases"));
    PURR_CHECK(!offers(completion, "Existing"));
    snprintf(text, sizeof text, "%s[After($)]\nview V() { }\n", declarations);
    completion = complete(text);
    PURR_CHECK(offers(completion, "Phases") && offers(completion, "Existing"));
    snprintf(text, sizeof text, "%s[Stage(Phases.$)]\nview V() { }\n", declarations);
    completion = complete(text);
    PURR_CHECK(offers(completion, "Setup") && offers(completion, "Objects") && offers(completion, "UI"));
    snprintf(text, sizeof text, "%s[Stage(Phases.Objects, -$OFFSET)]\nview V() { }\n", declarations);
    completion = complete(text);
    PURR_CHECK(offers(completion, "OFFSET"));
    PURR_CHECK(!offers(completion, "Existing") && !offers(completion, "Phases") && !offers(completion, "SCALE"));
    snprintf(text, sizeof text, "%s[Stage(Phases.Objects, ($OFFSET + 1))]\nview V() { }\n", declarations);
    PURR_CHECK(offers(complete(text), "OFFSET"));

    static const char game[] = "enum Phases { Setup = 30, Objects = 2, UI = 10 }\n"
                               "const int OFFSET = 4;\nscene Main { }\n"
                               "[Stage(Phases.Obj$ects, -OFFSET)]\nview DrawScene() { }\n"
                               "[After(Phases.Objects)]\nview Present() { }\n"
                               "[Stage(Phases.UI)]\nview Overlay() { }\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "Phases.Objects = 2"));
    PURR_CHECK(has(request("textDocument/definition"), "\"start\":{\"line\":0,\"character\":26}"));
    PURR_CHECK(count(request_with("textDocument/references", "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 3);
    request_with("textDocument/rename", "\"newName\":\"Geometry\"");
    const char *renamed = apply_reply(game, "file:///test.purr");
    PURR_CHECK(has(renamed, "Geometry = 2") && has(renamed, "Stage(Phases.Geometry, -OFFSET)")
               && has(renamed, "After(Phases.Geometry)"));

    snprintf(text, sizeof text, "%s[Stage(Pha$ses.Objects, -OFFSET)]\nview V() { }\n", declarations);
    open_document(text);
    PURR_CHECK(has(request("textDocument/hover"), "enum Phases"));
    PURR_CHECK(has(request("textDocument/definition"), "\"start\":{\"line\":0,\"character\":5}"));
    request_with("textDocument/rename", "\"newName\":\"FrameStages\"");
    renamed = apply_reply(text, "file:///test.purr");
    PURR_CHECK(has(renamed, "enum FrameStages") && has(renamed, "Stage(FrameStages.Objects, -OFFSET)"));

    snprintf(text, sizeof text, "%s[Stage(Phases.Objects, -OFF$SET)]\nview V() { }\n", declarations);
    open_document(text);
    PURR_CHECK(has(request("textDocument/hover"), "const int OFFSET = 4"));
    PURR_CHECK(has(request("textDocument/definition"), "\"start\":{\"line\":1,\"character\":10}"));
    PURR_CHECK(count(request_with("textDocument/references", "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 2);

    snprintf(text, sizeof text, "%s[Sta$ge(Phases.Objects, -OFFSET)]\nview V() { }\n", declarations);
    open_document(text);
    PURR_CHECK(has(request("textDocument/hover"), "enum's declaration order"));
    snprintf(text, sizeof text, "%s[Stage(Phases.Objects, -OFFSET)]\nview V$() { }\n", declarations);
    open_document(text);
    PURR_CHECK(has(request("textDocument/hover"), "Phase `Phases.Objects`, offset -4"));
    snprintf(text, sizeof text, "%s[Stage(Phases.Objects, $-OFFSET)]\nview V() { }\n", declarations);
    open_document(text);
    const char *signature = request("textDocument/signatureHelp");
    PURR_CHECK(has(signature, "Stage(Stages.Phase, int offset = 0)"));
    PURR_CHECK(has(signature, "\"activeParameter\":1"));

    open_document("namespace Paint;\nenum Phases { Objects }\nscene Main { }\n"
                  "[Stage(Paint.Pha$ses.Objects)]\nview V() { }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/definition"), "\"start\":{\"line\":1,\"character\":5}"));
    completion = complete("namespace Paint;\nenum Phases { Objects }\nscene Main { }\n"
                          "[Stage(Paint.$)]\nview V() { }\n");
    PURR_CHECK(offers(completion, "Phases") && !offers(completion, "Main") && !offers(completion, "V"));
}

PURR_TEST(lsp_constants)
{
    start();
    static const char game[] = "const int MAX = 100;\nconst float2 ORIGIN = float2(1, 2);\nstruct Stats { int armor; }\n"
                               "const Stats START = Stats { armor = MAX / 2 };\nsingleton Match { int n = MAX; float x; }\n"
                               "scene Main { }\nsystem S(mut Match match)\n{\n    match.n += MAX;\n    match.x = ORIGIN.y;\n}\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(format_reply(game), "\"result\":[]"));

    open_document("const int MAX = 100;\nsingleton Match { int n; }\nscene Main { }\n"
                  "system S(mut Match match) { match.n += M$AX; }\n");
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "const int MAX = 100"));
    PURR_CHECK(has(hover, "Constant: the same on every machine"));
    PURR_CHECK(has(request("textDocument/definition"), "\"range\":{\"start\":{\"line\":0,\"character\":10}"));
    PURR_CHECK(count(request_with("textDocument/references", "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 2);

    open_document("struct Stats { int armor; }\nconst Stats ST$ART = Stats { armor = 2 };\nscene Main { }\n");
    PURR_CHECK(has(request("textDocument/hover"), "const Stats START = Stats { armor = 2 }"));

    const char *in_code = complete("const int MAX = 100;\nsingleton Match { int n; }\nscene Main { }\n"
                                   "system S(mut Match match) { match.n = $ }\n");
    PURR_CHECK(offers(in_code, "MAX"));
    PURR_CHECK(offers(complete("const int MAX = 100;\nsingleton Match { int n = $ }\nscene Main { }\n"), "MAX"));
    PURR_CHECK(offers(complete("const float2 ORIGIN = float2(1, 2);\nsingleton Match { float x; }\nscene Main { }\n"
                               "system S(mut Match match) { match.x = ORIGIN.$ }\n"),
                      "y"));
    PURR_CHECK(offers(complete("$\n"), "const"));

    open_document(game);
    const char *symbols = request("textDocument/documentSymbol");
    PURR_CHECK(has(symbols, "\"name\":\"MAX\",\"detail\":\"const\",\"kind\":14"));

    static const char program[] = "const int MAX = 100;\nsingleton Match { int n = MAX; }\nscene Main { }\n"
                                  "system S(mut Match match) { match.n += MAX; }\n";
    open_document("const int M$AX = 100;\nsingleton Match { int n = MAX; }\nscene Main { }\n"
                  "system S(mut Match match) { match.n += MAX; }\n");
    PURR_CHECK(has(request("textDocument/prepareRename"), "\"result\":{\"start\""));
    request_with("textDocument/rename", "\"newName\":\"LIMIT\"");
    const char *renamed = apply_reply(program, "file:///test.purr");
    PURR_CHECK(has(renamed, "const int LIMIT = 100;"));
    PURR_CHECK(has(renamed, "int n = LIMIT;"));
    PURR_CHECK(has(renamed, "match.n += LIMIT;"));
    PURR_CHECK(!has(renamed, "MAX"));
}

PURR_TEST(lsp_settings)
{
    start();
    static const char game[] = "const int RATE = 30;\n\nsettings\n{\n    title = \"Asteroids\";\n    tickRate = RATE;\n}\n\n"
                               "scene Main { }\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(format_reply(game), "\"result\":[]"));

    open_document("settings\n{\n    tick$Rate = 30;\n}\nscene Main { }\n");
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "int tickRate"));
    PURR_CHECK(has(hover, "Default: 60."));
    PURR_CHECK(has(request("textDocument/prepareRename"), "Settings are the engine's"));
    open_document("settings\n{\n    hostMig$ration = true;\n}\nscene Main { }\n");
    PURR_CHECK(has(request("textDocument/hover"), "bool hostMigration"));
    open_document("settings\n{\n    sta$ts = true;\n}\nscene Main { }\n");
    hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "bool stats"));
    PURR_CHECK(has(hover, "Asks the host program") && has(hover, "The standard host shows none"));
    open_document("settings\n{\n    vers$ion = \"1.2.0\";\n}\nscene Main { }\n");
    hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "string version"));
    PURR_CHECK(has(hover, "Default: 1.0."));

    const char *empty = complete("settings\n{\n    $\n}\nscene Main { }\n");
    PURR_CHECK(offers(empty, "tickRate"));
    PURR_CHECK(offers(empty, "title"));
    PURR_CHECK(offers(empty, "appId"));
    PURR_CHECK(offers(empty, "version"));
    PURR_CHECK(!offers(empty, "float3"));
    open_document("settings { version = \"v2\"; }\nscene Main { }\n");
    PURR_CHECK(has(last_sent(), "isn't a valid version on both Android and iOS"));
    const char *rest = complete("settings\n{\n    tickRate = 30;\n    $\n}\nscene Main { }\n");
    PURR_CHECK(!offers(rest, "tickRate"));
    PURR_CHECK(offers(rest, "title"));
    PURR_CHECK(offers(complete("const int RATE = 30;\nsettings\n{\n    tickRate = $\n}\nscene Main { }\n"), "RATE"));
    PURR_CHECK(offers(complete("scene Main { }\n$\n"), "settings"));

    open_document("settings { tickRate = 30; }\nsettings { title = \"x\"; }\nscene Main { }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *other = complete("settings { tickRate = 30; }\nsettings\n{\n    stats = true;\n    $\n}\nscene Main { }\n");
    PURR_CHECK(!offers(other, "tickRate") && !offers(other, "stats"));
    PURR_CHECK(offers(other, "title"));
    PURR_CHECK(offers(complete("settings\n{\n    $\n}\nsettings { tickRate = 30; }\nscene Main { }\n"), "title"));

    open_document(game);
    const char *symbols = request("textDocument/documentSymbol");
    PURR_CHECK(has(symbols, "\"name\":\"settings\",\"detail\":\"the engine's\",\"kind\":19"));
    PURR_CHECK(has(symbols, "\"name\":\"tickRate\",\"kind\":7"));

    open_document("settings { tickRat = 30; }\nscene Main { }\n");
    PURR_CHECK(has(last_sent(), "did you mean 'tickRate'?"));
}

PURR_TEST(lsp_default_value)
{
    start();
    open_document("scene Main { }\nextern void ShowCircle(float2 center, float radius, Color color);\n"
                  "view Render(with Main)\n{\n    ShowCircle(def$ault, 5, Color.yellow);\n}\n");
    PURR_CHECK(has(sent[0], "\"diagnostics\":[]"));
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "default: float2"));
    PURR_CHECK(has(hover, "All zeros: the default value of `float2`"));

    open_document("struct Stats { int armor = 3; }\nsingleton S { Stats stats; }\nscene Main { }\n"
                  "system Reset(mut S s) { s.stats = defa$ult; }\n");
    PURR_CHECK(has(request("textDocument/hover"), "`Stats { }`: each field's default"));

    PURR_CHECK(offers(complete("singleton S { int n; }\nscene Main { }\nsystem Reset(mut S s) { s.n = $ }\n"), "default"));

    static const char tidy[] = "singleton S { int n; bool on; }\nscene Main { }\n"
                               "system Pick(mut S s)\n{\n    s.n = s.on ? default : 2;\n    s.n = s.on ? 1 : default;\n}\n";
    PURR_CHECK(has(format_reply(tidy), "\"result\":[]"));
}

// A type inside another's <> is placed where it's written, through the '>>' closing two and any spacing.
PURR_TEST(lsp_nested_types_are_placed_from_the_tree)
{
    start();
    open_document("asset List<Grid2<Color>> frames = \"*.png\";\n"
                  "asset Map< string , List<byte> > files = \"*.bin\";\n"
                  "scene Main { }\n");
    PURR_CHECK(has(hover_at(0, 17), "A color: r, g, b and a from 0 to 1"));
    PURR_CHECK(has(hover_at(0, 12), "Cells at positions"));
    PURR_CHECK(has(hover_at(0, 7), "A list that grows and shrinks"));
    PURR_CHECK(has(hover_at(1, 27), "An unsigned 8-bit integer"));
    PURR_CHECK(has(hover_at(1, 21), "A list that grows and shrinks"));
    PURR_CHECK(has(hover_at(1, 7), "Values by key"));
}

// An array's type names its element before the [N].
PURR_TEST(lsp_arrays_hover_and_count)
{
    start();
    open_document("const int CAP = 4;\n"
                  "component Ring { int[CAP] cells; float[2][3] grid; }\n"
                  "scene Main { }\n"
                  "event(EarlySpawned) Setup(with Main) { Spawn(Ring); }\n"
                  "system Spin(mut Ring ring) { ring.cells[0] = ring.cells.cou$nt; ring.grid[1][2] = 1; }\n");
    PURR_CHECK(has(sent[0], "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "How many elements the array holds. This is a constant."));
    PURR_CHECK(has(hover_at(1, 17), "A 32-bit integer"));
    PURR_CHECK(has(hover_at(1, 36), "32-bit float"));
    const char *members = complete("const int CAP = 4;\ncomponent Ring { int[CAP] cells; }\nscene Main { }\n"
                                   "system S(Ring r) { var n = r.cells.$; }\n");
    PURR_CHECK(offers(members, "count"));
    PURR_CHECK(has(members, "How many elements the array holds. This is a constant."));
}

PURR_TEST(lsp_asset_reference_members)
{
    start();
    open_document("component Art { Asset<Mesh<Vertex3>> model; }\nscene Main {}\n"
                  "system Read(Art art) { Debug.Assert(art.model.Va$lue.indices.count == 0); }\n"
                  "event(EarlySpawned) Begin(with Main) { Spawn(Art); }\n");
    PURR_CHECK(has(sent[0], "\"diagnostics\":[]"));
    const char *members = complete("component Art { Asset<Mesh<Vertex3>> model; }\nscene Main {}\n"
                                   "system Read(Art art) { var model = art.model.$; }\n");
    PURR_CHECK(offers(members, "Value"));
    PURR_CHECK(offers(members, "vertices") && offers(members, "indices"));
    PURR_CHECK(!offers(members, "id"));
    PURR_CHECK(offers(complete("component Art { $ }\nscene Main {}\n"), "Asset"));
    PURR_CHECK(offers(complete("component Art { Asset<Mesh<Vertex3>> model; }\nscene Main {}\n"
                             "system Read(Art art) { var model = art.model.Value.$; }\n"), "indices"));
}

PURR_TEST(lsp_skinned_asset_reference_aliases_and_dynamic_value_members)
{
    start();
    open_document("using Model = SkinnedMesh<Vertex3>;\nusing Reference = Asset<Model>;\n"
                  "component Art { Reference model; }\nscene Main;\n"
                  "system Read(Art art) { Debug.Assert(art.model.Va$lue.vertices.count == 0); }\n"
                  "event(EarlySpawned) Begin(with Main) { Spawn(Art); }\n");
    PURR_CHECK(has(sent[0], "\"diagnostics\":[]"));
    const char *members = complete("using Model = SkinnedMesh<Vertex3>;\nusing Reference = Asset<Model>;\n"
                                   "component Art { Reference model; }\nscene Main;\n"
                                   "system Read(Art art) { var model = art.model.$; }\n");
    PURR_CHECK(offers(members, "Value") && has(members, "SkinnedMesh<Vertex3>"));
    PURR_CHECK(!offers(members, "id") && !offers(members, "animations"));
    members = complete("component Art { Asset<SkinnedMesh<Vertex3>> model; }\nscene Main;\n"
                       "system Read(Art art) { var model = art.model.Value.$; }\n");
    PURR_CHECK(offers(members, "vertices") && offers(members, "indices") && offers(members, "defaultPose"));
    PURR_CHECK(offers(members, "animations") && offers(members, "skeleton") && !offers(members, "data"));
    members = complete("component Art { Asset<SkinnedMesh<Vertex3>> model; }\nscene Main;\n"
                       "system Read(Art art) { var clips = art.model.Value.animations.$; }\n");
    PURR_CHECK(offers(members, "count") && offers(members, "TryGetByName") && offers(members, "TryGetAt"));
}

PURR_TEST(lsp_byte_scalar_hover_and_completion)
{
    start();
    open_document("singleton Data { by$te value = 255; List<byte> content = [0, 255]; }\nscene Main { }\n");
    PURR_CHECK(has(sent[0], "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "An unsigned 8-bit integer, from 0 to 255"));
    PURR_CHECK(offers(complete("singleton Data { $ }\nscene Main { }\n"), "byte"));
    open_document("singleton Data { byte value; }\nscene Main { }\nsystem Reset(mut Data data) { data.value = def$ault; }\n");
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "default: byte") && has(hover, "`0`"));
}

// char: hover, completion, what text's index and foreach give, its default, and literals the formatter leaves as written.
PURR_TEST(lsp_char_hover_completion_and_format)
{
    start();
    open_document("singleton Data { ch$ar mark = 'a'; string plan = \"ab\"; }\nscene Main { }\n"
                  "system Read(mut Data data)\n{\n    var first = data.plan[0];\n"
                  "    foreach (var each in data.plan) data.mark = each == first ? '{' : each;\n}\n");
    PURR_CHECK(has(sent[0], "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "One character: a Unicode code point"));
    PURR_CHECK(has(hover_at(4, 9), "char"));
    PURR_CHECK(has(hover_at(5, 18), "char"));
    PURR_CHECK(offers(complete("singleton Data { $ }\nscene Main { }\n"), "char"));
    open_document("singleton Data { char mark; }\nscene Main { }\nsystem Reset(mut Data data) { data.mark = def$ault; }\n");
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "default: char") && has(hover, "meaning no character"));

    static const char messy[] =
        "singleton Data { char mark; int n; }\nscene Main { }\nsystem S(mut Data data)\n{\n"
        "if(data.mark=='{'||data.mark== '\\'' )data.n=data.mark-'0';\nswitch(data.mark)\n{\ncase '}' :\ndata.n=1;\nbreak;\n}\n}\n";
    static const char expected[] =
        "singleton Data { char mark; int n; }\nscene Main { }\nsystem S(mut Data data)\n{\n"
        "    if (data.mark == '{' || data.mark == '\\'') data.n = data.mark - '0';\n    switch (data.mark)\n    {\n"
        "        case '}':\n            data.n = 1;\n            break;\n    }\n}\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
    PURR_CHECK(has(format_reply(expected), "\"result\":[]"));
}

PURR_TEST(lsp_format_switch)
{
    start();
    static const char messy[] =
        "enum Phase { Warmup, Playing }\nsingleton Match { Phase phase; int n; }\nsystem Main() { }\n"
        "system S(mut Match match)\n{\nswitch (match.phase)\n{\ncase Phase.Warmup :\nmatch.n = 1;\nbreak;\n"
        "default:\n// Nothing to do\nif (match.n > 1) { match.n = 0; }\nbreak;\n}\n}\n";
    static const char expected[] =
        "enum Phase { Warmup, Playing }\nsingleton Match { Phase phase; int n; }\nsystem Main() { }\n"
        "system S(mut Match match)\n{\n    switch (match.phase)\n    {\n        case Phase.Warmup:\n            match.n = 1;\n"
        "            break;\n        default:\n            // Nothing to do\n            if (match.n > 1) { match.n = 0; }\n"
        "            break;\n    }\n}\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
    PURR_CHECK(has(format_reply(expected), "\"result\":[]"));
}


// A block handed to a function as its Action, and Frame, this machine's frame.
PURR_TEST(lsp_action_blocks_and_frame)
{
    start();
    static const char game[] =
        "local singleton Menu { bool open; float volume; }\nscene Main { }\n\n"
        "void Section(string title, mut bool open, Action content)\n{\n    Debug.Log(title);\n    open = !open;\n"
        "    if (open) content();\n}\n\n"
        "void Twice(Action content)\n{\n    content();\n    content();\n}\n\n"
        "view Options(mut Menu menu)\n{\n    Twice()\n    {\n"
        "        Section(\"Volume\", menu.open)\n        {\n            menu.volume = Math.Clamp(menu.volume + 0.1, 0, 1);\n"
        "        }\n    }\n}\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(format_reply(game), "\"result\":[]"));

    open_document("scene Main { }\nvoid Twice(Action content) { con$tent(); content(); }\n");
    PURR_CHECK(has(request("textDocument/hover"), "Action content"));

    PURR_CHECK(offers(complete("scene Main { }\nview V()\n{\n    $\n}\n"), "Frame"));
    PURR_CHECK(offers(complete("scene Main { }\nvoid F()\n{\n    $\n}\n"), "Frame"));
    PURR_CHECK(offers(complete("scene Main { }\nlocal event E { }\nlocal event(E) H()\n{\n    $\n}\n"), "Frame"));
    PURR_CHECK(!offers(complete("scene Main { }\nsystem S()\n{\n    $\n}\n"), "Frame"));
    PURR_CHECK(offers(complete("scene Main { }\nview V()\n{\n    var dt = Frame.$;\n}\n"), "dt"));
    PURR_CHECK(!offers(complete("scene Main { }\nsystem S()\n{\n    var dt = Frame.$;\n}\n"), "dt"));
    open_document("local singleton Fx { float age; }\nscene Main { }\nview V(mut Fx fx) { fx.age += Frame.d$t; }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *frame = request("textDocument/hover");
    PURR_CHECK(has(frame, "Frame.dt: float"));
    PURR_CHECK(has(frame, "Seconds since this machine's last frame"));
    PURR_CHECK(has(frame, "In match code, use `Time.dt`"));
    open_document("local singleton Fx { float age; }\nscene Main { }\nview V(mut Fx fx) { fx.age += Fra$me.dt; }\n");
    PURR_CHECK(has(request("textDocument/hover"), "This machine's frame"));
    PURR_CHECK(has(last_sent(), "For a running clock, add up `Frame.dt` in local state"));
    PURR_CHECK(has(request("textDocument/prepareRename"), "Built-in names can't be renamed"));
    open_document("singleton Clock { float age; }\nscene Main { }\nsystem S(mut Clock clock)\n{\n    clock.age += Frame.dt;\n}\n");
    PURR_CHECK(has(last_sent(), "so it can't read Frame.dt"));
    PURR_CHECK(has(last_sent(), "time.dt"));
    open_document("local singleton Fx { float age; }\nscene Main { }\nview V(mut Fx fx)\n{\n    fx.age = Frame.t;\n}\n");
    PURR_CHECK(has(last_sent(), "Frame has no member 't'") && has(last_sent(), "add up 'Frame.dt' in a local field"));
    PURR_CHECK(has(last_sent(), "read 'time.t'") && !has(last_sent(), "did you mean"));
    PURR_CHECK(!has(actions_at(4), "Change to 'dt'"));
    open_document("local singleton Fx { float age; }\nscene Main { }\nview V(mut Fx fx)\n{\n    fx.age = Frame.DT;\n}\n");
    PURR_CHECK(has(last_sent(), "did you mean 'dt'?") && has(actions_at(4), "Change to 'dt'"));

    open_document("local singleton M { bool on; }\nscene Main { }\nvoid Twice(Action content) { content(); content(); }\n"
                  "view V(mut M m)\n{\n    Twice()\n    {\n        m.o$n = true;\n    }\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "bool on"));
}

PURR_TEST(lsp_format_blocks)
{
    start();
    static const char messy[] = "scene Main { }\nview V()\n{\nMenu.Row() {\nMenu.Label(\"a\");\n}\n"
                                "Menu.Column() { Menu.Label(\"b\"); }\n}\n";
    static const char expected[] = "scene Main { }\nview V()\n{\n    Menu.Row()\n    {\n        Menu.Label(\"a\");\n"
                                   "    }\n    Menu.Column() { Menu.Label(\"b\"); }\n}\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
}


PURR_TEST(lsp_loops)
{
    start();
    static const char game[] = "component Tally { int n; }\nscene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Tally); }\n\n"
                               "system Count(mut Tally t)\n{\n    for (var i = 0; i < 10; i++)\n    {\n"
                               "        if (i % 2 == 1) continue;\n        t.n += i;\n    }\n"
                               "    mut var left = 3;\n    while (left > 0) { left--; }\n}\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(format_reply(game), "\"result\":[]"));

    PURR_CHECK(offers(complete("component Tally { int n; }\nscene Main { }\nsystem S(mut Tally t)\n{\n"
                               "    for (var index = 0; index < 3; index++)\n    {\n        t.n = $\n    }\n}\n"),
                      "index"));
    PURR_CHECK(offers(complete("scene Main { }\nsystem S()\n{\n    $\n}\n"), "while"));
    open_document("component Tally { int n; }\nscene Main { }\nsystem S(mut Tally t)\n{\n"
                  "    for (var index = 0; index < 3; index++) t.n += ind$ex;\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "int index"));
}

PURR_TEST(lsp_errors_as_values)
{
    start();
    static const char game[] =
        "enum ParseError { Empty }\n\n"
        "int Parse(string text) fails ParseError\n{\n    if (text == \"\") fail ParseError.Empty;\n    return 1;\n}\n\n"
        "int? Find(int x)\n{\n    if (x > 0) return x;\n    return null;\n}\n\n"
        "int Twice(string text) fails ParseError\n{\n    var n = try Parse(text);\n"
        "    if (Parse(text) is int m && m > 0) return m;\n    return (Find(n) ?? 0) + Parse(text)! - 1;\n}\n\n"
        "scene Main { }\nsystem S()\n{\n    Parse(\"1\");\n}\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "'Parse' can fail, and its error is ignored"));
    PURR_CHECK(has(last_sent(), "\"severity\":2"));
    PURR_CHECK(count(last_sent(), "\"severity\"") == 1);
    PURR_CHECK(has(format_reply(game), "\"result\":[]"));

    PURR_CHECK(offers(complete("enum E { A }\nint P() fails E { return 1; }\nscene Main { }\n"
                               "system S()\n{\n    if (P() is int score)\n    {\n        var x = $\n    }\n}\n"),
                      "score"));
    PURR_CHECK(!offers(complete("enum E { A }\nint P() fails E { return 1; }\nscene Main { }\n"
                                "system S()\n{\n    if (P() is int score) { }\n    var x = $\n}\n"),
                       "score"));
    const char *in_failing = complete("enum E { A }\nint P() fails E\n{\n    $\n}\nscene Main { }\n");
    PURR_CHECK(offers(in_failing, "fail"));
    PURR_CHECK(offers(in_failing, "try"));
    PURR_CHECK(!offers(complete("scene Main { }\nsystem S()\n{\n    $\n}\n"), "fail"));

    open_document("enum E { A }\nint P() fails E { return 1; }\nscene Main { }\nsystem S()\n{\n    var x = P$() ?? 0;\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "int P() fails E"));
    open_document("enum E { A }\nint P() fails E { return 1; }\nscene Main { }\n"
                  "system S()\n{\n    if (P() is int sc$ore) { }\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "int score"));
    open_document("int? F() { return nu$ll; }\nscene Main { }\n");
    PURR_CHECK(has(request("textDocument/hover"), "null: int?"));
}

PURR_TEST(lsp_format_errors_as_values)
{
    start();
    static const char messy[] = "enum E { A }\nint ? Find(int x)\n{\nreturn null;\n}\n"
                                "int P(int ? y) fails E\n{\nint ? z = y;\nvar a = try P(1)+1;\n"
                                "return (z??Find(2) ??0)+P(3) ! -a;\n}\nscene Main { }\n";
    static const char expected[] = "enum E { A }\nint? Find(int x)\n{\n    return null;\n}\n"
                                   "int P(int? y) fails E\n{\n    int? z = y;\n    var a = try P(1) + 1;\n"
                                   "    return (z ?? Find(2) ?? 0) + P(3)! - a;\n}\nscene Main { }\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
    PURR_CHECK(has(format_reply(expected), "\"result\":[]"));
}

PURR_TEST(lsp_async)
{
    start();
    static const char game[] =
        "singleton Log { int n; }\n\n"
        "async int Doubled(int x)\n{\n    await Wait.Ticks(1);\n    return x * 2;\n}\n\n"
        "async event(EarlySpawned) Count(mut Log log)\n{\n    log.n = await Doubled(2) + 1;\n}\n\n"
        "scene Main { }\nsystem S(Log log)\n{\n    if (log.n == 0) Doubled(1);\n}\n";
    open_document(game);
    PURR_CHECK(!has(last_sent(), "\"severity\""));
    if (has(last_sent(), "\"severity\"")) printf("%s\n", last_sent());
    PURR_CHECK(has(format_reply(game), "\"result\":[]"));
    static const char messy[] = "async void F( )\n{\nawait Wait.Frames( 2 );\n}\nscene Main { }\n";
    static const char expected[] = "async void F()\n{\n    await Wait.Frames(2);\n}\nscene Main { }\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);

    const char *in_async = complete("async void F()\n{\n    $\n}\nscene Main { }\n");
    PURR_CHECK(offers(in_async, "await"));
    PURR_CHECK(offers(in_async, "Wait"));
    PURR_CHECK(!offers(complete("scene Main { }\nsystem S()\n{\n    $\n}\n"), "await"));
    const char *waits = complete("async void F()\n{\n    await Wait.$\n}\nscene Main { }\n");
    PURR_CHECK(offers(waits, "Ticks") && offers(waits, "Frames") && offers(waits, "Seconds"));
    PURR_CHECK(offers(complete("$"), "async function"));

    open_document("async int D() { await Wait.Ticks(1); return 1; }\nscene Main { }\nsystem S()\n{\n    D$();\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "async int D()"));
    open_document("async void F()\n{\n    await Wait.Sec$onds(1);\n}\nscene Main { }\n");
    PURR_CHECK(has(request("textDocument/hover"), "await Wait.Seconds(float seconds)"));
}

PURR_TEST(lsp_format_loops)
{
    start();
    static const char messy[] = "scene Main { }\nsystem S()\n{\nmut var n = 0;\nfor(var i=0;i<3;i ++){\nn+=i;\n}\n"
                                "while (n > 0) {\nn --;\nif (n == 1) break;\n}\n}\n";
    static const char expected[] = "scene Main { }\nsystem S()\n{\n    mut var n = 0;\n    for (var i = 0; i < 3; i++)\n    {\n"
                                   "        n += i;\n    }\n    while (n > 0)\n    {\n        n--;\n        if (n == 1) break;\n"
                                   "    }\n}\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
}


PURR_TEST(lsp_text)
{
    start();
    static const char game[] = "local singleton Score { int points; float time; }\nscene Main { }\n\n"
                               "view Hud(Score score)\n{\n    var name = \"cat\";\n"
                               "    Debug.Log($$\"{name}: {score.points:D3} in {score.time:F1}s\" + \"!\");\n}\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(format_reply(game), "\"result\":[]"));

    PURR_CHECK(offers(complete("local singleton Score { int points; }\nscene Main { }\nview V(Score score)\n{\n"
                               "    Debug.Log($$\"points: {sco$}\");\n}\n"),
                      "score"));
    PURR_CHECK(!offers(complete("local singleton Score { int points; }\nscene Main { }\nview V(Score score)\n{\n"
                                "    Debug.Log($$\"poi$ {score.points}\");\n}\n"),
                       "score"));
    const char *methods = complete("scene Main { }\nview V()\n{\n    var name = \"cat\";\n    var n = name.$\n}\n");
    PURR_CHECK(offers(methods, "length"));
    PURR_CHECK(offers(methods, "Contains"));

    open_document("scene Main { }\nview V() { var n = \"cat\".Cont$ains(\"a\"); }\n");
    PURR_CHECK(has(request("textDocument/hover"), "Whether the text contains `value`."));

    PURR_CHECK(offers(complete("component Name\n{\n    $\n}\nscene Main { }\n"), "string"));
    open_document("component Name { string va$lue = \"cat\"; }\nscene Main { }\n");
    PURR_CHECK(has(request("textDocument/hover"), "string value"));
    const char *fields = complete("component Name { string value; }\nscene Main { }\nsystem S(Name name)\n{\n"
                                  "    var n = name.value.$\n}\n");
    PURR_CHECK(offers(fields, "length"));
}

PURR_TEST(lsp_format_text)
{
    start();
    static const char messy[] = "scene Main { }\nview V()\n{\nvar a = $$\"x { 1 + 2 :F2} y {3}\";\n}\n";
    static const char expected[] = "scene Main { }\nview V()\n{\n    var a = $\"x {1 + 2:F2} y {3}\";\n}\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
}


PURR_TEST(lsp_lists)
{
    start();
    static const char game[] = "component Inventory { List<int> scores = [1, 2]; }\nscene Main { }\n"
                               "event(EarlySpawned) Setup(with Main) { Spawn(Inventory); }\n\n"
                               "system Count(mut Inventory inv)\n{\n    foreach (var score in inv.scores)\n    {\n"
                               "        if (score > 1) inv.scores.Add(score);\n    }\n}\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(format_reply(game), "\"result\":[]"));

    const char *members = complete("component Inventory { List<int> scores; }\nscene Main { }\nsystem S(Inventory inv)\n{\n"
                                   "    var n = inv.scores.$\n}\n");
    PURR_CHECK(offers(members, "count"));
    PURR_CHECK(offers(members, "Add"));
    PURR_CHECK(offers(complete("component Inventory\n{\n    $\n}\nscene Main { }\n"), "List"));

    PURR_CHECK(offers(complete("component Inventory { List<int> scores; }\nscene Main { }\nsystem S(mut Inventory inv)\n{\n"
                               "    foreach (var score in inv.scores)\n    {\n        var x = $\n    }\n}\n"),
                      "score"));
    open_document("component Inventory { List<int> sco$res; }\nscene Main { }\n");
    PURR_CHECK(has(request("textDocument/hover"), "List<int> scores"));
}

PURR_TEST(lsp_grids)
{
    start();
    static const char game[] = "singleton Field { Grid2<int> cells = Grid2(64, 64); }\nscene Main { }\n\n"
                               "system Fall(mut Field field)\n{\n"
                               "    for (var y = 0; y < field.cells.size.y; y++) field.cells[0, y] = 1;\n}\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(format_reply(game), "\"result\":[]"));

    const char *members = complete("singleton Field { Grid2<int> cells; }\nscene Main { }\nsystem S(Field field)\n{\n"
                                   "    var n = field.cells.$\n}\n");
    PURR_CHECK(offers(members, "size"));
    PURR_CHECK(offers(members, "Clear"));
    PURR_CHECK(offers(complete("singleton Field\n{\n    $\n}\nscene Main { }\n"), "Grid2"));
    open_document("singleton Field { Grid2<int> ce$lls; }\nscene Main { }\n");
    PURR_CHECK(has(request("textDocument/hover"), "Grid2<int> cells"));

    static const char voxels[] = "enum Voxel : byte\n{\n    Air,\n    Stone,\n}\n\nsingleton Terrain { Grid3<Voxel> cells; }\nscene Main { }\n";
    open_document(voxels);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(format_reply(voxels), "\"result\":[]"));
    open_document("enum Vox$el : byte { Air, Stone }\nscene Main { }\n");
    PURR_CHECK(has(request("textDocument/hover"), "enum Voxel : byte"));
    const char *backings = complete("enum Voxel : $\nscene Main { }\n");
    PURR_CHECK(offers(backings, "byte"));
    PURR_CHECK(offers(backings, "ushort"));
}

// Parallel loops: completion, formatting, and hovers of their cells' places.
PURR_TEST(lsp_parallel)
{
    start();
    static const char game[] = "singleton Field { Grid2<int> cells = Grid2(64, 64); }\nscene Main { }\n\n"
                               "system Fall(mut Field field, Time time)\n{\n"
                               "    parallel (var at in field.cells by 2 offset time.tick % 2)\n    {\n"
                               "        var below = field.cells[at];\n"
                               "        field.cells[at + int2(0, 1)] = below;\n    }\n"
                               "    foreach (var at in field.cells) field.cells[at] = 0;\n}\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(format_reply(game), "\"result\":[]"));
    static const char messy[] = "singleton Field { Grid2<int> cells; }\nscene Main { }\n"
                                "system S(mut Field field)\n{\n    parallel(var at in field.cells by 2 offset 1){ field.cells[at] = 1; }\n}\n";
    format_reply(messy);
    PURR_CHECK(has(apply_reply(messy, NULL), "    parallel (var at in field.cells by 2 offset 1) { field.cells[at] = 1; }\n"));

    PURR_CHECK(offers(complete("singleton Field { Grid2<int> cells; }\nscene Main { }\nsystem S(mut Field field)\n{\n    $\n}\n"),
                      "parallel"));
    PURR_CHECK(!offers(complete("scene Main { }\nvoid F()\n{\n    $\n}\n"), "parallel"));
    open_document("singleton Field { Grid2<int> cells; }\nscene Main { }\nsystem S(mut Field field)\n{\n"
                  "    parallel (var at in field.cells) field.cells[a$t] = 1;\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "int2 at"));
    open_document("singleton Field { Grid2<int> cells; }\nscene Main { }\nsystem S(mut Field field)\n{\n"
                  "    parallel (var at in field.cells) field.cells[at + int2(1, 0)] = 1;\n}\n");
    PURR_CHECK(has(last_sent(), "a parallel loop's step can only change its own cell"));
}

PURR_TEST(lsp_format_lists)
{
    start();
    static const char messy[] = "scene Main { }\nint F(List < int > xs)\n{\nmut List<int> ys = [ 1,2 ];\nys.Add(xs [0]);\nreturn ys.count;\n}\n";
    static const char expected[] = "scene Main { }\nint F(List<int> xs)\n{\n    mut List<int> ys = [1, 2];\n    ys.Add(xs[0]);\n"
                                   "    return ys.count;\n}\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
}


PURR_TEST(lsp_local_workers)
{
    start();
    open_document("local worker int Bu$ild(int value) { return value + 1; }\nscene Main;\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "local worker int Build(int value)"));
    PURR_CHECK(has(request("textDocument/documentSymbol"), "local worker"));
    const char *source = "local  worker int Build( int value ) { return value+1; }\nscene Main;\n";
    format_reply(source);
    PURR_CHECK(has(apply_reply(source, NULL), "local worker int Build(int value)"));
    open_document("int Cell(Grid2<int> cells) { return cells[0, 0]; }\n"
                  "local worker List<int> Build(Grid2<int> cells) { mut List<int> values = []; values.Add(Cell(cells)); values.$ return values; }\nscene Main;\n");
    PURR_CHECK(has(request("textDocument/completion"), "\"label\":\"Add\""));
}

// A local worker call's `priority:`: no diagnostic, offered where an argument starts in a worker's call (once,
// and not in a plain function's), WorkerPriority's members with what each says, and a member's hover.
PURR_TEST(lsp_worker_priorities)
{
    start();
#define PRIORITY_HEAD "scene Main;\nlocal worker int Build(int value) { return value + 1; }\nint Add(int value) { return value; }\n"
    open_document(PRIORITY_HEAD "async void Run() { await Build(1, priority: WorkerPriority.Back$ground); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "WorkerPriority.Background = 2") && has(hover, "Background calls take at most half of the queue"));
    const char *offered = complete(PRIORITY_HEAD "async void Run() { var built = await Build(1, $); }\n");
    PURR_CHECK(offers(offered, "priority:") && has(offered, "Write it last") && offers(offered, "value:") == false);
    const char *first = complete(PRIORITY_HEAD "async void Run() { var built = await Build($); }\n");
    PURR_CHECK(offers(first, "priority:") && offers(first, "value:"));
    const char *once = complete(PRIORITY_HEAD "async void Run() { var built = await Build(1, priority: WorkerPriority.Urgent, $); }\n");
    PURR_CHECK(!offers(once, "priority:"));
    const char *plain = complete(PRIORITY_HEAD "view Show() { var sum = Add($); }\n");
    PURR_CHECK(!offers(plain, "priority:") && offers(plain, "value:"));
    const char *members = complete(PRIORITY_HEAD "async void Run() { var built = await Build(1, priority: WorkerPriority.$); }\n");
    PURR_CHECK(offers(members, "Urgent") && offers(members, "Normal") && offers(members, "Background"));
    PURR_CHECK(has(members, "The call starts before Normal and Background ones"));
    open_document(PRIORITY_HEAD "async void Run() { var built = await Build(1, priority: 2); }\n");
    PURR_CHECK(has(last_sent(), "'priority:' takes a WorkerPriority, and this is int"));
    open_document(PRIORITY_HEAD "enum WorkerPriority { Mine }\n");
    PURR_CHECK(!has(last_sent(), "\"diagnostics\":[]"));
#undef PRIORITY_HEAD
}

PURR_TEST(lsp_task_handles_preserve_results_members_and_source_types)
{
    start();
    static const char head[] = "scene Main;\nenum MeshError { Bad }\nstruct Mesh { int faces; }\n"
                              "async Mesh Build() fails MeshError { await Wait.Frames(1); return Mesh { faces = 6 }; }\n";
    char source[1024];
    snprintf(source, sizeof source, "%sview Show() { LocalTask<Mesh fails MeshError> build = Build(); build.$ }\n", head);
    const char *members = complete(source);
    PURR_CHECK(offers(members, "Cancel") && offers(members, "isRunning"));
    PURR_CHECK(offers(members, "isCompleted") && offers(members, "isCancelled"));
    PURR_CHECK(!offers(members, "purr_id") && !offers(members, "purr_slot"));

    snprintf(source, sizeof source, "%sview Show() { var bu$ild = Build(); build.Cancel(); }\n", head);
    open_document(source);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "LocalTask<Mesh fails MeshError>"));

    snprintf(source, sizeof source, "%sview Show() { LocalTask<Mesh fails Mesh$Error> build = Build(); build.Cancel(); }\n", head);
    open_document(source);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(count(request_with("textDocument/references", "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 3);

    open_document("scene Main;\nview Show() { var timer = Wait.Fra$mes(2); timer.Cancel(); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *wait = request("textDocument/hover");
    PURR_CHECK(has(wait, "Wait.Frames") && !has(wait, "purr_async_builtin"));

    open_document("scene Main;\nview Show() { var timer = Wait.Frames(2); timer.Ca$ncel(); }\n");
    PURR_CHECK(has(request("textDocument/hover"), "Asks this operation to cancel"));
    open_document("scene Main;\nview Show() { var timer = Wait.Frames(2); var running = timer.isRun$ning; Debug.Log(running); }\n");
    PURR_CHECK(has(request("textDocument/hover"), "The operation's status, read-only"));

    const char *decls = complete("scene Main;\nlocal singleton State { $ }\n");
    PURR_CHECK(offers(decls, "Task") && offers(decls, "LocalTask"));
    static const char messy[] = "scene Main;\nenum Error { Bad }\nlocal singleton State { LocalTask< int fails Error > task; }\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(has(formatted, "LocalTask<int fails Error>"));
    PURR_CHECK(has(format_reply(formatted), "\"result\":[]"));
}

PURR_TEST(lsp_empty_scene_declarations)
{
    start();
    open_document("namespace Levels { scene Are$na; }\nscene Main;\n"
                  "event(EarlySpawned) Setup(with Main) { Scene.Load(Levels.Arena); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "scene Arena"));
    PURR_CHECK(count(request_with("textDocument/references", "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 2);
    PURR_CHECK(count(request_with("textDocument/rename", "\"newName\":\"Room\""), "\"newText\":\"Room\"") == 2);

    open_document("local scene Main;\nlocal scene Menu;\n"
                  "local event(EarlySpawned) Open(with Main) { Scene.Load(Menu); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *symbols = request("textDocument/documentSymbol");
    PURR_CHECK(has(symbols, "\"name\":\"Main\",\"detail\":\"local scene\""));
    PURR_CHECK(has(symbols, "\"name\":\"Menu\",\"detail\":\"local scene\""));
    const char *scenes = complete("scene Arena;\nscene Main;\nevent(EarlySpawned) Setup(with Main) { Scene.Load($); }\n");
    PURR_CHECK(offers(scenes, "Arena"));

    static const char messy[] = "local  scene Main ; // Menu\nnamespace Levels\n{\nscene Arena ;\n}\n";
    static const char expected[] = "local scene Main; // Menu\nnamespace Levels\n{\n    scene Arena;\n}\n";
    format_reply(messy);
    PURR_CHECK(strcmp(apply_reply(messy, NULL), expected) == 0);
    PURR_CHECK(has(format_reply(expected), "\"result\":[]"));

    open_document("scene Main;\ncomponent Body { int value; }\n"
                  "event(EarlySpawned) Setup(with Main) { Spawn(Body); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    open_document("scene Main;\ncomponent Body;\n");
    PURR_CHECK(has(last_sent(), "expected '{'"));
    open_document("scene Main\n");
    PURR_CHECK(has(last_sent(), "expected '{'"));
}

PURR_TEST(lsp_scene_preparation)
{
    start();
    open_document("singleton Stats { int value; }\nscene Main\n{\n    int seed = 7;\n"
                  "    prepare(mut Stats stats) { stats.value = se$ed; }\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "int seed"));
    PURR_CHECK(count(request_with("textDocument/references", "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 2);
    const char *symbols = request("textDocument/documentSymbol");
    PURR_CHECK(has(symbols, "\"name\":\"prepare\""));
    PURR_CHECK(!has(symbols, "purr_prepare") && !has(symbols, "purr_preparation_scene"));
    const char *values = complete("singleton Stats { int value; }\nscene Main\n{\n    int seed;\n"
                                  "    prepare(mut Stats stats) { stats.value = $; }\n}\n");
    PURR_CHECK(offers(values, "seed") && offers(values, "stats"));
    PURR_CHECK(!offers(values, "purr_preparation_scene"));
    open_document("scene Main { prepare() {} }\nsystem Check(with Main) { Debug.Assert(Scene.IsPrep$ared(this)); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "Whether this machine has prepared the scene"));
}

PURR_TEST(lsp_scenes)
{
    start();
    static const char game[] = "scene Arena { int size = 20; }\nscene Main { }\n"
                               "event(EarlySpawned) Setup(with Main) { Scene.Load(Arena { size = 30 }); }\n"
                               "system Close(Arena arena) { if (arena.size > 40) Scene.Unload(this); }\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    open_document("scene Are$na { int size = 20; }\nscene Main { }\nevent(EarlySpawned) Setup(with Main) { Scene.Load(Arena); }\n");
    const char *type = request("textDocument/hover");
    PURR_CHECK(has(type, "scene Arena"));
    PURR_CHECK(has(type, "int size = 20;"));
    PURR_CHECK(!has(type, "purr_players"));

    open_document("scene Arena { }\nscene Main { }\nevent(EarlySpawned) Setup(with Main) { Scene.Lo$ad(Arena); }\n");
    PURR_CHECK(has(request("textDocument/hover"), "Loads a scene and returns its entity"));

    // A switch, and a function that loads as its caller would
    open_document("scene Arena { }\nscene Main { }\nEntity Next() { return Scene.Sw$itch(Arena); }\n"
                  "event(EarlySpawned) Setup(with Main) { Next(); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "Unloads every loaded scene"));

    const char *calls = complete("scene Arena { }\nscene Main { }\nevent(EarlySpawned) Setup(with Main)\n{\n    Scene.$\n}\n");
    PURR_CHECK(offers(calls, "Load"));
    PURR_CHECK(offers(calls, "Switch"));
    PURR_CHECK(offers(calls, "Unload"));
    PURR_CHECK(offers(calls, "IsPrepared"));
    PURR_CHECK(!offers(calls, "AddPlayer"));
    PURR_CHECK(!offers(calls, "RemovePlayer"));
    const char *fields = complete("scene Arena { int size; }\nscene Main { }\nsystem S(Arena arena)\n{\n    var x = arena.$\n}\n");
    PURR_CHECK(offers(fields, "size"));
    PURR_CHECK(!offers(fields, "purr_visibility"));

    open_document(game);
    const char *symbols = request("textDocument/documentSymbol");
    PURR_CHECK(has(symbols, "\"name\":\"Arena\",\"detail\":\"scene\""));
    PURR_CHECK(!has(symbols, "purr_players"));
    open_document("scene Arena { }\nscene Main { }\n"
                  "event(EarlySpawned) Setup(with Main) { var group = Visibility.CreateGroup(Audience.None); "
                  "Scene.Lo$ad(Arena, Visibility { group = group }); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *load = request("textDocument/hover");
    PURR_CHECK(has(load, "Scene.Load(scene, components...)"));
    PURR_CHECK(has(load, "before its `EarlySpawned` handlers"));
    PURR_CHECK(!has(load, "SceneVisibility"));
}

// Snap: on entities and singletons in match code. A type's Interpolate isn't for calling.
PURR_TEST(lsp_snap)
{
    start();
    const char *entity = complete("component Body { float2 p; }\nscene Main { }\n"
                                  "system Respawn(mut Body body)\n{\n    this.$\n}\n");
    PURR_CHECK(offers(entity, "Snap"));
    PURR_CHECK(offers(entity, "Destroy"));
    const char *singleton = complete("singleton Camera { float2 center; }\nscene Main { }\n"
                                     "system Cut(mut Camera camera)\n{\n    camera.$\n}\n");
    PURR_CHECK(offers(singleton, "Snap"));
    PURR_CHECK(offers(singleton, "center"));
    const char *methods = complete("struct Angle\n{\n    float degrees;\n    Angle Interpolate(Angle from, Angle to, float t) { return to; }\n"
                                   "    float Radians() { return degrees; }\n}\ncomponent Body { Angle heading; }\nscene Main { }\n"
                                   "system S(Body body)\n{\n    var r = body.heading.$\n}\n");
    PURR_CHECK(offers(methods, "Radians"));
    PURR_CHECK(!offers(methods, "Interpolate"));
    // A field that blends snaps alone, in match code; one that doesn't blend, or a view's, has no Snap
#define FIGHTER "component Fighter { float since; int stance; [Snap] float began; }\nscene Main { }\n"
    PURR_CHECK(offers(complete(FIGHTER "system Enter(mut Fighter f)\n{\n    f.since.$\n}\n"), "Snap"));
    PURR_CHECK(!offers(complete(FIGHTER "system Enter(mut Fighter f)\n{\n    var s = f.stance.$\n}\n"), "Snap"));
    PURR_CHECK(!offers(complete(FIGHTER "system Enter(mut Fighter f)\n{\n    f.began.$\n}\n"), "Snap"));
    PURR_CHECK(!offers(complete(FIGHTER "view Show(Fighter f)\n{\n    var s = f.since.$\n}\n"), "Snap"));
    open_document("component Fighter { float since; }\nscene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Fighter { }); }\n"
                  "system Enter(mut Fighter f)\n{\n    f.since = 0;\n    f.since.Sn$ap();\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *snap = request("textDocument/hover");
    PURR_CHECK(has(snap, "This field jumped"));
    PURR_CHECK(has(snap, "use `entity.Snap()` for the whole entity"));
#undef FIGHTER
}

#define THIS_GAME                                                              \
    "component Health\n"                                                       \
    "{\n"                                                                      \
    "    int value;\n"                                                         \
    "    bool IsMine(Entity e) { return e == th$is; }\n"                       \
    "}\n"                                                                      \
    "component Spark { int left; }\n"                                    \
    "scene Main { }\n"                                                         \
    "system Die(Health health) { if (health.IsMine(th$is)) this.Destroy(); }\n" \
    "view Fade(mut local Spark spark) { spark.left -= 1; if (spark.left <= 0) th$is.Destroy(); }\n"

// this: the entity the code runs for, and whose component a method is called on.
PURR_TEST(lsp_this)
{
    start();
    open_document(THIS_GAME);
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));

    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 3, 41, ""), "The entity whose `Health` this is."));
    const char *system = request_at("file:///test.purr", "textDocument/hover", 7, 48, "");
    PURR_CHECK(has(system, "Entity this") && has(system, "The entity `Die` runs for."));
    const char *view = request_at("file:///test.purr", "textDocument/hover", 8, 74, "");
    PURR_CHECK(has(view, "LocalEntity this"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/prepareRename", 7, 48, ""), "'this' is a keyword"));

    PURR_CHECK(offers(complete("component Body { int x; }\nscene Main { }\nsystem S(Body body)\n{\n    $\n}\n"), "this"));
    PURR_CHECK(!offers(complete("component Body { int x; }\nscene Main { }\nsystem S(Time time)\n{\n    $\n}\n"), "this"));
    PURR_CHECK(offers(complete("component Body { int x; }\nscene Main { }\nsystem S(with Body)\n{\n    this.$\n}\n"),
                      "Destroy"));

    open_document("component Lifetime { int ticks; }\nscene Main { }\n"
                  "system Expire(Entity self, mut Lifetime life)\n{\n    life.ticks -= 1;\n    if (life.ticks <= 0) self.Destroy();\n}\n");
    PURR_CHECK(has(last_sent(), "a system can't take its entity as a parameter: use 'this'"));
    const char *fix = actions_at(2);
    PURR_CHECK(has(fix, "Use 'this' instead of 'self'"));
    PURR_CHECK(has(fix, "{\"range\":{\"start\":{\"line\":2,\"character\":14},\"end\":{\"line\":2,\"character\":27}},\"newText\":\"\"}"));
    PURR_CHECK(has(fix, "{\"range\":{\"start\":{\"line\":5,\"character\":25},\"end\":{\"line\":5,\"character\":29}},\"newText\":\"this\"}"));
}

// Session: its calls from local code, and its singleton and events.
PURR_TEST(lsp_sessions)
{
    start();
    static const char game[] = "local scene Main { }\nscene Arena { int size = 20; }\n"
                               "local singleton Picks { bool play; bool open; bool join; bool connect; }\n"
                               "view Menu(Session session, Picks picks)\n{\n"
                               "    if (picks.play && session.state == SessionState.Offline) Session.Start(Arena);\n"
                               "    if (picks.open && !session.open) Session.Open(7777);\n"
                               "    if (picks.join) Session.Join(\"K7QF2M\");\n"
                               "    if (picks.connect) Session.Connect(\"127.0.0.1\");\n}\n"
                               "local event(Disconnected gone) Lost() { }\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    const char *name = complete("local scene Main { }\nlocal singleton Picks { bool shown; bool host; }\n"
                                "view Menu(Picks picks)\n{\n    if (picks.shown)\n    {\n"
                                "        if (picks.host)\n        {\n            Sess$\n        }\n    }\n}\n");
    PURR_CHECK(offers(name, "Session"));
    PURR_CHECK(offers(complete("local scene Main { }\nlocal event(Disconnected gone) Lost()\n{\n    $\n}\n"), "Session"));
    PURR_CHECK(!offers(complete("scene Main { }\nsystem Move()\n{\n    $\n}\n"), "Session"));
    PURR_CHECK(!offers(complete("local scene Main { }\nview Menu()\n{\n    var x = $\n}\n"), "Session"));

    const char *calls = complete("local scene Main { }\nview Menu()\n{\n    Session.$\n}\n");
    PURR_CHECK(offers(calls, "Start"));
    PURR_CHECK(offers(calls, "Open"));
    PURR_CHECK(offers(calls, "Close"));
    PURR_CHECK(offers(calls, "Kick"));
    PURR_CHECK(offers(calls, "KickAll"));
    PURR_CHECK(offers(calls, "End"));
    PURR_CHECK(offers(calls, "Join"));
    PURR_CHECK(offers(calls, "Connect"));
    PURR_CHECK(offers(calls, "Leave"));
    const char *gone = complete("local scene Main { }\nlocal event(Disconnected gone) Lost()\n{\n    var why = gone.$\n}\n");
    PURR_CHECK(offers(gone, "reason"));
    PURR_CHECK(offers(gone, "message"));
    const char *fields = complete("local scene Main { }\nview Menu(Session session)\n{\n    var s = session.$\n}\n");
    PURR_CHECK(offers(fields, "state"));
    PURR_CHECK(offers(fields, "ping"));
    PURR_CHECK(offers(fields, "open"));
    PURR_CHECK(offers(fields, "room"));
    PURR_CHECK(offers(fields, "invite"));
    PURR_CHECK(offers(fields, "region"));

    open_document("local scene Main { }\nview Menu()\n{\n    Session.Le$ave();\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "Leaves the match"));

    PURR_CHECK(offers(complete("local scene Main { }\nview Menu()\n{\n    $\n}\n"), "Clipboard"));
    PURR_CHECK(!offers(complete("scene Main { }\nsystem Move()\n{\n    $\n}\n"), "Clipboard"));
    PURR_CHECK(offers(complete("local scene Main { }\nview Menu()\n{\n    Clipboard.$\n}\n"), "Copy"));
    open_document("local scene Main { }\nview Menu(Session session)\n{\n"
                  "    if (session.open) Clipboard.Co$py(session.room);\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "on this machine's clipboard"));
}


PURR_TEST(lsp_format_events)
{
    start();
    static const char messy[] = "event Hit { int damage; }\nsystem Main() { Send(Hit); }\n"
                                "event (Hit hit) TakeHit( ) { }\nevent ( EarlySpawned ) Grow() { }\n";
    static const char expected[] = "event Hit { int damage; }\nsystem Main() { Send(Hit); }\n"
                                   "event(Hit hit) TakeHit() { }\nevent(EarlySpawned) Grow() { }\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
}

#define STRUCTS                                                                \
    "struct Stats\n"                                                           \
    "{\n"                                                                      \
    "    float health = 100;\n"                                                \
    "}\n"                                                                      \
    "\n"                                                                       \
    "component Unit\n"                                                         \
    "{\n"                                                                      \
    "    Stats stats;\n"                                                       \
    "}\n"                                                                      \
    "\n"                                                                       \
    "scene Main { }\n"                                                         \
    "event(EarlySpawned) Setup(with Main)\n"                                   \
    "{\n"                                                                      \
    "    Spawn(Unit);\n"                                                       \
    "}\n"

PURR_TEST(lsp_structs)
{
    start();
    open_document(STRUCTS);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    // `Stats` on line 0, column 7: a struct (2), declared (1).
    PURR_CHECK(has(request("textDocument/semanticTokens/full"), "\"data\":[0,7,5,2,1,"));
    PURR_CHECK(has(request("textDocument/documentSymbol"), "\"name\":\"Stats\""));

    PURR_CHECK(offers(complete("struct Stats { float health; }\ncomponent Unit\n{\n    $\n}\n"), "Stats"));
    PURR_CHECK(offers(complete(STRUCTS "system Hurt(mut Unit unit)\n{\n    unit.stats.$\n}\n"), "health"));
    PURR_CHECK(offers(complete(STRUCTS "system Hurt(mut Unit unit)\n{\n    unit.stats = Stats { $ };\n}\n"), "health"));

    open_document("struct St$ats\n{\n    float health = 100;\n}\nscene Main { }\n");
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "struct Stats"));
    PURR_CHECK(has(hover, "float health = 100;"));

    static const char messy[] = "struct Stats {\nfloat health = 100;\n}\nscene Main { }\n";
    format_reply(messy);
    PURR_CHECK(strcmp(apply_reply(messy, NULL), "struct Stats\n{\n    float health = 100;\n}\nscene Main { }\n") == 0);
}

#define METHODS                                                                \
    "struct Stats\n"                                                           \
    "{\n"                                                                      \
    "    float health = 100;\n"                                                \
    "\n"                                                                       \
    "    bool IsDead() { return health <= 0; }\n"                              \
    "    mut void Hurt(float amount) { health -= amount; }\n"                  \
    "}\n"                                                                      \
    "\n"                                                                       \
    "component Unit { Stats stats; }\n"                                        \
    "\n"                                                                       \
    "float Heal(mut Stats stats, float amount)\n"                              \
    "{\n"                                                                      \
    "    stats.health += amount;\n"                                            \
    "    return stats.health;\n"                                               \
    "}\n"                                                                      \
    "\n"                                                                       \
    "scene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Unit); }\n"

PURR_TEST(lsp_user_properties)
{
    start();
#define PROPERTY_GAME "struct Gauge { int stored; int amount { get { return stored; } set { stored = value; } } }\nscene Main;\n"
    open_document(PROPERTY_GAME "system Tick() { mut var g = Gauge {}; g.amount = 3; _ = g.am$ount; }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *property_hover = request("textDocument/hover");
    PURR_CHECK(has(property_hover, "int amount { get; set; }"));
    const char *symbols = request("textDocument/documentSymbol");
    PURR_CHECK(has(symbols, "\"name\":\"amount\",\"detail\":\"int amount { get; set; }\",\"kind\":7"));
    PURR_CHECK(count(symbols, "\"name\":\"amount\"") == 1);
    const char *renamed = request_with("textDocument/rename", "\"newName\":\"level\"");
    PURR_CHECK(count(renamed, "\"newText\":\"level\"") == 3);
    const char *members = complete(PROPERTY_GAME "system Tick() { var g = Gauge {}; _ = g.$amount; }\n");
    PURR_CHECK(offers(members, "amount") && has(members, "\"label\":\"amount\",\"kind\":10"));
    PURR_CHECK(!has(members, "amount("));
    open_document("scene Main;\nview Show(Transform t) { _ = t.po$sition; }\n");
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));
    PURR_CHECK(has(request("textDocument/hover"), "float3 position { get; set; }"));
    open_document("struct Gauge { int amount { } }\nscene Main;\nsystem Tick() { mut var g = Gauge {}; g.amount = 1; }\n");
    PURR_CHECK(has(last_sent(), "\"severity\":1"));
    open_document("struct Gauge { int amount { get } }\nscene Main;\nsystem Tick() { mut var g = Gauge {}; g.amount = 1; }\n");
    PURR_CHECK(has(last_sent(), "\"severity\":1"));
#undef PROPERTY_GAME
}

PURR_TEST(lsp_methods_and_functions)
{
    start();
    open_document(METHODS);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *symbols = request("textDocument/documentSymbol");
    PURR_CHECK(has(symbols, "\"name\":\"IsDead\",\"detail\":\"bool IsDead()\",\"kind\":6"));
    PURR_CHECK(has(symbols, "\"name\":\"Heal\",\"detail\":\"function\",\"kind\":12"));

    const char *members = complete(METHODS "system Fight(mut Unit unit)\n{\n    unit.stats.$\n}\n");
    PURR_CHECK(offers(members, "IsDead") && offers(members, "Hurt") && offers(members, "health"));
    PURR_CHECK(has(members, "mut void Hurt(float amount)"));
    PURR_CHECK(offers(complete(METHODS "system Fight(mut Unit unit)\n{\n    $\n}\n"), "Heal"));
    PURR_CHECK(offers(complete("struct Stats\n{\n    float health;\n    bool IsDead() { return $ }\n}\nscene Main { }\n"),
                      "health"));

    open_document(METHODS "system Fight(mut Unit unit)\n{\n    unit.stats.Hu$rt(1);\n}\n");
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "mut void Hurt(float amount)"));
    PURR_CHECK(has(hover, "Method of struct `Stats`"));
    PURR_CHECK(has(request("textDocument/definition"), "\"range\":{\"start\":{\"line\":5,\"character\":13}"));

    open_document(METHODS "system Fight(mut Unit unit)\n{\n    He$al(unit.stats, 1);\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "float Heal(mut Stats stats, float amount)"));
    open_document(METHODS "system Fight(mut Unit unit)\n{\n    Heal(unit.stats, $\n}\n");
    const char *signature = request("textDocument/signatureHelp");
    PURR_CHECK(has(signature, "float Heal(mut Stats stats, float amount)"));
    PURR_CHECK(has(signature, "\"activeParameter\":1"));

    open_document(METHODS "system Fight(mut Unit unit)\n{\n    var left = Heal(unit.stats, 2);\n}\n");
    const char *hints = request_at("file:///test.purr", "textDocument/inlayHint", 0, 0,
                                   "\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":30,\"character\":0}}");
    PURR_CHECK(has(hints, "{\"position\":{\"line\":20,\"character\":12},\"label\":\": float\",\"kind\":1"));
    PURR_CHECK(has(hints, "{\"position\":{\"line\":20,\"character\":32},\"label\":\"amount:\",\"kind\":2"));
    PURR_CHECK(!has(hints, "\"stats:\""));

    open_document(METHODS);
    clear_sent();
    handle("{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"workspace/symbol\",\"params\":{\"query\":\"hrt\"}}");
    PURR_CHECK(has(last_sent(), "\"name\":\"Hurt\",\"kind\":6") && has(last_sent(), "\"containerName\":\"Stats\""));
    PURR_CHECK(!has(last_sent(), "\"name\":\"Heal\""));
    clear_sent();
    handle("{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"workspace/symbol\",\"params\":{\"query\":\"\"}}");
    PURR_CHECK(has(last_sent(), "\"name\":\"Heal\",\"kind\":12") && has(last_sent(), "\"name\":\"Unit\",\"kind\":23"));

    static const char messy[] = "struct Stats {\nfloat health;\nbool IsDead() { return health <= 0; }\n"
                                "mut void Hurt() {\nhealth -= 1; }\n}\nvoid Reset(mut Stats s) {\ns.health = 0; }\n"
                                "scene Main { }\n";
    static const char expected[] = "struct Stats\n{\n    float health;\n    bool IsDead() { return health <= 0; }\n"
                                   "    mut void Hurt()\n    {\n        health -= 1;\n    }\n}\n"
                                   "void Reset(mut Stats s)\n{\n    s.health = 0;\n}\nscene Main { }\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
}

#define EXTERNS                                                                \
    "[NativeName(\"stb_perlin_noise3\")]\n"                                    \
    "extern float Noise(float x, float y);\n"                                  \
    "extern int twice(int x);\n"                                               \
    "extern float Weigh(in float3 v, List<float> weights, string name);\n"    \
    "extern int Fill(out List<byte> bytes, int count);\n"                     \
    "\n"                                                                       \
    "component Ground { float height; }\n"                                     \
    "scene Main { }\n"                                                         \
    "event(EarlySpawned) Setup(with Main)\n"                                   \
    "{\n"                                                                      \
    "    Spawn(Ground);\n"                                                     \
    "}\n"

PURR_TEST(lsp_singleton_methods_and_presented_view_time)
{
    start();
#define SINGLETON_METHODS "settings { maxRewind = 0.25; }\n" \
        "singleton Physics { float distance; bool Raycast(float value) { return value > distance; }\n" \
        "mut void Reset() { distance = 0; } }\ninput Controls { bool fire; }\nscene Main { }\n"
    const char *members = complete("singleton Physics { float distance; bool Raycast(float value) { return value > distance; } }\n"
        "scene Main { }\nview Show(Physics physics) { physics.$ }\n");
    PURR_CHECK(offers(members, "Raycast") && offers(members, "distance"));
    PURR_CHECK(offers(complete("singleton Physics { float distance; bool Raycast(float value) { return $ } }\nscene Main { }\n"), "distance"));
    open_document(SINGLETON_METHODS "system Fire(Controls controls, Physics physics) { if (controls.fire && controls.viewTime.valid) physics.Raycast(1); }\n");
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));
    open_document(SINGLETON_METHODS "view Show(Physics physics) { physics.Ray$cast(1); }\n");
    PURR_CHECK(has(request("textDocument/hover"), "Method of singleton `Physics`"));
    open_document(SINGLETON_METHODS "system Change(Physics physics) { physics.Reset(); }\n");
    PURR_CHECK(has(last_sent(), "read-only"));
    PURR_CHECK(offers(complete(SINGLETON_METHODS "system Fire(Controls controls) { controls.viewTime.$ }\n"), "valid"));
#undef SINGLETON_METHODS
}

PURR_TEST(lsp_extern_functions)
{
    start();
    open_document(EXTERNS);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    open_document(EXTERNS "system Shape(mut Ground ground)\n{\n    ground.height = No$ise(1, 2);\n}\n");
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "extern float Noise(float x, float y)"));
    PURR_CHECK(has(hover, "[NativeName(\\\"stb_perlin_noise3\\\")]"));
    PURR_CHECK(has(hover, "C function `stb_perlin_noise3`"));
    PURR_CHECK(has(request("textDocument/definition"), "\"range\":{\"start\":{\"line\":1,\"character\":13}"));
    open_document(EXTERNS "system Shape(mut Ground ground)\n{\n    ground.height = tw$ice(2);\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "C function `twice`"));
    open_document(EXTERNS "system Shape(mut Ground ground)\n{\n    ground.height = We$igh(float3(1), [1], \"a\");\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "extern float Weigh(in float3 v, List<float> weights, string name)"));

#define FILLED "singleton Store { List<byte> image; int size; }\n"
    open_document(EXTERNS FILLED "system Make(mut Store store)\n{\n    store.size = Fi$ll(out store.image, 4);\n}\n");
    PURR_CHECK(!has(last_sent(), "\"severity\""));
    const char *fill = request("textDocument/hover");
    PURR_CHECK(has(fill, "extern int Fill(out List<byte> bytes, int count)") && has(fill, "C function `Fill`"));
    open_document(EXTERNS FILLED "system Make(mut Store store)\n{\n    store.size = Fill($out store.image, 4);\n}\n");
    const char *filling = request("textDocument/signatureHelp");
    PURR_CHECK(has(filling, "Fill(out List<byte> bytes, int count)") && has(filling, "\"activeParameter\":0"));
    open_document(EXTERNS FILLED "system Make(Store store, mut Ground ground)\n{\n    ground.height = Fill(out store.image, 4);\n}\n");
    PURR_CHECK(has(last_sent(), "'store' is read-only") && has(last_sent(), "'Fill' makes its 'bytes'"));
    open_document("extern int Fill(out List<byte> by$tes, int count);\nscene Main { }\n");
    const char *made = request("textDocument/hover");
    PURR_CHECK(has(made, "List<byte> bytes") && has(made, "a list that C fills for the caller") && has(made, "purr_list_out"));
    PURR_CHECK(has(made, "Write `out` before the argument"));
    open_document("extern bool Half(int value, out int ha$lf);\nscene Main { }\n");
    const char *pointer = request("textDocument/hover");
    PURR_CHECK(has(pointer, "out int half") && has(pointer, "C gets a pointer") && !has(pointer, "purr_list_out"));
    open_document(EXTERNS FILLED "system Make(mut Store store)\n{\n    store.size = Fill(store.image, 4);\n}\n");
    PURR_CHECK(has(last_sent(), "'Fill' sets its 'bytes', so the argument needs 'out'"));
    open_document(EXTERNS FILLED "system Make(mut Store store)\n{\n    Fill(out store.image, 4);\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
#undef FILLED

    PURR_CHECK(offers(complete(EXTERNS "$"), "extern"));
    PURR_CHECK(offers(complete(EXTERNS "extern $"), "float"));
    const char *params = complete(EXTERNS "extern float Sum($");
    PURR_CHECK(offers(params, "in") && offers(params, "mut") && offers(params, "out") && offers(params, "float3"));
    PURR_CHECK(has(params, "A variable C sets for the caller. C gets a pointer to write through, or for a list, a purr_list_out"));
    PURR_CHECK(offers(complete(EXTERNS "extern float Sum(in $"), "float3"));
    const char *after_out = complete(EXTERNS "extern int Make(int count, out $");
    PURR_CHECK(offers(after_out, "List") && offers(after_out, "float3") && offers(after_out, "bool"));
    PURR_CHECK(!offers(after_out, "string") && !offers(after_out, "out"));
    PURR_CHECK(!offers(complete(EXTERNS "extern int Make(int out $"), "List"));
    PURR_CHECK(offers(complete(EXTERNS "[$"), "NativeName"));
    PURR_CHECK(offers(complete(EXTERNS "system Shape(mut Ground ground)\n{\n    $\n}\n"), "Noise"));

    open_document("scene Main { }\nextern void Log(List<string> lines);\n");
    PURR_CHECK(has(last_sent(), "C functions can't take lists of text yet"));

    static const char messy[] = "extern  float Noise( float x ,float y ) ;\nextern int Fill( out  List<byte> bytes ,in float3 v ) ;\n"
                                "scene Main { }\n";
    static const char expected[] = "extern float Noise(float x, float y);\nextern int Fill(out List<byte> bytes, in float3 v);\n"
                                   "scene Main { }\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
}

#define EXTERN_SYSTEMS                                                         \
    "component Place { float2 at; }\n"                                         \
    "component Speed { float2 by; }\n"                                         \
    "component Frozen { }\n"                                                   \
    "singleton Wind { float2 by; }\n"                                          \
    "singleton Tally { int moved; }\n"                                         \
    "scene Main { }\n"                                                         \
    "event(EarlySpawned) Setup(with Main)\n"                                   \
    "{\n"                                                                      \
    "    Spawn(Place, Speed);\n"                                               \
    "}\n"                                                                      \
    "system Blow(mut Speed speed, Wind wind)\n"                                \
    "{\n"                                                                      \
    "    speed.by += wind.by;\n"                                               \
    "}\n"

PURR_TEST(lsp_extern_systems)
{
    start();
#define MOVE "[NativeName(\"game_move\")]\nextern system Move(mut Place place, Speed speed, Time time, mut Tally tally, without Frozen);\n"
    open_document(EXTERN_SYSTEMS MOVE);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    open_document(EXTERN_SYSTEMS "[NativeName(\"game_move\")]\nextern system Mo$ve(mut Place place, Speed speed, Time time, mut Tally tally, "
                                 "without Frozen);\n");
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "[NativeName(\\\"game_move\\\")]\\nextern system Move(mut Place place, Speed speed, Time time, mut Tally "
                          "tally, without Frozen)"));
    PURR_CHECK(has(hover, "A system written in C: the C function `game_move`") && has(hover, "`purr/rows.h`"));
    PURR_CHECK(has(hover, "for each run of matching rows"));
    PURR_CHECK(has(hover, "**Stage 2.** It waits for:\\n- `Blow`: it writes `Speed`, which this reads"));
    PURR_CHECK(has(request("textDocument/definition"), "\"range\":{\"start\":{\"line\":15,\"character\":14}"));
    const char *lenses = request("textDocument/codeLens");
    PURR_CHECK(has(lenses, "\"title\":\"stage 2 ") && has(lenses, " in C") &&has(lenses, "\"after Blow: it writes Speed, which this reads\""));
    const char *symbols = request("textDocument/documentSymbol");
    PURR_CHECK(has(symbols, "\"name\":\"Move\",\"detail\":\"extern system\",\"kind\":12"));
    PURR_CHECK(count(request("textDocument/foldingRange"), "\"startLine\"") == 2);
    PURR_CHECK(has(request("textDocument/semanticTokens/full"), ",1,14,4,9,1,0,9,5,2,0,0,6,5,5,1,"));

    open_document(EXTERN_SYSTEMS "extern system Move(mut Place pl$ace, Speed speed, Time time, mut Tally tally, without Frozen);\n");
    const char *place = request("textDocument/hover");
    PURR_CHECK(has(place, "mut Place place") && has(place, "Component 0 of the rows C gets, which it can change"));
    PURR_CHECK(has(place, "`purr_rows_floats_mut(rows, 0, offsetof(...))`"));
    open_document(EXTERN_SYSTEMS "extern system Move(mut Place place, Speed sp$eed, Time time, mut Tally tally, without Frozen);\n");
    const char *speed = request("textDocument/hover");
    PURR_CHECK(has(speed, "Component 1 of the rows C gets, read-only") && has(speed, "`purr_rows_floats(rows, 1, offsetof(...))`"));
    open_document(EXTERN_SYSTEMS "extern system Move(mut Place place, Speed speed, Time ti$me, mut Tally tally, without Frozen);\n");
    PURR_CHECK(has(request("textDocument/hover"), "Singleton, read-only: C gets a pointer to it, argument 1 after the rows."));
    open_document(EXTERN_SYSTEMS "extern system Move(mut Place place, Speed speed, Time time, mut Tally ta$lly, without Frozen);\n");
    PURR_CHECK(has(request("textDocument/hover"), "Singleton, writable: C gets a pointer to it, argument 2 after the rows."));
    open_document(EXTERN_SYSTEMS "extern system Mo$ve(mut Place place);\n");
    PURR_CHECK(has(request("textDocument/hover"), "the C function `Move`"));

    open_document(EXTERN_SYSTEMS "[After(Mo$ve)]\nsystem Later(mut Tally tally)\n{\n    tally.moved = 0;\n}\n" MOVE);
    PURR_CHECK(has(request("textDocument/hover"), "extern system Move(mut Place place"));
    PURR_CHECK(has(request("textDocument/definition"), "\"range\":{\"start\":{\"line\":20,\"character\":14}"));
    open_document(EXTERN_SYSTEMS "extern system St$ep(mut Tally tally, Time time);\n");
    PURR_CHECK(has(request("textDocument/hover"), "It's called once per tick, with no rows."));

    PURR_CHECK(offers(complete(EXTERN_SYSTEMS "$"), "extern system"));
    const char *after_extern = complete(EXTERN_SYSTEMS "extern $");
    PURR_CHECK(offers(after_extern, "system") && offers(after_extern, "float"));
    const char *params = complete(EXTERN_SYSTEMS "extern system Move($");
    PURR_CHECK(offers(params, "mut") && offers(params, "with") && offers(params, "without"));
    PURR_CHECK(offers(params, "Place") && offers(params, "Wind") && offers(params, "Time"));
    PURR_CHECK(!offers(params, "World") && !offers(params, "Devices") && !offers(params, "query"));
    PURR_CHECK(!offers(params, "in") && !offers(params, "out") && !offers(params, "float3"));
    const char *writes = complete(EXTERN_SYSTEMS "extern system Move(mut $");
    PURR_CHECK(offers(writes, "Place") && offers(writes, "Tally") && !offers(writes, "World"));
    const char *filters = complete(EXTERN_SYSTEMS "extern system Move(mut Place place, with $");
    PURR_CHECK(offers(filters, "Frozen") && !offers(filters, "Wind"));

    open_document(EXTERN_SYSTEMS "extern system Move(mut Place place, World world);\n");
    PURR_CHECK(has(last_sent(), "a system written in C can't take the World yet"));
    open_document(EXTERN_SYSTEMS "extern system Move(mut Place place)\n{\n}\nsystem After(mut Tally tally)\n{\n    tally.moved = 1;\n}\n");
    PURR_CHECK(has(last_sent(), "an extern system can't have a body: its code is in C"));
    PURR_CHECK(count(last_sent(), "\"severity\":1") == 1);
    open_document(EXTERN_SYSTEMS "extern system Move(Frozen frozen, mut Place place);\n");
    PURR_CHECK(has(last_sent(), "a system written in C can't take 'Frozen': it has no fields"));
    const char *fix = request_with("textDocument/codeAction", "\"range\":{\"start\":{\"line\":14,\"character\":20},\"end\":{\"line\":14,"
                                                               "\"character\":26}},\"context\":{\"diagnostics\":[]}");
    PURR_CHECK(has(fix, "Only require it: 'with Frozen'") && has(fix, "\"newText\":\"with Frozen\""));

    static const char messy[] = "component Place { float2 at; }\nscene Main { }\n[NativeName( \"game_move\" )]\n"
                                "extern   system  Move( mut Place place ,with Main ) ;\n";
    static const char expected[] = "component Place { float2 at; }\nscene Main { }\n[NativeName(\"game_move\")]\n"
                                   "extern system Move(mut Place place, with Main);\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
#undef MOVE
}

#define OPERATORS                                                              \
    "struct Money\n"                                                           \
    "{\n"                                                                      \
    "    int cents;\n"                                                         \
    "\n"                                                                       \
    "    Money operator +(Money a, Money b) { return Money { cents = a.cents + b.cents }; }\n" \
    "    int Dollars() { return cents / 100; }\n"                              \
    "}\n"                                                                      \
    "\n"                                                                       \
    "singleton Wallet { Money total; }\n"                                      \
    "\n"                                                                       \
    "scene Main { }\n"                                                         \
    "event(EarlySpawned) Setup(with Main, mut Wallet wallet)\n"                \
    "{\n"                                                                      \
    "    wallet.total = wallet.total + Money { cents = 5 };\n"                 \
    "}\n"

PURR_TEST(lsp_operators)
{
    start();
    open_document(OPERATORS);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request_at("file:///test.purr", "textDocument/hover", 13, 32, "");
    PURR_CHECK(has(hover, "Money operator +(Money a, Money b)") && has(hover, "Operator of struct `Money`."));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/definition", 13, 32, ""),
                   "\"range\":{\"start\":{\"line\":4,\"character\":10}"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/prepareRename", 13, 32, ""),
                   "Operators are named by their symbol"));
    const char *members = complete(OPERATORS "system S(Wallet wallet)\n{\n    var d = wallet.total.$\n}\n");
    PURR_CHECK(offers(members, "Dollars") && !has(members, "operator"));

    open_document(OPERATORS "system S(Wallet wallet)\n{\n    var d = wallet.total.Dol$lars();\n}\n");
    request_with("textDocument/rename", "\"newName\":\"Whole\"");
    const char *renamed = apply_reply(OPERATORS "system S(Wallet wallet)\n{\n    var d = wallet.total.Dollars();\n}\n",
                                      "file:///test.purr");
    PURR_CHECK(has(renamed, "int Whole() {") && has(renamed, "wallet.total.Whole();"));

    PURR_CHECK(offers(complete("$"), "function"));
    const char *in_struct = complete("struct Money\n{\n    int cents;\n    $\n}\nscene Main { }\n");
    PURR_CHECK(offers(in_struct, "method") && offers(in_struct, "mut method") && offers(in_struct, "operator"));
    PURR_CHECK(has(in_struct, "Money operator ${1:+}(Money a, Money b)"));
    const char *in_component = complete("component Unit\n{\n    int kills;\n    $\n}\nscene Main { }\n");
    PURR_CHECK(offers(in_component, "method") && !offers(in_component, "operator"));
    PURR_CHECK(offers(complete("struct Money\n{\n    int cents;\n    Money $\n}\nscene Main { }\n"), "operator"));

    static const char messy[] = "struct Money\n{\nint cents;\nMoney operator+(Money a,Money b) { return a; }\n"
                                "Money operator - (Money a) { return Money { cents = -a.cents }; }\n}\nscene Main { }\n";
    static const char expected[] = "struct Money\n{\n    int cents;\n    Money operator +(Money a, Money b) { return a; }\n"
                                   "    Money operator -(Money a) { return Money { cents = -a.cents }; }\n}\n"
                                   "scene Main { }\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
}

// #if and the rest: the formatter leaves directives and what they leave out as they are, and each branch folds.
// ++i and i++ where a value goes: no diagnostic, and the formatter leaves them against their variable.
PURR_TEST(lsp_delayed_locals_and_switch_expressions)
{
    start();
    static const char messy[] = "scene Main { }\n"
                                "enum Mode { Run, Jump }\n"
                                "int Pick(Mode mode)\n"
                                "{\n"
                                "int current;\n"
                                "current=mode switch\n"
                                "{\n"
                                "Mode.Run=>1,\n"
                                "Mode.Jump=>2,\n"
                                "_=>3,\n"
                                "};\n"
                                "return current;\n"
                                "}\n"
                                "Mode PickMode(Mode mode)\n{\nreturn mode switch\n{\n.Run=>.Jump,\n_=>.Run,\n};\n}\n";
    static const char expected[] = "scene Main { }\n"
                                   "enum Mode { Run, Jump }\n"
                                   "int Pick(Mode mode)\n"
                                   "{\n"
                                   "    int current;\n"
                                   "    current = mode switch\n"
                                   "    {\n"
                                   "        Mode.Run => 1,\n"
                                   "        Mode.Jump => 2,\n"
                                   "        _ => 3,\n"
                                   "    };\n"
                                   "    return current;\n"
                                   "}\n"
                                   "Mode PickMode(Mode mode)\n{\n    return mode switch\n    {\n        .Run => .Jump,\n        _ => .Run,\n    };\n}\n";
    open_document(messy);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 4, 6, ""), "int current"));
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 4, 6,
                               "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 3);
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 7, 6, ""), "Mode.Run"));
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
    PURR_CHECK(has(format_reply(expected), "\"result\":[]"));
}

PURR_TEST(lsp_increments_as_values)
{
    start();
    static const char messy[] = "scene Main { }\n"
                                "singleton Count { int n; int picked; }\n"
                                "system S(mut Count c)\n"
                                "{\n"
                                "c.picked=(++c.n%2==0)?c.n++:1;\n"
                                "}\n";
    static const char expected[] = "scene Main { }\n"
                                   "singleton Count { int n; int picked; }\n"
                                   "system S(mut Count c)\n"
                                   "{\n"
                                   "    c.picked = (++c.n % 2 == 0) ? c.n++ : 1;\n"
                                   "}\n";
    open_document(messy);
    PURR_CHECK(has(sent[0], "\"diagnostics\":[]"));
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
}

PURR_TEST(lsp_directives)
{
    start();
    static const char messy[] = "scene Main { }\n"
                                "#if PURR_0_0_OR_NEWER\n"
                                "const int A = 1;\n"
                                "#else\n"
                                "   this isn't /* code {{{\n"
                                "#endif\n"
                                "singleton Count { int n; }\n"
                                "system S(mut Count c)\n"
                                "{\n"
                                "#if PURR_9999_0_OR_NEWER\n"
                                "        nonsense(\n"
                                "#else\n"
                                "c.n=A;\n"
                                "#endif\n"
                                "}\n";
    static const char expected[] = "scene Main { }\n"
                                   "#if PURR_0_0_OR_NEWER\n"
                                   "const int A = 1;\n"
                                   "#else\n"
                                   "   this isn't /* code {{{\n"
                                   "#endif\n"
                                   "singleton Count { int n; }\n"
                                   "system S(mut Count c)\n"
                                   "{\n"
                                   "#if PURR_9999_0_OR_NEWER\n"
                                   "        nonsense(\n"
                                   "#else\n"
                                   "    c.n = A;\n"
                                   "#endif\n"
                                   "}\n";
    open_document(messy);
    PURR_CHECK(has(sent[0], "\"diagnostics\":[]"));
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
    PURR_CHECK(has(format_reply(expected), "\"result\":[]"));

    open_document(expected);
    const char *tokens = request("textDocument/semanticTokens/full");
    PURR_CHECK(has(tokens, "1,0,3,11,0,0,4,17,15,0"));   // #if a keyword, its symbol a macro
    PURR_CHECK(has(tokens, "1,3,22,14,0"));              // The line it leaves out a comment
    const char *folds = request("textDocument/foldingRange");
    PURR_CHECK(has(folds, "{\"startLine\":1,\"endLine\":2,\"kind\":\"region\"}"));
    PURR_CHECK(has(folds, "{\"startLine\":3,\"endLine\":4,\"kind\":\"region\"}"));
    open_document("scene Main { }\n#if false\nthis is no$t code\n#endif\n");
    PURR_CHECK(has(request("textDocument/completion"), "\"items\":[]"));

    static const char symbols[] = "#define MINE\n"
                                  "#if MINE && DEBUG && !FROM_A_COMMAND_LINE\n"
                                  "scene Main { }\n"
                                  "#else\n"
                                  "not code\n"
                                  "#endif\n";
    open_document(symbols);
    PURR_CHECK(has(sent[0], "\"diagnostics\":[]"));
    PURR_CHECK(has(format_reply(symbols), "\"result\":[]"));
    const char *branches = request("textDocument/foldingRange");
    PURR_CHECK(has(branches, "{\"startLine\":1,\"endLine\":2,\"kind\":\"region\"}"));
    PURR_CHECK(!has(branches, "\"startLine\":0"));
    open_document("scene Main { }\n#define LATE\n");
    PURR_CHECK(has(sent[0], "must come before the file's first declaration"));

    // Code reads symbols too: defined(NAME), and define(NAME, default), which editors read as its default (a command
    // line's value they can't know), with no diagnostic; the formatter leaves the calls as they're written
    static const char read[] = "#define MINE\n"
                               "scene Main { }\n"
                               "const bool PREPASS = !defined(NO_PREPASS);\n"
                               "const bool OURS = defined(MINE) && defined(DEBUG);\n"
                               "const int ARMY_SIDE = define(ARMY_SIDE, 500);\n"
                               "singleton Army { int side = ARMY_SIDE; bool prepass = PREPASS; bool ours = OURS; }\n";
    open_document(read);
    PURR_CHECK(has(sent[0], "\"diagnostics\":[]"));
    PURR_CHECK(has(format_reply(read), "\"result\":[]"));
    open_document("scene Main { }\nconst int SIDE = define(SIDE);\n");
    PURR_CHECK(has(sent[0], "define takes a symbol's name and a default value"));
    // Completion offers both where a value goes, and a method of the name hides the build's, with no diagnostic
    const char *offered = complete("scene Main { }\nsingleton Army { int side; }\nsystem S(mut Army army)\n{\n    army.side = $\n}\n");
    PURR_CHECK(offers(offered, "define") && offers(offered, "defined"));
    open_document("scene Main { }\nstruct S { int x; int define(int a, int b) { return a + b; } int G() { return define(x, 2); } }\n");
    PURR_CHECK(has(sent[0], "\"diagnostics\":[]"));
    // ...and a name can't become either
    open_document("scene Main { }\nconst int SI$DE = 500;\nsingleton Army { int side = SIDE; }\n");
    PURR_CHECK(has(request_with("textDocument/rename", "\"newName\":\"define\""), "built into the language"));
    PURR_CHECK(has(request_with("textDocument/rename", "\"newName\":\"defined\""), "built into the language"));
}

PURR_TEST(lsp_folding)
{
    start();
    open_document("// One\n// Two\n// Three\ncomponent Body\n{\n    float x;\n}\nsystem Main()\n{\n    Spawn(Body);\n}\n");
    const char *folds = request("textDocument/foldingRange");
    PURR_CHECK(has(folds, "{\"startLine\":0,\"endLine\":2,\"kind\":\"comment\"}"));
    PURR_CHECK(has(folds, "{\"startLine\":3,\"endLine\":5}"));
    PURR_CHECK(has(folds, "{\"startLine\":7,\"endLine\":9}"));
    check_repeat_at("file:///test.purr", "textDocument/foldingRange", 0, 0, "");
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 3, 10, ""), "component Body"));
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 3, 10,
                                "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 2);

    open_document("using A;\nusing B;\n/* One\n   two */\nnamespace C;\nvoid Draw(int x,\n          int y)\n{\n}\n"
                  "void Call()\n{\n    Draw(\n        1,\n        2\n    );\n    List<int> xs = [\n        1,\n        2];\n}\n");
    folds = request("textDocument/foldingRange");
    PURR_CHECK(has(folds, "{\"startLine\":0,\"endLine\":1,\"kind\":\"imports\"}"));
    PURR_CHECK(has(folds, "{\"startLine\":2,\"endLine\":3,\"kind\":\"comment\"}"));
    PURR_CHECK(has(folds, "{\"startLine\":5,\"endLine\":6}"));
    PURR_CHECK(has(folds, "{\"startLine\":11,\"endLine\":13}"));
    PURR_CHECK(has(folds, "{\"startLine\":15,\"endLine\":17}"));
}

// Braceless bodies under loops keep their level; an enum with a backing type gets its brace moved.
PURR_TEST(lsp_format_braceless_loops)
{
    start();
    static const char messy[] = "singleton F { List<int> xs; Grid2<int> cells; }\nscene Main { }\n"
                                "system S(mut F f)\n{\nwhile (f.xs.count > 3)\nif (f.xs.count > 4)\nreturn;\n"
                                "foreach (var x in f.xs)\nfor (var i = 0; i < x; i++)\nif (i > 2)\nreturn;\n"
                                "parallel (var at in f.cells)\nf.cells[at] = 1;\nreturn;\n}\n";
    static const char expected[] = "singleton F { List<int> xs; Grid2<int> cells; }\nscene Main { }\n"
                                   "system S(mut F f)\n{\n    while (f.xs.count > 3)\n        if (f.xs.count > 4)\n"
                                   "            return;\n    foreach (var x in f.xs)\n        for (var i = 0; i < x; i++)\n"
                                   "            if (i > 2)\n                return;\n    parallel (var at in f.cells)\n"
                                   "        f.cells[at] = 1;\n    return;\n}\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
    PURR_CHECK(has(format_reply(expected), "\"result\":[]"));

    static const char backed[] = "enum Voxel : byte {\n    Air,\n    Stone,\n}\nenum Page {\n    Title,\n}\nscene Main { }\n";
    static const char braced[] = "enum Voxel : byte\n{\n    Air,\n    Stone,\n}\nenum Page\n{\n    Title,\n}\nscene Main { }\n";
    format_reply(backed);
    PURR_CHECK(strcmp(apply_reply(backed, NULL), braced) == 0);
    PURR_CHECK(has(format_reply(braced), "\"result\":[]"));
}

// A code action at a 0-based line.
static const char *actions_at(const int line)
{
    char range[160];
    snprintf(range, sizeof range, "\"range\":{\"start\":{\"line\":%d,\"character\":0},\"end\":{\"line\":%d,\"character\":0}}",
             line, line);
    return request_at("file:///test.purr", "textDocument/codeAction", line, 0, range);
}

PURR_TEST(lsp_quick_fixes)
{
    start();
    open_document("struct Stats\n{\n    float health;\n    void Heal(float amount) { health += amount; }\n}\n"
                  "component Unit { Stats stats; Armor armor; }\n"
                  "void Bump(int count) { count += 1; }\n"
                  "event(EarlySpawned) Setup(with Main) { var x = 1; x = 2; Spawn(Unit); Grow(x, 2.5); }\n"
                  "system Move(mut Velocity velocity) { }\n"
                  "scene Main { }\n");
    const char *method = actions_at(3);
    PURR_CHECK(has(method, "Make 'Heal' mut") && has(method, "\"start\":{\"line\":3,\"character\":4}"));
    PURR_CHECK(has(actions_at(5), "Create struct 'Armor'"));
    const char *param = actions_at(6);
    PURR_CHECK(has(param, "Declare 'count' as mut") && has(param, "\"start\":{\"line\":6,\"character\":10}"));
    const char *main = actions_at(7);
    PURR_CHECK(has(main, "Declare 'x' as mut") && has(main, "\"start\":{\"line\":7,\"character\":39}"));
    PURR_CHECK(has(main, "Create function 'Grow'") && has(main, "\"newText\":\"\\nvoid Grow(int x, float value)\\n{\\n}\\n\""));
    PURR_CHECK(has(main, "\"start\":{\"line\":10,\"character\":0}"));
    PURR_CHECK(has(actions_at(8), "Create component 'Velocity'"));
    check_repeat_at("file:///test.purr", "textDocument/codeAction", 7, 0,
                    "\"range\":{\"start\":{\"line\":7,\"character\":0},\"end\":{\"line\":7,\"character\":0}}");
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 0, 8, ""), "struct Stats"));
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 0, 8,
                                "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 2);
}

// A parameter that's never used, and isn't a component (which `with` replaces), is removed with its comma.
PURR_TEST(lsp_quick_fixes_remove_unused_parameters)
{
    start();
    static const char game[] = "component Spin { float speed; }\n"
                               "singleton Score { int points; }\n"
                               "scene Main { }\n"
                               "event(EarlySpawned) Setup(with Main) { Spawn(Spin); }\n"
                               "system Turn(World world, mut Spin spin) { spin.speed += 1; }\n"
                               "system Count(mut Spin spin, Score score) { spin.speed += 2; }\n";
    for (int line = 4; line <= 5; line++) {
        open_document(game);
        const char *fix = actions_at(line);
        PURR_CHECK(has(fix, line == 4 ? "\"title\":\"Remove 'world'\",\"kind\":\"quickfix\",\"isPreferred\":true,\"diagnostics\":[{"
                                      : "\"title\":\"Remove 'score'\",\"kind\":\"quickfix\",\"isPreferred\":true,\"diagnostics\":[{"));
        const json *reply = json_parse(last_sent(), strlen(last_sent()));
        const json *edits = json_path(json_get(reply, "result")->items[0], "edit", "changes", "file:///test.purr", NULL);
        char text[1024];
        snprintf(text, sizeof text, "%s", game);
        apply_edits(text, sizeof text, edits);
        json_release();
        PURR_CHECK(has(text, line == 4 ? "system Turn(mut Spin spin) {" : "system Count(mut Spin spin) {"));
        open_document(text);
        PURR_CHECK(!has(last_sent(), line == 4 ? "'world' is never used" : "'score' is never used"));
        PURR_CHECK(has(last_sent(), line == 4 ? "'score' is never used" : "'world' is never used"));
    }
}

// The checker's "did you mean" is a quick fix, from where the name is, not
// from the message.
PURR_TEST(lsp_quick_fixes_from_suggestions)
{
    start();
    static const char typo[] = GAME_TYPES "system Move(mut Body body)\n{\n    body.radus = 1;\n}\n";
    open_document(typo);
    PURR_CHECK(has(last_sent(), "did you mean 'radius'?"));
    const char *fix = actions_at(24);
    PURR_CHECK(has(fix, "\"title\":\"Change to 'radius'\",\"kind\":\"quickfix\",\"isPreferred\":true,\"diagnostics\":[{"));
    const json *reply = json_parse(last_sent(), strlen(last_sent()));
    const json *edits = json_path(json_get(reply, "result")->items[0], "edit", "changes", "file:///test.purr", NULL);
    char text[8192];
    snprintf(text, sizeof text, "%s", GAME_TYPES "system Move(mut Body body)\n{\n    body.radus = 1;\n}\n");
    apply_edits(text, sizeof text, edits);
    json_release();
    PURR_CHECK(has(text, "    body.radius = 1;\n"));

    open_document(GAME_TYPES "system Move(mut Body body)\n{\n    body.radius = Math.Clmp(body.radius, 0, 1);\n}\n");
    const char *math = actions_at(24);
    PURR_CHECK(has(math, "Change to 'Clamp'"));
    PURR_CHECK(has(math, "{\"range\":{\"start\":{\"line\":24,\"character\":23},\"end\":{\"line\":24,\"character\":27}},"
                         "\"newText\":\"Clamp\"}"));
    PURR_CHECK(!has(actions_at(23), "Change to"));

    open_document(GAME_TYPES "system Move(mut Body body)\n{\n    body.position = Math.NormalizeSafe(body.position);\n}\n");
    PURR_CHECK(has(last_sent(), "Math.NormalizeSafe is gone; write Math.Normalize"));
    PURR_CHECK(has(last_sent(), "which gives zero for a vector too short to normalize"));
    const char *gone = actions_at(24);
    PURR_CHECK(has(gone, "\"title\":\"Change to 'Normalize'\",\"kind\":\"quickfix\",\"isPreferred\":true"));
    PURR_CHECK(has(gone, "{\"range\":{\"start\":{\"line\":24,\"character\":25},\"end\":{\"line\":24,\"character\":38}},"
                         "\"newText\":\"Normalize\"}"));
}

// `with ownership` and `without ownership`: `ownership` is a keyword right after them, and a name anywhere else.
PURR_TEST(lsp_ownership)
{
    start();
    const char *with = complete(GAME_TYPES "view Mine(Body body, with $)\n{\n}\n");
    PURR_CHECK(offers(with, "ownership"));
    PURR_CHECK(offers(with, "Body"));
    PURR_CHECK(has(with, "Entities this machine's player owns"));
    const char *without = complete(GAME_TYPES "view Rest(Body body, without $)\n{\n}\n");
    PURR_CHECK(offers(without, "ownership"));
    PURR_CHECK(has(without, "Entities this machine's player doesn't own"));
    PURR_CHECK(offers(complete(GAME_TYPES "local event(EarlySpawned) Mine(Body body, with $)\n{\n}\n"), "ownership"));
    PURR_CHECK(offers(complete(GAME_TYPES "local event(verified Destroyed) Rest(Body body, without $)\n{\n}\n"), "ownership"));
    PURR_CHECK(!offers(complete(GAME_TYPES "local event Blink { }\nlocal event(Blink) Blinked(with $)\n{\n}\n"), "ownership"));
    PURR_CHECK(!offers(complete(GAME_TYPES "system Move(mut Body body, with $)\n{\n}\n"), "ownership"));
    PURR_CHECK(!offers(complete(GAME_TYPES "event(EarlySpawned) Grow(mut Body body, without $)\n{\n}\n"), "ownership"));
    PURR_CHECK(!offers(complete(GAME_TYPES "view Mine($)\n{\n}\n"), "ownership"));

    open_document(GAME_TYPES "view Mine(Body body, with owner$ship)\n{\n    Debug.Log($$\"{body.position}\");\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "with ownership"));
    PURR_CHECK(has(hover, "the entities this machine's player owns"));
    // A keyword (11), 11 columns after the parameter `body`
    PURR_CHECK(has(request("textDocument/semanticTokens/full"), ",0,11,9,11,0,"));
    PURR_CHECK(has(request("textDocument/prepareRename"), "'ownership' is a keyword here"));
    open_document(GAME_TYPES "local event(EarlySpawned) Mine(Body body, with owner$ship)\n{\n    Debug.Assert(body.radius > 0);\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *listener = request("textDocument/hover");
    PURR_CHECK(has(listener, "local handler") && has(listener, "The owner is the one when the event ran"));
    open_document(GAME_TYPES "view Re$st(Body body, with Owner, without ownership)\n{\n    Debug.Log($$\"{body.position}\");\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "view Rest(Body body, with Owner, without ownership)"));

    open_document(GAME_TYPES "system Move(mut Body body, with ownership)\n{\n    body.radius = 1;\n}\n");
    PURR_CHECK(has(last_sent(), "a system can't filter by 'with ownership'"));
    PURR_CHECK(has(last_sent(), "for entities that have any owner write 'with Owner'"));
    const char *fix = actions_at(22);
    PURR_CHECK(has(fix, "\"title\":\"Change to 'Owner'\",\"kind\":\"quickfix\""));
    PURR_CHECK(has(fix, "{\"range\":{\"start\":{\"line\":22,\"character\":32},\"end\":{\"line\":22,\"character\":41}},"
                        "\"newText\":\"Owner\"}"));

    static const char messy[] = "component Body { float x; }\nscene Main { }\n"
                                "event(EarlySpawned) Setup(with Main) { Spawn(Body, Owner); }\n"
                                "view Mine( Body body,with   ownership ){ Debug.Log($$\"{body.x}\"); }\n"
                                "view Rest(Body body ,without ownership) { Debug.Log($$\"{body.x}\"); }\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(has(formatted, "view Mine(Body body, with ownership) { "));
    PURR_CHECK(has(formatted, "view Rest(Body body, without ownership) { "));

    open_document("local singleton ownership { int ownership = 3; }\nscene Main { }\n"
                  "int Twice(int ownership) { return ownership * 2; }\n"
                  "view Share(owner$ship ownership)\n{\n    if (Twice(ownership.ownership) > 1) Debug.Log(\"shared\");\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "local singleton ownership"));
    const char *tokens = request("textDocument/semanticTokens/full");
    PURR_CHECK(has(tokens, ",1,5,5,9,1,0,6,9,3,0,0,10,9,5,3,")); // Share, then a class (3) and a parameter (5)
}

#define VERIFIED_TYPES                                                         \
    GAME_TYPES                                                                 \
    "component Dead { }\n"                                                     \
    "component Box { float3 pos; local int bakes; }\n"                         \
    "local singleton Seen { int count; }\n"

// `previous` before a binding of a system's query: a keyword there, and a name anywhere else.
PURR_TEST(lsp_previous)
{
    start();
    const char *first = complete(VERIFIED_TYPES "system Look(mut Body body, query ($) others)\n{\n}\n");
    PURR_CHECK(offers(first, "previous") && offers(first, "with") && offers(first, "Body"));
    PURR_CHECK(has(first, "The value as this tick started; never waits for another system"));
    PURR_CHECK(offers(complete(VERIFIED_TYPES "system Look(mut Body body, query (Dead dead, $) others)\n{\n}\n"), "previous"));
    const char *type = complete(VERIFIED_TYPES "system Look(mut Body body, query (previous $) others)\n{\n}\n");
    PURR_CHECK(offers(type, "Body") && offers(type, "Dead") && !offers(type, "previous") && !offers(type, "PlayerInput"));
    // Not a filter's, a view's, a handler's, a function's or the system's own parameter's
    PURR_CHECK(!offers(complete(VERIFIED_TYPES "system Look(mut Body body, query (with $) others)\n{\n}\n"), "previous"));
    PURR_CHECK(!offers(complete(VERIFIED_TYPES "view Bar(Body body, query ($) others)\n{\n}\n"), "previous"));
    PURR_CHECK(offers(complete(VERIFIED_TYPES "event(EarlySpawned) Grow(mut Body body, query ($) others)\n{\n}\n"), "previous"));
    PURR_CHECK(!offers(complete(VERIFIED_TYPES "int Count(query ($) others)\n{\n    return 0;\n}\n"), "previous"));
    PURR_CHECK(!offers(complete(VERIFIED_TYPES "system Look(mut Body body, $)\n{\n}\n"), "previous"));

    static const char program[] = VERIFIED_TYPES
        "system Grow(mut Body body) { body.radius += 1; }\n"
        "system Look(mut Body body, query (prev$ious Body other) others)\n{\n"
        "    mut var pull = float2(0, 0);\n"
        "    foreach (var o in others)\n    {\n"
        "        if (Math.Distance(o.other.position, body.position) > 5) continue;\n"
        "        pull += o.other.position * 0.01;\n    }\n"
        "    body.position += pull;\n}\n"
        "system Sum(mut Arena arena, query (previous Body b) all)\n{\n"
        "    foreach (var row in all) arena.halfSize.x += row.b.radius;\n}\n";
    open_document(program);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "previous Body other"));
    PURR_CHECK(has(hover, "The entity's `Body` as it was when this tick started"));
    PURR_CHECK(has(hover, "reading it never keeps its entities on one thread"));
    PURR_CHECK(has(request("textDocument/prepareRename"), "'previous' is a keyword here"));
    const char *lenses = request("textDocument/codeLens");
    PURR_CHECK(count(lenses, "Query: reads Body as the tick started") == 2);
    // Look changes Body and searches every other's: across threads, after Grow over its own rows alone, and
    // Sum waits for nobody; the loop's index is of the tick's start
    PURR_CHECK(count(lenses, "its entities go across threads") == 2 && !has(lenses, "on one thread"));
    PURR_CHECK(has(lenses, "as the tick started: its index is made once a tick"));
    PURR_CHECK(!has(lenses, "after Grow: it writes Body.radius") && !has(lenses, "after Look"));

    // The system's hover, the query's and the binding's
    open_document(VERIFIED_TYPES "system Lo$ok(mut Body body, query (previous Body other) others)\n{\n"
                                 "    foreach (var o in others) body.radius += o.other.radius;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *system = request("textDocument/hover");
    PURR_CHECK(has(system, "system Look(mut Body body, query (previous Body other) others)"));
    PURR_CHECK(has(system, "It reads any entity's `Body` as the tick started, so it never waits for another system over that"));
    PURR_CHECK(has(system, "Its entities can run across threads."));
    open_document(VERIFIED_TYPES "system Look(mut Body body, query (previous Body oth$er) others)\n{\n"
                                 "    foreach (var o in others) body.radius += o.other.radius;\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "As it was when this tick started."));

    // Through the World: offered, explained, and said above the system
    const char *world = complete(VERIFIED_TYPES "system Look(mut Body body, World world, Entity e)\n{\n    world.$\n}\n");
    PURR_CHECK(offers(world, "GetPrevious") && offers(world, "HasPrevious") && offers(world, "TryGetPrevious") && offers(world, "Get"));
    PURR_CHECK(has(world, "TryGetPrevious<${1:Component}>(${2:entity}, out var ${3:value})"));
    open_document(VERIFIED_TYPES "system Look(mut Body body, World world)\n{\n"
                                 "    body.radius += world.GetPrev$ious<Body>(this).radius;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *asked = request("textDocument/hover");
    PURR_CHECK(has(asked, "GetPrevious<") && has(asked, "as it was when this tick started"));
    const char *asking = request("textDocument/codeLens");
    PURR_CHECK(has(asking, "World/query: reads Body as the tick started") && has(asking, "its entities go across threads"));
    // A match handler takes the word too
    open_document(VERIFIED_TYPES "event(EarlySpawned) Heard(mut Arena arena, with Body, query (prev$ious Body was) all)\n{\n"
                                 "    foreach (var row in all) arena.halfSize.x += row.was.radius;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "The entity's `Body` as it was when this tick started"));

    // Where it can't be: the error, and the word still explained
    open_document(VERIFIED_TYPES "view Bar(Body body, query (prev$ious Body other) others)\n{\n"
                                 "    foreach (var o in others) { }\n}\n");
    PURR_CHECK(has(last_sent(), "a view's query can't use 'previous'"));
    PURR_CHECK(has(request("textDocument/hover"), "The value as the tick started. Write it before a binding in a system's query"));
    // A name anywhere else
    open_document(VERIFIED_TYPES "int Step(int previous, int next) { return previous + next; }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
}

// `verified` before a view's parameter, after `with` and `without`: a keyword there, and a name anywhere else.
PURR_TEST(lsp_verified)
{
    start();
    const char *first = complete(VERIFIED_TYPES "view Bar($)\n{\n}\n");
    PURR_CHECK(offers(first, "verified") && offers(first, "mut") && offers(first, "Body"));
    PURR_CHECK(has(first, "The server's confirmed value, not this machine's prediction"));
    PURR_CHECK(offers(complete(VERIFIED_TYPES "view Bar(Body body, $)\n{\n}\n"), "verified"));
    const char *with = complete(VERIFIED_TYPES "view Corpses(Body body, with $)\n{\n}\n");
    PURR_CHECK(offers(with, "verified") && offers(with, "ownership") && offers(with, "Dead"));
    PURR_CHECK(has(with, "Entities that have it in the server's confirmed world"));
    const char *without = complete(VERIFIED_TYPES "view Fresh(Body body, without $)\n{\n}\n");
    PURR_CHECK(offers(without, "verified"));
    PURR_CHECK(has(without, "Entities that don't have it in the server's confirmed world"));
    const char *type = complete(VERIFIED_TYPES "view Bar(Body body, verified $)\n{\n}\n");
    PURR_CHECK(offers(type, "Body") && offers(type, "Dead") && offers(type, "Arena"));
    PURR_CHECK(!offers(type, "Seen") && !offers(type, "PlayerInput") && !offers(type, "verified"));
    const char *filter = complete(VERIFIED_TYPES "view Corpses(Body body, with verified $)\n{\n}\n");
    PURR_CHECK(offers(filter, "Dead") && offers(filter, "Body") && !offers(filter, "Arena") && !offers(filter, "Seen"));
    PURR_CHECK(!offers(complete(VERIFIED_TYPES "system Move(mut Body body, $)\n{\n}\n"), "verified"));
    PURR_CHECK(!offers(complete(VERIFIED_TYPES "system Move(mut Body body, with $)\n{\n}\n"), "verified"));
    PURR_CHECK(!offers(complete(VERIFIED_TYPES "event(EarlySpawned) Grow(mut Body body, $)\n{\n}\n"), "verified"));
    PURR_CHECK(!offers(complete(VERIFIED_TYPES "local event(EarlySpawned) Grow(Body body, $)\n{\n}\n"), "verified"));
    PURR_CHECK(!offers(complete(VERIFIED_TYPES "void Heal(Body body, $)\n{\n}\n"), "verified"));
    PURR_CHECK(!offers(complete(VERIFIED_TYPES "view Bar(mut $)\n{\n}\n"), "verified"));
    PURR_CHECK(offers(complete(VERIFIED_TYPES "view Bar(mut verified $)\n{\n}\n"), "Box"));

    open_document(VERIFIED_TYPES "view Bar(Body mine, veri$fied Body sure, mut Seen seen)\n{\n"
                                 "    if (mine.radius < sure.radius) seen.count += 1;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "verified Body sure"));
    PURR_CHECK(has(hover, "The entity's `Body` as of the last tick the server confirmed"));
    PURR_CHECK(has(hover, "The view runs for its entities that also exist in the confirmed world."));
    // A keyword (11), 6 columns after the parameter `mine`, then the struct (2) it's of
    PURR_CHECK(has(request("textDocument/semanticTokens/full"), ",0,5,4,5,3,0,6,8,11,0,0,9,4,2,0,"));
    PURR_CHECK(has(request("textDocument/prepareRename"), "'verified' is a keyword here"));
    open_document(VERIFIED_TYPES "view Ba$r(Body mine, verified Body sure, mut Seen seen)\n{\n"
                                 "    if (mine.radius < sure.radius) seen.count += 1;\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "view Bar(Body mine, verified Body sure, mut Seen seen)"));
    open_document(VERIFIED_TYPES "view Bar(Body mine, verified Body su$re, mut Seen seen)\n{\n"
                                 "    if (mine.radius < sure.radius) seen.count += 1;\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "verified Body sure"));
    open_document(VERIFIED_TYPES "view Sure(veri$fied Body body, mut Seen seen)\n{\n    if (body.radius > 0) seen.count += 1;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "All the view's components are `verified`, so it runs for the confirmed "
                                                  "world's entities."));
    open_document(VERIFIED_TYPES "view Board(Arena mine, veri$fied Arena sure, mut Seen seen)\n{\n"
                                 "    if (mine.halfSize.x != sure.halfSize.x) seen.count += 1;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "`Arena` as of the last tick the server confirmed"));
    open_document(VERIFIED_TYPES "view Corpses(Body body, mut Seen seen, with veri$fied Dead)\n{\n"
                                 "    if (body.radius > 0) seen.count += 1;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *has_it = request("textDocument/hover");
    PURR_CHECK(has(has_it, "with verified Dead"));
    PURR_CHECK(has(has_it, "Filter: the view only runs for entities that have `Dead` in the server's confirmed world"));
    open_document(VERIFIED_TYPES "view Fresh(Body body, mut Seen seen, without veri$fied Dead)\n{\n"
                                 "    if (body.radius > 0) seen.count += 1;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *lacks_it = request("textDocument/hover");
    PURR_CHECK(has(lacks_it, "without verified Dead"));
    PURR_CHECK(has(lacks_it, "are in the server's confirmed world and don't have `Dead` there"));
    PURR_CHECK(has(request("textDocument/semanticTokens/full"), ",0,14,8,11,0,0,9,4,2,0,")); // After `seen, without`, then Dead

    open_document(VERIFIED_TYPES "system Move(veri$fied Body body, mut Arena arena)\n{\n    arena.halfSize.x = body.radius;\n}\n");
    PURR_CHECK(has(last_sent(), "a system can't read 'verified' state: only local code can"));
    PURR_CHECK(has(request("textDocument/hover"), "Write it before a component or singleton in a view's parameters"));
    PURR_CHECK(has(request("textDocument/semanticTokens/full"), ",0,5,8,11,0,0,9,4,2,0,")); // After `Move`

    static const char unused[] = VERIFIED_TYPES "view Ghosts(Body body, verified Dead dead, mut Seen seen)\n{\n"
                                                "    if (body.radius > 0) seen.count += 1;\n}\n";
    open_document(unused);
    PURR_CHECK(has(last_sent(), "'dead' is never used"));
    PURR_CHECK(has(actions_at(25), "Only require it: 'with verified Dead'"));
    PURR_CHECK(has(apply_first_action(unused), "view Ghosts(Body body, with verified Dead, mut Seen seen)\n"));
    static const char never_written[] = VERIFIED_TYPES "view Show(mut verified Box box, mut Seen seen)\n{\n"
                                                       "    if (box.bakes > 0) seen.count += 1;\n}\n";
    open_document(never_written);
    PURR_CHECK(has(last_sent(), "'box' is 'mut' but never written"));
    PURR_CHECK(has(actions_at(25), "Remove 'mut' from 'box'"));
    PURR_CHECK(has(apply_first_action(never_written), "view Show(verified Box box, mut Seen seen)\n"));
    static const char read_only[] = VERIFIED_TYPES "view Show(verified Box box)\n{\n    box.bakes += 1;\n}\n";
    open_document(read_only);
    PURR_CHECK(has(last_sent(), "'box' is read-only"));
    PURR_CHECK(has(actions_at(27), "Declare 'box' as mut"));
    PURR_CHECK(has(apply_first_action(read_only), "view Show(mut verified Box box)\n"));

    static const char messy[] = VERIFIED_TYPES
        "view Bar( Body mine,verified   Body sure ,mut Seen seen,without  verified Dead ){ if (mine.radius < sure.radius) seen.count += 1; }\n";
    format_reply(messy);
    PURR_CHECK(has(apply_reply(messy, NULL), "view Bar(Body mine, verified Body sure, mut Seen seen, without verified Dead) { "));

    open_document("local singleton verified { int verified = 3; }\nscene Main { }\n"
                  "int Twice(int verified) { return verified * 2; }\n"
                  "view Share(veri$fied trust)\n{\n    if (Twice(trust.verified) > 1) Debug.Log(\"shared\");\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "local singleton verified"));
    const char *tokens = request("textDocument/semanticTokens/full");
    PURR_CHECK(has(tokens, ",1,5,5,9,1,0,6,8,3,0,0,9,5,5,3,")); // Share, then a class (3) and a parameter (5)
}

#define HEARD                                                                                                   \
    GAME_TYPES                                                                                                  \
    "event Hit { int damage; }\n"                                                                               \
    "event Rang { int at; }\n"                                                                                  \
    "local singleton Fx { int flashes; }\n"                                                                     \
    "system Strike(with Body) { this.Send(Hit { damage = 2 }); Send(Rang { at = 1 }); }\n"                      \
    "event(Hit hit) TakeHit(mut Body body) { body.radius -= hit.damage; }\n"                                    \
    "local event(Hit hit) ShowHit(Body body, mut Fx fx) { if (body.radius > hit.damage) fx.flashes += 1; }\n"   \
    "local event(verified Hit hit) SureHit(mut Fx fx) { fx.flashes += hit.damage; }\n"                          \
    "local event(Rang rang) HearRang(mut Fx fx) { fx.flashes += rang.at; }\n"                                   \
    "local event(EarlySpawned) Born(Body body, mut Fx fx) { if (body.radius > 0) fx.flashes += 1; }\n"

// `local event(Changed<Body.radius> change)`: the component and each field are named as a type and members are
PURR_TEST(lsp_changed_triggers)
{
    start();
    open_document(GAME_TYPES
                  "struct Stats { int level; }\n"
                  "component Unit { Stats stats; }\n"
                  "local singleton Fx { int flashes; }\n"
                  "local event(Changed<Body.radius> change) Flash(mut Fx fx) { fx.flashes += 1; }\n"
                  "local event(Changed<Unit.stats.level> change) Up(mut Fx fx) { fx.flashes += change.value - change.old; }\n");
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 25, 21, ""), "component Body"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 26, 32, ""), "level"));
    const char *flash = request_at("file:///test.purr", "textDocument/hover", 25, 44, "");
    PURR_CHECK(has(flash, "local event(Changed<Body.radius> change) Flash(mut Fx fx)"));
    PURR_CHECK(has(flash, "for each entity whose `radius` a tick changed, with the old value (`old`)"));
    const char *body = rename_at(25, 21, "Ball");
    PURR_CHECK(has(body, "\"start\":{\"line\":25,\"character\":20}") && has(body, "\"start\":{\"line\":0,\"character\":10}"));
    const char *radius = rename_at(25, 26, "size");
    PURR_CHECK(has(radius, "\"start\":{\"line\":25,\"character\":25}") && has(radius, "\"start\":{\"line\":3,\"character\":10}"));
    const char *level = rename_at(26, 32, "rank");
    PURR_CHECK(has(level, "\"start\":{\"line\":26,\"character\":31}") && has(level, "\"start\":{\"line\":22,\"character\":19}"));
    // The change's own fields are the engine's
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 26, 99, ""), "old"));
    PURR_CHECK(has(rename_at(26, 99, "before"), "Fields of built-in types can't be renamed."));
    // The formatter writes it as a generic type is written
    static const char formatted[] = "component Health\n{\n    int value;\n}\nlocal singleton Fx\n{\n    int flashes;\n}\n"
                                    "local event(verified Changed<Health.value> change) Flash(mut Fx fx)\n{\n"
                                    "    fx.flashes += change.old - change.value;\n}\n";
    PURR_CHECK(has(format_reply(formatted), "\"result\":[]"));
}

// Local handlers of the match's events, `local event(Hit hit)` and `local event(verified Hit hit)`: hovers, lenses, implementations.
PURR_TEST(lsp_local_handlers_of_match_events)
{
    start();
    open_document(HEARD);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    const char *shows = request_at("file:///test.purr", "textDocument/hover", 27, 24, "");
    PURR_CHECK(has(shows, "local event(Hit hit) ShowHit(Body body, mut Fx fx)"));
    PURR_CHECK(has(shows, "A local handler of the match's `Hit`. It runs on this machine at the start of a frame, before the views"));
    PURR_CHECK(has(shows, "for each `Hit` the ticks since the last frame sent to an entity that matches its parameters"));
    PURR_CHECK(has(shows, "It hears each one once, even if ticks run again"));
    PURR_CHECK(has(shows, "Runs 1st of 2 local handlers of `Hit`."));
    const char *sure = request_at("file:///test.purr", "textDocument/hover", 28, 33, "");
    PURR_CHECK(has(sure, "local event(verified Hit hit) SureHit(mut Fx fx)"));
    PURR_CHECK(has(sure, "for each `Hit` sent in the ticks the server confirmed since the last frame"));
    PURR_CHECK(has(sure, "sees the match as that tick left it"));
    PURR_CHECK(has(sure, "Runs 2nd of 2 local handlers of `Hit`."));
    const char *born = request_at("file:///test.purr", "textDocument/hover", 30, 28, "");
    PURR_CHECK(has(born, "A local handler of the match's `EarlySpawned`"));
    const char *takes = request_at("file:///test.purr", "textDocument/hover", 26, 17, "");
    PURR_CHECK(has(takes, "Runs when a `Hit` is sent to an entity that matches its parameters, at the end of the tick."));
    PURR_CHECK(!has(takes, "handlers of"));

    // `verified` before the event: a keyword (11), then the event (a struct, 2), its name and the handler's
    const char *word = request_at("file:///test.purr", "textDocument/hover", 28, 14, "");
    PURR_CHECK(has(word, "event(verified Hit hit)"));
    PURR_CHECK(has(word, "The handler hears each `Hit` once, when the server confirms the tick that sent it"));
    PURR_CHECK(has(request("textDocument/semanticTokens/full"), ",1,12,8,11,0,0,9,3,2,0,0,4,3,5,3,0,5,7,9,1,"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/prepareRename", 28, 14, ""), "'verified' is a keyword"));

    const char *hit = request_at("file:///test.purr", "textDocument/hover", 22, 7, "");
    PURR_CHECK(has(hit, "Sent with `Send`, and handled by `event(...)` handlers at the end of the tick."));
    PURR_CHECK(has(hit, "Local handlers hear it on each machine, at the start of a frame: `ShowHit`, `SureHit` (once the "
                        "server confirmed it)."));
    const char *rang = request_at("file:///test.purr", "textDocument/hover", 23, 7, "");
    PURR_CHECK(has(rang, "Only local code handles it, so it costs the match nothing."));
    PURR_CHECK(has(rang, "at the start of a frame: `HearRang`."));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 30, 14, ""), "at the start of a frame: `Born`."));

    const char *lenses = request("textDocument/codeLens");
    PURR_CHECK(has(lenses, "stage 1"));
    PURR_CHECK(has(lenses, "{\"range\":{\"start\":{\"line\":27,\"character\":21},\"end\":{\"line\":27,\"character\":28}},"
                           "\"command\":{\"title\":\"hears Hit at the start of a frame\""));
    PURR_CHECK(has(lenses, "\"title\":\"hears Hit once the server confirmed it\""));
    PURR_CHECK(has(lenses, "\"title\":\"hears Rang at the start of a frame\""));
    PURR_CHECK(has(lenses, "\"title\":\"hears EarlySpawned at the start of a frame\""));
    PURR_CHECK(count(lenses, "\"title\":\"hears ") == 4);
    check_repeat_lenses("file:///test.purr");
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 27, 24, ""), "Runs 1st of 2 local handlers"));

    const char *handlers = request_at("file:///test.purr", "textDocument/implementation", 22, 7, "");
    PURR_CHECK(has(handlers, "{\"line\":26,\"character\":15}"));
    PURR_CHECK(has(handlers, "{\"line\":27,\"character\":21}"));
    PURR_CHECK(has(handlers, "{\"line\":28,\"character\":30}"));
    PURR_CHECK(count(handlers, "\"uri\"") == 3);
    const char *uses = request_at("file:///test.purr", "textDocument/references", 22, 7, "\"context\":{\"includeDeclaration\":true}");
    PURR_CHECK(count(uses, "\"uri\"") == 5);
    PURR_CHECK(has(uses, "{\"line\":28,\"character\":21}"));
    PURR_CHECK(has(request("textDocument/documentSymbol"), "\"name\":\"ShowHit\",\"detail\":\"local event handler\""));

    open_document(HEARD "system Break(mut Body body)\n{\n    body.pos = 1;\n}\n");
    PURR_CHECK(has(last_sent(), "\"severity\":1"));
    PURR_CHECK(count(request("textDocument/codeLens"), "\"title\":\"hears ") == 4);
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 23, 7, ""), "Only local code handles it"));
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/implementation", 22, 7, ""), "\"uri\"") == 3);

    open_document(GAME_TYPES "event Hit { int damage; }\nsystem Strike(with Body) { this.Send(Hit { damage = 2 }); }\n"
                             "event(veri$fied Hit hit) TakeHit(mut Body body) { body.radius -= hit.damage; }\n");
    PURR_CHECK(has(last_sent(), "only a local handler can hear 'verified' events"));
    PURR_CHECK(has(request("textDocument/hover"), "or before a local handler's event."));

    const char *trigger = complete(GAME_TYPES "event Hit { }\nlocal event Note { }\nlocal event($)\n");
    PURR_CHECK(offers(trigger, "verified") && offers(trigger, "Hit") && offers(trigger, "Note") && offers(trigger, "EarlySpawned"));
    PURR_CHECK(offers(trigger, "Shown") && offers(trigger, "Hidden"));
    PURR_CHECK(has(trigger, "Once the server confirmed the tick that sent the event"));
    const char *confirmed = complete(GAME_TYPES "event Hit { }\nlocal event Note { }\nlocal event(verified $)\n");
    PURR_CHECK(offers(confirmed, "Hit") && offers(confirmed, "EarlySpawned") && offers(confirmed, "PlayerJoined"));
    PURR_CHECK(offers(confirmed, "Shown") && offers(confirmed, "Hidden"));
    PURR_CHECK(!offers(confirmed, "Note") && !offers(confirmed, "Forgotten") && !offers(confirmed, "verified"));
    PURR_CHECK(!offers(complete(GAME_TYPES "event Hit { }\nevent($)\n"), "verified"));
    PURR_CHECK(!offers(complete(GAME_TYPES "event($)\n"), "Shown"));
    PURR_CHECK(!offers(complete(GAME_TYPES "event($)\n"), "Hidden"));
    PURR_CHECK(!offers(complete(GAME_TYPES "command($)\n"), "verified"));

    open_document(GAME_TYPES "local singleton Seen { int n; }\n"
                  "local event(Sho$wn) Available(Body body, mut Seen seen) { seen.n += int(body.radius); }\n");
    PURR_CHECK(has(request("textDocument/hover"), "became available on this machine"));
    open_document(GAME_TYPES "local singleton Seen { int n; }\n"
                  "local event(Hid$den) Concealed(Body body, mut Seen seen) { seen.n += int(body.radius); }\n");
    PURR_CHECK(has(request("textDocument/hover"), "the last state this machine was allowed to see"));

    static const char messy[] = GAME_TYPES "event Hit { int damage; }\nlocal singleton Fx { int flashes; }\n"
                                           "system Strike(with Body) { this.Send(Hit { damage = 2 }); }\n"
                                           "local event( verified   Hit hit )SureHit(mut Fx fx){ fx.flashes += hit.damage; }\n";
    format_reply(messy);
    PURR_CHECK(has(apply_reply(messy, NULL), "local event(verified Hit hit) SureHit(mut Fx fx) { fx.flashes += hit.damage; }\n"));
}

#define VISIBILITY_GAME \
    "component Card { int value; }\n" \
    "singleton Policies { VisibilityGroup group; }\n" \
    "scene Main { }\n" \
    "event(EarlySpawned) Setup(with Main, mut Policies policies)\n" \
    "{\n" \
    "    policies.group = Visibility.CreateGroup(Audience.None);\n" \
    "    Spawn(Card, Visibility { group = policies.group }, Owner);\n" \
    "}\n"

PURR_TEST(lsp_visibility_policies)
{
    start();
    const char *audience = complete(VISIBILITY_GAME "system Work() { Audience.$ }\n");
    PURR_CHECK(offers(audience, "All") && offers(audience, "None"));
    PURR_CHECK(offers(audience, "Only") && offers(audience, "From"));
    PURR_CHECK(has(audience, "PlayerID player") && has(audience, "List<PlayerID> players"));
    const char *groups = complete(VISIBILITY_GAME "system Work() { Visibility.$ }\n");
    PURR_CHECK(offers(groups, "CreateGroup") && offers(groups, "Set") && offers(groups, "DestroyGroup"));
    PURR_CHECK(!offers(complete(VISIBILITY_GAME "view Work() { Visibility.$ }\n"), "CreateGroup"));
    const char *members = complete(VISIBILITY_GAME "system Work(mut Visibility visibility) { visibility.$ }\n");
    PURR_CHECK(offers(members, "group") && offers(members, "Set") && offers(members, "Reset"));
    PURR_CHECK(has(members, "Set<T>(Audience audience)") && has(members, "Set<T>(VisibilityGroup group)"));
    PURR_CHECK(!offers(members, "overrides"));
    members = complete(VISIBILITY_GAME "system Work() { mut var audience = Audience.None; audience.$ }\n");
    PURR_CHECK(offers(members, "Add") && offers(members, "Remove") && offers(members, "Contains"));
    PURR_CHECK(!offers(members, "words") && !offers(members, "all"));
    const char *types = complete(VISIBILITY_GAME "system Work(mut Visibility visibility) { visibility.Set<$ }\n");
    PURR_CHECK(offers(types, "Card") && !offers(types, "Main") && !offers(types, "Visibility"));

    open_document(VISIBILITY_GAME "system Work(Policies policies) { Visibility.Se$t(policies.group, Audience.All); }\n");
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));
    PURR_CHECK(has(request("textDocument/hover"), "Visibility.Set(VisibilityGroup group, Audience audience)"));
    open_document(VISIBILITY_GAME "system Work() { var audience = Audience.A$ll; Debug.Assert(audience.Contains(default)); }\n");
    PURR_CHECK(has(request("textDocument/hover"), "Every player"));
    open_document(VISIBILITY_GAME "system Work(mut Visibility visibility) { visibility.Se$t<Card>(Audience.None); }\n");
    PURR_CHECK(has(request("textDocument/hover"), "whole component"));
    open_document(VISIBILITY_GAME "system Work() { Visibility.Set($); }\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "VisibilityGroup group, Audience audience"));
    open_document(VISIBILITY_GAME "system Work(mut Visibility visibility) { visibility.Set<Card>($); }\n");
    const char *signatures = request("textDocument/signatureHelp");
    PURR_CHECK(has(signatures, "Set<T>(Audience audience)") && has(signatures, "Set<T>(VisibilityGroup group)"));
}

#undef VISIBILITY_GAME

// An error nothing handles: carry on with the default, or pass it on.
PURR_TEST(lsp_quick_fixes_for_errors)
{
    start();
    open_document("enum ParseError { Empty }\nint Parse(string t) fails ParseError { return 1; }\n"
                  "int Twice(string t) fails ParseError\n{\n    Parse(t);\n    var n = Parse(t) + 1;\n    return n;\n}\n"
                  "scene Main { }\nsystem S()\n{\n    Parse(\"1\");\n}\n");
    const char *statement = actions_at(4);
    PURR_CHECK(has(statement, "add '!'\",\"kind\":\"quickfix\",\"isPreferred\":true"));
    PURR_CHECK(has(statement, "{\"range\":{\"start\":{\"line\":4,\"character\":12},\"end\":{\"line\":4,\"character\":12}},"
                              "\"newText\":\"!\"}"));
    PURR_CHECK(has(statement, "Pass the error to the caller of 'Twice': add 'try'"));
    PURR_CHECK(has(statement, "{\"range\":{\"start\":{\"line\":4,\"character\":4},\"end\":{\"line\":4,\"character\":4}},"
                              "\"newText\":\"try \"}"));
    const char *value = actions_at(5);
    PURR_CHECK(has(value, "\"newText\":\"!\"") && has(value, "{\"line\":5,\"character\":20}"));
    const char *system = actions_at(11);
    PURR_CHECK(has(system, "add '!'") && !has(system, "add 'try'"));
}

// The document after the quick fix titled `title`, or NULL when it isn't offered.
static const char *apply_fix(const char *original, const char *title)
{
    snprintf(applied, sizeof applied, "%s", original);
    const json *reply = json_parse(last_sent(), strlen(last_sent()));
    const json *actions = json_get(reply, "result");
    const char *fixed = NULL;
    for (int i = 0; actions && actions->kind == JSON_ARRAY && i < actions->count && !fixed; i++) {
        const char *named = json_str(json_get(actions->items[i], "title"));
        if (!named || strcmp(named, title) != 0) continue;
        const json *edits = json_path(actions->items[i], "edit", "changes", "file:///test.purr", NULL);
        if (!edits || edits->kind != JSON_ARRAY) continue;
        apply_edits(applied, sizeof applied, edits);
        fixed = applied;
    }
    json_release();
    return fixed;
}

// A function runs for no entity, so it has no `this`.
PURR_TEST(lsp_this_in_a_function)
{
    start();
    open_document("scene Main { }\nvoid Helper()\n{\n    this.Destroy();\n}\n");
    PURR_CHECK(has(last_sent(), "functions have no 'this'"));
}

// A local nothing reads: a faded warning, with a fix that removes it or keeps its call.
PURR_TEST(lsp_unused_locals)
{
    start();
    // Line 24 is the system's first statement
    static const char unused[] = GAME_TYPES "system Move(mut Body body, Time time)\n{\n"
                                            "    var move = Math.Normalize(body.position);\n"
                                            "    var fwd = move * 2;\n"
                                            "    body.position += move * time.dt;\n}\n";
    open_document(unused);
    PURR_CHECK(has(last_sent(), "\"message\":\"local 'fwd' is never used\\nnote: remove it, or use it\",\"tags\":[1]"));
    PURR_CHECK(has(last_sent(), "\"range\":{\"start\":{\"line\":25,\"character\":8},\"end\":{\"line\":25,\"character\":11}}"));
    PURR_CHECK(count(last_sent(), "\"severity\":2") == 1);
    const char *remove = actions_at(25);
    PURR_CHECK(has(remove, "\"title\":\"Remove 'fwd'\",\"kind\":\"quickfix\",\"isPreferred\":true,\"diagnostics\":[{"));
    const char *removed = apply_fix(unused, "Remove 'fwd'");
    PURR_REQUIRE(removed != NULL);
    PURR_CHECK(has(removed, "    var move = Math.Normalize(body.position);\n    body.position += move * time.dt;\n}\n"));
    PURR_CHECK(!has(actions_at(24), "Remove '"));

    static const char spawns[] = GAME_TYPES "system Split(mut Body body)\n{\n"
                                            "    var half = Spawn(Body { radius = body.radius / 2 });\n"
                                            "    body.radius /= 2;\n}\n";
    open_document(spawns);
    PURR_CHECK(has(last_sent(), "local 'half' is never used\\nnote: keep the call without the local: 'Spawn(...);'\",\"tags\":[1]"));
    const char *keep = actions_at(24);
    PURR_CHECK(has(keep, "\"title\":\"Keep the call, without 'half'\"") && !has(keep, "Remove 'half'"));
    const char *kept = apply_fix(spawns, "Keep the call, without 'half'");
    PURR_REQUIRE(kept != NULL);
    PURR_CHECK(has(kept, "{\n    Spawn(Body { radius = body.radius / 2 });\n    body.radius /= 2;\n}\n"));

    static const char typed[] = GAME_TYPES "int Bump(mut float radius) { radius += 1; return 1; }\n"
                                           "system Grow(mut Body body)\n{\n    mut int grown = Bump(body.radius);\n}\n";
    open_document(typed);
    actions_at(25);
    const char *bumped = apply_fix(typed, "Keep the call, without 'grown'");
    PURR_REQUIRE(bumped != NULL);
    PURR_CHECK(has(bumped, "{\n    Bump(body.radius);\n}\n"));

    static const char shared[] = GAME_TYPES "system Move(mut Body body)\n{\n"
                                            "    var a = 1; var b = 2; // Two\n    body.radius = b;\n}\n";
    open_document(shared);
    actions_at(24);
    const char *alone = apply_fix(shared, "Remove 'a'");
    PURR_REQUIRE(alone != NULL);
    PURR_CHECK(has(alone, "{\n    var b = 2; // Two\n    body.radius = b;\n}\n"));

    open_document(GAME_TYPES "system Move(mut Body body)\n{\n    mut var total = 0;\n    total += 1;\n"
                             "    for (var i = 0; body.radius < 3; body.radius += 1) { }\n}\n");
    PURR_CHECK(has(last_sent(), "local 'total' is never used\\nnote: it's assigned but never read"));
    PURR_CHECK(has(last_sent(), "local 'i' is never used"));
    PURR_CHECK(count(last_sent(), "\"tags\":[1]") == 2);
    PURR_CHECK(!has(actions_at(24), "Remove '") && !has(actions_at(24), "Keep the call"));
    PURR_CHECK(!has(actions_at(26), "Remove '"));

    open_document("component Bag { List<int> items; int count; }\nscene Main { }\n"
                  "event(EarlySpawned) Setup(with Main) { Spawn(Bag); }\n"
                  "int? First(int count) { if (count == 0) return null; return count; }\n"
                  "system Count(mut Bag bag)\n{\n    foreach (var item in bag.items) bag.count += 1;\n"
                  "    if (First(bag.count) is int first) bag.count += 1;\n"
                  "    bag.items.Sort(a, b) { return false; }\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    open_document(GAME_TYPES "system Move(mut Body body)\n{\n    var speed = 2;\n    body.radus = 1;\n}\n");
    PURR_CHECK(has(last_sent(), "Body has no field 'radus'"));
    PURR_CHECK(!has(last_sent(), "is never used"));
    open_document(GAME_TYPES "system Move(mut Body body)\n{\n    var speed = 2;\n    body.radius = 1;\n}\n");
    PURR_CHECK(has(last_sent(), "local 'speed' is never used"));
}

// Notes about another place go there, and unused access is marked unnecessary.
PURR_TEST(lsp_diagnostic_notes_and_tags)
{
    static const char twice[] = "settings { tickRate = 30; }\nsettings { tickRate = 20; }\nscene Main { }\n";
    start_with("{\"capabilities\":{\"textDocument\":{\"publishDiagnostics\":{\"relatedInformation\":true}}}}");
    open_document(twice);
    PURR_CHECK(has(last_sent(), "\"message\":\"'tickRate' is set twice\",\"relatedInformation\":[{\"location\":"
                                "{\"uri\":\"file:///test.purr\",\"range\":{\"start\":{\"line\":0,\"character\":11}"));
    PURR_CHECK(has(last_sent(), "\"message\":\"the other one is on line 1\"}]"));
    PURR_CHECK(!has(last_sent(), "\\nnote: the other one"));
    start();
    open_document(twice);
    PURR_CHECK(has(last_sent(), "'tickRate' is set twice\\nnote: the other one is on"));

    open_document("component Body { float2 position; }\nsingleton Score { int total; }\n"
                  "event(EarlySpawned) Setup(with Main) { Spawn(Body); }\n"
                  "system Look(mut Body body, Score s) { if (body.position.x > 0) return; }\nscene Main { }\n");
    PURR_CHECK(count(last_sent(), "\"tags\":[1]") == 2);
}

PURR_TEST(lsp_move_to_file)
{
    start();
    open_document("namespace Combat;\n\n// How much damage it takes.\ncomponent Health\n{\n    int value;\n}\n\n"
                  "scene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Health); }\n");
    const char *move = request_at("file:///test.purr", "textDocument/codeAction", 4, 0,
                                  "\"range\":{\"start\":{\"line\":4,\"character\":0},\"end\":{\"line\":4,\"character\":0}}");
    PURR_CHECK(has(move, "\"title\":\"Move 'Health' to Health.purr\",\"kind\":\"refactor.move\""));
    PURR_CHECK(has(move, "{\"kind\":\"create\",\"uri\":\"file:///Health.purr\""));
    PURR_CHECK(has(move, "\"newText\":\"namespace Combat;\\n\\n// How much damage it takes.\\ncomponent Health\\n{\\n"
                         "    int value;\\n}\\n\""));
    PURR_CHECK(has(move, "{\"range\":{\"start\":{\"line\":2,\"character\":0},\"end\":{\"line\":8,\"character\":0}},"
                         "\"newText\":\"\"}"));

    const char *system = request_at("file:///test.purr", "textDocument/codeAction", 9, 0,
                                    "\"range\":{\"start\":{\"line\":9,\"character\":0},\"end\":{\"line\":9,\"character\":0}}");
    PURR_CHECK(!has(system, "Move '"));

    start_with("{}");
    open_document("component Health\n{\n    int value;\n}\nscene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Health); }\n");
    const char *unable = request_at("file:///test.purr", "textDocument/codeAction", 1, 0,
                                    "\"range\":{\"start\":{\"line\":1,\"character\":0},\"end\":{\"line\":1,\"character\":0}}");
    PURR_CHECK(!has(unable, "Move '"));
}

#define USES_RADIUS                                                            \
    GAME_TYPES                                                                 \
    "system Grow(mut Body body)\n{\n    body.radius += 1;\n}\n"                  \
    "system Make()\n{\n    Spawn(Body { radius = 2 });\n}\n"

PURR_TEST(lsp_references)
{
    start();
    open_document(USES_RADIUS "extern void ShowCircle(float2 center, float reach, Color color);\n"
                  "view V(Body body)\n{\n    ShowCircle(body.position, body.rad$ius, Color.red);\n}\n");
    PURR_CHECK(count(request_with("textDocument/references", "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 4);
    PURR_CHECK(count(request_with("textDocument/references", "\"context\":{\"includeDeclaration\":false}"), "\"uri\"") == 3);

    open_document(GAME_TYPES "system Move(mut Body bo$dy)\n{\n    body.radius = body.radius * 2;\n}\n");
    const char *highlights = request("textDocument/documentHighlight");
    PURR_CHECK(count(highlights, "\"range\"") == 3);
    PURR_CHECK(count(highlights, "\"kind\":3") == 1);

    open_document("struct Range\n{\n    float l$o;\n    float hi;\n    float Width() { return hi - lo; }\n}\n");
    PURR_CHECK(count(request_with("textDocument/references", "\"context\":{\"includeDeclaration\":false}"), "\"uri\"") == 1);
}

PURR_TEST(lsp_rename)
{
    start();
#define SHOWN USES_RADIUS "extern void ShowCircle(float2 center, float reach, Color color);\n"
    static const char program[] = SHOWN "view V(Body body)\n{\n    ShowCircle(body.position, body.radius, Color.red);\n}\n";
    open_document(SHOWN "view V(Body body)\n{\n    ShowCircle(body.position, body.rad$ius, Color.red);\n}\n");
#undef SHOWN
    PURR_CHECK(has(request("textDocument/prepareRename"), "\"result\":{\"start\""));
    request_with("textDocument/rename", "\"newName\":\"size\"");
    check_repeat_at("file:///test.purr", "textDocument/rename", cursor_line, cursor_character, "\"newName\":\"size\"");
    const char *renamed = apply_reply(program, "file:///test.purr");
    PURR_CHECK(has(renamed, "float size = 10;"));
    PURR_CHECK(has(renamed, "body.size += 1;"));
    PURR_CHECK(has(renamed, "Body { size = 2 }"));
    PURR_CHECK(has(renamed, "body.position, body.size,"));
    PURR_CHECK(!has(renamed, "radius"));
    PURR_CHECK(has(request("textDocument/hover"), "float radius = 10"));
    PURR_CHECK(count(request_with("textDocument/references", "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 4);
    char copy[8192];
    snprintf(copy, sizeof copy, "%s", renamed);
    open_document(copy);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
}

// Main renames like anything else the game declares, though the program then has no entry point.
PURR_TEST(lsp_rename_main)
{
    start();
    open_document("scene Ma$in { }\nevent(EarlySpawned) Setup(with Main) { }\n");
    PURR_CHECK(has(request("textDocument/prepareRename"), "\"result\":{\"start\""));
    request_with("textDocument/rename", "\"newName\":\"Menu\"");
    PURR_CHECK(strcmp(apply_reply("scene Main { }\nevent(EarlySpawned) Setup(with Main) { }\n", "file:///test.purr"),
                      "scene Menu { }\nevent(EarlySpawned) Setup(with Menu) { }\n") == 0);
}

#define NAMESPACED                                                                                            \
    "component Health { int value; }\n"                                                                       \
    "scene Main { }\n"                                                                                        \
    "system Hurt(mut Game.Combat.Health health) { health.value -= 1; }\n"                                     \
    "event(EarlySpawned) Setup(with Main) { Spawn(Game.Combat.Health { value = 3 }); Spawn(Game.Combat.Health); }\n"

// A namespace renames one part at a time, wherever its path is written.
PURR_TEST(lsp_rename_namespace)
{
    start();
    open_document("namespace Game.Com$bat;\n" NAMESPACED);
    PURR_CHECK(has(request("textDocument/prepareRename"), "\"result\":{\"start\""));
    request_with("textDocument/rename", "\"newName\":\"Fight\"");
    const char *renamed = apply_reply("namespace Game.Combat;\n" NAMESPACED, "file:///test.purr");
    PURR_CHECK(strcmp(renamed, "namespace Game.Fight;\n"
                               "component Health { int value; }\n"
                               "scene Main { }\n"
                               "system Hurt(mut Game.Fight.Health health) { health.value -= 1; }\n"
                               "event(EarlySpawned) Setup(with Main) { Spawn(Game.Fight.Health { value = 3 }); "
                               "Spawn(Game.Fight.Health); }\n") == 0);
    char copy[8192];
    snprintf(copy, sizeof copy, "%s", renamed);
    open_document(copy);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    open_document("namespace Game.Combat;\n"
                  "component Health { int value; }\n"
                  "scene Main { }\n"
                  "system Hurt(mut Game.Combat.Health health) { health.value -= 1; }\n"
                  "event(EarlySpawned) Setup(with Main) { Spawn(Game.Combat.Health { value = 3 }); Spawn(Ga$me.Combat.Health); }\n");
    request_with("textDocument/rename", "\"newName\":\"Play\"");
    renamed = apply_reply("namespace Game.Combat;\n" NAMESPACED, "file:///test.purr");
    PURR_CHECK(count(renamed, "Play.Combat") == 4 && !has(renamed, "Game"));
}

// A namespace named as something the language has: its own and the language's are both offered after the '.', each
// says what it is, and a rename leaves the language's alone
#define SHARED                                             \
    "namespace Math\n"                                     \
    "{\n"                                                  \
    "    int Twice(int value) { return value * 2; }\n"     \
    "    namespace Fine { int Half(int x) { return x / 2; } }\n" \
    "}\n"                                                  \
    "namespace Session { int Length(int x) { return x; } }\n" \
    "scene Main { }\n"                                     \
    "singleton Seen { int n; }\n"

PURR_TEST(lsp_namespace_named_as_the_language)
{
    start();
    open_document(SHARED "system Look(mut Seen seen) { seen.n = Math.Twice(Math.Max(1, 2)) + Session.Length(3); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(hover_at(8, 45), "Twice(int value)") && has(hover_at(8, 56), "Max"));

    const char *reply = complete(SHARED "system Look(mut Seen seen) { seen.n = Math.$ }\n");
    PURR_CHECK(offers(reply, "Twice") && offers(reply, "Fine") && offers(reply, "Max") && offers(reply, "PI"));
    reply = complete(SHARED "system Look(mut Seen seen) { seen.n = Math.Fine.$ }\n");
    PURR_CHECK(offers(reply, "Half") && !offers(reply, "Twice") && !offers(reply, "Max"));
    reply = complete(SHARED "view Draw() { Session.$ }\n");
    PURR_CHECK(offers(reply, "Length") && offers(reply, "KickAll"));

    open_document("namespace Ma$th\n{\n    int Twice(int value) { return value * 2; }\n}\nscene Main { }\nsingleton Seen { int n; }\n"
                  "system Look(mut Seen seen) { seen.n = Math.Twice(Math.Max(1, 2)); }\n");
    request_with("textDocument/rename", "\"newName\":\"Sums\"");
    const char *renamed = apply_reply("namespace Math\n{\n    int Twice(int value) { return value * 2; }\n}\nscene Main { }\nsingleton Seen { int n; }\n"
                                      "system Look(mut Seen seen) { seen.n = Math.Twice(Math.Max(1, 2)); }\n", "file:///test.purr");
    PURR_CHECK(has(renamed, "namespace Sums\n") && has(renamed, "Sums.Twice(Math.Max(1, 2))"));
}

// `namespace Name { ... }`: a file's declarations in several namespaces.
#define BLOCKS                                                    \
    "namespace Combat\n"                                          \
    "{\n"                                                         \
    "    component Health { int value; }\n"                       \
    "\n"                                                          \
    "    namespace Rules\n"                                       \
    "    {\n"                                                     \
    "        int Cap(int value) { return Math.Min(value, 9); }\n" \
    "    }\n"                                                     \
    "}\n"                                                         \
    "\n"                                                          \
    "scene Main { }\n"

PURR_TEST(lsp_namespace_blocks)
{
    start();
    open_document(BLOCKS "system Hurt(mut Combat.Health health) { health.value = Combat.Rules.Cap(health.value); }\n"
                         "event(EarlySpawned) Setup(with Main) { Spawn(Combat.Health); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(hover_at(0, 12), "namespace Combat") && has(hover_at(0, 12), "`Health`"));
    PURR_CHECK(has(hover_at(4, 16), "namespace Combat.Rules") && has(hover_at(4, 16), "`Cap`"));

    const char *reply = complete("namespace Combat\n{\n    component Health { int value; }\n\n    $\n}\nscene Main { }\n");
    PURR_CHECK(offers(reply, "component") && offers(reply, "system") && offers(reply, "namespace block"));
    reply = complete("namespace Combat\n{\n    $\n}\nscene Main { }\n");
    PURR_CHECK(offers(reply, "component") && offers(reply, "system"));
    reply = complete(BLOCKS "$\n");
    PURR_CHECK(offers(reply, "component") && offers(reply, "system"));

    reply = complete("namespace Combat\n{\n    component Health { int value; }\n\n    system Hurt(mut $) { }\n}\n"
                     "namespace Items\n{\n    component Bag { int coins; }\n}\nscene Main { }\n");
    PURR_CHECK(offers(reply, "Health") && offers(reply, "Items.Bag") && !offers(reply, "Combat.Health"));
    reply = complete("namespace Combat\n{\n    component Health { int value; }\n}\n"
                     "namespace Items\n{\n    component Bag { int coins; }\n}\nscene Main { }\nsystem Hurt(mut $) { }\n");
    PURR_CHECK(offers(reply, "Combat.Health") && offers(reply, "Items.Bag") && !offers(reply, "Health"));
    reply = complete("namespace Game;\ncomponent Body { int mass; }\nnamespace Combat\n{\n    system Hurt(mut $) { }\n}\nscene Main { }\n");
    PURR_CHECK(offers(reply, "Body") && !offers(reply, "Game.Body"));

    open_document("namespace Combat\n{\n    component Health { int value; }\n}\nscene Main { }\n"
                  "system Hurt(mut Hea$lth health) { health.value -= 1; }\n");
    const char *fixes = actions_at(5);
    PURR_CHECK(has(fixes, "\"title\":\"Write 'Combat.Health'\"") && has(fixes, "\"title\":\"Add 'using Combat;'\""));

    static const char twice[] = "namespace Combat\n{\n    component Health { int value; }\n}\n"
                                "scene Main { }\n"
                                "namespace Combat\n{\n    system Hurt(mut Health health) { health.value -= 1; }\n}\n"
                                "system Heal(mut Combat.Health health) { health.value += 1; }\n"
                                "event(EarlySpawned) Setup(with Main) { Spawn(Combat.Health); }\n";
    open_document("namespace Com$bat\n{\n    component Health { int value; }\n}\n"
                  "scene Main { }\n"
                  "namespace Combat\n{\n    system Hurt(mut Health health) { health.value -= 1; }\n}\n"
                  "system Heal(mut Combat.Health health) { health.value += 1; }\n"
                  "event(EarlySpawned) Setup(with Main) { Spawn(Combat.Health); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    request_with("textDocument/rename", "\"newName\":\"Fight\"");
    const char *renamed = apply_reply(twice, "file:///test.purr");
    PURR_CHECK(count(renamed, "Fight") == 4 && !has(renamed, "Combat"));
    static const char inner[] = "namespace Game;\nnamespace Combat\n{\n    component Health { int value; }\n}\n"
                                "scene Main { }\nsystem Heal(mut Game.Combat.Health health) { health.value += 1; }\n";
    open_document("namespace Game;\nnamespace Combat\n{\n    component Health { int value; }\n}\n"
                  "scene Main { }\nsystem Heal(mut Game.Com$bat.Health health) { health.value += 1; }\n");
    request_with("textDocument/rename", "\"newName\":\"Fight\"");
    renamed = apply_reply(inner, "file:///test.purr");
    PURR_CHECK(has(renamed, "namespace Fight\n{") && has(renamed, "Game.Fight.Health") && !has(renamed, "Combat"));

    static const char messy[] = "namespace Combat {\ncomponent Health { int value; }\n\n"
                                "  namespace Rules\n{\nint Cap(int value)\n{\nreturn value;\n}\n}\n"
                                "system Hurt(mut Health health)\n{\nhealth.value -= 1;\n}\n}\nscene Main { }\n";
    static const char tidy[] = "namespace Combat\n{\n    component Health { int value; }\n\n"
                               "    namespace Rules\n    {\n        int Cap(int value)\n        {\n            return value;\n        }\n    }\n"
                               "    system Hurt(mut Health health)\n    {\n        health.value -= 1;\n    }\n}\nscene Main { }\n";
    format_reply(messy);
    PURR_CHECK(strcmp(apply_reply(messy, NULL), tidy) == 0);
    PURR_CHECK(has(format_reply(tidy), "\"result\":[]"));
    static const char ordered[] = "namespace Combat\n{\n    system First() { }\n\n    [After(First)]\n    system Second() { }\n}\nscene Main { }\n";
    PURR_CHECK(has(format_reply(ordered), "\"result\":[]"));

    open_document("namespace Combat\n{\n    component Health { int value; }\n\n    system Hurt(mut Health health\n\n"
                  "    system Heal(mut Health health) { health.value += 1; }\n}\n\nscene Main { }\nsystem Look(Combat.Hea$lth health) { }\n");
    PURR_CHECK(count(last_sent(), "\"severity\":1") == 1);
    PURR_CHECK(has(request("textDocument/hover"), "component Health"));

    open_document("namespace Game;\nnamespace Combat\n{\n    component Health\n    {\n        int value;\n    }\n}\n\n"
                  "scene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Combat.Health); }\n");
    const char *move = request_at("file:///test.purr", "textDocument/codeAction", 3, 0,
                                  "\"range\":{\"start\":{\"line\":3,\"character\":0},\"end\":{\"line\":3,\"character\":0}}");
    PURR_CHECK(has(move, "\"title\":\"Move 'Health' to Health.purr\""));
    PURR_CHECK(has(move, "\"newText\":\"namespace Game.Combat;\\n\\ncomponent Health\\n{\\n    int value;\\n}\\n\""));

    open_document("scene Main { }\nnamespace Combat\n{\n    component Health { int value; }\n");
    PURR_CHECK(has(last_sent(), "to close the namespace 'Combat'"));
    open_document("scene Main { }\nnamespace Combat\n{\n    using Physics;\n}\n");
    PURR_CHECK(has(last_sent(), "'using' must be at the top of the file"));
}

#define TYPE_ALIASES                                             \
    "using Types;\n"                                            \
    "namespace Types\n{\n"                                     \
    "    struct Score { int value; }\n"                         \
    "    using Points = Score;\n"                               \
    "    using Count = int;\n"                                  \
    "    using Scores = List<Points>;\n"                        \
    "    enum Mode { Ready, Done }\n"                           \
    "    using Phase = Mode;\n"                                 \
    "    component Health { int value; }\n"                     \
    "    using Life = Health;\n"                                \
    "}\nscene Main;\n"

PURR_TEST(lsp_type_aliases)
{
    start();
    static const char code[] = TYPE_ALIASES
        "Count Twice(Count count) { return count * 2; }\n"
        "Points Make() { return Points { value = 1 }; }\n"
        "Scores Collect(Points point) { return [point]; }\n"
        "system Heal(mut Life health) { health.value += 1; }\n"
        "event(EarlySpawned) Setup(with Main) { Spawn(Life); }\n"
        "Types.Points Qualified() { return Make(); }\n";
    open_document(code);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(hover_at(4, 13), "using Points = Score;"));
    PURR_CHECK(has(hover_at(13, 2), "using Count = int;") && has(hover_at(13, 2), "Another name for `int`"));
    const char *definition = request_at("file:///test.purr", "textDocument/definition", 14, 2, "");
    PURR_CHECK(has(definition, "\"line\":4,\"character\":10"));
    const char *refs = request_at("file:///test.purr", "textDocument/references", 4, 13,
                                 "\"context\":{\"includeDeclaration\":true}");
    PURR_CHECK(count(refs, "\"uri\"") == 6);
    request_at("file:///test.purr", "textDocument/rename", 4, 13, "\"newName\":\"Tally\"");
    const char *renamed = apply_reply(code, "file:///test.purr");
    PURR_CHECK(count(renamed, "Tally") == 6 && !has(renamed, "Points"));
    PURR_CHECK(has(renamed, "struct Score") && has(renamed, "using Tally = Score;") && has(renamed, "using Scores = List<Tally>;"));
    request_at("file:///test.purr", "textDocument/rename", 3, 13, "\"newName\":\"Result\"");
    renamed = apply_reply(code, "file:///test.purr");
    PURR_CHECK(has(renamed, "struct Result") && has(renamed, "using Points = Result;") && has(renamed, "Points Make()"));
    const char *symbols = request("textDocument/documentSymbol");
    PURR_CHECK(has(symbols, "\"name\":\"Points\",\"detail\":\"type alias\""));
    PURR_CHECK(has(request_with("workspace/symbol", "\"query\":\"Points\""), "\"name\":\"Points\""));

    const char *reply = complete(TYPE_ALIASES "Count Echo($) { return 1; }\n");
    PURR_CHECK(offers(reply, "Count") && offers(reply, "Points") && offers(reply, "Scores") && offers(reply, "Life"));
    reply = complete(TYPE_ALIASES "using More = $\n");
    PURR_CHECK(offers(reply, "int") && offers(reply, "List") && offers(reply, "Points") && offers(reply, "Life"));
    reply = complete(TYPE_ALIASES "using More = List<$\n");
    PURR_CHECK(offers(reply, "Count") && offers(reply, "Score"));
    reply = complete(TYPE_ALIASES "void Inspect(Scores scores) { var value = scores.$ }\n");
    PURR_CHECK(offers(reply, "count") && offers(reply, "Add"));
    reply = complete(TYPE_ALIASES "Phase Read() { return Phase.$ }\n");
    PURR_CHECK(offers(reply, "Ready") && offers(reply, "Done") && offers(reply, "Count()"));
    reply = complete(TYPE_ALIASES "void Inspect() { Types.$ }\n");
    PURR_CHECK(offers(reply, "Points") && offers(reply, "Count") && offers(reply, "Scores"));
    reply = complete("scene Main;\n$\n");
    PURR_CHECK(offers(reply, "using alias") && has(reply, "using ${1:Name} = ${2:Type};"));

    static const char messy[] = "namespace Types {\nusing Scores=Map<int,List<float>>;\n}\nscene Main;\n";
    static const char tidy[] = "namespace Types\n{\n    using Scores = Map<int, List<float>>;\n}\nscene Main;\n";
    format_reply(messy);
    PURR_CHECK(strcmp(apply_reply(messy, NULL), tidy) == 0);
    PURR_CHECK(has(format_reply(tidy), "\"result\":[]"));
    open_document("using Broken = ;\nusing Count = int;\nscene Main;\nCount Echo(Count value) { return value; }\n");
    PURR_CHECK(has(hover_at(1, 8), "using Count = int;"));
}

PURR_TEST(lsp_type_alias_source_spelling)
{
    start();
    static const char code[] = "using Real = double;\nusing Count = int;\nusing Other = Real;\nscene Main;\n"
        "Real Make(Count input) { return Real(input) + Real.PI; }\n";
    open_document(code);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 0, 8,
                               "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 5);
    request_at("file:///test.purr", "textDocument/rename", 0, 8, "\"newName\":\"Scalar\"");
    const char *renamed = apply_reply(code, "file:///test.purr");
    PURR_CHECK(count(renamed, "Scalar") == 5 && !has(renamed, "Real"));
    PURR_CHECK(has(renamed, "using Scalar = double;") && has(renamed, "Scalar(input) + Scalar.PI"));
    PURR_CHECK(has(hover_at(4, 47), "using Real = double;"));
}

PURR_TEST(lsp_type_alias_enum_backing)
{
    start();
    static const char code[] = "namespace Types { using ByteKind = byte; }\n"
        "enum Flags : Types.ByteKind { None, Ready }\nscene Main;\n";
    open_document("namespace Types { using ByteKind = byte; }\n"
                  "enum Flags : Types.Byte$Kind { None, Ready }\nscene Main;\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "using ByteKind = byte;"));
    PURR_CHECK(has(request("textDocument/definition"), "\"line\":0,\"character\":24"));
    PURR_CHECK(count(request_with("textDocument/references", "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 2);
    request_with("textDocument/rename", "\"newName\":\"Bits\"");
    const char *renamed = apply_reply(code, "file:///test.purr");
    PURR_CHECK(has(renamed, "using Bits = byte;") && has(renamed, "enum Flags : Types.Bits"));
    open_document("enum Plain : by$te { None, Ready }\nscene Main;\n");
    PURR_CHECK(has(request("textDocument/hover"), "one byte"));
}

PURR_TEST(lsp_type_alias_qualified_constructors_and_world)
{
    start();
    static const char code[] = "using Names;\nnamespace Names\n{\n"
        "    using Number = float;\n    using Cells = Grid2<int>;\n    using Dice = Random;\n"
        "    component Body { int value; }\n    using Part = Body;\n}\nscene Main;\n"
        "Names.Number MakeNumber() { return Names.Number(1); }\n"
        "Dice MakeDice() { return Dice(7); }\n"
        "Names.Dice MakeQualifiedDice() { return Names.Dice(7); }\n"
        "local singleton Data { Names.Cells cells = Names.Cells(2, 2); }\n"
        "event(EarlySpawned) Setup(mut World world, with Main) { var entity = Spawn(Names.Part); "
        "var part = world.Get<Names.Part>(entity); world.Set<Names.Part>(entity, part); }\n";
    open_document(code);
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 3, 12,
                               "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 3);
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 4, 12,
                               "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 3);
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 5, 12,
                               "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 5);
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 7, 12,
                               "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 4);
    request_at("file:///test.purr", "textDocument/rename", 7, 12, "\"newName\":\"Bit\"");
    const char *renamed = apply_reply(code, "file:///test.purr");
    PURR_CHECK(count(renamed, "Bit") == 4 && !has(renamed, "Part"));
    PURR_CHECK(has(renamed, "Spawn(Names.Bit)") && has(renamed, "world.Get<Names.Bit>") && has(renamed, "world.Set<Names.Bit>"));
    PURR_CHECK(has(renamed, "component Body") && has(renamed, "using Bit = Body;"));
}

PURR_TEST(lsp_type_alias_enum_attributes)
{
    start();
    static const char code[] = "using Scheduling;\nnamespace Scheduling\n{\n"
        "    enum Stages { Early, Late }\n    using Phase = Stages;\n}\nscene Main;\n"
        "[Stage(Phase.Early)]\nview First() { }\n"
        "[Before(Scheduling.Phase.Late), After(Phase.Early)]\nview Middle() { }\n"
        "[Stage(Phase.Late)]\nview Last() { }\n"
        "[Channel(Phase.Early)]\ncommand(int value) Change(PlayerID sender) { }\n";
    open_document(code);
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));
    PURR_CHECK(has(hover_at(7, 9), "using Phase = Stages;"));
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 4, 12,
                               "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 6);
    request_at("file:///test.purr", "textDocument/rename", 4, 12, "\"newName\":\"Step\"");
    const char *renamed = apply_reply(code, "file:///test.purr");
    PURR_CHECK(count(renamed, "Step") == 6 && !has(renamed, "Phase"));
    PURR_CHECK(has(renamed, "Before(Scheduling.Step.Late)") && has(renamed, "Channel(Step.Early)"));
    request_at("file:///test.purr", "textDocument/rename", 3, 21, "\"newName\":\"Initial\"");
    renamed = apply_reply(code, "file:///test.purr");
    PURR_CHECK(count(renamed, "Initial") == 4 && has(renamed, "using Phase = Stages;"));
}

PURR_TEST(lsp_rename_refusals)
{
    start();
    open_document(USES_RADIUS "extern void ShowCircle(float2 center, float radius, Color color);\n"
                              "view V(Body body)\n{\n    ShowCircle(body.position, body.rad$ius, Color.red);\n}\n");
    PURR_CHECK(has(request_with("textDocument/rename", "\"newName\":\"position\""), "'position' is already declared"));
    PURR_CHECK(has(request_with("textDocument/rename", "\"newName\":\"return\""), "keyword"));
    PURR_CHECK(has(request_with("textDocument/rename", "\"newName\":\"float3\""), "built into the language"));
    PURR_CHECK(has(request_with("textDocument/rename", "\"newName\":\"2fast\""), "start with a letter"));
    const char *const errors[] = {"\"newName\":\"position\"", "\"newName\":\"return\"", "\"newName\":\"float3\"", "\"newName\":\"2fast\""};
    for (size_t i = 0; i < sizeof errors / sizeof errors[0]; i++) {
        check_repeat_at("file:///test.purr", "textDocument/rename", cursor_line, cursor_character, errors[i]);
    }
    PURR_CHECK(has(request("textDocument/hover"), "float radius = 10"));
    PURR_CHECK(count(request_with("textDocument/references", "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 4);

    open_document(USES_RADIUS "view V(Body body)\n{\n    Debug.Lo$g($$\"{body.position} {body.radius}\");\n}\n");
    PURR_CHECK(has(request("textDocument/prepareRename"), "Built-in names can't be renamed"));

    open_document(GAME_TYPES "system Mo$ve(mut Body body)\n{\n    body.radius = ;\n}\n");
    PURR_CHECK(has(request("textDocument/prepareRename"), "Fix the syntax errors first"));
}

#define BUILT_IN_METHODS                                                                                    \
    "singleton Field { Grid2<int> cells = Grid2(8, 8); List<int> items; string name; }\n"                   \
    "singleton Camera { float2 center; }\ncomponent Body { float x; }\nscene Main { }\n"

// Built-in methods are what they're called on's: a list's Clear isn't an entity's Destroy.
// The names of a list method's block are locals, and the loop it becomes has others, which no source names
PURR_TEST(lsp_list_blocks)
{
    start();
    open_document(BUILT_IN_METHODS "system S(mut Field field)\n{\n    int n = field.items.Count(one) { return o$ne > 2; };\n}\n");
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));
    PURR_CHECK(has(request("textDocument/hover"), "int one"));
    open_document(BUILT_IN_METHODS "system S(mut Field field)\n{\n    int n = field.items.FindInd$ex(one) { return one > 2; };\n}\n");
    PURR_CHECK(!has(request("textDocument/hover"), "purr_"));
}

PURR_TEST(lsp_built_in_methods)
{
    start();
    open_document(BUILT_IN_METHODS "system S(mut Field field)\n{\n    field.items.Cl$ear();\n}\n");
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));
    const char *clear = request("textDocument/hover");
    PURR_CHECK(has(clear, "List<int>.Clear()") && has(clear, "Removes every element.") && !has(clear, "Destroys"));
    open_document(BUILT_IN_METHODS "system S(mut Field field)\n{\n    var has = field.items.Conta$ins(3);\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "List<int>.Contains(int item) -> bool"));
    open_document(BUILT_IN_METHODS "system S(mut Field field)\n{\n    field.cells.Cl$ear();\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "Grid2<int>.Clear()"));
    open_document(BUILT_IN_METHODS "system S(mut Body body)\n{\n    this.Sn$ap();\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "entity.Snap()"));
    open_document(BUILT_IN_METHODS "system S(mut Camera camera)\n{\n    camera.Sn$ap();\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "singleton.Snap()"));
    open_document(BUILT_IN_METHODS "system S(mut Body body)\n{\n    this.Dest$roy();\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "entity.Destroy()"));
    open_document(BUILT_IN_METHODS "system S(Field field)\n{\n    var n = field.name.len$gth;\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "How many characters the text has."));
    open_document("singleton Field { Grid2<int> cells = Gr$id2(8, 8); }\nscene Main { }\n");
    PURR_CHECK(has(request("textDocument/hover"), "Grid2<int>"));

    open_document(BUILT_IN_METHODS "system S(mut Field field)\n{\n    field.items.Insert($\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "List<int>.Insert(int index, int item)"));
    open_document(BUILT_IN_METHODS "system S(mut Field field)\n{\n    field.items.Add($\n}\n");
    const char *add = request("textDocument/signatureHelp");
    PURR_CHECK(has(add, "List<int>.Add(int item)") && !has(add, "components"));
    PURR_CHECK(offers(complete(BUILT_IN_METHODS "system S(mut Field field)\n{\n    field.items.$\n}\n"), "Resize"));
    open_document(BUILT_IN_METHODS "system S(mut Field field)\n{\n    field.items.Res$ize(4);\n}\n");
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));
    const char *resize = request("textDocument/hover");
    PURR_CHECK(has(resize, "List<int>.Resize(int count)") && has(resize, "New elements are zero"));
    open_document(BUILT_IN_METHODS "system S(mut Field field)\n{\n    field.items.Resize($\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "List<int>.Resize(int count)"));
    open_document(BUILT_IN_METHODS "system S(Field field)\n{\n    field.items.Resize(4);\n}\n");
    PURR_CHECK(has(last_sent(), "'field' is read-only") && has(last_sent(), "'List.Resize' is a mut method"));
    open_document(BUILT_IN_METHODS "system S(mut Body body)\n{\n    this.Add($\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "entity.Add(components...)"));
    open_document(BUILT_IN_METHODS "system S(Field field)\n{\n    var t = field.name.Substring(1, $\n}\n");
    const char *substring = request("textDocument/signatureHelp");
    PURR_CHECK(has(substring, "string.Substring(int start, int length) -> string") && has(substring, "\"activeSignature\":1"));
    open_document("scene Main { }\nview V()\n{\n    var t = \"cat\".ToUpper($\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "string.ToUpper()"));
    open_document(BUILT_IN_METHODS "system S(Field field)\n{\n    var order = field.name.CompareTo($\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "string.CompareTo(string other) -> int"));
    open_document(BUILT_IN_METHODS "system S(Field field)\n{\n    var order = field.name.Compare$To(\"b\");\n}\n");
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));
    PURR_CHECK(has(request("textDocument/hover"), "Upper case comes before lower case"));
    PURR_CHECK(offers(complete(BUILT_IN_METHODS "system S(Field field)\n{\n    var n = field.name.$\n}\n"), "CompareTo"));
    open_document("scene Main { }\nview V()\n{\n    Clipboard.Copy($\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "Clipboard.Copy(string text)"));
    open_document("singleton Field { Grid2<int> cells = Grid2(8, $ }\nscene Main { }\n");
    const char *grid = request("textDocument/signatureHelp");
    PURR_CHECK(has(grid, "Grid2(int width = 0, int height = 0)") && has(grid, "\"activeParameter\":1"));
    open_document("scene Main { }\nview V()\n{\n    Debug.Assert(true, $\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "Debug.Assert(bool condition, string message = \\\"\\\")"));

    static const char program[] = BUILT_IN_METHODS "system S(mut Field field, with Body)\n{\n    field.cells.Clear();\n"
                                  "    field.items.Clear();\n    field.cells.Clear();\n    this.Snap();\n}\n";
    open_document(program);
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 6, 17,
                                "\"context\":{\"includeDeclaration\":true}"),
                     "\"uri\"") == 2);
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 7, 17,
                                "\"context\":{\"includeDeclaration\":true}"),
                     "\"uri\"") == 1);
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 9, 10, ""), "entity.Snap()"));
}

// Inlay hints name the parameters literal arguments go to, except one-letter names.
PURR_TEST(lsp_inlay_hints_for_built_ins)
{
    start();
    open_document("local singleton Menu { float volume; }\nscene Main { }\n"
                  "view V(mut Menu menu)\n{\n    var noise = Math.Perlin(float2(1, 2), 3);\n"
                  "    menu.volume = Math.Clamp(0.5, 0, menu.volume) + noise;\n"
                  "    Debug.Assert(menu.volume > Math.Step(0.5, menu.volume), \"quiet\");\n    Session.Open(7777);\n"
                  "    var c = Color(1, 0.5, 0);\n}\n");
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));
    const char *hints = request_at("file:///test.purr", "textDocument/inlayHint", 0, 0,
                                   "\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":20,\"character\":0}}");
    PURR_CHECK(has(hints, "{\"position\":{\"line\":4,\"character\":42},\"label\":\"seed:\",\"kind\":2"));
    PURR_CHECK(!has(hints, "\"label\":\"point:\"") && !has(hints, "\"label\":\"condition:\""));
    PURR_CHECK(has(hints, "\"label\":\"edge:\"") && has(hints, "\"label\":\"message:\""));
    PURR_CHECK(has(hints, "\"label\":\"port:\""));
    PURR_CHECK(!has(hints, "\"label\":\"x:\"") && !has(hints, "\"label\":\"a:\"") && !has(hints, "\"label\":\"r:\""));
}

// Sample's omitted playback is a compiler default, not a written literal.
PURR_TEST(lsp_skinned_sample_hints_only_written_arguments)
{
    start();
    open_document("Pose AtTime(Animation current, float seconds) { return current.Sample(seconds); }\n"
                  "Pose AtZero(Animation current) { return current.Sample(0); }\n"
                  "Pose AtNamedZero(Animation current) { return current.Sample(seconds: 0); }\n"
                  "Pose AtReordered(Animation current) { return current.Sample(playback: Playback.Loop, seconds: 0); }\n"
                  "Pose AtDefault(Animation current) { return current.Sample(0, default); }\n"
                  "void Update(mut Pose pose, Animation current, float seconds)\n{\n"
                  "    pose.Sample(current, seconds);\n"
                  "    pose.Sample(current, 0);\n"
                  "    pose.Sample(seconds: 0, animation: current);\n"
                  "    pose.Sample(current, 0, default);\n}\nscene Main { }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hints = request_at("file:///test.purr", "textDocument/inlayHint", 0, 0,
                                   "\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":20,\"character\":0}}");
    PURR_CHECK(count(hints, "\"label\":\"seconds:\"") == 4);
    PURR_CHECK(count(hints, "\"label\":\"playback:\"") == 2);
    PURR_CHECK(has(hints, "{\"position\":{\"line\":1,\"character\":55},\"label\":\"seconds:\",\"kind\":2"));
    PURR_CHECK(has(hints, "{\"position\":{\"line\":4,\"character\":61},\"label\":\"playback:\",\"kind\":2"));
    PURR_CHECK(has(hints, "{\"position\":{\"line\":10,\"character\":28},\"label\":\"playback:\",\"kind\":2"));
    char *first = malloc(strlen(hints) + 1);
    strcpy(first, hints);
    PURR_CHECK(strcmp(first, request_at("file:///test.purr", "textDocument/inlayHint", 0, 0,
                                       "\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":20,\"character\":0}}")) == 0);
    free(first);
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 0, 65, ""), "Playback.Clamp"));
}

// A grid's cells[x, y] is cells[int2(x, y)] to the checker: x is still x.
PURR_TEST(lsp_grid_positions_keep_their_names)
{
    start();
    open_document("singleton Field { Grid2<int> cells; }\nscene Main { }\n"
                  "system S(mut Field field)\n{\n    var x$ = 1;\n    field.cells[x, 2] = x;\n}\n");
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));
    PURR_CHECK(count(request_with("textDocument/references", "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 3);
    request_with("textDocument/rename", "\"newName\":\"column\"");
    PURR_CHECK(has(apply_reply("singleton Field { Grid2<int> cells; }\nscene Main { }\n"
                               "system S(mut Field field)\n{\n    var x = 1;\n    field.cells[x, 2] = x;\n}\n",
                               "file:///test.purr"),
                   "field.cells[column, 2] = column;"));
}

// Go to definition on an enum's member, and hovers that had none or were stale.
PURR_TEST(lsp_enum_members_and_hovers)
{
    start();
    open_document("enum Page { Title, Options }\nsingleton Menu { Page page; }\nscene Main { }\n"
                  "system S(mut Menu menu) { menu.page = Page.Opt$ions; }\n");
    PURR_CHECK(has(request("textDocument/definition"), "\"range\":{\"start\":{\"line\":0,\"character\":19}"));
    open_document("scene Arena { Prediction prediction; }\nscene Main { }\n"
                  "event(EarlySpawned) Setup(with Main) { Scene.Load(Arena { prediction = Prediction.Roll$back }); }\n");
    PURR_CHECK(has(request("textDocument/definition"), "\"result\":null"));
    PURR_CHECK(has(request("textDocument/prepareRename"), "Members of the engine's enums can't be renamed."));

    open_document("local scene Main { }\nview Menu()\n{\n    Sess$ion.Leave();\n}\n");
    const char *session = request("textDocument/hover");
    PURR_CHECK(has(session, "Start, Open, Close, Kick, KickAll, Ban, Unban, Join, Connect, Leave, End, Watch and Unwatch") && !has(session, "Play"));
    open_document("[Native$Name(\"c_noise\")]\nextern float Noise(float x);\nscene Main { }\n");
    PURR_CHECK(has(request("textDocument/hover"), "The name of the C function for the extern function"));
    open_document("enum Voxel : by$te { Air, Stone }\nscene Main { }\n");
    PURR_CHECK(has(request("textDocument/hover"), "one byte, so members go from 0 to 255"));
    // byte reads as a keyword (11), like int
    PURR_CHECK(has(request("textDocument/semanticTokens/full"), "\"data\":[0,5,5,13,1,0,8,4,11,0,"));
}

// Renaming refuses every keyword, the lexer's and the parser's.
PURR_TEST(lsp_rename_keywords)
{
    start();
    open_document(GAME_TYPES "system Mo$ve(mut Body body)\n{\n    body.radius = 1;\n}\n");
    static const char *const keywords[] = {"while", "for", "foreach", "parallel", "continue", "this", "await", "null",
                                           "struct", "event", "const", "async", "fails", "in", "void"};
    for (size_t i = 0; i < sizeof keywords / sizeof keywords[0]; i++) {
        char extra[64];
        snprintf(extra, sizeof extra, "\"newName\":\"%s\"", keywords[i]);
        PURR_CHECK(has(request_with("textDocument/rename", extra), "keyword"));
    }
    PURR_CHECK(has(request_with("textDocument/rename", "\"newName\":\"string\""), "built into the language"));
    open_document(GAME_TYPES "system Move(mut Body body)\n{\n    var spe$ed = 1;\n    body.radius = speed;\n}\n");
    PURR_CHECK(has(request_with("textDocument/rename", "\"newName\":\"scene\""), "\"changes\""));
    PURR_CHECK(has(request_with("textDocument/rename", "\"newName\":\"while\""), "keyword"));
}

// The input's Sample and Sanitize are in the outline.
PURR_TEST(lsp_outline_of_input)
{
    start();
    open_document("local singleton Menu { bool open; }\ninput Keys\n{\n    bool fire;\n\n    Sample(Menu menu) { }\n"
                  "    Sanitize() { }\n}\nscene Main { }\n");
    const char *symbols = request("textDocument/documentSymbol");
    PURR_CHECK(has(symbols, "{\"name\":\"Sample\",\"detail\":\"Sample(Menu menu)\",\"kind\":6,\"range\":{\"start\":{\"line\":5,"
                            "\"character\":4},\"end\":{\"line\":5,\"character\":25}}"));
    PURR_CHECK(has(symbols, "\"name\":\"Sanitize\",\"detail\":\"Sanitize()\",\"kind\":6"));
}

// Highlights tell what an assignment changes from what it reads.
PURR_TEST(lsp_highlights_writes)
{
    start();
    open_document(GAME_TYPES "system Move(mut Body body)\n{\n    mut var n$ = 1;\n    n = 2;\n    n += body.radius;\n"
                  "    n++;\n    body.radius = n;\n}\n");
    const char *local = request("textDocument/documentHighlight");
    PURR_CHECK(count(local, "\"kind\":3") == 4);
    PURR_CHECK(count(local, "\"kind\":2") == 1);
    open_document(GAME_TYPES "system Move(mut Body body)\n{\n    body.rad$ius = 1;\n    var r = body.radius;\n}\n");
    const char *field = request("textDocument/documentHighlight");
    PURR_CHECK(count(field, "\"kind\":3") == 2 && count(field, "\"kind\":2") == 1);
}

PURR_TEST(lsp_signature_help)
{
    start();
    open_document(GAME_TYPES "view V(Body body)\n{\n    File.Copy($$\"{body.radius}.txt\", $\n}\n");
    const char *copy = request("textDocument/signatureHelp");
    PURR_CHECK(has(copy, "\"label\":\"File.Copy(string source, string destination, bool overwrite = false) fails IOError\""));
    PURR_CHECK(has(copy, "\"activeParameter\":1"));
    PURR_CHECK(has(copy, "\"parameters\":[{\"label\":[10,23]}"));

    open_document(GAME_TYPES "system S()\n{\n    var v = float3(float2(1, 2), $\n}\n");
    const char *vector = request("textDocument/signatureHelp");
    PURR_CHECK(has(vector, "float3(float2 xy, float z)"));
    PURR_CHECK(has(vector, "\"activeSignature\":0,\"activeParameter\":1"));

    open_document(GAME_TYPES "system S()\n{\n    Spawn(Body { position = float2(1, 2), radius = 3 }, $\n}\n");
    const char *spawn = request("textDocument/signatureHelp");
    PURR_CHECK(has(spawn, "Spawn(components...)"));
    PURR_CHECK(has(spawn, "\"activeParameter\":0"));

    open_document(GAME_TYPES "system S()\n{\n    $\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "\"result\":null"));
}

PURR_TEST(lsp_quaternion_euler_signature_help)
{
    start();
    static const struct {
        const char *arguments;
        bool vector;
        int parameter;
    } cases[] = {
        {"$float3(0.1, 0.2, 0.3)", true, 0},
        {"0.1, 0.2, $0.3", false, 2},
        {"z: $0.3, x: 0.1, y: 0.2", false, 2},
        {"z: 0.3, x: $0.1, y: 0.2", false, 0},
        {"z: 0.3, x: 0.1, y: $0.2", false, 1},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        char source[256];
        snprintf(source, sizeof source, "scene Main { }\nquaternion Rotation() { return quaternion.Euler(%s); }\n", cases[i].arguments);
        open_document(source);
        PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
        const char *reply = request("textDocument/signatureHelp");
        PURR_CHECK(has(reply, "quaternion.Euler(float3 radians)")
                   && has(reply, "quaternion.Euler(float x, float y, float z)") && has(reply, "in radians"));
        const json *result = json_get(json_parse(reply, strlen(reply)), "result");
        const json *signatures = json_get(result, "signatures");
        const int active = json_int(json_get(result, "activeSignature"), -1);
        PURR_REQUIRE(signatures && active >= 0 && active < signatures->count);
        const char *label = json_str(json_get(signatures->items[active], "label"));
        PURR_REQUIRE(label);
        PURR_CHECK(strcmp(label, cases[i].vector ? "quaternion.Euler(float3 radians) -> quaternion" : "quaternion.Euler(float x, float y, float z) -> quaternion") == 0);
        PURR_CHECK(json_int(json_get(result, "activeParameter"), -1) == cases[i].parameter);
        json_release();
    }
}

PURR_TEST(lsp_singleton_function_parameters)
{
    start();
    open_document("singleton Count { int value; }\n"
                  "void Add(mut Count count) { count.value += 1; }\n"
                  "scene Main { }\nsystem Tick(mut Count count) { Add($count); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    open_document("singleton Count { int value; }\n"
                  "void Add(mut Count count) { count.value += 1; }\n"
                  "scene Main { }\nsystem Tick(mut Count count)\n{\n    Add($\n}\n");
    const char *signature = request("textDocument/signatureHelp");
    PURR_CHECK(has(signature, "void Add(mut Count count)"));
    PURR_CHECK(has(signature, "\"activeParameter\":0"));

    open_document("singleton Count { int value; }\n"
                  "void Add(mut Count count) { count.value += 1; }\n"
                  "scene Main { }\nsystem Tick(Count count) { Add(count); }\n");
    PURR_CHECK(has(last_sent(), "'count' is read-only"));
    PURR_CHECK(!has(last_sent(), "can't take singletons"));
}

// A long signature keeps every parameter, even when the last is passed first by name; the short overload mustn't become active.
PURR_TEST(lsp_many_function_parameters)
{
    for (int named = 0; named < 2; named++) {
        start();
        jbuf source = {0};
        jb_put(&source, "int Many(");
        for (int i = 0; i < 40; i++) jb_printf(&source, "%sint value%d", i ? ", " : "", i);
        jb_put(&source, ") { return ");
        for (int i = 0; i < 40; i++) jb_printf(&source, "%svalue%d", i ? " + " : "", i);
        jb_put(&source, "; }\nint Many(int single) { return single; }\n"
                        "singleton State { int value; }\nscene Main { }\n"
                        "system Tick(mut State state) { state.value = Many(");
        if (named) jb_put(&source, "value39: 3$9, ");
        for (int i = 0; i < (named ? 39 : 40); i++) {
            if (i) jb_put(&source, ", ");
            if (named) jb_printf(&source, "value%d: ", i);
            if (!named && i == 39) jb_put(&source, "3$9");
            else jb_printf(&source, "%d", i);
        }
        jb_put(&source, "); }\n");
        open_document(source.data);
        PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
        const char *reply = request("textDocument/signatureHelp");
        const json *result = json_get(json_parse(reply, strlen(reply)), "result");
        const json *signatures = json_get(result, "signatures");
        const int active = json_int(json_get(result, "activeSignature"), -1);
        PURR_REQUIRE(signatures && active >= 0 && active < signatures->count);
        const json *signature = signatures->items[active];
        const json *params = json_get(signature, "parameters");
        PURR_REQUIRE(params && params->count == 40);
        PURR_CHECK(json_int(json_get(result, "activeParameter"), -1) == 39);
        const json *span = json_get(params->items[39], "label");
        const char *label = json_str(json_get(signature, "label"));
        PURR_REQUIRE(span && span->count == 2 && label);
        const int from = json_int(span->items[0], -1);
        const int to = json_int(span->items[1], -1);
        PURR_REQUIRE(from >= 0 && from <= to && to <= (int)strlen(label));
        PURR_CHECK(to - from == (int)strlen("int value39"));
        PURR_CHECK(strncmp(label + from, "int value39", strlen("int value39")) == 0);
        json_release();
        check_repeat_at("file:///test.purr", "textDocument/signatureHelp", cursor_line, cursor_character, "");
        const char *hints = request_with("textDocument/inlayHint",
                                         "\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":10,\"character\":0}}");
        if (named) {
            PURR_CHECK(has(hints, "\"result\":[]"));
        } else {
            PURR_CHECK(count(hints, "\"kind\":2") == 40 && has(hints, "\"label\":\"value39:\""));
        }
        check_repeat_at("file:///test.purr", "textDocument/inlayHint", cursor_line, cursor_character,
                        "\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":10,\"character\":0}}");
        PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 0, 5, ""), "int value39"));
        PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 0, 5,
                                    "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 2);
        jb_free(&source);
    }
}

static const char *format_reply(const char *text)
{
    open_document(text);
    return request_with("textDocument/formatting", "\"options\":{\"tabSize\":4,\"insertSpaces\":true}");
}

PURR_TEST(lsp_degree_literals_keep_source_spelling)
{
    start();
    static const char messy[] =
        "const float HALF_TURN=180deg;\nscene Main { }\nfloat Turn()\n{\nreturn -1_8_0deg+.5deg+1e2deg;\n}\n"
        "quaternion Facing()\n{\nreturn quaternion.Euler(0,HALF_TURN,0);\n}\n";
    static const char expected[] =
        "const float HALF_TURN = 180deg;\nscene Main { }\nfloat Turn()\n{\n    return -1_8_0deg + .5deg + 1e2deg;\n}\n"
        "quaternion Facing()\n{\n    return quaternion.Euler(0, HALF_TURN, 0);\n}\n";
    open_document(messy);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request_at("file:///test.purr", "textDocument/hover", 0, 15, "");
    PURR_CHECK(has(hover, "const float HALF_TURN = 180deg"));
    format_reply(messy);
    PURR_CHECK(strcmp(apply_reply(messy, NULL), expected) == 0);
    PURR_CHECK(has(format_reply(expected), "\"result\":[]"));
    open_document("scene Main { }\nquaternion Facing() { return quaternion.Euler(0, $180deg, 0); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *signature = request("textDocument/signatureHelp");
    PURR_CHECK(has(signature, "quaternion.Euler(float x, float y, float z)")
               && has(signature, "\"activeParameter\":1"));
}

PURR_TEST(lsp_format)
{
    start();
    static const char messy[] =
        "\n\ncomponent Body\n{\nfloat2 position;   // Where it is\n  float radius=10;\n}\n\n\n\n"
        "system Move( mut Body body,Time time )\n{\nif(body.radius>1)\nbody.radius-=1;\n"
        "  else if (body.radius <-5) { body.radius = -body.radius *2; }\n"
        "    var p = float2(1,-2)+body.position;\n"
        "var s=body.radius>1?-1:0;\n"
        "Spawn(Body{position=p},\nOwner);\n\n}\n"
        "/* a\n   block */\n"
        "system Main( ) { }";
    static const char expected[] =
        "component Body\n{\n    float2 position;   // Where it is\n    float radius = 10;\n}\n\n"
        "system Move(mut Body body, Time time)\n{\n    if (body.radius > 1)\n        body.radius -= 1;\n"
        "    else if (body.radius < -5) { body.radius = -body.radius * 2; }\n"
        "    var p = float2(1, -2) + body.position;\n"
        "    var s = body.radius > 1 ? -1 : 0;\n"
        "    Spawn(Body { position = p },\n        Owner);\n\n}\n"
        "/* a\n   block */\n"
        "system Main() { }\n";
    format_reply(messy);
    check_repeat_at("file:///test.purr", "textDocument/formatting", 0, 0,
                    "\"options\":{\"tabSize\":4,\"insertSpaces\":true}");
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 2, 11, ""), "component Body"));
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 2, 11,
                                "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 3);

    PURR_CHECK(has(format_reply(expected), "\"result\":[]"));

    static const char continued[] =
        "system Main()\n{\n    var x = 1\n    + 2;\n    Spawn(Owner,\n          Owner);\n}\n";
    format_reply(continued);
    PURR_CHECK(strcmp(apply_reply(continued, NULL),
                      "system Main()\n{\n    var x = 1\n        + 2;\n    Spawn(Owner,\n          Owner);\n}\n") == 0);
}

// Selection grows from the word at the cursor out to its declaration.
PURR_TEST(lsp_selection_ranges)
{
    start();
    open_document(GAME_TYPES "system Move(mut Body body)\n{\n    if (body.radius > 1)\n    {\n"
                  "        body.radius = Math.Max(body.ra$dius * 2, 1);\n    }\n}\n");
    const char *ranges = request_with("textDocument/selectionRange", "\"positions\":[{\"line\":26,\"character\":38}]");
    PURR_CHECK(has(ranges, "\"result\":[{\"range\":{\"start\":{\"line\":26,\"character\":36},\"end\":{\"line\":26,\"character\":42}},"
                           "\"parent\":{\"range\":{\"start\":{\"line\":26,\"character\":31},\"end\":{\"line\":26,\"character\":42}},"
                           "\"parent\":{\"range\":{\"start\":{\"line\":26,\"character\":31},\"end\":{\"line\":26,\"character\":46}},"
                           "\"parent\":{\"range\":{\"start\":{\"line\":26,\"character\":22},\"end\":{\"line\":26,\"character\":50}},"
                           "\"parent\":{\"range\":{\"start\":{\"line\":26,\"character\":8},\"end\":{\"line\":26,\"character\":51}},"
                           "\"parent\":{\"range\":{\"start\":{\"line\":25,\"character\":4},\"end\":{\"line\":27,\"character\":5}},"
                           "\"parent\":{\"range\":{\"start\":{\"line\":24,\"character\":4},\"end\":{\"line\":27,\"character\":5}},"
                           "\"parent\":{\"range\":{\"start\":{\"line\":23,\"character\":0},\"end\":{\"line\":28,\"character\":1}},"
                           "\"parent\":{\"range\":{\"start\":{\"line\":22,\"character\":0},\"end\":{\"line\":28,\"character\":1}}}}}}}}}}}]"));
    if (!has(ranges, "\"parent\":{\"range\":{\"start\":{\"line\":22,")) printf("%s\n", ranges);
    const char *two = request_with("textDocument/selectionRange", "\"positions\":[{\"line\":0,\"character\":0},{\"line\":30,\"character\":0}]");
    PURR_CHECK(count(two, "{\"range\":") == 3);
    check_repeat_at("file:///test.purr", "textDocument/selectionRange", cursor_line, cursor_character,
                    "\"positions\":[{\"line\":26,\"character\":38}]");
    PURR_CHECK(has(request("textDocument/hover"), "float radius"));
    PURR_CHECK(count(request_with("textDocument/references", "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 4);
}

// Formatting a range changes its lines only, as formatting everything would.
PURR_TEST(lsp_range_formatting)
{
    start();
    PURR_CHECK(has(last_sent(), "\"documentRangeFormattingProvider\":true"));
    static const char messy[] = "scene Main { }\nsystem S()\n{\nmut var n = 0;\nif (n > 0)\nn+=1;\nn+=2;\n}\n";
    open_document(messy);
    request_with("textDocument/rangeFormatting", "\"range\":{\"start\":{\"line\":5,\"character\":0},\"end\":"
                                                 "{\"line\":6,\"character\":0}},\"options\":{\"tabSize\":4,\"insertSpaces\":true}");
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, "scene Main { }\nsystem S()\n{\nmut var n = 0;\nif (n > 0)\n        n += 1;\nn+=2;\n}\n") == 0);
    if (strcmp(formatted, "scene Main { }\nsystem S()\n{\nmut var n = 0;\nif (n > 0)\n        n += 1;\nn+=2;\n}\n") != 0) {
        printf("--- got:\n%s---\n", formatted);
    }
}

// C#-style braces: a block that spans lines has its braces on lines of their own; one-line actions and literals stay.
PURR_TEST(lsp_format_braces)
{
    start();
    static const char js[] =
        "component Body {\n    float2 position;\n}\n"
        "input Keys {\n    bool fire;\n\n    Sample(Devices devices) {\n        fire = devices.keyboard.space.pressed; }\n}\n"
        "system Move(mut Body body) { // Every body\n"
        "    if (body.position.x > 1) {\n        body.position.x = 0;\n    } else {\n        body.position.x += 1;\n    }\n"
        "    if (body.position.y > 1) { return; } else {\n        body.position.y = 0;\n    }\n"
        "    if (body.position.y < 0) {return;}\n"
        "    var b = Spawn(Body { position = float2(1) });\n"
        "    Spawn(Body {\n        position = float2(2)\n    });\n"
        "}\n"
        "system Main() { }\n";
    static const char expected[] =
        "component Body\n{\n    float2 position;\n}\n"
        "input Keys\n{\n    bool fire;\n\n    Sample(Devices devices)\n    {\n        fire = devices.keyboard.space.pressed;\n    }\n}\n"
        "system Move(mut Body body)\n{ // Every body\n"
        "    if (body.position.x > 1)\n    {\n        body.position.x = 0;\n    }\n    else\n    {\n        body.position.x += 1;\n    }\n"
        "    if (body.position.y > 1) { return; }\n    else\n    {\n        body.position.y = 0;\n    }\n"
        "    if (body.position.y < 0) { return; }\n"
        "    var b = Spawn(Body { position = float2(1) });\n"
        "    Spawn(Body {\n        position = float2(2)\n    });\n"
        "}\n"
        "system Main() { }\n";
    format_reply(js);
    const char *formatted = apply_reply(js, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);

    char again[8192];
    snprintf(again, sizeof again, "%s", formatted);
    PURR_CHECK(has(format_reply(again), "\"result\":[]"));

    static const char crlf[] = "system Main() {\r\n    return;\r\n}\r\n";
    format_reply(crlf);
    PURR_CHECK(strcmp(apply_reply(crlf, NULL), "system Main()\r\n{\r\n    return;\r\n}\r\n") == 0);
}

// Formatting keeps every token, in order: only whitespace changes.
PURR_TEST(lsp_format_keeps_tokens)
{
    start();
    static const char program[] =
        GAME_TYPES
        "system Move(PlayerInput input, Time time, mut Body body)\n{\n"
        "      mut var speed=Math.Length(body.position.xy)*2;\n"
        "  if (input.fire.down&&speed<10) { body.position+=input.move*time.dt; }\n"
        "else body.radius=Math.Clamp(body.radius,1,-2) ;\n"
        "    var e=Spawn(Body{position=float2(1,2)});e.Destroy();\n}\n"
        "extern void ShowText(string text, float2 position, float size, Color color);\n"
        "view DrawBody(Body body, Arena arena)\n{\n"
        "ShowText(\"a  b   \\\"c\\\"\", body.position,12,Color(1,0.5,0));\n}\n";
    format_reply(program);
    char formatted[8192];
    snprintf(formatted, sizeof formatted, "%s", apply_reply(program, NULL));
    PURR_CHECK(strcmp(formatted, program) != 0);

    char a[8192];
    char b[8192];
    size_t na = 0;
    size_t nb = 0;
    for (const char *p = program; *p; p++) if (*p != ' ' && *p != '\n') a[na++] = *p;
    for (const char *p = formatted; *p; p++) if (*p != ' ' && *p != '\n') b[nb++] = *p;
    a[na] = b[nb] = '\0';
    PURR_CHECK(strcmp(a, b) == 0);
    PURR_CHECK(has(formatted, "\"a  b   \\\"c\\\"\""));

    open_document(formatted);
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));
    PURR_CHECK(has(format_reply(formatted), "\"result\":[]"));
}

// Types `program` out from its first `from` characters on, analysing and querying every prefix as an editor does.
static void type_out(const char *program, const size_t from)
{
    char text[8192];
    const size_t size = strlen(program);
    for (size_t n = from; n <= size && n < sizeof text; n++) {
        memcpy(text, program, n);
        text[n] = '\0';
        open_document(text);
        int line = 0;
        int character = 0;
        for (size_t i = 0; i < n; i++) {
            if (text[i] == '\n') {
                line++;
                character = 0;
            } else {
                character++;
            }
        }
        cursor_line = line;
        cursor_character = character;
        request("textDocument/completion");
        request("textDocument/hover");
        request("textDocument/semanticTokens/full");
        request("textDocument/signatureHelp");
        request("textDocument/documentHighlight");
        request("textDocument/typeDefinition");
        char positions[96];
        snprintf(positions, sizeof positions, "\"positions\":[{\"line\":%d,\"character\":%d}]", line, character);
        request_with("textDocument/selectionRange", positions);
        if (n % 16 == 0) {
            request("textDocument/documentSymbol");
            request_with("textDocument/references", "\"context\":{\"includeDeclaration\":true}");
            request_with("textDocument/rename", "\"newName\":\"renamed\"");
            request_with("textDocument/formatting", "\"options\":{\"tabSize\":4,\"insertSpaces\":true}");
            request_with("textDocument/rangeFormatting", "\"range\":{\"start\":{\"line\":3,\"character\":0},\"end\":"
                                                         "{\"line\":9,\"character\":0}},\"options\":{\"tabSize\":4}");
            request("textDocument/implementation");
            request("textDocument/prepareCallHierarchy");
            request("textDocument/foldingRange");
            char range[160];
            snprintf(range, sizeof range, "\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":%d,\"character\":0}}",
                     line + 1);
            request_with("textDocument/codeAction", range);
            request_with("textDocument/inlayHint", range);
        }
    }
}

// Typing a program from scratch: nothing may crash, whatever state it's in.
PURR_TEST(lsp_every_prefix_is_safe)
{
    static const char program[] =
        GAME_TYPES
        "struct Range\n{\n    float lo;\n    float hi = 1;\n\n    float Width() { return hi - lo; }\n"
        "    mut void Scale(float by) { lo *= by; hi *= by; }\n}\n"
        "float Grow(mut Range range, float by)\n{\n    range.Scale(by);\n    return range.Width();\n}\n"
        "[NativeName(\"c_noise\")]\nextern float Noise(float x, mut Range range);\n"
        "input Controls\n{\n    float2 aim;\n\n    Sample(Devices devices)\n    {\n"
        "        var keys = devices.keyboard;\n        if (keys.w.pressed) aim.y += 1;\n    }\n}\n"
        "system Move(Controls controls, Devices devices, Time time, mut Body body, without Arena)\n{\n"
        "    if (devices.gamepad.buttonSouth.down) body.radius += 1;\n"
        "    mut var speed = Math.Length(body.position.xy) * 2;\n"
        "    if (controls.aim.x > 0 && speed < 10) { body.position += controls.aim * time.dt; }\n"
        "    else body.radius = Math.Clamp(body.radius, 1, 2);\n"
        "    var e = Spawn(Body { position = float2(1, 2) });\n    e.Send(Hit { damage = 2 });\n    e.Destroy();\n}\n"
        "event Hit\n{\n    int damage = 1;\n}\n"
        "event(Hit hit) TakeHit(mut Body body)\n{\n    body.radius -= hit.damage;\n}\n"
        "view DrawBody(Body body, Arena arena)\n{\n"
        "    Debug.Log(\"hi \\\"there\\\"\");\n"
        "    Debug.Log($$\"{body.position} {body.radius} {arena.halfSize} {Color(1, 0.5, 0)}\");\n}\n"
        "enum ParseError { Empty }\n"
        "int Parse(string t) fails ParseError\n{\n    if (t == \"\") fail ParseError.Empty;\n    return 1;\n}\n"
        "int? Find(int x)\n{\n    if (x > 0) return x;\n    return null;\n}\n"
        "int Twice(string t) fails ParseError\n{\n    var n = try Parse(t);\n"
        "    if (Parse(t) is int m && m > 0) return m;\n    return (Find(n) ?? 0) + Parse(t)!;\n}\n"
        "singleton Field { Grid2<int> cells = Grid2(8, 8); List<int> items; }\n"
        "system Fill(mut Field field)\n{\n    foreach (var i in field.items) field.items.Add(i);\n"
        "    parallel (var at in field.cells) field.cells[at] = 1;\n"
        "    field.cells[1, 2] = field.items.IndexOf($$\"{3}\".length);\n    field.cells.Clear();\n}\n"
        "component Aim { Entity target; }\n"
        "system Track(Aim aim, mut World world)\n{\n    if (!world.Has<Body>(aim.target)) return;\n"
        "    mut var b = world.Get<Body>(aim.target);\n    b.radius = b.radius < 2 ? 2 : 1;\n"
        "    world.Set<Body>(aim.target, b);\n}\n";
    start();
    type_out(program, 0);
    PURR_CHECK(has(last_sent(), "\"result\""));
}

// ---------------------------------------------------------------------------
// A game of several files, found through the manifest purr_add_game writes

static char game_dir[512];

static void game_path(char *out, const size_t size, const char *name)
{
    snprintf(out, size, "%s/%s", game_dir, name);
}

static void write_file(const char *name, const char *text)
{
    char path[640];
    game_path(path, sizeof path, name);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fputs(text, f);
    fclose(f);
}

static void open_uri(const char *uri, const char *text)
{
    jbuf b = {0};
    jb_put(&b, "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didOpen\",\"params\":{\"textDocument\":{\"uri\":");
    jb_string(&b, uri);
    jb_put(&b, ",\"languageId\":\"purr\",\"version\":1,\"text\":");
    jb_string(&b, text);
    jb_put(&b, "}}}");
    clear_sent();
    handle(b.data);
    jb_free(&b);
}

static void close_uri(const char *uri)
{
    jbuf b = {0};
    jb_put(&b, "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didClose\",\"params\":{\"textDocument\":{\"uri\":");
    jb_string(&b, uri);
    jb_put(&b, "}}}");
    clear_sent();
    handle(b.data);
    jb_free(&b);
}

static const char *request_at(const char *uri, const char *method, const int line, const int character,
                              const char *extra)
{
    char message[2048];
    snprintf(message, sizeof message,
             "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"%s\",\"params\":{\"textDocument\":{\"uri\":\"%s\"},"
             "\"position\":{\"line\":%d,\"character\":%d}%s%s}}",
             method, uri, line, character, extra[0] ? "," : "", extra);
    clear_sent();
    handle(message);
    return last_sent();
}

// Sets game_dir to the folder these tests make their games in, with forward slashes: the one the build names, made
// here, so that a run leaves the directory it was started in as it was; or the working directory when it names none.
static bool find_game_dir(void)
{
    char buffer[512] = "";
#ifdef PURRLS_TESTS_WORK_DIR
    snprintf(buffer, sizeof buffer, "%s", PURRLS_TESTS_WORK_DIR);
    if (!folder_make(buffer)) return false;
#elif defined(_WIN32)
    if (!_getcwd(buffer, sizeof buffer)) return false;
#else
    if (!getcwd(buffer, sizeof buffer)) return false;
#endif
    for (char *p = buffer; *p; p++) {
        if (*p == '\\') *p = '/';
    }
    snprintf(game_dir, sizeof game_dir, "%s", buffer);
    return true;
}

// game_dir as an editor writes it in a URI, after file:///: with no leading slash and a space as %20, as the
// server's own URIs have it, for a test that finds them in what it sent (a checkout under "PurrNet Org")
static const char *uri_dir(void)
{
    static char encoded[1600];
    size_t n = 0;
    for (const char *c = game_dir[0] == '/' ? game_dir + 1 : game_dir; *c && n + 4 < sizeof encoded; c++) {
        if (*c == ' ') {
            memcpy(encoded + n, "%20", 3);
            n += 3;
        } else encoded[n++] = *c;
    }
    encoded[n] = '\0';
    return encoded;
}

PURR_TEST(lsp_game_of_several_files)
{
    if (!find_game_dir()) return;

    static const char physics[] = "namespace Physics;\n"
                                  "component Body { float2 position; }\n"
                                  "system Gravity(mut Body body) { body.position.y -= 1; }\n";
    static const char main_file[] = "using Physics;\n"
                                    "event(EarlySpawned) Setup(with Main) { Spawn(Body); }\n"
                                    "[After(Physics.Gravity)]\n"
                                    "system Move(mut Body body) { body.position.x += 1; }\n"
                                    "scene Main { }\n";
    write_file("lsp_game_physics.purr", physics);
    write_file("lsp_game_main.purr", main_file);
    char a[640], b[640], manifest[640], manifest_text[1400], uri_a[700], uri_b[700];
    game_path(a, sizeof a, "lsp_game_physics.purr");
    game_path(b, sizeof b, "lsp_game_main.purr");
    game_path(manifest, sizeof manifest, "lsp_game_manifest.txt");
    snprintf(manifest_text, sizeof manifest_text, "other\t%s/elsewhere.purr\ngame\t%s\ngame\t%s\n", game_dir, a, b);
    write_file("lsp_game_manifest.txt", manifest_text);
    snprintf(uri_a, sizeof uri_a, "file:///%s/lsp_game_physics.purr", uri_dir());
    snprintf(uri_b, sizeof uri_b, "file:///%s/lsp_game_main.purr", uri_dir());

    start();
    server.manifest = manifest;
    open_uri(uri_b, main_file);
    PURR_CHECK(sent_count == 2);
    PURR_CHECK(count(sent[0], uri_b) == 1 && count(sent[1], uri_a) == 1);
    PURR_CHECK(has(sent[0], "\"diagnostics\":[]") && has(sent[1], "\"diagnostics\":[]"));

    PURR_CHECK(has(request_at(uri_b, "textDocument/definition", 1, 45, ""), uri_a));
    PURR_CHECK(count(request_at(uri_b, "textDocument/references", 1, 45, "\"context\":{\"includeDeclaration\":true}"),
                     uri_a) >= 2);
    PURR_CHECK(has(last_sent(), uri_b));

    PURR_CHECK(has(request_at(uri_b, "textDocument/hover", 3, 8, ""), "Runs 2nd of 2 systems each tick, after `Physics.Gravity`"));

    const char *rename = request_at(uri_b, "textDocument/rename", 2, 17, "\"newName\":\"Fall\"");
    PURR_CHECK(has(rename, uri_a) && has(rename, uri_b));
    PURR_CHECK(count(rename, "\"newText\":\"Fall\"") == 2);

    rename = request_at(uri_b, "textDocument/rename", 0, 8, "\"newName\":\"World\"");
    PURR_CHECK(has(rename, uri_a) && has(rename, uri_b));
    PURR_CHECK(count(rename, "\"newText\":\"World\"") == 3);
    PURR_CHECK(has(request_at(uri_b, "textDocument/rename", 0, 8, "\"newName\":\"Main\""), "'Main' is already declared"));

    open_uri(uri_b, "using Physics;\nevent(EarlySpawned) Setup(with Main) { Spawn(Physics.); }\nscene Main { }\n");
    const char *completion = request_at(uri_b, "textDocument/completion", 1, 48, "");
    PURR_CHECK(offers(completion, "Body"));
    PURR_CHECK(!offers(completion, "Gravity"));

    open_uri(uri_b, main_file);
    open_uri(uri_a, "namespace Physics;\ncomponent Shape { float2 position; }\n");
    PURR_CHECK(sent_count == 2);
    PURR_CHECK(has(sent[1], uri_a) && has(sent[1], "\"diagnostics\":[]"));
    PURR_CHECK(has(sent[0], uri_b) && has(sent[0], "unknown component or singleton 'Body'"));

    remove(a);
    remove(b);
    remove(manifest);
    clear_sent();
    lsp_free(&server);
}

// What an engine's editor authored (.purrbake) is the rows it stands for: the game's code finds them, and what's wrong
// in the file is said in it, the numbers of the files behind it as they were
PURR_TEST(lsp_authored_content)
{
    if (!find_game_dir()) return;

    static const char bake[] = "{ \"purrbake\": 1, \"animators\": {\n"
                               "  \"clips\": [{ \"name\": \"C_idle\", \"length\": 2 }],\n"
                               "  \"uses\": [] } }\n";
    static const char rows[] = "namespace Animator;\ndata Clip { float length; float rate; int frames; int tracks; }\n";
    static const char main_file[] = "event(EarlySpawned) Setup(with Main) { Spawn(Waits { clip = Animator.Clip.C_idle }); }\n"
                                    "component Waits { Animator.Clip clip; float seconds; }\n"
                                    "system Wait(mut Waits waits) { waits.seconds += waits.clip.length; }\n"
                                    "scene Main { }\n";
    write_file("lsp_authored.purrbake", bake);
    write_file("lsp_authored_rows.purr", rows);
    write_file("lsp_authored_main.purr", main_file);
    char a[640], b[640], c[640], manifest[640], manifest_text[2000], uri_bake[700], uri_main[700];
    game_path(a, sizeof a, "lsp_authored.purrbake");
    game_path(b, sizeof b, "lsp_authored_rows.purr");
    game_path(c, sizeof c, "lsp_authored_main.purr");
    game_path(manifest, sizeof manifest, "lsp_authored_manifest.txt");
    snprintf(manifest_text, sizeof manifest_text, "game\t%s\ngame\t%s\ngame\t%s\n", a, b, c);
    write_file("lsp_authored_manifest.txt", manifest_text);
    snprintf(uri_bake, sizeof uri_bake, "file:///%s/lsp_authored.purrbake", uri_dir());
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_authored_main.purr", uri_dir());

    start();
    server.manifest = manifest;
    open_uri(uri_main, main_file);
    PURR_CHECK(sent_count == 3);
    for (int i = 0; i < sent_count; i++) PURR_CHECK(has(sent[i], "\"diagnostics\":[]"));

    open_uri(uri_bake, "{ \"purrbake\": 1, \"animators\": {\n"
                       "  \"clips\": [{ \"name\": \"C_idle\", \"lenght\": 2 }] } }\n");
    const char *of_bake = NULL, *of_main = NULL;
    for (int i = 0; i < sent_count; i++) {
        if (has(sent[i], uri_bake)) of_bake = sent[i];
        if (has(sent[i], uri_main)) of_main = sent[i];
    }
    PURR_CHECK(of_bake && has(of_bake, "a clip has no 'lenght'") && has(of_bake, "\"start\":{\"line\":1,"));
    PURR_CHECK(of_main && has(of_main, "C_idle"));

    remove(a);
    remove(b);
    remove(c);
    remove(manifest);
    clear_sent();
    lsp_free(&server);
}

static void make_folder(const char *name)
{
    char path[640];
    game_path(path, sizeof path, name);
#ifdef _WIN32
    _mkdir(path);
#else
    mkdir(path, 0777);
#endif
}

static void remove_folder(const char *name)
{
    char path[640];
    game_path(path, sizeof path, name);
#ifdef _WIN32
    _rmdir(path);
#else
    rmdir(path);
#endif
}

static void remove_game_file(const char *name)
{
    char path[640];
    game_path(path, sizeof path, name);
    remove(path);
}

// A game listed as a folder: every .purr file in it and its subfolders, even one the editor hasn't saved yet.
PURR_TEST(lsp_game_folder)
{
    if (!find_game_dir()) return;
    make_folder("lsp_folder");
    make_folder("lsp_folder/sub");
    static const char physics[] = "namespace Physics;\n"
                                  "component Body { float2 position; }\n"
                                  "system Gravity(mut Body body) { body.position.y -= 1; }\n";
    static const char main_file[] = "using Physics;\n"
                                    "event(EarlySpawned) Setup(with Main) { Spawn(Body); }\n"
                                    "system Move(mut Body body) { body.position.x += 1; }\n"
                                    "scene Main { }\n";
    write_file("lsp_folder/sub/physics.purr", physics);
    write_file("lsp_folder/main.purr", main_file);
    write_file("lsp_folder/notes.txt", "not Purr");
    char manifest[640], manifest_text[1400], uri_main[700], uri_new[700], uri_physics[700];
    game_path(manifest, sizeof manifest, "lsp_folder_manifest.txt");
    snprintf(manifest_text, sizeof manifest_text, "other\t%s/elsewhere.purr\ngame\t%s/lsp_folder/\n", game_dir,
             game_dir);
    write_file("lsp_folder_manifest.txt", manifest_text);
    const char *dir = uri_dir();
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_folder/main.purr", dir);
    snprintf(uri_new, sizeof uri_new, "file:///%s/lsp_folder/new.purr", dir);
    snprintf(uri_physics, sizeof uri_physics, "file:///%s/lsp_folder/sub/physics.purr", dir);

    start();
    server.manifest = manifest;
    open_uri(uri_main, main_file);
    PURR_CHECK(sent_count == 2);
    PURR_CHECK(has(sent[0], uri_main) && has(sent[0], "\"diagnostics\":[]"));
    PURR_CHECK(has(sent[1], uri_physics) && has(sent[1], "\"diagnostics\":[]"));
    PURR_CHECK(has(request_at(uri_main, "textDocument/hover", 2, 8, ""), "Runs 1st of 2 systems each tick."));

    open_uri(uri_new, "using Physics;\nsystem Fall(mut Body body) { body.position.y -= 2; }\n");
    PURR_CHECK(sent_count == 3);
    for (int i = 0; i < sent_count; i++) PURR_CHECK(has(sent[i], "\"diagnostics\":[]"));
    PURR_CHECK(has(request_at(uri_new, "textDocument/hover", 1, 8, ""), "Runs 2nd of 3 systems each tick."));

    remove_game_file("lsp_folder/sub/physics.purr");
    remove_game_file("lsp_folder/main.purr");
    remove_game_file("lsp_folder/notes.txt");
    remove_folder("lsp_folder/sub");
    remove_folder("lsp_folder");
    remove(manifest);
    clear_sent();
    lsp_free(&server);
}

// Starts the server with `folder` open in the editor, as a URI.
static void start_in(const char *folder)
{
    clear_sent();
    lsp_free(&server);
    lsp_init(&server, capture, NULL);
    char message[1024];
    snprintf(message, sizeof message,
             "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":"
             "{\"rootUri\":\"%s\",\"workspaceFolders\":[{\"uri\":\"%s\",\"name\":\"game\"}]}}",
             folder, folder);
    handle(message);
}

// `with scene Arena` names the scene as a type does: renaming it renames it there, and it has the scene's hover.
PURR_TEST(lsp_scene_filter_names_its_scene)
{
    start();
    open_document("scene Main { }\nscene $Arena { int round; }\ncomponent Spin { float speed; }\n"
                  "system Spinning(mut Spin spin, with scene Arena) { spin.speed += 1; }\n");
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));
    const char *renamed = request_with("textDocument/rename", "\"newName\":\"Level\"");
    PURR_CHECK(has(renamed, "{\"range\":{\"start\":{\"line\":1,\"character\":6},\"end\":{\"line\":1,\"character\":11}},\"newText\":\"Level\"}"));
    PURR_CHECK(has(renamed, "{\"range\":{\"start\":{\"line\":3,\"character\":42},\"end\":{\"line\":3,\"character\":47}},\"newText\":\"Level\"}"));
    open_document("scene Main { }\nscene Arena { int round; }\ncomponent Spin { float speed; }\n"
                  "system Spinning(mut Spin spin, with scene $Arena) { spin.speed += 1; }\n");
    PURR_CHECK(has(request("textDocument/hover"), "Arena"));
    lsp_free(&server);
}

// A game in a Unity project's Assets (purr unity --assets): renames reach PurrEntity lists and prefab instance type changes; a field's only in that component's values.
// The game's own components (dev.purrnet.cheetah.generated's): a rename gives their objects the new name's script GUID, and a field's their key and a prefab instance's change of it, not another component's.
PURR_TEST(lsp_rename_reaches_unity_assets)
{
    if (!find_game_dir()) return;
    make_folder("lsp_unity");
    make_folder("lsp_unity/ProjectSettings");
    make_folder("lsp_unity/Assets");
    make_folder("lsp_unity/Assets/Purr");
    write_file("lsp_unity/ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.0f1\n");
    static const char game[] = "component Health { int hp; int armor; Hold hold; List<Hold> holds; int Value; }\n"
                               "component Part { int hp; }\n"
                               "scene Main { }\n"
                               "struct Hold { int mass; }\n";
    write_file("lsp_unity/Assets/Purr/game.purr", game);
    write_file("lsp_unity/Assets/Thing.prefab",
               "%YAML 1.1\n"
               "--- !u!114 &1\n"
               "MonoBehaviour:\n"
               "  m_Script: {fileID: 11500000, guid: 4f7d2c1e9a8b4b6c8d3e2f1a0b9c8d7e, type: 3}\n"
               "  components:\n"
               "  - type: Health\n"            // line 5
               "    values: hp = 10, armor = 1\n" // line 6
               "  - type: Part\n"
               "    values: hp = 3\n"
               "--- !u!1001 &2\n"
               "PrefabInstance:\n"
               "  m_Modification:\n"
               "    m_Modifications:\n"
               "    - target: {fileID: 1, guid: 0123456789abcdef0123456789abcdef, type: 3}\n"
               "      propertyPath: components.Array.data[0].type\n"
               "      value: Health\n"); // line 15
    write_file("lsp_unity/Assets/Other.prefab", "--- !u!1 &1\nGameObject:\n  m_Name: Health\n  type: Health\n");
    write_file("lsp_unity/Assets/Own.prefab",
               "--- !u!114 &50\n"
               "MonoBehaviour:\n"
               "  m_Script: {fileID: 11500000, guid: 4f5bffc63689d0199fb1cc9a8d2eb5f6, type: 3}\n" // line 2: Health's
               "  m_EditorClassIdentifier: PurrNet.Cheetah.Game::PurrNet.Cheetah.Authoring.Health\n"
               "  hp: 10\n" // line 4
               "  armor: 1\n"
               "  hold:\n"
               "    mass: 4\n" // line 7: a struct's field
               "  holds:\n"
               "  - mass: 1\n" // line 9: ...in a list's element
               "  - mass: 2\n"
               "  Value_: 3\n" // line 11: Value, a member's name, has _ after
               "--- !u!114 &51\n"
               "MonoBehaviour:\n"
               "  m_Script: {fileID: 11500000, guid: 006be507cef48741d94d066befb84722, type: 3}\n" // Part's
               "  hp: 3\n");
    write_file("lsp_unity/Assets/Own.prefab.meta", "fileFormatVersion: 2\nguid: 11112222333344445555666677778888\n");
    write_file("lsp_unity/Assets/Holder.prefab",
               "--- !u!1001 &7\n"
               "PrefabInstance:\n"
               "  m_Modification:\n"
               "    m_Modifications:\n"
               "    - target: {fileID: 50, guid: 11112222333344445555666677778888, type: 3}\n"
               "      propertyPath: hp\n" // line 5: its Health's
               "      value: 4\n"
               "    - target: {fileID: 51, guid: 11112222333344445555666677778888, type: 3}\n"
               "      propertyPath: hp\n" // its Part's
               "      value: 5\n"
               "    - target: {fileID: 50, guid: 11112222333344445555666677778888, type: 3}\n"
               "      propertyPath: holds.Array.data[1].mass\n" // line 11: a struct's field, in a list's element
               "      value: 7\n"
               "  m_SourcePrefab: {fileID: 100100000, guid: 11112222333344445555666677778888, type: 3}\n");
    write_file("lsp_unity/Assets/Holder.prefab.meta", "fileFormatVersion: 2\nguid: 99992222333344445555666677778888\n");
    char root[700], uri[700];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_unity/Assets/Purr", dir);
    snprintf(uri, sizeof uri, "file:///%s/lsp_unity/Assets/Purr/game.purr", dir);
    start_in(root);
    open_uri(uri, game);
    const char *renamed = request_at(uri, "textDocument/rename", 0, 12, "\"newName\":\"Vitality\"");
    PURR_CHECK(has(renamed, "Thing.prefab"));
    PURR_CHECK(has(renamed, "{\"range\":{\"start\":{\"line\":5,\"character\":10},\"end\":{\"line\":5,\"character\":16}},\"newText\":\"Vitality\"}"));
    PURR_CHECK(has(renamed, "{\"range\":{\"start\":{\"line\":15,\"character\":13},\"end\":{\"line\":15,\"character\":19}},\"newText\":\"Vitality\"}"));
    PURR_CHECK(!has(renamed, "Other.prefab"));
    PURR_CHECK(has(renamed, "{\"range\":{\"start\":{\"line\":2,\"character\":37},\"end\":{\"line\":2,\"character\":69}},\"newText\":\"94a5a079541e405f15263974325b13c7\"}"));
    PURR_CHECK(has(renamed, "{\"range\":{\"start\":{\"line\":3,\"character\":75},\"end\":{\"line\":3,\"character\":81}},\"newText\":\"Vitality\"}"));
    PURR_CHECK(!has(renamed, "\"line\":8,"));
    const char *field = request_at(uri, "textDocument/rename", 0, 23, "\"newName\":\"health\"");
    PURR_CHECK(has(field, "{\"range\":{\"start\":{\"line\":6,\"character\":12},\"end\":{\"line\":6,\"character\":14}},\"newText\":\"health\"}"));
    PURR_CHECK(has(field, "{\"range\":{\"start\":{\"line\":4,\"character\":2},\"end\":{\"line\":4,\"character\":4}},\"newText\":\"health\"}"));
    PURR_CHECK(has(field, "{\"range\":{\"start\":{\"line\":5,\"character\":20},\"end\":{\"line\":5,\"character\":22}},\"newText\":\"health\"}"));
    PURR_CHECK(has(field, "Holder.prefab"));
    PURR_CHECK(!has(field, "\"line\":8,") && !has(field, "\"line\":9,"));
    // A struct's field, wherever a component holds the struct: its keys, and an instance's change of one
    const char *mass = request_at(uri, "textDocument/rename", 3, 18, "\"newName\":\"weight\"");
    PURR_CHECK(has(mass, "{\"range\":{\"start\":{\"line\":7,\"character\":4},\"end\":{\"line\":7,\"character\":8}},\"newText\":\"weight\"}"));
    PURR_CHECK(has(mass, "{\"range\":{\"start\":{\"line\":9,\"character\":4},\"end\":{\"line\":9,\"character\":8}},\"newText\":\"weight\"}"));
    PURR_CHECK(has(mass, "{\"range\":{\"start\":{\"line\":10,\"character\":4},\"end\":{\"line\":10,\"character\":8}},\"newText\":\"weight\"}"));
    PURR_CHECK(has(mass, "{\"range\":{\"start\":{\"line\":11,\"character\":40},\"end\":{\"line\":11,\"character\":44}},\"newText\":\"weight\"}"));
    // A field named as the class's members are: its key with _ after, renamed to one without
    const int value_at = (int)(strstr(game, "int Value") + 4 - game);
    const char *count = request_at(uri, "textDocument/rename", 0, value_at, "\"newName\":\"count\"");
    PURR_CHECK(has(count, "{\"range\":{\"start\":{\"line\":11,\"character\":2},\"end\":{\"line\":11,\"character\":8}},\"newText\":\"count\"}"));
    remove_game_file("lsp_unity/Assets/Purr/game.purr");
    remove_game_file("lsp_unity/Assets/Thing.prefab");
    remove_game_file("lsp_unity/Assets/Other.prefab");
    remove_game_file("lsp_unity/Assets/Own.prefab");
    remove_game_file("lsp_unity/Assets/Own.prefab.meta");
    remove_game_file("lsp_unity/Assets/Holder.prefab");
    remove_game_file("lsp_unity/Assets/Holder.prefab.meta");
    remove_game_file("lsp_unity/ProjectSettings/ProjectVersion.txt");
    remove_folder("lsp_unity/Assets/Purr");
    remove_folder("lsp_unity/Assets");
    remove_folder("lsp_unity/ProjectSettings");
    remove_folder("lsp_unity");
    clear_sent();
    lsp_free(&server);
}

// The edit a rename makes of the `nth` (from 0) `needle` in `text`, at `offset` into it for `length` bytes, to `to`,
// as the WorkspaceEdit writes it
static const char *cs_edit(const char *text, const char *needle, const int nth, const int offset, const int length, const char *to)
{
    static char written[8][256];
    static int next;
    const char *at = text;
    for (int i = 0; at && i <= nth; i++) at = strstr(i ? at + 1 : at, needle);
    if (!at) return "(not in the text)";
    at += offset;
    int line = 0, column = 0;
    for (const char *p = text; p < at; p++) {
        if (*p == '\n') line++, column = 0;
        else column++;
    }
    char *out = written[next++ % 8];
    snprintf(out, 256, "{\"range\":{\"start\":{\"line\":%d,\"character\":%d},\"end\":{\"line\":%d,\"character\":%d}},\"newText\":\"%s\"}",
             line, column, line, column + length, to);
    return out;
}

// Whether `renamed` has `edit`, saying so where it hasn't
static bool has_edit(const char *renamed, const char *edit)
{
    if (has(renamed, edit)) return true;
    printf("    no %s in %s\n", edit, renamed);
    return false;
}

// A game in a Unity project's Assets: a rename of a type, a field, an enum's member reaches the project's C#, which
// uses the C# purr unity wrote of them (Packages/dev.purrnet.cheetah.generated, by the schema purr kept of it in
// Library/Purr/package): scripts in Assets, an embedded package and a local one, never dev.purrnet.cheetah.generated itself. References are found conservatively: a member of
// the game's type where what it's a member of is the type (a field, a variable, a parameter, a lambda's, a generic
// call's, `new` and its initializer, foreach), a type where the usings make it the game's; not another type's member
// of that name, nor text in strings and comments, nor a type of the project's own of that name. Where the schema isn't
// on this machine, or is of other C# than the project has now, nothing is renamed: the scripts would be left out.
PURR_TEST(lsp_rename_reaches_unity_scripts)
{
    if (!find_game_dir()) return;
    make_folder("lsp_unity_cs");
    make_folder("lsp_unity_cs/ProjectSettings");
    make_folder("lsp_unity_cs/Assets");
    make_folder("lsp_unity_cs/Assets/Purr");
    make_folder("lsp_unity_cs/Assets/Scripts");
    make_folder("lsp_unity_cs/Assets/Samples~");
    make_folder("lsp_unity_cs/Packages");
    make_folder("lsp_unity_cs/Packages/dev.purrnet.cheetah.generated");
    make_folder("lsp_unity_cs/Packages/dev.purrnet.cheetah.generated/Components");
    make_folder("lsp_unity_cs/Packages/com.studio.tools");
    make_folder("lsp_unity_cs/LocalPackage");
    make_folder("lsp_unity_cs/Library");
    make_folder("lsp_unity_cs/Library/Purr");
    make_folder("lsp_unity_cs/" UNITY_RECORDS_FOLDER);
    write_file("lsp_unity_cs/ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.6.0f1\n");
    static const char game[] = "component Health { int hp; int armor; Trail trail; int Value; local int heard; }\n"
                               "component Shield { int hp; }\n"
                               "struct Trail { float length; }\n"
                               "singleton Extras { int score; }\n"
                               "event Hit { int damage; }\n"
                               "command(string text) Say(PlayerID sender) { }\n"
                               "enum Mode { Calm, Angry }\n"
                               "namespace Combat { component Blade { float sharpness; } }\n"
                               "component Comet { List<Trail> tail; Trail[2] ends; Map<int, Trail> seen; Mode mode; List<Mode> modes; }\n";
    write_file("lsp_unity_cs/Assets/Purr/game.purr", game);
    // As purr unity writes it: the types' names and fields, and what each field is (`shape`)
    static const char schema[] =
               "{\"abi\": 2, \"typesHash\": \"00112233445566FF\", \"types\": [\n"
               "{\"name\": \"Trail\", \"kind\": \"struct\", \"local\": -1, \"fields\": [{\"name\": \"length\", \"type\": \"float\"}]},\n"
               "{\"name\": \"Health\", \"kind\": \"component\", \"local\": 6, \"fields\": [{\"name\": \"hp\", \"type\": \"int\"}, "
               "{\"name\": \"armor\", \"type\": \"int\"}, {\"name\": \"trail\", \"type\": \"Trail\", \"shape\": 0}, {\"name\": \"Value\", \"type\": \"int\"}]},\n"
               "{\"name\": \"Shield\", \"kind\": \"component\", \"local\": -1, \"fields\": [{\"name\": \"hp\", \"type\": \"int\"}]},\n"
               "{\"name\": \"Combat.Blade\", \"kind\": \"component\", \"local\": -1, \"fields\": [{\"name\": \"sharpness\", \"type\": \"float\"}]},\n"
               "{\"name\": \"Extras\", \"kind\": \"singleton\", \"local\": -1, \"fields\": [{\"name\": \"score\", \"type\": \"int\"}]},\n"
               "{\"name\": \"Hit\", \"kind\": \"event\", \"local\": -1, \"fields\": [{\"name\": \"damage\", \"type\": \"int\"}]},\n"
               "{\"name\": \"Health local\", \"kind\": \"local\", \"local\": -1, \"fields\": [{\"name\": \"heard\", \"type\": \"int\"}]},\n"
               "{\"name\": \"Say\", \"kind\": \"command\", \"local\": -1, \"fields\": [{\"name\": \"text\", \"type\": \"string\"}]},\n"
               "{\"name\": \"Comet\", \"kind\": \"component\", \"local\": -1, \"fields\": [{\"name\": \"tail\", \"shape\": 1}, "
               "{\"name\": \"ends\", \"shape\": 2}, {\"name\": \"seen\", \"shape\": 4}, {\"name\": \"mode\", \"shape\": 5}, {\"name\": \"modes\", \"shape\": 6}]}\n"
               "], \"shapes\": [{\"kind\": \"struct\", \"ref\": 0}, {\"kind\": \"list\", \"item\": 0}, {\"kind\": \"array\", \"count\": 2, \"item\": 0}, "
               "{\"kind\": \"int\", \"dim\": 1}, {\"kind\": \"map\", \"item\": 3, \"value\": 0}, {\"kind\": \"enum\", \"ref\": 0}, "
               "{\"kind\": \"list\", \"item\": 5}], \"enums\": [{\"name\": \"Mode\", \"members\": [\"Calm\", \"Angry\"], \"values\": [0, 1]}]}\n";
    write_file("lsp_unity_cs/" UNITY_SCHEMA_FILE, schema);
    static const char types[] = "namespace PurrNet.Cheetah.Game\n{\n    public static class PurrGameSchema\n    {\n"
                                "        public static string Hash => \"00112233445566FF\";\n    }\n}\n";
    write_file("lsp_unity_cs/Packages/dev.purrnet.cheetah.generated/PurrGame.cs", types);
    write_file("lsp_unity_cs/Packages/dev.purrnet.cheetah.generated/package.json", "{\"name\": \"dev.purrnet.cheetah.generated\"}\n");
    static const char generated[] = "namespace PurrNet.Cheetah.Authoring\n{\n    public sealed partial class Health : global::PurrNet.Cheetah.Unity.PurrComponent\n"
                                    "    {\n        public int hp;\n    }\n}\n";
    write_file("lsp_unity_cs/Packages/dev.purrnet.cheetah.generated/Components/Health.cs", generated);
    write_file("lsp_unity_cs/Packages/com.studio.tools/package.json", "{\"name\": \"com.studio.tools\"}\n");
    static const char tool[] = "using PurrNet.Cheetah.Authoring;\n\npublic static class Tool\n{\n    public static void Heal(Health health) { health.hp = 10; }\n}\n";
    write_file("lsp_unity_cs/Packages/com.studio.tools/Tool.cs", tool);
    write_file("lsp_unity_cs/Packages/manifest.json", "{\"dependencies\": {\"com.local.thing\": \"file:../LocalPackage\", "
                                                       "\"com.unity.modules.ui\": \"1.0.0\"}}\n");
    write_file("lsp_unity_cs/LocalPackage/package.json", "{\"name\": \"com.local.thing\"}\n");
    static const char local[] = "public class Thing\n{\n    PurrNet.Cheetah.Authoring.Health held;\n    void Hurt() { held.hp -= 1; }\n}\n";
    write_file("lsp_unity_cs/LocalPackage/Thing.cs", local);
    static const char player[] =
        "using UnityEngine;\n"
        "using PurrNet.Cheetah.Unity;\n"
        "using PurrNet.Cheetah.Authoring;\n"
        "using PurrNet.Cheetah.Authoring.Combat;\n"
        "using H = PurrNet.Cheetah.Authoring.Health;\n"
        "\n"
        "// Health.hp in a comment stays, as does /* hp */ and \"hp\" in a string\n"
        "/// <summary>Heals <see cref=\"Health.hp\"/>, and has a <see cref=\"PurrNet.Cheetah.Authoring.Combat.Blade\"/></summary>\n"
        "public class Player : MonoBehaviour\n"
        "{\n"
        "    public Health health;\n"
        "    public Shield shield;\n"
        "    public PurrRunner runner;\n"
        "    PurrNet.Cheetah.Game.Mode mode = PurrNet.Cheetah.Game.Mode.Calm;\n"
        "    GameState state;\n"
        "\n"
        "    Health Find() => health;\n"
        "\n"
        "    void Update()\n"
        "    {\n"
        "        health.hp += 1;\n"
        "        shield.hp += 1;\n"
        "        var h = GetComponent<Health>();\n"
        "        h.hp = 2;\n"
        "        h.trail.length = 3;\n"
        "        h.heard++;\n"
        "        var text = \"health.hp\";\n"
        "        Debug.Log($\"{health.hp} hp and {h.armor:F2} {text}\");\n"
        "        PurrNet.Cheetah.Authoring.Health full = health;\n"
        "        global::PurrNet.Cheetah.Authoring.Health g = full;\n"
        "        g.Value_ = 4;\n"
        "        PurrNet.Cheetah.Authoring.Trail streak = h.trail;\n"
        "        runner.Get<Extras>().score++;\n"
        "        runner.On<Hit>(hit => Debug.Log(hit.damage));\n"
        "        runner.Send(new Say { text = \"hi\" });\n"
        "        Blade blade = GetComponent<Blade>();\n"
        "        blade.sharpness = 1;\n"
        "        var other = new Other();\n"
        "        other.hp = 3;\n"
        "        H alias = health;\n"
        "        foreach (var each in GetComponents<Health>()) each.hp = 0;\n"
        "        switch (mode) { case PurrNet.Cheetah.Game.Mode.Angry: break; }\n"
        "        object thing = health;\n"
        "        ((Health)thing).armor = 1;\n"
        "        (thing as Health).armor = 2;\n"
        "        var cast = (Health)thing;\n"
        "        cast.hp = 5;\n"
        "        if (thing is Health found && found.hp > 0) found.hp = 6;\n"
        "        Find().hp = 7;\n"
        "        GameState.Instance.Current.hp = 8;\n"
        "        state.Pick().hp = 9;\n"
        "        PurrNet.Cheetah.Authoring.Combat.Blade qualified = blade;\n"
        "        var facts = GetComponent<PurrEntity>().Get<PurrNet.Cheetah.Game.Health>();\n"
        "        facts.hp = 11;\n"
        "        facts.heard = 12;\n"
        "        facts.Value = 13;\n"
        "        facts.trail.length = 14;\n"
        "        PurrNet.Cheetah.Game.Combat.Blade cutter = default;\n"
        "        cutter.sharpness = 15;\n"
        "        runner.On<PurrNet.Cheetah.Game.Hit>((struck, heard) => Debug.Log(struck.damage));\n"
        "        var comet = GetComponent<Comet>();\n"
        "        comet.tail[0].length = 16;\n"
        "        comet.ends[1].length = 17;\n"
        "        comet.seen[2].length = 18;\n"
        "        foreach (var bit in comet.tail) Debug.Log(bit.length);\n"
        "    }\n"
        "}\n"
        "\n"
        "public class Other { public int hp; public float length; }\n";
    write_file("lsp_unity_cs/Assets/Scripts/Player.cs", player);
    // The project's own Trail: a bare Trail could be it, so only PurrNet.Cheetah.Game.Trail is the game's
    static const char own[] = "namespace Mine\n{\n    public class Trail { public float length; }\n"
                              "    public class Use { Trail trail; void F() { trail.length = 1; } }\n}\n";
    write_file("lsp_unity_cs/Assets/Scripts/Own.cs", own);
    // A partial class of the project's in two files: one's fields, the other's methods
    static const char state[] = "using PurrNet.Cheetah.Authoring;\n\npublic partial class GameState\n{\n    public static GameState Instance;\n"
                                "    public Health Current;\n}\n";
    static const char state_more[] = "using PurrNet.Cheetah.Authoring;\n\npublic partial class GameState\n{\n    public Health Pick() => Current;\n"
                                     "    void Hit() { Current.hp -= 1; }\n}\n";
    write_file("lsp_unity_cs/Assets/Scripts/State.cs", state);
    write_file("lsp_unity_cs/Assets/Scripts/StateMore.cs", state_more);
    // A prefab of the namespaced component, as a component of its own and listed on a PurrEntity
    char blade_guid[65], fight_guid[65];
    sha256_hex("purr component Combat.Blade", strlen("purr component Combat.Blade"), blade_guid);
    sha256_hex("purr component Fight.Blade", strlen("purr component Fight.Blade"), fight_guid);
    blade_guid[32] = fight_guid[32] = '\0';
    char prefab[1024];
    snprintf(prefab, sizeof prefab,
             "%%YAML 1.1\n"
             "--- !u!114 &50\n"
             "MonoBehaviour:\n"
             "  m_Script: {fileID: 11500000, guid: %s, type: 3}\n" // line 3
             "  m_EditorClassIdentifier: PurrNet.Cheetah.Game::PurrNet.Cheetah.Authoring.Combat.Blade\n"
             "  sharpness: 2\n"
             "--- !u!114 &51\n"
             "MonoBehaviour:\n"
             "  m_Script: {fileID: 11500000, guid: 4f7d2c1e9a8b4b6c8d3e2f1a0b9c8d7e, type: 3}\n"
             "  components:\n"
             "  - type: Combat.Blade\n" // line 10
             "    values: sharpness = 1\n",
             blade_guid);
    write_file("lsp_unity_cs/Assets/Blade.prefab", prefab);
    write_file("lsp_unity_cs/Assets/Samples~/Left.cs", "using PurrNet.Cheetah.Authoring;\nclass Left { Health h; void F() { h.hp = 1; } }\n");

    char root[700], uri[700];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_unity_cs", dir);
    snprintf(uri, sizeof uri, "file:///%s/lsp_unity_cs/Assets/Purr/game.purr", dir);
    start_in(root);
    open_uri(uri, game);
    // Health.hp: its members wherever what it's of is a Health, not Shield's, Other's, a comment's or a string's
    const char *hp = request_at(uri, "textDocument/rename", 0, 23, "\"newName\":\"health\"");
    PURR_CHECK(has(hp, "Player.cs") && has(hp, "Tool.cs") && has(hp, "Thing.cs"));
    PURR_CHECK(has_edit(hp, cs_edit(player, "health.hp += 1", 0, 7, 2, "health")));
    PURR_CHECK(has_edit(hp, cs_edit(player, "h.hp = 2", 0, 2, 2, "health")));
    PURR_CHECK(has_edit(hp, cs_edit(player, "{health.hp}", 0, 8, 2, "health")));
    PURR_CHECK(has_edit(hp, cs_edit(player, "each.hp", 0, 5, 2, "health")));
    PURR_CHECK(has_edit(hp, cs_edit(tool, "health.hp", 0, 7, 2, "health")));
    PURR_CHECK(has_edit(hp, cs_edit(local, "held.hp", 0, 5, 2, "health")));
    PURR_CHECK(!has(hp, cs_edit(player, "shield.hp", 0, 7, 2, "health")));
    PURR_CHECK(!has(hp, cs_edit(player, "other.hp", 0, 6, 2, "health")));
    PURR_CHECK(!has(hp, cs_edit(player, "Health.hp in", 0, 7, 2, "health")));
    PURR_CHECK(!has(hp, cs_edit(player, "\"health.hp\"", 0, 8, 2, "health")));
    PURR_CHECK(!has(hp, "dev.purrnet.cheetah.generated") && !has(hp, "Left.cs"));
    // ...through a cast, a pattern's variable, a method's result, a static field and a field of a partial class's other
    // file, and a doc comment's cref
    PURR_CHECK(has_edit(hp, cs_edit(player, "cast.hp", 0, 5, 2, "health")));
    PURR_CHECK(has_edit(hp, cs_edit(player, "found.hp > 0", 0, 6, 2, "health")));
    PURR_CHECK(has_edit(hp, cs_edit(player, "found.hp = 6", 0, 6, 2, "health")));
    PURR_CHECK(has_edit(hp, cs_edit(player, "Find().hp", 0, 7, 2, "health")));
    PURR_CHECK(has_edit(hp, cs_edit(player, "Current.hp = 8", 0, 8, 2, "health")));
    PURR_CHECK(has_edit(hp, cs_edit(player, "Pick().hp", 0, 7, 2, "health")));
    PURR_CHECK(has_edit(hp, cs_edit(state_more, "Current.hp", 0, 8, 2, "health")));
    PURR_CHECK(has_edit(hp, cs_edit(player, "cref=\"Health.hp", 0, 13, 2, "health")));
    // ...and through the data struct (PurrNet.Cheetah.Game.Health), whose fields are Purr's names
    PURR_CHECK(has_edit(hp, cs_edit(player, "facts.hp", 0, 6, 2, "health")));
    const char *armor = request_at(uri, "textDocument/rename", 0, 31, "\"newName\":\"plating\"");
    PURR_CHECK(has_edit(armor, cs_edit(player, "((Health)thing).armor", 0, 16, 5, "plating")));
    PURR_CHECK(has_edit(armor, cs_edit(player, "(thing as Health).armor", 0, 18, 5, "plating")));
    PURR_CHECK(has_edit(armor, cs_edit(player, "h.armor:F2", 0, 2, 5, "plating")));
    // The type: wherever the usings make the name Health's, and qualified; the alias's uses are the alias's
    const char *type = request_at(uri, "textDocument/rename", 0, 12, "\"newName\":\"Vitality\"");
    PURR_CHECK(has_edit(type, cs_edit(player, "using H = PurrNet.Cheetah.Authoring.Health", 0, 36, 6, "Vitality")));
    PURR_CHECK(has_edit(type, cs_edit(player, "public Health health", 0, 7, 6, "Vitality")));
    PURR_CHECK(has_edit(type, cs_edit(player, "GetComponent<Health>", 0, 13, 6, "Vitality")));
    PURR_CHECK(has_edit(type, cs_edit(player, "PurrNet.Cheetah.Authoring.Health full", 0, 26, 6, "Vitality")));
    PURR_CHECK(has_edit(type, cs_edit(player, "global::PurrNet.Cheetah.Authoring.Health", 0, 34, 6, "Vitality")));
    PURR_CHECK(has_edit(type, cs_edit(player, "Get<PurrNet.Cheetah.Game.Health>", 0, 25, 6, "Vitality")));
    PURR_CHECK(has_edit(type, cs_edit(player, "GetComponents<Health>", 0, 14, 6, "Vitality")));
    PURR_CHECK(has_edit(type, cs_edit(tool, "Heal(Health", 0, 5, 6, "Vitality")));
    PURR_CHECK(!has(type, cs_edit(player, "health;", 0, 0, 6, "Vitality")));
    PURR_CHECK(!has(type, cs_edit(player, "H alias", 0, 0, 1, "Vitality")));
    PURR_CHECK(!has(type, "dev.purrnet.cheetah.generated"));
    PURR_CHECK(has_edit(type, cs_edit(player, "(Health)thing", 0, 1, 6, "Vitality")));
    PURR_CHECK(has_edit(type, cs_edit(player, "as Health", 0, 3, 6, "Vitality")));
    PURR_CHECK(has_edit(type, cs_edit(player, "is Health", 0, 3, 6, "Vitality")));
    PURR_CHECK(has_edit(type, cs_edit(player, "Health Find", 0, 0, 6, "Vitality")));
    PURR_CHECK(has_edit(type, cs_edit(player, "cref=\"Health", 0, 6, 6, "Vitality")));
    PURR_CHECK(has_edit(type, cs_edit(state, "Health Current", 0, 0, 6, "Vitality")));
    PURR_CHECK(has_edit(type, cs_edit(state_more, "Health Pick", 0, 0, 6, "Vitality")));
    // A local field, and a field whose C# name has _ after (Value, a member of the class): renamed to a plain one
    const char *heard = request_at(uri, "textDocument/rename", 0, (int)(strstr(game, "heard") - game), "\"newName\":\"times\"");
    PURR_CHECK(has_edit(heard, cs_edit(player, "h.heard", 0, 2, 5, "times")));
    PURR_CHECK(has_edit(heard, cs_edit(player, "facts.heard", 0, 6, 5, "times")));
    const char *value = request_at(uri, "textDocument/rename", 0, (int)(strstr(game, "Value") - game), "\"newName\":\"count\"");
    PURR_CHECK(has_edit(value, cs_edit(player, "g.Value_", 0, 2, 6, "count")));
    PURR_CHECK(has_edit(value, cs_edit(player, "facts.Value", 0, 6, 5, "count"))); // The data struct's is Purr's name
    // ...and a plain one renamed to a name that clashes: its C# name has _ after
    const char *shield = request_at(uri, "textDocument/rename", 1, 23, "\"newName\":\"Value\"");
    PURR_CHECK(has_edit(shield, cs_edit(player, "shield.hp", 0, 7, 2, "Value_")));
    PURR_CHECK(!has(shield, cs_edit(player, "health.hp += 1", 0, 7, 2, "Value_")));
    // A struct's field through a component's field; not the project's own Trail's, nor Other's
    const char *length = request_at(uri, "textDocument/rename", 2, 21, "\"newName\":\"size\"");
    PURR_CHECK(has_edit(length, cs_edit(player, "h.trail.length", 0, 8, 6, "size")));
    PURR_CHECK(has_edit(length, cs_edit(player, "facts.trail.length", 0, 12, 6, "size")));
    // ...and through what holds many of them
    PURR_CHECK(has_edit(length, cs_edit(player, "comet.tail[0].length", 0, 14, 6, "size")));
    PURR_CHECK(has_edit(length, cs_edit(player, "comet.ends[1].length", 0, 14, 6, "size")));
    PURR_CHECK(has_edit(length, cs_edit(player, "comet.seen[2].length", 0, 14, 6, "size")));
    PURR_CHECK(has_edit(length, cs_edit(player, "bit.length", 0, 4, 6, "size")));
    PURR_CHECK(!has(length, "Own.cs"));
    // The struct: qualified only, as the project has a Trail of its own
    const char *trail = request_at(uri, "textDocument/rename", 2, 7, "\"newName\":\"Streak\"");
    PURR_CHECK(has_edit(trail, cs_edit(player, "PurrNet.Cheetah.Authoring.Trail", 0, 26, 5, "Streak")));
    PURR_CHECK(!has(trail, "Own.cs"));
    // A singleton's field through a generic call, an event's in a lambda, a command's in an initializer
    const char *score = request_at(uri, "textDocument/rename", 3, 23, "\"newName\":\"points\"");
    PURR_CHECK(has_edit(score, cs_edit(player, ".score", 0, 1, 5, "points")));
    const char *damage = request_at(uri, "textDocument/rename", 4, 17, "\"newName\":\"amount\"");
    PURR_CHECK(has_edit(damage, cs_edit(player, "hit.damage", 0, 4, 6, "amount")));
    PURR_CHECK(has_edit(damage, cs_edit(player, "struck.damage", 0, 7, 6, "amount")));
    const char *text = request_at(uri, "textDocument/rename", 5, 16, "\"newName\":\"line\"");
    PURR_CHECK(has_edit(text, cs_edit(player, "text = \"hi\"", 0, 0, 4, "line")));
    PURR_CHECK(!has(text, cs_edit(player, "var text", 0, 4, 4, "line")) && !has(text, cs_edit(player, "{text}", 0, 1, 4, "line")));
    // An enum and its member
    const char *calm = request_at(uri, "textDocument/rename", 6, 12, "\"newName\":\"Still\"");
    PURR_CHECK(has_edit(calm, cs_edit(player, "Mode.Calm", 0, 5, 4, "Still")));
    const char *mode = request_at(uri, "textDocument/rename", 6, 6, "\"newName\":\"Mood\"");
    PURR_CHECK(has_edit(mode, cs_edit(player, "Mode mode", 0, 0, 4, "Mood")));
    PURR_CHECK(has_edit(mode, cs_edit(player, "Mode.Calm", 0, 0, 4, "Mood")));
    PURR_CHECK(has_edit(mode, cs_edit(player, "Mode.Angry", 0, 0, 4, "Mood")));
    // A namespaced component, and its field, by the namespace's using
    const char *blade = request_at(uri, "textDocument/rename", 7, 29, "\"newName\":\"Sword\"");
    PURR_CHECK(has_edit(blade, cs_edit(player, "Blade blade", 0, 0, 5, "Sword")));
    PURR_CHECK(has_edit(blade, cs_edit(player, "<Blade>", 0, 1, 5, "Sword")));
    const char *sharpness = request_at(uri, "textDocument/rename", 7, 44, "\"newName\":\"edge\"");
    PURR_CHECK(has_edit(sharpness, cs_edit(player, "blade.sharpness", 0, 6, 9, "edge")));
    PURR_CHECK(has_edit(sharpness, cs_edit(player, "cutter.sharpness", 0, 7, 9, "edge")));
    // The namespace: where a using, a qualified name or a cref names it; in the prefab, the component's new script GUID,
    // its class's name and its PurrEntity list's type
    const char *combat = request_at(uri, "textDocument/rename", 7, 12, "\"newName\":\"Fight\"");
    PURR_CHECK(has_edit(combat, cs_edit(player, "using PurrNet.Cheetah.Authoring.Combat", 0, 32, 6, "Fight")));
    PURR_CHECK(has_edit(combat, cs_edit(player, "PurrNet.Cheetah.Authoring.Combat.Blade qualified", 0, 26, 6, "Fight")));
    PURR_CHECK(has_edit(combat, cs_edit(player, "cref=\"PurrNet.Cheetah.Authoring.Combat", 0, 32, 6, "Fight")));
    PURR_CHECK(has_edit(combat, cs_edit(player, "PurrNet.Cheetah.Game.Combat.Blade cutter", 0, 21, 6, "Fight"))); // The data struct's
    PURR_CHECK(!has(combat, cs_edit(player, "Blade blade", 0, 0, 5, "Fight")));
    char guid_edit[256];
    snprintf(guid_edit, sizeof guid_edit, "{\"range\":{\"start\":{\"line\":3,\"character\":37},\"end\":{\"line\":3,\"character\":69}},\"newText\":\"%s\"}", fight_guid);
    PURR_CHECK(has_edit(combat, guid_edit));
    PURR_CHECK(has_edit(combat, "{\"range\":{\"start\":{\"line\":4,\"character\":75},\"end\":{\"line\":4,\"character\":87}},\"newText\":\"Fight.Blade\"}"));
    PURR_CHECK(has_edit(combat, "{\"range\":{\"start\":{\"line\":10,\"character\":10},\"end\":{\"line\":10,\"character\":22}},\"newText\":\"Fight.Blade\"}"));

    // The project's C# is another commit's than what purr last wrote here, then purr never built it here: no name of
    // it is known for sure, so neither the .purr files nor the prefabs change, and what to do is said
    static const char refusal[] = "\"error\":{\"code\":-32803,\"message\":\"Can't rename in the project's C# scripts yet: purr hasn't "
                                  "built this project here since its generated C# last changed. Open the project in Unity, wait for its "
                                  "build to finish, then rename again.\"}";
    write_file("lsp_unity_cs/Packages/dev.purrnet.cheetah.generated/PurrGame.cs",
               "namespace PurrNet.Cheetah.Game { public static class PurrGameSchema { public static string Hash => \"00112233445566EE\"; } }\n");
    const char *pulled = request_at(uri, "textDocument/rename", 0, 23, "\"newName\":\"health\"");
    PURR_CHECK(has(pulled, refusal) && !has(pulled, "changes"));
    write_file("lsp_unity_cs/Packages/dev.purrnet.cheetah.generated/PurrGame.cs", types);
    remove_game_file("lsp_unity_cs/" UNITY_SCHEMA_FILE);
    const char *cloned = request_at(uri, "textDocument/rename", 7, 12, "\"newName\":\"Fight\"");
    PURR_CHECK(has(cloned, refusal) && !has(cloned, "changes"));
    // A project an older purr builds, which kept that schema beside the C#
    write_file("lsp_unity_cs/Packages/dev.purrnet.cheetah.generated/schema.json", schema);
    const char *older = request_at(uri, "textDocument/rename", 0, 23, "\"newName\":\"health\"");
    PURR_CHECK(has_edit(older, cs_edit(player, "health.hp += 1", 0, 7, 2, "health")));
    // ...and one with no C# of purr's, whose scripts name nothing of the game
    remove_game_file("lsp_unity_cs/Packages/dev.purrnet.cheetah.generated/schema.json");
    remove_game_file("lsp_unity_cs/Packages/dev.purrnet.cheetah.generated/PurrGame.cs");
    const char *alone = request_at(uri, "textDocument/rename", 0, 23, "\"newName\":\"health\"");
    PURR_CHECK(has(alone, "game.purr") && !has(alone, "Player.cs") && !has(alone, "error"));

    static const char *const files[] = {"Assets/Purr/game.purr", "Assets/Scripts/Player.cs", "Assets/Scripts/Own.cs", "Assets/Samples~/Left.cs",
                                        "Assets/Scripts/State.cs", "Assets/Scripts/StateMore.cs", "Assets/Blade.prefab",
                                        "Packages/dev.purrnet.cheetah.generated/package.json",
                                        "Packages/dev.purrnet.cheetah.generated/Components/Health.cs", "Packages/com.studio.tools/package.json",
                                        "Packages/com.studio.tools/Tool.cs", "Packages/manifest.json", "LocalPackage/package.json",
                                        "LocalPackage/Thing.cs", "ProjectSettings/ProjectVersion.txt"};
    for (size_t i = 0; i < sizeof files / sizeof files[0]; i++) {
        char name[256];
        snprintf(name, sizeof name, "lsp_unity_cs/%s", files[i]);
        remove_game_file(name);
    }
    static const char *const folders[] = {"Assets/Purr", "Assets/Scripts", "Assets/Samples~", "Assets", "Packages/dev.purrnet.cheetah.generated/Components",
                                          "Packages/dev.purrnet.cheetah.generated", "Packages/com.studio.tools", "Packages", "LocalPackage", "ProjectSettings",
                                          UNITY_RECORDS_FOLDER, "Library/Purr", "Library", ""};
    for (size_t i = 0; i < sizeof folders / sizeof folders[0]; i++) {
        char name[256];
        snprintf(name, sizeof name, "lsp_unity_cs/%s", folders[i]);
        remove_folder(name);
    }
    clear_sent();
    lsp_free(&server);
}

// A Unity project open in the editor: its game is every .purr file in Assets (not in a folder Unity leaves out), with what purr unity wrote in Library/Purr.
PURR_TEST(lsp_unity_game_is_its_assets_with_what_purr_unity_wrote)
{
    if (!find_game_dir()) return;
    make_folder("lsp_unity_game");
    make_folder("lsp_unity_game/ProjectSettings");
    make_folder("lsp_unity_game/Assets");
    make_folder("lsp_unity_game/Assets/Purr");
    make_folder("lsp_unity_game/Assets/Rules");
    make_folder("lsp_unity_game/Assets/Samples~");
    make_folder("lsp_unity_game/Library");
    make_folder("lsp_unity_game/Library/Purr");
    make_folder("lsp_unity_game/Library/Purr/prefabs");
    make_folder("lsp_unity_game/Library/Purr/prefabs/Assets");
    make_folder("lsp_unity_game/Library/Purr/csharp");
    write_file("lsp_unity_game/ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.6.0f1\n");
    static const char game[] = "using UnityEngine.Prefabs;\n"
                               "scene Main { }\n"
                               "event(EarlySpawned) Begin(with Main) { Spawn(Roller); Spawn(Big); }\n"
                               "system Go(mut Speed speed) { speed.value += 1; }\n"
                               "system Count(mut Score score) { score.points += 1; }\n";
    // A prefab of 31 entities, a line each: its hover shows the first lines and its closing brace
    char big[4096];
    int written = snprintf(big, sizeof big, "namespace UnityEngine.Prefabs;\n\nprefab Big\n{\n    Speed { value = 0 };\n");
    for (int i = 1; i <= 30; i++) written += snprintf(big + written, sizeof big - (size_t)written, "    entity C%d { Speed { value = %d }; }\n", i, i);
    snprintf(big + written, sizeof big - (size_t)written, "}\n");
    write_file("lsp_unity_game/Assets/Purr/game.purr", game);
    write_file("lsp_unity_game/Assets/Rules/rules.purr", "component Speed { float value; }\n");
    write_file("lsp_unity_game/Assets/Samples~/broken.purr", "this isn't Purr\n");
    write_file("lsp_unity_game/Library/Purr/Unity.purr", "namespace UnityEngine;\ncomponent Source { int asset; int node; }\n");
    // The game's C#, as Unity's compile lowered it: Score is the C#'s
    write_file("lsp_unity_game/Library/Purr/csharp/Game.purr", "singleton Score\n{\n    int points;\n}\n");
    write_file("lsp_unity_game/Library/Purr/prefabs/Assets/Roller.prefab.tprefab",
               "namespace UnityEngine.Prefabs;\n\nprefab Roller\n{\n    UnityEngine.Source { asset = 0, node = 0 };\n"
               "    Speed { value = 1 };\n}\n");
    write_file("lsp_unity_game/Library/Purr/prefabs/Assets/Big.prefab.tprefab", big);
    char root[700], uri[700];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_unity_game", dir);
    snprintf(uri, sizeof uri, "file:///%s/lsp_unity_game/Assets/Purr/game.purr", dir);
    start_in(root);
    open_uri(uri, game);
    bool seen = false;
    for (int i = 0; i < sent_count; i++) {
        PURR_CHECK(has(sent[i], "\"diagnostics\":[]"));
        PURR_CHECK(!has(sent[i], "broken.purr"));
        seen = seen || has(sent[i], uri);
    }
    PURR_CHECK(seen);
    // A prefab's hover is the prefab as purr read it, and the asset it's of
    const char *hover = request_at(uri, "textDocument/hover", 2, 46, "");
    PURR_CHECK(has(hover, "prefab Roller"));
    PURR_CHECK(has(hover, "UnityEngine.Source { asset = 0, node = 0 };"));
    PURR_CHECK(has(hover, "Speed { value = 1 };"));
    PURR_CHECK(has(hover, "From `Assets/Roller.prefab` in the Unity project"));
    hover = request_at(uri, "textDocument/hover", 2, 61, "");
    PURR_CHECK(has(hover, "prefab Big"));
    PURR_CHECK(has(hover, "entity C19 { Speed { value = 19 }; }"));
    PURR_CHECK(!has(hover, "entity C20 "));
    PURR_CHECK(!has(hover, "entity C30 "));
    PURR_CHECK(has(hover, "// ...11 more lines"));
    PURR_CHECK(has(hover, "From `Assets/Big.prefab`"));

    remove_game_file("lsp_unity_game/Library/Purr/prefabs/Assets/Big.prefab.tprefab");
    remove_game_file("lsp_unity_game/Library/Purr/prefabs/Assets/Roller.prefab.tprefab");
    start_in(root);
    open_uri(uri, game);
    bool unknown = false;
    for (int i = 0; i < sent_count; i++) unknown = unknown || (has(sent[i], uri) && has(sent[i], "Roller"));
    PURR_CHECK(unknown);

    remove_game_file("lsp_unity_game/Library/Purr/Unity.purr");
    remove_game_file("lsp_unity_game/Library/Purr/csharp/Game.purr");
    remove_game_file("lsp_unity_game/Assets/Samples~/broken.purr");
    remove_game_file("lsp_unity_game/Assets/Rules/rules.purr");
    remove_game_file("lsp_unity_game/Assets/Purr/game.purr");
    remove_game_file("lsp_unity_game/ProjectSettings/ProjectVersion.txt");
    remove_folder("lsp_unity_game/Library/Purr/prefabs/Assets");
    remove_folder("lsp_unity_game/Library/Purr/prefabs");
    remove_folder("lsp_unity_game/Library/Purr/csharp");
    remove_folder("lsp_unity_game/Library/Purr");
    remove_folder("lsp_unity_game/Library");
    remove_folder("lsp_unity_game/Assets/Samples~");
    remove_folder("lsp_unity_game/Assets/Rules");
    remove_folder("lsp_unity_game/Assets/Purr");
    remove_folder("lsp_unity_game/Assets");
    remove_folder("lsp_unity_game/ProjectSettings");
    remove_folder("lsp_unity_game");
    clear_sent();
    lsp_free(&server);
}

// A folder open in the editor is a game, as `purr run` builds it: every .purr file in it and its subfolders, with no manifest.
PURR_TEST(lsp_open_folder_is_a_game)
{
    if (!find_game_dir()) return;
    make_folder("lsp_open");
    make_folder("lsp_open/sub");
    static const char physics[] = "namespace Physics;\n"
                                  "component Body { float2 position; }\n"
                                  "system Gravity(mut Body body) { body.position.y -= 1; }\n";
    static const char main_file[] = "using Physics;\n"
                                    "scene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Body); }\n";
    write_file("lsp_open/sub/physics.purr", physics);
    write_file("lsp_open/main.purr", main_file);
    char root[700], uri_main[700], uri_physics[700];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_open", dir); // Editors send folders without the last '/'
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_open/main.purr", dir);
    snprintf(uri_physics, sizeof uri_physics, "file:///%s/lsp_open/sub/physics.purr", dir);

    start_in(root);
    open_uri(uri_main, main_file);
    PURR_CHECK(sent_count == 2);
    PURR_CHECK(has(sent[0], uri_main) && has(sent[0], "\"diagnostics\":[]"));
    PURR_CHECK(has(sent[1], uri_physics) && has(sent[1], "\"diagnostics\":[]"));

    start();
    open_uri(uri_main, main_file);
    PURR_CHECK(sent_count == 1 && !has(sent[0], "\"diagnostics\":[]"));

    remove_game_file("lsp_open/sub/physics.purr");
    remove_game_file("lsp_open/main.purr");
    remove_folder("lsp_open/sub");
    remove_folder("lsp_open");
    clear_sent();
    lsp_free(&server);
}

static void notify_file(const char *uri, int type);

PURR_TEST(lsp_prefab_project_and_refactors)
{
    if (!find_game_dir()) return;
    make_folder("lsp_prefab");
    static const char main_file[] = "namespace Game;\ncomponent Health { int value = 7; }\nscene Main { }\n"
                                    "event(EarlySpawned) Setup(with Main) { Spawn(Enemy); }\n";
    static const char prefab_file[] = "namespace Game;\nprefab Enemy\n{\n    Health { value = 3 };\n    entity Child : Part { }\n}\n"
                                      "prefab Part { Transform; }\n";
    write_file("lsp_prefab/main.purr", main_file);
    write_file("lsp_prefab/Enemy.tprefab", prefab_file);
    char root[700], uri_main[700], uri_prefab[700];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_prefab", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_prefab/main.purr", dir);
    snprintf(uri_prefab, sizeof uri_prefab, "file:///%s/lsp_prefab/Enemy.tprefab", dir);
    start_in(root);
    open_uri(uri_main, main_file);
    PURR_CHECK(sent_count == 2);
    PURR_CHECK(has(sent[0], "\"diagnostics\":[]") && has(sent[1], "\"diagnostics\":[]"));
    const char *rename = request_at(uri_main, "textDocument/rename", 1, 12, "\"newName\":\"Vitals\"");
    PURR_CHECK(has(rename, uri_prefab) && has(rename, uri_main) && has(rename, "Vitals"));
    rename = request_at(uri_main, "textDocument/rename", 1, 24, "\"newName\":\"amount\"");
    PURR_CHECK(has(rename, uri_prefab) && has(rename, "amount"));
    open_uri(uri_prefab, prefab_file);
    rename = request_at(uri_prefab, "textDocument/rename", 1, 8, "\"newName\":\"Foe\"");
    PURR_CHECK(has(rename, uri_main) && has(rename, "Foe"));
    rename = request_at(uri_prefab, "textDocument/rename", 6, 8, "\"newName\":\"Branch\"");
    PURR_CHECK(has(rename, "\"line\":4") && has(rename, "Branch"));
    write_file("lsp_prefab/Enemy.tprefab", "namespace Game;\nprefab Enemy { Removed; }\n");
    close_uri(uri_prefab);
    notify_file(uri_prefab, 2);
    bool prefab_diagnosed = false;
    for (int i = 0; i < sent_count; i++) prefab_diagnosed |= has(sent[i], uri_prefab) && has(sent[i], "no component 'Removed' is declared");
    PURR_CHECK(prefab_diagnosed);
    remove_game_file("lsp_prefab/main.purr");
    remove_game_file("lsp_prefab/Enemy.tprefab");
    remove_folder("lsp_prefab");
    clear_sent();
    lsp_free(&server);
}

PURR_TEST(lsp_prefab_inherited_descendant_overrides)
{
    if (!find_game_dir()) return;
    make_folder("lsp_prefab_overrides");
    static const char main_file[] = "namespace Game;\n"
                                    "component Data\n"
                                    "{\n"
                                    "    int value = 1;\n"
                                    "    int kept = 2;\n"
                                    "}\n"
                                    "component Extra { int value; }\n"
                                    "const int GRANDCHILD_VALUE = 10;\n"
                                    "scene Main { }\n"
                                    "event(EarlySpawned) Setup(with Main) { Spawn(Level); }\n";
    static const char prefab_file[] = "namespace Game;\n"
                                      "prefab Base\n"
                                      "{\n"
                                      "    entity Child\n"
                                      "    {\n"
                                      "        Data { value = 3 };\n"
                                      "        entity Grandchild\n"
                                      "        {\n"
                                      "            Data { value = 4 };\n"
                                      "        }\n"
                                      "    }\n"
                                      "}\n"
                                      "prefab Level\n"
                                      "{\n"
                                      "    entity Item : Base\n"
                                      "    {\n"
                                      "        Extra { value = 5 };\n"
                                      "        entity Added { Data; }\n"
                                      "        entity Child\n"
                                      "        {\n"
                                      "            Game.Data { value = 9 };\n"
                                      "            entity Grandchild\n"
                                      "            {\n"
                                      "                Game.Data { value = GRANDCHILD_VALUE };\n"
                                      "            }\n"
                                      "        }\n"
                                      "    }\n"
                                      "}\n";
    write_file("lsp_prefab_overrides/main.purr", main_file);
    write_file("lsp_prefab_overrides/Level.tprefab", prefab_file);
    char root[700], uri_main[700], uri_prefab[700];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_prefab_overrides", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_prefab_overrides/main.purr", dir);
    snprintf(uri_prefab, sizeof uri_prefab, "file:///%s/lsp_prefab_overrides/Level.tprefab", dir);
    start_in(root);
    open_uri(uri_main, main_file);
    PURR_CHECK(sent_count == 2);
    for (int i = 0; i < sent_count; i++) PURR_CHECK(has(sent[i], "\"diagnostics\":[]"));
    open_uri(uri_prefab, prefab_file);
    PURR_CHECK(sent_count == 2);
    for (int i = 0; i < sent_count; i++) PURR_CHECK(has(sent[i], "\"diagnostics\":[]"));

    // Matching child and grandchild blocks retain ordinary component/field
    // tooling, including qualified component names and omitted default fields.
    static const int override_lines[] = {20, 23};
    for (int i = 0; i < 2; i++) {
        const int line = override_lines[i];
        const int indent = 12 + 4 * i;
        PURR_CHECK(offers(request_at(uri_prefab, "textDocument/completion", line, indent, ""), "Data"));
        const char *fields = request_at(uri_prefab, "textDocument/completion", line, indent + 12, "");
        PURR_CHECK(offers(fields, "value") && offers(fields, "kept"));
        PURR_CHECK(has(request_at(uri_prefab, "textDocument/hover", line, indent + 6, ""), "component Data"));
        const char *component = request_at(uri_prefab, "textDocument/definition", line, indent + 6, "");
        PURR_CHECK(has(component, uri_main) && has(component, "\"range\":{\"start\":{\"line\":1,\"character\":10},\"end\":{\"line\":1,\"character\":14}}"));
        const char *hover = request_at(uri_prefab, "textDocument/hover", line, indent + 13, "");
        PURR_CHECK(has(hover, "int value") && has(hover, "Field of component `Data`"));
        const char *field = request_at(uri_prefab, "textDocument/definition", line, indent + 13, "");
        PURR_CHECK(has(field, uri_main) && has(field, "\"range\":{\"start\":{\"line\":3,\"character\":8},\"end\":{\"line\":3,\"character\":13}}"));
    }
    PURR_CHECK(has(request_at(uri_prefab, "textDocument/hover", 23, 37, ""), "const int GRANDCHILD_VALUE"));
    const char *value = request_at(uri_prefab, "textDocument/definition", 23, 37, "");
    PURR_CHECK(has(value, uri_main) && has(value, "\"range\":{\"start\":{\"line\":7,\"character\":10},\"end\":{\"line\":7,\"character\":26}}"));
    // Authored names and checked copies contribute one occurrence per source
    // position, even when Base is expanded again as Item.
    PURR_CHECK(count(request_at(uri_main, "textDocument/references", 1, 11,
                                "\"context\":{\"includeDeclaration\":true}"), "\"uri\":") == 6);

    remove_game_file("lsp_prefab_overrides/main.purr");
    remove_game_file("lsp_prefab_overrides/Level.tprefab");
    remove_folder("lsp_prefab_overrides");
    clear_sent();
    lsp_free(&server);
}

// A package in a folder: analyzed with the game's files in its namespace, or alone with no Main; a folder with its own purr.packages isn't the game's.
PURR_TEST(lsp_open_folder_with_packages)
{
    if (!find_game_dir()) return;
    make_folder("lsp_pk");
    make_folder("lsp_pk/game");
    make_folder("lsp_pk/game/other");
    make_folder("lsp_pk/physics");
    static const char body[] = "namespace Physics;\n"
                               "component Body { float2 position; }\n"
                               "system Gravity(mut Body body) { body.position.y -= 1; }\n";
    static const char main_file[] = "using Physics;\n"
                                    "scene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Body); }\n";
    write_file("lsp_pk/game/purr.packages", "../physics\n");
    write_file("lsp_pk/game/main.purr", main_file);
    write_file("lsp_pk/game/other/purr.packages", "package Other\n");
    write_file("lsp_pk/game/other/loose.purr", "struct Pair { float a; }\n");
    write_file("lsp_pk/physics/purr.packages", "package Physics\n");
    write_file("lsp_pk/physics/body.purr", body);
    char root[700], uri_main[700], uri_body[700], uri_loose[700];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_pk/game", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_pk/game/main.purr", dir);
    snprintf(uri_body, sizeof uri_body, "file:///%s/lsp_pk/physics/body.purr", dir);
    snprintf(uri_loose, sizeof uri_loose, "file:///%s/lsp_pk/physics/loose.purr", dir);

    start_in(root);
    open_uri(uri_main, main_file);
    PURR_CHECK(sent_count == 2);
    PURR_CHECK(has(sent[0], uri_body) && has(sent[0], "\"diagnostics\":[]"));
    PURR_CHECK(has(sent[1], uri_main) && has(sent[1], "\"diagnostics\":[]"));
    open_uri(uri_body, body);
    PURR_CHECK(sent_count == 2 && has(sent[1], uri_main));

    open_uri(uri_loose, "struct Pair { float a; }\n");
    PURR_CHECK(has(sent[1], uri_loose) && has(sent[1], "package Physics must declare everything in its namespace"));
    close_uri(uri_loose);

    start();
    open_uri(uri_body, body);
    PURR_CHECK(sent_count == 1 && has(sent[0], "\"diagnostics\":[]"));

    remove_game_file("lsp_pk/game/purr.packages");
    remove_game_file("lsp_pk/game/main.purr");
    remove_game_file("lsp_pk/game/other/purr.packages");
    remove_game_file("lsp_pk/game/other/loose.purr");
    remove_game_file("lsp_pk/physics/purr.packages");
    remove_game_file("lsp_pk/physics/body.purr");
    remove_folder("lsp_pk/game/other");
    remove_folder("lsp_pk/game");
    remove_folder("lsp_pk/physics");
    remove_folder("lsp_pk");
    clear_sent();
    lsp_free(&server);
}

// A package that comes with purr: its files, in purr's installation, are analyzed with the game's.
PURR_TEST(lsp_open_folder_with_a_package_that_comes_with_purr)
{
    if (!find_game_dir()) return;
    make_folder("lsp_bi");
    make_folder("lsp_bi/game");
    make_folder("lsp_bi/install");
    make_folder("lsp_bi/install/src");
    make_folder("lsp_bi/install/src/packages");
    make_folder("lsp_bi/install/src/packages/dice");
    static const char die[] = "namespace Dice;\n"
                              "component Die { int face; }\n"
                              "system Roll(mut Die die) { die.face += 1; }\n";
    static const char main_file[] = "using Dice;\n"
                                    "scene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Die); }\n";
    write_file("lsp_bi/game/purr.packages", "dice\n");
    write_file("lsp_bi/game/main.purr", main_file);
    write_file("lsp_bi/install/src/packages/dice/purr.packages", "package Dice\n");
    write_file("lsp_bi/install/src/packages/dice/die.purr", die);
    char builtin[700], root[700], uri_main[700], uri_die[700];
    const char *dir = uri_dir();
    game_path(builtin, sizeof builtin, "lsp_bi/install/src/packages");
    snprintf(root, sizeof root, "file:///%s/lsp_bi/game", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_bi/game/main.purr", dir);
    snprintf(uri_die, sizeof uri_die, "file:///%s/lsp_bi/install/src/packages/dice/die.purr", dir);

    start_in(root);
    open_uri(uri_main, main_file);
    PURR_CHECK(sent_count == 1 && has(sent[0], uri_main) && !has(sent[0], "\"diagnostics\":[]"));

    packages_set_builtin_folder(builtin);
    start_in(root);
    open_uri(uri_main, main_file);
    PURR_CHECK(sent_count == 2);
    PURR_CHECK(has(sent[0], uri_die) && has(sent[0], "\"diagnostics\":[]"));
    PURR_CHECK(has(sent[1], uri_main) && has(sent[1], "\"diagnostics\":[]"));
    PURR_CHECK(has(request_at(uri_main, "textDocument/definition", 2, 46, ""), uri_die));
    open_uri(uri_die, die);
    PURR_CHECK(sent_count == 2 && has(sent[1], uri_main));

    packages_set_builtin_folder(NULL);
    remove_game_file("lsp_bi/game/purr.packages");
    remove_game_file("lsp_bi/game/main.purr");
    remove_game_file("lsp_bi/install/src/packages/dice/purr.packages");
    remove_game_file("lsp_bi/install/src/packages/dice/die.purr");
    remove_folder("lsp_bi/install/src/packages/dice");
    remove_folder("lsp_bi/install/src/packages");
    remove_folder("lsp_bi/install/src");
    remove_folder("lsp_bi/install");
    remove_folder("lsp_bi/game");
    remove_folder("lsp_bi");
    clear_sent();
    lsp_free(&server);
}

// An open folder built with CMake uses the manifest purr_add_game writes in build/tools; its other files stand alone.
PURR_TEST(lsp_open_folder_with_manifest)
{
    if (!find_game_dir()) return;
    make_folder("lsp_cmake");
    make_folder("lsp_cmake/build");
    make_folder("lsp_cmake/build/tools");
    make_folder("lsp_cmake/game");
    make_folder("lsp_cmake/tests");
    static const char physics[] = "component Body { float2 position; }\n";
    static const char main_file[] = "scene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Body); }\n";
    static const char alone[] = "component Body { float2 position; }\nscene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Body); }\n";
    write_file("lsp_cmake/game/physics.purr", physics);
    write_file("lsp_cmake/game/main.purr", main_file);
    write_file("lsp_cmake/tests/alone.purr", alone);
    char manifest_text[700], root[700], uri_main[700], uri_alone[700];
    snprintf(manifest_text, sizeof manifest_text, "game\t%s/lsp_cmake/game/\n", game_dir);
    write_file("lsp_cmake/build/tools/games.txt", manifest_text);
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_cmake", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_cmake/game/main.purr", dir);
    snprintf(uri_alone, sizeof uri_alone, "file:///%s/lsp_cmake/tests/alone.purr", dir);

    start_in(root);
    open_uri(uri_main, main_file);
    PURR_CHECK(sent_count == 2);
    for (int i = 0; i < sent_count; i++) PURR_CHECK(has(sent[i], "\"diagnostics\":[]"));
    open_uri(uri_alone, alone);
    PURR_CHECK(sent_count == 1 && has(sent[0], uri_alone) && has(sent[0], "\"diagnostics\":[]"));

    remove_game_file("lsp_cmake/game/physics.purr");
    remove_game_file("lsp_cmake/game/main.purr");
    remove_game_file("lsp_cmake/tests/alone.purr");
    remove_game_file("lsp_cmake/build/tools/games.txt");
    remove_folder("lsp_cmake/game");
    remove_folder("lsp_cmake/tests");
    remove_folder("lsp_cmake/build/tools");
    remove_folder("lsp_cmake/build");
    remove_folder("lsp_cmake");
    clear_sent();
    lsp_free(&server);
}

// The index of the message sent with `uri` in it, or -1.
static int sent_for(const char *uri)
{
    for (int i = 0; i < sent_count; i++) {
        if (has(sent[i], uri)) return i;
    }
    return -1;
}

// Files changed on disk, as the watchers report them or on save: the open documents' games are analysed again.
PURR_TEST(lsp_files_change_on_disk)
{
    if (!find_game_dir()) return;
    make_folder("lsp_watch");
    static const char physics[] = "component Body { float2 position; }\n";
    static const char main_file[] = "scene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Body); }\n";
    write_file("lsp_watch/physics.purr", physics);
    write_file("lsp_watch/main.purr", main_file);
    char root[700], uri_main[700], uri_physics[700], uri_new[700], manifest[700], message[2048];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_watch", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_watch/main.purr", dir);
    snprintf(uri_physics, sizeof uri_physics, "file:///%s/lsp_watch/physics.purr", dir);
    snprintf(uri_new, sizeof uri_new, "file:///%s/lsp_watch/new.purr", dir);
    snprintf(manifest, sizeof manifest, "%s/elsewhere/build/tools/games.txt", game_dir);

    clear_sent();
    lsp_free(&server);
    lsp_init(&server, capture, NULL);
    server.manifest = manifest;
    snprintf(message, sizeof message,
             "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{\"rootUri\":\"%s\",\"workspaceFolders\":"
             "[{\"uri\":\"%s\",\"name\":\"game\"}],\"capabilities\":{\"workspace\":{\"didChangeWatchedFiles\":"
             "{\"dynamicRegistration\":true,\"relativePatternSupport\":true}}}}}",
             root, root);
    handle(message);
    PURR_CHECK(has(last_sent(), "\"save\":{\"includeText\":false}"));
    clear_sent();
    handle("{\"jsonrpc\":\"2.0\",\"method\":\"initialized\",\"params\":{}}");
    PURR_CHECK(sent_count == 1 && has(sent[0], "\"method\":\"client/registerCapability\""));
    PURR_CHECK(has(sent[0], "\"method\":\"workspace/didChangeWatchedFiles\""));
    PURR_CHECK(has(sent[0], "{\"globPattern\":\"**/*.purr\"}") && has(sent[0], "{\"globPattern\":\"**/build/tools/games.txt\"}"));
    PURR_CHECK(has(sent[0], "/elsewhere/build/tools\",\"pattern\":\"games.txt\"}"));
    clear_sent();
    handle("{\"jsonrpc\":\"2.0\",\"id\":\"purrls-watch\",\"result\":null}");
    PURR_CHECK(sent_count == 0);

    open_uri(uri_main, main_file);
    PURR_CHECK(sent_count == 2 && has(sent[sent_for(uri_main)], "\"diagnostics\":[]"));

    write_file("lsp_watch/physics.purr", "component Hull { float2 position; }\n");
    clear_sent();
    snprintf(message, sizeof message,
             "{\"jsonrpc\":\"2.0\",\"method\":\"workspace/didChangeWatchedFiles\",\"params\":{\"changes\":"
             "[{\"uri\":\"%s\",\"type\":2}]}}",
             uri_physics);
    handle(message);
    PURR_CHECK(sent_for(uri_main) >= 0 && has(sent[sent_for(uri_main)], "unknown name 'Body'"));

    write_file("lsp_watch/new.purr", physics);
    clear_sent();
    snprintf(message, sizeof message,
             "{\"jsonrpc\":\"2.0\",\"method\":\"workspace/didChangeWatchedFiles\",\"params\":{\"changes\":"
             "[{\"uri\":\"%s\",\"type\":1}]}}",
             uri_new);
    handle(message);
    PURR_CHECK(sent_count == 3 && has(sent[sent_for(uri_main)], "\"diagnostics\":[]"));

    write_file("lsp_watch/physics.purr", "component Body { float2 position; }\n");
    clear_sent();
    handle("{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didSave\",\"params\":{\"textDocument\":{\"uri\":\"file:///none\"}}}");
    PURR_CHECK(has(sent[sent_for(uri_physics)], "\"severity\":1"));
    remove_game_file("lsp_watch/physics.purr");
    clear_sent();
    snprintf(message, sizeof message,
             "{\"jsonrpc\":\"2.0\",\"method\":\"workspace/didChangeWatchedFiles\",\"params\":{\"changes\":"
             "[{\"uri\":\"%s\",\"type\":3}]}}",
             uri_physics);
    handle(message);
    PURR_CHECK(sent_for(uri_physics) >= 0 && has(sent[sent_for(uri_physics)], "\"diagnostics\":[]"));
    PURR_CHECK(has(sent[sent_for(uri_main)], "\"diagnostics\":[]"));

    start_with("{\"capabilities\":{}}");
    clear_sent();
    handle("{\"jsonrpc\":\"2.0\",\"method\":\"initialized\",\"params\":{}}");
    PURR_CHECK(sent_count == 0);

    remove_game_file("lsp_watch/new.purr");
    remove_game_file("lsp_watch/main.purr");
    remove_folder("lsp_watch");
    clear_sent();
    lsp_free(&server);
}

// Folders opened and closed in the editor change which files make up a game.
PURR_TEST(lsp_workspace_folders_change)
{
    if (!find_game_dir()) return;
    make_folder("lsp_folders");
    static const char main_file[] = "scene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Body); }\n";
    write_file("lsp_folders/physics.purr", "component Body { float2 position; }\n");
    write_file("lsp_folders/main.purr", main_file);
    char root[700], uri_main[700], message[2048];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_folders", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_folders/main.purr", dir);

    start();
    PURR_CHECK(has(last_sent(), "\"workspaceFolders\":{\"supported\":true,\"changeNotifications\":true}"));
    open_uri(uri_main, main_file);
    PURR_CHECK(sent_count == 1 && !has(sent[0], "\"diagnostics\":[]"));
    clear_sent();
    snprintf(message, sizeof message,
             "{\"jsonrpc\":\"2.0\",\"method\":\"workspace/didChangeWorkspaceFolders\",\"params\":{\"event\":"
             "{\"added\":[{\"uri\":\"%s\",\"name\":\"game\"}],\"removed\":[]}}}",
             root);
    handle(message);
    PURR_CHECK(sent_count == 2 && has(sent[sent_for(uri_main)], "\"diagnostics\":[]"));
    clear_sent();
    snprintf(message, sizeof message,
             "{\"jsonrpc\":\"2.0\",\"method\":\"workspace/didChangeWorkspaceFolders\",\"params\":{\"event\":"
             "{\"added\":[],\"removed\":[{\"uri\":\"%s\",\"name\":\"game\"}]}}}",
             root);
    handle(message);
    PURR_CHECK(sent_count == 1 && !has(sent[0], "\"diagnostics\":[]"));

    remove_game_file("lsp_folders/physics.purr");
    remove_game_file("lsp_folders/main.purr");
    remove_folder("lsp_folders");
    clear_sent();
    lsp_free(&server);
}

// Workspace symbols come from every game in the open folders, with nothing open.
PURR_TEST(lsp_workspace_symbols_of_every_game)
{
    if (!find_game_dir()) return;
    make_folder("lsp_symbols");
    make_folder("lsp_symbols/build");
    make_folder("lsp_symbols/build/tools");
    make_folder("lsp_symbols/a");
    make_folder("lsp_symbols/b");
    write_file("lsp_symbols/a/main.purr", "component Rocket { float fuel; }\nscene Main { }\n");
    write_file("lsp_symbols/b/main.purr", "component Rover { float speed; }\nscene Main { }\n");
    char manifest_text[1400], root[700];
    snprintf(manifest_text, sizeof manifest_text, "a\t%s/lsp_symbols/a/\nb\t%s/lsp_symbols/b/main.purr\n", game_dir, game_dir);
    write_file("lsp_symbols/build/tools/games.txt", manifest_text);
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_symbols", dir);

    start_in(root);
    clear_sent();
    handle("{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"workspace/symbol\",\"params\":{\"query\":\"ro\"}}");
    PURR_CHECK(has(last_sent(), "\"name\":\"Rocket\"") && has(last_sent(), "\"name\":\"Rover\""));
    PURR_CHECK(has(last_sent(), "lsp_symbols/a/main.purr") && has(last_sent(), "lsp_symbols/b/main.purr"));
    PURR_CHECK(count(last_sent(), "\"name\":\"Main\"") == 0);

    remove_game_file("lsp_symbols/a/main.purr");
    remove_game_file("lsp_symbols/b/main.purr");
    remove_game_file("lsp_symbols/build/tools/games.txt");
    remove_folder("lsp_symbols/a");
    remove_folder("lsp_symbols/b");
    remove_folder("lsp_symbols/build/tools");
    remove_folder("lsp_symbols/build");
    remove_folder("lsp_symbols");
    clear_sent();
    lsp_free(&server);
}

// A name another namespace declares: write it with it, or use it.
PURR_TEST(lsp_quick_fixes_for_namespaces)
{
    if (!find_game_dir()) return;
    make_folder("lsp_using");
    static const char main_file[] = "namespace Game;\nusing Other;\n\nscene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Body); }\n";
    write_file("lsp_using/physics.purr", "namespace Physics;\ncomponent Body { float2 position; }\n");
    write_file("lsp_using/main.purr", main_file);
    write_file("lsp_using/other.purr", "namespace Other;\ncomponent Shape { float2 position; }\n");
    char root[700], uri_main[700];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_using", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_using/main.purr", dir);

    start_in(root);
    open_uri(uri_main, main_file);
    const char *fixes = request_at(uri_main, "textDocument/codeAction", 4, 0,
                                   "\"range\":{\"start\":{\"line\":4,\"character\":0},\"end\":{\"line\":4,\"character\":0}}");
    PURR_CHECK(has(fixes, "\"title\":\"Write 'Physics.Body'\""));
    PURR_CHECK(has(fixes, "\"newText\":\"Physics.Body\""));
    PURR_CHECK(has(fixes, "\"title\":\"Add 'using Physics;'\",\"kind\":\"quickfix\",\"isPreferred\":true"));
    PURR_CHECK(has(fixes, "{\"range\":{\"start\":{\"line\":2,\"character\":0},\"end\":{\"line\":2,\"character\":0}},"
                          "\"newText\":\"using Physics;\\n\"}"));

    remove_game_file("lsp_using/physics.purr");
    remove_game_file("lsp_using/main.purr");
    remove_game_file("lsp_using/other.purr");
    remove_folder("lsp_using");
    clear_sent();
    lsp_free(&server);
}

PURR_TEST(lsp_shutdown_and_exit)
{
    start();
    handle("{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"shutdown\"}");
    PURR_CHECK(has(last_sent(), "\"id\":9,\"result\":null"));
    clear_sent();
    handle("{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"workspace/symbol\",\"params\":{\"query\":\"\"}}");
    PURR_CHECK(sent_count == 1 && has(last_sent(), "\"code\":-32600"));
    static const char after[] = "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"workspace/symbol\",\"params\":{\"query\":\"\"}}";
    static const char cancel[] = "{\"jsonrpc\":\"2.0\",\"method\":\"$/cancelRequest\",\"params\":{\"id\":10}}";
    const lsp_message later = {cancel, sizeof cancel - 1};
    clear_sent();
    lsp_handle_ahead(&server, after, sizeof after - 1, &later, 1);
    PURR_CHECK(sent_count == 1 && has(last_sent(), "\"code\":-32600"));
    clear_sent();
    handle("{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didOpen\",\"params\":{\"textDocument\":"
           "{\"uri\":\"file:///shutdown.purr\",\"text\":\"scene Main { }\",\"version\":1}}}");
    PURR_CHECK(server.doc_count == 0 && sent_count == 0);
    handle("{\"jsonrpc\":\"2.0\",\"method\":\"exit\"}");
    PURR_CHECK(server.exited && server.exit_code == 0);
    clear_sent();
    lsp_free(&server);
}

PURR_TEST(lsp_positions_outside_the_document_are_safe)
{
    start();
    open_document("const int Value = 1;\nscene Main { }\n");
    static const int lines[] = {-1, 3, 2147483647};
    for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++) {
        PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", lines[i], 2147483647, ""), "\"result\":null"));
    }
    clear_sent();
    lsp_free(&server);
}

static void check_reference_lenses(const char *uri);

// Check the full navigation contract, including the root declaration ranges.
static void check_entry_lens(const char *uri, const int line, const char *root_uri, const int *lines, const int *columns,
                             const int *lengths, const int count_expected)
{
    const char *reply = request_at(uri, "textDocument/codeLens", 0, 0, "");
    const json *lenses = json_get(json_parse(reply, strlen(reply)), "result");
    PURR_REQUIRE(lenses && lenses->kind == JSON_ARRAY);
    int found = 0;
    for (int i = 0; i < lenses->count; i++) {
        const json *lens = lenses->items[i];
        const json *start_at = json_get(json_get(lens, "range"), "start");
        const json *command = json_get(lens, "command");
        const char *title = json_str(json_get(command, "title"));
        if (json_int(json_get(start_at, "line"), -1) != line || !title || !strstr(title, " entry point")) continue;
        found++;
        char expected[40];
        snprintf(expected, sizeof expected, "%d entry point%s", count_expected, count_expected == 1 ? "" : "s");
        PURR_CHECK(strcmp(title, expected) == 0);
        const char *name = json_str(json_get(command, "command"));
        PURR_REQUIRE(name);
        if (!count_expected) {
            PURR_CHECK(strcmp(name, "") == 0);
            continue;
        }
        PURR_CHECK(strcmp(name, "editor.action.goToLocations") == 0);
        const json *args = json_get(command, "arguments");
        PURR_REQUIRE(args && args->kind == JSON_ARRAY && args->count == 4);
        PURR_CHECK(strcmp(json_str(args->items[0]), uri) == 0);
        PURR_CHECK(json_int(json_get(args->items[1], "line"), -1) == line);
        PURR_CHECK(strcmp(json_str(args->items[3]), count_expected == 1 ? "goto" : "peek") == 0);
        const json *locations = args->items[2];
        PURR_REQUIRE(locations->kind == JSON_ARRAY && locations->count == count_expected);
        for (int k = 0; k < count_expected; k++) {
            const json *location = locations->items[k];
            const json *range = json_get(location, "range");
            const json *from = json_get(range, "start"), *to = json_get(range, "end");
            PURR_CHECK(strcmp(json_str(json_get(location, "uri")), root_uri) == 0);
            PURR_CHECK(json_int(json_get(from, "line"), -1) == lines[k]);
            PURR_CHECK(json_int(json_get(to, "line"), -1) == lines[k]);
            PURR_CHECK(json_int(json_get(from, "character"), -1) == columns[k]);
            PURR_CHECK(json_int(json_get(to, "character"), -1) == columns[k] + lengths[k]);
        }
    }
    PURR_CHECK(found == 1);
    json_release();
}

PURR_TEST(lsp_entry_points_follow_helpers_and_stop_at_handlers)
{
    start();
    open_document("extern void Touch();\n"
                  "void Leaf() { Touch(); }\n"
                  "void Left() { Leaf(); }\n"
                  "void Right() { Leaf(); }\n"
                  "void Unused() { Leaf(); }\n"
                  "event Ping { }\n"
                  "void Idle() { }\n"
                  "scene Main { }\n"
                  "system Tick() { Left(); Right(); Leaf(); }\n"
                  "view Show() { Left(); }\n"
                  "event(Ping) OnPing() { Right(); }\n"
                  "command() OnMove(PlayerID sender) { Leaf(); }\n"
                  "system Emit() { Send(Ping); OnMove(); }\n"
                  "event(EarlySpawned) Setup(with Main) { Leaf(); }\n");
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));
    static const int lines[] = {8, 9, 10, 11, 13}, columns[] = {7, 5, 12, 10, 20}, lengths[] = {4, 4, 6, 6, 5};
    check_entry_lens("file:///test.purr", 1, "file:///test.purr", lines, columns, lengths, 5);
    check_entry_lens("file:///test.purr", 0, "file:///test.purr", lines, columns, lengths, 5);
    check_entry_lens("file:///test.purr", 4, NULL, NULL, NULL, NULL, 0);
    check_repeat_lenses("file:///test.purr");
    check_reference_lenses("file:///test.purr");
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 1, 6, ""), "void Leaf()"));
}

PURR_TEST(lsp_entry_points_handle_recursion_methods_and_overloads)
{
    start();
    open_document("void CycleA() { CycleB(); }\n"
                  "void CycleB() { CycleA(); }\n"
                  "void Leaf(int n) { CycleA(); }\n"
                  "void Leaf(float n) { }\n"
                  "struct Helper { void Run() { Leaf(1); } }\n"
                  "scene Main { }\n"
                  "system Tick() { var h = Helper {}; h.Run(); CycleB(); }\n"
                  "view Show() { Leaf(1.0); }\n");
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));
    static const int lines[] = {6}, columns[] = {7}, lengths[] = {4};
    for (int i = 0; i < 3; i++) check_entry_lens("file:///test.purr", i, "file:///test.purr", lines, columns, lengths, 1);
    check_entry_lens("file:///test.purr", 4, "file:///test.purr", lines, columns, lengths, 1);
    check_entry_lens("file:///test.purr", 3, "file:///test.purr", (int[]){7}, (int[]){5}, (int[]){4}, 1);
    check_repeat_lenses("file:///test.purr");
    open_document("void CycleA() { CycleB(); }\nvoid CycleB() { CycleA(); }\nscene Main { }\n");
    check_entry_lens("file:///test.purr", 0, NULL, NULL, NULL, NULL, 0);
    check_entry_lens("file:///test.purr", 1, NULL, NULL, NULL, NULL, 0);
}

PURR_TEST(lsp_entry_points_distinguish_input_hooks)
{
    start();
    open_document("float Value() { return 1; }\n"
                  "input Keys {\n"
                  "    float value;\n"
                  "    Sample() { value = Value(); }\n"
                  "    Sanitize() { value = Value(); }\n"
                  "    Extrapolate() { value = Value(); }\n"
                  "}\n"
                  "scene Main { }\n");
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));
    check_entry_lens("file:///test.purr", 0, "file:///test.purr", (int[]){3, 4, 5}, (int[]){4, 4, 4}, (int[]){6, 8, 11}, 3);
    check_repeat_lenses("file:///test.purr");
}

PURR_TEST(lsp_entry_points_follow_local_methods_and_engine_callbacks)
{
    start();
    open_document("component Marker { LocalEntity Self() { return this; } }\n"
                  "scene Main { }\n"
                  "view Setup() { local Spawn(Marker); }\n"
                  "view Show(local Marker marker) { _ = marker.Self(); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    check_entry_lens("file:///test.purr", 0, "file:///test.purr", (int[]){3}, (int[]){5}, (int[]){4}, 1);
    open_document("float Value() { return 1; }\n"
                  "struct Angle { float degrees;\n"
                  "    Angle Interpolate(Angle from, Angle to, float t) { return Angle { degrees = Value() }; }\n"
                  "}\n"
                  "scene Main { }\n");
    PURR_CHECK(!has(last_sent(), "\"severity\":1"));
    check_entry_lens("file:///test.purr", 0, "file:///test.purr", (int[]){2}, (int[]){10}, (int[]){11}, 1);
    check_repeat_lenses("file:///test.purr");
}

PURR_TEST(lsp_entry_points_refresh_unsaved_edits)
{
    start();
#define LIT_CODE "scene Main { }\nfloat Lit(float x) { return x * 2; }\nfloat Shade(float x) { return Lit(x) + 1; }\n"
#define LIT_SHOWN LIT_CODE "view DrawBox() { Debug.Log($$\"{Shade(1)}\"); }\n"
    open_document(LIT_SHOWN);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    check_entry_lens("file:///test.purr", 1, "file:///test.purr", (int[]){3}, (int[]){5}, (int[]){7}, 1);
    // Adding/removing the view in the unsaved buffer changes the same helper's roots.
    open_document(LIT_CODE);
    check_entry_lens("file:///test.purr", 1, NULL, NULL, NULL, NULL, 0);
    open_document(LIT_SHOWN);
    check_entry_lens("file:///test.purr", 1, "file:///test.purr", (int[]){3}, (int[]){5}, (int[]){7}, 1);
    check_repeat_lenses("file:///test.purr");
#undef LIT_SHOWN
#undef LIT_CODE
}

// Above each system: its stage and why it waits; access it doesn't use gets a warning and a quick fix.
PURR_TEST(lsp_schedule_lenses_and_fixes)
{
    start();
    static const char program[] = "component Body { float2 position; float2 velocity; }\n"
                                  "singleton Score { int total; }\n"
                                  "event(EarlySpawned) Setup(with Main) { Spawn(Body); }\n"
                                  "system Move(mut Body body) { body.position += body.velocity; }\n"
                                  "system Look(mut Body body, mut Score s) { s.total = 0; if (body.position.x > 0) return; }\n"
                                  "system Tag(mut Score s, Body body) { s.total = 1; }\n"
                                  "scene Main { }\n";
    open_document(program);
    PURR_CHECK(has(sent[0], "'body' is 'mut' but never written"));
    PURR_CHECK(has(sent[0], "'body' is never used"));

    const char *lenses = request("textDocument/codeLens");
    PURR_CHECK(has(lenses, "stage 1"));
    PURR_CHECK(has(lenses, "stage 2") && has(lenses, "after Move: it writes Body.position, which this reads")); // By field
    PURR_CHECK(has(lenses, "stage 3") && has(lenses, "after Look: both write Score"));
    PURR_CHECK(has(lenses, "nothing runs alongside"));
    // Move's entities are its own, and Look's only set a singleton, from a log in their order; setting it is
    // all Tag's do, so they stay on one thread, which the lens says and goes to
    PURR_CHECK(count(lenses, "its entities go across threads") == 2 && count(lenses, "on one thread: ") == 1);
    PURR_CHECK(has(lenses, "\"title\":\"on one thread: it changes the singleton Score, and adding to it is most of what its rows do\","
                           "\"command\":\"editor.action.goToLocations\","
                           "\"arguments\":[\"file:///test.purr\",{\"line\":5,\"character\":7},[{\"uri\":\"file:///test.purr\","
                           "\"range\":{\"start\":{\"line\":5,\"character\":"));
    PURR_CHECK(has(lenses, "\"title\":\"after Move: it writes Body.position, which this reads\",\"command\":\"editor.action.goToLocations\","
                           "\"arguments\":[\"file:///test.purr\",{\"line\":4,\"character\":7},[{\"uri\":\"file:///test.purr\","
                           "\"range\":{\"start\":{\"line\":3,\"character\":7},\"end\":{\"line\":3,\"character\":11}}}],\"goto\"]"));
    PURR_CHECK(has(lenses, "{\"range\":{\"start\":{\"line\":0,\"character\":10},\"end\":{\"line\":0,\"character\":14}},"
                           "\"command\":{\"title\":\"4 references\",\"command\":\"editor.action.showReferences\","
                           "\"arguments\":[\"file:///test.purr\",{\"line\":0,\"character\":10},[{\"uri\":\"file:///test.purr\","
                           "\"range\":{\"start\":{\"line\":2,\"character\":45},\"end\":{\"line\":2,\"character\":49}}},"));
    PURR_CHECK(has(lenses, "\"title\":\"2 references\"") && has(lenses, "\"title\":\"1 reference\""));
    PURR_CHECK(count(lenses, " reference") == 3);
    check_repeat_lenses("file:///test.purr");
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 0, 11,
                                "\"context\":{\"includeDeclaration\":false}"), "\"uri\"") == 4);

    const char *hover = request_at("file:///test.purr", "textDocument/hover", 5, 8, "");
    PURR_CHECK(has(hover, "**Stage 3.**") && has(hover, "`Move`: it writes `Body.position`, which this reads"));
    PURR_CHECK(has(hover, "No other system can run at the same time."));
    PURR_CHECK(has(hover, "on one thread: it changes the singleton `Score`, and adding to it is most of what its rows do (line 6)."));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 3, 8, ""), "Its entities can run across threads."));

    const char *remove_mut = request_at("file:///test.purr", "textDocument/codeAction", 4, 0,
                                        "\"range\":{\"start\":{\"line\":4,\"character\":0},\"end\":{\"line\":4,\"character\":0}}");
    PURR_CHECK(has(remove_mut, "Remove 'mut' from 'body'") && has(remove_mut, "\"newText\":\"\""));
    PURR_CHECK(has(remove_mut, "\"start\":{\"line\":4,\"character\":12}"));
    const char *use_with = request_at("file:///test.purr", "textDocument/codeAction", 5, 0,
                                      "\"range\":{\"start\":{\"line\":5,\"character\":0},\"end\":{\"line\":5,\"character\":0}}");
    PURR_CHECK(has(use_with, "\"newText\":\"with Body\""));

    open_document("component Body { float2 position; }\nevent(EarlySpawned) Setup(with Main) { Spawn(Body); }\n"
         "system Push(Body body) { body.position.x = 1; }\nscene Main { }\n");
    const char *add_mut = request_at("file:///test.purr", "textDocument/codeAction", 2, 0,
                                     "\"range\":{\"start\":{\"line\":2,\"character\":25},\"end\":{\"line\":2,\"character\":29}}");
    PURR_CHECK(has(add_mut, "Declare 'body' as mut") && has(add_mut, "\"newText\":\"mut \""));
    PURR_CHECK(has(add_mut, "\"start\":{\"line\":2,\"character\":12}"));
}

// Every reference lens must list exactly what find-usages returns, in the same order. Copy expectations before requests release the JSON tree.
static void check_reference_lenses(const char *uri)
{
    typedef struct lens_check {
        int line, character, count;
        char *locations;
    } lens_check;
    lens_check *checks = NULL;
    int check_count = 0;
    const char *reply = request_at(uri, "textDocument/codeLens", 0, 0, "");
    const json *lenses = json_get(json_parse(reply, strlen(reply)), "result");
    PURR_REQUIRE(lenses && lenses->kind == JSON_ARRAY);
    for (int i = 0; i < lenses->count; i++) {
        const json *command = json_get(lenses->items[i], "command");
        const char *name = json_str(json_get(command, "command"));
        if (!name || strcmp(name, "editor.action.showReferences") != 0) continue;
        const json *args = json_get(command, "arguments");
        PURR_REQUIRE(args && args->kind == JSON_ARRAY && args->count == 3);
        checks = realloc(checks, sizeof(*checks) * (size_t)(check_count + 1));
        if (!checks) abort();
        jbuf locations = {0};
        jb_json(&locations, args->items[2]);
        checks[check_count++] = (lens_check){json_int(json_get(args->items[1], "line"), -1),
                                           json_int(json_get(args->items[1], "character"), -1),
                                           args->items[2]->count, locations.data};
        char title[64];
        snprintf(title, sizeof title, "%d reference%s", args->items[2]->count, args->items[2]->count == 1 ? "" : "s");
        PURR_CHECK(strcmp(json_str(json_get(command, "title")), title) == 0);
    }
    json_release();
    for (int i = 0; i < check_count; i++) {
        const char *references = request_at(uri, "textDocument/references", checks[i].line, checks[i].character,
                                            "\"context\":{\"includeDeclaration\":false}");
        const json *result = json_get(json_parse(references, strlen(references)), "result");
        PURR_CHECK(result && result->kind == JSON_ARRAY && result->count == checks[i].count);
        jbuf actual = {0};
        jb_json(&actual, result);
        PURR_CHECK(strcmp(actual.data, checks[i].locations) == 0);
        jb_free(&actual);
        free(checks[i].locations);
        json_release();
    }
    free(checks);
}

PURR_TEST(lsp_completion_keeps_complete_member_chains)
{
    start();
    jbuf ns = {0}, source = {0};
    for (int i = 0; i < 40; i++) jb_printf(&ns, "%sN%d", i ? "." : "", i);
    static const char before[] = "view Show() { Debug.Log(\"\" + ";
    jb_printf(&source, "namespace %s { const int Marker = 1; }\nscene Main { }\n%s%s.Marker); }\n", ns.data, before, ns.data);
    open_uri("file:///test.purr", source.data);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *completion = request_at("file:///test.purr", "textDocument/completion", 2, (int)(strlen(before) + ns.len + 1), "");
    PURR_CHECK(offers(completion, "Marker"));
    check_repeat_at("file:///test.purr", "textDocument/completion", 2, (int)(strlen(before) + ns.len + 1), "");
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 2, (int)(strlen(before) + ns.len + 1), ""), "const int Marker"));
    jb_free(&ns);
    jb_free(&source);

    jb_put(&source, "struct Link39 { int leaf; }\n");
    for (int i = 38; i >= 0; i--) jb_printf(&source, "struct Link%d { Link%d child; }\n", i, i + 1);
    jb_put(&source, "singleton Root { Link0 tree; }\nscene Main { }\n");
    static const char value_before[] = "view Show(Root root) { Debug.Log(\"\" + ";
    jb_put(&ns, "root.tree");
    for (int i = 0; i < 39; i++) jb_put(&ns, ".child");
    jb_printf(&source, "%s%s.leaf); }\n", value_before, ns.data);
    open_uri("file:///test.purr", source.data);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    completion = request_at("file:///test.purr", "textDocument/completion", 42, (int)(strlen(value_before) + ns.len + 1), "");
    PURR_CHECK(offers(completion, "leaf") && !offers(completion, "child") && !offers(completion, "tree"));
    check_repeat_at("file:///test.purr", "textDocument/completion", 42, (int)(strlen(value_before) + ns.len + 1), "");
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 42, (int)(strlen(value_before) + ns.len + 1), ""), "int leaf"));
    jb_free(&ns);
    jb_free(&source);
}

PURR_TEST(lsp_asset_type_completion)
{
    start();
    static const char *const declarations[] = {
        "asset $", "asset Gri$", "asset Anim$", "asset Ski$", "asset\n    $",
        "[LOD] asset Me$", "namespace Art { asset Gri$ }",
    };
    static const char *const types[] = {
        "string", "Grid2", "Mesh", "SkinnedMesh", "AnimationCatalog", "Animation", "HumanoidRig", "List", "Map",
    };
    for (size_t i = 0; i < sizeof declarations / sizeof declarations[0]; i++) {
        open_document(declarations[i]);
        const char *reply = request("textDocument/completion");
        for (size_t k = 0; k < sizeof types / sizeof types[0]; k++) PURR_CHECK(offers(reply, types[k]));
        PURR_CHECK(!offers(reply, "int") && !offers(reply, "Pose") && !offers(reply, "Set") && !offers(reply, "component"));
        PURR_CHECK(has(reply, "\"insertText\":\"Grid2<Color>\""));
        PURR_CHECK(has(reply, "\"insertText\":\"Mesh<${1:Vertex3}>\""));
        PURR_CHECK(has(reply, "\"insertText\":\"Map<string, ${1:Grid2<Color>}>\""));
    }
    static const char *const collections[] = {"asset List<$", "asset List<Gri$", "asset Map<string, $", "asset Map<string, Anim$"};
    for (size_t i = 0; i < sizeof collections / sizeof collections[0]; i++) {
        open_document(collections[i]);
        const char *reply = request("textDocument/completion");
        PURR_CHECK(offers(reply, "Grid2") && offers(reply, "Mesh") && offers(reply, "SkinnedMesh") && offers(reply, "AnimationCatalog"));
        PURR_CHECK(!offers(reply, "Animation") && !offers(reply, "HumanoidRig") && !offers(reply, "Map"));
        PURR_CHECK(has(reply, "\"insertText\":\"List<byte>\""));
        PURR_CHECK(offers(reply, "byte") == (i < 2));
    }
    open_document("asset Map<str$");
    const char *reply = request("textDocument/completion");
    PURR_CHECK(offers(reply, "string") && count(reply, "\"label\"") == 1);
    static const char *const pixels[] = {"asset Grid2<Col$", "asset List<Grid2<$", "asset Map<string, Grid2<$"};
    for (size_t i = 0; i < sizeof pixels / sizeof pixels[0]; i++) {
        open_document(pixels[i]);
        reply = request("textDocument/completion");
        PURR_CHECK(offers(reply, "Color") && count(reply, "\"label\"") == 1);
    }
    open_document("asset Map<string, List<by$");
    reply = request("textDocument/completion");
    PURR_CHECK(offers(reply, "byte") && count(reply, "\"label\"") == 1);
    static const char *const meshes[] = {"Mesh<$", "SkinnedMesh<Cor$", "List<Mesh<$", "Map<string, SkinnedMesh<$", "SkinnedMesh<Vertex3, $"};
    for (size_t i = 0; i < sizeof meshes / sizeof meshes[0]; i++) {
        char source[512];
        snprintf(source, sizeof source, "struct Corner { float3 position; }\nstruct Rig { Animation idle; }\nenum Choice { One }\nasset %s", meshes[i]);
        open_document(source);
        reply = request("textDocument/completion");
        PURR_CHECK(offers(reply, "Corner") && offers(reply, "Rig") && offers(reply, "Vertex3"));
        PURR_CHECK(!offers(reply, "Choice") && !offers(reply, "Grid2") && !offers(reply, "Map"));
    }
    open_document("asset Animation walk $;");
    PURR_CHECK(!offers(request("textDocument/completion"), "Animation"));
    open_document("asset Animation walk = $;");
    PURR_CHECK(!offers(request("textDocument/completion"), "Animation"));
    open_document("asset Animation walk = missing;\n$");
    reply = request("textDocument/completion");
    PURR_CHECK(offers(reply, "component") && !offers(reply, "Animation"));
}

PURR_TEST(lsp_completion_keeps_deep_block_context)
{
    start();
    jbuf source = {0};
    jb_put(&source, "int Read(int seed)\n{\n    mut int kept = seed;\n");
    for (int i = 0; i < 70; i++) jb_put(&source, "    if (seed > 0) {\n");
    for (int i = 0; i < 65; i++) jb_put(&source, "    }\n");
    jb_put(&source, "    $kept += seed;\n");
    for (int i = 0; i < 5; i++) jb_put(&source, "    }\n");
    jb_put(&source, "    return kept;\n}\nscene Main { }\n");
    open_document(source.data);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *completion = request("textDocument/completion");
    PURR_CHECK(offers(completion, "kept") && offers(completion, "seed") && offers(completion, "return"));
    PURR_CHECK(!offers(completion, "component") && !offers(completion, "system"));
    check_repeat_at("file:///test.purr", "textDocument/completion", cursor_line, cursor_character, "");
    PURR_CHECK(has(request("textDocument/hover"), "mut int kept"));
    PURR_CHECK(count(request_with("textDocument/references", "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 3);
    jb_free(&source);
}

PURR_TEST(lsp_reference_lenses_keep_symbol_groups_and_order)
{
    start();
    open_document("component Body { int left; int right; }\n"
                  "namespace Catalog { const int Low = 2; }\nnamespace Catalog { const int High = 4; }\n"
                  "struct Part\n{\n    int Read() { return 1; }\n    int Read(int value) { return value; }\n}\n"
                  "const int CAP = 5;\nconst int UNUSED = 0;\n"
                  "int Pick(int value) { return value; }\nfloat Pick(float value) { return value; }\n"
                  "scene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Body); }\nsystem Tick(mut Body body)\n{\n"
                  "    body.left = Pick(CAP) + Catalog.Low;\n    body.right = Pick(7) + Catalog.High;\n    var part = Part { };\n"
                  "    body.left += part.Read();\n    body.right += part.Read(2);\n"
                  "    var result = Pick(0.5);\n    Debug.Log(\"\" + result);\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    check_reference_lenses("file:///test.purr");

    jbuf source = {0};
    for (int i = 0; i < 1200; i++) jb_printf(&source, "const int Value%d = %d;\n", i, i);
    jb_put(&source, "singleton Total { int value; }\nscene Main { }\n"
                    "system Tick(mut Total total) { total.value = Value0 + Value600 + Value1199 + Value600; }\n");
    open_uri("file:///test.purr", source.data);
    jb_free(&source);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *lenses = request_at("file:///test.purr", "textDocument/codeLens", 0, 0, "");
    PURR_CHECK(count(lenses, "\"title\":\"0 references\"") == 1197);
    PURR_CHECK(count(lenses, "\"title\":\"1 reference\"") == 3);
    PURR_CHECK(count(lenses, "\"title\":\"2 references\"") == 1);
    check_reference_lenses("file:///test.purr");
}

#define WORLD_GAME                                                                                      \
    "component Health { int value; }\n"                                                                 \
    "component Healer { Entity patient; }\n"                                                            \
    "singleton Score { int total; }\n"                                                                  \
    "scene Main { }\n"                                                                                  \
    "event(EarlySpawned) Setup(with Main) { var a = Spawn(Health); Spawn(Healer { patient = a }); }\n"

// What a system reaches through its World by a reference that says what its entity has, Entity<T>, is said as
// that: whose the component is, in the lens and the hover, the wait it still has with the entities the two meet
// in, and beside a plain reference's wait what a typed one would spare
PURR_TEST(lsp_world_reach)
{
    start();
    static const char game[] =
        "component Health { int value; }\ncomponent Enemy { int rank; }\ncomponent Wall { int height; }\n"
        "component Tower { Entity<Enemy> target; Entity anyone; }\nscene Main { }\n"
        "event(EarlySpawned) Setup(with Main)\n{\n    var foe = Spawn(Enemy, Health);\n    var wall = Spawn(Wall, Health);\n"
        "    Spawn(Tower { target = foe, anyone = wall }, Health);\n}\n"
        "system Regen(mut Health health, without Enemy)\n{\n    health.value += 1;\n}\n"
        "system Aim(Tower tower, World world)\n{\n    if (world.Get<Health>(tower.target).value > 0) return;\n}\n"
        "system Plain(Tower tower, World world)\n{\n    if (world.Get<Health>(tower.anyone).value > 0) return;\n}\n"
        "system Guard(Tower tower, mut Health health, World world)\n{\n"
        "    health.value += world.Get<Health>(tower.target).value / 100;\n}\n"
        "system Mend(Tower tower, mut World world)\n{\n"
        "    world.Edit<Health>(tower.target, health) { health.value += 1; }\n}\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    const char *lenses = request("textDocument/codeLens");
    // Aim's read and Guard's are an Enemy's, Mend's write too; Plain's is any entity's
    PURR_CHECK(count(lenses, "World: reads Health of entities with Enemy") == 2);
    PURR_CHECK(has(lenses, "World: writes Health of entities with Enemy") && count(lenses, "World: reads Health ") == 3);
    if (count(lenses, "World: reads Health of entities with Enemy") != 2) printf("    %s\n", lenses);
    // Regen writes no Enemy's: Aim is beside it, in the first stage, and Plain waits, told what would spare it
    PURR_CHECK(has(lenses, "after Regen: it writes Health, which this reads: through an 'Entity<Enemy>' this would read none it "
                           "writes"));
    PURR_CHECK(has(lenses, "stage 1 \xc2\xb7 World: reads Health of entities with Enemy \xc2\xb7 its entities go across threads"));
    // Guard changes its own Health and reads an Enemy's, which no Tower is: across threads. Mend's write is its rows' work
    PURR_CHECK(count(lenses, "its entities go across threads") == 4);
    PURR_CHECK(has(lenses, "on one thread: it edits Health through its World, on entities with Enemy, and that is most"));
    PURR_CHECK(has(lenses, "after Aim: it reads Health of a (Health, Enemy), which this writes"));
    const char *aim = request_at("file:///test.purr", "textDocument/hover", 15, 8, "");
    PURR_CHECK(has(aim, "Through its `World`, it reads `Health` of entities with `Enemy`: no other entity's, so it only "
                        "waits for systems that reach those."));
    PURR_CHECK(!has(aim, "any entity's") && !has(aim, "after `Regen`"));
    if (has(aim, "any entity's") || has(aim, "after `Regen`")) printf("    %s\n", aim);
    const char *plain = request_at("file:///test.purr", "textDocument/hover", 19, 8, "");
    PURR_CHECK(has(plain, "Through its `World`, it reads any entity's `Health`.") && !has(plain, "of entities with"));
    const char *mend = request_at("file:///test.purr", "textDocument/hover", 27, 8, "");
    PURR_CHECK(has(mend, "Through its `World`, it writes `Health` of entities with `Enemy`: no other entity's"));
    if (!has(mend, "it writes `Health` of entities with `Enemy`")) printf("    %s\n", mend);
}

// A system that starts tasks: a line above it for each task that takes the World or whose queries the start leaves
// out, in the words `purr schedule` prints under the system, and a click goes to the task's function.
PURR_TEST(lsp_task_starts)
{
    start();
    static const char game[] =
        "component Foe { int hp; }\n"
        "component Hunter { bool started; int sum; Entity<Foe> target; }\n"
        "scene Main { }\n"
        "event(EarlySpawned) Setup(with Main)\n{\n    var foe = Spawn(Foe { hp = 3 });\n    Spawn(Hunter { target = foe });\n}\n"
        "async void Hunt(mut Hunter hunter, query (Foe foe) foes)\n{\n"       // Line 9
        "    await Wait.Ticks(1);\n    foreach (var f in foes) hunter.sum += f.foe.hp;\n}\n"
        "async void Burn(mut Hunter hunter, mut World world)\n{\n"            // Line 14
        "    world.Edit<Foe>(hunter.target, foe) { foe.hp -= 1; }\n    await Wait.Ticks(1);\n    hunter.sum += 1;\n}\n"
        "async void Fade(mut Hunter hunter, mut World world)\n{\n"            // Line 20
        "    await Wait.Ticks(1);\n    world.Edit<Foe>(hunter.target, foe) { foe.hp -= 1; }\n}\n"
        "system Sends(mut Hunter hunter, mut World world)\n{\n"               // Line 25
        "    if (hunter.started) return;\n    hunter.started = true;\n"
        "    Hunt(hunter);\n    Burn(hunter, world);\n    Fade(hunter, world);\n}\n"
        "system Grow(mut Foe foe)\n{\n    foe.hp += 10;\n}\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    if (!has(last_sent(), "\"diagnostics\":[]")) printf("    %s\n", last_sent());

    const char *lenses = request("textDocument/codeLens");
    // What Burn reaches before it waits is the system's; Fade reaches nothing until it has; Hunt's query is left out
    PURR_CHECK(has(lenses, "\"title\":\"starts Burn: what it reaches through its World before its first wait is this system's "
                           "(writes any entity's Foe)\""));
    PURR_CHECK(has(lenses, "\"title\":\"starts Fade: it reaches nothing through its World until it has waited, and what it "
                           "reaches then is its task's, at the tick's end\""));
    PURR_CHECK(has(lenses, "\"title\":\"starts Hunt: it goes through its query only once it has waited, at the tick's end, so "
                           "its start reads nothing here\""));
    PURR_CHECK(count(lenses, "\"title\":\"starts ") == 3);
    if (count(lenses, "\"title\":\"starts ") != 3) printf("    %s\n", lenses);
    // Each is above the system's name and goes to the function it names: Hunt on line 9, 'async void ' before it
    static const char goes[] = "at the tick's end, so its start reads nothing here\",\"command\":\"editor.action.goToLocations\","
                               "\"arguments\":[\"file:///test.purr\",{\"line\":24,\"character\":7},[{\"uri\":\"file:///test.purr\","
                               "\"range\":{\"start\":{\"line\":8,\"character\":11},\"end\":{\"line\":8,\"character\":15}}}],\"goto\"]";
    PURR_CHECK(has(lenses, goes));
    if (!has(lenses, goes)) printf("    %s\n", lenses);
    // The system that only starts Hunt for Foe reads none of it, so Grow doesn't wait for a read of Foe by a query
    PURR_CHECK(!has(lenses, "Query: reads Foe"));
}

// The World: any entity's component through world.Get<Health>(e), Has and Set; hovers and lenses name the components.
PURR_TEST(lsp_world)
{
    start();
    static const char game[] = WORLD_GAME "system Heal(Healer healer, mut World world)\n{\n"
                                          "    if (!world.Has<Health>(healer.patient)) return;\n"
                                          "    mut var h = world.Get<Health>(healer.patient);\n"
                                          "    h.value += 1;\n"
                                          "    world.Set<Health>(healer.patient, h);\n}\n"
                                          "system Watch(Healer healer, World world)\n{\n"
                                          "    if (world.Has<Health>(healer.patient)) return;\n}\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    const char *lenses = request("textDocument/codeLens");
    PURR_CHECK(has(lenses, "stage 1") && has(lenses, "World: writes Health"));
    PURR_CHECK(has(lenses, "World: reads Health") && has(lenses, "after Heal: it writes Health, which this reads"));
    const char *system = request_at("file:///test.purr", "textDocument/hover", 5, 8, "");
    PURR_CHECK(has(system, "Through its `World`, it writes any entity's `Health`."));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 12, 8, ""),
                   "Through its `World`, it reads any entity's `Health`."));
    const char *parameter = request_at("file:///test.purr", "textDocument/hover", 8, 18, "");
    PURR_CHECK(has(parameter, "mut World world") && has(parameter, "The World: any entity's components by its handle"));
    PURR_CHECK(has(parameter, "it writes any entity's `Health`"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 5, 32, ""), "`world.Get<Health>(entity)` copies"));
    const char *get = request_at("file:///test.purr", "textDocument/hover", 8, 23, "");
    PURR_CHECK(has(get, "World.Get<Health>(Entity entity) -> Health") && has(get, "zero value when the entity has none"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 10, 11, ""), "World.Set<Health>(Entity entity, Health value)"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 8, 28, ""), "component Health"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/definition", 8, 28, ""), "\"start\":{\"line\":0,\"character\":10}"));
    const char *hints = request_at("file:///test.purr", "textDocument/inlayHint", 0, 0,
                                   "\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":20,\"character\":0}}");
    PURR_CHECK(has(hints, "{\"position\":{\"line\":8,\"character\":13},\"label\":\": Health\""));

    PURR_CHECK(has(format_reply(game), "\"result\":[]"));
    static const char messy[] = WORLD_GAME "system Heal(Healer healer,mut World world)\n{\n"
                                           "var h=world.Get <Health> (healer.patient);\n"
                                           "if(h.value<3&&world.Get<Health>(healer.patient).value>(2))return;\n"
                                           "world.Set< Health >(healer.patient,h);\n}\n";
    format_reply(messy);
    const char *tidy = apply_reply(messy, NULL);
    PURR_CHECK(has(tidy, "    var h = world.Get<Health>(healer.patient);\n"));
    PURR_CHECK(has(tidy, "    if (h.value < 3 && world.Get<Health>(healer.patient).value > (2)) return;\n"));
    PURR_CHECK(has(tidy, "    world.Set<Health>(healer.patient, h);\n"));

    // Semantic tokens: World a built-in type (1, defaultLibrary 8), Get a built-in method (10), Health a struct (2)
    open_document("component Health { int value; }\nscene Main { }\nsystem S(World world, with Health)\n{\n"
                  "    var h = world.Get<Health>(this);\n}\n");
    const char *tokens = request("textDocument/semanticTokens/full");
    PURR_CHECK(has(tokens, "0,2,5,1,8,0,6,5,5,3,0,12,6,2,0,"));
    PURR_CHECK(has(tokens, "0,4,5,5,2,0,6,3,10,8,0,4,6,2,0,0,8,4,11,0"));

    const char *methods = complete(WORLD_GAME "system Heal(Healer healer, mut World world)\n{\n    world.$\n}\n");
    PURR_CHECK(offers(methods, "Get") && offers(methods, "Has") && offers(methods, "Set"));
    PURR_CHECK(has(methods, "World.Get<T>(Entity entity) -> T") && has(methods, "Get<$1>($2)"));
    const char *components = complete(WORLD_GAME "system Heal(Healer healer, mut World world)\n{\n    var h = world.Get<$\n}\n");
    PURR_CHECK(offers(components, "Health") && offers(components, "Healer") && !offers(components, "Score"));
    PURR_CHECK(offers(complete(WORLD_GAME "system Heal(Healer healer, mut World world)\n{\n    var h = world.Get<He$\n}\n"),
                      "Health"));
    const char *types = complete(WORLD_GAME "system Heal(Healer healer, $)\n{\n}\n");
    PURR_CHECK(offers(types, "World") && !offers(types, "lookup"));
    PURR_CHECK(offers(complete(WORLD_GAME "system Heal(Healer healer, mut $)\n{\n}\n"), "World"));
    PURR_CHECK(offers(complete(WORLD_GAME "system Heal(Healer healer, World $)\n{\n}\n"), "world"));
    static const char local[] = "component Health { int value; }\ncomponent Spark { int life; }\nlocal event Tap { }\n"
                                "scene Main { }\n";
    char text[1024];
    snprintf(text, sizeof text, "%slocal event(Tap) OnTap(World world, with local Spark)\n{\n    var s = world.Get<$\n}\n", local);
    const char *locals = complete(text);
    PURR_CHECK(offers(locals, "Spark") && offers(locals, "Health"));
    snprintf(text, sizeof text, "%sview Show(World world, with local Spark)\n{\n    var s = world.Get<$\n}\n", local);
    const char *both = complete(text);
    PURR_CHECK(offers(both, "Spark") && offers(both, "Health"));

    open_document(WORLD_GAME "system Heal(Healer healer, mut World world)\n{\n    world.Set<Health>(healer.patient, $\n}\n");
    const char *set = request("textDocument/signatureHelp");
    PURR_CHECK(has(set, "World.Set<Health>(Entity entity, Health value)") && has(set, "\"activeParameter\":1"));
    open_document(WORLD_GAME "system Heal(Healer healer, World world)\n{\n    var h = world.Get<Health>($);\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "World.Get<Health>(Entity entity) -> Health"));

    open_document(WORLD_GAME "system Heal(Healer healer, mut World world)\n{\n"
                             "    if (!world.Has<Health>(healer.patient)) return;\n"
                             "    mut var h = world.Get<Hea$lth>(healer.patient);\n"
                             "    h.value += 1;\n"
                             "    world.Set<Health>(healer.patient, h);\n}\n"
                             "system Watch(Healer healer, World world)\n{\n"
                             "    if (world.Has<Health>(healer.patient)) return;\n}\n");
    PURR_CHECK(count(request_with("textDocument/references", "\"context\":{\"includeDeclaration\":true}"), "\"uri\"") == 6);
    request_with("textDocument/rename", "\"newName\":\"Hp\"");
    const char *renamed = apply_reply(game, "file:///test.purr");
    PURR_CHECK(has(renamed, "world.Has<Hp>(healer.patient)") && has(renamed, "world.Get<Hp>(healer.patient)"));
    PURR_CHECK(has(renamed, "world.Set<Hp>(healer.patient, h)") && !has(renamed, "Health"));
    char copy[8192];
    snprintf(copy, sizeof copy, "%s", renamed);
    open_document(copy);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    open_document(WORLD_GAME "system Count(mut Sco$re score) { score.total = 1; }\n");
    PURR_CHECK(has(request_with("textDocument/rename", "\"newName\":\"World\""), "'World' is built into the engine"));

    open_document(WORLD_GAME "system Heal(Healer healer, World world)\n{\n"
                             "    world.Set<Health>(healer.patient, Health { value = 1 });\n}\n");
    PURR_CHECK(has(last_sent(), "'world' is read-only") && has(last_sent(), "declare the parameter as 'mut World world'"));
    const char *add_mut = actions_at(7);
    PURR_CHECK(has(add_mut, "Declare 'world' as mut") && has(add_mut, "\"newText\":\"mut \""));
    PURR_CHECK(has(add_mut, "\"start\":{\"line\":5,\"character\":27}"));
    open_document(WORLD_GAME "system Heal(Healer healer, mut World world)\n{\n"
                             "    if (world.Has<Health>(healer.patient)) return;\n}\n"
                             "system Idle(Healer healer, World world)\n{\n    if (healer.patient == this) return;\n}\n");
    PURR_CHECK(has(last_sent(), "'world' is 'mut' but never calls Set or Edit") && has(last_sent(), "'world' is never used"));
    PURR_CHECK(count(last_sent(), "\"tags\":[1]") == 2);
    const char *remove_mut = actions_at(5);
    PURR_CHECK(has(remove_mut, "Remove 'mut' from 'world'") && has(remove_mut, "\"newText\":\"\""));
    PURR_CHECK(has(remove_mut, "\"start\":{\"line\":5,\"character\":27}"));

    open_document(WORLD_GAME "system Heal(Healer healer, lookup Health health)\n{\n}\n");
    PURR_CHECK(has(last_sent(), "'lookup' parameters no longer exist") && has(last_sent(), "world.Get<Health>(entity)"));
    open_document(WORLD_GAME "system Heal(Healer healer, World world)\n{\n    var h = world.Get<Helth>(healer.patient);\n}\n");
    PURR_CHECK(has(last_sent(), "unknown component 'Helth'") && has(actions_at(7), "Change to 'Health'"));
}

// Transform.position of a system's own entities reads the Transforms above them, and no other entity's: the hover
// and the lenses name the archetypes those can be in, the writer it waits for by them, and for a system kept on
// one thread which of its own entities can be under which. It isn't said to read any entity's Transform.
PURR_TEST(lsp_position_above)
{
    start();
    static const char game[] = "component Hull { float3 velocity; }\n"
                               "component Turret { float3 at; }\n"
                               "component Link { float3 at; }\n"
                               "scene Main { }\n"
                               "event(EarlySpawned) Setup(with Main)\n{\n"
                               "    var hull = Spawn(Transform, Hull { });\n"
                               "    var turret = Spawn(Transform, Turret { });\n"
                               "    turret.SetParent(hull);\n"
                               "    var root = Spawn(Transform, Link { });\n"
                               "    var link = Spawn(Transform, Link { });\n"
                               "    link.SetParent(root);\n}\n"
                               "system MoveHulls(mut Transform transform, Hull hull, Time time)\n{\n"
                               "    transform.localPosition += hull.velocity * time.dt;\n}\n"
                               "system Aim(mut Transform transform, mut Turret turret)\n{\n"
                               "    transform.position = transform.position + float3(0, 1, 0);\n"
                               "    turret.at = transform.position;\n}\n"
                               "system Swing(mut Transform transform, mut Link link)\n{\n"
                               "    transform.position = transform.position + float3(0, 1, 0);\n"
                               "    link.at = transform.position;\n}\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    const char *lenses = request("textDocument/codeLens");
    PURR_CHECK(has(lenses, "after MoveHulls: it writes Transform.localPosition, which this reads through position: "
                           "a (Hull, Transform) can be above an entity this runs for"));
    PURR_CHECK(has(lenses, "on one thread: it changes Transform, and its entities can be under one another, where "
                           "position of the one below reads it (give the ones below a component of their own, "
                           "and a system for each kind would run across threads): a (Link, Transform) can be "
                           "under a (Link, Transform), by the parent given here"));
    PURR_CHECK(!has(lenses, "World: reads Transform"));
    const char *aim = request_at("file:///test.purr", "textDocument/hover", 17, 8, "");
    PURR_CHECK(has(aim, "`position` reads the `Transform` of the entities above its own, which can be (`Hull`, `Transform`): "
                        "one of its own is given a parent (line 9)."));
    PURR_CHECK(has(aim, "it writes `Transform.localPosition`, which this reads through `position`: "
                        "a (`Hull`, `Transform`) can be above an entity this runs for"));
    PURR_CHECK(has(aim, "Its entities can run across threads.") && !has(aim, "any entity's"));
    const char *swing = request_at("file:///test.purr", "textDocument/hover", 22, 8, "");
    PURR_CHECK(has(swing, "which can be (`Link`, `Transform`): one of its own is given a parent (line 12)."));
    PURR_CHECK(has(swing, "on one thread: it changes `Transform`, and its entities can be under one another, where "
                          "`position` of the one below reads it (give the ones below a component of their own, "
                          "and a system for each kind would run across threads): a (`Link`, `Transform`) can "
                          "be under a (`Link`, `Transform`), by the parent given here (line 12)."));
    PURR_CHECK(has(swing, "It doesn't wait for any system.") && !has(swing, "any entity's"));
}

// ---------------------------------------------------------------------------
// Reading ahead: changes wait to be analysed together, and cancelled requests
// aren't worked out (as main.c runs the server)

static void change_document(const char *text)
{
    jbuf b = {0};
    jb_put(&b, "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didChange\",\"params\":{\"textDocument\":"
               "{\"uri\":\"file:///test.purr\",\"version\":2},\"contentChanges\":[{\"text\":");
    jb_string(&b, text);
    jb_put(&b, "}]}}");
    handle(b.data);
    jb_free(&b);
}

PURR_TEST(lsp_changes_wait_to_be_analysed_together)
{
    start();
    server.defer = true;
    open_document(GAME_TYPES "system Move(mut Body body)\n{\n    body.pos = 1;\n}\n");
    PURR_CHECK(sent_count == 0);
    change_document(GAME_TYPES "system Move(mut Body body)\n{\n    body.spin = 1;\n}\n");
    PURR_CHECK(sent_count == 0);
    lsp_settle(&server);
    PURR_CHECK(sent_count == 1);
    PURR_CHECK(has(last_sent(), "\"method\":\"textDocument/publishDiagnostics\""));
    PURR_CHECK(has(last_sent(), "Body has no field 'spin'"));
    PURR_CHECK(!has(last_sent(), "Body has no field 'pos'"));
    clear_sent();
    lsp_settle(&server);
    PURR_CHECK(sent_count == 0);

    change_document(GAME_TYPES "system Move(mut Body body)\n{\n    body.position.x = 1;\n}\n");
    PURR_CHECK(sent_count == 0);
    cursor_line = 24;
    cursor_character = 6;
    const char *reply = request("textDocument/hover");
    PURR_CHECK(sent_count == 2);
    PURR_CHECK(has(sent[0], "\"method\":\"textDocument/publishDiagnostics\"") && has(sent[0], "\"diagnostics\":[]"));
    PURR_CHECK(has(reply, "\"id\":7") && has(reply, "\"result\""));
    clear_sent();
    lsp_settle(&server);
    PURR_CHECK(sent_count == 0);

    change_document(GAME_TYPES "system Move(mut Body body)\n{\n    body.pos = 1;\n}\n");
    PURR_CHECK(sent_count == 0 && server.unsettled_count == 1);
    handle("{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didClose\",\"params\":{\"textDocument\":"
           "{\"uri\":\"file:///test.purr\"}}}");
    PURR_CHECK(server.unsettled_count == 0);
    PURR_CHECK(sent_count == 2 && has(sent[0], "Body has no field 'pos'") && has(sent[1], "\"diagnostics\":[]"));
}

// A game of many components has its sets of them in the analysis' memory, which each change lets go of, and what a
// request makes of it goes as it's answered: the same questions have the same answers after both
PURR_TEST(lsp_a_game_of_many_components)
{
    start();
    open_document("component First { int value; }\n");
    jbuf text = {0};
    for (int i = 0; i < 1000; i++) {
        char line[64];
        snprintf(line, sizeof line, "component Kind%d { int value; }\n", i);
        jb_put(&text, line);
    }
    jb_put(&text, "scene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Kind3, Kind990 { value = 2 }); Spawn(Kind990); }\n"
                  "system Move(mut Kind990 kind, without Kind3)\n{\n    kind.value += 1;\n    this.Add(Kind700);\n}\n");
    static const char *const asked[] = {"textDocument/hover", "textDocument/codeLens", "textDocument/references", "textDocument/completion"};
    char *first[sizeof asked / sizeof asked[0]] = {0};
    for (int round = 0; round < 3; round++) {
        clear_sent();
        change_document(text.data);
        PURR_CHECK(has(last_sent(), "publishDiagnostics") && !has(last_sent(), "\"severity\":1"));
        cursor_line = 1002; // The system's name
        cursor_character = 9;
        for (size_t i = 0; i < sizeof asked / sizeof asked[0]; i++) {
            const char *reply = request(asked[i]);
            if (round == 0) {
                first[i] = malloc(strlen(reply) + 1);
                strcpy(first[i], reply);
            }
            PURR_CHECK(has(reply, "\"result\"") && strcmp(reply, first[i]) == 0);
        }
        PURR_CHECK(has(first[0], "Kind990"));
    }
    for (size_t i = 0; i < sizeof asked / sizeof asked[0]; i++) free(first[i]);
    jb_free(&text);
    clear_sent();
    lsp_free(&server);
}

PURR_TEST(lsp_cancelled_requests_are_skipped)
{
    start();
    open_document(GAME_TYPES "system Move(mut Body body)\n{\n    body.position.x = 1;\n}\n");
    static const char hover[] =
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"textDocument/hover\",\"params\":{\"textDocument\":"
        "{\"uri\":\"file:///test.purr\"},\"position\":{\"line\":24,\"character\":6}}}";
    static const char named[] =
        "{\"jsonrpc\":\"2.0\",\"id\":\"h-7\",\"method\":\"textDocument/hover\",\"params\":{\"textDocument\":"
        "{\"uri\":\"file:///test.purr\"},\"position\":{\"line\":24,\"character\":6}}}";
    static const char cancel_7[] = "{\"jsonrpc\":\"2.0\",\"method\":\"$/cancelRequest\",\"params\":{\"id\":7}}";
    static const char cancel_8[] = "{\"jsonrpc\":\"2.0\",\"method\":\"$/cancelRequest\",\"params\":{\"id\":8}}";
    static const char cancel_named[] = "{\"jsonrpc\":\"2.0\",\"method\":\"$/cancelRequest\",\"params\":{\"id\":\"h-7\"}}";
    static const char unrelated[] = "{\"jsonrpc\":\"2.0\",\"method\":\"$/setTrace\",\"params\":{\"value\":\"off\"}}";

    clear_sent();
    lsp_handle_ahead(&server, hover, strlen(hover), NULL, 0);
    PURR_CHECK(sent_count == 1 && has(last_sent(), "\"id\":7") && has(last_sent(), "\"result\""));
    const lsp_message others[] = {{unrelated, strlen(unrelated)}, {cancel_8, strlen(cancel_8)}, {cancel_named, strlen(cancel_named)}};
    clear_sent();
    lsp_handle_ahead(&server, hover, strlen(hover), others, 3);
    PURR_CHECK(sent_count == 1 && has(last_sent(), "\"id\":7") && has(last_sent(), "\"result\""));

    const lsp_message later[] = {{unrelated, strlen(unrelated)}, {cancel_7, strlen(cancel_7)}};
    clear_sent();
    lsp_handle_ahead(&server, hover, strlen(hover), later, 2);
    PURR_CHECK(sent_count == 1 && has(last_sent(), "\"id\":7") && has(last_sent(), "\"code\":-32800"));
    PURR_CHECK(!has(last_sent(), "\"result\""));

    clear_sent();
    lsp_handle_ahead(&server, named, strlen(named), others, 3);
    PURR_CHECK(sent_count == 1 && has(last_sent(), "\"id\":\"h-7\"") && has(last_sent(), "\"code\":-32800"));
    clear_sent();
    lsp_handle_ahead(&server, named, strlen(named), later, 2);
    PURR_CHECK(sent_count == 1 && has(last_sent(), "\"id\":\"h-7\"") && has(last_sent(), "\"result\""));

    clear_sent();
    lsp_handle_ahead(&server, cancel_7, strlen(cancel_7), later, 2);
    PURR_CHECK(sent_count == 0);
}

#define QUERY_TYPES \
    "component Body { float2 position; }\n" \
    "component Fighter { int health; }\n" \
    "component Ghost { }\n" \
    "component Bullet { }\n" \
    "singleton Score { int value; }\n" \
    "scene Main { }\n" \
    "event(EarlySpawned) Setup(with Main) { Spawn(Body, Fighter); Spawn(Body, Bullet); }\n"

PURR_TEST(lsp_query_local_fields)
{
    start();
#define LOCAL_QUERY "component Body { int health; local int flash; }\nscene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Body); }\n"
    PURR_CHECK(offers(complete(LOCAL_QUERY "view Show(query ($) bodies) { }\n"), "mut"));
    PURR_CHECK(!offers(complete(LOCAL_QUERY "system Update(query ($) bodies) { }\n"), "mut"));
    PURR_CHECK(offers(complete(LOCAL_QUERY "void Read(query ($) bodies) { }\n"), "mut"));
    PURR_CHECK(offers(complete(LOCAL_QUERY "local event(Shown) Show(query ($) bodies) { }\n"), "mut"));
    PURR_CHECK(offers(complete(LOCAL_QUERY "view Show(query (mut $) bodies) { }\n"), "Body"));
    const char *members = complete(LOCAL_QUERY "view Show(query (Body body) bodies) { foreach (var row in bodies) Debug.Assert(row.body.$ >= 0); }\n");
    PURR_CHECK(offers(members, "flash") && offers(members, "health"));
    PURR_CHECK(offers(complete(LOCAL_QUERY "struct Tool { int Read(query (Body body) rows) { mut var n = 0; foreach (var row in rows) n += row.body.$; return n; } }\n"), "flash"));
    open_document(LOCAL_QUERY "view Show(query (mut Body bo$dy) bodies) { foreach (var row in bodies) row.body.flash += 1; }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "can write those local fields"));
    open_document(LOCAL_QUERY "view Show(query (mut Body body) bodies) { foreach (var row in bodies) row.body.health = 0; }\n");
    PURR_CHECK(has(last_sent(), "query row 'row' is read-only"));
#undef LOCAL_QUERY
}

PURR_TEST(lsp_entity_query_members_and_headers)
{
    start();
    const char *header = complete(QUERY_TYPES "system Hits(Body shot, $) { }\n");
    PURR_CHECK(offers(header, "query"));
    PURR_CHECK(has(header, "query (${1:Component} ${2:value}) ${3:entities}"));
    PURR_CHECK(offers(complete(QUERY_TYPES "view Show($) { }\n"), "query"));
    PURR_CHECK(offers(complete(QUERY_TYPES "event Hit { int damage; }\nlocal event(Hit hit) Show($) { }\n"), "query"));
    PURR_CHECK(offers(complete(QUERY_TYPES "event(EarlySpawned) OnSpawn($) { }\n"), "query"));
    PURR_CHECK(offers(complete(QUERY_TYPES "command() InspectAll($) { }\n"), "query"));
    PURR_CHECK(!offers(complete(QUERY_TYPES "async event(EarlySpawned) OnSpawn($) { }\n"), "query"));

    const char *bindings = complete(QUERY_TYPES "system Hits(Body shot, query ($) fighters) { }\n");
    PURR_CHECK(offers(bindings, "Body") && offers(bindings, "Fighter"));
    PURR_CHECK(offers(bindings, "with") && offers(bindings, "without"));
    PURR_CHECK(!offers(bindings, "mut") && !offers(bindings, "Score") && !offers(bindings, "World"));
    PURR_CHECK(offers(complete(QUERY_TYPES "system Hits(query (Body $) fighters) { }\n"), "body"));
    const char *filters = complete(QUERY_TYPES "system Hits(query (Body body, without $) fighters) { }\n");
    PURR_CHECK(offers(filters, "Ghost") && !offers(filters, "ownership") && !offers(filters, "Score"));

    const char *rows = complete(QUERY_TYPES "system Hits(query (Body body, Fighter stats, without Ghost) fighters)\n{\n"
                                          "    foreach (var fighter in fighters) { var value = fighter.$; }\n}\n");
    PURR_CHECK(offers(rows, "entity") && offers(rows, "body") && offers(rows, "stats"));
    PURR_CHECK(!offers(rows, "position") && !offers(rows, "health"));
    PURR_CHECK(has(rows, "Read-only component data from this query row"));
    const char *fields = complete(QUERY_TYPES "system Hits(query (Body body, with Fighter) fighters)\n{\n"
                                            "    foreach (var fighter in fighters) { var value = fighter.body.$; }\n}\n");
    PURR_CHECK(offers(fields, "position"));
    const char *braceless = complete(QUERY_TYPES "system Hits(query (Body body) fighters)\n{\n"
                                               "    foreach (var fighter in fighters) Debug.Log(fighter.$\n}\n");
    PURR_CHECK(offers(braceless, "entity") && offers(braceless, "body"));
}

PURR_TEST(lsp_entity_query_in_helpers)
{
    start();
    PURR_CHECK(offers(complete(QUERY_TYPES "float Total($) { return 0; }\n"), "query"));
    PURR_CHECK(!offers(complete(QUERY_TYPES "async void Total($) { }\n"), "query"));
    PURR_CHECK(!offers(complete(QUERY_TYPES "extern float Total($);\n"), "query"));
    const char *bindings = complete(QUERY_TYPES "float Total(query ($) bodies) { return 0; }\n");
    PURR_CHECK(offers(bindings, "Body") && offers(bindings, "with") && offers(bindings, "without"));
    PURR_CHECK(offers(bindings, "mut") && !offers(bindings, "verified") && !offers(bindings, "Score"));
    const char *rows = complete(QUERY_TYPES "float Total(query (Body body) bodies)\n{\n"
        "    foreach (var row in bodies) { var x = row.$; }\n    return 0;\n}\n");
    PURR_CHECK(offers(rows, "entity") && offers(rows, "body"));
    open_document(QUERY_TYPES
        "float Total(query (Body body) bodies)\n"
        "{ mut var x = 0.0; foreach (var row in bodies) x += row.body.position.x; return x; }\n"
        "system Count(mut Score score, query (Body other, with Fighter) bodies)\n"
        "{ score.value = int(Total(bodies)); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 7, 32, ""), "query passed in by the caller"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 7, 32, ""), "extra ones are allowed"));
    const char *args = complete(QUERY_TYPES
        "float Total(query (Body body) values) { return 0; }\n"
        "system Count(query (Body body) bodies) { Total($); }\n");
    PURR_CHECK(offers(args, "bodies"));
}

PURR_TEST(lsp_entity_query_in_match_handlers)
{
    start();
    const char *bindings = complete(QUERY_TYPES "event(EarlySpawned) Inspect(query ($) bodies) { }\n");
    PURR_CHECK(offers(bindings, "Body") && offers(bindings, "with") && offers(bindings, "without"));
    PURR_CHECK(!offers(bindings, "mut") && !offers(bindings, "verified") && !offers(bindings, "Score"));
    const char *rows = complete(QUERY_TYPES
        "command() InspectAll(query (Body body) bodies, PlayerID sender)\n{\n"
        "    foreach (var row in bodies) Debug.Log(row.$);\n}\n");
    PURR_CHECK(offers(rows, "entity") && offers(rows, "body"));
    open_document(QUERY_TYPES
        "event Scan { }\n"
        "system ScanNow() { Send(Scan); }\n"
        "event(Scan) Inspect(query (Body body) bodies)\n"
        "{ foreach (var row in bodies) Debug.Assert(row.body.position.x >= 0); }\n"
        "command() InspectAll(query (Body body) bodies, PlayerID sender)\n"
        "{ foreach (var row in bodies) Debug.Assert(row.body.position.x >= 0); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *event_query = request_at("file:///test.purr", "textDocument/hover", 9, 40, "");
    PURR_CHECK(has(event_query, "the match as it is when this handler runs"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 11, 41, ""),
                   "the match as it is when this handler runs"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 9, 13, ""),
                   "Through its queries, it reads any entity's `Body`"));
    PURR_CHECK(count(request("textDocument/codeLens"), "Query: reads Body") == 2);
}

// A view's and a local handler's query: completion and editor information, as for a system's.
PURR_TEST(lsp_entity_query_in_views_and_local_handlers)
{
    start();
    const char *bindings = complete(QUERY_TYPES "view Show(query ($) fighters) { }\n");
    PURR_CHECK(offers(bindings, "Body") && offers(bindings, "with") && offers(bindings, "verified"));
    PURR_CHECK(offers(bindings, "mut") && !offers(bindings, "Score") && !offers(bindings, "World"));
    PURR_CHECK(!offers(complete(QUERY_TYPES "system Hits(query ($) fighters) { }\n"), "verified"));
    PURR_CHECK(offers(complete(QUERY_TYPES "view Show(query (Body body, with $) fighters) { }\n"), "verified"));
    const char *confirmed = complete(QUERY_TYPES "component Spark { int value; }\n"
                                                 "view Show(query (verified $) fighters) { }\n");
    PURR_CHECK(offers(confirmed, "Body") && offers(confirmed, "Spark") && !offers(confirmed, "Score"));
    const char *rows = complete(QUERY_TYPES "view Show(query (Body body, verified Fighter sure) fighters)\n{\n"
                                          "    foreach (var fighter in fighters) { var value = fighter.$; }\n}\n");
    PURR_CHECK(offers(rows, "entity") && offers(rows, "body") && offers(rows, "sure"));

    static const char game[] = QUERY_TYPES
        "local singleton Seen { float x; int health; }\n"
        "event Hit { int damage; }\n"
        "system Strike(with Fighter) { this.Send(Hit { damage = 1 }); }\n"
        "view Show(Body shot, mut Seen seen, query (Body body, verified Fighter sure) fighters)\n{\n"
        "    foreach (var fighter in fighters)\n    {\n"
        "        seen.x = fighter.body.position.x + shot.position.x;\n"
        "        seen.health = fighter.sure.health;\n"
        "    }\n}\n"
        "local event(Hit hit) Heard(mut Seen seen, query (Body body, with Fighter) fighters)\n{\n"
        "    foreach (var fighter in fighters) seen.x = fighter.body.position.x + hit.damage;\n}\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *query = request_at("file:///test.purr", "textDocument/hover", 10, 79, "");
    PURR_CHECK(has(query, "second set of entities, separate from the one this view runs for"));
    PURR_CHECK(has(query, "also exist in the server's confirmed world"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 10, 72, ""), "As of the last tick the server confirmed"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 10, 56, ""),
                   "The query goes through the view's entities that also exist in the confirmed world"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 10, 6, ""),
                   "Through its queries, it reads any entity's `Body` and `Fighter`"));
    const char *lenses = request("textDocument/codeLens");
    PURR_CHECK(has(lenses, "Query: reads Body and Fighter"));
    PURR_CHECK(has(lenses, "hears Hit at the start of a frame") && count(lenses, "Query: reads Body") == 2);
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 18, 76, ""),
                   "Its rows show the match as the tick that sent the event left it"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 18, 23, ""), "Through its queries, it reads any entity's `Body`"));

    open_document(QUERY_TYPES "component Spark { int value; }\nlocal singleton Seen { float x; }\n"
                  "view Show(mut Seen seen, query (Body body) bodies, query (local Spark spark) sparks)\n{\n"
                  "    foreach (var row in bodies) seen.x += row.body.position.x;\n"
                  "    foreach (var row in sparks) seen.x += row.spark.value;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 9, 45, ""), "blended between the last two ticks"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 9, 78, ""), "this machine's own entities"));
    open_document(QUERY_TYPES "view Show(query (mut Body body) bodies)\n{\n"
                  "    foreach (var row in bodies) Debug.Log($\"{row.body.position.x}\");\n}\n");
    PURR_CHECK(has(last_sent(), "a 'mut' query binding can only change local fields"));
}

PURR_TEST(lsp_entity_query_symbols)
{
    start();
    static const char game[] = QUERY_TYPES
        "system Hits(Body shot, with Bullet, query (Body body, Fighter stats, without Ghost) fighters)\n{\n"
        "    foreach (var fighter in fighters)\n    {\n"
        "        var value = fighter.body.position + shot.position;\n"
        "        var target = fighter.entity;\n"
        "        if (fighter.stats.health == 0 && target != this && value.x > 1) return;\n"
        "    }\n}\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 7, 8, ""),
                   "query (Body body, Fighter stats, without Ghost) fighters"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 9, 32, ""), "second set of entities"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 11, 29, ""), "Read-only match data from this query row"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/hover", 12, 30, ""), "entity matched by this query row, read-only"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/definition", 11, 29, ""),
                   "\"start\":{\"line\":7,\"character\":48}"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/typeDefinition", 11, 29, ""),
                   "\"start\":{\"line\":0,\"character\":10}"));
    const char *refs = request_at("file:///test.purr", "textDocument/references", 7, 48,
                                  "\"context\":{\"includeDeclaration\":true}");
    PURR_CHECK(count(refs, "\"uri\":\"file:///test.purr\"") == 2);
    request_at("file:///test.purr", "textDocument/rename", 11, 29, "\"newName\":\"shape\"");
    const char *renamed = apply_reply(game, "file:///test.purr");
    PURR_CHECK(has(renamed, "query (Body shape, Fighter stats, without Ghost) fighters"));
    PURR_CHECK(has(renamed, "fighter.shape.position") && has(renamed, "Body shot"));
    PURR_CHECK(!has(renamed, "fighter.body"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/rename", 11, 29, "\"newName\":\"entity\""),
                   "already declared there"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/prepareRename", 12, 30, ""),
                   "Built-in names can't be renamed"));

    request_at("file:///test.purr", "textDocument/rename", 7, 43, "\"newName\":\"Hull\"");
    renamed = apply_reply(game, "file:///test.purr");
    PURR_CHECK(has(renamed, "component Hull") && has(renamed, "query (Hull body"));
    PURR_CHECK(has(renamed, "Hull shot") && !has(renamed, "Body"));

    open_document(QUERY_TYPES "system Hits(query (Body body) fighters)\n{\n"
                  "    foreach (var fighter in fighters) fighter.body.position.x = 1;\n}\n");
    PURR_CHECK(has(last_sent(), "query row 'fighter' is read-only"));
}

PURR_TEST(lsp_entity_query_format_tokens_and_schedule)
{
    start();
    static const char messy[] = QUERY_TYPES "system Hits(Body shot,query(Body body,with Fighter,without Ghost) fighters)\n{\n"
        "foreach(var fighter in fighters)\n{\nvar value=fighter.body.position+shot.position;\n"
        "if(value.x>1&&fighter.entity!=this)return;\n}\n}\n";
    format_reply(messy);
    const char *tidy = apply_reply(messy, NULL);
    PURR_CHECK(has(tidy, "system Hits(Body shot, query (Body body, with Fighter, without Ghost) fighters)"));
    PURR_CHECK(has(tidy, "    foreach (var fighter in fighters)\n    {\n"));
    char again[8192];
    snprintf(again, sizeof again, "%s", tidy);
    PURR_CHECK(has(format_reply(again), "\"result\":[]"));

    open_document("component Body { int value; }\nscene Main { }\n"
                  "system S(query (Body body) candidates) { foreach (var row in candidates) { var x = row.body.value; } }\n");
    const char *tokens = request("textDocument/semanticTokens/full");
    PURR_CHECK(has(tokens, "0,2,5,11,0,0,7,4,2,0,0,5,4,5,3,0,6,10,5,3")); // query, Body, body, candidates
    PURR_CHECK(has(tokens, "0,4,4,7,2")); // row.body: a readonly property

    open_document(QUERY_TYPES "system Move(mut Body body, with Fighter) { body.position.x += 1; }\n"
                  "system Hits(Body shot, with Bullet, query (Body body, with Fighter) fighters)\n{\n"
                  "    foreach (var fighter in fighters) { var value = fighter.body.position + shot.position; if (value.x > 1) return; }\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/codeLens"), "Query: reads Body"));
    const char *hover = request_at("file:///test.purr", "textDocument/hover", 8, 8, "");
    PURR_CHECK(has(hover, "Through its queries, it reads any entity's `Body`"));
    PURR_CHECK(has(hover, "`Move`: it writes `Body`, which this reads"));

    open_document(QUERY_TYPES "system Rewrite(query (Body body, with Fighter) fighters, mut World world)\n{\n"
                  "    foreach (var fighter in fighters)\n    {\n"
                  "        mut var next = fighter.body;\n"
                  "        next.position.x += 1;\n"
                  "        world.Set<Body>(fighter.entity, next);\n"
                  "    }\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/codeLens"), "World/query: reads Body; writes Body"));
    const char *alias = request_at("file:///test.purr", "textDocument/hover", 7, 8, "");
    PURR_CHECK(has(alias, "Through its `World` and queries, it reads any entity's `Body` and writes any entity's `Body`"));
}

PURR_TEST(lsp_entity_query_every_prefix_is_safe)
{
    start();
    static const char program[] = QUERY_TYPES
        "system Hits(Body shot, query (Body body, Fighter stats, without Ghost) fighters)\n{\n"
        "    foreach (var fighter in fighters)\n    {\n"
        "        var value = fighter.body.position + shot.position;\n"
        "        if (fighter.stats.health == 0 && fighter.entity != this && value.x > 1) return;\n"
        "    }\n}\n"
        "system Filter(query (with Fighter, without Ghost) fighters)\n{\n"
        "    foreach (var fighter in fighters) fighter.entity.Destroy();\n}\n";
    type_out(program, strlen(QUERY_TYPES));
}

PURR_TEST(lsp_entity_query_unused_bindings)
{
    start();
    static const char game[] = QUERY_TYPES "system Filter(query (Body body, with Fighter) fighters)\n{\n"
        "    foreach (var fighter in fighters) fighter.entity.Destroy();\n}\n";
    open_document(game);
    PURR_CHECK(has(last_sent(), "'body' is never used") && has(last_sent(), "\"tags\":[1]"));
    request_at("file:///test.purr", "textDocument/codeAction", 7, 26,
               "\"range\":{\"start\":{\"line\":7,\"character\":0},\"end\":{\"line\":7,\"character\":72}},"
               "\"context\":{\"diagnostics\":[]}");
    PURR_CHECK(has(last_sent(), "Only require it: 'with Body'"));
    const json *reply = json_parse(last_sent(), strlen(last_sent()));
    const json *actions = json_get(reply, "result");
    bool found = false;
    for (int i = 0; actions && i < actions->count; i++) {
        const json *edits = json_path(actions->items[i], "edit", "changes", "file:///test.purr", NULL);
        char text[8192];
        snprintf(text, sizeof text, "%s", game);
        if (edits && edits->kind == JSON_ARRAY) apply_edits(text, sizeof text, edits);
        found |= has(text, "query (with Body, with Fighter) fighters");
    }
    json_release();
    PURR_CHECK(found);
}

// Random: a generator's methods, Random(seed), and its rolls and the match's seed on the type.
PURR_TEST(lsp_random)
{
    start();
#define DICE "component Dice\n{\n    Random random;\n    int last;\n}\nscene Main { }\n"
    const char *methods = complete(DICE "system Roll(mut Dice dice)\n{\n    dice.last = dice.random.$\n}\n");
    PURR_CHECK(offers(methods, "NextInt") && offers(methods, "NextFloat") && offers(methods, "NextBool"));
    PURR_CHECK(offers(methods, "NextFloat2Direction") && offers(methods, "NextQuaternionRotation") && offers(methods, "state"));
    PURR_CHECK(has(methods, "Random.NextInt() -> int") && has(methods, "A random int from 0 to 2147483647"));
    PURR_CHECK(!offers(methods, "NextState") && !offers(methods, "Dot"));

    open_document(DICE "system Roll(mut Dice dice)\n{\n    dice.last = dice.random.Next$Int(1, 7);\n}\n");
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "Random.NextInt(int min, int max) -> int") && has(hover, "rolls a die"));

    open_document(DICE "system Roll(mut Dice dice)\n{\n    dice.last = dice.random.NextInt($\n}\n");
    const char *help = request("textDocument/signatureHelp");
    PURR_CHECK(has(help, "Random.NextInt(int max) -> int") && has(help, "Random.NextInt(int min, int max) -> int"));

    open_document("component Dice\n{\n    Ran$dom random;\n}\nscene Main { }\n");
    const char *type = request("textDocument/hover");
    PURR_CHECK(has(type, "struct Random") && has(type, "long state") && has(type, "A random number generator. Its state is 8 bytes"));
    open_document(DICE "system Roll(mut Dice dice)\n{\n    dice.random = Ran$dom(42);\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "A random number generator. Its state is 8 bytes"));
    open_document(DICE "system Roll(mut Dice dice)\n{\n    dice.random = Random($\n}\n");
    const char *seeded = request("textDocument/signatureHelp");
    PURR_CHECK(has(seeded, "Random(long seed)") && has(seeded, "The same seed gives the same numbers"));
    PURR_CHECK(offers(complete("component Dice\n{\n    $\n}\nscene Main { }\n"), "Random"));
    open_document(DICE "system Roll(mut Dice dice)\n{\n    dice.random.sta$te = 5;\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "The generator's whole state"));

#define DECK "singleton Deck { int top; }\nscene Main { }\n"
    const char *rolls = complete(DECK "system Roll(mut Deck deck)\n{\n    deck.top = Random.$\n}\n");
    PURR_CHECK(offers(rolls, "NextInt") && offers(rolls, "NextFloat2Direction") && offers(rolls, "seed"));
    PURR_CHECK(has(rolls, "The match's seed") && !offers(rolls, "state"));
    const char *task = complete(DECK "async void Deal(mut Deck deck)\n{\n    await Wait.Ticks(1);\n    deck.top = Random.$\n}\n");
    PURR_CHECK(offers(task, "NextInt") && offers(task, "seed"));
    const char *sample = complete("input Keys\n{\n    int luck;\n    Sample(Devices devices)\n    {\n        luck = Random.$\n    }\n}\nscene Main { }\n");
    PURR_CHECK(offers(sample, "NextInt"));
    const char *sanitize = complete("input Keys\n{\n    int luck;\n    Sanitize()\n    {\n        luck = Random.$\n    }\n}\nscene Main { }\n");
    PURR_CHECK(!offers(sanitize, "NextInt"));
    open_document(DECK "system Roll(mut Deck deck)\n{\n    deck.top = Random.Next$Int(6);\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "Random.NextInt(int max) -> int"));
    open_document(DECK "system Roll(mut Deck deck)\n{\n    deck.top = Random.NextInt($\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "Random.NextInt(int min, int max) -> int"));
    const char *time = complete("scene Main { }\nsystem Roll(Time time)\n{\n    var seed = time.$\n}\n");
    PURR_CHECK(!offers(time, "seed") && offers(time, "tick"));
    open_document(DECK "system Roll(Time time, mut Deck deck)\n{\n    deck.top = time.seed;\n}\n");
    PURR_CHECK(has(last_sent(), "the match's seed is now 'Random.seed'"));

    open_document(DICE "system Roll(Dice dice)\n{\n    dice.random.NextInt(6);\n}\n");
    PURR_CHECK(has(last_sent(), "'dice' is read-only") && has(last_sent(), "'NextInt' is a mut method"));

}

// Default values, arguments by name, and functions that share a name
#define OVERLOADS                                                                                                     \
    "scene Main { }\nsingleton Log { float total; }\nstruct Weapon { float power = 3; }\n"                            \
    "float Damage(float base, float multiplier = 1, bool crit = false) { return crit ? base * multiplier * 2 : base * multiplier; }\n" \
    "float Damage(float base, Weapon weapon) { return base + weapon.power; }\n"

PURR_TEST(lsp_overloads)
{
    start();
    open_document(OVERLOADS "system Run(mut Log log)\n{\n    log.total = Damage(10, crit: true) + Damage(1.0, Weapon { });\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    open_document(OVERLOADS "system Run(mut Log log)\n{\n    log.total = Damage(10, $\n}\n");
    const char *help = request("textDocument/signatureHelp");
    PURR_CHECK(has(help, "\"label\":\"float Damage(float base, float multiplier = 1, bool crit = false)\""));
    PURR_CHECK(has(help, "\"label\":\"float Damage(float base, Weapon weapon)\""));
    PURR_CHECK(has(help, "\"activeSignature\":0,\"activeParameter\":1"));
    PURR_CHECK(has(help, "{\"label\":[13,23]},{\"label\":[25,45]},{\"label\":[47,64]}"));
    open_document(OVERLOADS "system Run(mut Log log)\n{\n    log.total = Damage(10, crit: $\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "\"activeSignature\":0,\"activeParameter\":2"));
    open_document(OVERLOADS "system Run(mut Log log)\n{\n    log.total = Damage(10, weapon: $\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "\"activeSignature\":1,\"activeParameter\":1"));

    open_document(OVERLOADS "system Run(mut Log log)\n{\n    log.total = Dam$age(1.0, Weapon { });\n}\n");
    const char *picked = request("textDocument/hover");
    PURR_CHECK(has(picked, "float Damage(float base, Weapon weapon)") && !has(picked, "multiplier"));
    PURR_CHECK(has(request("textDocument/definition"), "\"start\":{\"line\":4,\"character\":6}"));
    open_document(OVERLOADS "system Run(mut Log log)\n{\n    log.total = Dam$age(10, crit: true);\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "float Damage(float base, float multiplier = 1, bool crit = false)"));
    PURR_CHECK(has(request("textDocument/definition"), "\"start\":{\"line\":3,\"character\":6}"));

    static const char program[] = OVERLOADS "system Run(mut Log log)\n{\n    log.total = Damage(10, crit: true);\n}\n";
    open_document(OVERLOADS "system Run(mut Log log)\n{\n    log.total = Damage(10, cr$it: true);\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "bool crit"));
    request_with("textDocument/rename", "\"newName\":\"critical\"");
    const char *renamed = apply_reply(program, "file:///test.purr");
    PURR_CHECK(has(renamed, "bool critical = false) { return critical ? base"));
    PURR_CHECK(has(renamed, "Damage(10, critical: true)"));

    open_document(OVERLOADS "system Run(mut Log log)\n{\n    log.total = Damage(10, 2, crit: true);\n}\n");
    const char *hints = request_at("file:///test.purr", "textDocument/inlayHint", 0, 0,
                                   "\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":20,\"character\":0}}");
    PURR_CHECK(has(hints, "\"label\":\"base:\"") && has(hints, "\"label\":\"multiplier:\"") && !has(hints, "\"label\":\"crit:\""));
    open_document(OVERLOADS "system Run(mut Log log)\n{\n    log.total = Damage(10);\n}\n");
    const char *left_out = request_at("file:///test.purr", "textDocument/inlayHint", 0, 0,
                                      "\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":20,\"character\":0}}");
    PURR_CHECK(has(left_out, "\"label\":\"base:\"") && !has(left_out, "\"label\":\"multiplier:\""));

    open_document(OVERLOADS "system Run(mut Log log)\n{\n    log.total = Damage(10, crti: true);\n}\n");
    PURR_CHECK(has(last_sent(), "'Damage' has no parameter 'crti'") || has(last_sent(), "no 'Damage' takes"));

    const char *names = complete(OVERLOADS "system Run(mut Log log)\n{\n    log.total = Damage(10, $);\n}\n");
    PURR_CHECK(offers(names, "multiplier:") && offers(names, "crit:") && offers(names, "weapon:") && !offers(names, "base:"));
    PURR_CHECK(has(names, "\"detail\":\"bool crit = false\"") && offers(names, "log"));
    const char *rest = complete(OVERLOADS "system Run(mut Log log)\n{\n    log.total = Damage(10, crit: true, $);\n}\n");
    PURR_CHECK(offers(rest, "multiplier:") && !offers(rest, "crit:"));

    static const char messy[] = "scene Main { }\nsingleton Log { float total; }\n"
                                "float Scale(float value,float by=2,bool on=true)\n{\nreturn on?value*by:value;\n}\n"
                                "system Run(mut Log log)\n{\nlog.total = Scale(1,on :false,by:log.total>1?2:3);\n}\n";
    static const char expected[] = "scene Main { }\nsingleton Log { float total; }\n"
                                   "float Scale(float value, float by = 2, bool on = true)\n{\n    return on ? value * by : value;\n}\n"
                                   "system Run(mut Log log)\n{\n    log.total = Scale(1, on: false, by: log.total > 1 ? 2 : 3);\n}\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
    PURR_CHECK(has(format_reply(expected), "\"result\":[]"));
}

// The engine's own functions show what a call can leave out as a default
PURR_TEST(lsp_built_in_defaults)
{
    start();
    open_document("scene Main { }\nlocal singleton Menu { bool open; }\nview Show(Menu menu)\n{\n"
                  "    if (menu.open) Session.Open($\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "\"label\":\"Session.Open(int port = 7777)\""));
    open_document("scene Main { }\nlocal singleton Menu { bool open; }\nview Show(Menu menu)\n{\n"
                  "    if (menu.open) Session.Kick(PlayerID(1), $\n}\n");
    const char *kick = request("textDocument/signatureHelp");
    PURR_CHECK(has(kick, "Session.Kick(PlayerID player, string message = \\\"\\\")") && has(kick, "\"activeParameter\":1"));
    open_document("scene Main { }\nlocal singleton Menu { bool open; }\nview Show(Menu menu)\n{\n"
                  "    Debug.Ass$ert(menu.open);\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "Debug.Assert(bool condition, string message = \\\"\\\")"));
    open_document("scene Main { }\nview Show()\n{\n"
                  "    Debug.Assert(message: \"sound\", condition: Math.Perlin(seed: 2, point: float2(3, 4)) < 2);\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
}

// Systems that share a name: [After] writes the one it means with its parameters' types.
#define MOVES                                                                                                         \
    "scene Main { }\ncomponent Body { float x; }\ncomponent Player { }\ncomponent Enemy { }\n"                        \
    "system Move(mut Body body, with Player) { body.x += 1; }\n"                                                       \
    "system Move(mut Body body, with Enemy) { body.x -= 1; }\n"                                                        \
    "event(EarlySpawned) Setup(with Main) { Spawn(Body, Player); Spawn(Body, Enemy); }\n"

PURR_TEST(lsp_shared_names)
{
    start();
    static const char program[] = MOVES "[After(Move(Body, with Enemy))]\nsystem Settle(mut Body body) { body.x *= 0.5; }\n";
    open_document(MOVES "[After(Mo$ve(Body, with Enemy))]\nsystem Settle(mut Body body) { body.x *= 0.5; }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "system Move(mut Body body, with Enemy)"));
    PURR_CHECK(has(request("textDocument/definition"), "\"start\":{\"line\":5,\"character\":7}"));

    open_document(MOVES "[After(Move(Body, with Ene$my))]\nsystem Settle(mut Body body) { body.x *= 0.5; }\n");
    PURR_CHECK(has(request("textDocument/hover"), "component Enemy"));
    request_with("textDocument/rename", "\"newName\":\"Foe\"");
    const char *renamed = apply_reply(program, "file:///test.purr");
    PURR_CHECK(has(renamed, "component Foe { }") && has(renamed, "with Foe) { body.x -= 1; }"));
    PURR_CHECK(has(renamed, "[After(Move(Body, with Foe))]"));

    open_document(MOVES "[After(Move)]\nsystem Settle(mut Body body) { body.x *= 0.5; }\n");
    PURR_CHECK(has(last_sent(), "2 declarations share the name 'Move'") && has(last_sent(), "'Move(Body, with Player)'"));
}

// `out` parameters, as C#'s: a function's and a method's, and a map's TryGet.
#define OUT_PARAMS                                                             \
    "struct Stats\n"                                                           \
    "{\n"                                                                      \
    "    int power = 3;\n"                                                     \
    "\n"                                                                       \
    "    bool TryPower(int least, out int found)\n"                            \
    "    {\n"                                                                  \
    "        found = power;\n"                                                 \
    "        return power >= least;\n"                                         \
    "    }\n"                                                                  \
    "}\n"                                                                      \
    "\n"                                                                       \
    "bool TryHalf(int value, out int half)\n"                                  \
    "{\n"                                                                      \
    "    half = value / 2;\n"                                                  \
    "    return value % 2 == 0;\n"                                             \
    "}\n"                                                                      \
    "\n"                                                                       \
    "bool Use(int value) { return value > 0; }\n"                              \
    "singleton Tally { int total; Stats stats; Map<int, float> scores; Map<int, Stats> all; }\n" \
    "scene Main { }\n"

// A system whose first statement is on line 22
#define OUT_RUN OUT_PARAMS "system Run(mut Tally tally)\n{\n"

// Every way an argument says `out`: a local it declares (with `var`, a type or `mut`), a field the code has, nothing, or its parameter's name.
#define OUT_EVERY                                                              \
    OUT_RUN                                                                    \
    "    if (TryHalf(8, out var half)) tally.total = half;\n"                  \
    "    tally.total += half;\n"                                               \
    "    TryHalf(8, out int typed);\n"                                         \
    "    TryHalf(typed, out mut var changed);\n"                               \
    "    changed += 1;\n"                                                      \
    "    TryHalf(changed, out tally.total);\n"                                 \
    "    TryHalf(8, out _);\n"                                                 \
    "    TryHalf(value: 8, half: out var named);\n"                            \
    "    tally.stats.TryPower(named, out int _);\n"                            \
    "}\n"

static const char *all_hints(void)
{
    return request_at("file:///test.purr", "textDocument/inlayHint", 0, 0,
                      "\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":60,\"character\":0}}");
}

// The parameter where it's declared, in hovers, the outline and signatures.
PURR_TEST(lsp_out_parameters)
{
    start();
    open_document(OUT_EVERY);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    const char *param = hover_at(11, 33);
    PURR_CHECK(has(param, "out int half") && has(param, "a variable this function sets for the caller. It starts unassigned"));
    PURR_CHECK(has(param, "Write `out` before the argument: `out var half` declares the variable"));
    const char *word = hover_at(11, 25);
    PURR_CHECK(has(word, "out int half") && has(word, "sets for the caller"));
    PURR_CHECK(has(word, "\"range\":{\"start\":{\"line\":11,\"character\":24},\"end\":{\"line\":11,\"character\":27}}"));
    const char *method = hover_at(4, 38);
    PURR_CHECK(has(method, "out int found") && has(method, "`out var found` declares the variable"));
    PURR_CHECK(has(hover_at(13, 5), "out int half"));
    PURR_CHECK(has(hover_at(22, 10), "bool TryHalf(int value, out int half)"));
    PURR_CHECK(has(hover_at(30, 18), "bool TryPower(int least, out int found)"));
    PURR_CHECK(has(request("textDocument/documentSymbol"), "\"name\":\"TryPower\",\"detail\":\"bool TryPower(int least, out int found)\""));

    open_document(OUT_RUN "    TryHalf(8, out var $\n}\n");
    const char *help = request("textDocument/signatureHelp");
    PURR_CHECK(has(help, "\"label\":\"bool TryHalf(int value, out int half)\"") && has(help, "\"activeParameter\":1"));
    PURR_CHECK(has(help, "{\"label\":[13,22]},{\"label\":[24,36]}")); // `out int half` is 24 to 36
    open_document(OUT_RUN "    TryHalf(half: out var h, value: $\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "\"activeParameter\":0"));
    open_document(OUT_RUN "    tally.stats.TryPower(2, $\n}\n");
    const char *power = request("textDocument/signatureHelp");
    PURR_CHECK(has(power, "bool TryPower(int least, out int found)") && has(power, "\"activeParameter\":1"));

    open_document(OUT_RUN "    TryHalf(8, tally.total);\n}\n");
    PURR_CHECK(has(last_sent(), "'TryHalf' sets its 'half', so the argument needs 'out'"));
    PURR_CHECK(has(last_sent(), "'out var half' to declare one, or 'out _' to ignore it"));
    open_document(OUT_PARAMS "system Run(out Tally tally) { tally.total = 1; }\n");
    PURR_CHECK(has(last_sent(), "only functions and methods can have 'out' parameters"));
    PURR_CHECK(has(last_sent(), "use 'mut' instead: 'mut Tally tally'"));
}

// The `out` argument: its word, the local it declares and the variable it writes, in editor features.
PURR_TEST(lsp_out_arguments)
{
    start();
    open_document(OUT_EVERY);
    const char *declares = hover_at(22, 20);
    PURR_CHECK(has(declares, "out int half") && has(declares, "Declares `half` here. The call sets it: read-only afterwards"));
    PURR_CHECK(has(declares, "For `TryHalf`'s `out int half`."));
    PURR_CHECK(has(hover_at(25, 20), "out mut int changed") && has(hover_at(25, 20), "the code can change it afterwards"));
    const char *assigns = hover_at(27, 22);
    PURR_CHECK(has(assigns, "The call sets this variable."));
    const char *leaves = hover_at(28, 16);
    PURR_CHECK(has(leaves, "out _") && has(leaves, "Ignores this result."));
    PURR_CHECK(has(hover_at(28, 19), "\"result\":null"));
    PURR_CHECK(has(hover_at(30, 40), "\"result\":null"));
    PURR_CHECK(has(hover_at(30, 37), "A 32-bit integer"));
    PURR_CHECK(has(hover_at(29, 23), "out int half"));

    const char *half = hover_at(22, 28);
    PURR_CHECK(has(half, "int half") && has(half, "Local variable, read-only. The `out` argument declares it and the call sets it"));
    PURR_CHECK(has(half, "`out mut var half` declares one the code can change afterwards."));
    PURR_CHECK(has(hover_at(24, 24), "`out mut int typed` declares one") && has(hover_at(24, 20), "A 32-bit integer"));
    const char *changed = hover_at(25, 33);
    PURR_CHECK(has(changed, "mut int changed") && has(changed, "Local variable. The `out` argument declares it") && !has(changed, "read-only"));
    PURR_CHECK(has(hover_at(23, 20), "Local variable, read-only. The `out` argument declares it"));

    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/definition", 23, 20, ""),
                   "\"range\":{\"start\":{\"line\":22,\"character\":27},\"end\":{\"line\":22,\"character\":31}}"));
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 22, 28, "\"context\":{\"includeDeclaration\":true}"),
                     "\"uri\"") == 3);
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 23, 20, "\"context\":{\"includeDeclaration\":false}"),
                     "\"uri\"") == 2);
    const char *marks = request_at("file:///test.purr", "textDocument/documentHighlight", 25, 33, "");
    PURR_CHECK(count(marks, "\"kind\":3") == 2 && count(marks, "\"kind\":2") == 1);

    open_document(OUT_RUN "    if (tally.all.TryGet(1, out var sta$ts)) tally.total = stats.power;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/typeDefinition"), "\"range\":{\"start\":{\"line\":0,\"character\":7}"));
    PURR_CHECK(has(request("textDocument/hover"), "Stats stats"));

    open_document(OUT_RUN "    mut var ke$pt = 0;\n    TryHalf(8, out kept);\n    tally.total = kept;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *kept = request("textDocument/documentHighlight");
    PURR_CHECK(count(kept, "\"kind\":3") == 2 && count(kept, "\"kind\":2") == 1);
    PURR_CHECK(has(kept, "{\"range\":{\"start\":{\"line\":23,\"character\":19},\"end\":{\"line\":23,\"character\":23}},\"kind\":3}"));
    open_document(OUT_RUN "    TryHalf(8, out tally.to$tal);\n    tally.stats.power = tally.total;\n}\n");
    const char *field = request("textDocument/documentHighlight");
    PURR_CHECK(has(field, "{\"range\":{\"start\":{\"line\":22,\"character\":25},\"end\":{\"line\":22,\"character\":30}},\"kind\":3}"));
    PURR_CHECK(has(field, "{\"range\":{\"start\":{\"line\":23,\"character\":30},\"end\":{\"line\":23,\"character\":35}},\"kind\":2}"));

    static const char program[] = OUT_RUN "    if (TryHalf(8, out var half)) tally.total = half;\n    tally.total += half;\n}\n";
    open_document(OUT_RUN "    if (TryHalf(8, out var half)) tally.total = half;\n    tally.total += ha$lf;\n}\n");
    PURR_CHECK(has(request("textDocument/prepareRename"), "\"result\":{\"start\":{\"line\":23,\"character\":19}"));
    request_with("textDocument/rename", "\"newName\":\"part\"");
    check_repeat_at("file:///test.purr", "textDocument/rename", cursor_line, cursor_character, "\"newName\":\"part\"");
    const char *renamed = apply_reply(program, "file:///test.purr");
    PURR_CHECK(has(renamed, "if (TryHalf(8, out var part)) tally.total = part;\n    tally.total += part;\n"));
    PURR_CHECK(has(renamed, "bool TryHalf(int value, out int half)\n{\n    half = value / 2;"));
    char copy[8192];
    snprintf(copy, sizeof copy, "%s", renamed);
    open_document(copy);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    static const char by_name[] = OUT_RUN "    TryHalf(value: 8, half: out var named);\n    tally.total = named;\n}\n";
    open_document(by_name);
    rename_at(22, 23, "part");
    const char *parts = apply_reply(by_name, "file:///test.purr");
    PURR_CHECK(has(parts, "bool TryHalf(int value, out int part)\n{\n    part = value / 2;") && has(parts, "part: out var named"));

    open_document(OUT_EVERY);
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/prepareRename", 28, 19, ""), "Nothing to rename here."));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/prepareRename", 28, 16, ""),
                   "'out' is a keyword here, so it can't be renamed."));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/prepareRename", 11, 25, ""), "'out' is a keyword"));
    PURR_CHECK(has(rename_at(22, 28, "named"), "'named' is already declared"));
    PURR_CHECK(has(rename_at(22, 28, "out"), "\"changes\""));
}

// ...and of a call at an entity, which is a block once purrc has written what the call is given
#define OUT_AT                                                                             \
    "component Unit { int hp; }\n"                                                         \
    "component Link { Entity<Unit> unit; }\n"                                              \
    "singleton Tally { int total; }\n"                                                     \
    "scene Main { }\n"                                                                     \
    "bool Take(int by, out int left) given (mut Unit unit) { left = unit.hp - by; return left > 0; }\n" \
    "bool See(int by, out int left) given (Unit unit) { left = unit.hp - by; return left > 0; }\n"      \
    "bool Use(int value) { return value > 0; }\n"                                          \
    "system Run(mut Tally tally, Link link)\n{\n"

PURR_TEST(lsp_outs_at_an_entity)
{
    start();
    static const char *const calls[] = {"Take(8, out var half) at link.unit", "Take(8, out var half) at Maybe(link.unit)", "See(8, out var half) at link.unit",
                                        "See(8, out var half) at Maybe(link.unit)"};
    for (int i = 0; i < 4; i++) {
        static const char *const around[] = {"    %s;\n    tally.total = $\n}\n", "    var even = %s;\n    tally.total = $\n}\n",
                                             "    if (%s)\n    {\n        tally.total = $\n    }\n}\n", "    if (%s) { }\n    tally.total = $\n}\n",
                                             "    while (%s)\n    {\n        tally.total = $\n    }\n}\n"};
        char text[4096], code[1024];
        for (int k = 0; k < 5; k++) {
            snprintf(code, sizeof code, around[k], calls[i]);
            snprintf(text, sizeof text, "%s%s", OUT_AT, code);
            const char *offered = complete(text);
            PURR_CHECK(offers(offered, "half") && has(offered, "{\"label\":\"half\",\"kind\":6,\"detail\":\"int\"}"));
        }
        snprintf(code, sizeof code, "    { %s; }\n    tally.total = $\n}\n", calls[i]);
        snprintf(text, sizeof text, "%s%s", OUT_AT, code);
        PURR_CHECK(!offers(complete(text), "half"));
        // Its name is changed everywhere, and once in each place
        snprintf(code, sizeof code, "    if (%s) tally.total = half;\n    tally.total += ha$lf;\n}\n", calls[i]);
        snprintf(text, sizeof text, "%s%s", OUT_AT, code);
        open_document(text);
        PURR_CHECK(!has(last_sent(), "\"severity\":1")); // (Nothing spawns a Link, which is a warning)
        PURR_CHECK(count(request("textDocument/documentHighlight"), "\"kind\":") == 3);
    }
    // One the code has already, which a call that isn't run makes too
    open_document(OUT_AT "    mut var ha$lf = 1;\n    Take(8, out half) at link.unit;\n    var took = Take(8, out half) at link.unit;\n"
                         "    if (took) tally.total = half;\n}\n");
    PURR_CHECK(!has(last_sent(), "\"severity\":1")); // (Nothing spawns a Link, which is a warning)
    PURR_CHECK(count(request("textDocument/documentHighlight"), "\"kind\":") == 4);
}

// A local an argument declares is in scope after it: the enclosing block's, or the loop's own when its header declares it.
PURR_TEST(lsp_out_local_scopes)
{
    start();
    PURR_CHECK(offers(complete(OUT_RUN "    if (TryHalf(8, out var half))\n    {\n        tally.total = $\n    }\n}\n"), "half"));
    PURR_CHECK(offers(complete(OUT_RUN "    if (TryHalf(8, out var half)) { }\n    else\n    {\n        tally.total = $\n    }\n}\n"), "half"));
    PURR_CHECK(offers(complete(OUT_RUN "    if (TryHalf(8, out var half)) { }\n    tally.total = $\n}\n"), "half"));
    PURR_CHECK(offers(complete(OUT_RUN "    if (TryHalf(8, out var half)) Use($);\n}\n"), "half"));
    PURR_CHECK(offers(complete(OUT_RUN "    if (TryHalf(8, out var half) && Use($)) { }\n}\n"), "half"));
    const char *chained = complete(OUT_RUN "    if (TryHalf(8, out var half) && TryHalf(half, out var quarter) && Use($)) { }\n}\n");
    PURR_CHECK(offers(chained, "half") && offers(chained, "quarter"));
    PURR_CHECK(has(chained, "{\"label\":\"quarter\",\"kind\":6,\"detail\":\"int\"}"));
    PURR_CHECK(!offers(complete(OUT_RUN "    Use($);\n    if (TryHalf(8, out var half)) { }\n}\n"), "half"));
    PURR_CHECK(!offers(complete(OUT_RUN "    if (TryHalf(Use($) ? 1 : 2, out var half)) { }\n}\n"), "half"));
    PURR_CHECK(!offers(complete(OUT_RUN "    {\n        if (TryHalf(8, out var half)) { }\n    }\n    Use($);\n}\n"), "half"));
    PURR_CHECK(offers(complete(OUT_RUN "    if (tally.total > 1) { }\n    else if (TryHalf(8, out var half))\n    {\n"
                                       "        tally.total = $\n    }\n}\n"),
                      "half"));
    PURR_CHECK(!offers(complete(OUT_RUN "    if (tally.total > 1) { }\n    else if (TryHalf(8, out var half)) { }\n    Use($);\n}\n"), "half"));
    PURR_CHECK(offers(complete(OUT_RUN "    TryHalf(8, out var half);\n    tally.total = $\n}\n"), "half"));
    PURR_CHECK(offers(complete(OUT_RUN "    var even = TryHalf(8, out var half);\n    tally.total = $\n}\n"), "half"));
    PURR_CHECK(offers(complete(OUT_RUN "    mut var even = false;\n    even = TryHalf(8, out var half);\n    tally.total = $\n}\n"), "half"));
    PURR_CHECK(offers(complete(OUT_RUN "    switch (TryHalf(8, out var half) ? 1 : 0)\n    {\n        case 1:\n            tally.total = $\n"
                                       "            break;\n    }\n}\n"),
                      "half"));
    PURR_CHECK(offers(complete(OUT_RUN "    switch (TryHalf(8, out var half) ? 1 : 0)\n    {\n        case 1:\n            break;\n    }\n"
                                       "    tally.total = $\n}\n"),
                      "half"));
    PURR_CHECK(offers(complete(OUT_RUN "    while (TryHalf(tally.total, out var half))\n    {\n        tally.total = $\n    }\n}\n"), "half"));
    PURR_CHECK(offers(complete(OUT_RUN "    while (TryHalf(tally.total, out var half)) Use($);\n}\n"), "half"));
    PURR_CHECK(offers(complete(OUT_RUN "    while (TryHalf(tally.total, out var half) && Use($)) { }\n}\n"), "half"));
    PURR_CHECK(!offers(complete(OUT_RUN "    while (TryHalf(tally.total, out var half)) { }\n    Use($);\n}\n"), "half"));
    PURR_CHECK(offers(complete(OUT_RUN "    for (var i = 0; TryHalf(i, out var half); Use($)) { }\n}\n"), "half"));
    PURR_CHECK(offers(complete(OUT_RUN "    for (var i = 0; TryHalf(i, out var half); i++)\n    {\n        tally.total = $\n    }\n}\n"), "half"));
    PURR_CHECK(!offers(complete(OUT_RUN "    for (var i = 0; TryHalf(i, out var half); i++) { }\n    Use($);\n}\n"), "half"));
    PURR_CHECK(offers(complete(OUT_PARAMS "void Twice(out int ran, Action content) { ran = 2; content(); content(); }\n"
                                          "system Run(mut Tally tally)\n{\n    Twice(out var ran)\n    {\n        Use($);\n    }\n}\n"),
                      "ran"));
    PURR_CHECK(!offers(complete(OUT_PARAMS "void Twice(out int ran, Action content) { ran = 2; content(); content(); }\n"
                                           "system Run(mut Tally tally)\n{\n    Twice(out var ran)\n    {\n        TryHalf(8, out var half);\n"
                                           "    }\n    Use($);\n}\n"),
                       "half"));
    const char *nothing = complete(OUT_RUN "    TryHalf(8, out _);\n    Use($);\n}\n");
    PURR_CHECK(offers(nothing, "tally") && !offers(nothing, "_") && !has(nothing, "purr_out_"));

    const char *members = complete(OUT_RUN "    if (tally.all.TryGet(3, out var stats)) tally.total += stats.$power;\n}\n");
    PURR_CHECK(offers(members, "power") && offers(members, "TryPower"));
    const char *typing = complete(OUT_RUN "    if (tally.all.TryGet(3, out var stats)) tally.total += stats.$\n}\n");
    PURR_CHECK(offers(typing, "power") && offers(typing, "TryPower"));
    PURR_CHECK(offers(complete(OUT_RUN "    if (tally.all.TryGet(3, out Stats stats)) tally.total += stats.$\n}\n"), "power"));
    PURR_CHECK(offers(complete(OUT_RUN "    if (tally.all.TryGet(key: 3, value: out mut var stats)) tally.total += stats.$\n}\n"), "power"));
    PURR_CHECK(!offers(complete(OUT_RUN "    if (TryHalf(3, out var stats)) tally.total += stats.$\n}\n"), "power"));
}

// Completion where `out` goes: parameters and the argument for an `out` parameter.
PURR_TEST(lsp_out_completion)
{
    start();
    const char *function = complete(OUT_PARAMS "bool Find(int key, $");
    PURR_CHECK(offers(function, "mut") && offers(function, "out") && offers(function, "int"));
    PURR_CHECK(has(function, "A variable this function sets for the caller, on every path that returns"));
    PURR_CHECK(offers(complete("struct S\n{\n    int a;\n    bool Find($\n"), "out"));
    PURR_CHECK(offers(complete(OUT_PARAMS "extern bool Find(int key, $"), "out"));
    PURR_CHECK(!offers(complete(OUT_PARAMS "system Find($"), "out") && !offers(complete(OUT_PARAMS "view Find($"), "out"));
    PURR_CHECK(!offers(complete(OUT_PARAMS "event(EarlySpawned) Find($"), "out"));
    PURR_CHECK(!offers(complete(OUT_PARAMS "async void Find($"), "out"));
    PURR_CHECK(!offers(complete("struct S\n{\n    int a;\n    S operator +($\n"), "out"));
    const char *after = complete(OUT_PARAMS "bool Find(int key, out $");
    PURR_CHECK(offers(after, "int") && offers(after, "List") && offers(after, "Stats") && offers(after, "Tally"));
    PURR_CHECK(!offers(after, "Action") && !offers(after, "Devices") && !offers(after, "mut") && !offers(after, "out"));
    PURR_CHECK(offers(complete(OUT_PARAMS "bool Find(int key, out Stats $"), "stats"));
    PURR_CHECK(!offers(complete(OUT_PARAMS "bool Find(int out $"), "Stats"));

    const char *argument = complete(OUT_RUN "    TryHalf(8, $);\n}\n");
    PURR_CHECK(offers(argument, "out var half") && offers(argument, "out") && offers(argument, "out _") && offers(argument, "half:"));
    PURR_CHECK(has(argument, "{\"label\":\"out var half\",\"kind\":15,\"detail\":\"Declares the variable the call makes\""));
    PURR_CHECK(has(argument, "\"insertText\":\"out var ${1:half}\",\"insertTextFormat\":2"));
    PURR_CHECK(!offers(argument, "tally") && !offers(argument, "true"));
    PURR_CHECK(offers(complete(OUT_RUN "    TryHalf(8, $\n}\n"), "out var half"));
    PURR_CHECK(offers(complete(OUT_RUN "    TryHalf(8, o$\n}\n"), "out var half"));
    const char *named = complete(OUT_RUN "    TryHalf(value: 8, half: $);\n}\n");
    PURR_CHECK(offers(named, "out var half") && offers(named, "out _") && !offers(named, "tally"));
    PURR_CHECK(offers(complete(OUT_RUN "    tally.stats.TryPower(2, $);\n}\n"), "out var found"));
    const char *value = complete(OUT_RUN "    TryHalf($);\n}\n");
    PURR_CHECK(!offers(value, "out") && !offers(value, "out _") && offers(value, "tally") && offers(value, "half:"));
    PURR_CHECK(!offers(complete(OUT_RUN "    Use($);\n}\n"), "out"));
    const char *shared = complete(OUT_PARAMS "bool Pick(int key, out int value) { value = key; return true; }\n"
                                             "bool Pick(int key, int least) { return key > least; }\n"
                                             "system Run(mut Tally tally)\n{\n    Pick(1, $);\n}\n");
    PURR_CHECK(offers(shared, "out var value") && offers(shared, "tally"));

    const char *made = complete(OUT_RUN "    mut var spare = 0;\n    var fixed = 1;\n    mut var other = 0.5;\n    TryHalf(8, out $);\n}\n");
    PURR_CHECK(offers(made, "var") && offers(made, "mut") && offers(made, "_") && offers(made, "int"));
    PURR_CHECK(has(made, "\"insertText\":\"var ${1:half}\"") && has(made, "\"insertText\":\"int ${1:half}\""));
    PURR_CHECK(offers(made, "spare") && offers(made, "tally"));
    PURR_CHECK(!offers(made, "fixed") && !offers(made, "other") && !offers(made, "TryHalf") && !offers(made, "true"));
    const char *changes = complete(OUT_RUN "    TryHalf(8, out mut $);\n}\n");
    PURR_CHECK(offers(changes, "var") && offers(changes, "int") && !offers(changes, "_") && !offers(changes, "tally"));
    PURR_CHECK(has(complete(OUT_RUN "    TryHalf(8, out var $);\n}\n"), "\"items\":[]"));
    PURR_CHECK(offers(complete(OUT_RUN "    TryHalf(value: 8, half: out $);\n}\n"), "var"));
    const char *name = complete(OUT_RUN "    mut var out = 2;\n    Use(out $);\n}\n");
    PURR_CHECK(!offers(name, "var") && !offers(name, "_"));
    PURR_CHECK(offers(complete(OUT_PARAMS "struct Pile\n{\n    int size;\n    mut void Halve() { TryHalf(size, out $); }\n}\n"), "size"));
}

PURR_TEST(lsp_animation_catalog_try_get)
{
    start();
    static const char prefix[] = "scene Main { }\nvoid Read(AnimationCatalog clips, Skeleton skeleton)\n{\n";
    char text[1024];
    snprintf(text, sizeof text, "%s    clips.$\n}\n", prefix);
    const char *members = complete(text);
    PURR_CHECK(offers(members, "TryGetByName") && offers(members, "TryGetAt")
               && !offers(members, "Find") && !offers(members, "At"));
    PURR_CHECK(has(members, "AnimationCatalog.TryGetAt(int index, out Animation result) -> bool"));
    PURR_CHECK(has(members, "TryGetByName(${1:name}, out var ${2:result})"));
    snprintf(text, sizeof text, "%s    clips.TryGetAt(0, $);\n}\n", prefix);
    PURR_CHECK(offers(complete(text), "out var result"));
    PURR_CHECK(has(request("textDocument/signatureHelp"), "out Animation result) -> bool"));
    snprintf(text, sizeof text, "%s    clips.TryGetByName(result: out $, name: \"Run\");\n}\n", prefix);
    PURR_CHECK(offers(complete(text), "Animation"));
    snprintf(text, sizeof text, "%s    if (clips.TryGetAt(0, out var clip)) Debug.Log(clip.$);\n}\n", prefix);
    PURR_CHECK(offers(complete(text), "duration"));
    snprintf(text, sizeof text, "%s    skeleton.bones.$\n}\n", prefix);
    members = complete(text);
    PURR_CHECK(has(members, "TryGetAt(int index, out Bone result) -> bool") && !offers(members, "Find"));
    snprintf(text, sizeof text, "%s    skeleton.TryGetByName(\"Arm\", out $);\n}\n", prefix);
    PURR_CHECK(offers(complete(text), "Bone"));
    snprintf(text, sizeof text, "%s    if (clips.TryGetByNa$me(\"Run\", out var clip)) Debug.Log(clip.name);\n}\n", prefix);
    open_document(text);
    PURR_CHECK(has(request("textDocument/hover"), "TryGetByName(string name, out Animation result) -> bool"));
}

// A map's TryGet, the engine's own `out` parameter.
PURR_TEST(lsp_map_try_get)
{
    start();
    open_document(OUT_RUN "    if (tally.scores.TryGet(3, out var score)) tally.total += int(score);\n"
                          "    tally.scores.TryGet(key: 4, value: out _);\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = hover_at(22, 22);
    PURR_CHECK(has(hover, "Map<int, float>.TryGet(int key, out float value) -> bool"));
    PURR_CHECK(has(hover, "Whether the key is in the map. `out` gets its value, or the default"));
    PURR_CHECK(has(hover_at(22, 40), "float score") && has(hover_at(22, 40), "The `out` argument declares it"));
    PURR_CHECK(has(hover_at(22, 32), "out float score") && has(hover_at(22, 32), "Declares `score` here"));
    PURR_CHECK(has(all_hints(), "{\"position\":{\"line\":22,\"character\":44},\"label\":\": float\",\"kind\":1"));
    PURR_CHECK(has(request_at("file:///test.purr", "textDocument/prepareRename", 22, 22, ""), "Built-in names can't be renamed"));
    open_document(OUT_RUN "    if (tally.scores.Ha$s(3)) tally.scores.Remove(3);\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "Map<int, float>.Has(int key) -> bool"));

    const char *members = complete(OUT_RUN "    tally.scores.$\n}\n");
    PURR_CHECK(offers(members, "TryGet") && offers(members, "Get") && offers(members, "Has"));
    PURR_CHECK(has(members, "\"detail\":\"Map<int, float>.TryGet(int key, out float value) -> bool\""));
    PURR_CHECK(has(members, "\"insertText\":\"TryGet(${1:key}, out var ${2:value})\",\"insertTextFormat\":2"));
    PURR_CHECK(has(members, "\"insertText\":\"Has($1)\""));
    PURR_CHECK(!offers(complete("singleton Seen { Set<int> keys; }\nscene Main { }\nsystem Run(mut Seen seen)\n{\n    seen.keys.$\n}\n"), "TryGet"));

    open_document(OUT_RUN "    tally.scores.TryGet(3, $\n}\n");
    const char *help = request("textDocument/signatureHelp");
    PURR_CHECK(has(help, "\"label\":\"Map<int, float>.TryGet(int key, out float value) -> bool\"") && has(help, "\"activeParameter\":1"));
    PURR_CHECK(has(help, "{\"label\":[23,30]},{\"label\":[32,47]}")); // `out float value` is 32 to 47
    open_document(OUT_RUN "    tally.scores.TryGet(value: out var score, key: $\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "\"activeParameter\":0"));
    const char *argument = complete(OUT_RUN "    tally.scores.TryGet(3, $);\n}\n");
    PURR_CHECK(offers(argument, "out var value") && offers(argument, "out") && offers(argument, "out _") && !offers(argument, "tally"));
    const char *after = complete(OUT_RUN "    mut var best = 0.5;\n    mut var count = 0;\n    tally.scores.TryGet(3, out $);\n}\n");
    PURR_CHECK(offers(after, "var") && offers(after, "float") && offers(after, "_") && offers(after, "best") && !offers(after, "count"));
    PURR_CHECK(offers(complete(OUT_RUN "    tally.all.TryGet(3, out $);\n}\n"), "Stats"));
    PURR_CHECK(!offers(complete(OUT_RUN "    tally.scores.TryGet($);\n}\n"), "out var value"));

    open_document(OUT_RUN "    tally.scores.TryGet(3, tally.total);\n}\n");
    PURR_CHECK(has(last_sent(), "'TryGet' sets its 'value', so the argument needs 'out'"));
    open_document(OUT_RUN "    tally.scores.TryGet(3, out tally.total);\n}\n");
    PURR_CHECK(has(last_sent(), "'TryGet' makes its 'value' float, not int"));
}

// Inlay hints and semantic tokens around `out`.
PURR_TEST(lsp_out_hints_and_tokens)
{
    start();
    open_document(OUT_EVERY);
    const char *hints = all_hints();
    PURR_CHECK(has(hints, "{\"position\":{\"line\":22,\"character\":31},\"label\":\": int\",\"kind\":1,\"paddingLeft\":true}"));
    PURR_CHECK(has(hints, "{\"position\":{\"line\":25,\"character\":38},\"label\":\": int\",\"kind\":1"));
    PURR_CHECK(has(hints, "{\"position\":{\"line\":29,\"character\":41},\"label\":\": int\",\"kind\":1"));
    PURR_CHECK(count(hints, "\"kind\":1") == 3);
    PURR_CHECK(has(hints, "{\"position\":{\"line\":22,\"character\":16},\"label\":\"value:\",\"kind\":2,\"paddingRight\":true}"));
    PURR_CHECK(count(hints, "\"label\":\"value:\"") == 3 && count(hints, "\"kind\":2") == 3);
    PURR_CHECK(!has(hints, "\"label\":\"half:\"") && !has(hints, "\"label\":\"found:\""));

    // The word is a keyword (11) where a parameter starts and before an argument; the local an argument declares is a
    // variable (6), declared (1) and read-only (2) unless it says `mut`; `_` is nothing
    open_document("bool F(out int a) { a = 1; return true; }\nscene Main { }\n"
                  "system S() { F(out var x); F(out mut var y); F(out _); }\n");
    const char *tokens = request("textDocument/semanticTokens/full");
    // Line 0: bool, F, out, int, a (a parameter, 5, declared and not read-only), and its use
    PURR_CHECK(has(tokens, "\"data\":[0,0,4,11,0,0,5,1,9,1,0,2,3,11,0,0,4,3,11,0,0,4,1,5,1,0,5,1,5,0,"));
    // Line 2, from S: F, out, x; F, out, y; F, out
    PURR_CHECK(has(tokens, "1,7,1,9,1,0,6,1,9,0,0,2,3,11,0,0,8,1,6,3,0,4,1,9,0,0,2,3,11,0,0,12,1,6,1,0,4,1,9,0,0,2,3,11,0]"));
    open_document("scene Main { }\nint Twice(int out) { return out * 2; }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/semanticTokens/full"), "1,0,3,11,0,0,4,5,9,1,0,6,3,11,0,0,4,3,5,3,0,14,3,5,2]"));
}

// The formatter keeps an argument's `out` a space from what follows, and a map's types tight.
PURR_TEST(lsp_format_out)
{
    start();
    static const char messy[] = "bool TryHalf(int value ,out   int half)\n{\nhalf=value/2;return true;\n}\n"
                                "bool Find(Map<int,float> scores,out List< int > found,out   int? best,out Map< int ,float > copy)\n"
                                "{\nfound=[];best=null;copy=scores;return scores.TryGet(1,out  _);\n}\n"
                                "singleton Tally { int total; Map < int,float > scores; Set < int > seen; }\nscene Main { }\n"
                                "system Run( mut Tally tally )\n{\n"
                                "if (TryHalf( 8 ,out   var half )) tally.total=half;\n"
                                "TryHalf(8,out mut  int typed);\ntyped+=1;\n"
                                "TryHalf(typed , out _ );\n"
                                "TryHalf(value : 8,half :out  var named);\n"
                                "if(tally.scores.TryGet(named,out  var score)&&score>1) tally.total=named;\n"
                                "TryHalf(8,\nout tally . total);\n}\n";
    static const char expected[] = "bool TryHalf(int value, out int half)\n{\n    half = value / 2; return true;\n}\n"
                                   "bool Find(Map<int, float> scores, out List<int> found, out int? best, out Map<int, float> copy)\n"
                                   "{\n    found = []; best = null; copy = scores; return scores.TryGet(1, out _);\n}\n"
                                   "singleton Tally { int total; Map<int, float> scores; Set<int> seen; }\nscene Main { }\n"
                                   "system Run(mut Tally tally)\n{\n"
                                   "    if (TryHalf(8, out var half)) tally.total = half;\n"
                                   "    TryHalf(8, out mut int typed);\n    typed += 1;\n"
                                   "    TryHalf(typed, out _);\n"
                                   "    TryHalf(value: 8, half: out var named);\n"
                                   "    if (tally.scores.TryGet(named, out var score) && score > 1) tally.total = named;\n"
                                   "    TryHalf(8,\n        out tally.total);\n}\n";
    format_reply(messy);
    const char *formatted = apply_reply(messy, NULL);
    PURR_CHECK(strcmp(formatted, expected) == 0);
    if (strcmp(formatted, expected) != 0) printf("--- got:\n%s---\n", formatted);
    PURR_CHECK(has(format_reply(expected), "\"result\":[]"));
    PURR_CHECK(has(format_reply(OUT_EVERY), "\"result\":[]"));
    PURR_CHECK(has(last_sent(), "\"result\":[]"));

    static const char lines[] = "bool TryHalf(int value, out int half) { half = value / 2; return true; }\nscene Main { }\n"
                                "system S()\n{\nTryHalf(8,out  var a);\nTryHalf(a ,out   _);\n}\n";
    open_document(lines);
    request_with("textDocument/rangeFormatting", "\"range\":{\"start\":{\"line\":5,\"character\":0},\"end\":"
                                                 "{\"line\":6,\"character\":0}},\"options\":{\"tabSize\":4,\"insertSpaces\":true}");
    const char *ranged = apply_reply(lines, NULL);
    PURR_CHECK(has(ranged, "{\nTryHalf(8,out  var a);\n    TryHalf(a, out _);\n}\n"));
}

// Quick fixes around `out`: the word missing or misplaced, a local nothing reads, and one the code changes.
PURR_TEST(lsp_out_quick_fixes)
{
    start();
    static const char missing[] = OUT_RUN "    TryHalf(8, tally.total);\n    tally.scores.TryGet(1, tally.stats.power);\n}\n";
    open_document(missing);
    const char *add = actions_at(22);
    PURR_CHECK(has(add, "\"title\":\"Add 'out'\",\"kind\":\"quickfix\",\"isPreferred\":true,\"diagnostics\":[{"));
    PURR_CHECK(has(add, "{\"range\":{\"start\":{\"line\":22,\"character\":15},\"end\":{\"line\":22,\"character\":15}},\"newText\":\"out \"}"));
    const char *added = apply_fix(missing, "Add 'out'");
    PURR_REQUIRE(added != NULL);
    PURR_CHECK(has(added, "    TryHalf(8, out tally.total);\n"));
    actions_at(23);
    const char *got = apply_fix(missing, "Add 'out'");
    PURR_REQUIRE(got != NULL);
    PURR_CHECK(has(got, "    tally.scores.TryGet(1, out tally.stats.power);\n"));

    static const char extra[] = OUT_RUN "    Use(out tally.total);\n    tally.total = Math.Max(out  tally.total, 1);\n}\n";
    open_document(extra);
    PURR_CHECK(has(last_sent(), "'Use' takes its 'value' without 'out'"));
    const char *remove = actions_at(22);
    PURR_CHECK(has(remove, "\"title\":\"Remove 'out'\",\"kind\":\"quickfix\",\"isPreferred\":true,\"diagnostics\":[{"));
    const char *removed = apply_fix(extra, "Remove 'out'");
    PURR_REQUIRE(removed != NULL);
    PURR_CHECK(has(removed, "    Use(tally.total);\n"));
    actions_at(23);
    const char *plain = apply_fix(extra, "Remove 'out'");
    PURR_REQUIRE(plain != NULL);
    PURR_CHECK(has(plain, "    tally.total = Math.Max(tally.total, 1);\n"));
    PURR_CHECK(!has(actions_at(21), "Remove 'out'"));

    static const char unknown[] = OUT_RUN "    Shrink(8, out tally.total);\n    Other(out _);\n}\n";
    open_document(unknown);
    PURR_CHECK(has(last_sent(), "unknown function 'Shrink'") && has(last_sent(), "unknown function 'Other'"));
    PURR_CHECK(!has(last_sent(), "nothing here takes one") && !has(last_sent(), "unknown name '_'"));
    const char *create = actions_at(22);
    PURR_CHECK(!has(create, "Remove 'out'"));
    PURR_CHECK(has(create, "Create function 'Shrink'"));
    PURR_CHECK(has(create, "void Shrink(int value, out int total)\\n{\\n    total = default;\\n}\\n"));

    static const char both[] = "bool TryHalf(int value, mut out int half)\n{\n    half = value / 2;\n    return true;\n}\nscene Main { }\n";
    open_document(both);
    actions_at(0);
    const char *dropped = apply_fix(both, "Change to 'out'");
    PURR_REQUIRE(dropped != NULL);
    PURR_CHECK(has(dropped, "bool TryHalf(int value, out int half)\n"));
    static const char engine[] = "singleton Store { int size; }\nsystem Run(out Store store) { store.size = 1; }\nscene Main { }\n";
    open_document(engine);
    actions_at(1);
    const char *taken = apply_fix(engine, "Change to 'mut'");
    PURR_REQUIRE(taken != NULL);
    PURR_CHECK(has(taken, "system Run(mut Store store) { store.size = 1; }\n"));

    static const char again[] = OUT_RUN "    mut var half = 0;\n    TryHalf(8, out var half);\n    tally.total = half;\n}\n";
    open_document(again);
    actions_at(23);
    const char *assigns = apply_fix(again, "Change to 'half'");
    PURR_REQUIRE(assigns != NULL);
    PURR_CHECK(has(assigns, "    TryHalf(8, out half);\n"));
    static const char wrong_type[] = OUT_RUN "    TryHalf(8, out mut float half);\n    tally.total = int(half);\n}\n";
    open_document(wrong_type);
    actions_at(22);
    const char *takes = apply_fix(wrong_type, "Change to 'var'");
    PURR_REQUIRE(takes != NULL);
    PURR_CHECK(has(takes, "    TryHalf(8, out mut var half);\n"));

    static const char unassigned[] = "bool TryHalf(int value, out int half)\n{\n    if (value % 2 != 0) return false;\n"
                                     "    if (value < 0)\n    {\n        return false;\n    }\n    half = value / 2;\n"
                                     "    return true;\n}\nvoid Fill(int n, out int count)\n{\n    if (n > 0) count = n;\n}\n"
                                     "scene Main { }\n";
    open_document(unassigned);
    PURR_CHECK(has(last_sent(), "'TryHalf' returns here without assigning its 'half'"));
    actions_at(2);
    const char *braced = apply_fix(unassigned, "Assign 'half = default;'");
    PURR_REQUIRE(braced != NULL);
    PURR_CHECK(has(braced, "    if (value % 2 != 0) { half = default; return false; }\n    if (value < 0)\n"));
    actions_at(5);
    const char *filled = apply_fix(unassigned, "Assign 'half = default;'");
    PURR_REQUIRE(filled != NULL);
    PURR_CHECK(has(filled, "    {\n        half = default;\n        return false;\n    }\n"));
    actions_at(10);
    const char *ended = apply_fix(unassigned, "Assign 'count = default;'");
    PURR_REQUIRE(ended != NULL);
    PURR_CHECK(has(ended, "    if (n > 0) count = n;\n    count = default;\n}\n"));

    static const char early[] = "singleton Store { List<int> values; int left; }\n"
                                "void Fill(int n, out List<int> values)\n{\n    values.Add(n);\n}\n"
                                "bool Left(int size, out int left) { left += size; return left > 0; }\n"
                                "system Run(mut Store store)\n{\n    Fill(3, out store.values);\n    Fill(n: 4, values: out store.values);\n"
                                "    if (Left(2, out var left)) store.left = left;\n}\n"
                                "scene Main { }\n";
    open_document(early);
    PURR_CHECK(has(last_sent(), "'values' is read before it's assigned") && has(last_sent(), "'left' is read before it's assigned"));
    const char *reads = actions_at(3);
    PURR_CHECK(has(reads, "\"title\":\"Assign 'values = default;' first\",\"kind\":\"quickfix\",\"isPreferred\":true,\"diagnostics\":[{"));
    PURR_CHECK(has(reads, "\"title\":\"Take 'values' as 'mut', at its calls too\",\"kind\":\"quickfix\",\"isPreferred\":false"));
    const char *starts = apply_fix(early, "Assign 'values = default;' first");
    PURR_REQUIRE(starts != NULL);
    PURR_CHECK(has(starts, "void Fill(int n, out List<int> values)\n{\n    values = default;\n    values.Add(n);\n}\n"));
    const char *changes = apply_fix(early, "Take 'values' as 'mut', at its calls too");
    PURR_REQUIRE(changes != NULL);
    PURR_CHECK(has(changes, "void Fill(int n, mut List<int> values)\n"));
    PURR_CHECK(has(changes, "    Fill(3, store.values);\n    Fill(n: 4, values: store.values);\n"));
    open_document(changes);
    PURR_CHECK(!has(last_sent(), "'values'") && !has(last_sent(), "'Fill'"));
    open_document(early);
    const char *one_line = actions_at(5);
    PURR_CHECK(!has(one_line, "Take 'left' as 'mut'"));
    const char *inline_first = apply_fix(early, "Assign 'left = default;' first");
    PURR_REQUIRE(inline_first != NULL);
    PURR_CHECK(has(inline_first, "bool Left(int size, out int left) { left = default; left += size; return left > 0; }\n"));

    static const char unread[] = OUT_RUN "    TryHalf(8, out var rest);\n    TryHalf(8, out mut int spare);\n"
                                         "    tally.all.TryGet(1, out Stats found);\n    tally.total = 1;\n}\n";
    open_document(unread);
    PURR_CHECK(has(last_sent(), "\"message\":\"local 'rest' is never used\\nnote: write 'out _' instead\",\"tags\":[1]"));
    PURR_CHECK(has(last_sent(), "\"range\":{\"start\":{\"line\":22,\"character\":23},\"end\":{\"line\":22,\"character\":27}}"));
    PURR_CHECK(count(last_sent(), "\"tags\":[1]") == 3 && count(last_sent(), "\"severity\":2") == 3);
    const char *leave = actions_at(22);
    PURR_CHECK(has(leave, "\"title\":\"Leave 'rest' out: 'out _'\",\"kind\":\"quickfix\",\"isPreferred\":true,\"diagnostics\":[{"));
    PURR_CHECK(!has(leave, "Remove 'rest'") && !has(leave, "Keep the call"));
    const char *left = apply_fix(unread, "Leave 'rest' out: 'out _'");
    PURR_REQUIRE(left != NULL);
    PURR_CHECK(has(left, "{\n    TryHalf(8, out _);\n    TryHalf(8, out mut int spare);\n"));
    actions_at(23);
    const char *spared = apply_fix(unread, "Leave 'spare' out: 'out _'");
    PURR_REQUIRE(spared != NULL);
    PURR_CHECK(has(spared, "    TryHalf(8, out _);\n    tally.all.TryGet(1, out Stats found);\n"));
    actions_at(24);
    const char *lost = apply_fix(unread, "Leave 'found' out: 'out _'");
    PURR_REQUIRE(lost != NULL);
    PURR_CHECK(has(lost, "    tally.all.TryGet(1, out _);\n    tally.total = 1;\n}\n"));
    open_document(OUT_RUN "    TryHalf(8, out _);\n    TryHalf(8, out _);\n    tally.all.TryGet(1, out _);\n    tally.total = 1;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    static const char changed[] = OUT_RUN "    TryHalf(8, out var half);\n    half += 1;\n    TryHalf(8, out int typed);\n"
                                          "    TryHalf(half, out typed);\n    tally.total = half + typed;\n}\n";
    open_document(changed);
    PURR_CHECK(has(last_sent(), "'half' is read-only\\nnote: declare it as 'out mut var half' to change it after the call"));
    PURR_CHECK(has(last_sent(), "declare it as 'out mut int typed' to change it"));
    const char *declare = actions_at(23);
    PURR_CHECK(has(declare, "Declare 'half' as mut") && has(declare, "\"start\":{\"line\":22,\"character\":19}"));
    const char *mutable = apply_fix(changed, "Declare 'half' as mut");
    PURR_REQUIRE(mutable != NULL);
    PURR_CHECK(has(mutable, "    TryHalf(8, out mut var half);\n    half += 1;\n"));
    actions_at(25);
    const char *typed = apply_fix(changed, "Declare 'typed' as mut");
    PURR_REQUIRE(typed != NULL);
    PURR_CHECK(has(typed, "    TryHalf(8, out mut int typed);\n    TryHalf(half, out typed);\n"));
}

// What holds an `out` argument, as selections grow, and the calls that say it.
PURR_TEST(lsp_out_selection_and_calls)
{
    start();
    open_document(OUT_EVERY);
    const char *ranges = request_at("file:///test.purr", "textDocument/selectionRange", 0, 0,
                                    "\"positions\":[{\"line\":22,\"character\":28}]");
    PURR_CHECK(has(ranges, "\"result\":[{\"range\":{\"start\":{\"line\":22,\"character\":27},\"end\":{\"line\":22,\"character\":31}},"
                           "\"parent\":{\"range\":{\"start\":{\"line\":22,\"character\":19},\"end\":{\"line\":22,\"character\":31}},"
                           "\"parent\":{\"range\":{\"start\":{\"line\":22,\"character\":8},\"end\":{\"line\":22,\"character\":32}},"));
    const char *blank = request_at("file:///test.purr", "textDocument/selectionRange", 0, 0,
                                   "\"positions\":[{\"line\":28,\"character\":19}]");
    PURR_CHECK(has(blank, "\"result\":[{\"range\":{\"start\":{\"line\":28,\"character\":19},\"end\":{\"line\":28,\"character\":20}},"
                          "\"parent\":{\"range\":{\"start\":{\"line\":28,\"character\":15},\"end\":{\"line\":28,\"character\":20}},"
                          "\"parent\":{\"range\":{\"start\":{\"line\":28,\"character\":4},\"end\":{\"line\":28,\"character\":21}},"));
    const char *field = request_at("file:///test.purr", "textDocument/selectionRange", 0, 0,
                                   "\"positions\":[{\"line\":27,\"character\":32}]");
    PURR_CHECK(has(field, "\"parent\":{\"range\":{\"start\":{\"line\":27,\"character\":21},\"end\":{\"line\":27,\"character\":36}},"));

    const char *item = request_at("file:///test.purr", "textDocument/prepareCallHierarchy", 22, 10, "");
    PURR_CHECK(has(item, "{\"name\":\"TryHalf\",\"kind\":12,\"detail\":\"bool TryHalf(int value, out int half)\""));
    clear_sent();
    handle("{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"callHierarchy/incomingCalls\",\"params\":{\"item\":{\"name\":\"TryHalf\","
           "\"kind\":12,\"uri\":\"file:///test.purr\",\"range\":{\"start\":{\"line\":11,\"character\":0},\"end\":"
           "{\"line\":15,\"character\":1}},\"selectionRange\":{\"start\":{\"line\":11,\"character\":5},\"end\":"
           "{\"line\":11,\"character\":12}}}}}");
    PURR_CHECK(has(last_sent(), "{\"from\":{\"name\":\"Run\",\"kind\":12") && count(last_sent(), "\"from\":") == 1);
    PURR_CHECK(has(last_sent(), "\"fromRanges\":[{\"start\":{\"line\":22,\"character\":8},\"end\":{\"line\":22,\"character\":15}}"));
    PURR_CHECK(count(last_sent(), "\"character\":4},\"end\":{\"line\":2") == 5);
    clear_sent();
    handle("{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"callHierarchy/outgoingCalls\",\"params\":{\"item\":{\"name\":\"Run\","
           "\"kind\":12,\"uri\":\"file:///test.purr\",\"range\":{\"start\":{\"line\":20,\"character\":0},\"end\":"
           "{\"line\":32,\"character\":1}},\"selectionRange\":{\"start\":{\"line\":20,\"character\":7},\"end\":"
           "{\"line\":20,\"character\":10}}}}}");
    PURR_CHECK(has(last_sent(), "{\"to\":{\"name\":\"TryHalf\"") && has(last_sent(), "{\"to\":{\"name\":\"TryPower\",\"kind\":6"));
    PURR_CHECK(count(last_sent(), "\"to\":") == 2);

    PURR_CHECK(has(request("textDocument/foldingRange"), "{\"startLine\":11,\"endLine\":14}"));
    const char *move = request_at("file:///test.purr", "textDocument/codeAction", 12, 0,
                                  "\"range\":{\"start\":{\"line\":12,\"character\":0},\"end\":{\"line\":12,\"character\":0}}");
    PURR_CHECK(has(move, "\"title\":\"Move 'TryHalf' to TryHalf.purr\",\"kind\":\"refactor.move\""));
    PURR_CHECK(has(move, "\"newText\":\"bool TryHalf(int value, out int half)\\n{\\n    half = value / 2;\\n"
                         "    return value % 2 == 0;\\n}\\n\""));

    open_document(OUT_PARAMS "singleton Seen { int total; }\n"
                             "system Halve(mut Tally tally) { TryHalf(8, out tally.total); }\n"
                             "system Read(Tally tally, mut Seen seen) { seen.total = tally.total; }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/codeLens"), "after Halve: it writes Tally.total, which this reads"));
}

// The World in a function: its caller's, passed on; what it reaches shows as the system's own, and world.TryGet makes its variable.
#define WORLD_FUNCTION                                                         \
    "component Health { int value = 10; }\n"                                   \
    "component Healer { Entity patient; int seen; }\n"                         \
    "bool TryFind(Entity target, World world, out Health health)\n"            \
    "{\n"                                                                      \
    "    return world.TryGet<Health>(target, out health);\n"                   \
    "}\n"                                                                      \
    "scene Main { }\n"                                                         \
    "event(EarlySpawned) Setup(with Main) { Spawn(Health { }); Spawn(Healer { }); }\n"

// A function sends, spawns and changes entities as its caller could: the editor offers them, and the error is at a call from code that can't.
// Web.Request's types are Purr's own code, a file of the game's while the game names them
PURR_TEST(lsp_web_requests)
{
    start();
#define TASK "local scene Main { }\nasync void Go()\n{\n"
    const char *web = complete(TASK "    Web.$\n}\n");
    PURR_CHECK(offers(web, "Request") && offers(web, "Fetch"));
    const char *built = complete(TASK "    var request = Web.Request(\"http://example.com\");\n    request.$\n}\n");
    PURR_CHECK(offers(built, "SetMethod") && offers(built, "SetHeader") && offers(built, "SetBody") && offers(built, "url"));
    PURR_CHECK(offers(built, "SetTimeout") && offers(built, "timeout"));
    PURR_CHECK(has(built, "WebRequest SetTimeout(float seconds)"));
    PURR_CHECK(offers(complete(TASK "    var request = Web.Request(\"http://example.com\");\n    var late = IOError.$\n}\n"), "TimedOut"));
    const char *plain = complete(TASK "    var late = IOError.$\n}\n");
    PURR_CHECK(offers(plain, "Failed") && !offers(plain, "TimedOut"));
    open_document(TASK "    var answer = await Web.Request(\"http://example.com\").SetTimeout(5).Send();\n"
                       "    if (answer is IOError.TimedOut) return;\n}\nview Start() { Go(); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(hover_at(3, 60), "WebRequest SetTimeout(float seconds)"));
    const char *answer = complete(TASK "    var answer = await Web.Request(\"http://example.com\").Send() ?? WebResponse { };\n"
                                       "    answer.$\n}\n");
    PURR_CHECK(offers(answer, "status") && offers(answer, "body"));
    open_document(TASK "    Web.Request(\"http://example.com\").Send();\n}\nview Start() { Go(); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *send = complete(TASK "    var request = Web.Request(\"http://example.com\").Send();\n    request.$\n}\n");
    PURR_CHECK(offers(send, "Cancel") && offers(send, "isRunning") && !offers(send, "body"));
    open_document("local scene Main { }\nview Start() { }\n");
    PURR_CHECK(!has(last_sent(), "web.purr"));
#undef TASK
}

// Json's calls, string's own and the numbers out of text: completion, hovers, and use of the type a read names.
PURR_TEST(lsp_json_and_text_primitives)
{
    start();
#define JSON_TYPES                                                                                              \
    "struct Score { string name; [Json(\"max_players\")] int most; }\nsingleton Seen { string text; int n; }\n" \
    "scene Main { }\n"
    const char *json = complete(JSON_TYPES "system Run(mut Seen seen)\n{\n    var text = Json.$\n}\n");
    PURR_CHECK(offers(json, "Read") && offers(json, "Write") && has(json, "Json.Read<T>(string json) -> T?"));
    PURR_CHECK(offers(complete(JSON_TYPES "system Run(mut Seen seen)\n{\n    var text = $\n}\n"), "Json"));
    const char *own = complete(JSON_TYPES "system Run(mut Seen seen)\n{\n    var text = string.$\n}\n");
    PURR_CHECK(offers(own, "FromBytes") && !offers(own, "Trim"));
    const char *text = complete(JSON_TYPES "system Run(mut Seen seen)\n{\n    var pieces = seen.text.$\n}\n");
    PURR_CHECK(offers(text, "ToBytes") && offers(text, "Split") && offers(text, "Trim") && !offers(text, "FromBytes"));
    PURR_CHECK(offers(complete(JSON_TYPES "system Run(mut Seen seen)\n{\n    var ok = int.$\n}\n"), "TryParse"));
    PURR_CHECK(offers(complete(JSON_TYPES "system Run(mut Seen seen)\n{\n    var ok = float.$\n}\n"), "TryParse"));
    PURR_CHECK(offers(complete("struct Score\n{\n    [$] int most;\n}\nscene Main { }\n"), "Json"));
    PURR_CHECK(offers(complete("singleton Race\n{\n    [$] int score;\n}\nscene Main { }\n"), "MatchResult"));

    open_document(JSON_TYPES "system Run(mut Seen seen)\n{\n"
                             "    var score = Json.Read<Score>(seen.text) ?? Score { };\n"
                             "    var scores = Json.Read<List<Score>>(seen.text.ToBytes()) ?? [];\n"
                             "    seen.text = Json.Write(score) + (string.FromBytes(seen.text.ToBytes()) ?? \"\");\n"
                             "    if (int.TryParse(seen.text, out var n) && float.TryParse(seen.text, out var f)) seen.n = n + int(f);\n"
                             "    seen.n += seen.text.Split(\",\").count + scores.count;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *read = hover_at(5, 23);
    PURR_CHECK(has(read, "Json.Read<T>(string json) -> T?") && has(read, "Json.Read<T>(List<byte> json) -> T?"));
    PURR_CHECK(has(read, "Missing keys and `null` keep the field's default"));
    PURR_CHECK(has(hover_at(5, 17), "Reads and writes JSON with the game's own structs"));
    PURR_CHECK(has(hover_at(5, 28), "struct Score"));
    PURR_CHECK(has(hover_at(6, 34), "struct Score"));
    PURR_CHECK(has(hover_at(5, 9), "Score score"));
    PURR_CHECK(has(hover_at(7, 23), "Json.Write(T value) -> string"));
    const char *from = hover_at(7, 45);
    PURR_CHECK(has(from, "string.FromBytes(List<byte> bytes) -> string?") && has(from, "or gives nothing when they aren't valid"));
    PURR_CHECK(has(hover_at(7, 66), "string.ToBytes() -> List<byte>"));
    const char *parse = hover_at(8, 14);
    PURR_CHECK(has(parse, "int.TryParse(string text, out int value) -> bool") && has(parse, "Reads the whole text as an int"));
    PURR_CHECK(has(hover_at(8, 54), "float.TryParse(string text, out float value) -> bool"));
    PURR_CHECK(has(hover_at(8, 40), "int n"));
    const char *split = hover_at(9, 24);
    PURR_CHECK(has(split, "string.Split(string separator) -> List<string>") && has(split, "string.Split(char separator) -> List<string>"));
    PURR_CHECK(has(hover_at(0, 30), "[Json(\\\"key\\\")]") && has(hover_at(0, 30), "The field's key in JSON"));
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 0, 8, "\"context\":{\"includeDeclaration\":true}"),
                     "\"uri\"") == 4);

    open_document(JSON_TYPES "system Run(mut Seen seen)\n{\n    var score = Json.Read<Score>($\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "Json.Read<T>(string json) -> T?"));
    open_document(JSON_TYPES "system Run(mut Seen seen)\n{\n    var scores = Json.Read<List<Score>>($\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "Json.Read<T>(List<byte> json) -> T?"));
    open_document(JSON_TYPES "system Run(mut Seen seen)\n{\n    seen.text = Json.Write($\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "Json.Write(T value) -> string"));
    open_document(JSON_TYPES "system Run(mut Seen seen)\n{\n    var text = string.FromBytes($\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "string.FromBytes(List<byte> bytes) -> string?"));
    open_document(JSON_TYPES "system Run(mut Seen seen)\n{\n    var ok = long.TryParse(seen.text, $\n}\n");
    const char *help = request("textDocument/signatureHelp");
    PURR_CHECK(has(help, "long.TryParse(string text, out long value) -> bool") && has(help, "\"activeParameter\":1"));

    open_document(JSON_TYPES "struct Held { Entity owner; }\nsystem Run(mut Seen seen)\n{\n    seen.text = Json.Write(Held { });\n}\n");
    PURR_CHECK(has(last_sent(), "JSON can't hold Entity, which is in 'Held.owner'"));
#undef JSON_TYPES
}

// Fields declared T?: read as the T? they are, in hovers, hints and completions, and what's wrong said where it's written.
PURR_TEST(lsp_optional_fields)
{
    start();
#define OPTIONAL_TYPES                                                                                      \
    "struct Slot { int? item; string? label; }\nsingleton Bag { Slot slot; int? best; List<int>? picks; }\n" \
    "scene Main { }\n"
    open_document(OPTIONAL_TYPES "system Run(mut Bag bag)\n{\n"
                                 "    var kept = bag.best;\n"
                                 "    var item = bag.slot.item ?? 0;\n"
                                 "    bag.best = item;\n"
                                 "    bag.slot.label = null;\n"
                                 "    if (bag.best is int found) bag.best = found + 1;\n"
                                 "    bag.slot = Slot { item = kept ?? 1 };\n"
                                 "    bag.picks = [item];\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(hover_at(5, 19), "int? best"));
    PURR_CHECK(has(hover_at(7, 9), "int? best"));
    PURR_CHECK(has(hover_at(1, 33), "int? best"));
    PURR_CHECK(has(hover_at(8, 14), "string? label"));
    PURR_CHECK(has(hover_at(0, 19), "int? item"));
    PURR_CHECK(has(hover_at(5, 9), "int? kept"));
    PURR_CHECK(has(hover_at(6, 9), "int item"));
    PURR_CHECK(has(hover_at(9, 26), "int found"));
    PURR_CHECK(has(hover_at(10, 22), "int? item"));
    PURR_CHECK(has(hover_at(11, 9), "List<int>? picks"));
    const char *hints = all_hints();
    PURR_CHECK(has(hints, "\": int?\"") && has(hints, "\": int\""));
    PURR_CHECK(count(request_at("file:///test.purr", "textDocument/references", 1, 33, "\"context\":{\"includeDeclaration\":true}"),
                     "\"uri\"") == 5);
    const char *renamed = rename_at(1, 33, "top");
    PURR_CHECK(count(renamed, "\"newText\":\"top\"") == 5);

    const char *fields = complete(OPTIONAL_TYPES "system Run(mut Bag bag)\n{\n    bag.$\n}\n");
    PURR_CHECK(offers(fields, "best") && offers(fields, "slot") && offers(fields, "picks") && has(fields, "int?") && has(fields, "List<int>?"));
    const char *inner = complete(OPTIONAL_TYPES "system Run(mut Bag bag)\n{\n    bag.slot.$\n}\n");
    PURR_CHECK(offers(inner, "item") && offers(inner, "label") && has(inner, "string?"));
    const char *literal = complete(OPTIONAL_TYPES "system Run(mut Bag bag)\n{\n    bag.slot = Slot { item = 1, $ };\n}\n");
    PURR_CHECK(offers(literal, "label") && has(literal, "string?"));
    const char *wrapped = complete(OPTIONAL_TYPES "system Run(mut Bag bag)\n{\n    var n = bag.slot.label.$\n}\n");
    PURR_CHECK(!offers(wrapped, "length") && !offers(wrapped, "value") && !offers(wrapped, "ok"));
    const char *unwrapped = complete(OPTIONAL_TYPES "system Run(mut Bag bag)\n{\n    var label = bag.slot.label ?? \"\";\n    var n = label.$\n}\n");
    PURR_CHECK(offers(unwrapped, "length"));
    PURR_CHECK(offers(complete("struct Slot { int? item; }\nstruct Bag\n{\n    Sl$? slot;\n}\nscene Main { }\n"), "Slot"));

    const char *used = OPTIONAL_TYPES "system Run(mut Bag bag)\n{\n    var next = bag.best + 1;\n}\n";
    open_document(used);
    PURR_CHECK(has(last_sent(), "'best' is int?, which may be nothing, so unwrap it first"));
    actions_at(5);
    const char *fixed = apply_fix(used, "Use the default when there's none: add '!'");
    if (!fixed) printf("    actions: %s\n", last_sent());
    PURR_CHECK(fixed && has(fixed, "var next = bag.best! + 1;"));
    open_document(OPTIONAL_TYPES "void Bump(mut int? value) { value = 1; }\nsystem Run(mut Bag bag)\n{\n    Bump(bag.best);\n}\n");
    PURR_CHECK(has(last_sent(), "a T? field can't be passed as 'mut'"));
    open_document("component Targets { List<int?> ids; int?? twice; int?[4] cells; }\nscene Main { }\n");
    PURR_CHECK(has(last_sent(), "a List can't hold a T?"));
    open_document("component Board { Grid2<int>? cells; }\nscene Main { }\n");
    PURR_CHECK(has(last_sent(), "a grid field can't be optional"));
    PURR_CHECK(has(format_reply("struct Slot{int ?item;string? label=null;}\nscene Main { }\n"), "int? item;") );
#undef OPTIONAL_TYPES
}

PURR_TEST(lsp_functions_send_and_spawn)
{
    start();
#define ACTS GAME_TYPES "event Hit { int damage; }\nlocal event Blink { int n; }\n"
    const char *code = complete(ACTS "void Wave()\n{\n    $\n}\n");
    PURR_CHECK(offers(code, "Spawn") && offers(code, "Send") && offers(code, "Hit") && offers(code, "Blink"));
    PURR_CHECK(!offers(code, "Scene"));
    const char *dot = complete(ACTS "void Kill(Entity target)\n{\n    target.$\n}\n");
    PURR_CHECK(offers(dot, "Destroy") && offers(dot, "Add") && offers(dot, "Remove") && offers(dot, "Send") && offers(dot, "Snap"));
    const char *method = complete(ACTS "struct Bell\n{\n    int tone;\n    void Ring(LocalEntity target)\n    {\n        target.$\n    }\n}\n");
    PURR_CHECK(offers(method, "Destroy") && offers(method, "Send"));
    const char *op = complete(ACTS "struct Money\n{\n    int cents;\n    Money operator +(Money a, Money b)\n    {\n        $\n"
                                   "        return a;\n    }\n}\n");
    PURR_CHECK(!offers(op, "Spawn") && !offers(op, "Send"));

    open_document(ACTS "void Poke(Entity target) { target.Send(Hit { damage = 1 }); }\n"
                       "event(Hit hit) Take(mut Body body) { body.radius -= hit.damage; }\n"
                       "system Fight(Body body) { if (body.radius > 20) Poke(this); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    open_document(ACTS "void Poke(Entity target) { target.Send(Hit { damage = 1 }); }\n"
                       "event(Hit hit) Take(mut Body body) { body.radius -= hit.damage; }\n"
                       "system Fight(Body body) { if (body.radius > 20) Poke(this); }\n"
                       "view Show(Body body) { if (body.radius > 20) Poke(this); }\n");
    PURR_CHECK(has(last_sent(), "a view can't call 'Poke', which sends 'Hit'"));
    const char *session = complete(ACTS "void Host()\n{\n    Session.$\n}\n");
    PURR_CHECK(offers(session, "Open") && offers(session, "Join") && offers(session, "Start"));
    const char *clipboard = complete(ACTS "void Share()\n{\n    Clipboard.$\n}\n");
    PURR_CHECK(offers(clipboard, "Copy"));
    const char *op_session = complete(ACTS "struct Money\n{\n    int cents;\n    Money operator +(Money a, Money b)\n    {\n"
                                           "        Session.$\n        return a;\n    }\n}\n");
    PURR_CHECK(!offers(op_session, "Open"));
    open_document(ACTS "void Host() { Session.Open(); }\nsystem Fight(Body body) { if (body.radius > 20) Host(); }\n");
    PURR_CHECK(has(last_sent(), "match code can't call 'Host', which calls Session.Open"));
#define LATER "async void Later(int n)\n{\n    await Wait.Ticks(n);\n}\n"
    PURR_CHECK(offers(complete(ACTS LATER "void Soon()\n{\n    $\n}\n"), "Later"));
    open_document(ACTS LATER "void Soon() { Later(2); }\nsystem Fight(Body body) { if (body.radius > 20) Soon(); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    open_document(ACTS LATER "void Soon() { Later(2); }\nsystem Fight(Body body) { if (body.radius > 20) Soon(); }\n"
                             "view Show(Body body) { if (body.radius > 20) Soon(); }\n");
    PURR_CHECK(has(last_sent(), "a view can't call 'Soon', which starts 'Later', a task that changes the match"));
#undef LATER
#undef ACTS
}

PURR_TEST(lsp_world_edit)
{
    start();
    open_document(WORLD_FUNCTION "system Heal(Healer healer, mut World world)\n{\n"
                                 "    world.Edit<Health>(healer.patient, health) { health.value += 1; }\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(hover_at(10, 11), "Edit<Health>(Entity entity, name) { ... }")); // The name is new: no type of its own
    PURR_CHECK(has(hover_at(10, 11), "`health` is a new name for the component"));
    PURR_CHECK(has(hover_at(10, 11), "The changes apply when the block ends"));
    PURR_CHECK(has(hover_at(10, 50), "Health health")); // The block's name: the entity's component
    const char *members = complete(WORLD_FUNCTION "system Heal(Healer healer, mut World world) { world.$ }\n");
    PURR_CHECK(offers(members, "Edit"));
    PURR_CHECK(has(members, "Edit<${1:Component}>(${2:entity}, ${3:name})"));
    // In its block, the name's fields
    PURR_CHECK(offers(complete(WORLD_FUNCTION "system Heal(Healer healer, mut World world)\n{\n"
                                              "    world.Edit<Health>(healer.patient, health) { health.$ }\n}\n"), "value"));
    // The formatter leaves an Edit as it's written: a call, its <>, and its block's braces on lines of their own
    PURR_CHECK(has(format_reply(WORLD_FUNCTION "system Heal(Healer healer, mut World world)\n{\n"
                                               "    world.Edit<Health>(healer.patient, health)\n    {\n"
                                               "        health.value += 1;\n    }\n}\n"), "\"result\":[]"));
    // ...and Edits listed with commas, a call a line
    PURR_CHECK(has(format_reply(WORLD_FUNCTION "system Heal(Healer healer, mut World world)\n{\n"
                                               "    world.Edit<Health>(healer.patient, health),\n"
                                               "    world.Edit<Health>(this, own)\n    {\n"
                                               "        health.value += own.value;\n    }\n}\n"), "\"result\":[]"));
}

PURR_TEST(lsp_command_ownership)
{
    start();
    open_document("component Name { string value; }\nscene Main { }\n"
                  "command(string text) Rename(mut Name name, with ownership) { name.value = text; }\n"
                  "event(EarlySpawned) Setup(with Main) { Spawn(Name, Owner { player = PlayerID(0) }); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(hover_at(2, 49), "only runs for entities the sender owns"));
    PURR_CHECK(offers(complete("component Name { string value; }\nscene Main { }\n"
                               "command(string text) Rename(mut Name name, with $) { }\n"), "ownership"));
    PURR_CHECK(offers(complete("namespace Mod;\nusing Game;\noverride command(string text) Game.Rename(mut Name name, without $) { }\n"),
                      "ownership"));
}

PURR_TEST(lsp_world_in_functions)
{
    start();
    open_document(WORLD_FUNCTION "system Look(mut Healer healer, World world)\n{\n"
                                 "    if (TryFind(healer.patient, world, out var health)) healer.seen = health.value;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(hover_at(8, 38), "Through its `World`, it reads any entity's `Health`."));
    const char *own = hover_at(2, 36);
    PURR_CHECK(has(own, "The World: any entity's components by its handle") && has(own, "`TryGet<T>(entity, out value)`"));
    PURR_CHECK(has(own, "Through its `World`, it reads any entity's `Health`."));
    PURR_CHECK(has(hover_at(4, 19), "World.TryGet<Health>(Entity entity, out Health value) -> bool"));
    PURR_CHECK(has(hover_at(10, 49), "Health health") && has(hover_at(10, 49), "The `out` argument declares it"));

    PURR_CHECK(offers(complete(WORLD_FUNCTION "bool Alive(Entity target, $) { return true; }\n"), "World"));
    PURR_CHECK(!offers(complete(WORLD_FUNCTION "async void Watch(Entity target, $) { await Wait.Ticks(1); }\n"), "World"));
    const char *members = complete(WORLD_FUNCTION "bool Alive(Entity target, World world) { return world.$; }\n");
    PURR_CHECK(offers(members, "TryGet") && offers(members, "Get") && offers(members, "Has") && offers(members, "Set"));
    PURR_CHECK(has(members, "\"insertText\":\"TryGet<${1:Component}>(${2:entity}, out var ${3:value})\",\"insertTextFormat\":2"));

    const char *argument = complete(WORLD_FUNCTION "system Look(mut Healer healer, World world)\n{\n"
                                                   "    world.TryGet<Health>(healer.patient, $);\n}\n");
    PURR_CHECK(offers(argument, "out var value") && offers(argument, "out") && offers(argument, "out _"));
    const char *after = complete(WORLD_FUNCTION "system Look(mut Healer healer, World world)\n{\n"
                                                "    world.TryGet<Health>(healer.patient, out $);\n}\n");
    PURR_CHECK(offers(after, "var") && offers(after, "Health") && offers(after, "_"));
    open_document(WORLD_FUNCTION "system Look(mut Healer healer, World world)\n{\n    world.TryGet<Health>(healer.patient, $\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "TryGet<Health>(Entity entity, out Health value) -> bool"));

    open_document(WORLD_FUNCTION "void Heal(Entity target, mut World world) { world.Set<Health>(target, Health { value = 1 }); }\n"
                                 "view Show(Healer healer, mut World world) { Heal(healer.patient, world); }\n");
    PURR_CHECK(has(last_sent(), "a view can't call 'Heal', which changes 'Health' through its World"));
    static const char read_only[] = WORLD_FUNCTION
        "void Heal(Entity target, mut World world) { world.Set<Health>(target, Health { value = 1 }); }\n"
        "system Mend(Healer healer, World world) { Heal(healer.patient, world); }\n";
    open_document(read_only);
    PURR_CHECK(has(last_sent(), "to change entities through it, declare the parameter as 'mut World world'"));
    actions_at(9);
    const char *fixed = apply_fix(read_only, "Declare 'world' as mut");
    PURR_REQUIRE(fixed != NULL);
    PURR_CHECK(has(fixed, "system Mend(Healer healer, mut World world) { Heal(healer.patient, world); }\n"));
    // Its following read must not suggest removing mut, which would keep an entry copy.
    open_document(WORLD_FUNCTION
        "void Heal(Entity target, mut World world) { world.Set<Health>(target, Health { value = 20 }); }\n"
        "void Forward(Entity target, mut World world) { Heal(target, world); }\n"
        "event(EarlySpawned) Both(with Main) { Spawn(Health, Healer); }\n"
        "system Mend(mut Health health, mut Healer healer, mut World world)\n{\n"
        "    Forward(this, world);\n    healer.seen = health.value;\n}\n");
    if (!has(last_sent(), "\"diagnostics\":[]")) printf("%s\n", last_sent());
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    open_document(WORLD_FUNCTION
        "event(EarlySpawned) Both(with Main) { Spawn(Health, Healer); }\n"
        "system Mend(mut Health health, mut Healer healer, mut World world)\n{\n"
        "    world.Set<Health>(this, Health { value = 20 });\n    healer.seen = health.value;\n}\n");
    if (!has(last_sent(), "\"diagnostics\":[]")) printf("%s\n", last_sent());
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
}

// Typing code with `out` from scratch, and once whole, asking at every place: nothing may crash.
PURR_TEST(lsp_out_every_prefix_is_safe)
{
    static const char program[] = OUT_EVERY
        "bool Both(int a, out int halfA, out List<int> made)\n{\n    made = [];\n    return TryHalf(a, out halfA) && halfA > 1;\n}\n"
        "system Loop(mut Tally tally)\n{\n"
        "    mut var n = 40;\n"
        "    while (TryHalf(n, out var halved) && halved > 4) n = halved;\n"
        "    for (var i = 0; TryHalf(i, out mut var h); i++) { h += 1; tally.total = h; }\n"
        "    if (tally.all.TryGet(n, out Stats found) && found.TryPower(1, out _)) tally.total = found.power;\n"
        "    switch (Both(n, out var a, out var made) ? a : made.count)\n    {\n        case 1:\n            tally.total = a;\n"
        "            break;\n    }\n"
        "    tally.scores.TryGet(key: 1, value: out var score);\n    tally.total += int(score);\n}\n";
    start();
    type_out(program, 0);
    PURR_CHECK(has(last_sent(), "\"result\""));
    open_document(program);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    static const char *const methods[] = {"textDocument/completion", "textDocument/hover", "textDocument/signatureHelp",
                                          "textDocument/definition", "textDocument/typeDefinition",
                                          "textDocument/documentHighlight", "textDocument/prepareCallHierarchy",
                                          "textDocument/prepareRename"};
    cursor_line = cursor_character = 0;
    for (size_t n = 0; program[n]; n++) {
        for (size_t i = 0; n >= strlen(OUT_PARAMS) && i < sizeof methods / sizeof methods[0]; i++) {
            const char *reply = request(methods[i]);
            PURR_CHECK(has(reply, "\"result\"") || has(reply, "\"error\""));
        }
        cursor_character = program[n] == '\n' ? 0 : cursor_character + 1;
        if (program[n] == '\n') cursor_line++;
    }
}

// `virtual` and `override`: a package replaces a system, function and method; hovers, usages and renames treat a replaced declaration and its override as one name.
PURR_TEST(lsp_virtual_and_override)
{
    if (!find_game_dir()) return;
    make_folder("lsp_ov");
    make_folder("lsp_ov/game");
    make_folder("lsp_ov/fast");
    static const char main_file[] =
        "namespace Combat;\n"                                                           // 0
        "component Position { float value; }\n"                                         // 1
        "struct Stats\n{\n    float health;\n"                                          // 2, 3, 4
        "    virtual bool IsDead() { return health <= 0; }\n}\n"                        // 5, 6
        "component Unit { Stats stats; }\n"                                             // 7
        "virtual float Damage(float base) { return base; }\n"                           // 8
        "virtual system Move(mut Position position)\n{\n"                               // 9, 10
        "    position.value += Damage(1);\n}\n"                                         // 11, 12
        "system Check(Unit unit, mut Position position)\n{\n"                           // 13, 14
        "    if (unit.stats.IsDead()) position.value = 0;\n}\n"                         // 15, 16
        "[After(Move)]\n"                                                               // 17
        "system Late(mut Position position) { position.value += 1; }\n"                 // 18
        "virtual system Idle(mut Position position) { position.value -= 1; }\n"         // 19
        "system Fall(mut Position position) { position.value -= 2; }\n"                 // 20
        "scene Main { }\n"                                                              // 21
        "event(EarlySpawned) Setup(with Main) { Spawn(Position); Spawn(Unit, Position); }\n"; // 22
    static const char fast_file[] =
        "namespace Fast;\n"                                                 // 0
        "using Combat;\n"                                                   // 1
        "override system Combat.Move(mut Position position)\n{\n"           // 2, 3
        "    position.value += Damage(2);\n}\n"                             // 4, 5
        "override float Damage(float base) { return base * 2; }\n"          // 6
        "override bool Stats.IsDead() { return health <= 10; }\n";          // 7
    write_file("lsp_ov/game/purr.packages", "../fast\n");
    write_file("lsp_ov/game/main.purr", main_file);
    write_file("lsp_ov/fast/purr.packages", "package Fast\n");
    write_file("lsp_ov/fast/fast.purr", fast_file);
    char root[700], uri_main[700], uri_fast[700];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_ov/game", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_ov/game/main.purr", dir);
    snprintf(uri_fast, sizeof uri_fast, "file:///%s/lsp_ov/fast/fast.purr", dir);

    start_in(root);
    open_uri(uri_main, main_file);
    PURR_REQUIRE(sent_count == 2);
    PURR_CHECK(has(sent[0], uri_fast) && has(sent[0], "\"diagnostics\":[]"));
    PURR_CHECK(has(sent[1], uri_main) && has(sent[1], "\"diagnostics\":[]"));
    open_uri(uri_fast, fast_file);

    const char *over = request_at(uri_fast, "textDocument/hover", 2, 23, "");
    PURR_CHECK(has(over, "override system Move(mut Position position)"));
    PURR_CHECK(has(over, "Overrides `Combat.Move` of the game"));
    PURR_CHECK(has(over, "Stage 1"));
    const char *replaced = request_at(uri_main, "textDocument/hover", 9, 15, "");
    PURR_CHECK(has(replaced, "virtual system Move(mut Position position)"));
    PURR_CHECK(has(replaced, "**Replaced** by package Fast's override. This code isn't in the build"));
    const char *open_one = request_at(uri_main, "textDocument/hover", 19, 15, "");
    PURR_CHECK(has(open_one, "`virtual`: another package can replace it. Nothing does."));
    const char *word = request_at(uri_main, "textDocument/hover", 9, 2, "");
    PURR_CHECK(has(word, "Another package can replace this declaration") && has(word, "**Replaced** by package Fast"));
    const char *override_word = request_at(uri_fast, "textDocument/hover", 6, 3, "");
    PURR_CHECK(has(override_word, "Replaces the `virtual` declaration of the same name") && has(override_word, "Overrides `Combat.Damage`"));
    const char *method = request_at(uri_fast, "textDocument/hover", 7, 21, "");
    PURR_CHECK(has(method, "override bool IsDead()") && has(method, "Overrides `Combat.Stats.IsDead` of the game"));
    PURR_CHECK(has(request_at(uri_fast, "textDocument/hover", 7, 15, ""), "struct Stats"));
    PURR_CHECK(has(request_at(uri_fast, "textDocument/hover", 2, 17, ""), "namespace Combat"));
    PURR_CHECK(has(request_at(uri_main, "textDocument/hover", 11, 22, ""), "override float Damage(float base)"));

    const char *to_virtual = request_at(uri_fast, "textDocument/definition", 2, 23, "");
    PURR_CHECK(has(to_virtual, uri_main) && has(to_virtual, "\"start\":{\"line\":9,\"character\":15}"));
    const char *from_word = request_at(uri_fast, "textDocument/definition", 6, 3, "");
    PURR_CHECK(has(from_word, uri_main) && has(from_word, "\"start\":{\"line\":8,\"character\":14}"));
    const char *to_built = request_at(uri_main, "textDocument/definition", 17, 8, "");
    PURR_CHECK(has(to_built, uri_fast) && has(to_built, "\"start\":{\"line\":2,\"character\":23}"));
    const char *implemented = request_at(uri_main, "textDocument/implementation", 9, 15, "");
    PURR_CHECK(has(implemented, uri_fast) && has(implemented, "\"start\":{\"line\":2,\"character\":23}"));
    const char *method_implemented = request_at(uri_main, "textDocument/implementation", 5, 18, "");
    PURR_CHECK(has(method_implemented, uri_fast) && has(method_implemented, "\"start\":{\"line\":7,\"character\":20}"));
    PURR_CHECK(has(request_at(uri_main, "textDocument/implementation", 19, 15, ""), "\"result\":[]"));

    const char *usages = request_at(uri_main, "textDocument/references", 8, 15, "\"context\":{\"includeDeclaration\":true}");
    PURR_CHECK(count(usages, "\"uri\":") == 4 && count(usages, uri_fast) == 2);
    const char *method_usages = request_at(uri_fast, "textDocument/references", 7, 21, "\"context\":{\"includeDeclaration\":true}");
    PURR_CHECK(count(method_usages, "\"uri\":") == 3 && count(method_usages, uri_main) == 2);
    const char *renamed = request_at(uri_fast, "textDocument/rename", 4, 22, "\"newName\":\"Harm\"");
    PURR_CHECK(count(renamed, "\"newText\":\"Harm\"") == 4 && has(renamed, uri_main) && has(renamed, uri_fast));
    const char *system_renamed = request_at(uri_main, "textDocument/rename", 9, 15, "\"newName\":\"Step\"");
    PURR_CHECK(count(system_renamed, "\"newText\":\"Step\"") == 3);

    const char *lenses = request_at(uri_main, "textDocument/codeLens", 0, 0, "");
    PURR_CHECK(count(lenses, "replaced by package Fast: not in the build") == 3);
    const char *fast_lenses = request_at(uri_fast, "textDocument/codeLens", 0, 0, "");
    PURR_CHECK(has(fast_lenses, "replaces Combat.Move of the game") && has(fast_lenses, "replaces Combat.Stats.IsDead of the game"));
    PURR_CHECK(has(fast_lenses, "stage 1"));
    check_entry_lens(uri_main, 8, uri_fast, (int[]){2}, (int[]){23}, (int[]){4}, 1);
    check_entry_lens(uri_fast, 6, uri_fast, (int[]){2}, (int[]){23}, (int[]){4}, 1);
    check_entry_lens(uri_main, 5, uri_main, (int[]){13}, (int[]){7}, (int[]){5}, 1);
    check_entry_lens(uri_fast, 7, uri_main, (int[]){13}, (int[]){7}, (int[]){5}, 1);
    check_repeat_lenses(uri_main);
    check_repeat_lenses(uri_fast);
    PURR_CHECK(has(request_at(uri_fast, "textDocument/hover", 7, 21, ""), "Overrides `Combat.Stats.IsDead` of the game"));
    check_reference_lenses(uri_main);
    check_reference_lenses(uri_fast);

    const char *outline = request_at(uri_main, "textDocument/documentSymbol", 0, 0, "");
    PURR_CHECK(has(outline, "\"name\":\"Move\"") && has(outline, "\"name\":\"IsDead\",\"detail\":\"virtual bool IsDead()\""));
    const char *fast_outline = request_at(uri_fast, "textDocument/documentSymbol", 0, 0, "");
    PURR_CHECK(has(fast_outline, "\"name\":\"Move\"") && has(fast_outline, "\"name\":\"Damage\"") && has(fast_outline, "\"name\":\"IsDead\""));
    // The words are keywords: `override` at the start of line 2, `virtual` at the start of line 8
    PURR_CHECK(has(request_at(uri_fast, "textDocument/semanticTokens/full", 0, 0, ""), ",1,0,8,11,0,"));
    PURR_CHECK(has(request_at(uri_main, "textDocument/semanticTokens/full", 0, 0, ""), ",1,0,7,11,0,"));

    static char typing[1200];
    snprintf(typing, sizeof typing, "%soverride ", fast_file);
    open_uri(uri_fast, typing);
    const char *offered = request_at(uri_fast, "textDocument/completion", 8, 9, "");
    PURR_CHECK(has(offered, "\"label\":\"system Idle(mut Position position)\""));
    PURR_CHECK(has(offered, "\"detail\":\"replaces the game's\""));
    PURR_CHECK(has(offered, "system Idle(mut Position position)\\n{\\n    $0\\n}"));
    PURR_CHECK(!has(offered, "\"label\":\"system Combat.Move") && !has(offered, "\"label\":\"system Move"));
    PURR_CHECK(!has(offered, "\"label\":\"system Fall"));
    static const char apart[] = "namespace Fast;\noverride ";
    open_uri(uri_fast, apart);
    const char *qualified = request_at(uri_fast, "textDocument/completion", 1, 9, "");
    PURR_CHECK(has(qualified, "\"label\":\"system Combat.Idle(mut Combat.Position position)\""));
    PURR_CHECK(has(qualified, "\"label\":\"bool Combat.Stats.IsDead()\""));
    PURR_CHECK(has(qualified, "\"label\":\"float Combat.Damage(float base)\""));

    snprintf(typing, sizeof typing, "%soverride system Fall(mut Position position) { position.value -= 3; }\n", fast_file);
    open_uri(uri_fast, typing);
    char range[160];
    snprintf(range, sizeof range, "\"range\":{\"start\":{\"line\":8,\"character\":0},\"end\":{\"line\":8,\"character\":0}}");
    const char *fixes = request_at(uri_fast, "textDocument/codeAction", 8, 0, range);
    PURR_CHECK(has(fixes, "\"title\":\"Mark 'Fall' virtual\"") && has(fixes, uri_main));
    PURR_CHECK(has(fixes, "\"start\":{\"line\":20,\"character\":0},\"end\":{\"line\":20,\"character\":0}},\"newText\":\"virtual \""));

    remove_game_file("lsp_ov/game/purr.packages");
    remove_game_file("lsp_ov/game/main.purr");
    remove_game_file("lsp_ov/fast/purr.packages");
    remove_game_file("lsp_ov/fast/fast.purr");
    remove_folder("lsp_ov/game");
    remove_folder("lsp_ov/fast");
    remove_folder("lsp_ov");
    clear_sent();
    lsp_free(&server);
}

// A command another package replaces the code of: the command and its override are one name, and what the
// override says it's called with are the command's values.
PURR_TEST(lsp_command_override)
{
    if (!find_game_dir()) return;
    make_folder("lsp_cov");
    make_folder("lsp_cov/game");
    make_folder("lsp_cov/fast");
    static const char main_file[] =
        "namespace Shop;\n"                                                    // 0
        "component Log { int bought; }\n"                                      // 1
        "virtual command(int item) Buy(mut Log log, PlayerID sender)\n{\n"     // 2, 3
        "    log.bought += item;\n}\n"                                         // 4, 5
        "virtual command(int item) Sell(PlayerID sender, mut Log log)\n{\n"    // 6, 7
        "    log.bought -= item;\n}\n"                                         // 8, 9
        "scene Main { }\n"                                                     // 10
        "event(EarlySpawned) Setup(with Main) { Spawn(Log); }\n"                    // 11
        "view Menu(with Log) { Buy(item: 1); this.Sell(1); }\n";               // 12
    static const char fast_file[] =
        "namespace Fast;\n"                                                    // 0
        "using Shop;\n"                                                        // 1
        "override command(int item) Shop.Buy(mut Log log, PlayerID sender)\n"  // 2
        "{\n    log.bought += item * 2;\n}\n";                                 // 3, 4, 5
    write_file("lsp_cov/game/purr.packages", "../fast\n");
    write_file("lsp_cov/game/main.purr", main_file);
    write_file("lsp_cov/fast/purr.packages", "package Fast\n");
    write_file("lsp_cov/fast/fast.purr", fast_file);
    char root[700], uri_main[700], uri_fast[700];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_cov/game", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_cov/game/main.purr", dir);
    snprintf(uri_fast, sizeof uri_fast, "file:///%s/lsp_cov/fast/fast.purr", dir);

    start_in(root);
    open_uri(uri_main, main_file);
    PURR_REQUIRE(sent_count == 2);
    PURR_CHECK(has(sent[0], uri_fast) && has(sent[0], "\"diagnostics\":[]"));
    PURR_CHECK(has(sent[1], uri_main) && has(sent[1], "\"diagnostics\":[]"));
    open_uri(uri_fast, fast_file);

    const char *over = request_at(uri_fast, "textDocument/hover", 2, 33, "");
    PURR_CHECK(has(over, "override command(int item) Shop.Buy(mut Log log, PlayerID sender)"));
    PURR_CHECK(has(over, "Overrides `Shop.Buy` of the game"));
    const char *replaced = request_at(uri_main, "textDocument/hover", 2, 27, "");
    PURR_CHECK(has(replaced, "virtual command(int item) Buy(mut Log log, PlayerID sender)"));
    PURR_CHECK(has(replaced, "**Replaced** by package Fast's override. This code isn't in the build"));
    // The sender where it was written, before what follows it
    PURR_CHECK(has(request_at(uri_main, "textDocument/hover", 12, 41, ""), "virtual command(int item) Sell(PlayerID sender, mut Log log)"));
    PURR_CHECK(has(request_at(uri_main, "textDocument/hover", 6, 27, ""), "`virtual`: another package can replace it. Nothing does."));
    PURR_CHECK(has(request_at(uri_fast, "textDocument/hover", 2, 23, ""), "An argument of the command `Buy`"));
    PURR_CHECK(has(request_at(uri_fast, "textDocument/hover", 4, 20, ""), "An argument of the command `Buy`"));
    PURR_CHECK(has(request_at(uri_fast, "textDocument/hover", 2, 28, ""), "namespace Shop"));

    const char *to_command = request_at(uri_fast, "textDocument/definition", 2, 33, "");
    PURR_CHECK(has(to_command, uri_main) && has(to_command, "\"start\":{\"line\":2,\"character\":26}"));
    const char *to_value = request_at(uri_fast, "textDocument/definition", 4, 20, "");
    PURR_CHECK(has(to_value, uri_main) && has(to_value, "\"start\":{\"line\":2,\"character\":20}"));
    const char *built = request_at(uri_main, "textDocument/implementation", 12, 23, "");
    PURR_CHECK(has(built, uri_fast) && has(built, "\"start\":{\"line\":2,\"character\":32}"));

    // Its declaration, its call and the override's name; a value's declaration, its uses and its name at the call
    const char *usages = request_at(uri_main, "textDocument/references", 2, 27, "\"context\":{\"includeDeclaration\":true}");
    PURR_CHECK(count(usages, "\"uri\":") == 3 && count(usages, uri_fast) == 1);
    const char *values = request_at(uri_fast, "textDocument/references", 4, 20, "\"context\":{\"includeDeclaration\":true}");
    PURR_CHECK(count(values, "\"uri\":") == 5 && count(values, uri_fast) == 2);
    const char *renamed = request_at(uri_fast, "textDocument/rename", 2, 33, "\"newName\":\"Purchase\"");
    PURR_CHECK(count(renamed, "\"newText\":\"Purchase\"") == 3 && has(renamed, uri_main) && has(renamed, uri_fast));
    const char *value_renamed = request_at(uri_main, "textDocument/rename", 4, 19, "\"newName\":\"thing\"");
    PURR_CHECK(count(value_renamed, "\"newText\":\"thing\"") == 5 && has(value_renamed, uri_fast));
    PURR_CHECK(has(request_at(uri_fast, "textDocument/rename", 2, 33, "\"newName\":\"Sell\""), "'Sell' is already declared"));
    PURR_CHECK(has(request_at(uri_fast, "textDocument/rename", 4, 20, "\"newName\":\"log\""), "'log' is already declared"));

    const char *lenses = request_at(uri_main, "textDocument/codeLens", 0, 0, "");
    PURR_CHECK(count(lenses, "replaced by package Fast: not in the build") == 1);
    PURR_CHECK(has(request_at(uri_fast, "textDocument/codeLens", 0, 0, ""), "replaces Shop.Buy of the game"));
    check_repeat_lenses(uri_main);
    check_reference_lenses(uri_main);
    check_reference_lenses(uri_fast);
    const char *outline = request_at(uri_main, "textDocument/documentSymbol", 0, 0, "");
    PURR_CHECK(count(outline, "\"name\":\"Buy\"") == 1 && count(outline, "\"name\":\"Sell\"") == 1);
    const char *fast_outline = request_at(uri_fast, "textDocument/documentSymbol", 0, 0, "");
    PURR_CHECK(count(fast_outline, "\"name\":\"Buy\"") == 1 && has(fast_outline, "\"name\":\"Buy\",\"detail\":\"command\""));

    static char typing[1200];
    snprintf(typing, sizeof typing, "%soverride ", fast_file);
    open_uri(uri_fast, typing);
    const char *offered = request_at(uri_fast, "textDocument/completion", 6, 9, "");
    PURR_CHECK(has(offered, "\"label\":\"command(int item) Sell(PlayerID sender, mut Log log)\""));
    PURR_CHECK(has(offered, "command(int item) Sell(PlayerID sender, mut Log log)\\n{\\n    $0\\n}"));
    PURR_CHECK(!has(offered, "\"label\":\"command(int item) Buy") && !has(offered, "purr_payload"));

    remove_game_file("lsp_cov/game/purr.packages");
    remove_game_file("lsp_cov/game/main.purr");
    remove_game_file("lsp_cov/fast/purr.packages");
    remove_game_file("lsp_cov/fast/fast.purr");
    remove_folder("lsp_cov/game");
    remove_folder("lsp_cov/fast");
    remove_folder("lsp_cov");
    clear_sent();
    lsp_free(&server);
}

// `virtual` and `override` in one file: what they're offered before, how they're laid out, and the fix where one means nothing.
PURR_TEST(lsp_virtual_and_override_words)
{
    start();
    const char *top = complete("scene Main { }\n$");
    PURR_CHECK(offers(top, "virtual") && offers(top, "override"));
    const char *after = complete("scene Main { }\nvirtual $");
    PURR_CHECK(offers(after, "system") && offers(after, "view") && offers(after, "function") && !offers(after, "component"));
    const char *member = complete("struct Stats\n{\n    float health;\n    $\n}\nscene Main { }\n");
    PURR_CHECK(offers(member, "virtual"));
    const char *member_type = complete("struct Stats\n{\n    float health;\n    virtual $\n}\nscene Main { }\n");
    PURR_CHECK(offers(member_type, "void") && offers(member_type, "bool") && offers(member_type, "mut"));
    const char *params = complete("namespace Fast;\ncomponent Body { float x; }\noverride system Combat.Move($)\n{\n}\n");
    PURR_CHECK(offers(params, "Body") && offers(params, "with") && offers(params, "mut"));

    static const char messy[] =
        "component Body { float x; }\n"
        "virtual   system Move( mut Body body )\n{\nbody.x+=1;\n}\n"
        "struct Stats\n{\nfloat health;\nvirtual   bool IsDead( ){return health<=0;}\n}\n"
        "override   float Combat.Damage( float base ){return base;}\n"
        "override mut  void Combat.Stats.Hurt( float amount )\n{\nhealth-=amount;\n}\n"
        "scene Main { }\n";
    format_reply(messy);
    const char *tidy = apply_reply(messy, NULL);
    PURR_CHECK(has(tidy, "virtual system Move(mut Body body)\n{\n    body.x += 1;\n}\n"));
    PURR_CHECK(has(tidy, "    virtual bool IsDead() { return health <= 0; }\n"));
    PURR_CHECK(has(tidy, "override float Combat.Damage(float base) { return base; }\n"));
    PURR_CHECK(has(tidy, "override mut void Combat.Stats.Hurt(float amount)\n{\n    health -= amount;\n}\n"));

    static const char data[] = "virtual component Body { float x; }\nscene Main { }\n";
    open_document(data);
    PURR_CHECK(has(last_sent(), "'virtual' only works on a system, a view, a handler, a function or a method"));
    actions_at(0);
    const char *fixed = apply_fix(data, "Remove 'virtual'");
    PURR_REQUIRE(fixed != NULL);
    PURR_CHECK(has(fixed, "component Body { float x; }\nscene Main { }\n") && !has(fixed, "virtual"));
}

// A manifest's game with a package: the package's file is analyzed as the package's, before the game's own.
PURR_TEST(lsp_game_manifest_with_a_package)
{
    if (!find_game_dir()) return;
    static const char game_file[] = "namespace Combat;\ncomponent Body { float x; }\n"
                                    "virtual system Move(mut Body body) { body.x += 1; }\n"
                                    "scene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Body); }\n";
    static const char mod_file[] = "namespace Mod;\nusing Combat;\n"
                                   "override system Move(mut Body body) { body.x += 2; }\n";
    write_file("lsp_pkg_game.purr", game_file);
    write_file("lsp_pkg_mod.purr", mod_file);
    char a[640], b[640], manifest[640], manifest_text[1400], uri_a[700], uri_b[700];
    game_path(a, sizeof a, "lsp_pkg_game.purr");
    game_path(b, sizeof b, "lsp_pkg_mod.purr");
    game_path(manifest, sizeof manifest, "lsp_pkg_manifest.txt");
    snprintf(manifest_text, sizeof manifest_text, "game\t%s\ngame\t%s\tMod\n", a, b);
    write_file("lsp_pkg_manifest.txt", manifest_text);
    snprintf(uri_a, sizeof uri_a, "file:///%s/lsp_pkg_game.purr", uri_dir());
    snprintf(uri_b, sizeof uri_b, "file:///%s/lsp_pkg_mod.purr", uri_dir());

    start();
    server.manifest = manifest;
    open_uri(uri_a, game_file);
    PURR_CHECK(sent_count == 2);
    PURR_CHECK(has(sent[0], uri_b) && has(sent[0], "\"diagnostics\":[]"));
    PURR_CHECK(has(sent[1], uri_a) && has(sent[1], "\"diagnostics\":[]"));
    PURR_CHECK(has(request_at(uri_a, "textDocument/hover", 2, 16, ""), "**Replaced** by package Mod's override"));

    snprintf(manifest_text, sizeof manifest_text, "game\t%s\ngame\t%s\n", a, b);
    write_file("lsp_pkg_manifest.txt", manifest_text);
    start();
    server.manifest = manifest;
    open_uri(uri_a, game_file);
    PURR_CHECK(sent_count == 2);
    PURR_CHECK(has(sent[1], uri_b) && has(sent[1], "an override must be in another package"));

    static const char open_mod[] = "namespace Mod;\ncomponent Thing { float x; }\n"
                                   "virtual system Tick(mut Thing thing) { thing.x += 1; }\n";
    static const char again[] = "namespace Mod;\nsystem Tick(mut Thing thing) { thing.x += 2; }\n"
                                "scene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Thing); }\n";
    write_file("lsp_pkg_mod.purr", open_mod);
    snprintf(manifest_text, sizeof manifest_text, "game\t%s\ngame\t%s\tMod\n", a, b);
    write_file("lsp_pkg_manifest.txt", manifest_text);
    start();
    server.manifest = manifest;
    open_uri(uri_a, again);
    PURR_CHECK(has(sent[1], uri_a) && has(sent[1], "'Mod.Tick' is already declared with these parameters"));
    PURR_CHECK(has(sent[1], "to replace the virtual one, write 'override' before this one"));
    const char *fix = request_at(uri_a, "textDocument/codeAction", 1, 0,
                                 "\"range\":{\"start\":{\"line\":1,\"character\":0},\"end\":{\"line\":1,\"character\":0}}");
    PURR_CHECK(has(fix, "\"title\":\"Make it an override of 'Mod.Tick'\""));
    PURR_CHECK(has(fix, "\"start\":{\"line\":1,\"character\":0},\"end\":{\"line\":1,\"character\":0}},\"newText\":\"override \""));
    open_uri(uri_a, "namespace Mod;\noverride system Tick(mut Thing thing) { thing.x += 2; }\n"
                    "scene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Thing); }\n");
    PURR_CHECK(has(sent[0], "\"diagnostics\":[]") && has(sent[1], "\"diagnostics\":[]"));

    remove(a);
    remove(b);
    remove(manifest);
    clear_sent();
    lsp_free(&server);
}

// ---------------------------------------------------------------------------
// Assets: the files `asset` declarations name. The
// declaration isn't in the parser yet: the server reads a site off the tokens,
// so these games have the parser's own error at each `asset` line beside what's
// checked here.

// An editor like VS Code: it asks before renaming files, takes the filters as
// registrations, and watches files with patterns relative to a folder.
#define ASSET_EDITOR_CAPABILITIES                                                                                  \
    "{\"workspace\":{\"workspaceEdit\":{\"documentChanges\":true},"                                                 \
    "\"fileOperations\":{\"dynamicRegistration\":true,\"willRename\":true,\"didRename\":true},"                    \
    "\"didChangeWatchedFiles\":{\"dynamicRegistration\":true,\"relativePatternSupport\":true}}}"

static void start_in_with(const char *folder, const char *capabilities)
{
    clear_sent();
    lsp_free(&server);
    lsp_init(&server, capture, NULL);
    char message[2048];
    snprintf(message, sizeof message,
             "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":"
             "{\"rootUri\":\"%s\",\"workspaceFolders\":[{\"uri\":\"%s\",\"name\":\"game\"}],\"capabilities\":%s}}",
             folder, folder, capabilities);
    handle(message);
}

static void start_in_pair_with(const char *first, const char *second, const char *capabilities)
{
    clear_sent();
    lsp_free(&server);
    lsp_init(&server, capture, NULL);
    jbuf initialize = {0};
    jb_printf(&initialize, "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{"
                           "\"workspaceFolders\":[{\"uri\":\"%s\",\"name\":\"a\"},{\"uri\":\"%s\",\"name\":\"b\"}],"
                           "\"capabilities\":%s}}", first, second, capabilities);
    handle(initialize.data);
    jb_free(&initialize);
}

// A package's part that only a game with its word has (PACKAGE_NAMED_<word>): there while the game's own file names it
PURR_TEST(lsp_a_packages_part_the_game_names)
{
    if (!find_game_dir()) return;
    make_folder("lsp_named");
    make_folder("lsp_named/game");
    make_folder("lsp_named/pk");
    write_file("lsp_named/game/purr.packages", "../pk\n");
    write_file("lsp_named/pk/purr.packages", "package Pk\n");
    write_file("lsp_named/pk/main.purr", "namespace Pk;\n#if PACKAGE_NAMED_Wanted\nconst int Wanted = 3;\n#endif\n#if PACKAGE_NAMED_Want\nerror here;\n#endif\n");
    static const char game[] = "singleton Got { int wanted = Pk.Wanted; }\nscene Main { }\n";
    write_file("lsp_named/game/main.purr", game);
    const char *dir = uri_dir();
    char root[700], uri[700];
    snprintf(root, sizeof root, "file:///%s/lsp_named/game", dir);
    snprintf(uri, sizeof uri, "file:///%s/lsp_named/game/main.purr", dir);
    start_in_with(root, "{}");
    open_uri(uri, game);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    remove_game_file("lsp_named/game/purr.packages");
    remove_game_file("lsp_named/game/main.purr");
    remove_game_file("lsp_named/pk/purr.packages");
    remove_game_file("lsp_named/pk/main.purr");
    remove_folder("lsp_named/game");
    remove_folder("lsp_named/pk");
    remove_folder("lsp_named");
    clear_sent();
    lsp_free(&server);
}

// Files searched in one game aren't the same compilation context in
// another: a shared package sees each consumer's own PACKAGE_ symbols.
PURR_TEST(lsp_workspace_symbols_of_shared_package_contexts)
{
    if (!find_game_dir()) return;
    make_folder("lsp_symbol_contexts");
    make_folder("lsp_symbol_contexts/a");
    make_folder("lsp_symbol_contexts/b");
    make_folder("lsp_symbol_contexts/pk");
    make_folder("lsp_symbol_contexts/extra");
    write_file("lsp_symbol_contexts/a/purr.packages", "../pk\n../extra\n");
    write_file("lsp_symbol_contexts/b/purr.packages", "../pk\n");
    write_file("lsp_symbol_contexts/pk/purr.packages", "package Pk\n");
    write_file("lsp_symbol_contexts/extra/purr.packages", "package Extra\n");
    static const char package[] = "namespace Pk;\n#if PACKAGE_EXTRA\nconst int WithExtra = 1;\n#else\n"
                                  "const int WithoutExtra = 2;\n#endif\n"
                                  "const int Marker = 5;\nstruct Shared { int value; int Read() { return value; } }\n";
    write_file("lsp_symbol_contexts/pk/main.purr", package);
    write_file("lsp_symbol_contexts/extra/main.purr", "namespace Extra;\nconst int Marker = 7;\n");
    const char *dir = uri_dir();
    char root_a[700], root_b[700], uri[700];
    snprintf(root_a, sizeof root_a, "file:///%s/lsp_symbol_contexts/a", dir);
    snprintf(root_b, sizeof root_b, "file:///%s/lsp_symbol_contexts/b", dir);
    snprintf(uri, sizeof uri, "file:///%s/lsp_symbol_contexts/pk/main.purr", dir);
    for (int reverse = 0; reverse < 2; reverse++) {
        start_in_with(reverse ? root_b : root_a, "{}");
        open_uri(uri, package);
        PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
        start_in_pair_with(reverse ? root_b : root_a, reverse ? root_a : root_b, "{}");
        for (int opened = 0; opened < 2; opened++) {
            if (opened) open_uri(uri, package);
            clear_sent();
            handle("{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"workspace/symbol\",\"params\":{\"query\":\"\"}}");
            const char *symbols = last_sent();
            PURR_CHECK(count(symbols, "\"name\":\"WithExtra\"") == 1);
            PURR_CHECK(count(symbols, "\"name\":\"WithoutExtra\"") == 1);
            PURR_CHECK(count(symbols, "\"name\":\"Marker\"") == 2);
            PURR_CHECK(count(symbols, "\"name\":\"Shared\"") == 1);
            PURR_CHECK(count(symbols, "\"name\":\"Read\"") == 1);
            PURR_CHECK(count(symbols, "\"location\"") == 6);
        }
    }
    remove_game_file("lsp_symbol_contexts/a/purr.packages");
    remove_game_file("lsp_symbol_contexts/b/purr.packages");
    remove_game_file("lsp_symbol_contexts/pk/purr.packages");
    remove_game_file("lsp_symbol_contexts/pk/main.purr");
    remove_game_file("lsp_symbol_contexts/extra/purr.packages");
    remove_game_file("lsp_symbol_contexts/extra/main.purr");
    remove_folder("lsp_symbol_contexts/a");
    remove_folder("lsp_symbol_contexts/b");
    remove_folder("lsp_symbol_contexts/pk");
    remove_folder("lsp_symbol_contexts/extra");
    remove_folder("lsp_symbol_contexts");
    clear_sent();
    lsp_free(&server);
}

static void write_bytes(const char *name, const char *bytes, const size_t len)
{
    char path[640];
    game_path(path, sizeof path, name);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fwrite(bytes, 1, len, f);
    fclose(f);
}

static void move_game_file(const char *from, const char *to)
{
    char a[640], b[640];
    game_path(a, sizeof a, from);
    game_path(b, sizeof b, to);
    rename(a, b);
}

static bool game_file_exists(const char *name)
{
    char path[640];
    game_path(path, sizeof path, name);
    FILE *f = fopen(path, "rb");
    if (f) fclose(f);
    return f != NULL;
}

// The first message sent with `needle` in it, or NULL.
static const char *sent_with(const char *needle)
{
    const int i = sent_for(needle);
    return i >= 0 ? sent[i] : NULL;
}

typedef struct editor_asset_registrations {
    char *watchers;
    char *filters;
} editor_asset_registrations;

// Apply the dynamic capability requests as a client does. Unchanged
// registrations remain installed even when a request sends no new capability.
static void receive_asset_registrations(editor_asset_registrations *editor)
{
    for (int i = 0; i < sent_count; i++) {
        const json *message = json_parse(sent[i], strlen(sent[i]));
        const char *method = json_str(json_get(message, "method"));
        const bool registering = method && strcmp(method, "client/registerCapability") == 0;
        const bool removing = method && strcmp(method, "client/unregisterCapability") == 0;
        if (!registering && !removing) {
            json_release();
            continue;
        }
        const json *items = json_path(message, "params", registering ? "registrations" : "unregisterations", NULL);
        for (int k = 0; items && k < items->count; k++) {
            const char *id = json_str(json_get(items->items[k], "id"));
            char **out = id && strcmp(id, "purr-assets") == 0 ? &editor->watchers
                       : id && strcmp(id, "purr-rename") == 0 ? &editor->filters : NULL;
            if (!out) continue;
            free(*out);
            *out = NULL;
            if (registering) {
                jbuf options = {0};
                jb_json(&options, json_get(items->items[k], "registerOptions"));
                *out = options.data;
            }
        }
        json_release();
    }
}

static void receive_document_diagnostics(char **last, const char *uri)
{
    for (int i = 0; i < sent_count; i++) {
        const json *message = json_parse(sent[i], strlen(sent[i]));
        const char *method = json_str(json_get(message, "method"));
        const char *document = json_str(json_path(message, "params", "uri", NULL));
        if (method && strcmp(method, "textDocument/publishDiagnostics") == 0 && document && strcmp(document, uri) == 0) {
            jbuf diagnostics = {0};
            jb_json(&diagnostics, json_path(message, "params", "diagnostics", NULL));
            free(*last);
            *last = diagnostics.data;
        }
        json_release();
    }
}

PURR_TEST(lsp_asset_registrations_cover_every_open_game)
{
    if (!find_game_dir()) return;
    make_folder("lsp_watch_games");
    make_folder("lsp_watch_games/a");
    make_folder("lsp_watch_games/b");
    make_folder("lsp_watch_games/pk");
    static const char game[] = "asset string rules = \"rules.txt\";\nscene Main { }\n";
    static const char package[] = "namespace Pk;\nasset string shared = \"shared.txt\";\n";
    write_file("lsp_watch_games/a/purr.packages", "../pk\n");
    write_file("lsp_watch_games/b/purr.packages", "../pk\n");
    write_file("lsp_watch_games/a/main.purr", game);
    write_file("lsp_watch_games/b/main.purr", game);
    write_file("lsp_watch_games/a/rules.txt", "a");
    write_file("lsp_watch_games/b/rules.txt", "b");
    write_file("lsp_watch_games/pk/purr.packages", "package Pk\n");
    write_file("lsp_watch_games/pk/main.purr", package);
    write_file("lsp_watch_games/pk/shared.txt", "shared");
    const char *dir = uri_dir();
    char roots[2][700], uris[2][700], shared[700], asset[700];
    for (int i = 0; i < 2; i++) {
        snprintf(roots[i], sizeof roots[i], "file:///%s/lsp_watch_games/%c", dir, 'a' + i);
        snprintf(uris[i], sizeof uris[i], "file:///%s/lsp_watch_games/%c/main.purr", dir, 'a' + i);
    }
    snprintf(shared, sizeof shared, "file:///%s/lsp_watch_games/pk", dir);
    snprintf(asset, sizeof asset, "file:///%s/lsp_watch_games/a/rules.txt", dir);
    char *canonical_watchers = NULL, *canonical_filters = NULL;
    for (int reverse_roots = 0; reverse_roots < 2; reverse_roots++) {
        for (int reverse_open = 0; reverse_open < 2; reverse_open++) {
            editor_asset_registrations editor = {0};
            start_in_pair_with(roots[reverse_roots], roots[!reverse_roots], ASSET_EDITOR_CAPABILITIES);
            open_uri(uris[reverse_open], game);
            receive_asset_registrations(&editor);
            open_uri(uris[!reverse_open], game);
            receive_asset_registrations(&editor);
            PURR_REQUIRE(editor.watchers && editor.filters);
            PURR_CHECK(count(editor.watchers, "\"globPattern\"") == 3);
            PURR_CHECK(count(editor.watchers, roots[0]) == 1 && count(editor.watchers, roots[1]) == 1);
            PURR_CHECK(count(editor.watchers, shared) == 1);
            PURR_CHECK(count(editor.filters, "/pk/shared.txt") == 1);
            PURR_CHECK(has(editor.filters, "/a/rules.txt") && has(editor.filters, "/b/rules.txt"));
            if (!canonical_watchers) {
                canonical_watchers = malloc(strlen(editor.watchers) + 1);
                canonical_filters = malloc(strlen(editor.filters) + 1);
                strcpy(canonical_watchers, editor.watchers);
                strcpy(canonical_filters, editor.filters);
            }
            PURR_CHECK(strcmp(editor.watchers, canonical_watchers) == 0);
            PURR_CHECK(strcmp(editor.filters, canonical_filters) == 0);
            for (int i = 0; i < 2; i++) {
                request_at(uris[i], "textDocument/hover", 0, 14, "");
                PURR_CHECK(sent_with("client/registerCapability") == NULL);
                request_at(uris[i], "textDocument/codeLens", 0, 0, "");
                PURR_CHECK(sent_with("client/registerCapability") == NULL);
            }
            clear_sent();
            handle("{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"workspace/symbol\",\"params\":{\"query\":\"\"}}");
            receive_asset_registrations(&editor);
            PURR_CHECK(strcmp(editor.watchers, canonical_watchers) == 0 && strcmp(editor.filters, canonical_filters) == 0);
            char operation[1700];
            snprintf(operation, sizeof operation, "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"workspace/willRenameFiles\","
                     "\"params\":{\"files\":[{\"oldUri\":\"%s\",\"newUri\":\"%s/moved.txt\"}]}}", asset, roots[0]);
            clear_sent();
            handle(operation);
            receive_asset_registrations(&editor);
            PURR_CHECK(has(last_sent(), "moved.txt"));
            PURR_CHECK(strcmp(editor.watchers, canonical_watchers) == 0 && strcmp(editor.filters, canonical_filters) == 0);
            write_bytes("lsp_watch_games/a/rules.txt", "\xff", 1);
            snprintf(operation, sizeof operation, "{\"jsonrpc\":\"2.0\",\"method\":\"workspace/didChangeWatchedFiles\","
                     "\"params\":{\"changes\":[{\"uri\":\"%s\",\"type\":2}]}}", asset);
            clear_sent();
            handle(operation);
            PURR_CHECK(sent_with("UTF-8") != NULL);
            receive_asset_registrations(&editor);
            PURR_CHECK(strcmp(editor.watchers, canonical_watchers) == 0);
            write_file("lsp_watch_games/a/rules.txt", "a");
            clear_sent();
            handle(operation);
            close_uri(uris[0]);
            receive_asset_registrations(&editor);
            PURR_REQUIRE(editor.watchers && editor.filters);
            PURR_CHECK(!has(editor.watchers, roots[0]) && has(editor.watchers, roots[1]) && count(editor.watchers, shared) == 1);
            PURR_CHECK(!has(editor.filters, "/a/rules.txt") && has(editor.filters, "/b/rules.txt"));
            clear_sent();
            handle("{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"workspace/symbol\",\"params\":{\"query\":\"\"}}");
            receive_asset_registrations(&editor);
            PURR_CHECK(!has(editor.watchers, roots[0]));
            open_uri(uris[0], game);
            receive_asset_registrations(&editor);
            PURR_CHECK(strcmp(editor.watchers, canonical_watchers) == 0 && strcmp(editor.filters, canonical_filters) == 0);
            open_uri(uris[1], "scene Main { }\n");
            receive_asset_registrations(&editor);
            PURR_CHECK(!has(editor.watchers, roots[1]) && has(editor.watchers, roots[0]) && count(editor.watchers, shared) == 1);
            close_uri(uris[1]);
            receive_asset_registrations(&editor);
            snprintf(operation, sizeof operation, "{\"jsonrpc\":\"2.0\",\"method\":\"workspace/didChangeWorkspaceFolders\","
                     "\"params\":{\"event\":{\"removed\":[{\"uri\":\"%s\",\"name\":\"b\"}],\"added\":[]}}}", roots[1]);
            clear_sent();
            handle(operation);
            receive_asset_registrations(&editor);
            PURR_CHECK(!has(editor.watchers, roots[1]) && has(editor.watchers, roots[0]));
            close_uri(uris[0]);
            receive_asset_registrations(&editor);
            PURR_CHECK(editor.watchers == NULL && editor.filters == NULL);
            clear_sent();
            handle("{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"workspace/symbol\",\"params\":{\"query\":\"\"}}");
            receive_asset_registrations(&editor);
            PURR_CHECK(editor.watchers == NULL && editor.filters == NULL);
        }
    }
    free(canonical_watchers);
    free(canonical_filters);
    editor_asset_registrations broad = {0};
    start_in_pair_with(roots[0], roots[1], "{\"workspace\":{\"fileOperations\":{\"dynamicRegistration\":true},"
                                         "\"didChangeWatchedFiles\":{\"dynamicRegistration\":true}}}");
    open_uri(uris[0], game);
    receive_asset_registrations(&broad);
    open_uri(uris[1], game);
    receive_asset_registrations(&broad);
    PURR_REQUIRE(broad.watchers != NULL);
    PURR_CHECK(count(broad.watchers, "**/rules.txt") == 1 && count(broad.watchers, "**/shared.txt") == 1);
    close_uri(uris[0]);
    receive_asset_registrations(&broad);
    close_uri(uris[1]);
    receive_asset_registrations(&broad);
    PURR_CHECK(broad.watchers == NULL && broad.filters == NULL);
    remove_game_file("lsp_watch_games/a/main.purr");
    remove_game_file("lsp_watch_games/a/rules.txt");
    remove_game_file("lsp_watch_games/a/purr.packages");
    remove_game_file("lsp_watch_games/b/main.purr");
    remove_game_file("lsp_watch_games/b/rules.txt");
    remove_game_file("lsp_watch_games/b/purr.packages");
    remove_game_file("lsp_watch_games/pk/main.purr");
    remove_game_file("lsp_watch_games/pk/shared.txt");
    remove_game_file("lsp_watch_games/pk/purr.packages");
    remove_game_file("lsp_watch_games/a/.purr/assets.sha256");
    remove_game_file("lsp_watch_games/a/.purr/.gitignore");
    remove_folder("lsp_watch_games/a/.purr");
    remove_game_file("lsp_watch_games/b/.purr/assets.sha256");
    remove_game_file("lsp_watch_games/b/.purr/.gitignore");
    remove_folder("lsp_watch_games/b/.purr");
    remove_folder("lsp_watch_games/a");
    remove_folder("lsp_watch_games/b");
    remove_folder("lsp_watch_games/pk");
    remove_folder("lsp_watch_games");
    clear_sent();
    lsp_free(&server);
}

// An explicit folder game can include a source whose document instead selects
// a manifest subset. Closing its other document must keep that subset's watches.
PURR_TEST(lsp_asset_registrations_keep_manifest_and_folder_contexts)
{
    if (!find_game_dir()) return;
    make_folder("lsp_watch_manifest");
    make_folder("lsp_watch_manifest/b");
    make_folder("lsp_watch_manifest/extra");
    make_folder("lsp_watch_manifest/build");
    make_folder("lsp_watch_manifest/build/tools");
    static const char a[] = "asset string alpha = \"a.txt\";\n";
    char b[400];
    write_file("lsp_watch_manifest/purr.packages", "./extra\n");
    write_file("lsp_watch_manifest/extra/purr.packages", "package Extra\n");
    write_file("lsp_watch_manifest/extra/main.purr", "namespace Extra;\nconst int Marker = 7;\n");
    write_file("lsp_watch_manifest/a.purr", a);
    write_file("lsp_watch_manifest/a.txt", "a");
    write_file("lsp_watch_manifest/b/b.txt", "b");
    write_file("lsp_watch_manifest/b/with.txt", "with");
    const char *dir = uri_dir();
    char root[700], uris[2][700], manifest[1400];
    snprintf(root, sizeof root, "file:///%s/lsp_watch_manifest", dir);
    snprintf(uris[0], sizeof uris[0], "file:///%s/lsp_watch_manifest/a.purr", dir);
    snprintf(uris[1], sizeof uris[1], "file:///%s/lsp_watch_manifest/b/b.purr", dir);
    for (int variant = 0; variant < 4; variant++) {
        const bool folder = (variant & 1) != 0;
        const bool invalid_folder_branch = (variant & 2) != 0;
        snprintf(b, sizeof b, "#if PACKAGE_EXTRA\nasset string beta = \"with.txt\";\nconst int Mode = %s;\n#else\n"
                 "asset string beta = \"b.txt\";\nconst int Mode = 22;\n#endif\nscene Main { }\n",
                 invalid_folder_branch ? "Missing" : "11");
        write_file("lsp_watch_manifest/b/b.purr", b);
        snprintf(manifest, sizeof manifest, "subset\t%s/lsp_watch_manifest/b/%s\n", game_dir, folder ? "" : "b.purr");
        write_file("lsp_watch_manifest/build/tools/games.txt", manifest);
        for (int scenario = 0; scenario < 4; scenario++) {
            const int reverse_open = scenario & 1;
            const bool deferred = (scenario & 2) != 0;
            editor_asset_registrations editor = {0};
            char *b_diagnostics = NULL;
            start_in_with(root, ASSET_EDITOR_CAPABILITIES);
            server.defer = deferred;
            open_uri(uris[reverse_open], reverse_open ? b : a);
            if (!deferred) {
                PURR_REQUIRE(sent_for(uris[reverse_open]) >= 0);
                PURR_CHECK(has(sent[sent_for(uris[reverse_open])], "\"diagnostics\":[]"));
                receive_asset_registrations(&editor);
                receive_document_diagnostics(&b_diagnostics, uris[1]);
            }
            open_uri(uris[!reverse_open], reverse_open ? a : b);
            if (deferred) lsp_settle(&server);
            PURR_REQUIRE(sent_for(uris[!reverse_open]) >= 0);
            PURR_CHECK(has(sent[sent_for(uris[!reverse_open])], "\"diagnostics\":[]"));
            receive_asset_registrations(&editor);
            receive_document_diagnostics(&b_diagnostics, uris[1]);
            PURR_REQUIRE(b_diagnostics != NULL);
            PURR_CHECK(strcmp(b_diagnostics, "[]") == 0);
            PURR_REQUIRE(editor.watchers && editor.filters);
            PURR_CHECK(count(editor.watchers, "\"globPattern\"") == 3);
            PURR_CHECK(count(editor.watchers, "a.txt") == 1 && count(editor.watchers, "b.txt") == 1);
            PURR_CHECK(count(editor.watchers, "with.txt") == 1);
            if (!deferred) {
                // b's own requests must still use its manifest's #if branch.
                PURR_CHECK(has(request_at(uris[0], "textDocument/hover", 0, 14, ""), "alpha"));
                PURR_CHECK(has(request_at(uris[1], "textDocument/hover", 5, 11, ""), "Mode = 22"));
                PURR_CHECK(has(request_at(uris[0], "textDocument/hover", 0, 14, ""), "alpha"));
                PURR_CHECK(has(request_at(uris[1], "textDocument/hover", 5, 11, ""), "Mode = 22"));
                clear_sent();
                handle("{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"workspace/symbol\",\"params\":{\"query\":\"\"}}");
                PURR_CHECK(count(last_sent(), "\"name\":\"alpha\"") == 1);
                PURR_CHECK(count(last_sent(), "\"name\":\"beta\"") == 2);
                PURR_CHECK(count(last_sent(), "\"name\":\"Mode\"") == 2);
                receive_asset_registrations(&editor);
            }
            close_uri(uris[0]);
            receive_asset_registrations(&editor);
            PURR_REQUIRE(editor.watchers && editor.filters);
            PURR_CHECK(count(editor.watchers, "\"globPattern\"") == 1);
            PURR_CHECK(!has(editor.watchers, "a.txt") && !has(editor.watchers, "with.txt") && has(editor.watchers, "b.txt"));
            PURR_CHECK(!has(editor.filters, "a.txt") && has(editor.filters, "b.txt"));
            close_uri(uris[1]);
            receive_asset_registrations(&editor);
            PURR_CHECK(editor.watchers == NULL && editor.filters == NULL);
            free(b_diagnostics);
        }
    }
    remove_game_file("lsp_watch_manifest/a.purr");
    remove_game_file("lsp_watch_manifest/a.txt");
    remove_game_file("lsp_watch_manifest/purr.packages");
    remove_game_file("lsp_watch_manifest/b/b.purr");
    remove_game_file("lsp_watch_manifest/b/b.txt");
    remove_game_file("lsp_watch_manifest/b/with.txt");
    remove_game_file("lsp_watch_manifest/extra/main.purr");
    remove_game_file("lsp_watch_manifest/extra/purr.packages");
    remove_game_file("lsp_watch_manifest/build/tools/games.txt");
    remove_game_file("lsp_watch_manifest/.purr/assets.sha256");
    remove_game_file("lsp_watch_manifest/.purr/.gitignore");
    remove_folder("lsp_watch_manifest/.purr");
    remove_folder("lsp_watch_manifest/b");
    remove_folder("lsp_watch_manifest/extra");
    remove_folder("lsp_watch_manifest/build/tools");
    remove_folder("lsp_watch_manifest/build");
    remove_folder("lsp_watch_manifest");
    clear_sent();
    lsp_free(&server);
}

PURR_TEST(lsp_open_contexts_keep_innermost_workspace_root)
{
    if (!find_game_dir()) return;
    make_folder("lsp_watch_nested");
    make_folder("lsp_watch_nested/inner");
    static const char parent[] = "asset string alpha = \"a.txt\";\nconst int ParentOnly = 17;\n";
    static const char child[] = "asset string beta = \"b.txt\";\nint Read() { return ParentOnly; }\nscene Main { }\n";
    write_file("lsp_watch_nested/a.purr", parent);
    write_file("lsp_watch_nested/a.txt", "a");
    write_file("lsp_watch_nested/inner/b.purr", child);
    write_file("lsp_watch_nested/inner/b.txt", "b");
    const char *dir = uri_dir();
    char roots[2][700], uris[2][700];
    snprintf(roots[0], sizeof roots[0], "file:///%s/lsp_watch_nested", dir);
    snprintf(roots[1], sizeof roots[1], "file:///%s/lsp_watch_nested/inner", dir);
    snprintf(uris[0], sizeof uris[0], "file:///%s/lsp_watch_nested/a.purr", dir);
    snprintf(uris[1], sizeof uris[1], "file:///%s/lsp_watch_nested/inner/b.purr", dir);
    for (int scenario = 0; scenario < 4; scenario++) {
        const int reverse_roots = scenario & 1;
        const int reverse_open = (scenario >> 1) & 1;
        editor_asset_registrations editor = {0};
        char *child_diagnostics = NULL;
        start_in_pair_with(roots[reverse_roots], roots[!reverse_roots], ASSET_EDITOR_CAPABILITIES);
        open_uri(uris[reverse_open], reverse_open ? child : parent);
        receive_asset_registrations(&editor);
        receive_document_diagnostics(&child_diagnostics, uris[1]);
        open_uri(uris[!reverse_open], reverse_open ? parent : child);
        receive_asset_registrations(&editor);
        receive_document_diagnostics(&child_diagnostics, uris[1]);
        PURR_REQUIRE(child_diagnostics != NULL && editor.watchers != NULL);
        PURR_CHECK(has(child_diagnostics, "ParentOnly") && strcmp(child_diagnostics, "[]") != 0);
        PURR_CHECK(count(editor.watchers, "\"globPattern\"") == 2);
        PURR_CHECK(has(request_at(uris[0], "textDocument/hover", 1, 12, ""), "ParentOnly = 17"));
        PURR_CHECK(has(request_at(uris[1], "textDocument/hover", 1, 22, ""), "\"result\":null"));
        close_uri(uris[0]);
        receive_asset_registrations(&editor);
        PURR_REQUIRE(editor.watchers != NULL);
        PURR_CHECK(count(editor.watchers, "\"globPattern\"") == 1 && has(editor.watchers, "b.txt"));
        close_uri(uris[1]);
        receive_asset_registrations(&editor);
        PURR_CHECK(editor.watchers == NULL && editor.filters == NULL);
        free(child_diagnostics);
    }
    remove_game_file("lsp_watch_nested/a.purr");
    remove_game_file("lsp_watch_nested/a.txt");
    remove_game_file("lsp_watch_nested/inner/b.purr");
    remove_game_file("lsp_watch_nested/inner/b.txt");
    remove_game_file("lsp_watch_nested/inner/.purr/assets.sha256");
    remove_game_file("lsp_watch_nested/inner/.purr/.gitignore");
    remove_folder("lsp_watch_nested/inner/.purr");
    remove_game_file("lsp_watch_nested/.purr/assets.sha256");
    remove_game_file("lsp_watch_nested/.purr/.gitignore");
    remove_folder("lsp_watch_nested/.purr");
    remove_folder("lsp_watch_nested/inner");
    remove_folder("lsp_watch_nested");
    clear_sent();
    lsp_free(&server);
}

// Fixed whole-second metadata lets replacements exercise explicit watch
// invalidation independently of the filesystem's timestamp resolution.
static void pin_file_time(const char *name)
{
    char path[640];
    game_path(path, sizeof path, name);
#ifdef _WIN32
    struct _utimbuf time = {1700000000, 1700000000};
    PURR_CHECK(_utime(path, &time) == 0);
#else
    struct utimbuf time = {1700000000, 1700000000};
    PURR_CHECK(utime(path, &time) == 0);
#endif
}

// A file written over a moment after it was read, its size and time as they were. Only the system's own time of the
// change tells the two apart, and some systems move that on every few milliseconds: written until it says another
static void rewrite_file(const char *name, const char *text)
{
    char path[640];
    game_path(path, sizeof path, name);
    unsigned long long size = 0, before = 0, now = 0;
    PURR_REQUIRE(folder_file_version(path, &size, &before));
    for (int i = 0; i < 100000 && (now == 0 || now == before); i++) {
        write_file(name, text);
        pin_file_time(name);
        PURR_REQUIRE(folder_file_version(path, &size, &now));
    }
    PURR_CHECK(now != before);
}

static void notify_file(const char *uri, const int type)
{
    char message[1024];
    snprintf(message, sizeof message,
             "{\"jsonrpc\":\"2.0\",\"method\":\"workspace/didChangeWatchedFiles\",\"params\":{\"changes\":"
             "[{\"uri\":\"%s\",\"type\":%d}]}}", uri, type);
    clear_sent();
    handle(message);
}

PURR_TEST(lsp_asset_notifications_override_unchanged_metadata)
{
    if (!find_game_dir()) return;
    make_folder("lsp_asset_watch");
    static const char main[] = "asset string words = \"words.txt\";\n"
                               "struct Corner { float3 position; }\n"
                               "asset Mesh<Corner> triangle = \"shape.gltf\";\nscene Main { }\n";
    static const char gltf[] = "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"uri\":\"shape.bin\",\"byteLength\":42}],"
                               "\"bufferViews\":[{\"buffer\":0,\"byteLength\":36},{\"buffer\":0,\"byteOffset\":36,\"byteLength\":6}],"
                               "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
                               "{\"bufferView\":1,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"}],"
                               "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1}]}]}";
    unsigned char buffer[42] = {0};
    buffer[14] = buffer[30] = 0x80; // (0,0,0), (1,0,0), (0,1,0), as little-endian floats
    buffer[15] = buffer[31] = 0x3f;
    buffer[38] = 1;
    buffer[40] = 2;
    write_file("lsp_asset_watch/main.purr", main);
    write_file("lsp_asset_watch/words.txt", "one\n");
    write_file("lsp_asset_watch/shape.gltf", gltf);
    write_bytes("lsp_asset_watch/shape.bin", (const char *)buffer, sizeof buffer);
    pin_file_time("lsp_asset_watch/words.txt");
    pin_file_time("lsp_asset_watch/shape.bin");
    char root[700], uri_main[700], uri_words[700], uri_buffer[700], uri_spare[700], message[2048];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_asset_watch", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_asset_watch/main.purr", dir);
    snprintf(uri_words, sizeof uri_words, "file:///%s/lsp_asset_watch/words.txt", dir);
    snprintf(uri_buffer, sizeof uri_buffer, "file:///%s/lsp_asset_watch/shape.bin", dir);
    snprintf(uri_spare, sizeof uri_spare, "file:///%s/lsp_asset_watch/spare.txt", dir);
    start_in(root);
    open_uri(uri_main, main);
    PURR_CHECK(has(sent_with(uri_main), "\"diagnostics\":[]"));

    // Changed bytes of the same size and time override a cached successful decode.
    write_bytes("lsp_asset_watch/words.txt", "\xffne\n", 4);
    pin_file_time("lsp_asset_watch/words.txt");
    notify_file(uri_words, 2);
    PURR_CHECK(has(sent_with(uri_main), "'words.txt' isn't UTF-8 text"));
    write_file("lsp_asset_watch/words.txt", "one\n");
    pin_file_time("lsp_asset_watch/words.txt");
    notify_file(uri_words, 2);
    PURR_CHECK(has(sent_with(uri_main), "\"diagnostics\":[]"));

    // The .gltf itself is unchanged; its external buffer's notification invalidates it too.
    buffer[40] = 3;
    write_bytes("lsp_asset_watch/shape.bin", (const char *)buffer, sizeof buffer);
    pin_file_time("lsp_asset_watch/shape.bin");
    notify_file(uri_buffer, 2);
    PURR_CHECK(has(sent_with(uri_main), "\"severity\":1") && has(sent_with(uri_main), "shape.gltf"));
    buffer[40] = 2;
    write_bytes("lsp_asset_watch/shape.bin", (const char *)buffer, sizeof buffer);
    pin_file_time("lsp_asset_watch/shape.bin");
    notify_file(uri_buffer, 2);
    PURR_CHECK(has(sent_with(uri_main), "\"diagnostics\":[]"));

    remove_game_file("lsp_asset_watch/words.txt");
    notify_file(uri_words, 3);
    PURR_CHECK(has(sent_with(uri_main), "no file at 'words.txt'"));
    write_bytes("lsp_asset_watch/words.txt", "\xffne\n", 4);
    pin_file_time("lsp_asset_watch/words.txt");
    notify_file(uri_words, 1);
    PURR_CHECK(has(sent_with(uri_main), "'words.txt' isn't UTF-8 text"));

    write_file("lsp_asset_watch/spare.txt", "two\n");
    pin_file_time("lsp_asset_watch/spare.txt");
    open_uri(uri_main, "asset string spare = \"spare.txt\";\nscene Main { }\n");
    PURR_CHECK(has(sent_with(uri_main), "\"diagnostics\":[]"));
    remove_game_file("lsp_asset_watch/spare.txt");
    move_game_file("lsp_asset_watch/words.txt", "lsp_asset_watch/spare.txt");
    snprintf(message, sizeof message,
             "{\"jsonrpc\":\"2.0\",\"method\":\"workspace/didRenameFiles\",\"params\":{\"files\":"
             "[{\"oldUri\":\"%s\",\"newUri\":\"%s\"}]}}", uri_words, uri_spare);
    clear_sent();
    handle(message);
    PURR_CHECK(has(sent_with(uri_main), "'spare.txt' isn't UTF-8 text"));

    remove_game_file("lsp_asset_watch/main.purr");
    remove_game_file("lsp_asset_watch/spare.txt");
    remove_game_file("lsp_asset_watch/shape.gltf");
    remove_game_file("lsp_asset_watch/shape.bin");
    remove_game_file("lsp_asset_watch/.purr/assets.sha256");
    remove_game_file("lsp_asset_watch/.purr/.gitignore");
    remove_folder("lsp_asset_watch/.purr");
    remove_folder("lsp_asset_watch");
    clear_sent();
    lsp_free(&server);
}

// Closing a dependency discards its unsaved text. Its remaining consumers
// get disk-based diagnostics again, without refreshing unrelated games or
// reviving diagnostics for the document whose editor tab just closed.
PURR_TEST(lsp_close_refreshes_dependent_diagnostics)
{
    if (!find_game_dir()) return;
    make_folder("lsp_close");
    make_folder("lsp_close/a");
    make_folder("lsp_close/b");
    static const char body[] = "singleton Body { int value; }\n";
    static const char changed[] = "singleton Changed { int value; }\n";
    static const char main[] = "scene Main { }\nsystem Tick(mut Body body) { body.value += 1; }\n";
    write_file("lsp_close/a/body.purr", body);
    write_file("lsp_close/a/main.purr", main);
    write_file("lsp_close/b/main.purr", "scene Main { }\n");
    const char *dir = uri_dir();
    char root_a[700], root_b[700], uri_main[700], uri_body[700], uri_encoded[700], uri_other[700];
    snprintf(root_a, sizeof root_a, "file:///%s/lsp_close/a", dir);
    snprintf(root_b, sizeof root_b, "file:///%s/lsp_close/b", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_close/a/main.purr", dir);
    snprintf(uri_body, sizeof uri_body, "file:///%s/lsp_close/a/body.purr", dir);
    snprintf(uri_encoded, sizeof uri_encoded, "file:///%s/lsp_close/a/body%%2Epurr", dir);
    snprintf(uri_other, sizeof uri_other, "file:///%s/lsp_close/b/main.purr", dir);
    for (int deferred = 0; deferred < 2; deferred++) {
        const char *closed = deferred ? uri_encoded : uri_body;
        start_in_pair_with(root_a, root_b, "{}");
        open_uri(uri_main, main);
        PURR_CHECK(has(sent_with(uri_main), "\"diagnostics\":[]"));
        open_uri(uri_other, "scene Main { }\n");
        open_uri(closed, body);
        open_uri(closed, changed);
        PURR_CHECK(server.doc_count == 3);
        PURR_CHECK(has(sent_with(uri_main), "unknown component or singleton 'Body'"));
        server.defer = deferred != 0;
        close_uri(closed);
        if (deferred) {
            PURR_CHECK(sent_count == 1 && has(sent[0], closed) && has(sent[0], "\"diagnostics\":[]"));
            PURR_CHECK(server.unsettled_count == 2);
            lsp_settle(&server);
        }
        PURR_CHECK(server.doc_count == 2 && server.unsettled_count == 0 && sent_count == 2);
        PURR_REQUIRE(sent_with(uri_main) != NULL);
        PURR_CHECK(has(sent_with(uri_main), "\"diagnostics\":[]"));
        PURR_CHECK(sent_with(uri_other) == NULL);
        PURR_CHECK(has(sent[0], closed) && has(sent[0], "\"diagnostics\":[]"));
        PURR_CHECK(has(request_at(uri_main, "textDocument/hover", 1, 16, ""), "singleton Body"));
        const unsigned changes = server.changes;
        close_uri(closed);
        PURR_CHECK(server.changes == changes && sent_count == 1 && has(sent[0], "\"diagnostics\":[]"));
        lsp_settle(&server);
        PURR_CHECK(sent_count == 1);
    }
    // Disk errors in the closed file mustn't resurrect its diagnostics.
    write_file("lsp_close/a/body.purr", "singleton Body { int value = missing; }\n");
    start_in_pair_with(root_a, root_b, "{}");
    open_uri(uri_main, main);
    open_uri(uri_body, body);
    close_uri(uri_body);
    PURR_CHECK(sent_count == 2 && has(sent[0], uri_body) && has(sent[0], "\"diagnostics\":[]"));
    PURR_REQUIRE(sent_with(uri_main) != NULL);
    PURR_CHECK(has(sent_with(uri_main), "\"diagnostics\":[]"));
    PURR_CHECK(!has(sent[1], "missing") && !has(sent[1], uri_body));
    write_file("lsp_close/a/body.purr", body);
    open_uri(uri_body, body);
    open_uri(uri_encoded, changed);
    close_uri(uri_body);
    PURR_CHECK(server.doc_count == 2 && sent_count == 3);
    PURR_REQUIRE(sent_with(uri_main) != NULL && sent_with(uri_encoded) != NULL);
    PURR_CHECK(has(sent_with(uri_main), "unknown component or singleton 'Body'"));
    PURR_CHECK(has(sent_with(uri_encoded), "\"diagnostics\":[]"));
    close_uri(uri_encoded);
    PURR_REQUIRE(sent_with(uri_main) != NULL);
    PURR_CHECK(has(sent_with(uri_main), "\"diagnostics\":[]"));
    remove_game_file("lsp_close/a/body.purr");
    remove_game_file("lsp_close/a/main.purr");
    remove_game_file("lsp_close/b/main.purr");
    remove_folder("lsp_close/a");
    remove_folder("lsp_close/b");
    remove_folder("lsp_close");
    clear_sent();
    lsp_free(&server);
}

// Asks the server what to rewrite before `old` is renamed to `now` (paths from
// game_dir), and returns the reply.
static const char *will_rename(const char *old, const char *now)
{
    const char *dir = uri_dir();
    char message[2048];
    snprintf(message, sizeof message,
             "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"workspace/willRenameFiles\",\"params\":{\"files\":[{\"oldUri\":"
             "\"file:///%s/%s\",\"newUri\":\"file:///%s/%s\"}]}}",
             dir, old, dir, now);
    clear_sent();
    handle(message);
    return last_sent();
}

// Renaming a file or folder rewrites every asset path to it, each relative to its own file; globs aren't rewritten.
PURR_TEST(lsp_asset_rename_rewrites_paths)
{
    if (!find_game_dir()) return;
    make_folder("lsp_as");
    make_folder("lsp_as/game");
    make_folder("lsp_as/game/a");
    make_folder("lsp_as/game/a/art");
    make_folder("lsp_as/game/a/img");
    make_folder("lsp_as/game/b");
    make_folder("lsp_as/pk");
    make_folder("lsp_as/pk/docs");
    static const char x_file[] = "asset Grid2<Color> hero = \"art/hero.png\";\n"
                                 "asset List<Grid2<Color>> run = \"art/*.png\";\n"
                                 "scene Main { }\n";
    static const char y_file[] = "asset List<byte> bytes = \"../a/art/hero.png\";\n";
    static const char p_file[] = "namespace Pk;\nasset string notes = \"notes.txt\";\n";
    write_file("lsp_as/game/purr.packages", "../pk\n");
    write_file("lsp_as/game/a/x.purr", x_file);
    write_file("lsp_as/game/b/y.purr", y_file);
    write_file("lsp_as/pk/purr.packages", "package Pk\n");
    write_file("lsp_as/pk/p.purr", p_file);
    write_bytes("lsp_as/game/a/art/hero.png", "PNG one", 7);
    write_file("lsp_as/pk/notes.txt", "hello\n");
    char root[700], uri_x[700], uri_y[700], uri_p[700];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_as/game", dir);
    snprintf(uri_x, sizeof uri_x, "file:///%s/lsp_as/game/a/x.purr", dir);
    snprintf(uri_y, sizeof uri_y, "file:///%s/lsp_as/game/b/y.purr", dir);
    snprintf(uri_p, sizeof uri_p, "file:///%s/lsp_as/pk/p.purr", dir);

    start_in_with(root, ASSET_EDITOR_CAPABILITIES);
    PURR_CHECK(!has(last_sent(), "fileOperations"));
    clear_sent();
    handle("{\"jsonrpc\":\"2.0\",\"method\":\"initialized\",\"params\":{}}");
    PURR_CHECK(sent_count == 1 && has(sent[0], "{\"globPattern\":\"**/*.purr\"}"));

    open_uri(uri_x, x_file);
    const char *registered = sent_with("\"method\":\"workspace/willRenameFiles\"");
    PURR_REQUIRE(registered != NULL);
    PURR_CHECK(has(registered, "\"id\":\"purr-rename\"") && has(registered, "\"id\":\"purr-renamed\""));
    PURR_CHECK(has(registered, "\"method\":\"workspace/didRenameFiles\""));
    PURR_CHECK(has(registered, "lsp_as/game/a/art/hero.png\",\"matches\":\"file\",\"options\":{\"ignoreCase\":true}"));
    PURR_CHECK(has(registered, "lsp_as/game/a/art\",\"matches\":\"folder\""));
    PURR_CHECK(has(registered, "lsp_as/game/a\",\"matches\":\"folder\""));
    PURR_CHECK(has(registered, "lsp_as/game\",\"matches\":\"folder\""));
    PURR_CHECK(has(registered, "lsp_as/pk/notes.txt\",\"matches\":\"file\""));
    PURR_CHECK(has(registered, "lsp_as/pk\",\"matches\":\"folder\""));
    PURR_CHECK(!has(registered, "lsp_as\",\"matches\":\"folder\""));
    PURR_CHECK(!has(registered, "*.png"));
    PURR_CHECK(count(registered, "lsp_as/game/a/art/hero.png\",\"matches\":\"file\"") == 2);
    const char *watched = sent_with("\"id\":\"purr-assets\"");
    PURR_REQUIRE(watched != NULL);
    PURR_CHECK(has(watched, "lsp_as/game/a/art\",\"pattern\":\"hero.png\"}"));
    PURR_CHECK(has(watched, "lsp_as/game/a/art\",\"pattern\":\"*.png\"}"));
    PURR_CHECK(has(watched, "lsp_as/pk\",\"pattern\":\"notes.txt\"}"));
    PURR_CHECK(!has(sent_with(uri_x), "there's no file"));
    PURR_CHECK(!has(sent_with(uri_y), "there's no file"));
    PURR_CHECK(!has(sent_with(uri_p), "there's no file"));

    // Nothing changed: no registration again
    open_uri(uri_y, y_file);
    PURR_CHECK(sent_with("client/registerCapability") == NULL);

    const char *reply = will_rename("lsp_as/game/a/art/hero.png", "lsp_as/game/a/img/hero.png");
    PURR_CHECK(has(reply, uri_x) && has(reply, uri_y) && !has(reply, uri_p));
    PURR_CHECK(has(reply, "\"newText\":\"img/hero.png\"") && has(reply, "\"newText\":\"../a/img/hero.png\""));
    PURR_CHECK(count(reply, "\"newText\"") == 2);
    PURR_CHECK(has(reply, "\"range\":{\"start\":{\"line\":0,\"character\":27},\"end\":{\"line\":0,\"character\":39}}"));

    reply = will_rename("lsp_as/game/a/art", "lsp_as/game/a/img");
    PURR_CHECK(has(reply, "\"newText\":\"img/hero.png\"") && has(reply, "\"newText\":\"../a/img/hero.png\""));
    PURR_CHECK(count(reply, "\"newText\"") == 2);

    reply = will_rename("lsp_as/game/a", "lsp_as/game/c");
    PURR_CHECK(!has(reply, uri_x) && has(reply, uri_y));
    PURR_CHECK(has(reply, "\"newText\":\"../c/art/hero.png\"") && count(reply, "\"newText\"") == 1);

    reply = will_rename("lsp_as/pk/notes.txt", "lsp_as/pk/docs/notes.txt");
    PURR_CHECK(has(reply, uri_p) && has(reply, "\"newText\":\"docs/notes.txt\"") && count(reply, "\"newText\"") == 1);

    reply = will_rename("lsp_as/game/b/other.txt", "lsp_as/game/b/else.txt");
    PURR_CHECK(has(reply, "\"result\":{\"changes\":{}}"));

    clear_sent();
    handle("{\"jsonrpc\":\"2.0\",\"method\":\"workspace/didRenameFiles\",\"params\":{\"files\":[]}}");
    PURR_CHECK(sent_with(uri_x) != NULL && sent_with(uri_y) != NULL);

    remove_game_file("lsp_as/game/purr.packages");
    remove_game_file("lsp_as/game/a/x.purr");
    remove_game_file("lsp_as/game/b/y.purr");
    remove_game_file("lsp_as/pk/purr.packages");
    remove_game_file("lsp_as/pk/p.purr");
    remove_game_file("lsp_as/game/a/art/hero.png");
    remove_game_file("lsp_as/pk/notes.txt");
    remove_game_file("lsp_as/game/.purr/assets.sha256");
    remove_game_file("lsp_as/game/.purr/.gitignore");
    remove_folder("lsp_as/game/.purr");
    remove_folder("lsp_as/game/a/art");
    remove_folder("lsp_as/game/a/img");
    remove_folder("lsp_as/game/a");
    remove_folder("lsp_as/game/b");
    remove_folder("lsp_as/game");
    remove_folder("lsp_as/pk/docs");
    remove_folder("lsp_as/pk");
    remove_folder("lsp_as");
    clear_sent();
    lsp_free(&server);
}

// A batch rename keeps every named file's path, even past 64 files in one request.
PURR_TEST(lsp_asset_rename_large_batch)
{
    if (!find_game_dir()) return;
    enum { FILES = 70 };
    make_folder("lsp_batch");
    make_folder("lsp_batch/before");
    make_folder("lsp_batch/after");
    jbuf source = {0};
    for (int i = 0; i < FILES; i++) {
        char file[128];
        snprintf(file, sizeof file, "lsp_batch/before/file%d.bin", i);
        write_bytes(file, "data", 4);
        jb_printf(&source, "asset List<byte> file%d = \"before/file%d.bin\";\n", i, i);
    }
    jb_put(&source, "scene Main { }\n");
    write_file("lsp_batch/main.purr", source.data);
    const char *dir = uri_dir();
    char root[700], uri_main[700];
    snprintf(root, sizeof root, "file:///%s/lsp_batch", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_batch/main.purr", dir);
    start_in_with(root, ASSET_EDITOR_CAPABILITIES);
    open_uri(uri_main, source.data);
    const char *diagnostics = sent_with(uri_main);
    PURR_REQUIRE(diagnostics != NULL);
    PURR_CHECK(has(diagnostics, "\"diagnostics\":[]"));

    jbuf request = {0};
    jb_put(&request, "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"workspace/willRenameFiles\",\"params\":{\"files\":[");
    for (int i = 0; i < FILES; i++) {
        if (i) jb_put(&request, ",");
        jb_printf(&request, "{\"oldUri\":\"file:///%s/lsp_batch/before/file%d.bin\","
                            "\"newUri\":\"file:///%s/lsp_batch/after/file%d.bin\"}", dir, i, dir, i);
    }
    jb_put(&request, "]}}");
    clear_sent();
    handle(request.data);
    PURR_CHECK(count(last_sent(), "\"newText\"") == FILES);
    const char *edited = apply_reply(source.data, uri_main);
    for (int i = 0; i < FILES; i++) {
        char expected[128];
        snprintf(expected, sizeof expected, "asset List<byte> file%d = \"after/file%d.bin\";", i, i);
        PURR_CHECK(has(edited, expected));
    }
    PURR_CHECK(!has(edited, "before/"));

    for (int i = 0; i < FILES; i++) {
        char file[128];
        snprintf(file, sizeof file, "lsp_batch/before/file%d.bin", i);
        remove_game_file(file);
    }
    remove_game_file("lsp_batch/main.purr");
    remove_game_file("lsp_batch/.purr/assets.sha256");
    remove_game_file("lsp_batch/.purr/.gitignore");
    remove_folder("lsp_batch/.purr");
    remove_folder("lsp_batch/before");
    remove_folder("lsp_batch/after");
    remove_folder("lsp_batch");
    jb_free(&source);
    jb_free(&request);
    clear_sent();
    lsp_free(&server);
}

// One rename request can include separate games. Their shared package's
// document gets one edit array, containing the paths affected by the whole
// batch, regardless of which game's rename comes first.
PURR_TEST(lsp_asset_rename_multiple_games)
{
    if (!find_game_dir()) return;
    make_folder("lsp_batch_games");
    make_folder("lsp_batch_games/a");
    make_folder("lsp_batch_games/a/art");
    make_folder("lsp_batch_games/a/sprites");
    make_folder("lsp_batch_games/b");
    make_folder("lsp_batch_games/b/art");
    make_folder("lsp_batch_games/pk");
    make_folder("lsp_batch_games/extra");
    static const char game[] = "asset List<byte> bytes = \"art/old.bin\";\n"
                               "asset List<byte> shared = \"../pk/old.bin\";\n"
                               "scene Main { }\n";
    static const char package[] = "namespace Pk;\n"
                                  "asset List<byte> data = \"old.bin\";\n"
                                  "asset List<byte> fromA = \"../a/art/old.bin\";\n"
                                  "asset List<byte> fromB = \"../b/art/old.bin\";\n"
                                  "#if PACKAGE_EXTRA\n"
                                  "asset List<byte> extra = \"../b/art/old.bin\";\n"
                                  "#else\n"
                                  "asset List<byte> base = \"../a/art/old.bin\";\n"
                                  "#endif\n";
    write_file("lsp_batch_games/a/purr.packages", "../pk\n");
    write_file("lsp_batch_games/b/purr.packages", "../pk\n../extra\n");
    write_file("lsp_batch_games/pk/purr.packages", "package Pk\n");
    write_file("lsp_batch_games/extra/purr.packages", "package Extra\n");
    write_file("lsp_batch_games/extra/main.purr", "namespace Extra;\n");
    write_file("lsp_batch_games/a/main.purr", game);
    write_file("lsp_batch_games/b/main.purr", game);
    write_file("lsp_batch_games/pk/main.purr", package);
    write_bytes("lsp_batch_games/a/art/old.bin", "a", 1);
    write_bytes("lsp_batch_games/b/art/old.bin", "b", 1);
    write_bytes("lsp_batch_games/pk/old.bin", "pk", 2);
    const char *dir = uri_dir();
    char root_a[700], root_b[700], uri_a[700], uri_b[700], uri_pk[700];
    snprintf(root_a, sizeof root_a, "file:///%s/lsp_batch_games/a", dir);
    snprintf(root_b, sizeof root_b, "file:///%s/lsp_batch_games/b", dir);
    snprintf(uri_a, sizeof uri_a, "file:///%s/lsp_batch_games/a/main.purr", dir);
    snprintf(uri_b, sizeof uri_b, "file:///%s/lsp_batch_games/b/main.purr", dir);
    snprintf(uri_pk, sizeof uri_pk, "file:///%s/lsp_batch_games/pk/main.purr", dir);
    start_in_pair_with(root_a, root_b, ASSET_EDITOR_CAPABILITIES);
    open_uri(uri_a, game);
    PURR_REQUIRE(sent_with(uri_a) != NULL);
    PURR_CHECK(has(sent_with(uri_a), "\"diagnostics\":[]"));
    open_uri(uri_b, game);
    PURR_REQUIRE(sent_with(uri_b) != NULL);
    PURR_CHECK(has(sent_with(uri_b), "\"diagnostics\":[]"));

    static const char *const old[] = {"a/art", "b/art/old.bin", "pk/old.bin"};
    static const char *const moved[] = {"a/sprites", "b/art/new.bin", "pk/new.bin"};
    for (int reverse = 0; reverse < 2; reverse++) {
        jbuf request = {0};
        jb_put(&request, "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"workspace/willRenameFiles\",\"params\":{\"files\":[");
        for (int i = 0; i < 3; i++) {
            const int rename = reverse && i < 2 ? 1 - i : i;
            if (i) jb_put(&request, ",");
            jb_printf(&request, "{\"oldUri\":\"file:///%s/lsp_batch_games/%s\","
                                "\"newUri\":\"file:///%s/lsp_batch_games/%s\"}",
                      dir, old[rename], dir, moved[rename]);
        }
        jb_put(&request, "]}}");
        clear_sent();
        handle(request.data);
        const char *reply = last_sent();
        PURR_CHECK(count(reply, uri_a) == 1 && count(reply, uri_b) == 1 && count(reply, uri_pk) == 1);
        PURR_CHECK(count(reply, "\"newText\"") == 9);
        const char *edited = apply_reply(game, uri_a);
        PURR_CHECK(has(edited, "bytes = \"sprites/old.bin\";") && has(edited, "shared = \"../pk/new.bin\";"));
        edited = apply_reply(game, uri_b);
        PURR_CHECK(has(edited, "bytes = \"art/new.bin\";") && has(edited, "shared = \"../pk/new.bin\";"));
        edited = apply_reply(package, uri_pk);
        PURR_CHECK(has(edited, "data = \"new.bin\";") && has(edited, "fromA = \"../a/sprites/old.bin\";")
                   && has(edited, "fromB = \"../b/art/new.bin\";"));
        PURR_CHECK(has(edited, "extra = \"../b/art/new.bin\";") && has(edited, "base = \"../a/sprites/old.bin\";"));
        jb_free(&request);
    }

    for (int reverse = 0; reverse < 2; reverse++) {
        start_in_pair_with(reverse ? root_b : root_a, reverse ? root_a : root_b, ASSET_EDITOR_CAPABILITIES);
        open_uri(uri_a, game);
        open_uri(uri_b, game);
        const char *reply = will_rename("lsp_batch_games/pk/old.bin", "lsp_batch_games/pk/new.bin");
        PURR_CHECK(count(reply, uri_a) == 1 && count(reply, uri_b) == 1 && count(reply, uri_pk) == 1);
        PURR_CHECK(count(reply, "\"newText\"") == 3);
        const char *edited = apply_reply(game, uri_a);
        PURR_CHECK(has(edited, "bytes = \"art/old.bin\";") && has(edited, "shared = \"../pk/new.bin\";"));
        edited = apply_reply(game, uri_b);
        PURR_CHECK(has(edited, "bytes = \"art/old.bin\";") && has(edited, "shared = \"../pk/new.bin\";"));
        edited = apply_reply(package, uri_pk);
        PURR_CHECK(has(edited, "data = \"new.bin\";") && has(edited, "fromA = \"../a/art/old.bin\";")
                   && has(edited, "fromB = \"../b/art/old.bin\";"));
    }

    remove_game_file("lsp_batch_games/a/purr.packages");
    remove_game_file("lsp_batch_games/b/purr.packages");
    remove_game_file("lsp_batch_games/pk/purr.packages");
    remove_game_file("lsp_batch_games/extra/purr.packages");
    remove_game_file("lsp_batch_games/extra/main.purr");
    remove_game_file("lsp_batch_games/a/main.purr");
    remove_game_file("lsp_batch_games/b/main.purr");
    remove_game_file("lsp_batch_games/pk/main.purr");
    remove_game_file("lsp_batch_games/a/art/old.bin");
    remove_game_file("lsp_batch_games/b/art/old.bin");
    remove_game_file("lsp_batch_games/pk/old.bin");
    remove_game_file("lsp_batch_games/a/.purr/assets.sha256");
    remove_game_file("lsp_batch_games/a/.purr/.gitignore");
    remove_game_file("lsp_batch_games/b/.purr/assets.sha256");
    remove_game_file("lsp_batch_games/b/.purr/.gitignore");
    remove_folder("lsp_batch_games/a/.purr");
    remove_folder("lsp_batch_games/b/.purr");
    remove_folder("lsp_batch_games/a/art");
    remove_folder("lsp_batch_games/a/sprites");
    remove_folder("lsp_batch_games/b/art");
    remove_folder("lsp_batch_games/a");
    remove_folder("lsp_batch_games/b");
    remove_folder("lsp_batch_games/pk");
    remove_folder("lsp_batch_games/extra");
    remove_folder("lsp_batch_games");
    clear_sent();
    lsp_free(&server);
}

// Assets aren't source entries in a CMake game's manifest. Refactoring
// discovers the game through those entries, whether they list individual
// SOURCES or a folder, without treating the asset itself as a Purr file.
PURR_TEST(lsp_asset_rename_manifest_games)
{
    if (!find_game_dir()) return;
    make_folder("lsp_batch_manifest");
    make_folder("lsp_batch_manifest/a");
    make_folder("lsp_batch_manifest/a/art");
    make_folder("lsp_batch_manifest/a/src");
    make_folder("lsp_batch_manifest/b");
    make_folder("lsp_batch_manifest/b/art");
    make_folder("lsp_batch_manifest/build");
    make_folder("lsp_batch_manifest/build/tools");
    static const char game[] = "asset List<byte> bytes = \"art/old.bin\";\nscene Main { }\n";
    write_file("lsp_batch_manifest/a/main.purr", game);
    write_file("lsp_batch_manifest/b/main.purr", game);
    write_bytes("lsp_batch_manifest/a/art/old.bin", "a", 1);
    write_bytes("lsp_batch_manifest/b/art/old.bin", "b", 1);
    const char *dir = uri_dir();
    char root[700], uri_a[700], uri_b[700];
    snprintf(root, sizeof root, "file:///%s/lsp_batch_manifest", dir);
    snprintf(uri_a, sizeof uri_a, "file:///%s/lsp_batch_manifest/a/main.purr", dir);
    snprintf(uri_b, sizeof uri_b, "file:///%s/lsp_batch_manifest/b/main.purr", dir);
    for (int folders = 0; folders < 2; folders++) {
        jbuf manifest = {0};
        jb_printf(&manifest, "a\t%s/lsp_batch_manifest/a/%s\nb\t%s/lsp_batch_manifest/b/%s\n",
                  game_dir, folders ? "" : "main.purr", game_dir, folders ? "" : "main.purr");
        write_file("lsp_batch_manifest/build/tools/games.txt", manifest.data);
        jb_free(&manifest);
        start_in_with(root, ASSET_EDITOR_CAPABILITIES);
        // Discovery must work from the manifest before any file is open.
        const char *reply = will_rename("lsp_batch_manifest/a/art/old.bin", "lsp_batch_manifest/a/art/new.bin");
        PURR_CHECK(count(reply, uri_a) == 1 && !has(reply, uri_b) && count(reply, "\"newText\"") == 1);
        PURR_CHECK(has(apply_reply(game, uri_a), "bytes = \"art/new.bin\";"));
        open_uri(uri_a, game);
        PURR_REQUIRE(sent_with(uri_a) != NULL);
        PURR_CHECK(has(sent_with(uri_a), "\"diagnostics\":[]"));
        open_uri(uri_b, game);
        PURR_REQUIRE(sent_with(uri_b) != NULL);
        PURR_CHECK(has(sent_with(uri_b), "\"diagnostics\":[]"));

        reply = will_rename("lsp_batch_manifest/a/art/old.bin", "lsp_batch_manifest/a/art/new.bin");
        PURR_CHECK(count(reply, uri_a) == 1 && !has(reply, uri_b) && count(reply, "\"newText\"") == 1);
        PURR_CHECK(has(apply_reply(game, uri_a), "bytes = \"art/new.bin\";"));

        reply = will_rename("lsp_batch_manifest/a/main.purr", "lsp_batch_manifest/a/src/main.purr");
        PURR_CHECK(count(reply, uri_a) == 1 && !has(reply, uri_b) && count(reply, "\"newText\"") == 1);
        PURR_CHECK(has(apply_reply(game, uri_a), "bytes = \"../art/old.bin\";"));
    }
    remove_game_file("lsp_batch_manifest/a/main.purr");
    remove_game_file("lsp_batch_manifest/b/main.purr");
    remove_game_file("lsp_batch_manifest/a/art/old.bin");
    remove_game_file("lsp_batch_manifest/b/art/old.bin");
    remove_game_file("lsp_batch_manifest/build/tools/games.txt");
    remove_folder("lsp_batch_manifest/a/art");
    remove_folder("lsp_batch_manifest/a/src");
    remove_folder("lsp_batch_manifest/b/art");
    remove_folder("lsp_batch_manifest/a");
    remove_folder("lsp_batch_manifest/b");
    remove_folder("lsp_batch_manifest/build/tools");
    remove_folder("lsp_batch_manifest/build");
    remove_folder("lsp_batch_manifest");
    clear_sent();
    lsp_free(&server);
}

// The named files' hashes go in the game's .purr/ when it's checked; a missing file is found again by its bytes, or by name.
PURR_TEST(lsp_asset_moved_file_is_found_by_its_bytes)
{
    if (!find_game_dir()) return;
    make_folder("lsp_mv");
    make_folder("lsp_mv/data");
    make_folder("lsp_mv/blobs");
    make_folder("lsp_mv/old");
    make_folder("lsp_mv/older");
    static const char main_file[] = "asset List<byte> table = \"data/table.bin\";\nscene Main { }\n";
    static const char bytes[] = {1, 2, 3, 4, 5, 6, 7, 0, 9};
    write_file("lsp_mv/main.purr", main_file);
    write_bytes("lsp_mv/data/table.bin", bytes, sizeof bytes);
    char root[700], uri_main[700], store[700];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_mv", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_mv/main.purr", dir);
    game_path(store, sizeof store, "lsp_mv/.purr/assets.sha256");

    start_in_with(root, ASSET_EDITOR_CAPABILITIES);
    open_uri(uri_main, main_file);
    PURR_CHECK(!has(sent_with(uri_main), "there's no file"));
    char hex[65];
    asset_hash_of(bytes, sizeof bytes, hex);
    size_t len = 0;
    char *text = NULL;
    {
        FILE *f = fopen(store, "rb");
        PURR_REQUIRE(f != NULL);
        char buffer[1024];
        len = fread(buffer, 1, sizeof buffer - 1, f);
        fclose(f);
        buffer[len] = '\0';
        text = buffer;
        char line[160];
        snprintf(line, sizeof line, "%s 9 data/table.bin\n", hex);
        PURR_CHECK(has(text, line));
        PURR_CHECK(has(text, "# The SHA-256 of each file an asset names"));
    }
    PURR_CHECK(game_file_exists("lsp_mv/.purr/.gitignore"));

    move_game_file("lsp_mv/data/table.bin", "lsp_mv/blobs/numbers.bin");
    open_uri(uri_main, main_file);
    const char *diagnostics = sent_with(uri_main);
    PURR_REQUIRE(diagnostics != NULL);
    PURR_CHECK(has(diagnostics, "no file at 'data/table.bin' ("));
    PURR_CHECK(has(diagnostics, "note: the same file is now at 'blobs/numbers.bin'"));
    PURR_CHECK(has(diagnostics, "\"range\":{\"start\":{\"line\":0,\"character\":25}"));
    const char *actions = request_at(uri_main, "textDocument/codeAction", 0, 0,
                                     "\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":0,\"character\":0}},\"context\":{\"diagnostics\":[]}");
    PURR_CHECK(has(actions, "\"title\":\"Change to 'blobs/numbers.bin'\",\"kind\":\"quickfix\",\"isPreferred\":true"));
    PURR_CHECK(has(actions, "\"range\":{\"start\":{\"line\":0,\"character\":26},\"end\":{\"line\":0,\"character\":40}},\"newText\":\"blobs/numbers.bin\""));
    PURR_CHECK(has(actions, "no file at"));
    {
        FILE *f = fopen(store, "rb");
        PURR_REQUIRE(f != NULL);
        char buffer[1024];
        const size_t n = fread(buffer, 1, sizeof buffer - 1, f);
        fclose(f);
        buffer[n] = '\0';
        PURR_CHECK(has(buffer, " 9 data/table.bin\n"));
    }

    remove_game_file("lsp_mv/blobs/numbers.bin");
    write_file("lsp_mv/old/table.bin", "other");
    write_file("lsp_mv/older/table.bin", "another");
    open_uri(uri_main, main_file);
    diagnostics = sent_with(uri_main);
    PURR_REQUIRE(diagnostics != NULL);
    PURR_CHECK(has(diagnostics, "note: files with that name: 'old/table.bin', 'older/table.bin'"));
    actions = request_at(uri_main, "textDocument/codeAction", 0, 0,
                         "\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":0,\"character\":0}},\"context\":{\"diagnostics\":[]}");
    PURR_CHECK(has(actions, "\"title\":\"Change to 'old/table.bin'\",\"kind\":\"quickfix\",\"isPreferred\":false"));
    PURR_CHECK(has(actions, "\"title\":\"Change to 'older/table.bin'\",\"kind\":\"quickfix\",\"isPreferred\":false"));

    static const char glob_file[] = "asset List<Grid2<Color>> frames = \"data/*.png\";\nscene Main { }\n";
    open_uri(uri_main, glob_file);
    PURR_CHECK(has(sent_with(uri_main), "no file matches 'data/*.png'"));
    write_bytes("lsp_mv/data/a.png", "png", 3);
    open_uri(uri_main, glob_file);
    PURR_CHECK(!has(sent_with(uri_main), "no file matches"));

    remove_game_file("lsp_mv/data/a.png");
    remove_game_file("lsp_mv/old/table.bin");
    remove_game_file("lsp_mv/older/table.bin");
    remove_game_file("lsp_mv/main.purr");
    remove_game_file("lsp_mv/.purr/assets.sha256");
    remove_game_file("lsp_mv/.purr/.gitignore");
    remove_folder("lsp_mv/.purr");
    remove_folder("lsp_mv/data");
    remove_folder("lsp_mv/blobs");
    remove_folder("lsp_mv/old");
    remove_folder("lsp_mv/older");
    remove_folder("lsp_mv");
    clear_sent();
    lsp_free(&server);
}

// One file where an asset's type holds many (a list or map): a single file's path to the editor.
PURR_TEST(lsp_asset_one_file_for_a_list_or_a_map)
{
    if (!find_game_dir()) return;
    make_folder("lsp_one");
    make_folder("lsp_one/data");
    make_folder("lsp_one/moved");
    static const char main_file[] = "asset List<string> notes = \"data/a.txt\";\n"
                                    "asset Map<string, List<byte>> tables = \"data/t.bin\";\n"
                                    "scene Main { }\n"
                                    "singleton Seen { int notes; bool table; }\n"
                                    "system Look(mut Seen seen)\n{\n"
                                    "    seen.notes = notes.count;\n"
                                    "    seen.table = tables.Has(\"data/t.bin\");\n}\n";
    static const char bytes[] = {9, 8, 7, 6, 5, 0, 3};
    write_file("lsp_one/main.purr", main_file);
    write_file("lsp_one/data/a.txt", "alpha");
    write_bytes("lsp_one/data/t.bin", bytes, sizeof bytes);
    char root[700], uri_main[700];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_one", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_one/main.purr", dir);

    start_in_with(root, ASSET_EDITOR_CAPABILITIES);
    open_uri(uri_main, main_file);
    const char *diagnostics = sent_with(uri_main);
    PURR_REQUIRE(diagnostics != NULL);
    PURR_CHECK(has(diagnostics, "\"diagnostics\":[]"));

    const char *reply = will_rename("lsp_one/data/a.txt", "lsp_one/moved/a.txt");
    PURR_CHECK(has(reply, "\"newText\":\"moved/a.txt\"") && count(reply, "\"newText\"") == 1);
    reply = will_rename("lsp_one/data", "lsp_one/moved");
    PURR_CHECK(has(reply, "\"newText\":\"moved/a.txt\"") && has(reply, "\"newText\":\"moved/t.bin\""));
    PURR_CHECK(count(reply, "\"newText\"") == 2);

    move_game_file("lsp_one/data/t.bin", "lsp_one/moved/t.bin");
    open_uri(uri_main, main_file);
    diagnostics = sent_with(uri_main);
    PURR_REQUIRE(diagnostics != NULL);
    PURR_CHECK(has(diagnostics, "no file at 'data/t.bin' ("));
    PURR_CHECK(has(diagnostics, "note: the same file is now at 'moved/t.bin'"));
    const char *actions = request_at(uri_main, "textDocument/codeAction", 1, 0,
                                     "\"range\":{\"start\":{\"line\":1,\"character\":0},\"end\":{\"line\":1,\"character\":0}},\"context\":{\"diagnostics\":[]}");
    PURR_CHECK(has(actions, "\"title\":\"Change to 'moved/t.bin'\",\"kind\":\"quickfix\",\"isPreferred\":true"));

    remove_game_file("lsp_one/main.purr");
    remove_game_file("lsp_one/data/a.txt");
    remove_game_file("lsp_one/moved/t.bin");
    remove_game_file("lsp_one/.purr/assets.sha256");
    remove_game_file("lsp_one/.purr/.gitignore");
    remove_folder("lsp_one/.purr");
    remove_folder("lsp_one/data");
    remove_folder("lsp_one/moved");
    remove_folder("lsp_one");
    clear_sent();
    lsp_free(&server);
}

// Completion inside an asset's path: folders and files where the path leads, the type's formats, and globs for a list or map.
PURR_TEST(lsp_asset_path_completion)
{
    if (!find_game_dir()) return;
    make_folder("lsp_cp");
    make_folder("lsp_cp/art");
    make_folder("lsp_cp/art/sub");
    static const char main_file[] = "asset Grid2<Color> hero = \"\";\n"
                                    "asset List<Grid2<Color>> run = \"art/\";\n"
                                    "asset string notes = \"art/\";\n"
                                    "asset Grid2<Color> tile = \"art/\";\n"
                                    "asset Map<string, Grid2<Color>> images = \"art/\";\n"
                                    "scene Main { }\n";
    write_file("lsp_cp/main.purr", main_file);
    write_bytes("lsp_cp/art/hero.png", "png", 3);
    write_bytes("lsp_cp/art/hero.psd", "psd", 3);
    write_bytes("lsp_cp/art/tile.PSD", "psd", 3);
    static const char *const image_names[] = {"photo.jpg", "photo.JPEG", "tile.tga", "tile.bmp"};
    for (size_t i = 0; i < sizeof image_names / sizeof image_names[0]; i++) {
        char path[100];
        snprintf(path, sizeof path, "lsp_cp/art/%s", image_names[i]);
        write_bytes(path, "image", 5);
    }
    write_file("lsp_cp/art/other.txt", "text");
    write_file("lsp_cp/readme.txt", "text");
    char root[700], uri_main[700];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_cp", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_cp/main.purr", dir);

    start_in_with(root, ASSET_EDITOR_CAPABILITIES);
    open_uri(uri_main, main_file);

    const char *completion = request_at(uri_main, "textDocument/completion", 0, 27, "");
    PURR_CHECK(offers(completion, "art/") && offers(completion, "../"));
    PURR_CHECK(!offers(completion, "readme.txt") && !offers(completion, "main.purr"));
    PURR_CHECK(!offers(completion, "*.png") && !offers(completion, "*.psd"));
    PURR_CHECK(has(completion, "\"kind\":19"));
    PURR_CHECK(has(completion, "\"textEdit\":{\"range\":{\"start\":{\"line\":0,\"character\":27},\"end\":{\"line\":0,\"character\":27}},\"newText\":\"art/\"}"));

    completion = request_at(uri_main, "textDocument/completion", 1, 36, "");
    PURR_CHECK(offers(completion, "hero.png") && offers(completion, "hero.psd") && offers(completion, "tile.PSD") && offers(completion, "sub/"));
    PURR_CHECK(!offers(completion, "other.txt"));
    PURR_CHECK(offers(completion, "*.png") && offers(completion, "**/*.png"));
    PURR_CHECK(offers(completion, "*.psd") && offers(completion, "**/*.psd"));
    for (size_t i = 0; i < sizeof image_names / sizeof image_names[0]; i++) PURR_CHECK(offers(completion, image_names[i]));
    PURR_CHECK(offers(completion, "*.jpg") && offers(completion, "**/*.jpeg") && offers(completion, "*.tga") && offers(completion, "**/*.bmp"));
    PURR_CHECK(!offers(completion, "*.dds") && !offers(completion, "**/*.dds"));
    PURR_CHECK(has(completion, "\"textEdit\":{\"range\":{\"start\":{\"line\":1,\"character\":36},\"end\":{\"line\":1,\"character\":36}},\"newText\":\"hero.png\"}"));

    completion = request_at(uri_main, "textDocument/completion", 2, 26, "");
    PURR_CHECK(offers(completion, "hero.png") && offers(completion, "hero.psd") && offers(completion, "other.txt"));
    PURR_CHECK(!offers(completion, "*") && !offers(completion, "**/*"));

    completion = request_at(uri_main, "textDocument/completion", 3, 31, "");
    PURR_CHECK(offers(completion, "hero.png") && offers(completion, "hero.psd") && offers(completion, "tile.PSD"));
    for (size_t i = 0; i < sizeof image_names / sizeof image_names[0]; i++) PURR_CHECK(offers(completion, image_names[i]));
    PURR_CHECK(!offers(completion, "other.txt") && !offers(completion, "*.psd"));
    completion = request_at(uri_main, "textDocument/completion", 4, 46, "");
    PURR_CHECK(offers(completion, "hero.psd") && offers(completion, "*.psd") && offers(completion, "**/*.psd"));
    PURR_CHECK(offers(completion, "*.jpg") && offers(completion, "**/*.tga"));
    PURR_CHECK(offers(completion, "photo.JPEG") && offers(completion, "*.bmp"));
    PURR_CHECK(!offers(completion, "other.txt"));

    open_uri(uri_main, "asset Grid2<Color> hero = \"art/he\";\nscene Main { }\n");
    completion = request_at(uri_main, "textDocument/completion", 0, 33, "");
    PURR_CHECK(offers(completion, "hero.png"));
    PURR_CHECK(offers(completion, "hero.psd"));
    PURR_CHECK(has(completion, "\"range\":{\"start\":{\"line\":0,\"character\":31},\"end\":{\"line\":0,\"character\":33}},\"newText\":\"hero.png\""));
    check_repeat_at(uri_main, "textDocument/completion", 0, 33, "");
    PURR_CHECK(has(request_at(uri_main, "textDocument/hover", 1, 8, ""), "scene Main"));

    remove_game_file("lsp_cp/main.purr");
    remove_game_file("lsp_cp/art/hero.png");
    remove_game_file("lsp_cp/art/hero.psd");
    remove_game_file("lsp_cp/art/tile.PSD");
    for (size_t i = 0; i < sizeof image_names / sizeof image_names[0]; i++) {
        char path[100];
        snprintf(path, sizeof path, "lsp_cp/art/%s", image_names[i]);
        remove_game_file(path);
    }
    remove_game_file("lsp_cp/art/other.txt");
    remove_game_file("lsp_cp/readme.txt");
    remove_game_file("lsp_cp/.purr/assets.sha256");
    remove_game_file("lsp_cp/.purr/.gitignore");
    remove_folder("lsp_cp/.purr");
    remove_folder("lsp_cp/art/sub");
    remove_folder("lsp_cp/art");
    remove_folder("lsp_cp");
    clear_sent();
    lsp_free(&server);
}

// Assets by their names: hovers, tokens, completion and members in code, in a namespace and across files, a missing
// file, image files in a grid's path, and an asset as a field's default.
PURR_TEST(lsp_assets_by_name)
{
    if (!find_game_dir()) return;
    make_folder("lsp_named");
    make_folder("lsp_named/art");
    static const unsigned char png[] = {
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00,
        0x02, 0x00, 0x00, 0x00, 0x02, 0x08, 0x06, 0x00, 0x00, 0x00, 0x72, 0xb6, 0x0d, 0x24, 0x00, 0x00, 0x00, 0x12, 0x49,
        0x44, 0x41, 0x54, 0x78, 0xda, 0x63, 0xf8, 0xcf, 0xc0, 0xf0, 0x1f, 0x0c, 0x81, 0x34, 0x18, 0x00, 0x00, 0x49, 0xc8,
        0x09, 0xf7, 0x03, 0xd9, 0x64, 0xf1, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
    static const char assets[] = "asset Grid2<Color> logo = \"art/tile.png\";\n"
                                 "asset List<Grid2<Color>> frames = \"art/*.png\";\n"
                                 "asset Map<string, Grid2<Color>> images = \"art/*.png\";\n"
                                 "asset string notes = \"art/other.txt\";\n"
                                 "const float SCALE = 1;\n"
                                 "scene Main { }\n"
                                 "local singleton Art { Color tint; int2 size; }\n";
    char asset_code[2048];
    snprintf(asset_code, sizeof asset_code, "%sview V(mut Art art)\n{\n"
                                           "    int logoBytes = logo.ToBytes().count;\n"
                                           "    art.size = int2(logoBytes, 0);\n"
                                           "    art.tint = logo[0, 0] * SCALE;\n}\n", assets);
    write_file("lsp_named/main.purr", asset_code);
    write_bytes("lsp_named/art/tile.png", (const char *)png, sizeof png);
    write_file("lsp_named/art/other.txt", "text");
    char root[700], uri_main[700];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_named", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_named/main.purr", dir);

    start_in_with(root, ASSET_EDITOR_CAPABILITIES);
    open_uri(uri_main, asset_code);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    const char *hover = request_at(uri_main, "textDocument/hover", 0, 20, "");
    PURR_CHECK(has(hover, "asset Grid2<Color> logo") && has(hover, "Asset: the file's contents, read when the game is built"));
    hover = request_at(uri_main, "textDocument/hover", 3, 15, "");
    PURR_CHECK(has(hover, "asset string notes") && has(hover, "It's the same on every machine, and read-only."));
    hover = request_at(uri_main, "textDocument/hover", 9, 22, "");
    PURR_CHECK(has(hover, "asset Grid2<Color> logo") && has(hover, "Asset: the file's contents, read when the game is built"));
    hover = request_at(uri_main, "textDocument/hover", 9, 27, "");
    PURR_CHECK(has(hover, "Grid2<Color>.ToBytes() -> List<byte>") && !has(hover, "entity.ToBytes"));
    const char *tokens = request_at(uri_main, "textDocument/semanticTokens/full", 0, 0, "");
    PURR_CHECK(token_is(tokens, 0, 19, 6, 3));
    PURR_CHECK(token_is(tokens, 9, 20, 6, 2));
    PURR_CHECK(token_is(tokens, 9, 25, 10, 8));
    PURR_CHECK(token_is(tokens, 4, 12, 8, 7));

    snprintf(asset_code, sizeof asset_code, "%sview V(mut Art art)\n{\n"
                                           "    Color logoColor = Color.white;\n    lo\n}\n", assets);
    open_uri(uri_main, asset_code);
    const char *asset_completion = request_at(uri_main, "textDocument/completion", 10, 6, "");
    PURR_CHECK(offers(asset_completion, "logo") && offers(asset_completion, "logoColor"));
    PURR_CHECK(has(asset_completion, "\"label\":\"logo\",\"kind\":6,\"detail\":\"asset Grid2<Color>\""));
    PURR_CHECK(offers(asset_completion, "frames") && offers(asset_completion, "images") && offers(asset_completion, "notes"));
    snprintf(asset_code, sizeof asset_code, "%sview V(mut Art art)\n{\n    art.size = logo.\n}\n", assets);
    open_uri(uri_main, asset_code);
    asset_completion = request_at(uri_main, "textDocument/completion", 9, 20, "");
    PURR_CHECK(offers(asset_completion, "size") && has(asset_completion, "Grid2<Color>.ToBytes() -> List<byte>"));
    PURR_CHECK(!offers(asset_completion, "Add") && !offers(asset_completion, "Contains"));
    PURR_CHECK(!offers(asset_completion, "Clear")); // An asset is read-only: nothing that changes one is offered
    snprintf(asset_code, sizeof asset_code, "%sview V(mut Art art)\n{\n    int logoBytes = logo.ToBytes(\n}\n", assets);
    open_uri(uri_main, asset_code);
    PURR_CHECK(has(request_at(uri_main, "textDocument/signatureHelp", 9, 33, ""), "Grid2<Color>.ToBytes() -> List<byte>"));

    snprintf(asset_code, sizeof asset_code, "%sview V()\n{\n    var count = frames.\n}\n", assets);
    open_uri(uri_main, asset_code);
    asset_completion = request_at(uri_main, "textDocument/completion", 9, 23, "");
    PURR_CHECK(offers(asset_completion, "count") && offers(asset_completion, "Contains"));
    PURR_CHECK(!offers(asset_completion, "ToBytes"));
    PURR_CHECK(offers(asset_completion, "IndexOf"));
    PURR_CHECK(!offers(asset_completion, "Add") && !offers(asset_completion, "Insert") && !offers(asset_completion, "RemoveAt"));
    PURR_CHECK(!offers(asset_completion, "Remove") && !offers(asset_completion, "Clear") && !offers(asset_completion, "Resize"));
    PURR_CHECK(!offers(asset_completion, "Sort"));
    snprintf(asset_code, sizeof asset_code, "%sview V()\n{\n    var present = images.\n}\n", assets);
    open_uri(uri_main, asset_code);
    asset_completion = request_at(uri_main, "textDocument/completion", 9, 25, "");
    PURR_CHECK(offers(asset_completion, "Has") && offers(asset_completion, "TryGet"));
    PURR_CHECK(!offers(asset_completion, "ToBytes"));
    PURR_CHECK(offers(asset_completion, "count") && offers(asset_completion, "Get"));
    PURR_CHECK(!offers(asset_completion, "Remove") && !offers(asset_completion, "Clear"));

    static const char namespaced_asset[] = "namespace Art { asset Grid2<Color> logo = \"art/tile.png\"; }\nscene Main { }\n"
                                           "local singleton Seen { int2 size; int bytes; }\n";
    snprintf(asset_code, sizeof asset_code, "%sview V(mut Seen seen)\n{\n    seen.size = Art.logo.\n}\n", namespaced_asset);
    open_uri(uri_main, asset_code);
    PURR_CHECK(offers(request_at(uri_main, "textDocument/completion", 5, 25, ""), "ToBytes"));
    snprintf(asset_code, sizeof asset_code, "%sview V(mut Seen seen)\n{\n    seen.bytes = Art.logo.ToBytes(\n}\n", namespaced_asset);
    open_uri(uri_main, asset_code);
    PURR_CHECK(has(request_at(uri_main, "textDocument/signatureHelp", 5, 34, ""), "Grid2<Color>.ToBytes() -> List<byte>"));

    char uri_icons[700];
    snprintf(uri_icons, sizeof uri_icons, "file:///%s/lsp_named/icons.purr", dir);
    static const char icons_file[] = "namespace Icons;\nasset Grid2<Color> badge = \"art/tile.png\";\n";
    write_file("lsp_named/icons.purr", icons_file);
    open_uri(uri_icons, icons_file);
    open_uri(uri_main, "scene Main { }\nlocal singleton Seen { int2 size; }\nview V(mut Seen seen)\n{\n    seen.size = Icons.badge.\n}\n");
    PURR_CHECK(offers(request_at(uri_main, "textDocument/completion", 4, 28, ""), "ToBytes"));
    open_uri(uri_main, "using Icons;\nscene Main { }\nlocal singleton Seen { int bytes; }\nview V(mut Seen seen)\n{\n"
                       "    seen.bytes = badge.ToBytes(\n}\n");
    PURR_CHECK(has(request_at(uri_main, "textDocument/signatureHelp", 5, 31, ""), "Grid2<Color>.ToBytes() -> List<byte>"));

    open_uri(uri_main, "asset Grid2<Color> missing = \"art/missing.png\";\nscene Main { }\nlocal singleton Seen { int2 size; }\n"
                       "view V(mut Seen seen)\n{\n    seen.size = missing.\n}\n");
    PURR_CHECK(has(sent_with(uri_main), "no file at 'art/missing.png'"));
    PURR_CHECK(offers(request_at(uri_main, "textDocument/completion", 5, 24, ""), "ToBytes"));

    static const char paths[] = "asset Grid2<Color> one = \"art/\";\n"
                                "asset List<Grid2<Color>> many = \"art/\";\n"
                                "scene Main { }\n";
    open_uri(uri_main, paths);
    const char *completion = request_at(uri_main, "textDocument/completion", 0, 30, "");
    PURR_CHECK(offers(completion, "tile.png") && !offers(completion, "other.txt") && !offers(completion, "*.png"));
    completion = request_at(uri_main, "textDocument/completion", 1, 37, "");
    PURR_CHECK(offers(completion, "tile.png") && !offers(completion, "other.txt"));
    PURR_CHECK(offers(completion, "*.png") && offers(completion, "**/*.png"));

    static const char default_assets[] = "asset Grid2<Color> logo = \"art/tile.png\";\n"
                                         "asset string notes = \"art/other.txt\";\n"
                                         "scene Main { }\n"
                                         "struct Label { string text = notes; }\n"
                                         "component Box\n"
                                         "{\n"
                                         "    string text = notes;\n";
    snprintf(asset_code, sizeof asset_code, "%s    local string test = notes;\n    local Label art = Label { text = notes };\n}\n",
             default_assets);
    open_uri(uri_main, asset_code);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    hover = request_at(uri_main, "textDocument/hover", 7, 26, "");
    PURR_CHECK(has(hover, "asset string notes") && has(hover, "Asset: the file's contents, read when the game is built"));
    snprintf(asset_code, sizeof asset_code, "%s    local string test = \n}\n", default_assets);
    open_uri(uri_main, asset_code);
    completion = request_at(uri_main, "textDocument/completion", 7, 24, "");
    PURR_CHECK(offers(completion, "logo") && offers(completion, "notes") && offers(completion, "Math"));
    PURR_CHECK(has(completion, "\"label\":\"notes\",\"kind\":6,\"detail\":\"asset string\""));
    open_uri(uri_main, "asset string notes = \"art/other.txt\";\nconst int SIZE = notes.length;\nscene Main { }\n");
    PURR_CHECK(has(last_sent(), "'notes' is an asset, so it can't be used where a constant is needed"));
    PURR_CHECK(has(last_sent(), "name it in a field default: 'string value = notes;'"));

    remove_game_file("lsp_named/main.purr");
    remove_game_file("lsp_named/icons.purr");
    remove_game_file("lsp_named/art/tile.png");
    remove_game_file("lsp_named/art/other.txt");
    remove_game_file("lsp_named/.purr/assets.sha256");
    remove_game_file("lsp_named/.purr/.gitignore");
    remove_folder("lsp_named/.purr");
    remove_folder("lsp_named/art");
    remove_folder("lsp_named");
    clear_sent();
    lsp_free(&server);

    start();
    const char *before = complete("[$]\nsingleton Rules\n{\n    int rounds;\n}\nscene Main { }\n");
    PURR_CHECK(offers(before, "Stage"));
    const char *field = complete("scene Main { }\nlocal singleton Art\n{\n    [$] Grid2<Color> paint = Grid2(2, 2);\n}\n");
    PURR_CHECK(offers(field, "Snap"));
}

// A constant can't change either, so its list offers what reads it; a field's list offers every method.
PURR_TEST(lsp_constant_lists_offer_what_reads_them)
{
    start();
#define PRIMES "const List<int> PRIMES = [2, 3, 5];\nscene Main { }\nsingleton Seen { int count; List<int> found; }\n"
    open_document(PRIMES "system Look(mut Seen seen)\n{\n    seen.found.Add(PRIMES.IndexOf(3));\n    seen.count = PRIMES.count;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    open_document(PRIMES "system Look(mut Seen seen)\n{\n    PRIMES.Add(7);\n    seen.count = PRIMES.count;\n}\n");
    PURR_CHECK(has(last_sent(), "'PRIMES' is a constant, so it can't change"));
    const char *constant = complete(PRIMES "system Look(mut Seen seen)\n{\n    seen.count = PRIMES.$;\n}\n");
    PURR_CHECK(offers(constant, "count") && offers(constant, "Contains") && offers(constant, "IndexOf"));
    PURR_CHECK(!offers(constant, "Add") && !offers(constant, "Insert") && !offers(constant, "RemoveAt"));
    PURR_CHECK(!offers(constant, "Remove") && !offers(constant, "Clear") && !offers(constant, "Resize") && !offers(constant, "Sort"));
    const char *field = complete(PRIMES "system Look(mut Seen seen)\n{\n    seen.found.$;\n}\n");
    PURR_CHECK(offers(field, "count") && offers(field, "Contains") && offers(field, "Add") && offers(field, "Clear"));
#undef PRIMES
}

// A document in no game: the files a missing one might be are looked for near it, in its folder and two levels of
// folders under it, 256 folders at most, where a game's folder is listed whole. One at a drive's root reads no drive.
PURR_TEST(lsp_asset_listing_stays_near_a_document_in_no_game)
{
    if (!find_game_dir()) return;
    make_folder("lsp_near");
    make_folder("lsp_near/old");
    make_folder("lsp_near/a");
    make_folder("lsp_near/a/b");
    make_folder("lsp_near/a/b/c");
    static const char main_file[] = "asset List<byte> table = \"data/table.bin\";\nscene Main { }\n";
    write_file("lsp_near/main.purr", main_file);
    write_file("lsp_near/old/table.bin", "one");
    write_file("lsp_near/a/b/table.bin", "two");
    write_file("lsp_near/a/b/c/table.bin", "three");
    char uri_main[700];
    const char *dir = uri_dir();
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_near/main.purr", dir);
    static const char first_line[] = "\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":0,\"character\":0}},"
                                     "\"context\":{\"diagnostics\":[]}";

    start();
    open_uri(uri_main, main_file);
    const char *diagnostics = sent_with(uri_main);
    PURR_REQUIRE(diagnostics != NULL);
    PURR_CHECK(has(diagnostics, "no file at 'data/table.bin' ("));
    const char *actions = request_at(uri_main, "textDocument/codeAction", 0, 0, first_line);
    PURR_CHECK(has(actions, "\"title\":\"Change to 'old/table.bin'\""));
    PURR_CHECK(has(actions, "\"title\":\"Change to 'a/b/table.bin'\""));
    PURR_CHECK(!has(actions, "\"title\":\"Change to 'a/b/c/table.bin'\""));

    // More folders than a listing takes, a file of the name in each
    enum { FOLDERS = 300 };
    char name[64];
    for (int i = 0; i < FOLDERS; i++) {
        snprintf(name, sizeof name, "lsp_near/n%03d", i);
        make_folder(name);
        snprintf(name, sizeof name, "lsp_near/n%03d/table.bin", i);
        write_file(name, "many");
    }
    open_uri(uri_main, main_file);
    actions = request_at(uri_main, "textDocument/codeAction", 0, 0, first_line);
    const int offered = count(actions, "\"title\":\"Change to '");
    PURR_CHECK(offered > 0 && offered < 256);

    for (int i = 0; i < FOLDERS; i++) {
        snprintf(name, sizeof name, "lsp_near/n%03d/table.bin", i);
        remove_game_file(name);
        snprintf(name, sizeof name, "lsp_near/n%03d", i);
        remove_folder(name);
    }
    remove_game_file("lsp_near/a/b/c/table.bin");
    remove_game_file("lsp_near/a/b/table.bin");
    remove_game_file("lsp_near/old/table.bin");
    remove_game_file("lsp_near/main.purr");
    remove_folder("lsp_near/a/b/c");
    remove_folder("lsp_near/a/b");
    remove_folder("lsp_near/a");
    remove_folder("lsp_near/old");
    remove_folder("lsp_near");
    clear_sent();
    lsp_free(&server);
}

// A game with no asset registers nothing and makes no .purr/; an editor that takes no registration is asked about every rename.
PURR_TEST(lsp_game_without_assets_changes_nothing)
{
    if (!find_game_dir()) return;
    make_folder("lsp_na");
    static const char main_file[] = "scene Main { }\n";
    write_file("lsp_na/main.purr", main_file);
    char root[700], uri_main[700];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_na", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_na/main.purr", dir);

    start_in_with(root, ASSET_EDITOR_CAPABILITIES);
    handle("{\"jsonrpc\":\"2.0\",\"method\":\"initialized\",\"params\":{}}");
    open_uri(uri_main, main_file);
    PURR_CHECK(sent_count == 1 && has(sent[0], "\"diagnostics\":[]"));
    PURR_CHECK(!game_file_exists("lsp_na/.purr/assets.sha256"));
    PURR_CHECK(has(will_rename("lsp_na/x.png", "lsp_na/y.png"), "\"result\":{\"changes\":{}}"));

    start_in_with(root, "{\"workspace\":{\"fileOperations\":{\"willRename\":true,\"didRename\":true}}}");
    PURR_CHECK(has(last_sent(), "\"fileOperations\":{\"willRename\":{\"filters\":[{\"scheme\":\"file\",\"pattern\":{\"glob\":\"**/*\"}}]}"));
    open_uri(uri_main, main_file);
    PURR_CHECK(sent_count == 1);
    start_in(root);
    PURR_CHECK(has(last_sent(), "\"didRename\":{\"filters\":[{\"scheme\":\"file\",\"pattern\":{\"glob\":\"**/*\"}}]}"));

    remove_game_file("lsp_na/main.purr");
    remove_folder("lsp_na");
    clear_sent();
    lsp_free(&server);
}

// The path arithmetic the rewriting rests on (assets.h).
PURR_TEST(lsp_asset_paths)
{
    char *joined = asset_path_join("D:/g/a/", "art/hero.png", 12);
    PURR_CHECK(strcmp(joined, "D:/g/a/art/hero.png") == 0);
    free(joined);
    joined = asset_path_join("D:/g/a/", "../b\\x.png", 10);
    PURR_CHECK(strcmp(joined, "D:/g/b/x.png") == 0);
    free(joined);
    joined = asset_path_join("D:/g/", "../../../x.png", 14);
    PURR_CHECK(strcmp(joined, "D:/x.png") == 0);
    free(joined);
    // ...a file too when its path is shorter than the folder's
    joined = asset_path_join("D:/g/a_long_name/", "../a.txt", 8);
    PURR_CHECK(strcmp(joined, "D:/g/a.txt") == 0);
    free(joined);
    joined = asset_path_join("D:/a_long_name/", "../b/", 5);
    PURR_CHECK(strcmp(joined, "D:/b/") == 0);
    free(joined);
    joined = asset_path_join("/a_long_name/", "..", 2);
    PURR_CHECK(strcmp(joined, "/") == 0);
    free(joined);
    joined = asset_path_join("/g/a/", "./art/", 6);
    PURR_CHECK(strcmp(joined, "/g/a/art/") == 0);
    free(joined);
    joined = asset_path_join("/g/a", "", 0);
    PURR_CHECK(strcmp(joined, "/g/a/") == 0);
    free(joined);

    char *relative = asset_path_relative("D:/g/a/", "D:/g/a/img/hero.png");
    PURR_CHECK(strcmp(relative, "img/hero.png") == 0);
    free(relative);
    relative = asset_path_relative("D:/g/b/", "D:/g/a/img/hero.png");
    PURR_CHECK(strcmp(relative, "../a/img/hero.png") == 0);
    free(relative);
    relative = asset_path_relative("D:/g/a/b/", "D:/x.png");
    PURR_CHECK(strcmp(relative, "../../../x.png") == 0);
    free(relative);
    relative = asset_path_relative("D:/g/", "E:/x.png");
    PURR_CHECK(strcmp(relative, "E:/x.png") == 0);
    free(relative);

    char *folder = asset_path_folder("D:/g/a/x.purr");
    PURR_CHECK(strcmp(folder, "D:/g/a/") == 0);
    free(folder);
    PURR_CHECK(asset_path_under("D:/g/a/art/hero.png", "D:/g/a/art"));
    PURR_CHECK(asset_path_under("D:/g/a/art/hero.png", "D:/g/a/art/"));
    PURR_CHECK(!asset_path_under("D:/g/a/artful/hero.png", "D:/g/a/art"));
    PURR_CHECK(!asset_path_under("D:/g/a/art", "D:/g/a/art"));
    PURR_CHECK(strcmp(asset_path_name("D:/g/a/art/hero.png"), "hero.png") == 0);
    PURR_CHECK(asset_path_is_glob("art/*.png", 9) && asset_path_is_glob("a?.png", 6) && !asset_path_is_glob("art/hero.png", 12));
    PURR_CHECK(asset_path_is_url("https://example.com/x", 21) && !asset_path_is_url("http/x", 6));
}

// Mesh assets: the checker's messages, hovers, mesh files in a Mesh's path, and its two lists.
PURR_TEST(lsp_asset_meshes)
{
    if (!find_game_dir()) return;
    make_folder("lsp_mesh");
    make_folder("lsp_mesh/art");
    static const char main_file[] = "struct Corner\n"
                                    "{\n"
                                    "    float3 position;\n"
                                    "    float3 normal;\n"
                                    "}\n"
                                    "asset Mesh<Corner> tree = \"art/tree.obj\";\n"
                                    "asset List<Mesh<Corner>> props = \"art/tree.obj\";\n"
                                    "scene Main { }\n"
                                    "view Show()\n"
                                    "{\n"
                                    "    Debug.Log(\"\" + tree.indices.count);\n"
                                    "    var count = tree.vertices.count;\n"
                                    "    Debug.Log(\"\" + count);\n"
                                    "}\n";
    write_file("lsp_mesh/main.purr", main_file);
    write_file("lsp_mesh/art/tree.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nvn 0 0 1\nf 1//1 2//1 3//1\n");
    write_file("lsp_mesh/art/rock.glb", "not one, but named as one");
    write_file("lsp_mesh/art/hill.gltf", "{}");
    write_file("lsp_mesh/art/hero.FBX", fbx_catalog_fixture);
    write_file("lsp_mesh/art/other.txt", "text");
    char root[700], uri_main[700];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_mesh", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_mesh/main.purr", dir);

    start_in_with(root, ASSET_EDITOR_CAPABILITIES);
    open_uri(uri_main, main_file);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    const char *hover = request_at(uri_main, "textDocument/hover", 5, 20, "");
    PURR_CHECK(has(hover, "asset Mesh<Corner> tree") && has(hover, "as one mesh of its vertex struct"));
    PURR_CHECK(has(hover, "The file has 3 vertices and 1 triangles, with normals, no uvs, no colors (white) and no tangents."));
    hover = request_at(uri_main, "textDocument/hover", 10, 21, "");
    PURR_CHECK(has(hover, "asset Mesh<Corner> tree"));
    hover = request_at(uri_main, "textDocument/hover", 5, 13, "");
    PURR_CHECK(has(hover, "struct Corner"));
    hover = request_at(uri_main, "textDocument/hover", 5, 7, "");
    PURR_CHECK(has(hover, "A mesh asset."));

    const char *completion = request_at(uri_main, "textDocument/completion", 5, 31, "");
    PURR_CHECK(offers(completion, "tree.obj") && offers(completion, "rock.glb") && offers(completion, "hill.gltf") && offers(completion, "hero.FBX"));
    PURR_CHECK(!offers(completion, "other.txt") && !offers(completion, "*.glb"));
    completion = request_at(uri_main, "textDocument/completion", 6, 38, "");
    PURR_CHECK(offers(completion, "tree.obj") && offers(completion, "*.glb") && offers(completion, "**/*.glb"));
    PURR_CHECK(offers(completion, "*.fbx") && offers(completion, "**/*.fbx") && offers(completion, "*.obj") && offers(completion, "**/*.obj"));

    static char dotted[sizeof main_file + 32];
    snprintf(dotted, sizeof dotted, "%.*s    tree.\n}\n", (int)(strstr(main_file, "    var count") - main_file), main_file);
    open_uri(uri_main, dotted);
    completion = request_at(uri_main, "textDocument/completion", 11, 9, "");
    PURR_CHECK(offers(completion, "vertices") && offers(completion, "indices") && !offers(completion, "count"));

    static const char wrong[] = "struct Corner\n{\n    float3 position;\n}\n"
                                "asset Mesh<Corner> rock = \"art/rock.glb\";\n"
                                "asset Mesh<Corner> hill = \"art/hill.gltf\";\n"
                                "asset Mesh<Corner> text = \"art/other.txt\";\n"
                                "local singleton Kept\n{\n    Mesh<Corner> one;\n}\n"
                                "scene Main { }\n";
    open_uri(uri_main, wrong);
    PURR_CHECK(has(last_sent(), "'art/rock.glb' isn't a valid .glb: its header doesn't start with glTF"));
    PURR_CHECK(has(last_sent(), "'art/hill.gltf' is glTF of no version, and Purr reads glTF 2.0"));
    PURR_CHECK(has(last_sent(), "'art/other.txt' isn't a mesh file Purr can read"));
    PURR_CHECK(!has(last_sent(), "a field can't be a Mesh"));

    remove_game_file("lsp_mesh/main.purr");
    remove_game_file("lsp_mesh/art/tree.obj");
    remove_game_file("lsp_mesh/art/rock.glb");
    remove_game_file("lsp_mesh/art/hill.gltf");
    remove_game_file("lsp_mesh/art/hero.FBX");
    remove_game_file("lsp_mesh/art/other.txt");
    remove_game_file("lsp_mesh/.purr/assets.sha256");
    remove_game_file("lsp_mesh/.purr/.gitignore");
    remove_folder("lsp_mesh/.purr");
    remove_folder("lsp_mesh/art");
    remove_folder("lsp_mesh");
    clear_sent();
    lsp_free(&server);
}

// A name catalog is independent of geometry. The editor reads no side buffer
// and keeps the JSON result across changed source documents and requests.
PURR_TEST(lsp_skinned_catalogs_use_cached_json_and_preserve_inference)
{
    if (!find_game_dir()) return;
    model_metadata_forget();
    make_folder("lsp_skin");
    make_folder("lsp_skin/art");
    static const char prefix[] = "struct Corner { float3 position; }\n"
                                 "asset SkinnedMesh<Corner> hero = \"art/hero.gltf\";\n"
                                 "scene Main { }\n";
    static const char metadata[] = "{\"asset\":{\"version\":\"2.0\"},"
                                   "\"animations\":[{\"name\":\"Idle\"},{\"name\":\"Run\"},{\"name\":\"bad name\"},"
                                   "{\"name\":\"Jump\"},{\"name\":\"jump\"},{\"name\":\"for\"},{\"name\":\"Find\"}],"
                                   "\"nodes\":[{\"name\":\"Root\",\"children\":[1]},{\"name\":\"Hand\"}],"
                                   "\"skins\":[{\"joints\":[1]}],\"buffers\":[{\"uri\":\"must-not-read.bin\",\"byteLength\":99999999}]}";
    write_file("lsp_skin/main.purr", prefix);
    write_file("lsp_skin/art/hero.gltf", metadata);
    write_file("lsp_skin/art/other.obj", "not glTF");
    char root[700], uri_main[700], uri_model[700], text[2048];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_skin", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_skin/main.purr", dir);
    snprintf(uri_model, sizeof uri_model, "file:///%s/lsp_skin/art/hero.gltf", dir);
    start_in_with(root, ASSET_EDITOR_CAPABILITIES);
    snprintf(text, sizeof text, "%sview V()\n{\n    var model = hero;\n    model.animations.\n}\n", prefix);
    open_uri(uri_main, text);
    const char *completion = request_at(uri_main, "textDocument/completion", 6, 21, "");
    PURR_CHECK(offers(completion, "idle") && offers(completion, "run"));
    PURR_CHECK(offers(completion, "count") && offers(completion, "TryGetByName") && offers(completion, "TryGetAt"));
    PURR_CHECK(!offers(completion, "Jump") && !offers(completion, "jump") && !offers(completion, "bad name")
               && !offers(completion, "for") && !offers(completion, "data"));
    PURR_CHECK(has(completion, "original source name `Idle`"));
    PURR_CHECK(offers(completion, "badName") && offers(completion, "jump_4") && offers(completion, "jump_5")
               && offers(completion, "_for"));
    model_metadata_stats warm = model_metadata_statistics();
    PURR_CHECK(warm.parses == 1 && warm.file_reads == 1 && warm.bytes_read == sizeof metadata - 1);
    for (int i = 0; i < 20; i++) {
        open_uri(uri_main, text);
        completion = request_at(uri_main, "textDocument/completion", 6, 21, "");
        PURR_CHECK(offers(completion, "idle"));
    }
    PURR_CHECK(model_metadata_statistics().parses == warm.parses && model_metadata_statistics().file_reads == warm.file_reads);

    snprintf(text, sizeof text, "%svoid Helper(SkinnedMesh<Corner> model)\n{\n    model.animations.\n}\n", prefix);
    open_uri(uri_main, text);
    completion = request_at(uri_main, "textDocument/completion", 5, 21, "");
    PURR_CHECK(offers(completion, "TryGetByName") && offers(completion, "TryGetAt") && !offers(completion, "idle"));

    snprintf(text, sizeof text, "%sstruct Locomotion { Animation idle; [Name(\"Run\")] Animation sprint; Bone hand; }\n"
                               "void Helper(SkinnedMesh<Corner, Locomotion> model)\n{\n    model.animations.\n}\n", prefix);
    open_uri(uri_main, text);
    completion = request_at(uri_main, "textDocument/completion", 6, 21, "");
    PURR_CHECK(offers(completion, "idle") && offers(completion, "sprint") && offers(completion, "TryGetByName") && !offers(completion, "hand"));
    PURR_CHECK(has(completion, "original source name `Run`"));

    snprintf(text, sizeof text, "%sview V()\n{\n    var pose = hero.animations.idle.Sample(0);\n"
                               "    Debug.Log(hero.animations.idle.name);\n    var hand = hero.skeleton.bones.hand;\n"
                               "    Debug.Log(\"\" + pose.Model(hand).c3.x);\n}\n", prefix);
    open_uri(uri_main, text);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request_at(uri_main, "textDocument/hover", 5, 34, "");
    PURR_CHECK(has(hover, "Animation idle") && has(hover, "original source name `Idle`"));
    hover = request_at(uri_main, "textDocument/hover", 5, 40, "");
    PURR_CHECK(has(hover, "Sample(float seconds, Playback playback = Playback.Clamp)") && has(hover, "deterministic math"));
    const char *help = request_at(uri_main, "textDocument/signatureHelp", 5, 44, "");
    PURR_CHECK(has(help, "Playback playback = Playback.Clamp") && has(help, "activeParameter"));

    snprintf(text, sizeof text, "%sview V()\n{\n    hero.skeleton.bones.\n}\n", prefix);
    open_uri(uri_main, text);
    completion = request_at(uri_main, "textDocument/completion", 5, 24, "");
    PURR_CHECK(offers(completion, "root") && offers(completion, "hand") && offers(completion, "TryGetByName") && !offers(completion, "data"));

    // A watched notification invalidates even the unchanged file's size/time.
    char changed[1024];
    snprintf(changed, sizeof changed, "{\"jsonrpc\":\"2.0\",\"method\":\"workspace/didChangeWatchedFiles\","
                                    "\"params\":{\"changes\":[{\"uri\":\"%s\",\"type\":2}]}}", uri_model);
    warm = model_metadata_statistics();
    handle(changed);
    PURR_CHECK(model_metadata_statistics().parses == warm.parses + 1 && model_metadata_statistics().file_reads == warm.file_reads + 1);
    completion = request_at(uri_main, "textDocument/completion", 5, 24, "");
    PURR_CHECK(offers(completion, "hand"));
    PURR_CHECK(model_metadata_statistics().parses == warm.parses + 1);

    completion = request_at(uri_main, "textDocument/completion", 1, 42, "");
    PURR_CHECK(offers(completion, "hero.gltf") && !offers(completion, "other.obj"));
    remove_game_file("lsp_skin/main.purr");
    remove_game_file("lsp_skin/art/hero.gltf");
    remove_game_file("lsp_skin/art/other.obj");
    remove_game_file("lsp_skin/.purr/assets.sha256");
    remove_game_file("lsp_skin/.purr/.gitignore");
    remove_folder("lsp_skin/.purr");
    remove_folder("lsp_skin/art");
    remove_folder("lsp_skin");
    clear_sent();
    lsp_free(&server);
    model_metadata_forget();
}

PURR_TEST(lsp_skinned_fbx_catalogs_complete_names_paths_and_refresh)
{
    if (!find_game_dir()) return;
    model_metadata_forget();
    make_folder("lsp_fbx");
    make_folder("lsp_fbx/art");
    static const char prefix[] = "struct Corner { float3 position; }\n"
                                 "asset SkinnedMesh<Corner> hero = \"art/hero.FBX\";\n"
                                 "asset List<SkinnedMesh<Corner>> models = \"art/hero.FBX\";\n"
                                 "scene Main { }\n";
    write_file("lsp_fbx/main.purr", prefix);
    write_file("lsp_fbx/art/hero.FBX", fbx_catalog_fixture);
    pin_file_time("lsp_fbx/art/hero.FBX");
    write_file("lsp_fbx/art/static.obj", "not a skinned format");
    char root[700], uri_main[700], uri_model[700], text[2048];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_fbx", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_fbx/main.purr", dir);
    snprintf(uri_model, sizeof uri_model, "file:///%s/lsp_fbx/art/hero.FBX", dir);
    start_in_with(root, ASSET_EDITOR_CAPABILITIES);
    handle("{\"jsonrpc\":\"2.0\",\"method\":\"initialized\",\"params\":{}}");
    PURR_CHECK(sent_with("**/*.[fF][bB][xX]") != NULL);
    snprintf(text, sizeof text, "%sview V()\n{\n    hero.animations.\n}\n", prefix);
    open_uri(uri_main, text);
    const char *completion = request_at(uri_main, "textDocument/completion", 6, 20, "");
    PURR_CHECK(offers(completion, "idle") && offers(completion, "run") && has(completion, "original source name `Idle`"));
    const model_metadata_stats warm = model_metadata_statistics();
    open_uri(uri_main, text);
    PURR_CHECK(model_metadata_statistics().parses == warm.parses && model_metadata_statistics().file_reads == warm.file_reads);
    snprintf(text, sizeof text, "%sview V()\n{\n    hero.skeleton.bones.\n}\n", prefix);
    open_uri(uri_main, text);
    completion = request_at(uri_main, "textDocument/completion", 6, 24, "");
    PURR_CHECK(offers(completion, "root") && offers(completion, "hand") && offers(completion, "TryGetByName"));
    completion = request_at(uri_main, "textDocument/completion", 1, 42, "");
    PURR_CHECK(offers(completion, "hero.FBX") && !offers(completion, "static.obj"));
    completion = request_at(uri_main, "textDocument/completion", 2, 50, "");
    PURR_CHECK(offers(completion, "*.fbx") && offers(completion, "**/*.fbx") && !offers(completion, "*.obj"));
    snprintf(text, sizeof text, "%sview V()\n{\n    Debug.Log(hero.animations.idle.name);\n}\n", prefix);
    open_uri(uri_main, text);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request_at(uri_main, "textDocument/hover", 6, 32, "");
    PURR_CHECK(has(hover, "Animation idle") && has(hover, "original source name `Idle`"));
    char notification[1024];
    snprintf(notification, sizeof notification, "{\"jsonrpc\":\"2.0\",\"method\":\"workspace/didChangeWatchedFiles\","
             "\"params\":{\"changes\":[{\"uri\":\"%s\",\"type\":2}]}}", uri_model);
    handle(notification);
    PURR_CHECK(model_metadata_statistics().parses == warm.parses + 1u && model_metadata_statistics().file_reads == warm.file_reads + 1u);
    static const char animation_prefix[] = "asset AnimationCatalog movement = \"art/hero.FBX\";\n"
                                           "asset List<AnimationCatalog> clips = \"art/hero.FBX\";\n"
                                           "scene Main { }\n";
    snprintf(text, sizeof text, "%sview V()\n{\n    movement.\n}\n", animation_prefix);
    open_uri(uri_main, text);
    completion = request_at(uri_main, "textDocument/completion", 5, 13, "");
    PURR_CHECK(offers(completion, "idle") && offers(completion, "run") && offers(completion, "TryGetByName")
               && offers(completion, "TryGetAt") && offers(completion, "count") && !offers(completion, "skeleton"));
    PURR_CHECK(has(completion, "original source name `Idle`"));
    const model_metadata_stats shared = model_metadata_statistics();
    PURR_CHECK(shared.parses == warm.parses + 1u && shared.file_reads == warm.file_reads + 1u);
    completion = request_at(uri_main, "textDocument/completion", 0, (int)strlen("asset AnimationCatalog movement = \"art/"), "");
    PURR_CHECK(offers(completion, "hero.FBX") && !offers(completion, "static.obj"));
    completion = request_at(uri_main, "textDocument/completion", 1, (int)strlen("asset List<AnimationCatalog> clips = \"art/"), "");
    PURR_CHECK(offers(completion, "*.fbx") && offers(completion, "**/*.fbx") && !offers(completion, "*.obj"));
    hover = request_at(uri_main, "textDocument/hover", 0, (int)strlen("asset AnimationCatalog ") + 2, "");
    PURR_CHECK(has(hover, "asset AnimationCatalog movement") && has(hover, "glTF or FBX") && has(hover, "without typed mesh geometry"));
    char replacement[sizeof fbx_catalog_fixture];
    memcpy(replacement, fbx_catalog_fixture, sizeof fbx_catalog_fixture);
    memcpy(strstr(replacement, "Idle"), "Walk", 4);
    rewrite_file("lsp_fbx/art/hero.FBX", replacement);
    open_uri(uri_main, text);
    // Seen with no notification, though its size and time are the old ones
    completion = request_at(uri_main, "textDocument/completion", 5, 13, "");
    PURR_CHECK(offers(completion, "walk") && !offers(completion, "idle"));
    notify_file(uri_model, 2);
    completion = request_at(uri_main, "textDocument/completion", 5, 13, "");
    PURR_CHECK(offers(completion, "walk") && !offers(completion, "idle"));
    PURR_CHECK(model_metadata_statistics().parses == shared.parses + 2u && model_metadata_statistics().file_reads == shared.file_reads + 2u);
    remove_game_file("lsp_fbx/main.purr");
    remove_game_file("lsp_fbx/art/hero.FBX");
    remove_game_file("lsp_fbx/art/static.obj");
    remove_game_file("lsp_fbx/.purr/assets.sha256");
    remove_game_file("lsp_fbx/.purr/.gitignore");
    remove_folder("lsp_fbx/.purr");
    remove_folder("lsp_fbx/art");
    remove_folder("lsp_fbx");
    clear_sent();
    lsp_free(&server);
    model_metadata_forget();
}

PURR_TEST(lsp_skinned_unavailable_catalogs_are_not_missing_members)
{
    if (!find_game_dir()) return;
    model_metadata_forget();
    make_folder("lsp_skin_status");
    static const char main_file[] = "asset SkinnedMesh<Vertex3> hero = \"hero.gltf\";\n"
                                    "scene Main { }\nview V()\n{\n    Debug.Log(hero.animations.walk.name);\n}\n";
    write_file("lsp_skin_status/main.purr", main_file);
    write_file("lsp_skin_status/hero.gltf", "{\"asset\":{\"version\":\"2.0\"},\"animations\":[{\"name\":\"Idle\"}]}");
    char root[700], uri_main[700], path[700];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_skin_status", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_skin_status/main.purr", dir);
    start_in_with(root, ASSET_EDITOR_CAPABILITIES);
    open_uri(uri_main, main_file);
    PURR_CHECK(has(last_sent(), "AnimationCatalog has no member 'walk'") && !has(last_sent(), "can't check the model's names yet"));
    write_file("lsp_skin_status/hero.gltf", "{broken JSON}");
    game_path(path, sizeof path, "lsp_skin_status/hero.gltf");
    model_metadata_invalidate(path);
    open_uri(uri_main, main_file);
    PURR_CHECK(has(last_sent(), "can't check animation 'walk': the model's data is invalid") && !has(last_sent(), "has no member 'walk'"));
    PURR_CHECK(diagnosed(0, (int)(strchr(main_file, '"') - main_file), 11, 1,
                         "can't read the model: has incomplete or invalid JSON"));
    remove_game_file("lsp_skin_status/hero.gltf");
    open_uri(uri_main, main_file);
    PURR_CHECK(has(last_sent(), "can't check animation 'walk': the model's data is not available") && !has(last_sent(), "has no member 'walk'"));
    PURR_CHECK(diagnosed(0, (int)(strchr(main_file, '"') - main_file), 11, 3, "can't check the model's names yet:"));

    static const char dynamic[] = "asset SkinnedMesh<Vertex3> hero = \"https://must-never-be-contacted.invalid/model.glb\";\n"
                                 "scene Main { }\nview V() { if (hero.animations.TryGetByName(\"Idle\", out var clip)) Debug.Log(clip.name); }\n";
    open_uri(uri_main, dynamic);
    PURR_CHECK(diagnosed(0, (int)(strchr(dynamic, '"') - dynamic), 51, 3, "can't check the model's names yet:")
               && !has(last_sent(), "\"severity\":1"));

    model_metadata_forget();
    static const char uncached[] = "asset SkinnedMesh<Vertex3> hero = \"https://must-never-be-contacted.invalid/model.glb\";\n"
                                   "scene Main { }\nview V()\n{\n    Debug.Log(hero.animations.walk.name);\n}\n";
    open_uri(uri_main, uncached);
    PURR_CHECK(has(last_sent(), "can't check animation 'walk': the model's data is not available") && !has(last_sent(), "has no member 'walk'"));
    PURR_CHECK(diagnosed(0, (int)(strchr(uncached, '"') - uncached), 51, 3, "can't check the model's names yet:"));
    PURR_CHECK(model_metadata_statistics().file_reads == 0 && model_metadata_statistics().parses == 0);
    static const char contracted[] = "struct Locomotion { Animation idle; }\n"
                                     "asset SkinnedMesh<Vertex3, Locomotion> hero = \"https://must-never-be-contacted.invalid/model.glb\";\n"
                                     "scene Main { }\nview V()\n{\n    hero.animations.\n}\n";
    open_uri(uri_main, contracted);
    const char *completion = request_at(uri_main, "textDocument/completion", 5, 20, "");
    PURR_CHECK(offers(completion, "idle") && offers(completion, "TryGetByName"));
    PURR_CHECK(has(completion, "required normalized source identifier `idle`"));
    PURR_CHECK(model_metadata_statistics().file_reads == 0 && model_metadata_statistics().parses == 0);
    remove_game_file("lsp_skin_status/main.purr");
    remove_game_file("lsp_skin_status/.purr/assets.sha256");
    remove_game_file("lsp_skin_status/.purr/.gitignore");
    remove_folder("lsp_skin_status/.purr");
    remove_folder("lsp_skin_status");
    clear_sent();
    lsp_free(&server);
    model_metadata_forget();
}

PURR_TEST(lsp_skinned_obj_diagnostics_explain_the_supported_format)
{
    if (!find_game_dir()) return;
    model_metadata_forget();
    make_folder("lsp_skin_format");
    static const char obj[] = "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
    static const char local[] = "asset SkinnedMesh<Vertex3> hero = \"character.obj\";\nscene Main { }\n";
    static const char primary[] = "a SkinnedMesh can't come from an OBJ file";
    static const char guidance[] = "use Mesh<V> for a static OBJ, or export the model as glTF 2.0 or FBX";
    write_file("lsp_skin_format/main.purr", local);
    write_file("lsp_skin_format/character.obj", obj);
    char root[700], uri_main[700];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_skin_format", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_skin_format/main.purr", dir);
    start_in_with(root, ASSET_EDITOR_CAPABILITIES);
    open_uri(uri_main, local);
    PURR_CHECK(diagnosed(0, (int)(strchr(local, '"') - local), 15, 1, primary));
    PURR_CHECK(has(last_sent(), guidance) && !has(last_sent(), "incomplete or invalid JSON")
               && !has(last_sent(), "can't read the model"));
    write_file("lsp_skin_format/character.obj", "{\"asset\":{\"version\":\"2.0\"}}");
    open_uri(uri_main, local);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));

    write_file("lsp_skin_format/character.DAE", "<COLLADA/>");
    static const char dae[] = "asset SkinnedMesh<Vertex3> hero = \"character.DAE\";\nscene Main { }\n";
    open_uri(uri_main, dae);
    PURR_CHECK(diagnosed(0, (int)(strchr(dae, '"') - dae), 15, 1, "'character.DAE' isn't a supported SkinnedMesh format"));
    PURR_CHECK(has(last_sent(), "export the rigged model as glTF 2.0") && !has(last_sent(), "invalid JSON"));

    model_metadata_forget();
    static const char url[] = "https://must-never-be-contacted.invalid/character.OBJ?revision=1#preview";
    char remote[512];
    snprintf(remote, sizeof remote, "asset SkinnedMesh<Vertex3> hero = \"%s\";\nscene Main { }\n", url);
    open_uri(uri_main, remote);
    PURR_CHECK(diagnosed(0, (int)(strchr(remote, '"') - remote), (int)strlen(url) + 2, 3,
                         "can't check the model's names yet:"));
    PURR_CHECK(!has(last_sent(), "\"severity\":1") && model_metadata_statistics().file_reads == 0
               && model_metadata_statistics().parses == 0);
    make_folder("lsp_skin_format/.purr");
    make_folder("lsp_skin_format/.purr/assets");
    make_folder("lsp_skin_format/.purr/assets/urls");
    char digest[65], cache[160];
    sha256_hex(url, strlen(url), digest);
    snprintf(cache, sizeof cache, "lsp_skin_format/.purr/assets/urls/%s", digest);
    write_file(cache, obj);
    open_uri(uri_main, remote);
    PURR_CHECK(diagnosed(0, (int)(strchr(remote, '"') - remote), (int)strlen(url) + 2, 1, primary));
    PURR_CHECK(has(last_sent(), guidance) && !has(last_sent(), "incomplete or invalid JSON")
               && !has(last_sent(), "can't read the model"));
    PURR_CHECK(model_metadata_statistics().file_reads == 1);
    remove_game_file(cache);
    remove_game_file("lsp_skin_format/main.purr");
    remove_game_file("lsp_skin_format/character.obj");
    remove_game_file("lsp_skin_format/character.DAE");
    remove_game_file("lsp_skin_format/.purr/assets.sha256");
    remove_game_file("lsp_skin_format/.purr/.gitignore");
    remove_folder("lsp_skin_format/.purr/assets/urls");
    remove_folder("lsp_skin_format/.purr/assets");
    remove_folder("lsp_skin_format/.purr");
    remove_folder("lsp_skin_format");
    clear_sent();
    lsp_free(&server);
    model_metadata_forget();
}

PURR_TEST(lsp_float_bitcasts_and_float_hash_help)
{
    start();
    const char *math = complete("scene Main { }\nview V() { Math.$ }\n");
    PURR_CHECK(offers(math, "AsInt") && offers(math, "AsFloat") && offers(math, "Hash"));
    open_document("scene Main { }\nview V() { var bits = Math.AsI$nt(float3(1, 2, 3)); Debug.Log(\"\" + bits); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *bits = request("textDocument/hover");
    PURR_CHECK(has(bits, "Math.AsInt(float3 value) -> int3") && has(bits, "The same 32 bits read as an int"));
    open_document("scene Main { }\nview V() { var hash = Math.Ha$sh(float4(1, 2, 3, 4)); Debug.Log(\"\" + hash); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "0 and -0 give different ones"));
}

PURR_TEST(lsp_skinned_blend_shapes_complete_hover_and_help)
{
    start();
    const char *completion = complete("scene Main { }\nview V()\n{\n    SkinnedMesh<Vertex3> model = default;\n    model.$\n}\n");
    PURR_CHECK(offers(completion, "blendShapes") && offers(completion, "Shaped") && has(completion, "Shaped(List<float> weights)"));
    completion = complete("scene Main { }\nview V()\n{\n    SkinnedMesh<Vertex3> model = default;\n    var n = model.blendShapes.count;\n"
                          "    model.blendShapes.$\n}\n");
    PURR_CHECK(offers(completion, "count") && offers(completion, "TryGetByName") && offers(completion, "TryGetAt")
               && !offers(completion, "data"));
    completion = complete("scene Main { }\nview V()\n{\n    SkinnedMesh<Vertex3> model = default;\n"
                          "    if (model.blendShapes.TryGetByName(\"jawOpen\", out var jaw)) {\n        Debug.Log(jaw.$);\n    }\n}\n");
    PURR_CHECK(offers(completion, "name") && offers(completion, "weight") && !offers(completion, "index"));
    // `out BlendShape` names the type; the static form still offers Decode only.
    open_document("scene Main { }\nview V()\n{\n    SkinnedMesh<Vertex3> model = default;\n"
                  "    model.blendShapes.TryGetAt(0, out BlendShape first);\n"
                  "    var open = model.Sha$ped([first.weight, 1]);\n    Debug.Log(\"\" + open.vertices.count);\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "Shaped(List<float> weights)") && has(hover, "SkinnedMesh<Vertex3>") && has(hover, "extrapolating"));
    open_document("scene Main { }\nview V()\n{\n    SkinnedMesh<Vertex3> model = default;\n"
                  "    var open = model.Shaped($[0.5]);\n    Debug.Log(\"\" + open.vertices.count);\n}\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "Shaped(List<float> weights)"));
    open_document("scene Main { }\nview V()\n{\n    SkinnedMesh<Vertex3> model = default;\n    var n = model.blend$Shapes.count;\n"
                  "    Debug.Log(\"\" + n);\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "TryGetByName"));
    completion = complete("scene Main { }\nview V()\n{\n    var model = SkinnedMesh<Vertex3>.$\n}\n");
    PURR_CHECK(offers(completion, "Decode") && !offers(completion, "Shaped"));
}

PURR_TEST(lsp_mesh_decode_completes_hovers_and_checks)
{
    start();
    const char *completion = complete("scene Main { }\nview V()\n{\n    var model = Mesh<Vertex3>.$\n}\n");
    PURR_CHECK(offers(completion, "Decode") && has(completion, "Decode(List<byte> bytes)"));
    open_document("scene Main { }\nsingleton Art { List<byte> bytes; Mesh<Vertex3> model; }\n"
                  "system Read(mut Art art) { art.model = Mesh<Vertex3>.Dec$ode(art.bytes)!; }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "Mesh<Vertex3>.Decode(List<byte> bytes)") && has(hover, "fails IOError") && has(hover, ".obj"));
    open_document("scene Main { }\nusing Model = Mesh<Vertex3>;\nsingleton Art { List<byte> bytes; Model model; }\n"
                  "system Read(mut Art art) { art.model = Model.Decode($art.bytes)!; }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/signatureHelp"), "Decode(List<byte> bytes)"));
}

PURR_TEST(lsp_grid_bytes_completes_hovers_and_checks)
{
    start();
    const char *completion = complete("scene Main { }\nview V()\n{\n    var cells = Grid3<int>.$\n}\n");
    PURR_CHECK(offers(completion, "FromBytes") && has(completion, "FromBytes(List<byte> bytes)"));
    completion = complete("scene Main { }\nsingleton Field { Grid2<int> cells; }\nview V(Field field) { field.cells.$ }\n");
    PURR_CHECK(offers(completion, "ToBytes") && !offers(completion, "FromBytes"));
    open_document("scene Main { }\nsingleton Field { Grid3<int> cells; List<byte> saved; }\n"
                  "system Read(mut Field field) { field.cells = Grid3<int>.From$Bytes(field.saved)!; }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "Grid3<int>.FromBytes(List<byte> bytes) -> Grid3<int> fails IOError") && has(hover, "InvalidData"));
    open_document("scene Main { }\nsingleton Field { Grid3<int> cells; List<byte> saved; }\n"
                  "system Save(mut Field field) { field.saved = field.cells.To$Bytes(); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "Grid3<int>.ToBytes() -> List<byte>"));
    open_document("scene Main { }\nsingleton Field { Grid2<int> cells; List<byte> saved; }\n"
                  "system Read(mut Field field) { field.cells = Grid2<int>.FromBytes($field.saved)!; }\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "FromBytes(List<byte> bytes)"));
}

// The server's store in match code: completion offers its calls, List among them; hover shows each form of a call
// and Listed's fields; signature help has each form; a listing's arguments are named as the checker read them
PURR_TEST(lsp_storage_completes_hovers_and_names_listings)
{
    start();
    const char *completion = complete("scene Main { }\nsystem S()\n{\n    Storage.$\n}\n");
    PURR_CHECK(offers(completion, "List") && offers(completion, "Load") && offers(completion, "Save") && offers(completion, "Delete")
               && has(completion, "Storage.List(string prefix)"));
    completion = complete("scene Main { }\nview V()\n{\n    Storage.$\n}\n"); // Local code: not the store's
    PURR_CHECK(!offers(completion, "List") && !offers(completion, "Save"));
    open_document("scene Main { }\nsingleton Seen { int keys; }\n"
                  "system S() { Storage.Li$st(\"chunks/\", \"chunks/9\"); }\n"
                  "event(Listed listed) Count(mut Seen seen) { seen.keys += listed.keys.count; }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "Storage.List(string prefix)") && has(hover, "Storage.List(string prefix, string after, Entity entity)")
               && has(hover, "Listed"));
    const char *hints = request_at("file:///test.purr", "textDocument/inlayHint", 0, 0,
                                   "\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":10,\"character\":0}}");
    PURR_CHECK(has(hints, "\"label\":\"prefix:\"") && has(hints, "\"label\":\"after:\"") && !has(hints, "\"label\":\"key:\""));
    open_document("scene Main { }\ncomponent Shelf { int keys; }\n"
                  "system S(Shelf shelf) { if (shelf.keys == 0) Storage.List(\"chunks/\", $this); }\n"
                  "event(Listed listed) Count(mut Shelf shelf) { shelf.keys += listed.keys.count; }\n");
    PURR_CHECK(!has(last_sent(), "\"severity\":1")); // (Warned that nothing spawns a Shelf)
    const char *help = request("textDocument/signatureHelp");
    PURR_CHECK(has(help, "Storage.List(string prefix, Entity entity)") && has(help, "Storage.List(string prefix, string after)"));
    open_document("scene Main { }\nsingleton Seen { int keys; }\nsystem S() { Storage.List(\"\"); }\n"
                  "event(List$ed listed) Count(mut Seen seen) { seen.keys += listed.keys.count; }\n");
    hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "List<string> keys") && has(hover, "bool more"));
    // A program that never lists has no Listed
    open_document("scene Main { }\nsingleton Seen { int keys; }\nsystem S() { Storage.Load(\"k\"); }\n"
                  "event(Listed listed) Count(mut Seen seen) { seen.keys += 1; }\n");
    PURR_CHECK(has(last_sent(), "\"severity\":1"));
}

// What a match task awaits of the store: after `await`, the load and the listing whose answers are its values, their
// forms on hover first, and StorageKeys' fields
PURR_TEST(lsp_storage_awaited_completes_and_hovers)
{
    start();
    const char *completion = complete("scene Main { }\nsingleton Seen { int n; }\n"
                                      "async void Fill(mut Seen seen)\n{\n    var got = await Storage.$\n}\n");
    PURR_CHECK(offers(completion, "Load") && offers(completion, "List") && !offers(completion, "Save")
               && !offers(completion, "Delete") && has(completion, "List<byte> fails IOError")
               && has(completion, "StorageKeys fails IOError"));
    completion = complete("scene Main { }\nevent Ask { }\nsingleton Seen { int n; }\n"
                          "async event(Ask ask) Fill(mut Seen seen)\n{\n    var got = await Storage.$\n}\n");
    PURR_CHECK(offers(completion, "Load") && offers(completion, "List"));
    // A local task's: the store isn't this machine's
    completion = complete("scene Main { }\nlocal singleton Menu { int n; }\n"
                          "async void Fill(mut Menu menu)\n{\n    var got = await Storage.$\n}\n");
    PURR_CHECK(!offers(completion, "Load") && !offers(completion, "List"));
    open_document("scene Main { }\nsingleton Seen { int n; }\n"
                  "async void Fill(mut Seen seen)\n{\n"
                  "    if (await Storage.Lo$ad(\"chunk\") is List<byte> bytes) seen.n = bytes.count;\n}\n"
                  "system S(mut Seen seen) { if (seen.n == 0) Fill(seen); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "await Storage.Load(string key) -> List<byte> fails IOError") && has(hover, "IOError.NotFound")
               && has(hover, "IOError.InvalidPath") && has(hover, "Storage.Load(string key, Entity entity)"));
    PURR_CHECK(strstr(hover, "await Storage.Load") < strstr(hover, "Storage.Load(string key, Entity entity)"));
    open_document("scene Main { }\nsingleton Seen { int n; }\n"
                  "async void Count(mut Seen seen)\n{\n"
                  "    var page = await Storage.List(\"chunks/\") ?? default;\n"
                  "    seen.n = page.ke$ys.count;\n}\n"
                  "system S(mut Seen seen) { if (seen.n == 0) Count(seen); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "List<string>"));
    open_document("scene Main { }\nsingleton Seen { int n; }\n"
                  "async void Count(mut Seen seen)\n{\n"
                  "    var page = await Storage.List(\"chunks/\", $\"chunks/9\") ?? default;\n"
                  "    seen.n = page.keys.count;\n}\n"
                  "system S(mut Seen seen) { if (seen.n == 0) Count(seen); }\n");
    const char *help = request("textDocument/signatureHelp");
    PURR_CHECK(has(help, "await Storage.List(string prefix, string after) -> StorageKeys fails IOError"));
    // Without await, the plain forms: a statement asks for an event
    completion = complete("scene Main { }\nsingleton Seen { int n; }\n"
                          "async void Fill(mut Seen seen)\n{\n    Storage.$\n}\n");
    PURR_CHECK(offers(completion, "Save") && offers(completion, "Load") && has(completion, "Storage.Load(string key)"));
}

PURR_TEST(lsp_humanoid_retargeting_completion_and_calibration_help)
{
    start();
    const char *completion = complete("void Helper($\n");
    PURR_CHECK(offers(completion, "HumanoidRig") && offers(completion, "HumanoidBone")
               && offers(completion, "HumanoidBoneStatus") && offers(completion, "RetargetMap") && offers(completion, "RetargetError"));
    completion = complete("scene Main { }\nview V() { var rig = HumanoidRig.$ }\n");
    PURR_CHECK(offers(completion, "Auto") && !offers(completion, "GetStatus") && has(completion, "Auto(Pose referencePose)"));
    completion = complete("scene Main { }\nview V() { var mapping = RetargetMap.$ }\n");
    PURR_CHECK(offers(completion, "Create") && !offers(completion, "rootScale") && has(completion, "fails RetargetError"));
    completion = complete("scene Main { }\nvoid Inspect(HumanoidRig rig) { rig.$ }\n");
    PURR_CHECK(offers(completion, "referencePose") && offers(completion, "GetStatus") && !offers(completion, "Auto")
               && !offers(completion, "bones") && !offers(completion, "status"));
    completion = complete("scene Main { }\nvoid Inspect(RetargetMap mapping) { mapping.$ }\n");
    PURR_CHECK(offers(completion, "rootScale") && offers(completion, "rootOffset") && offers(completion, "headingDegrees")
               && offers(completion, "spineDistribution") && offers(completion, "twistDistribution")
               && !offers(completion, "Create") && !offers(completion, "sourceData") && !offers(completion, "targetData") && !offers(completion, "plan"));
    completion = complete("scene Main { }\nvoid Inspect(Animation clip) { clip.skeleton.$ }\n");
    PURR_CHECK(offers(completion, "bones") && offers(completion, "RestPose"));
    completion = complete("scene Main { }\nvoid Inspect(Pose pose) { pose.$ }\n");
    PURR_CHECK(offers(completion, "skeleton") && offers(completion, "Retarget") && !offers(completion, "transforms"));
    completion = complete("scene Main { }\nvoid Inspect(HumanoidRig rig) { rig.referencePose.skeleton.bones.$ }\n");
    PURR_CHECK(offers(completion, "TryGetByName") && offers(completion, "TryGetAt") && offers(completion, "NameOf"));
    completion = complete("scene Main { }\nvoid Inspect(Animation clip) { clip.skeleton.Na$ }\n");
    PURR_CHECK(offers(completion, "NameOf") && has(completion, "NameOf(Bone bone)"));
    completion = complete("scene Main { }\nvoid Inspect(Bone bone) { bone.$ }\n");
    PURR_CHECK(offers(completion, "index") && !offers(completion, "fingerprint"));
    open_document("scene Main { }\nint Place(HumanoidRig rig) { return rig[HumanoidBone.Head].in$dex; }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "index in its skeleton"));

    open_document("scene Main { }\nHumanoidRig Characterize(Pose reference) { return HumanoidRig.Au$to(reference); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "HumanoidRig.Auto(Pose referencePose)") && has(hover, "first frame"));
    open_document("scene Main { }\nPose Reference(HumanoidRig rig) { return rig.reference$Pose; }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "explicit calibration pose"));
    open_document("scene Main { }\nfloat Heading(RetargetMap mapping) { return mapping.heading$Degrees; }\n");
    PURR_CHECK(has(request("textDocument/hover"), "degrees"));
    open_document("scene Main { }\nSkeleton Source(Animation clip) { return clip.ske$leton; }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "not necessarily a neutral reference pose"));
    open_document("scene Main { }\nHumanoidRig Copy(Humanoid$Rig rig) { return rig; }\n");
    PURR_CHECK(has(request("textDocument/hover"), "Reusable humanoid bone assignments"));
}

PURR_TEST(lsp_humanoid_retargeting_roles_signatures_and_restrictions)
{
    start();
    const char *completion = complete("scene Main { }\nBone Read(HumanoidRig rig) { return rig[$]; }\n");
    PURR_CHECK(offers(completion, "HumanoidBone") && offers(completion, "HumanoidBone.LeftHand"));
    completion = complete("scene Main { }\nBone Read(HumanoidRig rig) { return rig[.$]; }\n");
    PURR_CHECK(offers(completion, "LeftHand") && offers(completion, "UpperChest") && offers(completion, "RightLittleDistal")
               && !offers(completion, "HumanoidBone.LeftHand"));
    completion = complete("scene Main { }\nHumanoidBoneStatus Read(HumanoidRig rig) { return rig.GetStatus($); }\n");
    PURR_CHECK(offers(completion, "HumanoidBone.LeftHand"));
    completion = complete("scene Main { }\nHumanoidBoneStatus Read(HumanoidRig rig) { return rig.GetStatus(bone: .$); }\n");
    PURR_CHECK(offers(completion, "LeftHand") && !offers(completion, "Missing"));
    completion = complete("scene Main { }\nHumanoidBoneStatus Read(HumanoidRig rig) { return HumanoidBoneStatus.$; }\n");
    PURR_CHECK(offers(completion, "Missing") && offers(completion, "Automatic") && offers(completion, "Uncertain") && offers(completion, "Manual"));

    open_document("scene Main { }\nHumanoidBoneStatus Assign(Pose reference, Bone hand) {\n"
                  "    mut var rig = HumanoidRig.Auto(reference);\n    rig[.LeftHand] = hand;\n    return rig.GetSta$tus(.LeftHand);\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "GetStatus(HumanoidBone bone)"));
    open_document("scene Main { }\nRetargetMap Prepare(Animation clip, HumanoidRig sourceRig, HumanoidRig targetRig) {\n"
                  "    return RetargetMap.Cre$ate(clip.skeleton, sourceRig, targetRig)!;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "RetargetMap.Create(Skeleton source, HumanoidRig sourceRig, HumanoidRig targetRig)")
               && has(hover, "fails RetargetError") && has(hover, "actual animation skeleton"));
    open_document("scene Main { }\nRetargetMap Prepare(Animation clip, HumanoidRig sourceRig, HumanoidRig targetRig) {\n"
                  "    return RetargetMap.Create(targetRig: targetRig, source: clip.skeleton, sourceRig: $sourceRig)!;\n}\n");
    const char *help = request("textDocument/signatureHelp");
    PURR_CHECK(has(help, "fails RetargetError") && has(help, "\"activeParameter\":1"));
    open_document("scene Main { }\nview V() { var mapping = RetargetMap.Create($\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "Create(Skeleton source, HumanoidRig sourceRig, HumanoidRig targetRig)"));
    open_document("scene Main { }\nHumanoidRig Characterize(Pose reference) { return HumanoidRig.Auto($reference); }\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "Auto(Pose referencePose)"));
    open_document("scene Main { }\nbool Apply(mut Pose target, Pose source, RetargetMap mapping) { return target.Reta$rget(source, mapping); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "Returns false and leaves the target unchanged"));
    open_document("scene Main { }\nbool Apply(mut Pose target, Pose source, RetargetMap mapping) { return target.Retarget(source, $mapping); }\n");
    help = request("textDocument/signatureHelp");
    PURR_CHECK(has(help, "Retarget(Pose source, RetargetMap mapping) -> bool") && has(help, "\"activeParameter\":1"));

    open_document("scene Main { }\nbool Apply(Pose target, Pose source, RetargetMap mapping) { return target.Retarget(source, mapping); }\n");
    PURR_CHECK(has(last_sent(), "\"severity\":1"));
    open_document("scene Main { }\nvoid Assign(HumanoidRig rig, Bone hand) { rig[.LeftHand] = hand; }\n");
    PURR_CHECK(has(last_sent(), "\"severity\":1"));
}

PURR_TEST(lsp_humanoid_runtime_bake_overloads_and_hints)
{
    start();
    const char *reply = complete("scene Main { }\nvoid Inspect(RetargetMap mapping) { mapping.$ }\n");
    PURR_CHECK(offers(reply, "Bake") && !offers(reply, "Create") && has(reply, "sampleRate = 60")
               && has(reply, "IOError.InvalidData") && has(reply, "AnimationCatalog"));
    reply = complete("scene Main { }\nview V() { var mapping = RetargetMap.$ }\n");
    PURR_CHECK(offers(reply, "Create") && !offers(reply, "Bake"));
    open_document("scene Main { }\nAnimation Convert(RetargetMap mapping, Animation clip, Skeleton target) {\n"
                  "    return mapping.Ba$ke(clip, target)!;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    reply = request("textDocument/hover");
    PURR_CHECK(has(reply, "Bake(Animation source, Skeleton target, float sampleRate = 60) -> Animation fails IOError")
               && has(reply, "ordinary owned") && has(reply, "no per-frame retargeting"));
    open_document("scene Main { }\nAnimationCatalog Convert(RetargetMap mapping, AnimationCatalog clips, Skeleton target) {\n"
                  "    return mapping.Ba$ke(clips, target)!;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    reply = request("textDocument/hover");
    PURR_CHECK(has(reply, "Bake(AnimationCatalog source, Skeleton target, float sampleRate = 60) -> AnimationCatalog fails IOError")
               && has(reply, "approximate"));
    open_document("scene Main { }\nAnimationCatalog Convert(RetargetMap mapping, AnimationCatalog clips, Skeleton target) {\n"
                  "    return mapping.Bake(clips, target, $30)!;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    reply = request("textDocument/signatureHelp");
    PURR_CHECK(has(reply, "Bake(Animation source") && has(reply, "Bake(AnimationCatalog source")
               && has(reply, "\"activeSignature\":1,\"activeParameter\":2"));
    open_document("scene Main { }\nAnimation Convert(RetargetMap mapping, Animation clip, Skeleton target) {\n"
                  "    return mapping.Bake(sampleRate: 30, target: target, source: $clip)!;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    reply = request("textDocument/signatureHelp");
    PURR_CHECK(has(reply, "\"activeSignature\":0,\"activeParameter\":0"));
    open_document("scene Main { }\nAnimation Convert(RetargetMap mapping, Animation clip, Skeleton target) {\n"
                  "    return mapping.Bake($\n");
    reply = request("textDocument/signatureHelp");
    PURR_CHECK(has(reply, "Bake(Animation source") && has(reply, "Bake(AnimationCatalog source"));
    open_document("scene Main { }\nAnimation One(RetargetMap mapping, Animation clip, Skeleton target) {\n"
                  "    return mapping.Bake(clip, target, 30)!;\n}\n"
                  "AnimationCatalog All(RetargetMap mapping, AnimationCatalog clips, Skeleton target) {\n"
                  "    return mapping.Bake(clips, target, 24)!;\n}\n"
                  "Animation DefaultRate(RetargetMap mapping, Animation clip, Skeleton target) {\n"
                  "    return mapping.Bake(clip, target)!;\n}\n"
                  "Animation NamedRate(RetargetMap mapping, Animation clip, Skeleton target) {\n"
                  "    return mapping.Bake(clip, target, sampleRate: 30)!;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(count(all_hints(), "\"label\":\"sampleRate:\"") == 2);
}

static const char *humanoid_asset_request(const char *uri, const char *marked, const char *method)
{
    char text[4096];
    size_t n = 0;
    int line = 0, column = 0, cursor_at_line = 0, cursor_at_column = 0;
    for (const char *p = marked; *p && n + 1 < sizeof text; p++) {
        if (*p == '$') { cursor_at_line = line; cursor_at_column = column; continue; }
        text[n++] = *p;
        if (*p == '\n') { line++; column = 0; } else column++;
    }
    text[n] = '\0';
    open_uri(uri, text);
    return request_at(uri, method, cursor_at_line, cursor_at_column, "");
}

PURR_TEST(lsp_humanoid_assets_bake_completion_and_signatures)
{
    if (!find_game_dir()) return;
    make_folder("lsp_humanoid_completion");
    static const char profile[] = "{\"reference\":{\"file\":\"rig.gltf\",\"pose\":\"rest\"}}";
    write_file("lsp_humanoid_completion/source.humanoid.json", profile);
    write_file("lsp_humanoid_completion/target.humanoid.json", profile);
    write_file("lsp_humanoid_completion/rig.gltf", "{\"asset\":{\"version\":\"2.0\"},\"nodes\":[{\"name\":\"Hips\"}],"
               "\"scenes\":[{\"nodes\":[0]}],\"scene\":0}");
    write_file("lsp_humanoid_completion/clip.gltf", "{\"asset\":{\"version\":\"2.0\"},\"animations\":[{\"name\":\"Idle\"}]}");
    write_file("lsp_humanoid_completion/other.txt", "text");
    write_file("lsp_humanoid_completion/main.purr", "scene Main { }\n");
    const char *dir = uri_dir();
    char root[700], uri[700], text[2048];
    snprintf(root, sizeof root, "file:///%s/lsp_humanoid_completion", dir);
    snprintf(uri, sizeof uri, "file:///%s/lsp_humanoid_completion/main.purr", dir);
    start_in_with(root, ASSET_EDITOR_CAPABILITIES);
    PURR_CHECK(offers(humanoid_asset_request(uri, "[$]\nscene Main { }\n", "textDocument/completion"), "Retarget"));
    static const char profiles[] = "const string sourcePath = \"source.humanoid.json\";\n"
                                  "const string targetPath = \"target.humanoid.json\";\n"
                                  "const string otherPath = \"other.txt\";\n"
                                  "const string clipPath = \"clip.gltf\";\n"
                                  "asset HumanoidRig sourceRig = sourcePath;\n"
                                  "asset HumanoidRig targetRig = targetPath;\n"
                                  "asset string other = otherPath;\n";
    snprintf(text, sizeof text, "%s[Retarget($)]\nasset Animation baked = clipPath;\n", profiles);
    const char *reply = humanoid_asset_request(uri, text, "textDocument/completion");
    PURR_CHECK(offers(reply, "sourceRig") && offers(reply, "targetRig") && !offers(reply, "other") && !offers(reply, "rootScale"));
    snprintf(text, sizeof text, "%s[Retarget(sourceRig, targetRig, $)]\nasset Animation baked = clipPath;\n", profiles);
    reply = humanoid_asset_request(uri, text, "textDocument/completion");
    PURR_CHECK(offers(reply, "rootScale") && offers(reply, "rootOffset") && offers(reply, "headingDegrees")
               && offers(reply, "spineDistribution") && offers(reply, "twistDistribution") && offers(reply, "sampleRate"));
    PURR_CHECK(has(reply, "sampleRate: ${1:60}") && !offers(reply, "sourceRig"));
    snprintf(text, sizeof text, "%s[Retarget(sourceRig, targetRig, sampleRate: 30, $)]\nasset Animation baked = clipPath;\n", profiles);
    reply = humanoid_asset_request(uri, text, "textDocument/completion");
    PURR_CHECK(offers(reply, "rootOffset") && !offers(reply, "sampleRate"));
    snprintf(text, sizeof text, "%sconst float3 offset = float3(0, 1, 0);\n"
             "[Retarget(sourceRig, targetRig, rootOffset: $)]\nasset Animation baked = clipPath;\n", profiles);
    reply = humanoid_asset_request(uri, text, "textDocument/completion");
    PURR_CHECK(offers(reply, "offset") && offers(reply, "float3") && !offers(reply, "sampleRate"));
    snprintf(text, sizeof text, "%s[Reta$rget(sourceRig, targetRig)]\nasset Animation baked = clipPath;\n", profiles);
    PURR_CHECK(has(humanoid_asset_request(uri, text, "textDocument/hover"), "no per-frame retargeting"));
    snprintf(text, sizeof text, "%s[Retarget(sourceRig, targetRig, sampleRate: $30)]\nasset Animation baked = clipPath;\n", profiles);
    reply = humanoid_asset_request(uri, text, "textDocument/signatureHelp");
    PURR_CHECK(has(reply, "HumanoidRig sourceRig") && has(reply, "sampleRate = 60") && has(reply, "\"activeParameter\":7"));
    PURR_CHECK(has(humanoid_asset_request(uri, "[Retarget($\n", "textDocument/signatureHelp"), "HumanoidRig targetRig"));
    remove_game_file("lsp_humanoid_completion/source.humanoid.json");
    remove_game_file("lsp_humanoid_completion/target.humanoid.json");
    remove_game_file("lsp_humanoid_completion/rig.gltf");
    remove_game_file("lsp_humanoid_completion/clip.gltf");
    remove_game_file("lsp_humanoid_completion/other.txt");
    remove_game_file("lsp_humanoid_completion/main.purr");
    remove_game_file("lsp_humanoid_completion/.purr/assets.sha256");
    remove_game_file("lsp_humanoid_completion/.purr/.gitignore");
    remove_folder("lsp_humanoid_completion/.purr");
    remove_folder("lsp_humanoid_completion");
    clear_sent();
    lsp_free(&server);
}

PURR_TEST(lsp_humanoid_assets_paths_and_bake_references)
{
    if (!find_game_dir()) return;
    make_folder("lsp_humanoid_assets");
    make_folder("lsp_humanoid_assets/art");
    static const char profile[] = "{\"reference\":{\"file\":\"rig.gltf\",\"pose\":\"rest\"}}";
    static const char rig[] = "{\"asset\":{\"version\":\"2.0\"},\"nodes\":[{\"name\":\"Hips\",\"translation\":[0,1,0]}],"
                              "\"scenes\":[{\"nodes\":[0]}],\"scene\":0}";
    static const char source[] = "namespace Rigs {\n"
        "    asset HumanoidRig sourceRig = \"art/source.humanoid.json\";\n"
        "    asset HumanoidRig targetRig = \"art/target.humanoid.json\";\n}\n"
        "const float rate = 30;\n"
        "[Retarget(Rigs.sourceRig, Rigs.targetRig, sampleRate: rate, rootOffset: float3(0, 0, 0))]\n"
        "asset Animation baked = \"art/clip.gltf\";\nscene Main { }\n"
        "asset HumanoidRig unloaded = \"art/unloaded.humanoid.json\";\n";
    write_file("lsp_humanoid_assets/main.purr", source);
    write_file("lsp_humanoid_assets/art/source.humanoid.json", profile);
    write_file("lsp_humanoid_assets/art/target.humanoid.json", profile);
    // Editor analysis resolves the profile path without importing its model.
    // A build remains responsible for checking this unavailable reference.
    write_file("lsp_humanoid_assets/art/unloaded.humanoid.json",
               "{\"reference\":{\"file\":\"not-available.fbx\",\"pose\":\"rest\"}}");
    write_file("lsp_humanoid_assets/art/unrelated.json", "{}");
    write_file("lsp_humanoid_assets/art/rig.gltf", rig);
    write_file("lsp_humanoid_assets/art/clip.gltf", "{\"asset\":{\"version\":\"2.0\"},\"animations\":[{\"name\":\"Idle\"}]}");
    const char *dir = uri_dir();
    char root[700], uri[700];
    snprintf(root, sizeof root, "file:///%s/lsp_humanoid_assets", dir);
    snprintf(uri, sizeof uri, "file:///%s/lsp_humanoid_assets/main.purr", dir);
    start_in_with(root, ASSET_EDITOR_CAPABILITIES);
    open_uri(uri, source);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *reply = request_at(uri, "textDocument/completion", 1, (int)strlen("    asset HumanoidRig sourceRig = \"art/"), "");
    PURR_CHECK(offers(reply, "source.humanoid.json") && offers(reply, "target.humanoid.json")
               && !offers(reply, "unrelated.json") && !offers(reply, "rig.gltf") && !offers(reply, "*.humanoid.json"));
    reply = request_at(uri, "textDocument/hover", 5, (int)strlen("[Retarget(Rigs.s"), "");
    PURR_CHECK(has(reply, "asset HumanoidRig sourceRig") && has(reply, ".humanoid.json profile"));
    reply = request_at(uri, "textDocument/hover", 6, (int)strlen("asset Animation b"), "");
    PURR_CHECK(has(reply, "no per-frame retargeting"));
    reply = request_at(uri, "textDocument/definition", 5, (int)strlen("[Retarget(Rigs.s"), "");
    PURR_CHECK(has(reply, "\"line\":1"));
    reply = request_at(uri, "textDocument/references", 1, (int)strlen("    asset HumanoidRig s"), "\"context\":{\"includeDeclaration\":true}");
    PURR_CHECK(count(reply, "\"uri\"") == 2);
    request_at(uri, "textDocument/rename", 5, (int)strlen("[Retarget(Rigs.s"), "\"newName\":\"calibrated\"");
    const char *edited = apply_reply(source, uri);
    PURR_CHECK(has(edited, "asset HumanoidRig calibrated") && has(edited, "Retarget(Rigs.calibrated, Rigs.targetRig"));
    request_at(uri, "textDocument/rename", 4, (int)strlen("const float r"), "\"newName\":\"frequency\"");
    edited = apply_reply(source, uri);
    PURR_CHECK(has(edited, "const float frequency") && has(edited, "sampleRate: frequency"));
    request_at(uri, "textDocument/rename", 0, (int)strlen("namespace R"), "\"newName\":\"Profiles\"");
    edited = apply_reply(source, uri);
    PURR_CHECK(has(edited, "namespace Profiles") && has(edited, "Retarget(Profiles.sourceRig, Profiles.targetRig"));
    will_rename("lsp_humanoid_assets/art/source.humanoid.json", "lsp_humanoid_assets/art/calibrated.humanoid.json");
    PURR_CHECK(has(apply_reply(source, uri), "art/calibrated.humanoid.json"));
    remove_game_file("lsp_humanoid_assets/art/source.humanoid.json");
    remove_game_file("lsp_humanoid_assets/art/target.humanoid.json");
    remove_game_file("lsp_humanoid_assets/art/unloaded.humanoid.json");
    remove_game_file("lsp_humanoid_assets/art/unrelated.json");
    remove_game_file("lsp_humanoid_assets/art/rig.gltf");
    remove_game_file("lsp_humanoid_assets/art/clip.gltf");
    remove_game_file("lsp_humanoid_assets/main.purr");
    remove_game_file("lsp_humanoid_assets/.purr/assets.sha256");
    remove_game_file("lsp_humanoid_assets/.purr/.gitignore");
    remove_folder("lsp_humanoid_assets/.purr");
    remove_folder("lsp_humanoid_assets/art");
    remove_folder("lsp_humanoid_assets");
    clear_sent();
    lsp_free(&server);
}

PURR_TEST(lsp_skinned_static_decode_and_default_pose)
{
    start();
    const char *completion = complete("void Helper($\n");
    PURR_CHECK(offers(completion, "AnimationCatalog"));
    completion = complete("scene Main { }\nview V()\n{\n    var model = SkinnedMesh<Vertex3>.$\n}\n");
    PURR_CHECK(offers(completion, "Decode") && has(completion, "self-contained GLB"));
    open_document("scene Main { }\nview V()\n{\n    var model = SkinnedMesh<Vertex3>.Dec$ode([byte(0)])!;\n"
                  "    Debug.Log(\"\" + model.indices.count);\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request("textDocument/hover");
    PURR_CHECK(has(hover, "SkinnedMesh<Vertex3>.Decode") && has(hover, "self-contained GLB") && has(hover, "fails IOError"));
    open_document("scene Main { }\nview V()\n{\n    var model = SkinnedMesh<Vertex3>.Decode($[byte(0)])!;\n"
                  "    Debug.Log(\"\" + model.indices.count);\n}\n");
    const char *help = request("textDocument/signatureHelp");
    PURR_CHECK(has(help, "Decode(List<byte> bytes)") && has(help, "SkinnedMesh<Vertex3> fails IOError"));
    completion = complete("scene Main { }\nview V()\n{\n    SkinnedMesh<Vertex3> model = default;\n    model.$\n}\n");
    PURR_CHECK(offers(completion, "animations") && offers(completion, "skeleton") && offers(completion, "defaultPose")
               && !offers(completion, "Decode") && !offers(completion, "data"));
    open_document("scene Main { }\nview V()\n{\n    SkinnedMesh<Vertex3> model = default;\n"
                  "    var pose = model.default$Pose;\n    Debug.Log(\"\" + pose.skeleton.bones.count);\n"
                  "    Debug.Log(\"\" + model.defaultPose.skeleton.bones.count);\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *rest_hover = request("textDocument/hover");
    PURR_CHECK(has(rest_hover, "Pose defaultPose") && has(rest_hover, "authored rest transforms")
               && has(rest_hover, "without animation clips"));
    completion = complete("scene Main { }\nfloat3 Shift(float3 position)\n"
                          "{\n    BoneTransform offset = default;\n    return position + offset.$\n}\n");
    PURR_CHECK(offers(completion, "position") && offers(completion, "rotation") && offers(completion, "scale"));
    open_document("scene Main { }\nstruct EmptyAlias { [Name(\"\")] Bone socket; }\n"
                  "int Count(SkinnedMesh<Vertex3, EmptyAlias> model) { return model.skeleton.bones.count; }\n");
    PURR_CHECK(has(last_sent(), "a Name can't be empty") && has(last_sent(), "\"severity\":1"));
}

PURR_TEST(lsp_animation_file_lists_clean_names_select_clips_and_refresh_all_sources)
{
    if (!find_game_dir()) return;
    model_metadata_forget();
    make_folder("lsp_animation_list");
    make_folder("lsp_animation_list/art");
    static const char walk[] = "{\"asset\":{\"version\":\"2.0\"},\"animations\":[{\"name\":\"Root|Walk\"},{\"name\":\"Root|0.Targeting Pose\"}]}";
    static const char run[] = "{\"asset\":{\"version\":\"2.0\"},\"animations\":[{\"name\":\"Root|Run\"},{\"name\":\"Root|0.Targeting Pose\"}]}";
    static const char prefix[] = "asset AnimationCatalog movement = [\"art/walk.gltf\", \"art/run.gltf\"];\n"
                                 "[Name(\"Root|Run\")] asset Animation run = \"art/run.gltf\";\n"
                                 "scene Main { }\n";
    write_file("lsp_animation_list/main.purr", prefix);
    write_file("lsp_animation_list/art/walk.gltf", walk);
    write_file("lsp_animation_list/art/run.gltf", run);
    pin_file_time("lsp_animation_list/art/run.gltf");
    char root[700], uri[700], uri_run[700], text[2048];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_animation_list", dir);
    snprintf(uri, sizeof uri, "file:///%s/lsp_animation_list/main.purr", dir);
    snprintf(uri_run, sizeof uri_run, "file:///%s/lsp_animation_list/art/run.gltf", dir);
    start_in_with(root, ASSET_EDITOR_CAPABILITIES);
    snprintf(text, sizeof text, "%sview V()\n{\n    movement.\n}\n", prefix);
    open_uri(uri, text);
    const char *completion = request_at(uri, "textDocument/completion", 5, 13, "");
    PURR_CHECK(offers(completion, "rootWalk") && offers(completion, "rootRun")
               && offers(completion, "walkRoot0TargetingPose") && offers(completion, "runRoot0TargetingPose"));
    PURR_CHECK(has(completion, "original source name `Root|Run`") && has(completion, "Imported from `art/run.gltf`"));
    PURR_CHECK(!offers(completion, "root0TargetingPose") && !offers(completion, "data"));
    const model_metadata_stats warm = model_metadata_statistics();
    PURR_CHECK(warm.parses == 2 && warm.file_reads == 2 && warm.bytes_read == sizeof walk + sizeof run - 2u);
    completion = request_at(uri, "textDocument/completion", 0, (int)strlen("asset AnimationCatalog movement = [\"art/walk.gltf\", \"art/"), "");
    PURR_CHECK(offers(completion, "run.gltf") && offers(completion, "*.gltf"));
    completion = request_at(uri, "textDocument/completion", 1, (int)strlen("[Name(\"Root|Run\")] asset Animation run = \"art/"), "");
    PURR_CHECK(offers(completion, "run.gltf") && !offers(completion, "*.gltf"));
    snprintf(text, sizeof text, "%sview V() { Debug.Log(movement.rootRun.name + run.name); }\n", prefix);
    open_uri(uri, text);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request_at(uri, "textDocument/hover", 3, (int)strlen("view V() { Debug.Log(movement.root"), "");
    PURR_CHECK(has(hover, "Animation rootRun") && has(hover, "Root|Run") && has(hover, "art/run.gltf"));
    hover = request_at(uri, "textDocument/hover", 1, (int)strlen("[Name(\"Root|Run\")] asset Animation r"), "");
    PURR_CHECK(has(hover, "asset Animation run") && has(hover, "exact clip selected"));
    char rename[2048];
    snprintf(rename, sizeof rename, "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"workspace/willRenameFiles\","
             "\"params\":{\"files\":[{\"oldUri\":\"%s\",\"newUri\":\"file:///%s/lsp_animation_list/art/jog.gltf\"}]}}", uri_run, dir);
    clear_sent();
    handle(rename);
    const char *edited = apply_reply(text, uri);
    PURR_CHECK(count(last_sent(), "\"newText\"") == 2 && has(edited, "art/jog.gltf") && !has(edited, "art/run.gltf"));
    char replacement[sizeof run];
    memcpy(replacement, run, sizeof run);
    memcpy(strstr(replacement, "Root|Run"), "Root|Jog", 8);
    write_file("lsp_animation_list/art/run.gltf", replacement);
    pin_file_time("lsp_animation_list/art/run.gltf");
    notify_file(uri_run, 2);
    snprintf(text, sizeof text, "asset AnimationCatalog movement = \"art/*.gltf\";\nscene Main { }\nview V()\n{\n    movement.\n}\n");
    open_uri(uri, text);
    completion = request_at(uri, "textDocument/completion", 4, 13, "");
    PURR_CHECK(offers(completion, "rootJog") && !offers(completion, "rootRun") && offers(completion, "rootWalk"));
    PURR_CHECK(model_metadata_statistics().parses == warm.parses + 1u);
    write_file("lsp_animation_list/art/run.gltf", "{invalid JSON}");
    notify_file(uri_run, 2);
    open_uri(uri, text);
    completion = request_at(uri, "textDocument/completion", 4, 13, "");
    PURR_CHECK(!offers(completion, "rootWalk") && !offers(completion, "rootJog") && offers(completion, "TryGetByName"));
    remove_game_file("lsp_animation_list/art/run.gltf");
    remove_game_file("lsp_animation_list/art/walk.gltf");
    remove_game_file("lsp_animation_list/main.purr");
    remove_game_file("lsp_animation_list/.purr/assets.sha256");
    remove_game_file("lsp_animation_list/.purr/.gitignore");
    remove_folder("lsp_animation_list/.purr");
    remove_folder("lsp_animation_list/art");
    remove_folder("lsp_animation_list");
    clear_sent();
    lsp_free(&server);
    model_metadata_forget();
}

PURR_TEST(lsp_animation_assets_use_cached_catalogs_and_refresh_names)
{
    if (!find_game_dir()) return;
    model_metadata_forget();
    make_folder("lsp_animations");
    make_folder("lsp_animations/art");
    static const char prefix[] = "asset AnimationCatalog movement = \"art/movement.gltf\";\nscene Main { }\n";
    static const char metadata[] = "{\"asset\":{\"version\":\"2.0\"},"
                                   "\"animations\":[{\"name\":\"Idle\"},{\"name\":\"Run\"},{\"name\":\"bad name\"},"
                                   "{\"name\":\"Jump\"},{\"name\":\"jump\"},{\"name\":\"for\"}],"
                                   "\"nodes\":[{\"name\":\"Root\"}],"
                                   "\"buffers\":[{\"uri\":\"must-not-read.bin\",\"byteLength\":99999999}]}";
    write_file("lsp_animations/main.purr", prefix);
    write_file("lsp_animations/art/movement.gltf", metadata);
    pin_file_time("lsp_animations/art/movement.gltf");
    write_file("lsp_animations/art/other.glb", "not inspected by path completion");
    write_file("lsp_animations/art/other.obj", "not glTF");
    char root[700], uri_main[700], uri_model[700], text[2048];
    const char *dir = uri_dir();
    snprintf(root, sizeof root, "file:///%s/lsp_animations", dir);
    snprintf(uri_main, sizeof uri_main, "file:///%s/lsp_animations/main.purr", dir);
    snprintf(uri_model, sizeof uri_model, "file:///%s/lsp_animations/art/movement.gltf", dir);
    start_in_with(root, ASSET_EDITOR_CAPABILITIES);
    snprintf(text, sizeof text, "%sview V()\n{\n    var clips = movement;\n    clips.\n}\n", prefix);
    open_uri(uri_main, text);
    const char *completion = request_at(uri_main, "textDocument/completion", 5, 10, "");
    PURR_CHECK(offers(completion, "idle") && offers(completion, "run") && offers(completion, "count")
               && offers(completion, "TryGetByName") && offers(completion, "TryGetAt"));
    PURR_CHECK(!offers(completion, "bad name") && !offers(completion, "jump") && !offers(completion, "for")
               && !offers(completion, "data") && !offers(completion, "skeleton") && !offers(completion, "Decode"));
    PURR_CHECK(has(completion, "original source name `Idle`"));
    model_metadata_stats warm = model_metadata_statistics();
    PURR_CHECK(warm.parses == 1 && warm.file_reads == 1 && warm.bytes_read == sizeof metadata - 1);
    open_uri(uri_main, text);
    completion = request_at(uri_main, "textDocument/completion", 5, 10, "");
    PURR_CHECK(offers(completion, "idle") && model_metadata_statistics().parses == warm.parses
               && model_metadata_statistics().file_reads == warm.file_reads);

    snprintf(text, sizeof text, "%sview V() { Debug.Log(movement.idle.name); }\n", prefix);
    open_uri(uri_main, text);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    const char *hover = request_at(uri_main, "textDocument/hover", 2, 31, "");
    PURR_CHECK(has(hover, "Animation idle") && has(hover, "original source name `Idle`"));
    hover = request_at(uri_main, "textDocument/hover", 0, (int)strlen("asset AnimationCatalog ") + 2, "");
    PURR_CHECK(has(hover, "asset AnimationCatalog movement") && has(hover, "without typed mesh geometry"));
    completion = request_at(uri_main, "textDocument/completion", 0, 40, "");
    PURR_CHECK(offers(completion, "movement.gltf") && offers(completion, "other.glb") && !offers(completion, "other.obj"));

    snprintf(text, sizeof text, "%svoid Helper(AnimationCatalog clips)\n{\n    clips.\n}\n", prefix);
    open_uri(uri_main, text);
    completion = request_at(uri_main, "textDocument/completion", 4, 10, "");
    PURR_CHECK(offers(completion, "count") && offers(completion, "TryGetByName") && offers(completion, "TryGetAt")
               && !offers(completion, "idle"));

    char replacement[sizeof metadata];
    memcpy(replacement, metadata, sizeof metadata);
    memcpy(strstr(replacement, "Idle"), "Walk", 4);
    memcpy(strstr(replacement, "Run"), "Jog", 3);
    rewrite_file("lsp_animations/art/movement.gltf", replacement);
    snprintf(text, sizeof text, "%sview V()\n{\n    movement.\n}\n", prefix);
    open_uri(uri_main, text);
    // Seen with no notification, though its size and time are the old ones
    completion = request_at(uri_main, "textDocument/completion", 4, 13, "");
    PURR_CHECK(offers(completion, "walk") && !offers(completion, "idle"));
    notify_file(uri_model, 2);
    completion = request_at(uri_main, "textDocument/completion", 4, 13, "");
    PURR_CHECK(offers(completion, "walk") && offers(completion, "jog") && !offers(completion, "idle") && !offers(completion, "run"));
    PURR_CHECK(model_metadata_statistics().parses == warm.parses + 2 && model_metadata_statistics().file_reads == warm.file_reads + 2);

    write_file("lsp_animations/art/movement.gltf", "{broken JSON}");
    notify_file(uri_model, 2);
    snprintf(text, sizeof text, "%sview V() { Debug.Log(movement.walk.name); }\n", prefix);
    open_uri(uri_main, text);
    PURR_CHECK(has(last_sent(), "can't check animation 'walk': the model's data is invalid") && has(last_sent(), "has incomplete or invalid JSON")
               && !has(last_sent(), "has no member 'walk'"));
    remove_game_file("lsp_animations/art/movement.gltf");
    notify_file(uri_model, 3);
    open_uri(uri_main, text);
    PURR_CHECK(has(last_sent(), "can't check animation 'walk': the model's data is not available") && !has(last_sent(), "has no member 'walk'"));
    model_metadata_forget();
    static const char remote[] = "asset AnimationCatalog movement = \"https://must-never-be-contacted.invalid/run.glb\";\n"
                                 "scene Main { }\nview V() { if (movement.TryGetByName(\"Run\", out var run)) Debug.Log(run.name); }\n";
    open_uri(uri_main, remote);
    PURR_CHECK(has(last_sent(), "can't check the model's names yet") && !has(last_sent(), "\"severity\":1"));
    PURR_CHECK(model_metadata_statistics().file_reads == 0 && model_metadata_statistics().parses == 0);
    write_file("lsp_animations/art/rest.gltf", "{\"asset\":{\"version\":\"2.0\"},\"nodes\":[{\"name\":\"Root\"}]}");
    static const char rest[] = "asset SkinnedMesh<Vertex3> hero = \"art/rest.gltf\";\nscene Main { }\n"
                               "view V()\n{\n    var pose = hero.defaultPose;\n    Debug.Log(\"\" + pose.skeleton.bones.count);\n"
                               "    Debug.Log(\"\" + hero.defaultPose.skeleton.bones.count);\n}\n";
    open_uri(uri_main, rest);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    hover = request_at(uri_main, "textDocument/hover", 4, 24, "");
    PURR_CHECK(has(hover, "Pose defaultPose") && has(hover, "without animation clips"));
    remove_game_file("lsp_animations/main.purr");
    remove_game_file("lsp_animations/art/rest.gltf");
    remove_game_file("lsp_animations/art/other.glb");
    remove_game_file("lsp_animations/art/other.obj");
    remove_game_file("lsp_animations/.purr/assets.sha256");
    remove_game_file("lsp_animations/.purr/.gitignore");
    remove_folder("lsp_animations/.purr");
    remove_folder("lsp_animations/art");
    remove_folder("lsp_animations");
    clear_sent();
    lsp_free(&server);
    model_metadata_forget();
}

PURR_TEST(lsp_callable_bindings_preserve_function_navigation_and_signature_types)
{
    start();
    open_document("scene Main;\nfloat Distance(float2 p) { return p.x; }\n"
                  "view Test() { Func<float2, float> fn = Dista$nce; _ = fn(float2(0)); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "Distance"));
    PURR_CHECK(has(request("textDocument/definition"), "\"start\":{\"line\":1,\"character\":6}"));
    PURR_CHECK(offers(complete("scene Main;\nlocal singleton State { $ }\n"), "Func"));
    open_document("scene Main;\nfloat Distance(float2 p) { return p.x; }\n"
                  "struct Shade { Func<float2, float> distance; }\n"
                  "local singleton State { Shade fragment; }\n"
                  "view Test(mut State state) { state.fragment = Sh$ade { distance = Distance }; }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/definition"), "\"start\":{\"line\":2,\"character\":7}"));
    open_document("scene Main;\n"
                  "view Test() { float radius = 0.25; Func<float2, float> fn = (float2 p) => Math.Length(p) - radi$us; _ = fn(float2(0)); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/definition"), "\"start\":{\"line\":1,\"character\":20}"));
}

PURR_TEST(lsp_mut_callable_types_preserve_qualifiers_and_formatting)
{
    start();
    open_document("scene Main;\nvoid Change(mut float value) { value += 1; }\n"
                  "view Test() { Func<mut float, void> fn = Change; mut float value = 0; f$n(value); }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "Func<mut float, void>"));
    const char *source = "scene Main;\nvoid Change(mut float value) { value += 1; }\n"
                         "view Test() { Func< mut float,void > fn=Change; mut float value=0; fn(value); }\n";
    open_document(source);
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    format_reply(source);
    const char *formatted = apply_reply(source, NULL);
    PURR_CHECK(has(formatted, "Func<mut float, void>"));
    PURR_CHECK(has(format_reply(formatted), "\"result\":[]"));
}

PURR_TEST(lsp_double_types_swizzles_parsing_and_signatures)
{
    start();
    open_document("component Body { [Pos$ition] double3 position; }\nscene Main { }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "float or double scalar/vector"));
    open_document("singleton Data { dou$ble value = 1.25d; double3 position; }\nscene Main { }\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    PURR_CHECK(has(request("textDocument/hover"), "64-bit IEEE float"));
    const char *types = complete("singleton Data { $ }\nscene Main { }\n");
    PURR_CHECK(offers(types, "double") && offers(types, "double2") && offers(types, "double3") && offers(types, "double4"));
    PURR_CHECK(offers(types, "double2x2") && offers(types, "double3x3") && offers(types, "double4x4"));
    const char *members = complete("singleton Data { double3 position; }\nscene Main { }\nsystem S(Data data) { var x = data.position.$ }\n");
    PURR_CHECK(offers(members, "x") && offers(members, "xz") && has(members, "double2"));
    const char *parsing = complete("scene Main { }\nsystem S() { var ok = double.$ }\n");
    PURR_CHECK(offers(parsing, "TryParse") && has(parsing, "out double value"));
    PURR_CHECK(offers(parsing, "PI") && offers(parsing, "TAU") && offers(parsing, "E"));
    const char *columns = complete("singleton Data { double3x3 basis; }\nscene Main { }\nsystem S(Data data) { var x = data.basis.$ }\n");
    PURR_CHECK(offers(columns, "c0") && offers(columns, "c2") && has(columns, "double3"));
    open_document("singleton Data { double3x3 basis; }\nscene Main { }\nsystem S(Data data) { var x = data.basis.c0.$x; Debug.Log(x); }\n");
    PURR_CHECK(has(request("textDocument/hover"), "double"));
    open_document("scene Main { }\nsystem S() { var v = double3($); Debug.Log(v); }\n");
    PURR_CHECK(has(request("textDocument/signatureHelp"), "double3(double x, double y, double z)"));
    open_document("singleton Data { float value = 1d; }\nscene Main { }\n");
    PURR_CHECK(has(last_sent(), "field 'value' is float, not double") && has(last_sent(), "float(x) converts explicitly"));
}

// A game's .tweaks file, a file of the game's analysis though not its code: a lens on each tweak it gives another
// value, going there, and a hover that says so; in the file, a tweak's name goes to its declaration and hovers; its
// errors are said as it's typed; and renaming a tweak in code renames it there.
PURR_TEST(lsp_tweaks_file)
{
    if (!find_game_dir()) return;
    make_folder("lsp_tweaks");
    static const char game[] = "tweak float KickUp = 0.5;\n"
                               "tweak int Rounds = 3;\n"
                               "scene Main { }\n"
                               "singleton Seen { float kick; }\n"
                               "system Read(mut Seen seen) { seen.kick = KickUp + Rounds; }\n";
    static const char tweaks[] = "// Recoil\nKickUp = 0.25 * 1;\n";
    write_file("lsp_tweaks/game.purr", game);
    write_file("lsp_tweaks/game.tweaks", tweaks);
    char manifest[640], manifest_text[1400], uri_game[700], uri_tweaks[700];
    game_path(manifest, sizeof manifest, "lsp_tweaks_manifest.txt");
    snprintf(manifest_text, sizeof manifest_text, "game\t%s/lsp_tweaks/\n", game_dir);
    write_file("lsp_tweaks_manifest.txt", manifest_text);
    const char *dir = uri_dir();
    snprintf(uri_game, sizeof uri_game, "file:///%s/lsp_tweaks/game.purr", dir);
    snprintf(uri_tweaks, sizeof uri_tweaks, "file:///%s/lsp_tweaks/game.tweaks", dir);

    start();
    server.manifest = manifest;
    open_uri(uri_game, game);
    const char *lenses = request_at(uri_game, "textDocument/codeLens", 0, 0, "");
    PURR_CHECK(has(lenses, "\"title\":\"game.tweaks: 0.25 * 1\""));
    PURR_CHECK(has(lenses, "lsp_tweaks/game.tweaks\",\"range\":{\"start\":{\"line\":1,\"character\":0},\"end\":{\"line\":1,\"character\":6}}"));
    PURR_CHECK(count(lenses, "game.tweaks:") == 1); // Rounds is as the code has it
    PURR_CHECK(has(request_at(uri_game, "textDocument/hover", 4, 44, ""), "Its .tweaks file sets it to `0.25 * 1` instead"));

    // Open, it's analysed with the game: no errors of its own
    open_uri(uri_tweaks, tweaks);
    bool said = false;
    for (int i = 0; i < sent_count; i++) said |= has(sent[i], uri_tweaks) && has(sent[i], "\"diagnostics\":[]");
    PURR_CHECK(said);
    const char *definition = request_at(uri_tweaks, "textDocument/definition", 1, 3, "");
    PURR_CHECK(has(definition, "lsp_tweaks/game.purr\",\"range\":{\"start\":{\"line\":0,\"character\":12}"));
    PURR_CHECK(has(request_at(uri_tweaks, "textDocument/hover", 1, 3, ""), "tweak float KickUp"));
    PURR_CHECK(has(request_at(uri_tweaks, "textDocument/formatting", 0, 0, "\"options\":{\"tabSize\":4}"), "\"result\":null"));
    // Where a line starts, the tweaks' names; after '=', values as code has them, other tweaks among them
    const char *names = request_at(uri_tweaks, "textDocument/completion", 2, 0, "");
    PURR_CHECK(has(names, "\"label\":\"Rounds\"") && has(names, "tweak int") && !has(names, "\"label\":\"system\""));
    PURR_CHECK(has(request_at(uri_tweaks, "textDocument/completion", 1, 9, ""), "\"label\":\"Rounds\""));

    // Renamed in code, renamed in its file too
    const char *renamed = request_at(uri_game, "textDocument/rename", 0, 13, "\"newName\":\"Recoil\"");
    PURR_CHECK(has(renamed, "lsp_tweaks/game.tweaks"));
    PURR_CHECK(has(renamed, "{\"range\":{\"start\":{\"line\":1,\"character\":0},\"end\":{\"line\":1,\"character\":6}},\"newText\":\"Recoil\"}"));

    // A wrong value is said as it's typed, at its place in the file
    open_uri(uri_tweaks, "// Recoil\nKickUp = true;\n");
    said = false;
    for (int i = 0; i < sent_count; i++) said |= has(sent[i], uri_tweaks) && has(sent[i], "is float, not bool");
    PURR_CHECK(said);

    remove_game_file("lsp_tweaks/game.purr");
    remove_game_file("lsp_tweaks/game.tweaks");
    remove_folder("lsp_tweaks");
    remove(manifest);
    clear_sent();
    lsp_free(&server);
}

// Generics in the editor: hover on a generic says its type parameters and what `where`
// says of them, and on an instantiation what they're bound to; definition goes to the generic; rename renames it
// where code writes an instantiation; the inside of a generic nothing calls is read too.
#define GENERICS_GAME \
    "scene Main { }\n" \
    "struct Pair<T> where T : comparable\n{\n    T first;\n    T second;\n    T Larger() { return first > second ? first : second; }\n" \
    "    Pair<U> With<U>(U a) { return Pair<U> { first = a, second = a }; }\n}\n" \
    "T Max<T>(T a, T b) { return a > b ? a : b; }\n" \
    "T Unused<T>(T a, int n) { int doubled = n * 2; return a; }\n" \
    "singleton S { Pair<int> p; int m; }\n" \
    "system Run(mut S s) { s.m = Max(s.p.Larger(), 3); var q = s.p.With(2.5); }\n"

PURR_TEST(lsp_generics)
{
    start();
    open_document(GENERICS_GAME);
    PURR_CHECK(!has(last_sent(), "\"severity\":1")); // No errors
    // A generic struct as declared, with its type parameter and its rule; at an instantiation, its types bound
    PURR_CHECK(has(hover_at(1, 8), "struct Pair<T> where T : comparable\\n{\\n    T first;"));
    PURR_CHECK(has(hover_at(1, 8), "Pair<U> With<U>(U a);"));
    PURR_CHECK(has(hover_at(10, 15), "struct Pair<int>\\n{\\n    int first;"));
    PURR_CHECK(has(hover_at(10, 15), "int Larger();"));
    // A generic function as declared, and at a call the instantiation it makes
    PURR_CHECK(has(hover_at(8, 3), "T Max<T>(T a, T b)"));
    PURR_CHECK(has(hover_at(11, 29), "int Max<int>(int a, int b)"));
    // A type parameter, where it's declared and where it's used: its generic, its rule and what it's bound to
    PURR_CHECK(has(hover_at(1, 12), "A type parameter of `Pair<T>`"));
    PURR_CHECK(has(hover_at(3, 5), "It must be comparable (< takes it)"));
    PURR_CHECK(has(hover_at(3, 5), "Instantiated with `int`, `float`.")); // Pair<float> is what With(2.5) makes
    // Inside a generic nothing calls, what doesn't depend on T: checked, so the editor knows it
    PURR_CHECK(has(hover_at(9, 32), "int doubled"));
    PURR_CHECK(has(hover_at(9, 9), "A type parameter of `Unused<T>`"));
    // Definition from an instantiation goes to the generic
    open_document(GENERICS_GAME);
    request_at("file:///test.purr", "textDocument/definition", 10, 15, "");
    PURR_CHECK(has(last_sent(), "\"range\":{\"start\":{\"line\":1,\"character\":7}"));
    // Renaming the struct renames it where instantiations are written, in its own code too
    const char *pair = rename_at(1, 8, "Duo");
    PURR_CHECK(has(pair, "{\"range\":{\"start\":{\"line\":1,\"character\":7},\"end\":{\"line\":1,\"character\":11}},\"newText\":\"Duo\"}"));
    PURR_CHECK(has(pair, "{\"range\":{\"start\":{\"line\":6,\"character\":4},\"end\":{\"line\":6,\"character\":8}},\"newText\":\"Duo\"}"));
    PURR_CHECK(has(pair, "{\"range\":{\"start\":{\"line\":6,\"character\":34},\"end\":{\"line\":6,\"character\":38}},\"newText\":\"Duo\"}"));
    PURR_CHECK(has(pair, "{\"range\":{\"start\":{\"line\":10,\"character\":14},\"end\":{\"line\":10,\"character\":18}},\"newText\":\"Duo\"}"));
    PURR_CHECK(count(pair, "\"newText\"") == 4); // Once each, whatever the instantiations: no edit overlaps another
    // ...a generic function where it's called; a type parameter where it's declared, in `where` and in the code
    const char *max = rename_at(8, 3, "Most");
    PURR_CHECK(has(max, "{\"range\":{\"start\":{\"line\":8,\"character\":2},\"end\":{\"line\":8,\"character\":5}},\"newText\":\"Most\"}"));
    PURR_CHECK(has(max, "{\"range\":{\"start\":{\"line\":11,\"character\":28},\"end\":{\"line\":11,\"character\":31}},\"newText\":\"Most\"}"));
    const char *t = rename_at(1, 12, "Item");
    PURR_CHECK(has(t, "{\"range\":{\"start\":{\"line\":1,\"character\":12},\"end\":{\"line\":1,\"character\":13}},\"newText\":\"Item\"}"));
    PURR_CHECK(has(t, "{\"range\":{\"start\":{\"line\":1,\"character\":21},\"end\":{\"line\":1,\"character\":22}},\"newText\":\"Item\"}"));
    PURR_CHECK(has(t, "{\"range\":{\"start\":{\"line\":3,\"character\":4},\"end\":{\"line\":3,\"character\":5}},\"newText\":\"Item\"}"));
    PURR_CHECK(has(t, "{\"range\":{\"start\":{\"line\":5,\"character\":4},\"end\":{\"line\":5,\"character\":5}},\"newText\":\"Item\"}"));
    PURR_CHECK(!has(t, "\"line\":8")); // Max's T is its own
    PURR_CHECK(count(t, "\"newText\"") == 5); // <T>, where, first, second, Larger's result
    // A field of the generic struct, through an instantiation's value
    const char *first = rename_at(3, 7, "low");
    PURR_CHECK(has(first, "{\"range\":{\"start\":{\"line\":3,\"character\":6},\"end\":{\"line\":3,\"character\":11}},\"newText\":\"low\"}"));
    PURR_CHECK(has(first, "{\"range\":{\"start\":{\"line\":5,\"character\":24},\"end\":{\"line\":5,\"character\":29}},\"newText\":\"low\"}"));
    // The outline has the generic struct once, as a struct, with its generic method, and none of its instantiations
    open_document(GENERICS_GAME);
    const char *outline = request("textDocument/documentSymbol");
    PURR_CHECK(has(outline, "\"name\":\"Pair\",\"detail\":\"struct\",\"kind\":23"));
    PURR_CHECK(has(outline, "\"name\":\"With\",\"detail\":\"Pair<U> With<U>(U a)\""));
    PURR_CHECK(!has(outline, "\"name\":\"Pair<int>\"") && !has(outline, "\"name\":\"Pair<float>\""));
    PURR_CHECK(count(outline, "\"name\":\"Pair\"") == 1);
    // Completion offers a generic struct with its type parameters to fill in, and no instantiation by itself
    open_document("scene Main { }\nstruct Pair<K, V> { K key; V value; }\nsingleton S { Pair<int, float> kept; P$ }\n");
    const char *types = request("textDocument/completion");
    PURR_CHECK(has(types, "\"label\":\"Pair\""));
    PURR_CHECK(has(types, "\"insertText\":\"Pair<${1:K}, ${2:V}>\""));
    PURR_CHECK(!has(types, "\"label\":\"Pair<int, float>\""));
    // ...and a generic function as a call, its types left to its arguments
    open_document("scene Main { }\nT Max<T>(T a, T b) { return a > b ? a : b; }\nsingleton S { int m; }\n"
                  "system Run(mut S s) { s.m = Ma$ }\n");
    const char *calls = request("textDocument/completion");
    PURR_CHECK(has(calls, "\"label\":\"Max\""));
    PURR_CHECK(has(calls, "T Max<T>(T a, T b)"));
    // The formatter keeps a generic's <> tight, where it's declared and where an instantiation is written
    static const char formatted[] =
        "scene Main { }\nstruct Pair<T> where T : comparable\n{\n    T first;\n    Pair<U> With<U>(U a) { return Pair<U> { }; }\n}\n"
        "T Max<T>(T a, T b) where T : comparable { return a > b ? a : b; }\nsingleton S { Pair<int> p; Map<int, Pair<float>> m; int n; }\n"
        "system Run(mut S s) { s.n = Max<int>(1, 2) + (s.n < 3 ? 1 : 0); }\n";
    PURR_CHECK(has(format_reply(formatted), "\"result\":[]"));
}

// A graph: read as the Purr it stands for, with its diagnostics on the line of the node
// they're about and that node's id, and the requests an editor of graphs makes, whose places are offsets into that Purr
PURR_TEST(lsp_graphs)
{
    static const char graph[] =
        "{\"purrgraph\": 1, \"nextId\": 30, \"decls\": [\n"
        "  {\"kind\": \"scene\", \"id\": 1, \"name\": \"Main\", \"members\": []},\n"
        "  {\"kind\": \"singleton\", \"id\": 2, \"name\": \"Score\", \"members\": [{\"kind\": \"field\", \"id\": 3, \"type\": \"int\", \"name\": \"points\"}]},\n"
        "  {\"kind\": \"system\", \"id\": 10, \"name\": \"Add\", \"params\": [{\"id\": 11, \"mode\": \"mut\", \"type\": \"Score\", \"name\": \"score\"}],\n"
        "   \"body\": {\"entry\": 12, \"nodes\": [\n"
        "    {\"id\": 12, \"k\": \"assign\", \"x\": 0, \"y\": 0, \"op\": \"+=\", \"target\": 13, \"value\": 15, \"next\": 18},\n"
        "    {\"id\": 13, \"k\": \"member\", \"x\": 0, \"y\": 0, \"object\": 14, \"member\": \"points\"},\n"
        "    {\"id\": 14, \"k\": \"name\", \"x\": 0, \"y\": 0, \"name\": \"score\"},\n"
        "    {\"id\": 15, \"k\": \"call\", \"x\": 0, \"y\": 0, \"name\": \"Bonus\", \"args\": [16]},\n"
        "    {\"id\": 16, \"k\": \"int\", \"x\": 0, \"y\": 0, \"text\": \"3\"},\n"
        "    {\"id\": 17, \"k\": \"name\", \"x\": 0, \"y\": 0, \"name\": \"score\"},\n"
        "    {\"id\": 18, \"k\": \"var\", \"x\": 0, \"y\": 0, \"name\": \"most\", \"value\": 19, \"next\": 25},\n"
        "    {\"id\": 19, \"k\": \"call\", \"x\": 0, \"y\": 0, \"name\": \"Math.Max\", \"args\": [20, 21]},\n"
        "    {\"id\": 20, \"k\": \"int\", \"x\": 0, \"y\": 0, \"text\": \"1\"},\n"
        "    {\"id\": 21, \"k\": \"int\", \"x\": 0, \"y\": 0, \"text\": \"2\"},\n"
        "    {\"id\": 22, \"k\": \"call\", \"x\": 0, \"y\": 0, \"name\": \"Scaled\", \"args\": [23, 24]},\n"
        "    {\"id\": 23, \"k\": \"int\", \"x\": 0, \"y\": 0, \"text\": \"1\"},\n"
        "    {\"id\": 24, \"k\": \"bool\", \"x\": 0, \"y\": 0, \"value\": true},\n"
        "    {\"id\": 25, \"k\": \"eval\", \"x\": 0, \"y\": 0, \"value\": 22}\n"
        "  ]}},\n"
        "  {\"kind\": \"function\", \"id\": 26, \"name\": \"Scaled\", \"returnType\": \"int\", \"params\": [\n"
        "    {\"id\": 27, \"type\": \"int\", \"name\": \"amount\"}, {\"id\": 28, \"type\": \"bool\", \"name\": \"twice\"}],\n"
        "   \"body\": {\"entry\": 29, \"nodes\": [\n"
        "    {\"id\": 29, \"k\": \"return\", \"x\": 0, \"y\": 0, \"value\": 30},\n"
        "    {\"id\": 30, \"k\": \"name\", \"x\": 0, \"y\": 0, \"name\": \"amount\"}\n"
        "  ]}}\n"
        "]}\n";
    static const char uri[] = "file:///lsp_graph.purrgraph";
    start();
    open_uri(uri, graph);
    // The unknown call's error is on node 15's line of the file (line 8, 0-based), with its id
    PURR_CHECK(sent_count >= 1 && has(sent[0], "Bonus") && has(sent[0], "\"data\":{\"node\":15}"));
    PURR_CHECK(has(sent[0], "\"range\":{\"start\":{\"line\":8,"));

    const char *text = request_at(uri, "purr/graphText", 0, 0, "");
    PURR_CHECK(has(text, "system Add(mut Score score)") && has(text, "score.points += Bonus(3);"));
    PURR_CHECK(has(text, "\"spans\":[") && has(text, ",15]"));
    const json *reply = json_parse(text, strlen(text));
    const char *written = json_str(json_path(reply, "result", "text", NULL));
    PURR_CHECK(written != NULL);
    const char *points = written ? strstr(written, "score.points") : NULL;
    PURR_CHECK(points != NULL);

    PURR_CHECK(has(request_at(uri, "purr/graphTypes", 0, 0, ""), "\"13\":\"int\""));
    // What a call's node calls with: a built-in's parameters by name with the types it took them as, the game's
    // with their types
    const char *calls = request_at(uri, "purr/graphCalls", 0, 0, "");
    PURR_CHECK(has(calls, "\"19\":{\"params\":[\"a\",\"b\"],\"types\":[\"int\",\"int\"],\"args\":[0,1]}"));
    PURR_CHECK(has(calls, "\"22\":{\"params\":[\"amount\",\"twice\"],\"types\":[\"int\",\"bool\"],\"args\":[0,1]}"));
    // What the game itself declares: its singleton and its function, and nothing of the engine's
    const char *names = request_at(uri, "purr/graphNames", 0, 0, "");
    PURR_CHECK(has(names, "\"Score\":\"singleton\"") && has(names, "\"Scaled\":\"function\"") && has(names, "\"packages\":{}"));
    PURR_CHECK(!has(names, "\"Random\"") && !has(names, "\"Add\""));
    // ...and the engine's settings, with their types: what a settings card offers, and each one's control
    PURR_CHECK(has(names, "\"tickRate\":{\"type\":\"int\",\"otherwise\":\"60\"") && has(names, "\"title\":{\"type\":\"string\""));
    PURR_CHECK(has(names, "\"startScene\":{\"type\":\"scene\"") && has(names, "\"hostMigration\":{\"type\":\"bool\""));

    if (points) {
        char extra[64];
        snprintf(extra, sizeof extra, "\"offset\":%d", (int)(points - written) + 6); // Just after `score.`
        const char *completion = request_at(uri, "purr/graphCompletion", 0, 0, extra);
        PURR_CHECK(offers(completion, "points"));
        PURR_CHECK(has(request_at(uri, "purr/graphHover", 0, 0, extra), "points"));
    }
    // What node 14's value has (score, a Score): its fields, found with the graph read again with a '.' after it
    PURR_CHECK(offers(request_at(uri, "purr/graphMembers", 0, 0, "\"node\":14"), "points"));
    // ...and of node 17, which nothing reads yet, as a value just placed on the canvas
    const char *unread = request_at(uri, "purr/graphMembers", 0, 0, "\"node\":17");
    PURR_CHECK(offers(unread, "points") && has(unread, "\"type\":\"Score\""));
    // ...and of a type by its name, for a pin nothing reads yet: the game's own, and the engine's
    const char *of_type = request_at(uri, "purr/graphMembers", 0, 0, "\"type\":\"Score\"");
    PURR_CHECK(offers(of_type, "points") && has(of_type, "\"type\":\"Score\""));
    PURR_CHECK(offers(request_at(uri, "purr/graphMembers", 0, 0, "\"type\":\"float3\""), "x"));
    // ...and what a name itself has: a namespace's functions
    PURR_CHECK(offers(request_at(uri, "purr/graphMembers", 0, 0, "\"name\":\"Math\""), "Max"));
    PURR_CHECK(!offers(request_at(uri, "purr/graphMembers", 0, 0, "\"type\":\"Score s) { } void F(\""), "points"));
    // Which operators take a value of a type: a vector by a number, a component only set, an int stepped, no type null
#define GRAPH_OPERATORS(of) request_at(uri, "purr/graphOperators", 0, 0, of)
    PURR_CHECK(has(GRAPH_OPERATORS("\"type\":\"float3\",\"other\":\"float\""), "\"assign\":[\"+=\",\"-=\",\"*=\",\"/=\",\"%=\"]"));
    PURR_CHECK(has(GRAPH_OPERATORS("\"type\":\"float3\",\"other\":\"float\""), "\"binary\":[\"+\",\"-\",\"*\",\"/\",\"%\"]"));
    PURR_CHECK(has(GRAPH_OPERATORS("\"type\":\"Score\",\"other\":\"float\""), "\"assign\":[],\"step\":[],\"binary\":[]"));
    PURR_CHECK(has(GRAPH_OPERATORS("\"type\":\"Score\""), "\"assign\":[\"=\"],\"step\":[]"));
    PURR_CHECK(has(GRAPH_OPERATORS("\"type\":\"int\""), "\"step\":[\"++\",\"--\"]"));
    PURR_CHECK(has(GRAPH_OPERATORS("\"type\":\"int\""), "\"<<=\"") && has(GRAPH_OPERATORS("\"type\":\"int\""), "\"~\""));
    // A quaternion multiplies a quaternion (Math.Mul) and turns a float3 (Math.Rotate), and nothing else
    PURR_CHECK(has(GRAPH_OPERATORS("\"type\":\"quaternion\""), "\"assign\":[\"=\",\"*=\"],\"step\":[],\"binary\":[\"*\"]"));
    PURR_CHECK(has(GRAPH_OPERATORS("\"type\":\"quaternion\",\"other\":\"float3\""), "\"assign\":[],\"step\":[],\"binary\":[\"*\"]"));
    PURR_CHECK(has(GRAPH_OPERATORS("\"type\":\"float3\",\"other\":\"quaternion\""), "\"binary\":[]"));
    PURR_CHECK(has(GRAPH_OPERATORS("\"type\":\"Nothing\""), "\"result\":null"));
    PURR_CHECK(has(GRAPH_OPERATORS("\"type\":\"int) { } void F(\""), "\"result\":null"));
#undef GRAPH_OPERATORS
    // ...and the graph as it is again after
    PURR_CHECK(has(request_at(uri, "purr/graphText", 0, 0, ""), "score.points += Bonus(3);"));
    // The file's JSON is no Purr to ask about by its places
    PURR_CHECK(has(request_at(uri, "textDocument/hover", 7, 40, ""), "\"result\":null"));

    // An input with no wire is said on its node with its key, and the rest is still read and checked around it:
    // the Purr is there, the unknown call is still said, and the hole itself is said once
    static const char holes[] =
        "{\"purrgraph\": 1, \"nextId\": 30, \"decls\": [\n"
        "  {\"kind\": \"scene\", \"id\": 1, \"name\": \"Main\", \"members\": []},\n"
        "  {\"kind\": \"singleton\", \"id\": 2, \"name\": \"Score\", \"members\": [{\"kind\": \"field\", \"id\": 3, \"type\": \"int\", \"name\": \"points\"}]},\n"
        "  {\"kind\": \"system\", \"id\": 10, \"name\": \"Add\", \"params\": [{\"id\": 11, \"mode\": \"mut\", \"type\": \"Score\", \"name\": \"score\"}],\n"
        "   \"body\": {\"entry\": 12, \"nodes\": [\n"
        "    {\"id\": 12, \"k\": \"assign\", \"x\": 0, \"y\": 0, \"op\": \"+=\", \"value\": 15, \"next\": 18},\n"
        "    {\"id\": 15, \"k\": \"call\", \"x\": 0, \"y\": 0, \"name\": \"Math.Max\", \"args\": [16, 0]},\n"
        "    {\"id\": 16, \"k\": \"int\", \"x\": 0, \"y\": 0, \"text\": \"3\"},\n"
        "    {\"id\": 18, \"k\": \"eval\", \"x\": 0, \"y\": 0, \"value\": 19},\n"
        "    {\"id\": 19, \"k\": \"call\", \"x\": 0, \"y\": 0, \"name\": \"Bonus\", \"args\": []},\n"
        "    {\"id\": 17, \"k\": \"name\", \"x\": 0, \"y\": 0, \"name\": \"score\"}\n"
        "  ]}}\n"
        "]}\n";
    static const char holes_uri[] = "file:///lsp_holes.purrgraph";
    clear_sent();
    open_uri(holes_uri, holes);
    const char *said = NULL;
    for (int i = 0; i < sent_count; i++) {
        if (has(sent[i], "lsp_holes") && has(sent[i], "publishDiagnostics")) said = sent[i];
    }
    PURR_CHECK(said && has(said, "This node's 'target' isn't connected") && has(said, "\"data\":{\"node\":12,\"port\":\"target\"}"));
    PURR_CHECK(said && has(said, "\"data\":{\"node\":15,\"port\":\"args\",\"index\":1}"));
    PURR_CHECK(said && has(said, "Bonus") && has(said, "\"data\":{\"node\":19}"));
    PURR_CHECK(said && !has(said, "_graphHole"));
    PURR_CHECK(has(request_at(holes_uri, "purr/graphText", 0, 0, ""), "system Add(mut Score score)"));
    PURR_CHECK(offers(request_at(holes_uri, "purr/graphMembers", 0, 0, "\"node\":17"), "points"));

    // The schema both editors read, and a layout: the statement at 0, a value that's worked out to its left, and
    // a simple one (a number) where its reader is, as it's shown in the reader's input
    clear_sent();
    handle("{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"purr/graphSchema\",\"params\":{}}");
    PURR_CHECK(has(last_sent(), "\"k\": \"switchExpr\"") && has(last_sent(), "\"declarations\""));
    clear_sent();
    handle("{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"purr/graphLayout\",\"params\":{\"graph\":{\"entry\":1,\"nodes\":["
           "{\"id\":1,\"k\":\"return\",\"value\":2},{\"id\":2,\"k\":\"call\",\"name\":\"Most\",\"args\":[3,4]},"
           "{\"id\":3,\"k\":\"int\",\"text\":\"3\"},{\"id\":4,\"k\":\"call\",\"name\":\"float2\",\"args\":[5,6]},"
           "{\"id\":5,\"k\":\"int\",\"text\":\"16\"},{\"id\":6,\"k\":\"unary\",\"op\":\"-\",\"value\":7},"
           "{\"id\":7,\"k\":\"int\",\"text\":\"14\"}]}}}");
    const json *layout = json_path(json_parse(last_sent(), strlen(last_sent())), "result", NULL);
    PURR_CHECK(layout && json_get(layout, "1") && json_get(layout, "2"));
    if (layout && json_get(layout, "1") && json_get(layout, "2")) {
        PURR_CHECK(json_int(json_get(layout, "2")->items[0], 0) < json_int(json_get(layout, "1")->items[0], 0));
        PURR_CHECK(json_get(layout, "3") && json_int(json_get(layout, "3")->items[0], -1) == json_int(json_get(layout, "2")->items[0], 0));
        // ...as a vector of numbers is, float2(16, -14), with its numbers
        for (int id = 4; id <= 7; id++) {
            char key[8];
            snprintf(key, sizeof key, "%d", id);
            PURR_CHECK(json_get(layout, key) && json_int(json_get(layout, key)->items[0], -1) == json_int(json_get(layout, "2")->items[0], 0));
        }
    }
    // A node is as big as the editor drew it, where it says (`sizes`), and the next statement's values go past
    // the code an if holds: Wide(), in the if's body, drawn 900 wide, and the return's Two() right of it
    clear_sent();
    handle("{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"purr/graphLayout\",\"params\":{\"graph\":{\"entry\":1,"
           "\"sizes\":{\"5\":[900,80]},\"nodes\":["
           "{\"id\":1,\"k\":\"if\",\"cond\":2,\"then\":3,\"next\":4},{\"id\":2,\"k\":\"call\",\"name\":\"Ready\"},"
           "{\"id\":3,\"k\":\"eval\",\"value\":5},{\"id\":5,\"k\":\"call\",\"name\":\"Wide\"},"
           "{\"id\":4,\"k\":\"return\",\"value\":6},{\"id\":6,\"k\":\"call\",\"name\":\"Two\"}]}}}");
    layout = json_path(json_parse(last_sent(), strlen(last_sent())), "result", NULL);
    PURR_CHECK(layout && json_get(layout, "5") && json_get(layout, "6"));
    if (layout && json_get(layout, "5") && json_get(layout, "6")) {
        PURR_CHECK(json_int(json_get(layout, "6")->items[0], 0) >= json_int(json_get(layout, "5")->items[0], 0) + 900);
    }
    clear_sent();
    lsp_free(&server);
}

// A plain loop over a query's rows, in a system that runs once a tick or in a function handed the query: its
// lens says what `purr schedule` says of it, at once or in order and why, and one that's in order goes to what
// keeps it so. A handler's loop and a per-entity system's have none.
PURR_TEST(lsp_row_loops_say_whether_their_rows_go_at_once)
{
    start();
    open_document("scene Main { }\n"
                  "event(EarlySpawned) Setup(with Main) { Spawn(Body { id = 1 }); }\n"
                  "component Body { float x; int id; }\n"
                  "event Seen { int id; }\n"
                  "event Sweep { }\n"
                  "singleton Totals { int count; }\n"
                  "system Shout(query (Body body) bodies)\n{\n"
                  "    foreach (var b in bodies)\n    {\n"
                  "        if (b.body.id % 2 == 0) continue;\n"
                  "        Send(Seen { id = b.body.id });\n    }\n}\n"
                  "system Tally(query (Body body) bodies, mut Totals totals)\n{\n"
                  "    foreach (var b in bodies)\n    {\n"
                  "        totals.count = totals.count * 31 + b.body.id;\n    }\n}\n" // (A total would go at once)
                  "event(Seen seen) Hear(mut Totals totals) { totals.count += seen.id; }\n"
                  "event(Sweep sweep) Sweeper(query (Body body) bodies)\n{\n"
                  "    foreach (var b in bodies) Send(Seen { id = b.body.id });\n}\n"
                  "system Each(Body body, query (Body other) others)\n{\n"
                  "    foreach (var o in others) if (o.other.id == body.id) Send(Sweep { });\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    if (!has(last_sent(), "\"diagnostics\":[]")) printf("    %s\n", last_sent());
    const char *lenses = request("textDocument/codeLens");
    PURR_CHECK(count(lenses, "\"title\":\"rows ") == 2);
    PURR_CHECK(has(lenses, "\"title\":\"rows at once from ") && has(lenses, " steps in a tick that's on the threads, "));
    PURR_CHECK(has(lenses, "\"title\":\"rows in order: reads 'totals.count', which earlier rows may have changed (line 19)\",\"command\":\"editor.action.goToLocations\""));
    PURR_CHECK(has(lenses, "\"range\":{\"start\":{\"line\":18,\"character\":")); // ...where 'totals.count' is read
    if (count(lenses, "\"title\":\"rows ") != 2) printf("    %s\n", lenses);
    // A function's loop over a query it's handed has one too: at once where a system that runs once a tick hands
    // it, with who else does; or in order for who hands it, or for what its steps do. A method's has none.
    open_document("scene Main { }\n"
                  "event(EarlySpawned) Setup(with Main) { Spawn(Body { id = 1 }); }\n"
                  "component Body { float x; int id; }\n"
                  "singleton Totals { int count; }\n"
                  "int Sum(query (Body body) rows)\n{\n"
                  "    mut var n = 0;\n"
                  "    foreach (var r in rows) n += r.body.id;\n"
                  "    return n;\n}\n"
                  "int Seen(query (Body body) rows)\n{\n"
                  "    mut var n = 0;\n"
                  "    foreach (var r in rows) n += 1;\n"
                  "    return n;\n}\n"
                  "void AddUp(query (Body body) rows, mut int total)\n{\n"
                  "    foreach (var r in rows)\n    {\n"
                  "        total += r.body.id;\n    }\n}\n"
                  "struct Scale\n{\n    int factor = 2;\n"
                  "    int Sum(query (Body body) rows)\n    {\n"
                  "        mut var n = 0;\n"
                  "        foreach (var r in rows) n += r.body.id * factor;\n"
                  "        return n;\n    }\n}\n"
                  "system Tally(query (Body body) bodies, mut Totals totals)\n{\n"
                  "    mut var sum = 0;\n"
                  "    AddUp(bodies, sum);\n"
                  "    totals.count += Sum(bodies) + sum + Scale {}.Sum(bodies);\n}\n"
                  "system Each(Body body, query (Body other) others, mut Totals totals)\n{\n"
                  "    totals.count += Sum(others) + Seen(others) + body.id;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    if (!has(last_sent(), "\"diagnostics\":[]")) printf("    %s\n", last_sent());
    lenses = request("textDocument/codeLens");
    PURR_CHECK(count(lenses, "\"title\":\"rows ") == 3);
    PURR_CHECK(has(lenses, "\"title\":\"rows at once from ")
               && has(lenses, "; in order where 'Each' passes it the query, a system that runs for each entity\""));
    PURR_CHECK(has(lenses, "\"title\":\"rows in order: is in a function that no system that runs once a tick passes its query "
                           "to ('Each' does, a system that runs for each entity) (line 14)\""));
    PURR_CHECK(has(lenses, "\"title\":\"rows in order: changes 'total', a parameter (change a local instead"));
    PURR_CHECK(has(lenses, "\"range\":{\"start\":{\"line\":20,\"character\":")); // ...where 'total' is changed
    if (count(lenses, "\"title\":\"rows ") != 3) printf("    %s\n", lenses);
    clear_sent();
    lsp_free(&server);
}

// Entity<T>: an entity's handle that says which component its entity is expected to have
PURR_TEST(lsp_entity_of)
{
    start();
#define OF_TYPES                                                                                                        \
    "component Enemy { int rank; }\ncomponent Health { int value; }\n"                                                 \
    "component Squad { Entity<Enemy> leader; Entity any; List<Entity<Enemy>> members; }\nscene Main { }\n"              \
    "event(EarlySpawned) Setup(with Main)\n{\n    Spawn(Enemy, Health, Squad);\n}\n"
    // Its errors, with how to say an Entity is one
    open_document(OF_TYPES "system Pick(mut Squad squad)\n{\n    squad.leader = squad.any;\n}\n");
    PURR_CHECK(has(last_sent(), "can't assign Entity to Entity<Enemy>"));
    PURR_CHECK(has(last_sent(), "'Entity<Enemy>(value)' converts it, without checking"));
    open_document(OF_TYPES "system Pick(mut Squad squad, World world)\n{\n    squad.leader = Entity<Enemy>(squad.any);\n"
                           "    if (world.Get<Health>(squad.leader).value > 0) squad.members.Add(squad.leader);\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    if (!has(last_sent(), "\"diagnostics\":[]")) printf("    %s\n", last_sent());
    // Hover says the type as it's written, of a field and of what a local takes from it
    open_document(OF_TYPES "system Pick(mut Squad squad)\n{\n    var first = squad.lea$der;\n}\n");
    const char *field = request("textDocument/hover");
    PURR_CHECK(has(field, "Entity<Enemy> leader"));
    if (!has(field, "Entity<Enemy> leader")) printf("    %s\n", field);
    open_document(OF_TYPES "system Pick(mut Squad squad)\n{\n    var first = squad.members[0];\n    var again = fir$st;\n}\n");
    const char *local = request("textDocument/hover");
    PURR_CHECK(has(local, "Entity<Enemy> first"));
    if (!has(local, "Entity<Enemy> first")) printf("    %s\n", local);
    // ...and of the word itself, what it means
    open_document("component Enemy { int rank; }\ncomponent Squad { Ent$ity<Enemy> leader; }\nscene Main { }\n");
    const char *word = request("textDocument/hover");
    PURR_CHECK(has(word, "a handle to an entity expected to have an `Enemy`"));
    if (!has(word, "a handle to an entity expected to have an `Enemy`")) printf("    %s\n", word);
    // An entity's methods after it, the component's definition from inside its <>, and the type among a field's types
    PURR_CHECK(offers(complete(OF_TYPES "system Pick(mut Squad squad)\n{\n    squad.leader.$\n}\n"), "Destroy"));
    const char *types = complete("component Enemy { int rank; }\ncomponent Squad { $ }\nscene Main { }\n");
    PURR_CHECK(offers(types, "Entity<T>") && has(types, "Entity<$1>"));
    if (!offers(types, "Entity<T>")) printf("    %s\n", types);
    open_document("component Enemy { int rank; }\ncomponent Squad { Entity<Ene$my> leader; }\nscene Main { }\n");
    const char *named = request("textDocument/hover");
    PURR_CHECK(has(named, "component Enemy"));
    if (!has(named, "component Enemy")) printf("    %s\n", named);
    // The formatter keeps its <> tight, as a List's
    static const char written[] = OF_TYPES "system Pick(mut Squad squad)\n{\n    squad.leader = Entity<Enemy>(squad.any);\n"
                                           "    Entity<Enemy> first = squad.members[0];\n}\n";
    const char *formatted = format_reply(written);
    PURR_CHECK(has(formatted, "\"result\":[]"));
    if (!has(formatted, "\"result\":[]")) printf("    %s\n", formatted);
#undef OF_TYPES
    clear_sent();
    lsp_free(&server);
}

// A prefab as a value: Prefab<Enemy> and Prefab
PURR_TEST(lsp_prefab_value)
{
    start();
#define VALUE_TYPES                                                                                                     \
    "component Enemy { int rank; }\ncomponent Loot { int coins; }\n"                                                    \
    "component Den { Prefab<Enemy> what = Wolf; Prefab any; Entity<Enemy> made; }\nscene Main { }\n"                    \
    "prefab Wolf { Enemy; }\nprefab Bear { Enemy { rank = 2 }; }\nprefab Chest { Loot; }\n"                              \
    "event(EarlySpawned) Setup(with Main)\n{\n    Spawn(Den);\n}\n"
    // Its errors: a prefab whose root has no Enemy, and any prefab where one of those is asked
    open_document(VALUE_TYPES "system Pick(mut Den den)\n{\n    den.what = Chest;\n}\n");
    PURR_CHECK(has(last_sent(), "prefab 'Chest' has no 'Enemy' at its root, so it can't be a Prefab<Enemy>"));
    if (!has(last_sent(), "prefab 'Chest' has no 'Enemy' at its root")) printf("    %s\n", last_sent());
    open_document(VALUE_TYPES "system Pick(mut Den den)\n{\n    den.what = den.any;\n}\n");
    PURR_CHECK(has(last_sent(), "can't assign Prefab to Prefab<Enemy>"));
    if (!has(last_sent(), "can't assign Prefab to Prefab<Enemy>")) printf("    %s\n", last_sent());
    // A name as a value, compared and in a switch, and the Spawn through one: nothing to say
    open_document(VALUE_TYPES "system Pick(mut Den den)\n{\n    if (den.what == Wolf) den.what = Bear;\n    den.any = Chest;\n"
                              "    switch (den.what) {\n    case Bear: den.made = Spawn(den.what, Enemy { rank = 3 }); break;\n"
                              "    default: den.what = default; break;\n    }\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    if (!has(last_sent(), "\"diagnostics\":[]")) printf("    %s\n", last_sent());
    // Hover says the type as it's written, of a field and of what a local takes from it
    open_document(VALUE_TYPES "system Pick(mut Den den)\n{\n    var first = den.wh$at;\n}\n");
    const char *field = request("textDocument/hover");
    PURR_CHECK(has(field, "Prefab<Enemy> what"));
    if (!has(field, "Prefab<Enemy> what")) printf("    %s\n", field);
    open_document(VALUE_TYPES "system Pick(mut Den den)\n{\n    var first = den.what;\n    var again = fir$st;\n}\n");
    const char *local = request("textDocument/hover");
    PURR_CHECK(has(local, "Prefab<Enemy> first"));
    if (!has(local, "Prefab<Enemy> first")) printf("    %s\n", local);
    // ...of the word itself, what it means, with its <> and alone
    open_document("component Enemy { int rank; }\ncomponent Den { Pre$fab<Enemy> what; }\nscene Main { }\nprefab Wolf { Enemy; }\n");
    const char *word = request("textDocument/hover");
    PURR_CHECK(has(word, "Prefab<Enemy>") && has(word, "a prefab whose root has an `Enemy`"));
    if (!has(word, "a prefab whose root has an `Enemy`")) printf("    %s\n", word);
    open_document("component Enemy { int rank; }\ncomponent Den { Pre$fab any; }\nscene Main { }\nprefab Wolf { Enemy; }\n");
    const char *alone = request("textDocument/hover");
    PURR_CHECK(has(alone, "One of the game's prefabs, or none.") && !has(alone, "enum Prefab"));
    if (!has(alone, "One of the game's prefabs, or none.") || has(alone, "enum Prefab")) printf("    %s\n", alone);
    // ...and of a prefab's name where it's the value: the prefab, whose declaration it goes to
    open_document(VALUE_TYPES "system Pick(mut Den den)\n{\n    den.what = Be$ar;\n}\n");
    const char *name = request("textDocument/hover");
    PURR_CHECK(has(name, "prefab Bear"));
    if (!has(name, "prefab Bear")) printf("    %s\n", name);
    const char *definition = request("textDocument/definition");
    PURR_CHECK(has(definition, "\"line\":5"));
    if (!has(definition, "\"line\":5")) printf("    %s\n", definition);
    // The component's definition from inside its <>, and the type among a field's types
    open_document("component Enemy { int rank; }\ncomponent Den { Prefab<Ene$my> what; }\nscene Main { }\nprefab Wolf { Enemy; }\n");
    const char *named = request("textDocument/hover");
    PURR_CHECK(has(named, "component Enemy"));
    if (!has(named, "component Enemy")) printf("    %s\n", named);
    const char *types = complete("component Enemy { int rank; }\ncomponent Den { $ }\nscene Main { }\nprefab Wolf { Enemy; }\n");
    PURR_CHECK(offers(types, "Prefab<T>") && has(types, "Prefab<$1>") && offers(types, "Prefab"));
    if (!offers(types, "Prefab<T>")) printf("    %s\n", types);
    // A game's own type called Prefab is the game's, and the built-in one isn't offered beside it
    const char *own = complete("struct Prefab { int id; }\ncomponent Den { $ }\nscene Main { }\n");
    PURR_CHECK(!offers(own, "Prefab<T>"));
    open_document("struct Prefab { int id; }\ncomponent Den { Prefab mine; }\nscene Main { }\nprefab Wolf { Den; }\n"
                  "event(EarlySpawned) Setup(with Main)\n{\n    Spawn(Wolf);\n}\n"
                  "system Use(mut Den den)\n{\n    den.mine.id = 2;\n    den.mine = Prefab { id = 3 };\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    if (!has(last_sent(), "\"diagnostics\":[]")) printf("    %s\n", last_sent());
    // The formatter keeps its <> tight, as a List's
    static const char written[] = VALUE_TYPES "system Pick(mut Den den)\n{\n    Prefab<Enemy> next = den.what;\n"
                                              "    List<Prefab<Enemy>> all = [Wolf, Bear];\n    den.made = Spawn(next);\n}\n";
    const char *formatted = format_reply(written);
    PURR_CHECK(has(formatted, "\"result\":[]"));
    if (!has(formatted, "\"result\":[]")) printf("    %s\n", formatted);
#undef VALUE_TYPES
    clear_sent();
    lsp_free(&server);
}

// A flags enum: a value that's any of its members together
PURR_TEST(lsp_flags)
{
    start();
#define FLAGS_TYPES                                                                                                     \
    "flags enum Sides { Left, Right, Top }\nenum Kind { One, Two }\n"                                                  \
    "singleton Board { Sides sides; Kind kind; bool wall; int flags; }\nscene Main { }\n"
    // Its errors: a number where its members go, with how to make it one, and a plain enum's members joined
    open_document(FLAGS_TYPES "system Test(mut Board board)\n{\n    board.wall = (board.sides & 1) != default;\n}\n");
    PURR_CHECK(has(last_sent(), "operator '&' can't be used with Sides and int"));
    PURR_CHECK(has(last_sent(), "convert the number first with 'Sides(n)'"));
    if (!has(last_sent(), "operator '&' can't be used with Sides and int")) printf("    %s\n", last_sent());
    open_document(FLAGS_TYPES "system Test(mut Board board)\n{\n    board.kind = Kind.One | Kind.Two;\n}\n");
    PURR_CHECK(has(last_sent(), "Declare it as 'flags enum Kind' to use"));
    if (!has(last_sent(), "Declare it as 'flags enum Kind'")) printf("    %s\n", last_sent());
    open_document(FLAGS_TYPES "system Test(mut Board board)\n{\n    board.wall = board.sides.Has(1);\n}\n");
    PURR_CHECK(has(last_sent(), "Has takes a Sides, not int"));
    if (!has(last_sent(), "Has takes a Sides, not int")) printf("    %s\n", last_sent());
    // The operators, the tests and the word as a name: nothing to say
    open_document(FLAGS_TYPES "system Test(mut Board board)\n{\n    board.sides |= Sides.Left | Sides.Top;\n"
                              "    board.sides = ~board.sides & Sides(board.flags) ^ Sides.Right;\n"
                              "    board.wall = board.sides.Has(Sides.Left | Sides.Right) || board.sides.HasAny(Sides.Top);\n"
                              "    var flags = int(board.sides);\n    board.flags = flags;\n"
                              "    if (board.sides == default) board.sides = .Top | .Left;\n"
                              "    board.wall = board.sides.HasAny(~.Top) && (board.sides & .Left) != default;\n}\n");
    PURR_CHECK(has(last_sent(), "\"diagnostics\":[]"));
    if (!has(last_sent(), "\"diagnostics\":[]")) printf("    %s\n", last_sent());
    // Hover says the type as it's declared, with its word
    open_document(FLAGS_TYPES "system Test(mut Board board)\n{\n    board.sides = Si$des.Left;\n}\n");
    const char *named = request("textDocument/hover");
    PURR_CHECK(has(named, "flags enum Sides"));
    if (!has(named, "flags enum Sides")) printf("    %s\n", named);
    open_document(FLAGS_TYPES "system Test(mut Board board)\n{\n    board.kind = Ki$nd.One;\n}\n");
    const char *plain = request("textDocument/hover");
    PURR_CHECK(has(plain, "enum Kind") && !has(plain, "flags enum Kind"));
    // ...and of each test, what it asks, though the checker made it the operators it means
    open_document(FLAGS_TYPES "system Test(mut Board board)\n{\n    board.wall = board.sides.H$as(Sides.Left);\n}\n");
    const char *all = request("textDocument/hover");
    PURR_CHECK(has(all, "Sides.Has(Sides members) -> bool") && has(all, "all of these members"));
    if (!has(all, "Sides.Has(Sides members) -> bool")) printf("    %s\n", all);
    open_document(FLAGS_TYPES "system Test(mut Board board)\n{\n    board.wall = board.sides.Has$Any(Sides.Left);\n}\n");
    const char *any = request("textDocument/hover");
    PURR_CHECK(has(any, "Sides.HasAny(Sides members) -> bool"));
    if (!has(any, "Sides.HasAny(Sides members) -> bool")) printf("    %s\n", any);
    // ...and the value the test is of, and what it's given, are what they were written as
    open_document(FLAGS_TYPES "system Test(mut Board board)\n{\n    board.wall = board.si$des.Has(Sides.Left);\n}\n");
    const char *object = request("textDocument/hover");
    PURR_CHECK(has(object, "Sides sides"));
    if (!has(object, "Sides sides")) printf("    %s\n", object);
    open_document(FLAGS_TYPES "system Test(mut Board board)\n{\n    board.wall = board.sides.Has(Sides.Le$ft);\n}\n");
    const char *member = request("textDocument/hover");
    PURR_CHECK(has(member, "Left"));
    if (!has(member, "Left")) printf("    %s\n", member);
    // ...and is coloured as it was written: the value, a method three letters long, the enum and its member, with
    // nothing for the `default` the checker compares it with
    open_document("flags enum Sides { Left, Right }\nconst Sides ONE = Sides.Left;\nconst bool HAS = ONE.Has(Sides.Left);\n");
    const char *tokens = request("textDocument/semanticTokens/full");
    PURR_CHECK(has(tokens, ",0,6,3,8,6,0,4,3,10,8,0,4,5,13,0,0,6,4,8,2]"));
    if (!has(tokens, ",0,6,3,8,6,0,4,3,10,8,0,4,5,13,0,0,6,4,8,2]")) printf("    %s\n", tokens);
    // After a value's dot, its tests; after a plain enum's, neither
    const char *tests = complete(FLAGS_TYPES "system Test(mut Board board)\n{\n    board.sides.$\n}\n");
    PURR_CHECK(offers(tests, "Has") && offers(tests, "HasAny") && has(tests, "HasAny(Sides members) -> bool"));
    if (!offers(tests, "HasAny")) printf("    %s\n", tests);
    PURR_CHECK(!offers(complete(FLAGS_TYPES "system Test(mut Board board)\n{\n    board.kind.$\n}\n"), "HasAny"));
    // Where a declaration starts, the declaration; among types, the enum as what it is
    const char *declarations = complete(FLAGS_TYPES "$\n");
    PURR_CHECK(offers(declarations, "flags enum") && has(declarations, "flags enum ${1:Name}"));
    if (!offers(declarations, "flags enum")) printf("    %s\n", declarations);
    const char *types = complete(FLAGS_TYPES "component Wall { $ }\n");
    PURR_CHECK(offers(types, "Sides") && has(types, "\"detail\":\"flags enum\"") && has(types, "`|` joins members"));
    if (!has(types, "\"detail\":\"flags enum\"")) printf("    %s\n", types);
    // The formatter leaves it as it's written
    static const char written[] = FLAGS_TYPES "flags enum Mask : byte\n{\n    None = 0,\n    A,\n    B,\n    Both = Mask.A | Mask.B,\n}\n"
                                              "system Test(mut Board board)\n{\n    board.sides = ~board.sides | Sides.Left;\n"
                                              "    board.wall = board.sides.Has(Sides.Left);\n}\n";
    const char *formatted = format_reply(written);
    PURR_CHECK(has(formatted, "\"result\":[]"));
    if (!has(formatted, "\"result\":[]")) printf("    %s\n", formatted);
#undef FLAGS_TYPES
    clear_sent();
    lsp_free(&server);
}

PURR_TEST(lsp_prediction_filters)
{
    start();
#define FILTER_TYPES "component Enemy { PlayerID target; }\nscene Main { }\n"
    const char *said = complete(FILTER_TYPES "$\n");
    PURR_CHECK(offers(said, "predict") && has(said, "predict ${1:Name}($2, PlayerID player)"));
    PURR_CHECK(offers(complete(FILTER_TYPES "predict Chases($)\n{\n    return true;\n}\n"), "Enemy"));
    PURR_CHECK(offers(complete(FILTER_TYPES "predict Chases(Enemy enemy, PlayerID player)\n{\n    return enemy.$\n}\n"), "target"));
    open_document(FILTER_TYPES "predict Cha$ses(Enemy enemy, PlayerID player)\n{\n    return enemy.target == player;\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "predict Chases(Enemy enemy, PlayerID player)"));
    PURR_CHECK(has(last_sent(), "Whether a player's machine predicts an entity"));
    open_document(FILTER_TYPES "predict Chases(Enemy enemy, PlayerID player)\n{\n    return enemy.target == play$er;\n}\n");
    PURR_CHECK(has(request("textDocument/hover"), "The player whose machine asks"));
    const char *formatted = format_reply(FILTER_TYPES "predict Chases(Enemy enemy,PlayerID player,without Main){\n  return enemy.target==player;\n}\n");
    PURR_CHECK(has(formatted, "predict Chases(Enemy enemy, PlayerID player, without Main)\\n{") && has(formatted, "\"    return enemy.target == player;\""));
#undef FILTER_TYPES
    clear_sent();
    lsp_free(&server);
}
