#include "csharp_api.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "builtins.h"
#include "csharp_data.h"
#include "folders.h"
#include "lexer.h"
#include "shared_api.h"
#include "types.h"
#include "say.h"

// ---------------------------------------------------------------------------
// What's written: types, each with its members, in the order they're first named

typedef struct cs_type {
    const char *name;  // As C# names it: "Math", "Grid2<T>", "StringExtensions"
    const char *head;  // "public static class Math"; a delegate's whole declaration, which ends in ';', or an
                       // interface's with nothing in it, which ends in '}'
    const char *attrs; // "[Local]", or NULL
    const char *doc;
    bool statics;      // A static class: every member is static
    bool is_event;     // A built-in event: declared inside `public static partial class Events`
    sb body;
    VEC(const char *) keys; // Each method's signature as C# tells overloads apart, so a second one is left out
    bool documented;        // The last member has a doc
} cs_type;

#define CS_TYPES 256
static cs_type cs_types[CS_TYPES];
static int cs_type_count;
static sb not_declared; // Comment lines: what of Purr's isn't declared, and why
static bool for_godot;  // Godot's file (csharp_api_godot): its types for Unity's, and only what it has no other name for

static char *godot_type(char *cs);
static char *malloc_copy(const char *s);

static cs_type *find_type(const char *name)
{
    for (int i = 0; i < cs_type_count; i++) {
        if (strcmp(cs_types[i].name, name) == 0) return &cs_types[i];
    }
    return NULL;
}

static cs_type *declare(const char *name, const char *head, const char *doc)
{
    cs_type *t = find_type(name);
    if (t) return t;
    if (cs_type_count == CS_TYPES) {
        say_fatal("too many C# types (raise CS_TYPES in csharp_api.c)");
    }
    t = &cs_types[cs_type_count++];
    t->name = name;
    t->head = head;
    t->doc = doc;
    t->statics = strstr(head, " static class ") != NULL;
    return t;
}

static const char *joined(const char *a, const char *b)
{
    sb out = {0};
    sb_printf(&out, "%s%s", a, b);
    return out.data;
}

static void note(const char *fmt, ...)
{
    char line[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(line, sizeof line, fmt, args);
    va_end(args);
    sb said = {0};
    sb_printf(&said, "    // %s\n", line);
    if (not_declared.data && strstr(not_declared.data, said.data)) return; // Once, for all its versions
    sb_put(&not_declared, said.data);
}

static bool starts_with(const str s, const char *prefix)
{
    const size_t n = strlen(prefix);
    return (size_t)s.len >= n && memcmp(s.ptr, prefix, n) == 0;
}

// ---------------------------------------------------------------------------
// Docs: `code` becomes <c>code</c>, wrapped at 120 columns

static void put_doc(sb *out, const char *indent, const char *doc)
{
    if (!doc || !*doc) return;
    size_t ticks = 0;
    for (const char *p = doc; *p; p++) ticks += *p == '`';
    sb text = {0};
    bool code = false;
    for (const char *p = doc; *p; p++) {
        if (*p == '`' && ticks % 2 == 0) {
            sb_put(&text, code ? "</c>" : "<c>");
            code = !code;
        } else if (*p == '&') sb_put(&text, "&amp;");
        else if (*p == '<') sb_put(&text, "&lt;");
        else if (*p == '>') sb_put(&text, "&gt;");
        else if (*p == '\n') sb_put(&text, " ");
        else sb_putn(&text, p, 1);
    }
    const size_t width = 120 - strlen(indent) - 4;
    sb_printf(out, "%s/// <summary>\n", indent);
    const char *p = text.data;
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        size_t n = strlen(p);
        if (n > width) {
            size_t cut = width;
            while (cut > 0 && p[cut] != ' ') cut--;
            if (cut == 0) { // One word longer than a line
                cut = width;
                while (p[cut] && p[cut] != ' ') cut++;
            }
            n = cut;
        }
        sb_printf(out, "%s/// %.*s\n", indent, (int)n, p);
        p += n;
    }
    sb_printf(out, "%s/// </summary>\n", indent);
}

// ---------------------------------------------------------------------------
// Types: Purr's as C# names them

// Purr's types that are Unity.Mathematics' too, by the same names
static const char *const math_types[] = {
    "float2", "float3", "float4", "int2", "int3", "int4", "bool2", "bool3", "bool4", "double2", "double3", "double4",
    "quaternion", "float2x2", "float3x3", "float4x4", "double2x2", "double3x3", "double4x4",
};

static bool is_math_type(const char *t, const size_t n)
{
    for (size_t i = 0; i < sizeof math_types / sizeof math_types[0]; i++) {
        if (strlen(math_types[i]) == n && memcmp(math_types[i], t, n) == 0) return true;
    }
    return false;
}

static bool is_word(const char *t, const size_t n, const char *word)
{
    return strlen(word) == n && memcmp(t, word, n) == 0;
}

static void put_cs_type(sb *out, const char *t, size_t n)
{
    while (n && t[0] == ' ') {
        t++;
        n--;
    }
    while (n && t[n - 1] == ' ') n--;
    if (n && t[n - 1] == '?') { // T?: C#'s own
        put_cs_type(out, t, n - 1);
        sb_put(out, "?");
        return;
    }
    if (n && t[n - 1] == ']') { // float[512]: an array, its length a Purr matter
        size_t open = n - 1;
        while (open && t[open] != '[') open--;
        put_cs_type(out, t, open);
        sb_put(out, "[]");
        return;
    }
    const char *lt = memchr(t, '<', n);
    if (lt && t[n - 1] == '>') {
        const size_t base = (size_t)(lt - t);
        static const char *const containers[][2] = {
            {"List", "global::System.Collections.Generic.List"}, {"Map", "global::System.Collections.Generic.Dictionary"},
            {"Set", "global::System.Collections.Generic.HashSet"}, {"Func", "global::System.Func"},
            {"Task", "PurrTask"}, {"LocalTask", "PurrTask"},
        };
        bool mapped = false;
        for (size_t i = 0; i < sizeof containers / sizeof containers[0] && !mapped; i++) {
            if (is_word(t, base, containers[i][0])) {
                sb_put(out, containers[i][1]);
                mapped = true;
            }
        }
        if (!mapped) sb_putn(out, t, base);
        sb_put(out, "<");
        int depth = 0;
        size_t start = base + 1;
        for (size_t i = base + 1; i < n - 1; i++) {
            if (t[i] == '<') depth++;
            else if (t[i] == '>') depth--;
            else if (t[i] == ',' && depth == 0) {
                put_cs_type(out, t + start, i - start);
                sb_put(out, ", ");
                start = i + 1;
            }
        }
        put_cs_type(out, t + start, n - 1 - start);
        sb_put(out, ">");
        return;
    }
    if (is_word(t, n, "nothing")) sb_put(out, "void");
    else if (is_math_type(t, n)) sb_printf(out, "global::Unity.Mathematics.%.*s", (int)n, t);
    else if (is_word(t, n, "Color") || is_word(t, n, "Rect")) sb_printf(out, "global::UnityEngine.%.*s", (int)n, t);
    else if (n > 12 && memcmp(t, "UnityEngine.", 12) == 0) sb_printf(out, "global::%.*s", (int)n, t);
    else if (is_word(t, n, "Action")) sb_put(out, "global::System.Action");
    else sb_putn(out, t, n);
}

static const char *cs_type_of(const char *purr)
{
    sb out = {0};
    put_cs_type(&out, purr, strlen(purr));
    return out.data ? out.data : "";
}

static const char *cs_name(const char *name)
{
    static const char *const keywords[] = {
        "abstract", "as", "base", "bool", "break", "byte", "case", "catch", "char", "checked", "class", "const",
        "continue", "decimal", "default", "delegate", "do", "double", "else", "enum", "event", "explicit", "extern",
        "false", "finally", "fixed", "float", "for", "foreach", "goto", "if", "implicit", "in", "int", "interface",
        "internal", "is", "lock", "long", "namespace", "new", "null", "object", "operator", "out", "override", "params",
        "private", "protected", "public", "readonly", "ref", "return", "sbyte", "sealed", "short", "sizeof",
        "stackalloc", "static", "string", "struct", "switch", "this", "throw", "true", "try", "typeof", "uint", "ulong",
        "unchecked", "unsafe", "ushort", "using", "virtual", "void", "volatile", "while",
    };
    for (size_t i = 0; i < sizeof keywords / sizeof keywords[0]; i++) {
        if (strcmp(keywords[i], name) == 0) return joined("@", name);
    }
    return name;
}

// ---------------------------------------------------------------------------
// Members

typedef struct cs_param {
    const char *type;  // C#'s
    const char *name;
    const char *mode;  // "", "ref ", "out " or "this "
    const char *value; // Its default as C# writes it, or NULL
} cs_param;

// A declaration's body. The lowering reads the declaration and writes Purr, so nothing lowered runs a body; plain C#
// that calls one (a MonoBehaviour's own method, a button's handler: code Unity runs as it was compiled) gets an
// exception that says the member is the simulation's and where the call may be made, never a `throw null`
// (Runtime/Api/PurrNet.Cheetah.PlainCSharp.cs).
// Session's requests are the exception: their rows below ask the running game, as the same call asks in a view.
#define PLAIN_BODY "throw PlainCSharp.Simulated(\"%s.%s\")"

// The name of the member a line of C# declares: the word before its parameters, or before `=>` for a property;
// "operator" for a conversion or an operator
static const char *declared_by(const char *code)
{
    const char *end = code + strcspn(code, "({");
    const char *arrow = strstr(code, "=>");
    if (arrow && arrow < end) end = arrow;
    const char *op = strstr(code, " operator ");
    if (op && op < end) return "operator";
    while (end > code && end[-1] == ' ') end--;
    if (end > code && end[-1] == ']') return "this[]"; // An indexer
    if (end > code && end[-1] == '>') { // A method's own generic parameters
        int depth = 0;
        do {
            end--;
            depth += *end == '>' ? 1 : *end == '<' ? -1 : 0;
        } while (end > code && depth);
    }
    const char *start = end;
    while (start > code && (isalnum((unsigned char)start[-1]) || start[-1] == '_')) start--;
    sb name = {0};
    sb_putn(&name, start, (size_t)(end - start));
    return name.data ? name.data : "";
}

// A row of C# written here with `throw null` for its body: the same with the body that says whose member it is
static const char *with_plain_bodies(const char *owner, const char *code)
{
    static const char stub[] = "throw null";
    if (!strstr(code, stub)) return code;
    const char *member = declared_by(code);
    sb out = {0};
    for (const char *p = code; *p;) {
        const char *at = strstr(p, stub);
        if (!at) {
            sb_put(&out, p);
            break;
        }
        sb_putn(&out, p, (size_t)(at - p));
        sb_printf(&out, PLAIN_BODY, owner, member);
        p = at + sizeof stub - 1;
    }
    return out.data;
}

// A blank line before a member with a doc, and after one: members without, like a keyboard's keys, go together
static void separate(cs_type *t, const char *doc)
{
    const bool documented = doc && *doc;
    if (t->body.len && (documented || t->documented)) sb_put(&t->body, "\n");
    t->documented = documented;
}

// The members of Math the Godot addon has by hand (PurrNet.Cheetah.Godot.cs), which compute in plain C# too: by their
// name and Purr's types
static const char *const godot_has[] = {
    "PI", "Sin(float)", "Cos(float)", "Tan(float)", "Asin(float)", "Acos(float)", "Atan(float)", "Atan2(float, float)", "Sqrt(float)",
    "Pow(float, float)", "Exp(float)", "Log(float)", "Abs(float)", "Abs(int)", "Sign(float)", "Floor(float)", "Ceil(float)",
    "Round(float)", "Min(float, float)", "Min(int, int)", "Max(float, float)", "Max(int, int)", "Clamp(float, float, float)",
    "Clamp(int, int, int)", "Lerp(float, float, float)", "Length(float2)", "Length(float3)", "LengthSq(float2)", "LengthSq(float3)",
    "Normalize(float2)", "Normalize(float3)", "Normalize(quaternion)", "Dot(float2, float2)", "Dot(float3, float3)",
    "Cross(float3, float3)", "Perlin(float2, int)", "AsInt(float)",
    // Purr's forward is +z, and Godot's is -z: `rotation * Vector3.Forward`
    "Forward(quaternion)",
};

static bool godot_has_it(const char *name, const cs_param *params, const int count)
{
    sb key = {0};
    sb_put(&key, name);
    for (int i = 0; i < count; i++) {
        const char *last = strrchr(params[i].type, '.');
        sb_printf(&key, "%s%s%s", i ? ", " : "(", last ? last + 1 : params[i].type, i == count - 1 ? ")" : "");
    }
    for (size_t i = 0; i < sizeof godot_has / sizeof godot_has[0]; i++) {
        if (strcmp(godot_has[i], key.data) == 0) return true;
    }
    return false;
}

// A member's line in the engine's types; NULL where Godot has none of one it names (double2, int4, float2x2), or only
// one simulated code can't keep whole (a Transform3D), and the member is left out
static const char *of_engine(const char *line)
{
    if (!for_godot) return line;
    return strstr(line, "float4x4") ? NULL : godot_type(malloc_copy(line));
}

// A method, unless one C# can't tell from it is there: overloads differ by their parameters' types, and `ref` and
// `out` count as one.
static void add_method(cs_type *t, const char *doc, const bool is_static, const char *result, const char *name,
                       const char *generics, const char *constraints, const cs_param *params, const int count)
{
    sb key = {0};
    sb_printf(&key, "%s%s(", name, generics);
    for (int i = 0; i < count; i++) {
        const bool by_ref = strcmp(params[i].mode, "ref ") == 0 || strcmp(params[i].mode, "out ") == 0;
        sb_printf(&key, "%s%s%s", i ? ", " : "", by_ref ? "ref " : "", params[i].type);
    }
    sb_put(&key, ")");
    for (int i = 0; i < t->keys.count; i++) {
        if (strcmp(t->keys.items[i], key.data) == 0) {
            note("%s.%s: another version is the same in C#", t->name, key.data);
            return;
        }
    }
    if (for_godot && strcmp(t->name, "Math") == 0 && godot_has_it(name, params, count)) return;
    sb line = {0};
    sb_printf(&line, "        public %s%s %s%s(", is_static || t->statics ? "static " : "", result, cs_name(name), generics);
    for (int i = 0; i < count; i++) {
        sb_printf(&line, "%s%s%s %s", i ? ", " : "", params[i].mode, params[i].type, cs_name(params[i].name));
        if (params[i].value) sb_printf(&line, " = %s", params[i].value);
    }
    sb_printf(&line, ")%s => " PLAIN_BODY ";\n", constraints, t->name, name);
    const char *declared = of_engine(line.data);
    if (!declared) return;
    vec_push(t->keys, key.data);
    separate(t, doc);
    put_doc(&t->body, "        ", doc);
    sb_put(&t->body, declared);
}

static void add_field(cs_type *t, const char *doc, const char *type, const char *name)
{
    separate(t, doc);
    put_doc(&t->body, "        ", doc);
    sb_printf(&t->body, "        public %s %s;\n", type, cs_name(name));
}

static void add_static_value(cs_type *t, const char *doc, const char *type, const char *name)
{
    if (for_godot && strcmp(t->name, "Math") == 0 && godot_has_it(name, NULL, 0)) return;
    separate(t, doc);
    put_doc(&t->body, "        ", doc);
    sb_printf(&t->body, "        public static readonly %s %s;\n", type, cs_name(name));
}

// C# as it's written, a line at a time, indented as a member
static void add_code(cs_type *t, const char *doc, const char *code)
{
    code = of_engine(code);
    if (!code) return;
    separate(t, doc);
    put_doc(&t->body, "        ", doc);
    for (const char *p = code; *p;) {
        const char *end = strchr(p, '\n');
        const size_t n = end ? (size_t)(end - p) : strlen(p);
        sb_printf(&t->body, "        %.*s\n", (int)n, p);
        p = end ? end + 1 : p + n;
    }
}

// ---------------------------------------------------------------------------
// Docs for what purrc makes with none: the checker's declarations, the types, the owners

static const struct {
    const char *name; // "Time", or a member's "Time.dt"
    const char *doc;
} docs[] = {
    {"SettingsAttribute", "The game's settings: `[assembly: Settings(title = \"Asteroids\", maxPlayers = 8)]`."},
    {"Time", "The match's clock, the same on every machine."},
    {"Time.dt", "The length of a tick in seconds."},
    {"Time.tick", "The current tick, counting from 0."},
    {"Time.t", "Seconds since the match started. Views see it move smoothly between ticks. To compare exact times, "
               "use `tick`."},
    {"Time.tickRate", "Ticks per second."},
    {"Time.maxRewind", "The `maxRewind` setting: how many seconds back physics queries can look."},
    {"Time.seed", "The match's random seed, from 0 to 2147483647. It is different in each match and the same for "
                  "every player."},
    {"ViewTime", "The moment a player's screen shows, between two ticks."},
    {"ViewTime.tick", "The later of the two ticks."},
    {"ViewTime.alpha", "How far the screen is from the tick before to `tick`, from 0 to 1."},
    {"ViewTime.valid", "Whether the moment is known."},
    {"Random", "A random number generator. Keep it in a field or a local. It gives the same numbers on every machine."},
    {"Random.state", "The generator's state. Copy it to save your place and set it to return there. 0 means it has no "
                     "seed yet."},
    {"Owner", "The player who owns an entity. Add `[With<Owner>]` to a system to run it only for owned "
              "entities."},
    {"Owner.player", "The player who owns the entity."},
    {"Transform", "An entity's position, rotation and scale relative to its parent, or to the world if it has none."},
    {"Transform.localPosition", "Where it is, relative to its parent."},
    {"Transform.localRotation", "Its rotation, relative to its parent."},
    {"Transform.localScale", "Its size, relative to its parent."},
    {"Transform.position", "Where it is in the world."},
    {"Audience", "A set of players who can receive state: `All`, `None`, `Only(player)` or `From(players)`."},
    {"VisibilityGroup", "An audience that several entities share. `Visibility.Set(group, audience)` changes it for "
                        "all of them."},
    {"Visibility", "Controls which players can see an entity. A scene root's group limits every entity in that scene."},
    {"Visibility.group", "The group of players who can see the entity."},
    {"Prediction", "How clients keep up with the match: the `prediction` setting."},
    {"Prediction.Rollback", "Little or no input delay: clients guess other players' inputs, and run ticks again when "
                            "a guess was wrong."},
    {"Prediction.Delay", "Never guesses, but delays input until it can reach the server in time."},
    {"Prediction.Owned", "Predicts only what this machine's player owns. Everything else shows the host's confirmed "
                         "ticks."},
    {"LateJoiners", "How a player who joins a Consensus match under way gets its state: the `lateJoiners` setting."},
    {"LateJoiners.Checked", "Their machine plays every tick since the start itself, so a cheater can't give them a "
                            "false match. If that would take longer than `lateJoinLimit`, they take a player's copy."},
    {"LateJoiners.AlwaysChecked", "Their machine plays every tick itself, however long it takes."},
    {"LateJoiners.NeverChecked", "They take a player's copy right away, for the fastest joins."},
    {"IOError", "Why a file, storage or web call failed."},
    {"IOError.None", "Nothing failed."},
    {"IOError.NotFound", "There is nothing there."},
    {"IOError.AlreadyExists", "Something is already there."},
    {"IOError.AccessDenied", "The system doesn't allow it."},
    {"IOError.InvalidPath", "The path, key or URL isn't valid."},
    {"IOError.NotDirectory", "It isn't a folder."},
    {"IOError.DirectoryNotEmpty", "The folder isn't empty."},
    {"IOError.OutOfSpace", "There is no room left."},
    {"IOError.StorageUnavailable", "This machine gives the game nowhere to store files."},
    {"IOError.InvalidData", "The data is damaged, or not of the kind asked for."},
    {"IOError.Failed", "It failed for another reason."},
    {"IOError.TimedOut", "The response didn't arrive within the request's time limit."},
    {"Vertex", "A corner of a 2D mesh."},
    {"Vertex.position", "Where it is."},
    {"Vertex.uv", "Its place in the texture."},
    {"Vertex.color", "Its color."},
    {"Vertex3", "A corner of a 3D mesh."},
    {"Vertex3.position", "Where it is."},
    {"Vertex3.uv", "Its place in the texture."},
    {"Vertex3.color", "Its color."},
    {"WorkerPriority", "The order in which waiting worker calls get a free thread."},
    {"WorkerPriority.Normal", "In the order the calls came."},
    {"WorkerPriority.Urgent", "Before the others."},
    {"WorkerPriority.Background", "Once nothing more urgent waits."},
    {"SessionState", "Where this machine is in joining a match."},
    {"SessionState.Offline", "In no match."},
    {"SessionState.Connecting", "Joining a match."},
    {"SessionState.Connected", "In a match."},
    {"DisconnectReason", "Why this machine left a match."},
    {"DisconnectReason.Left", "This machine left."},
    {"DisconnectReason.TimedOut", "The host stopped answering, or never did."},
    {"DisconnectReason.WrongBuild", "The host runs another build of the game. The message says what differs."},
    {"DisconnectReason.ServerLeft", "The host's machine left, which ended the match."},
    {"DisconnectReason.Failed", "The match couldn't start or be found, like when the port is in use or the room code "
                                "is wrong."},
    {"DisconnectReason.Ended", "The match ended."},
    {"DisconnectReason.Kicked", "The host kicked this player."},
    {"DisconnectReason.Banned", "The host banned this player until the match ends."},
    {"DisconnectReason.Full", "The match is full."},
    {"DisconnectReason.Closed", "The host closed the match to new players."},
    {"DisconnectReason.Denied", "The game's MatchAuthenticator refused this player."},
    {"Session", "This machine's connection to a match. Read it in views and local handlers, and call `Open`, `Join`, "
                "`Kick` and the others there."},
    {"Session.state", "Whether this machine is offline, joining or in a match."},
    {"Session.player", "This machine's player."},
    {"Session.ping", "The round trip time to the machine that runs the match, in milliseconds."},
    {"Session.server", "Whether this machine runs the match."},
    {"Session.open", "Whether others can join the match this machine runs."},
    {"Connected", "This machine joined a match. Local event."},
    {"Disconnected", "This machine left a match or was removed from it. Local event."},
    {"Disconnected.reason", "Why it left."},
    {"EarlySpawned", "Sent to each entity when it is spawned or its scene loads, before `Spawned`."},
    {"Spawned", "Sent to each entity after every `EarlySpawned` handler of the entities spawned with it has run."},
    {"Destroyed", "Sent to each entity when it is destroyed."},
    {"PlayerJoined", "Sent to the match when a player joins."},
    {"PlayerJoined.player", "Who joined."},
    {"PlayerJoined.rejoined", "Whether they were in this match before. False for somebody new, even one given the number of a player who left."},
    {"PlayerLeft", "Sent to the match when a player leaves."},
    {"PlayerLeft.player", "Who left."},
    {"Forgotten", "Sent to local handlers when a match entity's local fields are about to be removed. Release what "
                  "they hold here."},
    {"Shown", "Sent when an entity becomes visible to this machine."},
    {"Hidden", "Sent when an entity is no longer visible to this machine."},
    {"Button", "The state of a key or button in a tick."},
    {"Button.pressed", "Whether the button was held at any time since the last tick, so quick taps aren't missed."},
    {"Button.down", "Whether the button was pressed this tick."},
    {"Button.up", "Whether the button was released this tick."},
    {"Keyboard", "A keyboard. Each key is a `Button`, named by its place on a US keyboard."},
    {"Keyboard.text", "The text typed or pasted since the last frame. Only views can read it: it isn't sent as input."},
    {"Mouse", "A mouse."},
    {"Mouse.position", "Where the cursor is, in window pixels from the bottom left. Match code can't read it."},
    {"Mouse.delta", "How far it moved this tick, or this frame in a view, in pixels."},
    {"Mouse.scroll", "How far the wheel turned this tick, or this frame in a view. `y` is above 0 when it turns away from the "
                     "player."},
    {"Mouse.left", "The left button."},
    {"Mouse.right", "The right button."},
    {"Mouse.middle", "The middle button, or the wheel pressed."},
    {"Mouse.back", "The back button, on its side."},
    {"Mouse.forward", "The forward button, on its side."},
    {"Gamepad", "A gamepad. The four face buttons are named by where they are."},
    {"Gamepad.connected", "Whether there is one."},
    {"Gamepad.leftStick", "The left stick, from -1 to 1 on each axis. Up is above 0."},
    {"Gamepad.rightStick", "The right stick, from -1 to 1 on each axis. Up is above 0."},
    {"Gamepad.leftTrigger", "How far the left trigger is pressed, from 0 to 1."},
    {"Gamepad.rightTrigger", "How far the right trigger is pressed, from 0 to 1."},
    {"Gamepad.buttonSouth", "The bottom face button: A on Xbox, Cross on PlayStation, B on Switch."},
    {"Gamepad.buttonEast", "The right face button: B on Xbox, Circle on PlayStation, A on Switch."},
    {"Gamepad.buttonWest", "The left face button: X on Xbox, Square on PlayStation, Y on Switch."},
    {"Gamepad.buttonNorth", "The top face button: Y on Xbox, Triangle on PlayStation, X on Switch."},
    {"Gamepad.leftShoulder", "The button above the left trigger."},
    {"Gamepad.rightShoulder", "The button above the right trigger."},
    {"Gamepad.leftStickButton", "The left stick, pressed in."},
    {"Gamepad.rightStickButton", "The right stick, pressed in."},
    {"Gamepad.start", "The right menu button: Menu on Xbox, Options on PlayStation, + on Switch."},
    {"Gamepad.select", "The left menu button: View on Xbox, Share or Create on PlayStation, - on Switch."},
    {"Gamepad.dpad", "The directional pad."},
    {"Dpad", "A gamepad's directional pad."},
    {"Touch", "A finger on a touchscreen."},
    {"Touch.press", "Whether the finger touches the screen."},
    {"Touch.id", "The touch's number, the same until the finger lifts. 0 if there is no touch."},
    {"Touch.position", "Where the finger is, in window pixels from the bottom left. Match code can't read it."},
    {"Touch.delta", "How far the finger moved this tick, or this frame in a view, in pixels."},
    {"Touch.startPosition", "Where the finger touched first, in window pixels from the bottom left. Match code can't "
                            "read it."},
    {"Touchscreen", "A touchscreen and the fingers on it."},
    {"Touchscreen.connected", "Whether there is one."},
    {"Touchscreen.primaryTouch", "The first finger."},
    {"Touchscreen.touches", "Up to 10 fingers. A finger keeps its place in the list until it lifts."},
    {"Pointer", "The mouse or the first finger, whichever was used last."},
    {"Pointer.position", "Where it is, in window pixels from the bottom left. Match code can't read it."},
    {"Pointer.delta", "How far it moved this tick, or this frame in a view, in pixels."},
    {"Pointer.press", "The mouse's left button, or the finger."},
    {"Pointer.touch", "Whether it is a finger."},
    {"Devices", "The input devices: this machine's in an input's `Sample` and in views, and the player's input in "
                "match code."},
    {"Devices.keyboard", "The keyboard."},
    {"Devices.mouse", "The mouse."},
    {"Devices.gamepad", "The first gamepad."},
    {"Devices.touchscreen", "The touchscreen."},
    {"Devices.pointer", "The mouse or the first finger, whichever was used last."},
    {"LocalEntity", "An entity of the local world. Only local code can store it."},
    {"Resident", "State that a C library keeps in the match world. Only C code can read it."},
    {"Asset<T>", "A reference to a named model asset. Read the model through `Value`."},
    {"Grid2<T>", "A 2D grid of cells with a fixed or open size: `cells[x, y]`, `cells.size`."},
    {"Grid3<T>", "A 3D grid of cells: `cells[x, y, z]`, `cells.size`."},
    {"Mesh<V>", "A static mesh: its vertices and triangles."},
    {"SkinnedMesh<V>", "An animated mesh with a skeleton."},
    {"SkinnedMesh<V, T>", "An animated mesh with a struct that names its animations and bones."},
    {"Skeleton<T>", "A skeleton with a struct that names its bones: `skeleton.bones.head`."},
    {"Skeleton", "A model's bones, with lookup by name."},
    {"Bones", "A skeleton's bones, found by name or index. For fixed names, use `SkinnedMesh<V, T>`."},
    {"Bone", "A bone of a skeleton: `pose[head]`."},
    {"Animation", "An animation clip. Sampling it gives the same pose on every machine."},
    {"AnimationCatalog", "Animation clips, found by name or index. For fixed names, use `SkinnedMesh<V, T>`."},
    {"BakedClip.first", "Its first row."},
    {"BakedClip.count", "How many rows it has."},
    {"BakedClip.duration", "Its length in seconds."},
    {"BakedClip.loops", "Whether it starts over at its end."},
    {"BakedBone.x", "The matrix's first row."},
    {"BakedBone.y", "The matrix's second row."},
    {"BakedBone.z", "The matrix's third row."},
    {"BakedBone.Matrix", "The whole matrix."},
    {"BakedBone.Times", "The matrix with each value multiplied by `w`."},
    {"BakedBone.Plus", "The sum of both matrices."},
    {"BakedBone.Direction", "Turns and scales a direction by this matrix, but doesn't move it."},
    {"BakedBone.Toward", "Blends from this matrix to `b` by `t`."},
    {"BakedBone.Of", "The top three rows of a matrix."},
    {"BakedSocket.bone", "The bone's index."},
    {"BakedPoses.sockets", "The points added with `AddSocket`."},
    {"BakedPoses.rest", "The model's rest pose."},
    {"BakedPoses.AddClip", "Adds a clip that holds its last pose, sampled about `rate` times per second."},
    {"BakedPoses.AddSocket", "Adds a point at a bone. Returns its number for `Socket`, or -1 if the bone isn't in the "
                             "skeleton."},
    {"BakedFader.fadeSeconds", "How long a fade takes."},
    {"BakedVertex.position", "Where it is."},
    {"BakedVertex.normal", "The way it faces."},
    {"BakedVertex.uv", "Its place in the texture."},
    {"BakedVertex.joints", "The four bones that move it, by index."},
    {"BakedVertex.weights", "How much each of those bones moves it. They add up to 1."},
    {"BakedInstance.transform", "Where it is, its rotation and its size."},
    {"BakedInstance.frame", "The pose it shows."},
    {"BakedInstance.tint", "The color it is multiplied by."},
    {"Pose", "The transform of every bone. Sample clips into it, blend it, or edit bones."},
    {"BoneTransform", "A bone's transform relative to its parent."},
    {"BoneTransform.position", "Where it is, relative to its parent."},
    {"BoneTransform.rotation", "Its rotation, relative to its parent."},
    {"BoneTransform.scale", "Its size, relative to its parent."},
    {"BlendShape", "One of a model's blend shapes."},
    {"BlendShapes", "A model's blend shapes, found by name or index."},
    {"Playback", "What happens past a clip's end: hold the last pose (`Clamp`, the default) or start over (`Loop`)."},
    {"Playback.Clamp", "Holds the last pose."},
    {"Playback.Loop", "Starts over."},
    {"HumanoidBone", "A human bone, with the names and order of Unity's HumanBodyBones."},
    {"HumanoidBoneStatus", "How a human bone was assigned."},
    {"HumanoidBoneStatus.Missing", "The rig has no bone for it."},
    {"HumanoidBoneStatus.Automatic", "`HumanoidRig.Auto` found it."},
    {"HumanoidBoneStatus.Uncertain", "`HumanoidRig.Auto` couldn't tell which bone it is. Set it yourself."},
    {"HumanoidBoneStatus.Manual", "Your code set it."},
    {"RetargetError", "Why a RetargetMap couldn't be made."},
    {"RetargetError.InvalidRig", "A rig has no bones, or one that is wrong."},
    {"RetargetError.MissingBone", "A rig lacks a bone that is needed. Set it."},
    {"RetargetError.AmbiguousBone", "A bone that is needed is `Uncertain`. Set it."},
    {"RetargetError.InvalidReferencePose", "A rig's reference pose can't be used."},
    {"RetargetError.IncompatibleSkeleton", "The skeletons can't be matched."},
    {"RetargetError.UnsupportedScale", "A skeleton has a scale that can't be copied, like one that differs by axis."},
    {"HumanoidRig", "A reference pose, and which of its bones is each human bone."},
    {"HumanoidRig.referencePose", "The pose the bones are matched in. A neutral one, like a T-pose, works best."},
    {"RetargetMap", "Copies poses from one humanoid skeleton to another."},
    {"RetargetMap.rootScale", "How far the target moves for the source's movement. 0 keeps it in place."},
    {"RetargetMap.rootOffset", "Moves the result, in the target model's space."},
    {"RetargetMap.headingDegrees", "Turns the result around the target's up axis, in degrees."},
    {"RetargetMap.spineDistribution", "How much of the turn is spread over extra spine and neck bones, from 0 to 1."},
    {"RetargetMap.twistDistribution", "How much of a limb's twist its helper bones take, from 0 to 1."},
    {"World", "Reads components of any entity. With `ref World world` it can also change them."},
    {"EditBlock<T>", "The code that `world.Edit` runs on the component."},
    {"Math", "Math functions that give the same results on every machine."},
    {"Frame", "This machine's current frame. Local code only."},
    {"Debug", "Logging and assertions. They don't affect the match."},
    {"Shards", "What a sharded game can ask about the border between shards."},
    {"File", "Reads and writes this machine's files. Local code only."},
    {"Directory", "Reads and changes this machine's folders. Local code only."},
    {"Path", "Works with path text. It doesn't access files."},
    {"Storage", "Saves data: the server's storage in match code, this machine's in local code."},
    {"StorageKeys.keys", "Up to 1,024 keys, sorted."},
    {"StorageKeys.more", "Whether there are more keys after the last one."},
    {"Loaded.key", "The key that was loaded."},
    {"Loaded.bytes", "What was saved under it."},
    {"Loaded.found", "Whether anything is saved under it."},
    {"Loaded.failed", "Whether it couldn't be read. Something may still be saved, so don't overwrite it."},
    {"Listed.prefix", "What the keys start with."},
    {"Listed.after", "The key they come after, or `\"\"`."},
    {"Listed.keys", "Up to 1,024 keys, sorted."},
    {"Listed.more", "Whether there are more keys after the last one."},
    {"Listed.failed", "Whether the keys couldn't be listed."},
    {"Web", "HTTP requests. Local code only."},
    {"WebRequest.url", "Where to send it."},
    {"WebRequest.method", "Its HTTP method."},
    {"WebRequest.body", "The bytes it sends."},
    {"WebResponse.status", "The HTTP status, like 200 or 404."},
    {"WebResponse.body", "The bytes the server sent."},
    {"Application", "The running program."},
    {"Wait", "Waits for ticks, frames or seconds in async code, with `await`."},
    {"Scene", "Loads and unloads scenes at the end of the tick."},
    {"Json", "Reads and writes JSON, the same on every machine."},
    {"Clipboard", "This machine's clipboard."},
    {"StringExtensions", "Extra methods for text."},
    {"RectExtensions", "Extra methods for Rect."},
    {"ColorExtensions", "Extra methods for Color."},
    {"ListExtensions", "Extra methods for List<T>."},
};

static const char *doc_of(const char *name, const char *member)
{
    sb key = {0};
    sb_printf(&key, member ? "%s.%s" : "%s", name, member);
    for (size_t i = 0; i < sizeof docs / sizeof docs[0]; i++) {
        if (strcmp(docs[i].name, key.data) == 0) return docs[i].doc;
    }
    return NULL;
}

static cs_type *static_class(const char *name)
{
    cs_type *t = find_type(name);
    return t ? t : declare(name, joined("public static partial class ", name), doc_of(name, NULL)); // partial: the C# spelling adds its own forms (PurrNet.Cheetah.Language.cs)
}

// ---------------------------------------------------------------------------
// The calls the checker takes by name, which no table of purrc's lists: their forms, as the language server
// shows them (compiler/lsp/analysis.c), in C#

static const struct {
    const char *owner;
    const char *doc;
    const char *code;
} hand_members[] = {
    {"Wait", "Waits `ticks` ticks. Match code only.",
     "public static PurrTask Ticks(int ticks) => throw null;"},
    {"Wait", "Waits `frames` frames. Local code only.",
     "public static PurrTask Frames(int frames) => throw null;"},
    {"Wait", "Waits `seconds`. In match code it rounds to whole ticks; in local code it uses this machine's time.",
     "public static PurrTask Seconds(float seconds) => throw null;"},

    {"Scene", "Loads a scene at the end of the tick and returns its root entity. Components you pass are on the root "
              "before its `EarlySpawned` handlers run.",
     "public static Entity Load<TScene>(TScene scene) where TScene : struct, IScene => throw null;"},
    {"Scene", "Loads a scene at the end of the tick and returns its root entity, which has this component before its "
             "`EarlySpawned` handlers run.",
     "public static Entity Load<TScene, T1>(TScene scene, T1 a) where TScene : struct, IScene where T1 : struct, IComponent => throw null;"},
    {"Scene", "Loads a scene at the end of the tick and returns its root entity, which has these components before its "
             "`EarlySpawned` handlers run.",
     "public static Entity Load<TScene, T1, T2>(TScene scene, T1 a, T2 b)\n"
     "    where TScene : struct, IScene where T1 : struct, IComponent where T2 : struct, IComponent => throw null;"},
    {"Scene", "Unloads every loaded scene, then loads this one at the end of the tick and returns its root entity. "
              "Entities outside scenes stay.",
     "public static Entity Switch<TScene>(TScene scene) where TScene : struct, IScene => throw null;"},
    {"Scene", "Unloads every loaded scene, then loads this one at the end of the tick and returns its root entity, "
             "which has this component. Entities outside scenes stay.",
     "public static Entity Switch<TScene, T1>(TScene scene, T1 a) where TScene : struct, IScene where T1 : struct, IComponent => throw null;"},
    {"Scene", "Unloads every loaded scene, then loads this one at the end of the tick and returns its root entity, "
             "which has these components. Entities outside scenes stay.",
     "public static Entity Switch<TScene, T1, T2>(TScene scene, T1 a, T2 b)\n"
     "    where TScene : struct, IScene where T1 : struct, IComponent where T2 : struct, IComponent => throw null;"},
    {"Scene", "Unloads a scene and destroys its entities at the end of the tick.",
     "public static void Unload(Entity scene) => throw null;"},
    {"Scene", "Whether this machine has finished loading the scene.",
     "public static bool IsPrepared<TScene>(TScene scene) where TScene : struct, IScene => throw null;"},
    {"Scene", "Whether a player has finished loading the scene, as the server knows it.",
     "public static bool IsPrepared<TScene>(TScene scene, PlayerID player) where TScene : struct, IScene => throw null;"},

    // Session's requests have bodies that run: plain C# on Unity's main thread (a button's handler) asks the running
    // game what the same call asks in a view, taken at the end of the runner's frame (PlainCSharp.Ask, which the
    // package's runtime answers). The numbers are purr_session_request_kind's, by PlainCSharp's names.
    {"Session", "The code others use to join the match.",
     "public string room;"},
    {"Session", "Where the match's Consensus room is, like \"france\", for everyone in it. \"\" in any other match, and in none. "
                "After a join it can take a moment to be known.",
     "public string region;"},
    {"Session", "What to send others so they can join: a link on the web, a code elsewhere.", "public string invite;"},
    {"Session", "Leaves the current match and starts a new one on this machine, in `Main`. Others can't join until "
                "you call `Open`.",
     "public static void Start() => PlainCSharp.Ask(PlainCSharp.Start, \"Session.Start\");"},
    {"Session", "Starts a match on this machine, in `scene`.",
     "public static void Start<TScene>(TScene scene) where TScene : struct, IScene => throw null;"},
    {"Session", "Lets others join this machine's match with the code in `Session.room`, or directly on the default "
                "port (7777, or the Unity transport's Server Port). The web has no port. With no match running, starts "
                "one that others can join, in the scenes loaded or loading.",
     "public static void Open() => PlainCSharp.Ask(PlainCSharp.Open, \"Session.Open\", null, PlainCSharp.NoPort);"},
    {"Session", "Lets others join this machine's match with the code in `Session.room`, or directly on `port`. The "
                "web has no port. With no match running, starts one that others can join, in the scenes loaded or loading.",
     "public static void Open(int port) => PlainCSharp.Ask(PlainCSharp.Open, \"Session.Open\", null, port);"},
    {"Session", "Lets others join this machine's match with a room code of your own, like `Session.Open(code: \"K7QF2M\")`. A code "
                "has 6 letters and digits, without I, O, 0 and 1. With Purr Transport, it's the room's name: up to 63 letters, "
                "digits, spaces and symbols. If another room has it, the room doesn't open and the player is told to use another "
                "code. Codes people choose are easier to guess than random ones.",
     "public static void Open(string code) => PlainCSharp.Ask(PlainCSharp.Open, \"Session.Open\", code, PlainCSharp.NoPort);"},
    {"Session", "Stops new players from joining this machine's match. Players already in it stay.",
     "public static void Close() => PlainCSharp.Ask(PlainCSharp.Close, \"Session.Close\");"},
    {"Session", "Removes a player from this machine's match. They get `Disconnected` with the reason `Kicked` and "
                "your `message`.",
     "public static void Kick(PlayerID player, string message = \"\") => PlainCSharp.Ask(PlainCSharp.Kick, \"Session.Kick\", message, PlainCSharp.Number(player));"},
    {"Session", "Removes every player on another machine from this machine's match, with your `message`.",
     "public static void KickAll(string message = \"\") => PlainCSharp.Ask(PlainCSharp.KickAll, \"Session.KickAll\", message);"},
    {"Session", "Kicks a player and stops them from joining this match again.",
     "public static void Ban(PlayerID player, string message = \"\") => PlainCSharp.Ask(PlainCSharp.Ban, \"Session.Ban\", message, PlainCSharp.Number(player));"},
    {"Session", "Lets a banned player join the match again.",
     "public static void Unban(PlayerID player) => PlainCSharp.Ask(PlainCSharp.Unban, \"Session.Unban\", null, PlainCSharp.Number(player));"},
    {"Session", "Leaves the current match and joins the one with this code (the host's `Session.room`).",
     "public static void Join(string code) => PlainCSharp.Ask(PlainCSharp.Join, \"Session.Join\", code);"},
    {"Session", "Leaves the current match and joins the one at `address`, like \"192.168.1.5\", on `port`.",
     "public static void Connect(string address, int port = 7777) => PlainCSharp.Ask(PlainCSharp.Connect, \"Session.Connect\", address, port);"},
    {"Session", "Joins the match with this code, like `Join`, and tells you how it went: `result.ok` says whether this "
                "machine is in the match, and `result.message` why not, in words to show. From a menu, pass the level as `scene`. It loads in the menu's place once this machine is in the match. If "
                "joining fails, the menu stays.",
     "public static global::System.Threading.Tasks.Task<SessionResult> JoinAsync(string code, string scene = null) => PlainCSharp.AskAsync(PlainCSharp.Join, \"Session.JoinAsync\", code, 0, scene);"},
    {"Session", "Lets others join this machine's match, like `Open`, and returns once they can, with the code in `result.room`. "
                "From a menu, pass the level as `scene`: a match starts in it, and it loads in the menu's place. `code` is a room "
                "code of your own, as `Open(code)` takes it. If another room has it, `result.message` says so.",
     "public static global::System.Threading.Tasks.Task<SessionResult> OpenAsync(string scene = null, string code = null) => PlainCSharp.AskAsync(PlainCSharp.Open, \"Session.OpenAsync\", code, PlainCSharp.NoPort, scene);"},
    {"Session", "Lets others join this machine's match, like `Open(port)`, and returns once they can. A match on a port can have "
                "no code: `result.room` is \"\" then, and `result.message` says why.",
     "public static global::System.Threading.Tasks.Task<SessionResult> OpenAsync(int port, string scene = null) => PlainCSharp.AskAsync(PlainCSharp.Open, \"Session.OpenAsync\", null, port, scene);"},
    {"Session", "Joins the match at `address`, like `Connect`, and tells you how it went. `scene` is the level to load in a menu's "
                "place, as in `JoinAsync`.",
     "public static global::System.Threading.Tasks.Task<SessionResult> ConnectAsync(string address, int port = 7777, string scene = null) => PlainCSharp.AskAsync(PlainCSharp.Connect, \"Session.ConnectAsync\", address, port, scene);"},
    {"Session", "Leaves the match. `Disconnected` is sent when it is done.",
     "public static void Leave() => PlainCSharp.Ask(PlainCSharp.Leave, \"Session.Leave\");"},
    {"Session", "Ends this machine's match for everyone. Players get `Disconnected` with the reason `Ended`.",
     "public static void End() => PlainCSharp.Ask(PlainCSharp.End, \"Session.End\");"},
    {"Session", "The players in this machine's match, itself too. Empty when it is in no match.",
     "public static global::System.Collections.Generic.IReadOnlyList<PlayerID> players => PlainCSharp.Players;"},
    {"Session", "Called when this machine is in a match: one it joined, or one of its own. `Session.players` has everyone in it "
                "by then. Not called again when another player takes over as host.",
     "public static event global::System.Action Connected { add => PlainCSharp.Connected += value; remove => PlainCSharp.Connected -= value; }"},
    {"Session", "Called when the code others join by changes. \"\" once the match is closed or this machine is out of it.",
     "public static event global::System.Action<string> RoomChanged { add => PlainCSharp.RoomChanged += value; remove => PlainCSharp.RoomChanged -= value; }"},
    {"Session", "Called when a player joins this machine's match. Players already in it when `Connected` is called are in "
                "`Session.players`.",
     "public static event global::System.Action<PlayerID> PlayerJoined { add => PlainCSharp.PlayerJoined += value; remove => PlainCSharp.PlayerJoined -= value; }"},
    {"Session", "Called when a player leaves this machine's match.",
     "public static event global::System.Action<PlayerID> PlayerLeft { add => PlainCSharp.PlayerLeft += value; remove => PlainCSharp.PlayerLeft -= value; }"},
    {"Session", "Called when the host leaves and another player's machine takes over: true if it is this machine.",
     "public static event global::System.Action<bool> HostChanged { add => PlainCSharp.HostChanged += value; remove => PlainCSharp.HostChanged -= value; }"},
    {"Session", "Called when this machine leaves a match, is removed from one or can't join one, with the reason and a "
                "message to show (\"\" if there is none). Add a handler in `OnEnable` and remove it in `OnDisable`.",
     "public static event global::System.Action<DisconnectReason, string> Disconnected { add => PlainCSharp.Disconnected += value; remove => PlainCSharp.Disconnected -= value; }"},
    {"Session", "Sends a packet to every other player's machine that subscribes to `T`. Packets aren't part of the match "
                "and can get lost: use a command for anything the match must know. A packet holds up to 512 bytes, and a "
                "machine sends each type up to 60 times a second. Returns false if it can't be sent, with a warning that "
                "says why.",
     "public static bool SendPacket<T>(T packet) where T : struct, IPacket => Packets.SendAll(packet);"},
    {"Session", "Sends a packet to one player, if their machine subscribes to `T`.",
     "public static bool SendPacket<T>(T packet, PlayerID player) where T : struct, IPacket => Packets.SendTo(packet, player);"},
    {"Session", "Sends a packet to these players, like a team. An empty list sends it to nobody.",
     "public static bool SendPacket<T>(T packet, global::System.Collections.Generic.IReadOnlyList<PlayerID> players) where T : struct, IPacket => Packets.SendTo(packet, players);"},
    {"Session", "Calls `handler` with each `T` another player sends to this machine, and who sent it. Subscribe in "
                "`OnEnable` and unsubscribe in `OnDisable`. It keeps working in the next match.",
     "public static void Subscribe<T>(global::System.Action<PlayerID, T> handler) where T : struct, IPacket => Packets.Subscribe(handler);"},
    {"Session", "Stops calling `handler` for `T`.",
     "public static void Unsubscribe<T>(global::System.Action<PlayerID, T> handler) where T : struct, IPacket => Packets.Unsubscribe(handler);"},
    {"Session", "Makes an area of a sharded world visible to this machine, wherever its player is, until "
                "`Session.Unwatch`.",
     "public static void Watch(global::Unity.Mathematics.float3 center, global::Unity.Mathematics.float3 size) => throw null;"},
    {"Session", "Makes an area of a sharded 2D world visible to this machine, wherever its player is, until "
               "`Session.Unwatch`.",
     "public static void Watch(global::Unity.Mathematics.float2 center, global::Unity.Mathematics.float2 size) => throw null;"},
    {"Session", "Stops watching the area given to `Session.Watch`.", "public static void Unwatch() => throw null;"},
    {"Disconnected", "Why, in words to show the player. \"\" if there is nothing to add.", "public string message;"},

    {"Audience", "Every player.", "public static readonly Audience All;"},
    {"Audience", "No player.", "public static readonly Audience None;"},
    {"Audience", "An audience with only this player.", "public static Audience Only(PlayerID player) => throw null;"},
    {"Audience", "An audience with these players.",
     "public static Audience From(global::System.Collections.Generic.List<PlayerID> players) => throw null;"},
    {"Audience", "Adds a player to this audience.", "public void Add(PlayerID player) => throw null;"},
    {"Audience", "Removes a player from this audience.", "public void Remove(PlayerID player) => throw null;"},
    {"Audience", "Whether this audience includes the player.", "public bool Contains(PlayerID player) => throw null;"},
    {"Visibility", "Creates an audience that several entities can share. Match code only.",
     "public static VisibilityGroup CreateGroup(Audience audience) => throw null;"},
    {"Visibility", "Changes the audience of every entity in the group.",
     "public static void Set(VisibilityGroup group, Audience audience) => throw null;"},
    {"Visibility", "Deletes the group. Entities that still use it stay hidden.",
     "public static void DestroyGroup(VisibilityGroup group) => throw null;"},
    {"Visibility", "Limits who receives component T, within who can see the entity and its scene.",
     "public void Set<T>(Audience audience) where T : struct, IComponent => throw null;"},
    {"Visibility", "Limits component T to a group's audience, within who can see the entity and its scene.",
     "public void Set<T>(VisibilityGroup group) where T : struct, IComponent => throw null;"},
    {"Visibility", "Removes the limit on component T, so everyone who can see the entity receives it.",
     "public void Reset<T>() where T : struct, IComponent => throw null;"},

    {"Storage", "Saves the bytes under the key in the server's storage at the end of the tick, replacing what was "
                "there.",
     "public static void Save(string key, global::System.Collections.Generic.List<byte> bytes) => throw null;"},
    {"Storage", "Loads what the server saved under the key. With `await` it returns the bytes, or fails with "
                "`IOError.NotFound`. Without it, a `Loaded` event arrives in a later tick.",
     "public static PurrTask<global::System.Collections.Generic.List<byte>> Load(string key) => throw null;"},
    {"Storage", "Loads what the server saved under the key and sends it to the entity as a `Loaded` event in a later "
                "tick.",
     "public static void Load(string key, Entity entity) => throw null;"},
    {"Storage", "Deletes what the server saved under the key.",
     "public static void Delete(string key) => throw null;"},
    {"Storage", "Lists the server's keys that start with the prefix. With `await` it returns a `StorageKeys`. Without "
                "it, a `Listed` event arrives in a later tick.",
     "public static PurrTask<StorageKeys> List(string prefix) => throw null;"},
    {"Storage", "Lists the keys that start with the prefix and come after `after`. Pass the last key of the previous "
                "list.",
     "public static PurrTask<StorageKeys> List(string prefix, string after) => throw null;"},
    {"Storage", "Lists the keys that start with the prefix and sends them to the entity as a `Listed` event.",
     "public static void List(string prefix, Entity entity) => throw null;"},
    {"Storage", "Lists the keys that start with the prefix and come after `after`, and sends them to the entity as a "
               "`Listed` event.", "public static void List(string prefix, string after, Entity entity) => throw null;"},

    {"Json", "Reads JSON as a `T`, or null if the text isn't valid JSON or doesn't fit `T`. Works the same on every "
             "machine.",
     "public static T? Read<T>(string json) where T : struct => throw null;"},
    {"Json", "Reads JSON from UTF-8 bytes as a `T`, or null if they aren't valid JSON or don't fit `T`.", "public static T? Read<T>(global::System.Collections.Generic.List<byte> json) where T : struct => throw null;"},
    {"Json", "Writes the value as JSON without spaces. `Json.Read<T>` reads it back.",
     "public static string Write<T>(T value) => throw null;"},
    {"Application", "Quits the program after this frame. Only views and local handlers can call it.",
     "public static void Quit() => throw null;"},
    {"Clipboard", "Copies `text` to this machine's clipboard after the frame, up to 255 bytes.",
     "public static void Copy(string text) => throw null;"},
    {"Web", "Creates a web request: `await Web.Request(url).SetMethod(\"POST\").SetBody(bytes).Send()`.",
     "public static WebRequest Request(string url) => throw null;"},
    {"WebRequest", "Sends the request and waits for the response. Local async code only. Fails with IOError.",
     "public PurrTask<WebResponse> Send() => throw null;"},
    {"LocalEntity", "Destroys the entity and its children at the end of the frame.", "public void Destroy() => throw null;"},
    {"LocalEntity", "Sends an event to the entity.", "public void Send<T>(T value) where T : struct, IEvent => throw null;"},
    {"Random", "Creates a generator. The same seed always gives the same numbers.", "public Random(int seed) => throw null;"},
    // Purr's rolls on the type (`Random.NextInt(6)`) can't sit beside the generator's own on one C# struct: C# writes
    // them with Unity's names, which the lowering makes Purr's rolls
    {"Random", "A random whole number from `min` up to, but not including, `max`.",
     "public static int Range(int min, int max) => throw null;"},
    {"Random", "A random number from `min` to `max`.",
     "public static float Range(float min, float max) => throw null;"},
    {"Random", "A random number from 0 to 1.", "public static float value => throw null;"},
    {"Random", "A random direction, as a vector of length 1.",
     "public static global::Unity.Mathematics.float3 onUnitSphere => throw null;"},
    {"Random", "A random rotation.",
     "public static global::Unity.Mathematics.quaternion rotation => throw null;"},

    // A component here is a struct, or a class that derives from SimulatedIdentity (so no `struct` in the constraint)
    {"World", "The matrix from the entity's parent space to world space.",
     "public global::Unity.Mathematics.float4x4 ParentToWorld(Entity entity) => throw null;"},
    {"World", "The entity's transform in world space.",
     "public global::Unity.Mathematics.float4x4 LocalToWorld(Entity entity) => throw null;"},
    {"World", "Whether the entity exists: false for the null handle and for a destroyed entity, true for one spawned "
              "this tick. It never makes the system wait.",
     "public bool Exists(Entity entity) => throw null;"},
    {"World", "The entity's parent, or the null handle if it has none.", "public Entity Parent(Entity entity) => throw null;"},
    {"World", "How many children the entity has.", "public int ChildCount(Entity entity) => throw null;"},
    {"World", "The entity's child at `index`, or the null handle if there is none. Children are in the order they "
              "were added.",
     "public Entity Child(Entity entity, int index) => throw null;"},
    {"World", "The entity's first child, or the null handle if it has none.",
     "public Entity FirstChild(Entity entity) => throw null;"},
    {"World", "The next child of the same parent, or the null handle for the last one.",
     "public Entity NextSibling(Entity entity) => throw null;"},
    {"World", "A copy of the entity's component, or default if it has none. A system that calls it waits for every "
              "system that writes that component.",
     "public T Get<T>(Entity entity) where T : IComponent => throw null;"},
    {"World", "Whether the entity has the component.",
     "public bool Has<T>(Entity entity) where T : IComponent => throw null;"},
    {"World", "Whether the entity has the component, with a copy of it in the `out` parameter.",
     "public bool TryGet<T>(Entity entity, out T value) where T : IComponent => throw null;"},
    {"World", "A copy of the entity's component from the start of this tick. It doesn't make a system wait.",
     "public T GetPrevious<T>(Entity entity) where T : IComponent => throw null;"},
    {"World", "Whether the entity had the component at the start of this tick.",
     "public bool HasPrevious<T>(Entity entity) where T : IComponent => throw null;"},
    {"World", "Whether the entity had the component at the start of this tick, with a copy of it in the `out` "
              "parameter.",
     "public bool TryGetPrevious<T>(Entity entity, out T value) where T : IComponent => throw null;"},
    {"World", "Changes the entity's component at once. It needs `ref World` and keeps the system on one thread.",
     "public void Set<T>(Entity entity, T value) where T : IComponent => throw null;"},
    {"World", "Changes the entity's component in place: `world.Edit(target, (ref Health health) => { ... })`. Skips "
              "the block if the entity doesn't have it. Needs `ref World`.",
     "public void Edit<T>(Entity entity, EditBlock<T> block) where T : IComponent => throw null;"},

    {"ListExtensions", "Changes the list's length to `count`. New items are zero.",
     "public static void Resize<T>(this global::System.Collections.Generic.List<T> list, int count) => throw null;"},

    {"Grid2<T>", "Creates a grid with this many cells. A size of 0 leaves that axis open.", "public Grid2(int width, int height) => this = Made(width, height);"},
    {"Grid2<T>", "Every cell's position: `foreach (var at in grid)`.",
     "public global::System.Collections.Generic.IEnumerator<global::Unity.Mathematics.int2> GetEnumerator() => Places();"},
    {"Grid2<T>", "The cell at (x, y).", "public T this[int x, int y] { get => Cell(x, y); set => SetCell(x, y, value); }"},
    {"Grid2<T>", "The cell at `at`.",
     "public T this[global::Unity.Mathematics.int2 at] { get => Cell(at.x, at.y); set => SetCell(at.x, at.y, value); }"},
    {"Grid2<T>", "The grid's size, with 0 for an open axis.", "public global::Unity.Mathematics.int2 size => Size();"},
    {"Grid2<T>", "Sets every cell to zero and keeps the size.", "public void Clear() => ClearCells();"},
    {"Grid2<T>", "Saves the grid to bytes. `FromBytes` reads them back.",
     "public global::System.Collections.Generic.List<byte> ToBytes() => throw null;"},
    {"Grid2<T>", "Reads a grid from bytes made by `ToBytes`. Fails with `IOError.InvalidData`.",
     "public static Grid2<T> FromBytes(global::System.Collections.Generic.List<byte> bytes) => throw null;"},
    {"Grid3<T>", "Creates a grid with this many cells. A size of 0 leaves that axis open.",
     "public Grid3(int width, int height, int depth) => this = Made(width, height, depth);"},
    {"Grid3<T>", "The cell at (x, y, z).", "public T this[int x, int y, int z] { get => Cell(x, y, z); set => SetCell(x, y, z, value); }"},
    {"Grid3<T>", "The cell at `at`.",
     "public T this[global::Unity.Mathematics.int3 at] { get => Cell(at.x, at.y, at.z); set => SetCell(at.x, at.y, at.z, value); }"},
    {"Grid3<T>", "The grid's size, with 0 for an open axis.", "public global::Unity.Mathematics.int3 size => Size();"},
    {"Grid3<T>", "Sets every cell to zero and keeps the size.", "public void Clear() => ClearCells();"},
    {"Grid3<T>", "Saves the grid to bytes. `FromBytes` reads them back.",
     "public global::System.Collections.Generic.List<byte> ToBytes() => throw null;"},
    {"Grid3<T>", "Reads a grid from bytes made by `ToBytes`. Fails with `IOError.InvalidData`.",
     "public static Grid3<T> FromBytes(global::System.Collections.Generic.List<byte> bytes) => throw null;"},
    {"Mesh<V>", "Reads a static mesh from the bytes of a .glb, .obj or .gltf with embedded buffers. Fails with "
                "`IOError.InvalidData`.",
     "public static Mesh<V> Decode(global::System.Collections.Generic.List<byte> bytes) => throw null;"},
    {"Asset<T>", "The model the asset names.", "public T Value => throw null;"},
    {"Asset<T>", "Uses a model where its asset reference is needed: `new Prop { mesh = cube }`.",
     "public static implicit operator Asset<T>(T model) => throw null;"},

    // Skinned models and animation (spec, Skinned meshes and animation): skinned_ops.inc takes each by name
    {"SkinnedMesh<V>", "The model's corners, read-only.", "public global::System.Collections.Generic.List<V> vertices => throw null;"},
    {"SkinnedMesh<V>", "The model's triangles, as three vertices each. Read-only.",
     "public global::System.Collections.Generic.List<int> indices => throw null;"},
    {"SkinnedMesh<V>", "The model's clips: `TryGetByName`, `TryGetAt` and `count`.", "public AnimationCatalog animations => throw null;"},
    {"SkinnedMesh<V>", "The model's bones.", "public Skeleton skeleton => throw null;"},
    {"SkinnedMesh<V>", "Creates a pose with the model's rest transforms.",
     "public Pose defaultPose => throw null;"},
    {"SkinnedMesh<V>", "The model's blend shapes, in order.", "public BlendShapes blendShapes => throw null;"},
    {"SkinnedMesh<V>", "Creates a copy of the model with shape `i` at `weights[i]`. Missing weights use the file's "
                       "default.",
     "public SkinnedMesh<V> Shaped(global::System.Collections.Generic.List<float> weights) => throw null;"},
    {"SkinnedMesh<V>", "Reads a model from the bytes of a GLB file. Fails with `IOError.InvalidData`.",
     "public static Result<SkinnedMesh<V>, IOError> Decode(global::System.Collections.Generic.List<byte> bytes) => throw null;"},
    {"SkinnedMesh<V, T>", "The model's corners, read-only.", "public global::System.Collections.Generic.List<V> vertices => throw null;"},
    {"SkinnedMesh<V, T>", "The model's triangles, as three vertices each. Read-only.",
     "public global::System.Collections.Generic.List<int> indices => throw null;"},
    {"SkinnedMesh<V, T>", "The clips named by `T`'s `Animation` fields: `hero.animations.idle`.",
     "public T animations => throw null;"},
    {"SkinnedMesh<V, T>", "The model's bones. `skeleton.bones` has those named by `T`'s `Bone` fields.",
     "public Skeleton<T> skeleton => throw null;"},
    {"SkinnedMesh<V, T>", "Creates a pose with the model's rest transforms.",
     "public Pose defaultPose => throw null;"},
    {"SkinnedMesh<V, T>", "The model's blend shapes, in order.", "public BlendShapes blendShapes => throw null;"},
    {"SkinnedMesh<V, T>", "Creates a copy of the model with these shape weights.",
     "public SkinnedMesh<V, T> Shaped(global::System.Collections.Generic.List<float> weights) => throw null;"},
    {"SkinnedMesh<V, T>", "Reads a model from the bytes of a GLB file and checks it has what `T` names. Fails with "
                          "`IOError.InvalidData`.",
     "public static Result<SkinnedMesh<V, T>, IOError> Decode(global::System.Collections.Generic.List<byte> bytes) => throw null;"},
    {"SkinnedMesh<V, T>", "Uses the model where one without named bones and clips is needed.",
     "public static implicit operator SkinnedMesh<V>(SkinnedMesh<V, T> model) => throw null;"},
    {"SkinnedMesh<V, T>", NULL, "public static implicit operator Asset<SkinnedMesh<V>>(SkinnedMesh<V, T> model) => throw null;"},
    {"Skeleton<T>", "The bones named by `T`'s `Bone` fields: `hero.skeleton.bones.head`.",
     "public T bones => throw null;"},
    {"Skeleton<T>", "The bone's name, or empty if it isn't from this skeleton.",
     "public string NameOf(Bone bone) => throw null;"},
    {"Skeleton<T>", "Finds a bone by its exact name. False if there is none or more than one.",
     "public bool TryGetByName(string name, out Bone result) => throw null;"},
    {"Skeleton<T>", "Creates a pose with the skeleton's rest transforms.", "public Pose RestPose() => throw null;"},
    {"Skeleton<T>", "Uses the skeleton where one without named bones is needed.",
     "public static implicit operator Skeleton(Skeleton<T> skeleton) => throw null;"},
    {"Skeleton", "The skeleton's bones: `TryGetByName`, `TryGetAt`, `count`.", "public Bones bones => throw null;"},
    {"Skeleton", "The bone's name, or empty if it isn't from this skeleton.",
     "public string NameOf(Bone bone) => throw null;"},
    {"Skeleton", "Finds a bone by its exact name. False if there is none or more than one.",
     "public bool TryGetByName(string name, out Bone result) => throw null;"},
    {"Skeleton", "Creates a pose with the skeleton's rest transforms.", "public Pose RestPose() => throw null;"},
    {"Bones", "How many bones the skeleton has.", "public int count => throw null;"},
    {"Bones", "The bone at `index`. False if there is none.",
     "public bool TryGetAt(int index, out Bone result) => throw null;"},
    {"Bones", "Finds a bone by its exact name. False if there is none or more than one.",
     "public bool TryGetByName(string name, out Bone result) => throw null;"},
    {"Bones", "The bone's name, or empty if it isn't from this skeleton.",
     "public string NameOf(Bone bone) => throw null;"},
    {"Bone", "The bone's index in its skeleton: `pose.Models()[bone.index]`.", "public int index => throw null;"},
    {"Bone", "Whether this is the same bone of the same skeleton.", "public static bool operator ==(Bone a, Bone b) => throw null;"},
    {"Bone", NULL, "public static bool operator !=(Bone a, Bone b) => throw null;"},
    {"Bone", NULL, "public override bool Equals(object other) => throw null;"},
    {"Bone", NULL, "public override int GetHashCode() => throw null;"},
    {"AnimationCatalog", "How many clips there are.", "public int count => throw null;"},
    {"AnimationCatalog", "The clip at `index`. False if there is none.",
     "public bool TryGetAt(int index, out Animation result) => throw null;"},
    {"AnimationCatalog", "Finds a clip by its exact name. False if there is none or more than one.",
     "public bool TryGetByName(string name, out Animation result) => throw null;"},
    {"Animation", "Its source name.", "public string name => throw null;"},
    {"Animation", "The clip's length in seconds.", "public float duration => throw null;"},
    {"Animation", "The skeleton the clip was made for.", "public Skeleton skeleton => throw null;"},
    {"Animation", "Creates a pose of the clip at `seconds`. With `Playback.Loop` the time wraps around.",
     "public Pose Sample(float seconds, Playback playback = Playback.Clamp) => throw null;"},
    {"Pose", "The skeleton this pose is for.", "public Skeleton skeleton => throw null;"},
    {"Pose", "Samples `animation` into this pose. A clip from another file is matched by bone names.",
     "public void Sample(Animation animation, float seconds, Playback playback = Playback.Clamp) => throw null;"},
    {"Pose", "Blends this pose towards `other` by `weight`, from 0 to 1. Both must use the same skeleton.",
     "public void Blend(Pose other, float weight) => throw null;"},
    {"Pose", "A bone's transform relative to its parent: `pose[head].rotation = ...` changes it.",
     "public ref BoneTransform this[Bone bone] => throw null;"},
    {"Pose", "A bone's matrix in model space, for attaching things to it.",
     "public global::Unity.Mathematics.float4x4 Model(Bone bone) => throw null;"},
    {"Pose", "Every bone's `Model` matrix, by `bone.index`.",
     "public global::System.Collections.Generic.List<global::Unity.Mathematics.float4x4> Models() => throw null;"},
    {"Pose", "Copies the motion of `source` to this pose with a retarget map. Returns false and changes nothing if it "
             "can't.",
     "public bool Retarget(Pose source, RetargetMap mapping) => throw null;"},
    {"BlendShapes", "How many shapes the model has.", "public int count => throw null;"},
    {"BlendShapes", "The shape at `index`. False if there is none.",
     "public bool TryGetAt(int index, out BlendShape result) => throw null;"},
    {"BlendShapes", "Finds a shape by its exact name. False if there is none or more than one.",
     "public bool TryGetByName(string name, out BlendShape result) => throw null;"},
    {"BlendShape", "Its source name.", "public string name => throw null;"},
    {"BlendShape", "The default weight in the file. The model's vertices already include it.", "public float weight => throw null;"},
    {"HumanoidRig", "Creates a rig by detecting bones in a reference pose. Check the result with `GetStatus`.",
     "public static HumanoidRig Auto(Pose referencePose) => throw null;"},
    {"HumanoidRig", "The bone for this human bone. Setting one marks it `Manual`; `default` clears it.",
     "public Bone this[HumanoidBone bone] { get => throw null; set => throw null; }"},
    {"HumanoidRig", "How this human bone was assigned.", "public HumanoidBoneStatus GetStatus(HumanoidBone bone) => throw null;"},
    {"RetargetMap", "Creates a map from the skeleton of `sourceRig` to the one of `targetRig`.",
     "public static Result<RetargetMap, RetargetError> Create(Skeleton source, HumanoidRig sourceRig, HumanoidRig targetRig) => throw null;"},
    {"RetargetMap", "Converts a clip to the target skeleton, at `sampleRate` samples per second. Fails with "
                    "`IOError.InvalidData`.",
     "public Result<Animation, IOError> Bake(Animation source, Skeleton target, float sampleRate = 60) => throw null;"},
    {"RetargetMap", "Converts every clip to the target skeleton.",
     "public Result<AnimationCatalog, IOError> Bake(AnimationCatalog source, Skeleton target, float sampleRate = 60) => throw null;"},
};

// ---------------------------------------------------------------------------
// The built-in functions (builtins.c)

// What C#'s string (as .NET Standard 2.1, Unity's, has it) and Unity's Rect have already, by name and parameters, or
// say another way (`new string('-', 5)`, StringSplitOptions): the lowering maps those, so Purr's aren't declared again
static const char *const csharp_has[] = {
    "string.Contains(string)", "string.Contains(char)", "string.StartsWith(string)", "string.StartsWith(char)",
    "string.EndsWith(string)", "string.EndsWith(char)", "string.IndexOf(string)", "string.IndexOf(char)", "string.CompareTo(string)",
    "string.Substring(int)", "string.Substring(int, int)", "string.ToUpper()", "string.ToLower()", "string.Trim()",
    "string.TrimStart()", "string.TrimEnd()", "string.PadLeft(int, char)", "string.PadRight(int, char)", "string.Insert(int, string)",
    "string.IndexOf(string, int)", "string.LastIndexOf(string)", "string.LastIndexOf(char)", "string.Repeat(int)",
    "string.Split(string, bool)", "string.Split(char, bool)",
    "string.Replace(string, string)", "string.Replace(char, char)", "string.Split(string)", "string.Split(char)",
    "Rect.Contains(float2)",
};

static bool csharp_has_it(const builtin_signature_info *s)
{
    sb key = {0};
    sb_printf(&key, "%s.%s(", s->owner, s->name);
    for (int i = 0; i < s->argc; i++) sb_printf(&key, "%s%s", i ? ", " : "", s->params[i]);
    sb_put(&key, ")");
    for (size_t i = 0; i < sizeof csharp_has / sizeof csharp_has[0]; i++) {
        if (strcmp(csharp_has[i], key.data) == 0) return true;
    }
    return false;
}

// A default C# can write as a constant: a number, true, false or text
static const char *cs_default(const char *purr, const char *cs_type)
{
    if (!purr) return NULL;
    if (strcmp(purr, "true") == 0 || strcmp(purr, "false") == 0 || purr[0] == '"') return purr;
    const char *p = purr + (purr[0] == '-');
    if (!*p) return NULL;
    for (; *p; p++) {
        if ((*p < '0' || *p > '9') && *p != '.') return NULL;
    }
    if (strcmp(cs_type, "float") == 0 && strchr(purr, '.')) return joined(purr, "f");
    return purr;
}

// The `index`th name of "center, radius, color", or `fallback`
static const char *nth_name(const char *names, const int index, const char *fallback)
{
    const char *p = names;
    for (int i = 0; p && *p; i++) {
        const char *end = strstr(p, ", ");
        const size_t n = end ? (size_t)(end - p) : strlen(p);
        if (i == index) {
            if (!n) return fallback;
            char *out = arena_alloc(n + 1);
            memcpy(out, p, n);
            return out;
        }
        p = end ? end + 2 : NULL;
    }
    return fallback;
}

static void on_signature(void *user, const builtin_signature_info *s)
{
    (void)user;
    const char *owner = s->owner;
    for (int i = 0; i < s->argc; i++) {
        if (strcmp(s->params[i], "nothing") == 0) {
            note("%s.%s: the checker resolves its parameters itself, which no C# signature says", owner, s->name);
            return;
        }
    }
    static const char *const csharp_types[] = {"int", "long", "float", "double"};
    for (size_t i = 0; i < sizeof csharp_types / sizeof csharp_types[0]; i++) {
        if (strcmp(owner, csharp_types[i]) == 0) {
            note("%s.%s: C#'s own, which the lowering maps", owner, s->name);
            return;
        }
    }
    if (is_math_type(owner, strlen(owner))) {
        note("%s.%s: a static of Unity.Mathematics' type, which C# can't add to; Unity.Mathematics' own by that name, "
             "where it has one",
             owner, s->name);
        return;
    }
    const bool text = strcmp(owner, "string") == 0, rect = strcmp(owner, "Rect") == 0, color = strcmp(owner, "Color") == 0;
    if ((text || rect) && csharp_has_it(s)) return;

    // Its parameters, and a block after them as C#'s last argument, a lambda
    cs_param params[12];
    int count = 0;
    sb doc = {0};
    if (s->doc) sb_put(&doc, s->doc);
    bool generic = false;
    if (text || rect || color) {
        params[count++] = (cs_param){text ? "string" : rect ? "global::UnityEngine.Rect" : "global::UnityEngine.Color",
                                     text ? "text" : rect ? "rect" : "color", "this ", NULL};
    }
    for (int i = 0; i < s->argc; i++) {
        sb fallback = {0};
        sb_printf(&fallback, "p%d", i);
        cs_param p = {cs_type_of(s->params[i]), nth_name(s->param_names, i, fallback.data), "", NULL};
        if (s->out & (1u << i)) p.mode = "out ";
        else if (s->mut & (1u << i)) p.mode = "ref ";
        if (i >= s->argc - s->optional && s->defaults[i]) {
            p.value = cs_default(s->defaults[i], p.type);
            if (!p.value) {
                p.value = "default";
                sb_printf(&doc, " Left out, `%s` is %s.", p.name, s->defaults[i]);
            }
        }
        generic |= strstr(s->params[i], "<T>") != NULL;
        params[count++] = p;
    }
    const char *result = cs_type_of(s->result);
    const size_t c_len = strlen(s->c_name);
    if (c_len > 6 && strcmp(s->c_name + c_len - 6, "_begin") == 0) { // Awaited: `await Web.Fetch(url)`
        result = strcmp(result, "void") == 0 ? "PurrTask" : joined(joined("PurrTask<", result), ">");
    }
    const char *generics = generic ? "<T>" : "";
    const char *constraints = generic ? " where T : struct" : "";

    cs_type *t;
    const bool generator = strcmp(owner, "Random") == 0; // A generator's own: rng.NextInt(6)
    if (text || rect || color) t = static_class(text ? "StringExtensions" : rect ? "RectExtensions" : "ColorExtensions");
    else if (generator) t = find_type("Random");
    else t = static_class(owner);
    add_method(t, doc.data, !generator, result, s->name, generics, constraints, params, count);
}

static void on_componentwise(void *user, const char *name, const int argc, const bool ints, const char *param_names,
                             const char *doc)
{
    (void)user;
    static const char *const floats[] = {"float", "float2", "float3", "float4", "double", "double2", "double3", "double4"};
    static const char *const whole[] = {"int", "int2", "int3", "int4"};
    cs_type *math = static_class("Math");
    for (int k = 0; k < (ints ? 13 : 9); k++) {
        // The floats', then the ints', then a color's: channel by channel, with a number for `t`
        const bool color = k == (ints ? 12 : 8);
        const char *type = color ? "global::UnityEngine.Color" : k < 8 ? cs_type_of(floats[k]) : cs_type_of(whole[k - 8]);
        cs_param params[3];
        for (int i = 0; i < argc; i++) {
            const char *param = nth_name(param_names, i, "x");
            params[i] = (cs_param){color && strcmp(param, "t") == 0 ? "float" : type, param, "", NULL};
        }
        add_method(math, doc, true, type, name, "", "", params, argc);
    }
}

static void on_member(void *user, const char *owner, const char *name, const char *type, const char *doc)
{
    (void)user;
    if (strcmp(owner, "Color") == 0) { // Unity's has the others
        if (strcmp(name, "none") == 0) note("Color.%s: UnityEngine.Color has no `%s`, and C# can't add a static to it", name, name);
        return;
    }
    if (is_math_type(owner, strlen(owner)) || strcmp(owner, "double") == 0) {
        note("%s.%s: a static of a type C# or Unity.Mathematics has, which C# can't add to", owner, name);
        return;
    }
    add_static_value(static_class(owner), doc, cs_type_of(type), name);
}

// ---------------------------------------------------------------------------
// The checker's declarations: Time, Owner, Transform, Session, the events, the enums, the devices, and the types in
// the Purr code it compiles in

static const char *text_of(const str s)
{
    return str_to_cstr(s);
}

static void put_expr(sb *out, const expr *e)
{
    switch (e->kind) {
    case E_INT:
    case E_FLOAT: sb_printf(out, STR_FMT, STR_ARG(e->text)); break;
    case E_BOOL: sb_put(out, e->bool_value ? "true" : "false"); break;
    case E_STRING: sb_printf(out, "\"" STR_FMT "\"", STR_ARG(e->text)); break;
    case E_NAME: sb_printf(out, STR_FMT, STR_ARG(e->name)); break;
    case E_MEMBER:
        put_expr(out, e->object);
        sb_printf(out, "." STR_FMT, STR_ARG(e->member));
        break;
    case E_CALL:
        sb_printf(out, STR_FMT "(", STR_ARG(e->name));
        for (int i = 0; i < e->args.count; i++) {
            if (i) sb_put(out, ", ");
            put_expr(out, e->args.items[i]);
        }
        sb_put(out, ")");
        break;
    default: sb_put(out, "..."); break;
    }
}

// The start of line `line` (from 1) of a file's text
static const char *line_at(const source *src, const int line)
{
    const char *p = src->text;
    for (int i = 1; i < line && p; i++) {
        p = memchr(p, '\n', src->len - (size_t)(p - src->text));
        if (p) p++;
    }
    return p;
}

// What the `//` lines just above a declaration of Purr's own code say, as one paragraph; or what one after a field
// on its line does
static const char *comment_of(const decl *owner, const loc at, const bool after)
{
    if (!owner->unit || !owner->unit->src || !owner->unit->src->text || at.line < 1) return NULL;
    const source *src = owner->unit->src;
    const char *end = src->text + src->len;
    sb out = {0};
    if (after) {
        const char *p = line_at(src, at.line);
        while (p && p < end && *p != '\n' && !(p[0] == '/' && p + 1 < end && p[1] == '/')) p++;
        if (!p || p >= end || *p == '\n') return NULL;
        p += 2;
        while (*p == ' ') p++;
        const char *stop = p;
        while (stop < end && *stop != '\n' && *stop != '\r') stop++;
        sb_putn(&out, p, (size_t)(stop - p));
        return out.data;
    }
    int first = at.line;
    for (int line = at.line - 1; line >= 1; line--) {
        const char *p = line_at(src, line);
        while (p < end && (*p == ' ' || *p == '\t')) p++;
        if (p + 1 >= end || p[0] != '/' || p[1] != '/') break;
        first = line;
    }
    for (int line = first; line < at.line; line++) {
        const char *p = line_at(src, line);
        while (*p == ' ' || *p == '\t') p++;
        p += 2;
        while (*p == ' ') p++;
        const char *stop = p;
        while (stop < end && *stop != '\n' && *stop != '\r') stop++;
        if (out.len) sb_put(&out, " ");
        sb_putn(&out, p, (size_t)(stop - p));
    }
    return out.data;
}

static const char *field_type(const field *f)
{
    return f->type_name.len ? text_of(f->type_name) : type_name(f->type);
}

static void declare_decl(const decl *d)
{
    const char *name = text_of(d->name);
    const char *doc = doc_of(name, NULL);
    if (!doc) doc = comment_of(d, d->at, false);
    const char *marker = d->kind == DECL_COMPONENT ? " : IComponent"
                       : d->kind == DECL_SINGLETON ? " : ISingleton"
                       : d->kind == DECL_EVENT     ? " : IEvent"
                                                   : "";
    sb head = {0};
    if (d->kind == DECL_ENUM) sb_printf(&head, "public enum %s%s%s", name, d->backing.len ? " : " : "", d->backing.len ? text_of(d->backing) : "");
    else sb_printf(&head, "public struct %s%s", name, marker);
    cs_type *t = declare(name, head.data, doc);
    if (d->is_local) t->attrs = "[Local]";
    if (d->kind == DECL_EVENT) t->is_event = true;

    for (int i = 0; i < d->members.count; i++) {
        const enum_member *m = &d->members.items[i];
        const char *said = doc_of(name, text_of(m->name));
        separate(t, said);
        put_doc(&t->body, "        ", said);
        sb_printf(&t->body, "        " STR_FMT " = %lld,\n", STR_ARG(m->name), (long long)m->number);
    }
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (f->hidden) continue;
        const char *field_name = text_of(f->name);
        sb field_doc = {0};
        const char *said = doc_of(name, field_name);
        if (!said) said = comment_of(d, f->at, true);
        if (said) sb_put(&field_doc, said);
        if (f->default_value) {
            sb_printf(&field_doc, "%sDefault: `", field_doc.len ? " " : "");
            put_expr(&field_doc, f->default_value);
            sb_put(&field_doc, "`.");
        }
        const char *type = field_type(f);
        if (strchr(type, '[')) sb_printf(&field_doc, "%sIn Purr, `%s`.", field_doc.len ? " " : "", type);
        add_field(t, field_doc.data, cs_type_of(type), field_name);
    }
    for (int i = 0; i < d->properties.count; i++) {
        const property *p = d->properties.items[i];
        if (!p->get) continue;
        const char *said = doc_of(name, text_of(p->name));
        separate(t, said);
        put_doc(&t->body, "        ", said);
        sb_printf(&t->body, "        public %s %s { get => " PLAIN_BODY ";", cs_type_of(text_of(p->get->return_type_name)),
                  cs_name(text_of(p->name)), name, text_of(p->name));
        if (p->set) sb_printf(&t->body, " set => " PLAIN_BODY ";", name, text_of(p->name));
        sb_put(&t->body, " }\n");
    }
    for (int i = 0; i < d->methods.count; i++) {
        const decl *m = d->methods.items[i];
        if (m->accessor || m->generic_of || m->is_operator || m->is_interpolate) continue;
        cs_param params[16];
        int count = 0;
        for (int k = 0; k < m->params.count && count < 16; k++) {
            const param *p = &m->params.items[k];
            const char *type = cs_type_of(text_of(p->type_name));
            const char *mode = p->is_out ? "out " : p->mode == PARAM_MUT ? "ref " : "";
            params[count++] = (cs_param){type, text_of(p->name), mode,
                                         p->default_text.len ? cs_default(text_of(p->default_text), type) : NULL};
        }
        const char *said = comment_of(m, m->at, false);
        if (!said) said = doc_of(name, text_of(m->name));
        add_method(t, said, false, cs_type_of(text_of(m->return_type_name)), text_of(m->name), "",
                   "", params, count);
    }
}

// A function of Purr's own code in a namespace, `Gradient.Vertical(top, bottom)`: a static of a class of its name
static void declare_function(const decl *d)
{
    cs_type *t = static_class(text_of(d->unit->ns));
    cs_param params[16];
    int count = 0;
    for (int k = 0; k < d->params.count && count < 16; k++) {
        const param *p = &d->params.items[k];
        params[count++] = (cs_param){cs_type_of(text_of(p->type_name)), text_of(p->name), p->mode == PARAM_MUT ? "ref " : "", NULL};
    }
    const char *said = comment_of(d, d->at, false);
    if (!said) said = doc_of(t->name, text_of(d->name));
    add_method(t, said, true, cs_type_of(text_of(d->return_type_name)), text_of(d->name), "", "",
               params, count);
}

static bool add_source(program *prog, const char *path, const char *text, const size_t len)
{
    source *src = NEW(source);
    src->path = path;
    src->text = text;
    src->len = len;
    diag_add_source(src);
    token *toks = lex(src);
    return toks && parse_file(prog, src, toks, false);
}

static bool from_prelude(const decl *d)
{
    if (!d->unit || !d->unit->src || !d->unit->src->path) return false;
    const char *path = d->unit->src->path;
    return strcmp(path, WEB_PRELUDE_PATH) == 0 || strcmp(path, STORAGE_PRELUDE_PATH) == 0 || strcmp(path, BAKED_PRELUDE_PATH) == 0;
}

// What's checked: a program that uses what the engine leaves out of a game that doesn't (Time's seed and maxRewind;
// the animation types, made where a game names them), and Purr's own code for requests, the server's store, fills
// and baked poses
static program *checked_program(void)
{
    static const char game[] =
        "scene PurrCSharpApiMain { }\nsettings { startScene = PurrCSharpApiMain; }\ncomponent PurrCSharpApiSeeded { Random random; }\n"
        "system PurrCSharpApiRewind(Time time) { Debug.Log($\"{time.maxRewind}\"); }\n"
        "struct PurrCSharpApiSkinned { HumanoidRig rig; RetargetMap map; BlendShape shape; }\n"
        // Spawned is declared where a handler names it (add_builtins)
        "event(Spawned) PurrCSharpApiStarted(with PurrCSharpApiMain) { }\n";
    diag_reset();
    diag_phase(NULL);
    program *prog = program_new();
    size_t len;
    bool ok = add_source(prog, "<purr-csharp-api>", game, sizeof game - 1);
    const char *web = web_prelude(&len);
    ok = ok && add_source(prog, WEB_PRELUDE_PATH, web, len);
    const char *store = storage_prelude(STORAGE_PRELUDE_LOADED | STORAGE_PRELUDE_LISTED, &len);
    ok = ok && add_source(prog, STORAGE_PRELUDE_PATH, store, len);
    const char *baked = baked_prelude(&len);
    ok = ok && add_source(prog, BAKED_PRELUDE_PATH, baked, len);
    return ok && check(prog) ? prog : NULL;
}

// ---------------------------------------------------------------------------

static void declare_settings(void)
{
    cs_type *t = declare("SettingsAttribute", "public sealed class SettingsAttribute : global::System.Attribute",
                         doc_of("SettingsAttribute", NULL));
    t->attrs = "[global::System.AttributeUsage(global::System.AttributeTargets.Assembly)]";
    int count;
    const setting *settings = settings_list(&count);
    for (int i = 0; i < count; i++) {
        const setting *s = &settings[i];
        if (setting_of_host(s)) continue;
        // A game in Godot runs its ticks on Godot's frames, whatever this says
        if (for_godot && strcmp(s->name, "ticksAlongsideViews") == 0) continue;
        const char *type = s->kind == TY_INT ? "int" : s->kind == TY_FLOAT ? "float" : s->kind == TY_BOOL ? "bool"
                         : s->kind == TY_STRING ? "string" : "global::System.Type"; // startScene names a declaration
        if (s->kind == TY_ENUM) { // One of the engine's enums, as its default names it: Prediction.Rollback
            const char *dot = strchr(s->otherwise, '.');
            char *name = arena_alloc(dot ? (size_t)(dot - s->otherwise) + 1 : 4);
            if (dot) memcpy(name, s->otherwise, (size_t)(dot - s->otherwise));
            type = name;
        }
        sb doc = {0};
        sb_printf(&doc, "%s Default: %s.", s->doc, s->otherwise);
        if (!for_godot && strcmp(s->name, "tickRate") == 0) {
            // Unity has one tick rate, its NetworkManager's or its PurrRunner's, given as
            // the game starts: one set here would be a second, and an error says where it's set
            separate(t, doc.data);
            put_doc(&t->body, "        ", doc.data);
            sb_put(&t->body, "#if UNITY_5_3_OR_NEWER\n"
                             "        [global::System.Obsolete(\"The tick rate isn't set in code in Unity. Remove tickRate "
                             "here, and set Tick Rate on the scene's PurrNet NetworkManager, or on its PurrRunner where there "
                             "is no NetworkManager.\", true)]\n#endif\n");
            sb_printf(&t->body, "        public %s %s;\n", type, cs_name(s->name));
            continue;
        }
        add_field(t, doc.data, type, s->name);
    }
    // The other program's own, which Purr has no setting for: no simulation is another for it
    add_field(t, "Checks who can join, like with a Steam ticket or a login token. Set it to a `MatchAuthenticator<T>`: "
                 "`authenticator = typeof(SteamAuth)`. Without it, anyone can join.", "global::System.Type", "authenticator");
}

static void write_type(sb *out, const cs_type *t, const char *indent)
{
    put_doc(out, indent, t->doc);
    if (t->attrs) sb_printf(out, "%s%s\n", indent, t->attrs);
    const size_t head = strlen(t->head);
    if (head && (t->head[head - 1] == ';' || t->head[head - 1] == '}')) {
        sb_printf(out, "%s%s\n", indent, t->head);
        return;
    }
    sb_printf(out, "%s%s\n%s{\n", indent, t->head, indent);
    if (t->body.len) {
        if (indent[4] != '\0') {
            for (const char *p = t->body.data; *p;) {
                const char *nl = strchr(p, '\n');
                const size_t len = nl ? (size_t)(nl - p) : strlen(p);
                if (len) sb_put(out, "    ");
                sb_putn(out, p, len);
                sb_put(out, "\n");
                p = nl ? nl + 1 : p + len;
            }
        } else {
            sb_put(out, t->body.data);
        }
    }
    sb_printf(out, "%s}\n", indent);
}

static void print_words(const char *key, const char *const *names, const int count, const bool last)
{
    printf("  \"%s\": [", key);
    for (int i = 0; i < count; i++) printf("%s\"%s\"", i ? ", " : "", names[i]);
    printf("]%s\n", last ? "" : ",");
}

bool purr_words_print(void)
{
    const program *prog = checked_program();
    if (!prog) {
        say_error("the built-ins didn't check, so the language's names can't be listed");
        return false;
    }
    enum { ROOM = 512 };
    const char *names[ROOM];
    int count = 0;
#define NAME(name) do { if (count < ROOM && !strchr(name, '.')) names[count++] = (name); } while (0)
    printf("{\n");
    for (int i = 0; lex_keyword_at(i); i++) NAME(lex_keyword_at(i));
    print_words("words", names, count, false);
    count = 0;
    for (int i = 0; lex_leading_word_at(i); i++) NAME(lex_leading_word_at(i));
    print_words("leading", names, count, false);
    count = 0;
    type_kind kind;
    for (int i = 0; builtin_type_at(i, &kind); i++) NAME(builtin_type_at(i, &kind));
    for (int i = 0; builtin_group_at(i); i++) NAME(builtin_group_at(i));
    print_words("builtin", names, count, false);
    count = 0;
    for (int i = 0; generic_form_at(i); i++) {
        if (!strstr(generic_form_at(i)->name, "Task")) NAME(generic_form_at(i)->name); // Those are groups
    }
    NAME(generic_fails.name);
    print_words("generic", names, count, false);
    count = 0;
    // What every program has declared: the checker's own (Time, Owner, PlayerJoined), the devices, and what the world is
    NAME("World");
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        if (!d->builtin && !from_prelude(d)) continue;
        if (d->callable || d->generated_callable || starts_with(d->name, "purr_") || starts_with(d->name, "Purr")) continue;
        const unit *home = decl_home(d);
        if ((home && home->ns.len > 0) || memchr(d->name.ptr, '.', (size_t)d->name.len) || memchr(d->name.ptr, '<', (size_t)d->name.len)) continue;
        if (d->kind != DECL_ENUM && d->kind != DECL_COMPONENT && d->kind != DECL_SINGLETON && d->kind != DECL_EVENT
            && d->kind != DECL_STRUCT)
            continue;
        bool known = false;
        for (int k = 0; builtin_group_at(k); k++) known |= str_eq_c(d->name, builtin_group_at(k));
        for (int k = 0; k < count; k++) known |= str_eq_c(d->name, names[k]);
        const char *name = str_to_cstr(d->name);
        const size_t len = strlen(name);
        // Purr's own code is compiled into a game that needs it. One whose name alone brings it in is in the way of a
        // game's own always, and another (Storage's Loaded) only in a game that uses it, where the checker says so
        if (from_prelude(d) && !web_prelude_wanted(name, len) && !baked_prelude_wanted(&name, &len, 1)) known = true;
        // ...as the animation types are, made where a game names them and has none of its own (skinned_types.inc)
        if (d == prog->playback || d == prog->humanoid_bone || d == prog->humanoid_status || d == prog->retarget_error) known = true;
        if (!known) NAME(name);
    }
    print_words("engine", names, count, true);
#undef NAME
    printf("}\n");
    if (count == ROOM) {
        say_error("too many names (raise ROOM in csharp_api.c)");
        return false;
    }
    return true;
}

// The types of Purr's that Godot's file declares. The rest is Godot's by hand (its clock, its events, its Random), or
// nothing a Godot game has yet
static bool godot_writes(const char *name)
{
    static const char *const types[] = {"SettingsAttribute", "Prediction", "LateJoiners", "Math", "World", "EditBlock<T>", "LocalEntity", "Wait"};
    for (size_t i = 0; i < sizeof types / sizeof types[0]; i++) {
        if (strcmp(types[i], name) == 0) return true;
    }
    return false;
}

static bool write_api(const char *path);

static bool write_file(const char *path, const sb *out)
{
    if (!folder_write_kept(path, out->data, out->len)) { // Left alone when the same: the engine has nothing to compile again
        say_error("can't write '%s'; check the folder exists and can be written", path);
        return false;
    }
    return true;
}

bool csharp_api_write(const char *path)
{
    for_godot = false;
    return write_api(path);
}

bool csharp_api_godot_write(const char *path)
{
    for_godot = true;
    return write_api(path);
}

static bool write_api(const char *path)
{
    program *prog = checked_program();
    if (!prog) {
        say_error("the built-ins didn't check, so their C# can't be written");
        return false;
    }

    declare_settings();
    // The checker's enums, then its other declarations, the devices, and the types of Purr's own code
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < prog->decls.count; i++) {
            const decl *d = prog->decls.items[i];
            if (!d->builtin || (d->kind == DECL_ENUM) != (pass == 0)) continue;
            if (d->kind != DECL_ENUM && d->kind != DECL_COMPONENT && d->kind != DECL_SINGLETON && d->kind != DECL_EVENT
                && d->kind != DECL_STRUCT)
                continue;
            if (starts_with(d->name, "purr_") || d->callable || d->generated_callable) continue;
            declare_decl(d);
        }
    }
    for (int i = 0; i < prog->records.count; i++) {
        const decl *d = prog->records.items[i];
        if (!d->array_of) declare_decl(d);
    }
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        if (!from_prelude(d) || starts_with(d->name, "Purr") || d->callable || d->generated_callable) continue;
        if (d->kind == DECL_STRUCT || d->kind == DECL_EVENT) declare_decl(d);
    }
    // The animation types, made where a game names them (skinned_types.inc): their visible fields here, their
    // operations by hand below. A model's own (SkinnedMesh<V>) are the generic forms'.
    for (int i = 0; i < prog->skinned_types.count; i++) {
        const decl *d = prog->skinned_types.items[i];
        if (d->skin_kind != SKIN_MESH) declare_decl(d);
    }
    declare("Skeleton<T>", "public struct Skeleton<T>", doc_of("Skeleton<T>", NULL));

    // The types (types.c), but numbers, vectors and Unity's, and Entity and PlayerID, which PurrNet.Cheetah.cs has
    type_kind kind;
    for (int i = 0; builtin_type_at(i, &kind); i++) {
        const char *name = builtin_type_at(i, &kind);
        if (strchr(name, '.') || is_math_type(name, strlen(name)) || kind <= TY_LONG || kind == TY_FLOAT
            || kind == TY_DOUBLE || kind == TY_COLOR || kind == TY_RECT || kind == TY_ENTITY || kind == TY_PLAYER)
            continue;
        declare(name, joined("public partial struct ", name), doc_of(name, NULL));
    }
    for (int i = 0; generic_form_at(i); i++) {
        const generic_form *g = generic_form_at(i);
        if (strcmp(g->name, "List") == 0 || strcmp(g->name, "Map") == 0 || strcmp(g->name, "Set") == 0
            || strcmp(g->name, "Task") == 0 || strcmp(g->name, "LocalTask") == 0)
            continue;
        // SkinnedMesh's second is optional ("an optional ... struct"): both are declared
        const bool optional = g->arity == 2 && g->hints[1] && strstr(g->hints[1], "optional");
        for (int arity = optional ? 1 : g->arity; arity <= g->arity; arity++) {
            sb name = {0}, head = {0};
            sb_printf(&name, "%s<", g->name);
            sb wheres = {0};
            for (int k = 0; k < arity; k++) {
                const char *param = g->args[k] == GENERIC_VERTEX ? "V" : "T";
                sb_printf(&name, "%s%s", k ? ", " : "", param);
                if (g->args[k] == GENERIC_VERTEX || g->args[k] == GENERIC_CELL) sb_printf(&wheres, " where %s : struct", param);
            }
            sb_put(&name, ">");
            sb_printf(&head, "public partial struct %s%s", name.data, wheres.len ? wheres.data : "");
            declare(name.data, head.data, doc_of(name.data, NULL));
        }
    }
    declare("World", "public struct World", doc_of("World", NULL));
    declare("EditBlock<T>", "public delegate void EditBlock<T>(ref T value) where T : IComponent;", doc_of("EditBlock<T>", NULL));
    // PurrTask and PurrTask<T> are the C# spelling's own, with their async builder (Runtime/Api/PurrTask.cs):
    // Wait's and the other awaitable calls return them.

    // The functions and constants, Math's own first, then Purr's code's in namespaces (Gradient), then the calls the
    // checker takes by name
    builtin_each_componentwise(on_componentwise, NULL);
    builtin_each_signature(on_signature, NULL);
    builtin_each_member(on_member, NULL);
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        if (from_prelude(d) && d->kind == DECL_FUNCTION && d->unit->ns.len && !starts_with(d->unit->ns, "Purr")) declare_function(d);
    }
    for (size_t i = 0; i < sizeof hand_members / sizeof hand_members[0]; i++) {
        cs_type *t = find_type(hand_members[i].owner);
        if (!t) t = static_class(hand_members[i].owner);
        add_code(t, hand_members[i].doc, with_plain_bodies(hand_members[i].owner, hand_members[i].code));
    }
    note("Task<T>, LocalTask<T>: async functions' handles wait for the async design (Open); awaited calls give a PurrTask");
    note("string.FromBytes: a static of C#'s string, which C# can't add to");
    note("Entity: written by hand in PurrNet.Cheetah.cs, with Match");

    sb out = {0};
    if (for_godot) {
        sb_put(&out, "// <auto-generated>\n"
                     "// Purr's built-ins as C# for Godot, written by `purrc --csharp-api-godot` from the compiler's own tables.\n"
                     "// Don't edit it: run `purrc --csharp-api-godot <this file>` again. The lowering reads these declarations and\n"
                     "// runs no body. Plain C# that calls one is told the member is the simulation's (PlainCSharp.Simulated).\n"
                     "// </auto-generated>\n\nnamespace PurrNet.Cheetah\n{\n");
        for (int i = 0, wrote = 0; i < cs_type_count; i++) {
            if (!godot_writes(cs_types[i].name)) continue;
            if (wrote++) sb_put(&out, "\n");
            write_type(&out, &cs_types[i], "    ");
        }
        sb_put(&out, "}\n");
        return write_file(path, &out);
    }
    sb_put(&out, "// <auto-generated>\n"
                 "// Purr's built-ins as C#, written by `purrc --csharp-api` from the compiler's own tables. Don't edit it:\n"
                 "// run `purrc --csharp-api <this file>` again. The lowering reads these declarations and runs no body. Plain C#\n"
                 "// that calls one is told the member is the simulation's (PlainCSharp.Simulated), except Session's requests,\n"
                 "// which ask the running game (PlainCSharp.Ask), and Session's events and players, which it says.\n"
                 "// </auto-generated>\n\nusing PurrNet.Cheetah.Builtins;\n\nnamespace PurrNet.Cheetah\n{\n");
    // The names UnityEngine has too are in PurrNet.Cheetah.Builtins (csharp_api_space), each where the others put it,
    // so a script with `using UnityEngine;` and `using PurrNet.Cheetah;` means Unity's by them. Built-in events live
    // in `public static partial class Events` so typing `[On<Events.` lists every built-in event in one popup.
    const char *space = "PurrNet.Cheetah";
    bool wrote_any = false;
    for (int i = 0; i < cs_type_count; i++) {
        if (cs_types[i].is_event) continue;
        const char *its = csharp_api_space(cs_types[i].name, strlen(cs_types[i].name));
        if (strcmp(its, space) != 0) sb_printf(&out, "}\n\nnamespace %s\n{\n", its);
        else if (wrote_any) sb_put(&out, "\n");
        space = its;
        write_type(&out, &cs_types[i], "    ");
        wrote_any = true;
    }
    if (strcmp(space, "PurrNet.Cheetah") != 0) sb_put(&out, "}\n\nnamespace PurrNet.Cheetah\n{\n");
    bool has_events = false;
    for (int i = 0; i < cs_type_count; i++) has_events = has_events || cs_types[i].is_event;
    if (has_events) {
        sb_put(&out, "\n    /// <summary>Built-in simulation events, handled with <c>[On&lt;Events.Spawned&gt;]</c>.</summary>\n"
                     "    public static partial class Events\n    {\n");
        bool first_event = true;
        for (int i = 0; i < cs_type_count; i++) {
            if (!cs_types[i].is_event) continue;
            if (!first_event) sb_put(&out, "\n");
            first_event = false;
            write_type(&out, &cs_types[i], "        ");
        }
        sb_put(&out, "    }\n");
    }
    sb_put(&out, "\n    // Not declared here, and why:\n");
    if (not_declared.len) sb_put(&out, not_declared.data);
    sb_put(&out, "}\n");
    return write_file(path, &out);
}

// ---------------------------------------------------------------------------
// purrc --csharp-data: what the files declare, as the C# game C# outside Unity compiles against (purr-cs --purr):
// csharp_data.h's data structs and enums, as purr unity writes them into dev.purrnet.cheetah.generated, and the functions as
// the statics of a class of each namespace's last name (`PurrNet.Cheetah.Game.Box3D.Box3D`), or of
// the namespace's struct of that name, so `using PurrNet.Cheetah.Game.Box3D;` makes `Box3D.Raycast(...)` read as Purr writes it.

static void sb_out(void *user, const char *s, const size_t n)
{
    sb_putn(user, s, n);
}

// Declared in a file given, not by Purr (its built-ins and preludes)
static bool given(const decl *d)
{
    return !d->builtin && d->unit && d->unit->src && d->unit->src->path && d->unit->src->path[0] != '<';
}

static const char *data_kind(const decl *d)
{
    switch (d->kind) {
    case DECL_COMPONENT: return d->is_scene ? "scene" : "component";
    case DECL_SINGLETON: return "singleton";
    case DECL_EVENT: return "event";
    case DECL_INPUT: return "input";
    case DECL_STRUCT: return d->generic_of || d->callable || d->generated_callable ? NULL : "struct";
    default: return NULL;
    }
}

// Its name with its namespace, as the checker's types name it
static const char *full_name_of(const decl *d)
{
    return text_of(d->qualified.len ? d->qualified : d->name);
}

static bool named_n(const char *name, const char *purr, const size_t n)
{
    return strlen(name) == n && memcmp(name, purr, n) == 0;
}

static char *malloc_copy(const char *s)
{
    const size_t n = strlen(s);
    char *c = malloc(n + 1);
    if (!c) abort();
    memcpy(c, s, n + 1);
    return c;
}

typedef struct data_api {
    const program *prog;
    csharp_target target;
} data_api;

// The C# of a type that holds no other, which the files or Purr name `purr`: a type of the files' is its data struct or
// enum; Purr's own is PurrNet.Cheetah.Api's
static char *data_named(const data_api *api, const char *purr)
{
    const program *prog = api->prog;
    const size_t n = strlen(purr);
    const char *prim = csharp_data_prim(purr, n);
    if (prim) return malloc_copy(prim);
    bool generic = false;
    const char *resource = csharp_data_resource(purr, n, &generic);
    if (resource && !generic) return malloc_copy(resource);
    if (is_math_type(purr, n)) { // Unity.Mathematics' others: int4, bool2, double3, float3x3...
        sb out = {0};
        sb_printf(&out, "global::Unity.Mathematics.%.*s", (int)n, purr);
        return malloc_copy(out.data);
    }
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        const str name = d->qualified.len ? d->qualified : d->name;
        if ((!data_kind(d) && d->kind != DECL_ENUM) || (size_t)name.len != n || memcmp(name.ptr, purr, n) != 0) continue;
        if (given(d)) {
            // Generated assemblies cannot reference types declared by their consumers.
            const source *src = d->unit->src;
            if (api->target == CSHARP_GODOT && !src->authored) return NULL;
            if (api->target == CSHARP_UNITY_HELPERS && ((!src->authored && !src->package) ||
                                                       csharp_data_stood_for(full_name_of(d)))) return NULL;
            return csharp_data_full("global::PurrNet.Cheetah.Game", full_name_of(d));
        }
        if (d->prefab_value) return NULL; // A Prefab, which C# has no type for yet: its field is left out, as a Prefab<T>'s is
        if (d->builtin) break;
        return NULL;
    }
    // Godot's C# surface provides only a subset of the generated Unity built-ins.
    if (api->target == CSHARP_GODOT) {
        static const char *const names[] = {"Owner", "Transform", "World", "Devices", "MouseDevice", "KeyboardDevice", "ButtonState"};
        bool available = false;
        for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) available |= named_n(names[i], purr, n);
        if (!available) return NULL;
    }
    // Purr's own: its structs, records and enums, and its types (types.c), which PurrNet.Cheetah.Api declares by their names
    bool builtin = false;
    for (int i = 0; i < prog->decls.count && !builtin; i++) {
        const decl *d = prog->decls.items[i];
        builtin = d->builtin && named_n(full_name_of(d), purr, n);
    }
    for (int i = 0; i < prog->structs.count && !builtin; i++) {
        builtin = prog->structs.items[i]->builtin && named_n(full_name_of(prog->structs.items[i]), purr, n);
    }
    for (int i = 0; i < prog->records.count && !builtin; i++) builtin = named_n(full_name_of(prog->records.items[i]), purr, n);
    type_kind kind;
    for (int i = 0; builtin_type_at(i, &kind) && !builtin; i++) {
        const char *name = builtin_type_at(i, &kind);
        builtin = !strchr(name, '.') && named_n(name, purr, n);
    }
    builtin = builtin || named_n("World", purr, n); // PurrNet.Cheetah.Api's by hand
    if (!builtin || memchr(purr, '.', n)) return NULL;
    sb out = {0};
    sb_printf(&out, "global::%s.%.*s", csharp_api_space(purr, n), (int)n, purr);
    return malloc_copy(out.data);
}

// The shared data writer also renders arrays, containers and delegates. Map their
// qualified type names as well as a bare vector or PlayerID. Never emit a Unity
// reference or an absent API type into a Godot project.
static char *godot_type(char *cs)
{
    if (!cs) return NULL;
    static const struct { const char *from, *to; } names[] = {
        {"Unity.Mathematics.float2", "Godot.Vector2"}, {"Unity.Mathematics.float3", "Godot.Vector3"},
        {"Unity.Mathematics.float4", "Godot.Vector4"}, {"Unity.Mathematics.int2", "Godot.Vector2I"},
        {"Unity.Mathematics.int3", "Godot.Vector3I"}, {"Unity.Mathematics.quaternion", "Godot.Quaternion"},
        {"Unity.Mathematics.float4x4", "Godot.Transform3D"}, {"Unity.Mathematics.float3x3", "Godot.Basis"},
        {"UnityEngine.Color", "Godot.Color"}, {"UnityEngine.Rect", "Godot.Rect2"},
        {"PurrNet.PlayerID", "PurrNet.Cheetah.PlayerID"},
        {"PurrNet.Cheetah.Grid2", NULL}, {"PurrNet.Cheetah.Grid3", NULL},
        {"PurrNet.Cheetah.Mesh", NULL}, {"PurrNet.Cheetah.SkinnedMesh", NULL}, {"PurrNet.Cheetah.Resident", NULL},
    };
    sb out = {0};
    const char *begin = cs;
    for (const char *p = strstr(cs, "global::"); p; p = strstr(p, "global::")) {
        p += 8;
        const char *end = p + strspn(p, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._");
        const char *to = strncmp(p, "Unity", 5) == 0 ? NULL : p;
        for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
            if (named_n(names[i].from, p, (size_t)(end - p))) {
                to = names[i].to;
                break;
            }
        }
        if (!to) {
            free(cs);
            return NULL;
        }
        if (to == p) continue;
        sb_putn(&out, begin, (size_t)(p - begin));
        sb_put(&out, to);
        begin = end;
    }
    if (!out.len) return cs;
    sb_put(&out, begin);
    free(cs);
    return malloc_copy(out.data);
}

static char *data_cs(const data_api *api, type t);

// A function's type, for csharp_data_func and csharp_data_delegate
static csharp_data_call data_call(const data_api *api, const decl *callable)
{
    csharp_data_call call = {0};
    const int count = callable->call_types.count - 1; // Its arguments, then its result
    for (int i = 0; i < count; i++) csharp_data_take(&call, data_cs(api, callable->call_types.items[i]), callable->call_mut >> i & 1u);
    const type gives = callable->call_types.items[count];
    call.nothing = gives.kind == TY_VOID;
    if (!call.nothing) call.returns = data_cs(api, gives);
    return call;
}

// `Mesh<V>` and `SkinnedMesh<V>`, of a vertex; NULL for a skinned mesh of a skeleton the game declares
static char *data_mesh(const data_api *api, const decl *mesh)
{
    const bool skinned = mesh->skin_kind == SKIN_MESH;
    if (mesh->skin_contract) return NULL;
    char *vertex = data_cs(api, skinned ? mesh->skin_vertex : mesh->fields.items[0].type);
    return vertex ? csharp_data_generic(skinned ? "global::PurrNet.Cheetah.SkinnedMesh" : "global::PurrNet.Cheetah.Mesh", vertex, NULL) : NULL;
}

// The C# of a checked type in a data struct, or NULL for one it has none of (an array of arrays, a type of the consumer's)
static char *data_cs(const data_api *api, const type t)
{
    const decl *d = t.decl;
    const bool optional = t.kind == TY_OPTIONAL || (t.kind == TY_STRUCT && d->optional_of);
    if (optional || t.kind == TY_ARRAY) {
        const type held = d->fields.items[0].type;
        return held.kind == TY_ARRAY ? NULL : csharp_data_holding(optional ? CSHARP_OPTIONAL : CSHARP_ARRAY, data_cs(api, held), NULL);
    }
    switch (t.kind) {
    case TY_ENTITY: return data_named(api, "Entity"); // An Entity<Enemy> too
    case TY_LOCAL_ENTITY: return data_named(api, "LocalEntity");
    case TY_LIST: return csharp_data_holding(CSHARP_LIST, data_cs(api, d->fields.items[0].type), NULL);
    case TY_SET: return csharp_data_holding(CSHARP_SET, data_cs(api, d->fields.items[0].type), NULL);
    case TY_GRID: return csharp_data_holding(d->dims == 2 ? CSHARP_GRID2 : CSHARP_GRID3, data_cs(api, d->fields.items[0].type), NULL);
    case TY_MAP: return csharp_data_holding(CSHARP_MAP, data_cs(api, d->fields.items[0].type), data_cs(api, d->fields.items[1].type));
    case TY_MESH: return data_mesh(api, d);
    case TY_STRUCT:
        if (d->callable) {
            csharp_data_call call = data_call(api, d);
            char *func = csharp_data_func(&call);
            csharp_data_call_free(&call);
            return func;
        }
        if (d->asset_ref_of) {
            char *model = data_mesh(api, d->asset_ref_of);
            if (d->asset_ref_geometry || !model) return model;
            if (api->target != CSHARP_GODOT) return csharp_data_generic("global::PurrNet.Cheetah.Asset", model, NULL);
            free(model);
            return NULL;
        }
        if (d->task_handle && d->task_value.kind != TY_VOID) {
            char *result = data_cs(api, d->task_value);
            return result ? csharp_data_generic("global::PurrNet.Cheetah.PurrTask", result, NULL) : NULL;
        }
        if (d->skin_kind == SKIN_MESH) return data_mesh(api, d);
        if (d->generic_of) return NULL; // A generic struct's, `Pair<int>`: C# has no declaration of it
        break;
    case TY_QUERY:
    case TY_FAILABLE: return NULL; // (A function's own `fails` is its Result: data_function)
    default: break;
    }
    return data_named(api, d ? full_name_of(d) : type_name(t));
}

static char *data_type_of(const program *prog, const type t, int *length, const csharp_target target)
{
    *length = t.kind == TY_ARRAY ? t.decl->array_length : 0;
    const data_api api = {prog, target};
    char *cs = data_cs(&api, t);
    return target == CSHARP_GODOT ? godot_type(cs) : cs;
}

// What a field's [Default(...)] says, from its declared default, as purr unity writes it from the default's bytes
// (unity_code.c, data_default): numbers, bools, vectors and colors that aren't zero; NULL for none
static const char *data_initial(const field *f)
{
    const type_kind kind = f->type.kind;
    if (kind == TY_LONG || kind == TY_DOUBLE || shared_whole_parts(kind)) return NULL;
    const shared_value v = shared_value_of(f->default_value, f->type);
    if (v.kind == SHARED_BOOL) return v.truth ? "true" : NULL;
    if (v.kind == SHARED_WHOLE) return v.whole ? shared_format("%d", (int)v.whole) : NULL;
    if (v.kind != SHARED_REAL && v.kind != SHARED_PARTS) return NULL;
    const double *numbers = v.kind == SHARED_REAL ? &v.real : v.parts;
    const int count = shared_parts(kind);
    bool zero = true;
    for (int i = 0; i < count; i++) zero = zero && numbers[i] == 0;
    if (zero) return NULL;
    sb out = {0};
    for (int i = 0; i < count; i++) {
        char number[40];
        csharp_data_float(number, sizeof number, (float)numbers[i]);
        sb_printf(&out, "%s%s", i ? ", " : "", number);
    }
    return out.data;
}

// Where a declaration is, as its summary names it: a package's file by its package, the others as given
static const char *data_file(const decl *d)
{
    const source *src = d->unit->src;
    if (!src->package) return src->path;
    const char *base = src->path;
    for (const char *p = src->path; *p; p++) {
        if (*p == '/' || *p == '\\') base = p + 1;
    }
    sb out = {0};
    sb_printf(&out, "the %s package's %s", src->package, base);
    return out.data;
}

// `public delegate void Name(ref T p0, U p1);` of a function's type with a `mut` parameter, which C#'s Func can't say;
// NULL for a type C# has none of here
static const char *delegate_of(const program *prog, const decl *callable, const char *name, const char *indent, const csharp_target target)
{
    const data_api api = {prog, target};
    csharp_data_call call = data_call(&api, callable);
    char *line = csharp_data_delegate(&call, name, indent);
    csharp_data_call_free(&call);
    if (target == CSHARP_GODOT) line = godot_type(line);
    if (!line) return NULL;
    sb kept = {0};
    sb_put(&kept, line);
    free(line);
    return kept.data;
}

// What C# can't have of a library is no fault of it, as the match may have it for itself. It's said where C# asks for it, in
// the words every language has (shared_api.h): the declaration that would be there is one the C# compiler refuses to use,
// `[Obsolete("Combat.Stats: C# can't have the method 'Alive'. Share a function that takes the value.", true)] `
static void put_refusal(const csharp_out *o, const char *indent, const decl *d, const shared_no *no)
{
    const char *said = shared_said(d, no);
    csharp_put(o, indent);
    csharp_put(o, "[global::System.Obsolete(\"");
    for (const char *c = said; *c; c++) {
        if (*c == '"' || *c == '\\') csharp_put(o, "\\");
        o->put(o->user, c, 1);
    }
    csharp_put(o, "\", true)] ");
}

// ...of a function or a method: whatever it's given, and what it gives where C# has that, so the reason is all that's said.
// `self` is what it takes first, NULL for one of an object's own
static void put_refused_call(const csharp_out *o, const program *prog, const decl *d, const char *self, const csharp_target target);
static const char *field_start(const program *prog, const field *f, csharp_target target, bool *unsaid);

// What code outside the match calls to send a command, which is `head` ("public void ") and all after: `Heal(int amount) =>
// ...`, with the entity `to`, "null" for none. A value that is no constant of C#'s where it's left out, a vector's for one,
// is null there and told from that. NULL where C# has no type for a value, which `no` says
static const char *command_line(const program *prog, const shared_api *api, const decl *d, const char *head, const char *to, const csharp_target target, shared_no *no)
{
    sb takes = {0}, values = {0}, line = {0};
    const csharp_out to_takes = {sb_out, &takes}, to_values = {sb_out, &values}, to_line = {sb_out, &line};
    const int needed = shared_values_needed(api, d);
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (f->hidden) continue;
        int length = 0;
        char *cs = data_type_of(prog, f->type, &length, target);
        if (!cs) {
            *no = shared_no_type(SHARED_CSHARP, f->at, shared_format("the value '" STR_FMT "'", STR_ARG(f->name)), f->type);
            return NULL;
        }
        bool unsaid = false;
        const char *start = i < needed ? NULL : field_start(prog, f, target, &unsaid);
        const bool constant = !start || f->type.kind == TY_BOOL || f->type.kind == TY_BYTE || f->type.kind == TY_INT || f->type.kind == TY_LONG
            || f->type.kind == TY_FLOAT || f->type.kind == TY_DOUBLE || f->type.kind == TY_STRING || f->type.kind == TY_ENUM;
        const bool held = f->type.kind == TY_LIST || f->type.kind == TY_SET || f->type.kind == TY_MAP || f->type.kind == TY_ARRAY;
        sb_printf(&takes, "%s%s%s ", takes.len ? ", " : "", cs, constant || held ? "" : "?");
        csharp_data_word(&to_takes, f->name.ptr, (size_t)f->name.len);
        if (i >= needed) sb_printf(&takes, " = %s", !constant ? "null" : start ? start : "default");
        sb_put(&values, values.len ? ", " : "");
        csharp_data_word(&to_values, f->name.ptr, (size_t)f->name.len);
        if (!constant) sb_printf(&values, " ?? %s", start);
        free(cs);
    }
    sb_put(&line, head);
    csharp_data_word(&to_line, d->name.ptr, (size_t)d->name.len);
    sb_printf(&line, "(%s) => global::PurrNet.Cheetah.Commands.Submit(\"%s\", %s, new object[] { %s });\n", takes.data ? takes.data : "", shared_whole_name(d), to, values.data ? values.data : "");
    return line.data;
}

static void put_refused_call(const csharp_out *o, const program *prog, const decl *d, const char *self, const csharp_target target)
{
    int length = 0;
    const bool gives = (d->kind == DECL_FUNCTION || d->kind == DECL_METHOD) && d->return_type.kind != TY_VOID && d->return_type.kind != TY_ERROR && !d->is_async;
    char *cs = gives ? data_type_of(prog, d->return_type, &length, target) : NULL;
    csharp_put(o, self ? "public static " : "public ");
    csharp_put(o, cs ? cs : "object");
    csharp_put(o, " ");
    free(cs);
    csharp_data_word(o, d->name.ptr, (size_t)d->name.len);
    csharp_put(o, "(");
    if (self) csharp_put(o, self);
    csharp_put(o, "params object[] given) => default;\n");
}

// ...where no declaration can have its name either, a comment for whoever looks for it
static void put_refusal_note(const csharp_out *o, const char *indent, const decl *d, const shared_no *no)
{
    csharp_put(o, indent);
    csharp_put(o, "// ");
    csharp_put(o, shared_said(d, no));
    csharp_put(o, "\n");
}

static const char *field_named(const field *f)
{
    return shared_format("the field '" STR_FMT "'", STR_ARG(f->name));
}

static void put_data_struct(const csharp_out *o, const program *prog, const decl *d, const csharp_target target)
{
    sb nested = {0};
    const int most = d->fields.count + (d->local_part ? d->local_part->fields.count : 0);
    csharp_data_field *fields = arena_alloc(sizeof *fields * (size_t)(most + 1));
    int count = 0;
    for (int local = 0; local < 2; local++) { // The match's fields, then the local part's, as a schema has them
        const decl *part = local ? d->local_part : d;
        for (int i = 0; part && i < part->fields.count; i++) {
            const field *f = &part->fields.items[i];
            if (f->hidden || (!local && f->is_local)) continue;
            int length = 0;
            char *cs = data_type_of(prog, f->type, &length, target);
            if (!cs && f->type.kind == TY_STRUCT && f->type.decl->callable && f->type.decl->call_mut) {
                // A function with a `mut` parameter: a delegate of the struct's, `CoverageFunction`
                sb name = {0};
                sb_printf(&name, "%c" STR_FMT "Function", (char)(f->name.ptr[0] & ~0x20), f->name.len - 1, f->name.ptr + 1);
                const char *line = delegate_of(prog, f->type.decl, name.data, "        ", target);
                if (line) {
                    sb_put(&nested, line);
                    cs = malloc_copy(name.data);
                }
            }
            if (!cs || (target == CSHARP_GODOT && str_eq(d->name, f->name))) { // Said in put_refused_parts
                free(cs);
                continue;
            }
            fields[count++] = (csharp_data_field){
                .name = text_of(f->name),
                .cs = cs,
                .length = length,
                .doc = local ? NULL : outline_member_doc(d, f->at),
                .initial = data_initial(f),
                .local = local == 1,
            };
        }
    }
    const char *kind = data_kind(d);
    const bool scene = strcmp(kind, "scene") == 0; // purr unity's summaries are of the other kinds
    const csharp_data_struct s = {
        .name = full_name_of(d),
        .kind = kind,
        .local = d->is_local,
        .doc = scene ? NULL : outline_doc(d->unit->src, d->at, false),
        .file = scene ? NULL : data_file(d),
        .fields = fields,
        .field_count = count,
        .nested = nested.data,
    };
    csharp_data_put_struct(o, &s);
    for (int i = 0; i < count; i++) free((char *)fields[i].cs);
}

static void put_data_enum(const csharp_out *o, const decl *d)
{
    const char *name = full_name_of(d);
    const char *dot = strrchr(name, '.');
    sb ns = {0}, cs = {0};
    const csharp_out to_ns = {sb_out, &ns}, to_cs = {sb_out, &cs};
    for (const char *part = name; dot && part < dot + 1;) {
        const char *next = strchr(part, '.');
        if (ns.len) csharp_put(&to_ns, ".");
        csharp_data_word(&to_ns, part, (size_t)(next - part));
        part = next + 1;
    }
    csharp_data_word(&to_cs, dot ? dot + 1 : name, strlen(dot ? dot + 1 : name));
    const int count = d->members.count;
    const char **ids = arena_alloc(sizeof *ids * (size_t)(count + 1));
    const char **docs = arena_alloc(sizeof *docs * (size_t)(count + 1));
    int *values = arena_alloc(sizeof *values * (size_t)(count + 1));
    bool any = false;
    for (int k = 0; k < count; k++) {
        const enum_member *m = &d->members.items[k];
        // A data type's member 0 is "no <type>" (parser.c, parse_data_shape), which has no C# name: `default` is it
        if (memchr(m->name.ptr, ' ', (size_t)m->name.len)) {
            ids[k] = NULL;
            values[k] = 0;
            docs[k] = NULL;
            continue;
        }
        sb id = {0};
        const csharp_out to_id = {sb_out, &id};
        csharp_data_word(&to_id, m->name.ptr, (size_t)m->name.len);
        ids[k] = id.data;
        values[k] = (int)m->number;
        docs[k] = outline_member_doc(d, m->at);
        any = any || docs[k];
    }
    const csharp_data_enum e = {
        .name = name,
        .ns = ns.len ? ns.data : NULL,
        .cs = cs.data,
        .doc = outline_doc(d->unit->src, d->at, false),
        .file = data_file(d),
        .count = count,
        .ids = ids,
        .values = values,
        .docs = any ? docs : NULL,
        .size = d->width,
        .flags = d->is_flags,
    };
    csharp_data_put_enum(o, &e);
}

// A delegate of a function's type with a `mut` parameter, which C#'s Func can't say, for parameter `p` of function `d`:
// `public delegate void BurstInitialize(ref Particle p0, ref Random p1);` into `delegates`, its name returned; NULL for
// a type C# has none of
static const char *data_delegate(const program *prog, const decl *d, const param *p, sb *delegates, const csharp_target target)
{
    sb name = {0};
    sb_printf(&name, STR_FMT "%c" STR_FMT, STR_ARG(d->name), p->name.len ? (char)(p->name.ptr[0] & ~0x20) : 'F',
              p->name.len ? p->name.len - 1 : 0, p->name.len ? p->name.ptr + 1 : "");
    const char *line = delegate_of(prog, p->type.decl, name.data, "        ", target);
    if (!line) return NULL;
    if (!delegates->data || !strstr(delegates->data, line)) sb_put(delegates, line);
    return name.data;
}

// Where the node of a component is: beside its struct, and for one of no namespace, whose struct has its name there, where
// Unity has the scripts of its own
static char *node_space(const decl *d)
{
    return d->unit->ns.len ? csharp_data_full("PurrNet.Cheetah.Game", text_of(d->unit->ns)) : malloc_copy("PurrNet.Cheetah.Authoring");
}

// The class of a component's node, global::PurrNet.Cheetah.Game.Duel.DuelPlayer; NULL for another type, or one with none
static const char *node_class_of(const shared_api *nodes, const type t)
{
    const shared *s = t.kind == TY_COMPONENT && t.decl ? shared_of(nodes, t.decl) : NULL;
    if (!s || !s->node || s->no.why) return NULL;
    char *space = node_space(t.decl);
    const char *name = shared_format("global::%s.%s", space, s->node);
    free(space);
    return name;
}

static shared_no unsupported_type(const decl *d, const param *p, const type t)
{
    return shared_no_type(SHARED_CSHARP, p ? p->at : d->at, p ? shared_format("the parameter '" STR_FMT "'", STR_ARG(p->name)) : "what it gives", t);
}

// What a parameter that is left out is, as a constant of its C# type `cs`: what whoever writes a call is shown. `default`
// where C# has no constant of it, a vector's for one: the library's own is what the call gets either way
static const char *left_out(const param *p, const char *cs)
{
    const shared_value v = shared_value_of(p->default_value, p->type);
    char number[40];
    switch (v.kind) {
    case SHARED_BOOL: return v.truth ? "true" : "false";
    case SHARED_WHOLE: return shared_format("%lld", (long long)v.whole);
    case SHARED_REAL:
        if (p->type.kind == TY_FLOAT) csharp_data_float(number, sizeof number, (float)v.real);
        else snprintf(number, sizeof number, "%.17g", v.real);
        return shared_format("%s", number);
    case SHARED_TEXT: return shared_format("\"" STR_FMT "\"", STR_ARG(v.text));
    case SHARED_MEMBER: {
        sb member = {0};
        sb_printf(&member, "%s.", cs);
        const csharp_out to = {sb_out, &member};
        csharp_data_word(&to, v.member->name.ptr, (size_t)v.member->name.len);
        return member.data;
    }
    default: return "default";
    }
}

// A function's C# declaration, or NULL where a parameter or its result has no C# here, which `no` says; the delegates its
// parameters take go into `delegates`. With `nodes`, the one that takes a component's node, which isn't `ref` for a `mut`
// one, as every variable has the same node
static const char *data_function(const program *prog, const decl *d, sb *delegates, const csharp_target target, const shared_api *nodes, sb *signature, shared_no *no)
{
    int length = 0;
    const char *result = "void";
    if (d->return_type.kind != TY_VOID) {
        char *cs = data_type_of(prog, d->return_type, &length, target);
        if (!cs) {
            *no = unsupported_type(d, NULL, d->return_type);
            return NULL;
        }
        result = text_of(str_from(cs));
        free(cs);
    }
    if (d->fails.kind != TY_VOID && d->fails.kind != TY_ERROR) {
        char *error = data_type_of(prog, d->fails, &length, target);
        if (!error) {
            *no = unsupported_type(d, NULL, d->fails);
            return NULL;
        }
        sb failable = {0};
        if (strcmp(result, "void") == 0) sb_printf(&failable, "global::PurrNet.Cheetah.Result<%s>", error);
        else sb_printf(&failable, "global::PurrNet.Cheetah.Result<%s, %s>", result, error);
        free(error);
        result = failable.data;
    }
    if (d->is_async) {
        sb task = {0};
        if (strcmp(result, "void") == 0) sb_put(&task, "global::PurrNet.Cheetah.PurrTask");
        else sb_printf(&task, "global::PurrNet.Cheetah.PurrTask<%s>", result);
        result = task.data;
    }
    sb line = {0};
    const csharp_out to_line = {sb_out, &line};
    sb_printf(&line, "        public static %s ", result);
    csharp_data_word(&to_line, d->name.ptr, (size_t)d->name.len);
    sb_put(&line, "(");
    if (signature) sb_putn(signature, d->name.ptr, (size_t)d->name.len);
    for (int k = 0; k < d->params.count; k++) {
        const param *p = &d->params.items[k];
        const bool delegate = p->type.kind == TY_STRUCT && p->type.decl->callable && p->type.decl->call_mut;
        const char *own = delegate ? data_delegate(prog, d, p, delegates, target) : NULL;
        const char *node = nodes && !p->is_out ? node_class_of(nodes, p->type) : NULL;
        if (node) own = node;
        char *cs = own ? malloc_copy(own) : delegate ? NULL : data_type_of(prog, p->type, &length, target);
        if (!cs) {
            *no = unsupported_type(d, p, p->type);
            return NULL;
        }
        sb_printf(&line, "%s%s%s ", k ? ", " : "", p->is_out ? "out " : p->mode == PARAM_MUT && !node ? "ref " : "", cs);
        if (signature) sb_printf(signature, "|%s%s", p->is_out || p->mode == PARAM_MUT ? "&" : "", cs);
        csharp_data_word(&to_line, p->name.ptr, (size_t)p->name.len);
        if (p->default_text.len) sb_printf(&line, " = %s", left_out(p, cs));
        free(cs);
    }
    // Its body, as a built-in's: a function of the game's Purr is the simulation's too (PLAIN_BODY, above)
    sb_printf(&line, ") => throw global::PurrNet.Cheetah.PlainCSharp.Simulated(\"%s%s" STR_FMT "\");\n",
              d->unit->ns.len ? text_of(d->unit->ns) : "", d->unit->ns.len ? "." : "", STR_ARG(d->name));
    return line.data;
}

// Whether it takes a component that has a node, which it doesn't make itself (`out`)
static bool takes_node(const decl *d, const shared_api *nodes)
{
    for (int i = 0; nodes && i < d->params.count; i++)
        if (!d->params.items[i].is_out && node_class_of(nodes, d->params.items[i].type)) return true;
    return false;
}

static bool exported_function(const decl *d, const csharp_target target)
{
    if (!given(d) || d->is_operator) return false;
    if (shared_is_command(d)) return target != CSHARP_STANDALONE && d->unit->src->authored && !d->generic_of; // (Of a component's, no more than which it is: put_data_functions)
    if (target == CSHARP_STANDALONE) return d->kind == DECL_FUNCTION;
    return (d->kind == DECL_FUNCTION || d->kind == DECL_GENERIC) && d->unit->src->authored && !d->generic_of;
}

// A namespace's functions, in its class: the statics of `PurrNet.Cheetah.Game.Box3D.Box3D` (or of the namespace's struct of its
// last name), `PurrNet.Cheetah.Game.Functions` for the global namespace's
static void put_data_functions(const csharp_out *o, const program *prog, const str ns, const csharp_target target, const shared_api *nodes, const shared_api *commands)
{
    const char *space = ns.len ? text_of(ns) : "";
    const char *dot = strrchr(space, '.');
    const char *last = ns.len ? dot ? dot + 1 : space : "Functions";
    // A struct of the namespace's that has the class's name takes its functions as statics
    const decl *structure = NULL;
    for (int i = 0; i < prog->decls.count && !structure; i++) {
        const decl *d = prog->decls.items[i];
        if (!given(d) || !str_eq(d->unit->ns, ns) || !str_eq_c(d->name, last)) continue;
        if (data_kind(d)) structure = d;
        else if (target != CSHARP_STANDALONE && d->kind == DECL_ENUM) { // The enum is there, and the functions have no class
            const shared_no no = {shared_format("C# can't have the functions of a namespace beside its enum '%s'", last), "rename the enum", d->at, false};
            put_refusal_note(o, "", d, &no);
            return;
        }
    }
    char *full = csharp_data_full("PurrNet.Cheetah.Game", space);
    csharp_put(o, "namespace ");
    csharp_put(o, ns.len ? full : "PurrNet.Cheetah.Game");
    free(full);
    csharp_put(o, "\n{\n");
    csharp_put(o, structure ? "    public partial struct " : "    public static partial class ");
    csharp_data_word(o, last, strlen(last));
    csharp_put(o, "\n    {\n");
    sb delegates = {0};
    VEC(const char *) signatures = {0};
    VEC(const char *) refused = {0};
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        if (!exported_function(d, target) || !str_eq(d->unit->ns, ns)) continue;
        const bool command = shared_is_command(d);
        if (command && shared_of(commands, d)->on.count) continue; // Its components have it
        shared_no no = {0};
        if (target != CSHARP_STANDALONE && str_eq_c(d->name, last)) no = shared_no_beside(SHARED_CSHARP, d, *space ? space : last);
        for (int k = 0; target != CSHARP_STANDALONE && structure && k < structure->fields.count; k++) {
            const field *f = &structure->fields.items[k];
            if (f->hidden || !str_eq(f->name, d->name)) continue;
            no = shared_no_twin(SHARED_CSHARP, d, text_of(d->name));
            no.fix = shared_format("give each its own: the struct '%s' has a field of it, and the namespace's functions with that", last);
        }
        if (no.why) {
            put_refusal_note(o, "        ", d, &no);
            continue;
        }
        const size_t had = delegates.len;
        sb signature = {0};
        const char *line = NULL;
        if (d->kind == DECL_GENERIC) no = shared_no_generic(SHARED_CSHARP, d);
        else if (command) {
            no = shared_no_entity(SHARED_CSHARP, d);
            if (!no.why) line = command_line(prog, commands, d, "        public static void ", "null", target, &no);
        } else line = data_function(prog, d, &delegates, target, NULL, d->shares_name && target != CSHARP_STANDALONE ? &signature : NULL, &no);
        // Array lengths and typed entity constraints disappear from a C# signature.
        if (line && signature.data) {
            for (int k = 0; k < signatures.count; k++) {
                if (strcmp(signatures.items[k], signature.data) == 0)
                    no = (shared_no){shared_format("C# can't have two of the name '" STR_FMT "' that take the same types there", STR_ARG(d->name)), "give each its own", d->at, false};
            }
            if (no.why) { // The one before is there
                put_refusal_note(o, "        ", d, &no);
                delegates.len = had;
                continue;
            }
            vec_push(signatures, signature.data);
        }
        if (delegates.len > had) csharp_put(o, delegates.data + had);
        if (!line && target == CSHARP_STANDALONE) {
            put_refusal_note(o, "        ", d, &no);
            continue;
        }
        if (!line) { // Once for all of a name's
            const char *name = text_of(d->name);
            bool said = false;
            for (int k = 0; k < refused.count && !said; k++) said = strcmp(refused.items[k], name) == 0;
            if (said) continue;
            vec_push(refused, name);
            put_refusal(o, "        ", d, &no);
            put_refused_call(o, prog, d, "", target);
            continue;
        }
        csharp_data_summary(o, "        ", outline_doc(d->unit->src, d->at, false), NULL);
        csharp_put(o, line);
        if (!takes_node(d, nodes)) continue;
        const char *of_node = data_function(prog, d, &delegates, target, nodes, NULL, &no);
        csharp_data_summary(o, "        ", outline_doc(d->unit->src, d->at, false), NULL);
        csharp_put(o, of_node);
    }
    csharp_put(o, "    }\n}\n");
}

// Each field of a type that C# has none of its type for, or whose name is `type`, that of the C# that would have it
static void put_refused_fields(const csharp_out *o, const program *prog, const decl *d, const char *type, const csharp_target target)
{
    for (int local = 0; local < 2; local++) {
        const decl *part = local ? d->local_part : d;
        for (int i = 0; part && i < part->fields.count; i++) {
            const field *f = &part->fields.items[i];
            if (f->hidden || (!local && f->is_local)) continue;
            if (str_eq_c(f->name, type)) { // Unity's has it with an underscore after (unity_names.h)
                const shared_no no = {shared_format("C# can't have %s in a type of that name", field_named(f)), "rename one of them", f->at, false};
                if (target == CSHARP_GODOT) put_refusal_note(o, "        ", d, &no);
                continue;
            }
            if (f->native) continue;
            int length = 0;
            char *cs = data_type_of(prog, f->type, &length, target);
            const bool has = cs || (f->type.kind == TY_STRUCT && f->type.decl->callable && f->type.decl->call_mut && delegate_of(prog, f->type.decl, "Check", "", target));
            free(cs);
            if (has) continue;
            const shared_no no = shared_no_type(SHARED_CSHARP, f->at, field_named(f), f->type);
            put_refusal(o, "        ", d, &no);
            csharp_put(o, "public object ");
            csharp_data_word(o, f->name.ptr, (size_t)f->name.len);
            csharp_put(o, " => null;\n");
        }
    }
}

// ...and each method, once for all of a name's, which takes `self` first as put_refused_call has it
static void put_refused_methods(const csharp_out *o, const program *prog, const decl *d, const char *self, const csharp_target target)
{
    const int methods = d->kind != DECL_STRUCT && d->kind != DECL_COMPONENT ? 0 : d->methods.count + d->generic_methods.count;
    for (int i = 0; i < methods; i++) {
        const decl *m = i < d->methods.count ? d->methods.items[i] : d->generic_methods.items[i - d->methods.count];
        bool said = m->builtin || m->is_operator || m->generic_of;
        for (int k = 0; k < i && !said; k++) said = str_eq((k < d->methods.count ? d->methods.items[k] : d->generic_methods.items[k - d->methods.count])->name, m->name);
        if (said) continue;
        const shared_no no = shared_no_method(SHARED_CSHARP, m);
        put_refusal(o, "        ", d, &no);
        put_refused_call(o, prog, m, self, target);
    }
}

// What C# goes without of a library's type: each field of a type C# has none of, in a part of its struct, and each method,
// as an extension of it, which gives way to one the game's C# has of the name. A generic one is there by its name alone
static void put_refused_parts(const csharp_out *o, const program *prog, const decl *d, const csharp_target target)
{
    if (!given(d) || !d->unit->src->authored || d->generic_of || (target != CSHARP_GODOT && !d->unit->ns.len)) return;
    const bool generic = d->kind == DECL_GENERIC_STRUCT;
    if (!generic && !data_kind(d)) return;
    sb parts = {0}, calls = {0}, self = {0};
    const csharp_out to = {sb_out, &parts}, to_calls = {sb_out, &calls}, to_self = {sb_out, &self};
    csharp_put(&to_self, "this ");
    csharp_data_word(&to_self, d->name.ptr, (size_t)d->name.len);
    csharp_put(&to_self, " self, ");
    if (!generic) {
        put_refused_fields(&to, prog, d, text_of(d->name), target);
        put_refused_methods(&to_calls, prog, d, self.data, target);
    }
    if (!parts.len && !calls.len && !generic) return;
    char *space = csharp_data_full("PurrNet.Cheetah.Game", d->unit->ns.len ? text_of(d->unit->ns) : "");
    csharp_put(o, "namespace ");
    csharp_put(o, space);
    free(space);
    csharp_put(o, "\n{\n");
    if (generic) {
        const shared_no no = shared_no_generic(SHARED_CSHARP, d);
        put_refusal(o, "    ", d, &no);
        csharp_put(o, "public struct ");
    } else if (parts.len) csharp_put(o, "    public partial struct ");
    if (generic || parts.len) {
        csharp_data_word(o, d->name.ptr, (size_t)d->name.len);
        for (int i = 0; generic && i < d->type_params.count; i++) csharp_put(o, shared_format("%sT%d%s", i ? ", " : "<", i, i + 1 < d->type_params.count ? "" : ">"));
        csharp_put(o, "\n    {\n");
        if (parts.len) csharp_put(o, parts.data);
        csharp_put(o, "    }\n");
    }
    if (calls.len) {
        csharp_put(o, shared_format("    public static class " STR_FMT "_Without\n    {\n", STR_ARG(d->name)));
        csharp_put(o, calls.data);
        csharp_put(o, "    }\n");
    }
    csharp_put(o, "}\n");
}

// ---------------------------------------------------------------------------
// Godot's nodes: each component of the game's files as a script of its own that a scene's node has, beside its struct

// What a field starts as in Purr and wouldn't in C#: `2f`, `new global::Godot.Vector3(0f, 1f, 0f)`, a struct with each of its
// fields that does. NULL for none; `*unsaid` where it's worked out in a way no other language is told
static const char *field_start(const program *prog, const field *f, const csharp_target target, bool *unsaid)
{
    int length = 0;
    const type t = f->type;
    char *made = data_type_of(prog, t, &length, target);
    if (!made) return NULL;
    const char *cs = str_to_cstr(str_from(made));
    free(made);
    const shared_value v = shared_value_of(f->default_value, t);
    *unsaid = v.kind == SHARED_UNSAID;
    sb out = {0};
    const csharp_out to = {sb_out, &out};
    char number[40];
    switch (v.kind) {
    case SHARED_UNSAID: return NULL;
    case SHARED_BOOL: return v.truth ? "true" : NULL;
    case SHARED_WHOLE: return v.whole ? shared_format("%lld", (long long)v.whole) : NULL;
    case SHARED_REAL:
        if (v.real == 0) return NULL;
        if (t.kind == TY_FLOAT) csharp_data_float(number, sizeof number, (float)v.real);
        else snprintf(number, sizeof number, "%.17g", v.real);
        return shared_format("%s", number);
    case SHARED_TEXT: return shared_format("\"" STR_FMT "\"", STR_ARG(v.text));
    case SHARED_MEMBER:
        sb_printf(&out, "%s.", cs);
        csharp_data_word(&to, v.member->name.ptr, (size_t)v.member->name.len);
        return out.data;
    case SHARED_PARTS:
        sb_printf(&out, "new %s(", cs);
        for (int i = 0; i < shared_parts(t.kind); i++) {
            csharp_data_float(number, sizeof number, (float)v.parts[i]);
            if (shared_whole_parts(t.kind)) snprintf(number, sizeof number, "%d", (int)v.parts[i]);
            sb_printf(&out, "%s%s", i ? ", " : "", number);
        }
        sb_put(&out, ")");
        return out.data;
    default: break;
    }
    if (t.kind == TY_STRING) return "\"\"";
    if (t.kind == TY_LIST || t.kind == TY_SET || t.kind == TY_MAP) return "new()"; // C#'s start as null, and Purr's never are
    if (t.kind != TY_STRUCT || !data_kind(t.decl)) return NULL;
    for (int i = 0; i < t.decl->fields.count; i++) {
        const field *inner = &t.decl->fields.items[i];
        bool no = false;
        const char *start = inner->hidden || inner->is_local || str_eq(inner->name, t.decl->name) ? NULL : field_start(prog, inner, target, &no);
        if (!start) continue;
        sb_put(&out, out.len ? ", " : "");
        csharp_data_word(&to, inner->name.ptr, (size_t)inner->name.len);
        sb_printf(&out, " = %s", start);
    }
    return out.len ? shared_format("new %s { %s }", cs, out.data) : NULL;
}

// What Godot's Inspector has for a type: a Node for an Entity, a number for a player, and its own collections
static const char *inspected_type(const program *prog, const type t)
{
    if (t.kind == TY_ENTITY) return "global::Godot.Node";
    if (t.kind == TY_PLAYER) return "int";
    if (t.kind == TY_LIST) return shared_format("global::Godot.Collections.Array<%s>", inspected_type(prog, shared_item(t, 0)));
    if (t.kind == TY_MAP) return shared_format("global::Godot.Collections.Dictionary<%s, %s>", inspected_type(prog, shared_item(t, 0)), inspected_type(prog, shared_item(t, 1)));
    int length = 0;
    char *cs = data_type_of(prog, t, &length, CSHARP_GODOT);
    const char *out = str_to_cstr(str_from(cs));
    free(cs);
    return out;
}

// The Inspector's property `name` of a field that Godot has no [Export] for, or one of a struct's: `at` is the field. Godot takes
// what one starts as from the variable that its `get` gives, and saves in a scene what isn't that
static void put_inspected(const csharp_out *o, const program *prog, const type t, const char *at, const char *name, const char *start)
{
    const char *has = inspected_type(prog, t);
    type item = t;
    while (item.kind == TY_LIST) item = shared_item(item, 0);
    const bool list = t.kind == TY_LIST || t.kind == TY_MAP;
    if (item.kind == TY_ENTITY) { // Which entity each is, the build says
        csharp_put(o, shared_format("        [global::Godot.Export] public %s %s%s;\n", has, name, list ? " = new()" : ""));
        return;
    }
    csharp_put(o, shared_format("        [global::Godot.Export] public %s %s { get { %sreturn _%s; } set { ", has, name,
        list ? "" : shared_format("_%s = %s; ", name, t.kind == TY_PLAYER ? shared_format("(int)%s.Id", at) : at), name));
    if (list) {
        int length = 0;
        char *cs = data_type_of(prog, t, &length, CSHARP_GODOT);
        csharp_put(o, shared_format("_%s = value ?? new(); %s = global::PurrNet.Cheetah.PurrInspector.Taken<%s>(global::Godot.Variant.From(_%s));", name, at, cs, name));
        free(cs);
    } else csharp_put(o, t.kind == TY_PLAYER ? shared_format("%s = new global::PurrNet.Cheetah.PlayerID((ulong)value);", at) : shared_format("%s = value;", at));
    csharp_put(o, shared_format(" } }\n        private %s _%s%s;\n", has, name, list ? " = new()" : start ? shared_format(" = %s", start) : ""));
}

// ...of each field of a struct, in a group named for it, and what's in a struct inside it in one under that
static void put_inspected_struct(const csharp_out *o, const program *prog, const shared *s, const decl *d, const char *at, const char *name, const bool inside)
{
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        bool unsaid = false;
        if (f->hidden || f->is_local || str_eq(d->name, f->name)) continue;
        const char *start = field_start(prog, f, CSHARP_GODOT, &unsaid);
        if (unsaid) continue;
        sb field_at = {0}, parts = {0};
        const csharp_out to_at = {sb_out, &field_at}, to_parts = {sb_out, &parts};
        sb_printf(&field_at, "%s.", at);
        csharp_data_word(&to_at, f->name.ptr, (size_t)f->name.len);
        const char *called = shared_format("%s__" STR_FMT, name, STR_ARG(f->name));
        if (f->type.kind == TY_STRUCT && data_kind(f->type.decl)) {
            put_inspected_struct(&to_parts, prog, s, f->type.decl, field_at.data, called, true);
            if (parts.len && !inside) csharp_put(o, shared_format("        [global::Godot.ExportSubgroup(\"%s\", \"%s__\")]\n", shared_title(f->name), called));
            if (parts.len) csharp_put(o, parts.data);
        } else if (shared_can_export(f->type, false) && shared_inspected(s->d, called) && shared_inspected(s->d, shared_format("_%s", called)))
            put_inspected(o, prog, f->type, field_at.data, called, start);
    }
}

static void put_node_field(const csharp_out *o, const program *prog, const shared_api *nodes, const shared *s, const field *f, const bool local)
{
    int length = 0;
    char *cs = data_type_of(prog, f->type, &length, CSHARP_GODOT);
    if (!cs || str_eq_c(f->name, s->node)) { // put_refused_fields says it
        free(cs);
        return;
    }
    if (!shared_name_free(nodes, s, f->name)) { // Godot would have the field for the node's own `name`, and an object isn't told to it
        free(cs);
        const shared_no no = {shared_format("Godot's nodes have '" STR_FMT "' for themselves", STR_ARG(f->name)), "rename the field", f->at, false};
        put_refusal(o, "        ", s->d, &no);
        csharp_put(o, "public object ");
        csharp_data_word(o, f->name.ptr, (size_t)f->name.len);
        csharp_put(o, " => null;\n");
        return;
    }
    bool unsaid = false;
    const char *start = field_start(prog, f, CSHARP_GODOT, &unsaid);
    const bool held = f->type.kind == TY_ENTITY || f->type.kind == TY_PLAYER || f->type.kind == TY_LIST || f->type.kind == TY_MAP; // (Godot has no field of these)
    const bool own = !local && !unsaid && !held && shared_can_export(f->type, true);
    sb word = {0}, set = {0};
    const csharp_out to_word = {sb_out, &word}, to_set = {sb_out, &set};
    csharp_data_word(&to_word, f->name.ptr, (size_t)f->name.len);
    const char *called = shared_format(STR_FMT "_", STR_ARG(f->name));
    if (!local && f->type.kind == TY_STRUCT && data_kind(f->type.decl)) {
        const char *name = str_to_cstr(f->name);
        sb parts = {0};
        const csharp_out to_parts = {sb_out, &parts};
        put_inspected_struct(&to_parts, prog, s, f->type.decl, word.data, name, false);
        if (parts.len) sb_printf(&set, "        [global::Godot.ExportGroup(\"%s\", \"%s__\")]\n%s", shared_title(f->name), name, parts.data);
    } else if (!local && held && shared_can_export(f->type, true) && shared_inspected(s->d, called) && shared_inspected(s->d, shared_format("_%s", called)))
        put_inspected(&to_set, prog, f->type, word.data, called, start);
    csharp_data_summary(o, "        ", outline_member_doc(s->d, f->at),
        local ? "This machine's alone: the match and the other players don't have it." : own || set.len ? NULL : "The Inspector has none of it: simulated code sets it.");
    csharp_put(o, "        ");
    if (local) csharp_put(o, "[global::PurrNet.Cheetah.Local] ");
    if (length) csharp_put(o, shared_format("[global::PurrNet.Cheetah.Length(%d)] ", length));
    if (own) csharp_put(o, "[global::Godot.Export] ");
    csharp_put(o, shared_format("public %s %s", cs, word.data));
    free(cs);
    if (start) csharp_put(o, shared_format(" = %s", start));
    csharp_put(o, ";\n");
    if (set.len) csharp_put(o, set.data);
}

// The commands a component's entity is sent, as its node's methods
static void put_node_commands(const csharp_out *o, const program *prog, const shared_api *nodes, const shared *s)
{
    shared of = {.d = s->d, .space = s->space, .called = s->called, .node = s->node};
    shared_find_members(nodes, &of);
    for (int i = 0; i < of.members.count; i++) {
        const decl *d = of.members.items[i].of->d;
        shared_no no = {0};
        const char *line = command_line(prog, nodes, d, "        public void ", "((global::PurrNet.Cheetah.ISimulatedNode)this).Entity", CSHARP_GODOT, &no);
        if (line) {
            csharp_data_summary(o, "        ", outline_doc(d->unit->src, d->at, false), NULL);
            csharp_put(o, shared_format("        [global::PurrNet.Cheetah.PurrCommand(\"%s\")]\n", shared_whole_name(d))); // (What simulated C# calls: Lowerer.Godot.Components.cs)
            csharp_put(o, line);
        } else {
            put_refusal(o, "        ", d, &no);
            put_refused_call(o, prog, d, NULL, CSHARP_GODOT);
        }
    }
    for (int i = 0; i < of.without.count; i++) put_refusal_note(o, "        ", of.without.items[i].of, &of.without.items[i].no);
}

static const char *put_node(const program *prog, const shared_api *nodes, const shared *s)
{
    sb fields = {0}, out = {0};
    const csharp_out to_fields = {sb_out, &fields}, o = {sb_out, &out};
    for (int local = 0; local < 2; local++) {
        const decl *part = local ? s->d->local_part : s->d;
        for (int i = 0; part && i < part->fields.count; i++) {
            const field *f = &part->fields.items[i];
            if (!f->hidden && (local || !f->is_local)) put_node_field(&to_fields, prog, nodes, s, f, local);
        }
    }
    put_refused_fields(&to_fields, prog, s->d, s->node, CSHARP_GODOT);
    put_refused_methods(&to_fields, prog, s->d, NULL, CSHARP_GODOT);
    put_node_commands(&to_fields, prog, nodes, s);
    char *space = node_space(s->d);
    csharp_put(&o, "#pragma warning disable\nnamespace ");
    csharp_put(&o, space);
    free(space);
    csharp_put(&o, "\n{\n");
    csharp_data_summary(&o, "    ", outline_doc(s->d->unit->src, s->d->at, false),
        shared_format("The node of Purr's component %s, declared in %s.", shared_whole_name(s->d), data_file(s->d)));
    csharp_put(&o, shared_format("    [global::Godot.GlobalClass, global::Godot.Icon(\"res://addons/purr/icons/SimulatedComponent.svg\"), global::PurrNet.Cheetah.PurrNode(\"%s\")]\n"
        "    public partial class %s : global::PurrNet.Cheetah.SimulatedComponent\n    {\n", shared_whole_name(s->d), s->node));
    if (fields.len) csharp_put(&o, fields.data);
    csharp_put(&o, "    }\n}\n");
    return out.data;
}

void csharp_node_texts(const shared_api *nodes, shared_texts *out)
{
    for (int i = 0; i < nodes->all.count; i++) {
        const shared *s = &nodes->all.items[i];
        if (s->node && !s->no.why) vec_push(*out, ((shared_text){shared_node_file(s->d, true), put_node(nodes->prog, nodes, s)}));
    }
}

// Where one that Godot can't have would be, the reason of it
static void put_refused_nodes(const csharp_out *o, const shared_api *nodes)
{
    for (int i = 0; nodes && i < nodes->all.count; i++) {
        const shared *s = &nodes->all.items[i];
        if (!s->node || !s->no.why) continue;
        char *space = node_space(s->d);
        csharp_put(o, shared_format("namespace %s\n{\n", space));
        free(space);
        put_refusal(o, "    ", s->d, &s->no);
        csharp_put(o, shared_format("public class %s { }\n}\n", s->node));
    }
}

void csharp_data_print(const program *prog, sb *out, const csharp_target target, const shared_api *nodes)
{
    const csharp_out o = {sb_out, out};
    if (target != CSHARP_UNITY_HELPERS) {
        csharp_put(&o, "// <auto-generated>\n// What Purr files declare, as C# for game C# outside Unity: written by `purrc --csharp-data` "
                       "(csharp_data.h).\n// </auto-generated>\n#pragma warning disable\n");
        for (int i = 0; i < prog->decls.count; i++) {
            const decl *d = prog->decls.items[i];
            if (!given(d) || (target == CSHARP_GODOT && !d->unit->src->authored)) continue;
            if (d->kind == DECL_ENUM) put_data_enum(&o, d);
            else if (shared_is_command(d) && target != CSHARP_STANDALONE) continue; // Called as a method, never sent as an event's struct is
            else if (data_kind(d)) put_data_struct(&o, prog, d, target);
        }
    }
    for (int i = 0; target != CSHARP_STANDALONE && i < prog->decls.count; i++) put_refused_parts(&o, prog, prog->decls.items[i], target);
    // Each namespace's functions, in the order they're first declared, with the commands that no entity is sent
    shared_api commands = {0};
    shared_find(&commands, prog, SHARED_CSHARP, NULL);
    VEC(str) spaces = {0};
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        if (!exported_function(d, target) || (shared_is_command(d) && shared_of(&commands, d)->on.count)) continue;
        bool seen = false;
        for (int k = 0; k < spaces.count && !seen; k++) seen = str_eq(spaces.items[k], d->unit->ns);
        if (seen) continue;
        vec_push(spaces, d->unit->ns);
        put_data_functions(&o, prog, d->unit->ns, target, nodes, &commands);
    }
    put_refused_nodes(&o, nodes);
}
