#include "schedule_text.h"
#include "compile.h"
#include "say.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "builtins.h"
#include "constant_lists.h"
#include "csharp_api.h"
#include "tweaks.h"
#include "asset_cache.h"
#include "asset_files.h"
#include "build_code.h"
#include "lexer.h"
#include "indexing.h"
#include "bake.h"
#include "lines_map.h"
#include "objects.h"
#include "plain.h"
#include "constant_reads.h"
#include "stays.h"
#include "graph.h"
#include "script_api.h"
#include "unreal_api.h"
#include "untested.h"

static char *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 0) {
        fclose(f);
        return NULL;
    }
    char *text = arena_alloc((size_t)size + 1);
    *len = fread(text, 1, (size_t)size, f);
    fclose(f);
    return text;
}

// Where the lines of a .purr another front end lowered came from, by the map beside it (lines_map.h), for the C's #line
// and the game's messages. A line the map doesn't name has none: a debugger stops at the ones it does, and what follows
// goes with them. Unity's names a file from the project's folder, and a debugger is told it whole.
static void read_lines(source *src)
{
    lines_map *map = lines_map_read(src->path);
    if (!map) return;
    // The web's keeps the Purr's lines: @purrnet/vite builds nothing where an edit only moved the TypeScript's, so the
    // program's would be old ones. It has the map to say a failure at the TypeScript's as it is now. The compiler's
    // own messages take it as any other's (common.c)
    if (map->host == DIAG_HOST_WEB) {
        lines_map_free(map);
        return;
    }
    int count = 1; // The .purr's lines
    for (size_t i = 0; i < src->len; i++) count += src->text[i] == '\n';
    const char **files = arena_alloc(sizeof(char *) * (size_t)count);
    const char **names = arena_alloc(sizeof(char *) * (size_t)count);
    int *numbers = arena_alloc(sizeof(int) * (size_t)count);
    memset(files, 0, sizeof(char *) * (size_t)count);
    memset(names, 0, sizeof(char *) * (size_t)count);
    memset(numbers, 0, sizeof(int) * (size_t)count);
    const char *last = "", *shown = NULL; // The path the entry before named, and as #line has it: the same text, kept once
    for (int i = 0; i < map->count; i++) {
        const lines_entry *e = &map->entries[i];
        if (e->at < 1 || e->at > count || e->from.line < 1 || !e->from.file[0]) continue;
        if (strcmp(last, e->from.file) != 0) {
            shown = last = str_to_cstr(str_from(e->from.file));
            const bool rooted = last[0] == '/' || last[0] == '\\' || last[1] == ':';
            char *whole = map->in_project && !rooted ? lines_map_path(map, &e->from) : NULL;
            if (whole) shown = tweaks_absolute(whole);
            free(whole);
        }
        files[e->at - 1] = shown;
        names[e->at - 1] = last;
        numbers[e->at - 1] = e->from.line;
    }
    lines_map_free(map);
    src->line_files = files;
    src->line_names = names;
    src->line_numbers = numbers;
    src->line_count = count;
}

const char *path_stem(const char *path)
{
    const char *base = path;
    for (const char *p = path; *p; p++) {
        if (*p == '/' || *p == '\\') base = p + 1;
    }
    const char *dot = strrchr(base, '.');
    const size_t n = dot ? (size_t)(dot - base) : strlen(base);
    char *out = arena_alloc(n + 1);
    memcpy(out, base, n);
    out[n] = '\0';
    return out;
}

// The game's types alone (codegen_options.declarations_only): what it wrote that runs, its systems, views, handlers
// and functions, is left out, and the rest checked and generated as it would be. Purr's own and
// package functions stay: a package's field types/defaults can need their signatures and real callbacks, and the
// methods of Purr's own singletons call them (scene_loads.inc).
static void keep_declarations(program *prog)
{
    int kept = 0;
    for (int i = 0; i < prog->decls.count; i++) {
        decl *const d = prog->decls.items[i];
        const source *const src = d->unit ? d->unit->src : NULL;
        const bool given = src && (src->package || (src->path && strncmp(src->path, "<purr>/", 7) == 0));
        const bool runs = d->kind == DECL_SYSTEM
            || (!given && d->kind == DECL_FUNCTION);
        if (runs && !d->builtin) continue;
        prog->decls.items[kept++] = d;
    }
    prog->decls.count = kept;
}

// A build that isn't a dev one (codegen_options.dev) leaves `dev` declarations out before checking, as if they weren't
// written. The checker holds code without `dev` to not using them in every build (find_named), so leaving them out
// changes nothing else; what names one anyway is told why (prog->left_out).
static void leave_out_dev(program *prog)
{
    int kept = 0;
    for (int i = 0; i < prog->decls.count; i++) {
        decl *const d = prog->decls.items[i];
        if (d->is_dev) {
            vec_push(prog->left_out, d);
            continue;
        }
        prog->decls.items[kept++] = d;
        // ...and a type's dev methods
        int methods = 0;
        for (int m = 0; m < d->methods.count; m++) {
            decl *const method = d->methods.items[m];
            if (method->is_dev) vec_push(prog->left_out, method);
            else d->methods.items[methods++] = method;
        }
        d->methods.count = methods;
    }
    prog->decls.count = kept;
}

// A declaration as it's written, from the start of its line to the end of its last
static str written_as(const decl *d)
{
    const source *src = diag_source(d->at.file);
    const char *p = src->text, *stop = src->text + src->len;
    for (int line = 1; line < d->at.line && p < stop; p++) line += *p == '\n';
    const char *end = p;
    for (int line = d->at.line; end < stop && (line < d->end.line || *end != '\n'); end++) line += *end == '\n';
    return (str){p, (int)(end - p)};
}

// The functions and types a front end writes once for every call (UnityRotationOf) are in the Purr of each assembly
// that uses them. Two that read the same are one: the first stays. Two that differ are both kept, for the checker's error.
static void share_helpers(program *prog)
{
    VEC(decl *) helpers = {0};
    int kept = 0;
    for (int i = 0; i < prog->decls.count; i++) {
        decl *const d = prog->decls.items[i];
        bool there = false;
        if ((d->kind == DECL_FUNCTION || d->kind == DECL_STRUCT || d->kind == DECL_ENUM || d->kind == DECL_CONST)
            && d->end.line >= d->at.line && diag_front_end_own(d->at)) {
            for (int k = 0; k < helpers.count && !there; k++) {
                const decl *other = helpers.items[k];
                there = other->kind == d->kind && other->at.file != d->at.file && str_eq(other->name, d->name)
                     && str_eq(written_as(other), written_as(d));
            }
            if (!there) vec_push(helpers, d);
        }
        if (!there) prog->decls.items[kept++] = d;
    }
    prog->decls.count = kept;
}

// A development build another program runs (purrc --embed --dev): its `dev` declarations after every other, so each event,
// command and component every build has keeps the number a release gives it, and the C# written of the game's types is
// one for both (gen.types_hash).
static void dev_last(program *prog)
{
    decl **dev = arena_alloc(sizeof *dev * (size_t)(prog->decls.count ? prog->decls.count : 1));
    int kept = 0, moved = 0;
    for (int i = 0; i < prog->decls.count; i++) {
        decl *const d = prog->decls.items[i];
        if (d->is_dev) dev[moved++] = d;
        else prog->decls.items[kept++] = d;
    }
    for (int i = 0; i < moved; i++) prog->decls.items[kept + i] = dev[i];
}

// For another program (purrc --embed): a local handler of each of the match's own events, as it's heard and once it's
// verified, so the program hears what the game's local handlers would, once each under rollback. Their bodies are
// generated (gen_heard: purr_embed_heard_<Event>); nothing of them is in the match, as for any local handler. An event
// of Purr's own is tapped where the source asks, by an [Embed] local handler (check_embed_attribute in check.c).
static bool add_embed_taps(program *prog)
{
    sb text = {0};
    const int count = prog->decls.count;
    for (int i = 0; i < count; i++) {
        const decl *d = prog->decls.items[i];
        if (d->kind != DECL_EVENT || d->builtin || !d->unit || d->is_local || d->is_command) continue;
        // Internal Unity hierarchy-settling event: never heard by host/user local handlers.
        if (str_eq_c(d->unit->ns, "UnityEngine") && str_eq_c(d->name, "Settle")) continue;
        // Its name from the global namespace, which the parser hasn't qualified yet.
        // Name the tap after the event's qualified name (not its declaration index) so adding or removing
        // unrelated systems/methods never renames every tap and forces all split plumbing parts to recompile.
        sb name = {0}, tag = {0};
        if (d->unit->ns.len) sb_printf(&name, STR_FMT ".", STR_ARG(d->unit->ns));
        sb_printf(&name, STR_FMT, STR_ARG(d->name));
        for (size_t k = 0; k < name.len; k++) {
            const char ch = name.data[k];
            if (ch == '.') sb_put(&tag, "_");
            else if (ch == '_') sb_put(&tag, "__");
            else sb_putn(&tag, &ch, 1);
        }
        const char *const dev = d->is_dev ? "dev " : ""; // What hears a `dev` event is dev too
        sb_printf(&text, "%slocal event(%s heard) PurrEmbedHeard_%s() { }\n"
                         "%slocal event(verified %s heard) PurrEmbedVerified_%s() { }\n",
                  dev, name.data, tag.data, dev, name.data, tag.data);
    }
    if (!text.len) return true;
    source *src = NEW(source);
    src->path = "<purr-embed-events>";
    src->text = text.data;
    src->len = text.len;
    diag_add_source(src);
    token *toks = lex(src);
    if (!toks || !parse_file(prog, src, toks, false)) return false;
    for (int i = count; i < prog->decls.count; i++) prog->decls.items[i]->embed_tap = true;
    return true;
}

// For another program (purrc --embed): what that program's network calls each player of the match, kept in the
// match's world, so every machine reads it with the world it shows and nothing of it is told apart from the match.
// A program whose network has names of its own for its players (a connection's number, a lobby member's) matches a
// PlayerID with one by it. The server says a player's number before its join (purr_game.player_numbered, generated
// as purr_world_player_numbered: it sends the event below), and a slot keeps its last player's until the next is
// said, so who left is still known as PlayerLeft is heard. Purr's own words in the game's text, as the taps are: a
// game whose code names one of them is told so by the checker, as of any name declared twice. A number names one
// player: the place that had it before another is said to have it has none from then (a player that left and came
// back to another place under the id its network kept for it), so a program finds a player's place by its number.
// `present` is who is in the match now: a machine that joined later never heard the joins before its own.
static bool add_embed_players(program *prog)
{
    static const char text[] =
        "singleton PurrEmbedPlayers { Map<PlayerID, int> numbers; Set<PlayerID> present; }\n"
        "event(PlayerJoined joined) PurrEmbedJoin(mut PurrEmbedPlayers players) { players.present.Add(joined.player); }\n"
        "event(PlayerLeft gone) PurrEmbedLeave(mut PurrEmbedPlayers players) { players.present.Remove(gone.player); }\n"
        "event PurrEmbedNumbered { PlayerID player; int number; }\n"
        "event(PurrEmbedNumbered said) PurrEmbedNumber(mut PurrEmbedPlayers players)\n"
        "{\n"
        "    if (said.number != 0)\n"
        "    {\n"
        "        mut PlayerID had = default;\n"
        "        foreach (var one in players.numbers) if (one.value == said.number && one.key != said.player) had = one.key;\n"
        "        if (had != default) players.numbers[had] = 0;\n"
        "    }\n"
        "    players.numbers[said.player] = said.number;\n"
        "}\n";
    const int count = prog->decls.count;
    source *src = NEW(source);
    src->path = "<purr-embed-players>";
    src->text = text;
    src->len = sizeof text - 1;
    diag_add_source(src);
    token *toks = lex(src);
    if (!toks || !parse_file(prog, src, toks, false)) return false;
    for (int i = count; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        d->embed_own = true;
        if (d->kind == DECL_EVENT && str_eq_c(d->name, "PurrEmbedNumbered")) prog->player_numbered = d;
    }
    return prog->player_numbered != NULL;
}

// Whether a file names PurrPlayerCamera: the types add_player_camera declares, which a game not built for another
// program has only then (its C# lowered for a test, or a host that writes no camera, where every camera is zeros)
// 1 where a file names PurrPlayerCamera, 2 where it reads a camera through PurrCamera's helpers or its input's own
// (Unreal's GetControlRotation, which needs no helper): its input then carries the camera, an embed host's or not
static int names_player_camera(const char *const *texts, const size_t *lens, const int count)
{
    static const char word[] = "PurrPlayerCamera", helper[] = "PurrCamera", sent[] = ".purrCamera";
    int named = 0;
    for (int i = 0; i < count; i++) {
        for (size_t at = 0; texts[i] && at + sizeof helper - 1 <= lens[i]; at++) {
            if (texts[i][at] == '.' && at + sizeof sent - 1 <= lens[i] && memcmp(texts[i] + at, sent, sizeof sent - 1) == 0) named |= 2;
            if (texts[i][at] != 'P') continue;
            if (at + sizeof word - 1 <= lens[i] && memcmp(texts[i] + at, word, sizeof word - 1) == 0) named |= 1;
            if (memcmp(texts[i] + at, helper, sizeof helper - 1) == 0) named |= 2;
        }
    }
    return named;
}

// A float literal: 10000.0
static const char *part_text(const double part)
{
    sb out = {0};
    sb_printf(&out, "%.9g", part);
    if (!strpbrk(out.data, ".e")) sb_put(&out, ".0");
    return out.data;
}

// The host's world: `zUp` and `meter`, which the camera's text below is written by, and what a replay is shown by with them
// (purr/replay_world.h). So each is a literal, as nothing is checked yet; check_settings says it of one that isn't
static void read_frame(program *prog)
{
    prog->meter = 1.0f;
    for (int b = 0; b < prog->settings.count; b++)
        for (int i = 0; i < prog->settings.items[b]->fields.count; i++) {
            const field *f = &prog->settings.items[b]->fields.items[i];
            const expr *value = f->default_value;
            if (!value) continue;
            if (str_eq_c(f->name, "zUp") && value->kind == E_BOOL) prog->z_up = value->bool_value;
            if (str_eq_c(f->name, "rightHanded") && value->kind == E_BOOL) prog->right_handed = value->bool_value;
            if (str_eq_c(f->name, "yDown") && value->kind == E_BOOL) prog->y_down = value->bool_value;
            if (!str_eq_c(f->name, "meter") || (value->kind != E_INT && value->kind != E_FLOAT)) continue;
            const float units = value->kind == E_INT ? (float)value->int_value : strtof(str_to_cstr(value->text), NULL);
            if (units > 0.0f && units - units == 0.0f) prog->meter = units;
        }
}

// The player's camera, in every input of a game built for another program: the host writes
// this machine's camera into the local singleton PurrCameraNow each frame, the input's Sample copies it last (into the
// hidden field purrCamera, check.c), and every input carries it, whatever the game's code reads. So any machine knows
// what each player sees as that player's input says, and PurrPlayerCamera.Of(player) (C#'s PlayerCamera.Of) reads it
// in match code and views. Quantized, so a tick-to-tick delta is small integers: the place in tenths of a millimetre,
// 1/16777216 of a turn (about a float's own step; kept unwrapped by the host, so a turn past 360 degrees is a small
// change; read modulo a turn), the lens in millimetres, hundredths of a degree and 1/10000 of the aspect. A struct
// marked delta_group goes as one bit while none of it changed. Purr's own words in the
// game's text, as the players' are: Purr-prefixed, so a game's own PlayerCamera is still its own.
static bool add_player_camera(program *prog)
{
    const char *const tenths = part_text(10000.0 / (double)prog->meter), *const mm = part_text(1000.0 / (double)prog->meter);
    sb text = {0};
    sb_printf(&text, ""
        "struct PurrLensSent { int fieldOfView; int aspect; int nearClipPlane; int farClipPlane; int orthographicSize; bool orthographic; }\n"
        "struct PurrCameraSent { int3 position; int3 angles; PurrLensSent lens; }\n"
        "local singleton PurrCameraNow { PurrCameraSent camera; }\n"
        "struct PurrPlayerCamera { float3 position; quaternion rotation; float fieldOfView; float aspect; float nearClipPlane;\n"
        "    float farClipPlane; bool orthographic; float orthographicSize; }\n"
        // What each front end's camera reads in simulated code lower to (Unity's Camera.main.transform, Godot's
        // viewport camera, Three's devices.camera): the owner's input's camera, so it's sent once
        "float3 PurrCameraPlace(PurrCameraSent c)\n{\n"
        "    return float3(float(c.position.x), float(c.position.y), float(c.position.z)) / %s;\n}\n"
        "float3 PurrCameraDegrees(PurrCameraSent c)\n{\n"
        "    return float3(float(c.angles.x & 16777215), float(c.angles.y & 16777215), float(c.angles.z & 16777215))"
        " * 0.000021457672119140625;\n}\n"
        "float PurrCameraFieldOfView(PurrCameraSent c) { return float(c.lens.fieldOfView) / 100.0; }\n"
        "float PurrCameraAspect(PurrCameraSent c) { return float(c.lens.aspect) / 10000.0; }\n"
        "float PurrCameraNear(PurrCameraSent c) { return float(c.lens.nearClipPlane) / %s; }\n"
        "float PurrCameraFar(PurrCameraSent c) { return float(c.lens.farClipPlane) / %s; }\n"
        "float PurrCameraSize(PurrCameraSent c) { return float(c.lens.orthographicSize) / %s; }\n"
        "bool PurrCameraOrthographic(PurrCameraSent c) { return c.lens.orthographic; }\n"
        // The camera's turn as sent, by Unity's convention: it looks along its +z, up its +y
        "quaternion PurrCameraTurn(PurrCameraSent c) { return %squaternion.Euler(PurrCameraDegrees(c) * 0.017453292)%s; }\n"
        // ...and a camera looking along its -z, as Godot's and Three's do: half a turn about its own y, either way
        "quaternion PurrCameraLookingBack(quaternion turn) { return Math.Mul(turn, quaternion(0.0, 1.0, 0.0, 0.0)); }\n",
        tenths, mm, mm, mm,
        prog->z_up ? "Math.Mul(quaternion(0.5, 0.5, 0.5, 0.5), " : "", prog->z_up ? ")" : "");
    const int count = prog->decls.count;
    source *src = NEW(source);
    src->path = "<purr-player-camera>";
    src->text = text.data;
    src->len = (size_t)text.len;
    diag_add_source(src);
    token *toks = lex(src);
    if (!toks || !parse_file(prog, src, toks, false)) return false;
    for (int i = count; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        d->embed_own = true;
        if (str_eq_c(d->name, "PurrLensSent")) d->delta_group = true;
        if (str_eq_c(d->name, "PurrCameraSent")) {
            d->delta_group = true;
            prog->camera_sent = d;
        }
        if (str_eq_c(d->name, "PurrCameraNow")) prog->camera_now = d;
        if (str_eq_c(d->name, "PurrPlayerCamera")) prog->player_camera = d;
    }
    return prog->camera_sent && prog->camera_now && prog->player_camera;
}

// Whether a file names TrackedTransform, as a word
bool tracked_prelude_wanted(const char *const *texts, const size_t *lens, const int count)
{
    for (int i = 0; i < count; i++) {
        if (texts[i] && lex_text_names(texts[i], lens[i], str_from("TrackedTransform"))) return true;
    }
    return false;
}

// TrackedTransform, in a game that names it and declares none of its own: where something tracked in the real world is
// (a headset, a hand) and how it's turned. An input sends it in steps (purr/tracked.h), and a guess of another player's
// follows it on. Purr's own words in the game's text, as the player's camera is
const char *tracked_prelude(size_t *len)
{
    static const char text[] = "struct TrackedTransform { float3 position; quaternion rotation = quaternion.identity; }\n";
    *len = sizeof text - 1;
    return text;
}

bool tracked_prelude_add(program *prog, const source *src, token *toks)
{
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        if (str_eq_c(d->name, "TrackedTransform") && !(d->unit && d->unit->ns.len)) return true;
    }
    read_frame(prog);
    const int count = prog->decls.count;
    if (!toks || !parse_file(prog, src, toks, false)) return false;
    for (int i = count; i < prog->decls.count; i++) {
        prog->decls.items[i]->embed_own = true;
        prog->decls.items[i]->tracked = true;
    }
    return true;
}

static bool add_tracked(program *prog)
{
    source *src = NEW(source);
    src->path = TRACKED_PRELUDE_PATH;
    src->text = tracked_prelude(&src->len);
    diag_add_source(src);
    return tracked_prelude_add(prog, src, lex(src));
}

#include "scene_loads.inc"

// The schedule's text of a checked program: what purrc --schedule prints, and what a compile that generates C
// writes beside it (codegen_options.schedule_to). Nothing here changes the program.
// Its names and places are marked (schedule_text.h), for schedule_made to say in the developer's.
static bool put_schedule(const program *prog, const char *name, const char *measured, sb *out)
{
    sb facts = {0}, text = {0};
    const bool marked = schedule_mark(true);
    print_schedule(prog, name, &facts, &text);
    const bool ok = !measured || print_schedule_measured(prog, measured, &text);
    if (ok) {
        print_loop_indexes(prog, &text);
        print_parallel_loops(prog, &text);
        print_row_loops(prog, &text);
        print_transforms_kept(prog, &text);
        schedule_join(out, &facts, &text);
    }
    (void)schedule_mark(marked);
    return ok;
}

// What the libraries declare, as JSON, with the files each of the host's languages is told it by, and what of it the
// language can't have. False once what's wrong is said
static bool print_bindings(const program *prog, const codegen_options *opts, sb *out)
{
    shared_texts texts = {0};
    shared_api api = {0}, nodes = {0};
    const bool script = opts->bindings_gdscript || opts->bindings_typescript;
    size_t len = 0;
    const char *taken = opts->bindings_taken ? read_file(opts->bindings_taken, &len) : NULL;
    if (opts->bindings_taken && !taken) {
        say_error("can't read '%s', the names --taken gives; check that it exists and is readable", opts->bindings_taken);
        return false;
    }
    if (script) {
        shared_find(&api, prog, opts->bindings_gdscript ? SHARED_GDSCRIPT : SHARED_TYPESCRIPT, taken);
        api.csharp_nodes = opts->bindings_csharp_nodes;
        script_api_texts(&api, &texts);
    }
    if (opts->bindings_csharp) {
        sb csharp = {0};
        if (opts->bindings_csharp_nodes) {
            shared_find(&nodes, prog, SHARED_CSHARP, taken);
            csharp_node_texts(&nodes, &texts);
        }
        csharp_data_print(prog, &csharp, CSHARP_GODOT, opts->bindings_csharp_nodes ? &nodes : NULL);
        vec_push(texts, ((shared_text){"PurrShared.g.cs", csharp.data ? csharp.data : ""}));
    }
    if (diag_error_count()) return false;
    print_outline(prog, out, true, NULL, script ? &api : NULL, texts.items, texts.count);
    return true;
}

// A game's files, for PACKAGE_NAMED_<word> (lexer.h): read once more where they aren't given, only where one is asked
typedef struct game_files {
    const compile_input *inputs;
    int count;
} game_files;

static bool game_names(const str word, const void *context)
{
    const game_files *files = context;
    for (int i = 0; i < files->count; i++) {
        const compile_input *in = &files->inputs[i];
        if (in->package) continue;
        size_t len = in->text ? strlen(in->text) : 0;
        const char *text = in->text ? in->text : read_file(in->path, &len);
        if (text && lex_game_text_names(text, len, word)) return true;
    }
    return false;
}

void compile_symbols(const compile_input *inputs, const int count, const codegen_options *opts)
{
    lex_symbols_reset();
    for (int i = 0; i < opts->define_count; i++) lex_define(opts->defines[i]);
    for (int i = 0; i < count; i++) {
        if (inputs[i].package) lex_define_package(inputs[i].package);
    }
    // What another language is given of the packages: a part that waits for a game to name it is there to be named
    if (opts->declarations_only || opts->csharp_data || opts->bindings) lex_define_package("DECLARED");
    static game_files game; // Outlives this: check reads symbols too, and a reset forgets it
    game = (game_files){inputs, count};
    lex_define_named(game_names, &game);
}

static bool compile_program(const compile_input *inputs, int count, const codegen_options *opts, sb *schedule, sb helpers, bool components_only,
                            const call_picks *picks);

static bool compile_inputs_impl(const compile_input *inputs, const int count, const codegen_options *opts, sb *schedule)
{
    // A rename can break the previous C# lowering. Unity's recovery pass omits executable
    // declarations, so check the project library on its own first. While the library itself
    // is broken, keep the last good API intact. A first build can still bootstrap components.
    sb helpers = {0};
    bool components_only = false;
    if (opts->declarations_only && opts->unity_helpers) {
        compile_input *library = arena_alloc(sizeof *library * (size_t)(count ? count : 1));
        int files = 0;
        bool authored = false;
        for (int i = 0; i < count; i++) {
            if (inputs[i].text) continue;
            library[files++] = inputs[i];
            if (!inputs[i].builtin_package) authored = true;
        }
        const codegen_options signatures = {.csharp_data = true, .unity_helpers = true, .dev = opts->dev,
                                            .defines = opts->defines, .define_count = opts->define_count};
        if (authored && !compile_inputs_impl(library, files, &signatures, &helpers)) {
            if (opts->require_unity_helpers) return false;
            components_only = true;
            helpers = (sb){0};
        }
    }
    return compile_program(inputs, count, opts, schedule, helpers, components_only, NULL);
}

// The program itself. `picks`: which functions its calls mean, where a first go at it had to find that out (given_all_picked)
static bool compile_program(const compile_input *inputs, const int count, const codegen_options *opts, sb *schedule, sb helpers,
                            const bool components_only, const call_picks *picks)
{
    if (picks || opts->constants_read || opts->no_stays) diag_reset_again();
    else diag_reset();
    diag_phase(NULL);
    program *prog = program_new();
    prog->constants_read = opts->constants_read;
    prog->stays_off = opts->no_stays;
    prog->picks = picks;
    prog->startup_name = opts->scene;
    compile_symbols(inputs, count, opts);
    unsigned stored = 0; // A file loads or lists from the server's store, whose answers' events are Purr's own code too
    bool web = false; // A file names Web.Request's types, which are Purr's own code
    unsigned scenes = 0; // ...or opens the match's scenes by their numbers
    unsigned timed = 0; // A file names the match's time scale, which is Purr's own code too
    const char **texts = arena_alloc(sizeof(char *) * (size_t)(count ? count : 1)); // ...or a fill's, which are too
    size_t *lens = arena_alloc(sizeof(size_t) * (size_t)(count ? count : 1));
    int lost = 0; // Statements a front end gave no Purr and no reason for
    VEC(source *) files = {0};
    for (int i = 0; i < count; i++) {
        source *src = NEW(source);
        src->path = inputs[i].path;
        src->package = inputs[i].package;
        src->authored = !inputs[i].text && !inputs[i].builtin_package;
        src->games = src->authored || inputs[i].game_text;
        char *text;
        const char *given = inputs[i].text;
        if (given) {
            src->len = strlen(given);
            text = arena_alloc(src->len + 1);
            memcpy(text, given, src->len + 1);
        } else text = read_file(inputs[i].path, &src->len);
        if (!text) {
            say_error("can't read source file '%s'; check that it exists and is readable", inputs[i].path);
            return false;
        }
        compile_read(src->path, text, src->len);
        src->text = text;
        diag_add_source(src);
        if (!opts->purr_lines) read_lines(src); // Given as text too: Unity's lowered C#, named by its path in the project (unity_assets.c)
        // A graph is read as the Purr it stands for
        if (graph_is_path(src->path) && !graph_lower(src)) return false;
        // Content an engine's editor authored, as the rows it is (bake.h)
        if (bake_is_path(src->path) && !bake_lower(src, true)) return false;
        texts[i] = src->text;
        lens[i] = src->len;
        const char *said = objects_said(src->text, &lens[i]); // (A type that line lists isn't one the game names)
        web |= web_prelude_wanted(src->text, lens[i]);
        stored |= storage_prelude_wanted(src->text, lens[i]);
        scenes |= scene_loads_wanted(src->text, lens[i]);
        timed |= time_prelude_wanted(src->text, lens[i]);
        src->objects = said != NULL;
        src->plain = said;
        src->values_at = said ? objects_values_at(src->text, lens[i]) : 0;
        prog->objects_said |= said != NULL;
        vec_push(files, src);
    }
    const bool tells = schedule && (opts->unreal_api || opts->outline || opts->local_uses); // The game's types as they're written
    const bool writes = !opts->declarations_only && !opts->csharp_data && !opts->bindings && !tells; // C, whose lists and classes are places or numbers
    prog->of_objects = opts->objects || prog->objects_said;
    prog->objects = opts->objects || (prog->objects_said && writes);
    prog->objects_compared = prog->objects_said && !prog->objects;
    for (int i = 0; i < count; i++) {
        compile_progress("Parsing Purr", inputs[i].path, i, count);
        source *const src = files.items[i];
        if (!opts->declarations_only) lost += diag_lost_lines(src->file); // (A file's declarations stand while its code is mended)
        if (!parse_batch_file(prog, src)) return false;
        compile_progress("Parsing Purr", inputs[i].path, i + 1, count);
    }
    if (lost) return false; // What else is said would echo it: a variable the lost line made
    if (web) {
        source *src = NEW(source);
        src->path = WEB_PRELUDE_PATH;
        src->text = web_prelude(&src->len);
        diag_add_source(src);
        token *toks = lex(src);
        if (!toks || !parse_file(prog, src, toks, false)) return false;
    }
    if (stored) {
        source *src = NEW(source);
        src->path = STORAGE_PRELUDE_PATH;
        src->text = storage_prelude(stored, &src->len);
        diag_add_source(src);
        token *toks = lex(src);
        if (!toks || !parse_file(prog, src, toks, false)) return false;
    }
    if (timed) {
        source *src = NEW(source);
        src->path = TIME_PRELUDE_PATH;
        src->text = time_prelude(timed, &src->len);
        diag_add_source(src);
        token *toks = lex(src);
        if (!toks || !parse_file(prog, src, toks, false)) return false;
    }
    if (baked_prelude_wanted(texts, lens, count)) {
        source *src = NEW(source);
        src->path = BAKED_PRELUDE_PATH;
        src->text = baked_prelude(&src->len);
        diag_add_source(src);
        token *toks = lex(src);
        if (!toks || !parse_file(prog, src, toks, false)) return false;
    }
    if (prog->objects) {
        source *src = NEW(source);
        src->path = OBJECTS_PRELUDE_PATH;
        // (Its type parameters have names no game's type has: one can be called T, or Error)
        src->text = "shared struct PurrKept<PurrOf> { PurrOf value; }\nshared struct PurrConstantObjects { }\n"
                    "struct PurrRowMaybe<PurrOf> { PurrOf? value; }\n"
                    "PurrTo PurrRemade<PurrFrom, PurrTo>(PurrFrom from) { return default; }\n"
                    "PurrTo PurrRemadeOr<PurrFrom, PurrTo, PurrError>(PurrFrom from) fails PurrError { return default; }\n"
                    "PurrOf PurrWhole<PurrOf>(PurrOf from) { return default; }\n"
                    "PurrOf PurrParts<PurrOf>(PurrOf from) { return default; }\n"
                    "PurrOf PurrEntry<PurrKey, PurrOf>(mut Map<PurrKey, PurrOf> map, PurrKey key) { if (!map.Has(key)) map[key] = default; return map[key]; }\n";
        src->len = strlen(src->text);
        diag_add_source(src);
        token *toks = lex(src);
        if (!toks || !parse_file(prog, src, toks, false)) return false;
    }
    if (scenes && !add_scene_loads(prog, scenes)) return false;

    diag_phase("lexing and parsing");
    const bool embedding = opts->embed || opts->embed_players;
    share_helpers(prog);
    if (!opts->dev) leave_out_dev(prog);
    // The game's .tweaks files: in its folder and the folders in it, or beside the files of its own named one by one;
    // and a dev build's PurrTweaks
    if (!opts->declarations_only) {
        const char **folders = arena_alloc(sizeof(char *) * (size_t)(count ? count : 1));
        int folder_count = 0;
        if (opts->game_folder) folders[folder_count++] = opts->game_folder;
        for (int i = 0; !opts->game_folder && i < count; i++) {
            if (inputs[i].package) continue; // A package's files are its own
            const char *path = inputs[i].path;
            const char *slash = NULL;
            for (const char *ch = path; *ch; ch++) {
                if (*ch == '/' || *ch == '\\') slash = ch;
            }
            char *dir = arena_alloc(slash ? (size_t)(slash - path) + 1 : 2);
            if (slash) {
                memcpy(dir, path, (size_t)(slash - path));
                dir[slash - path] = '\0';
            } else strcpy(dir, ".");
            bool seen = false;
            for (int k = 0; k < folder_count && !seen; k++) seen = strcmp(folders[k], dir) == 0;
            if (!seen) folders[folder_count++] = dir;
        }
        if (!tweaks_read(prog, folders, folder_count, opts->game_folder != NULL)) return false;
        // (Not where another program runs it, which has an inspector of its own: these are the match's, and the editor's
        // build would be another simulation than every release, with no dev code in the game at all)
        if (opts->dev && !embedding && (!tweaks_prelude(prog) || !inspect_prelude(prog))) return false;
    }
    if (opts->declarations_only) keep_declarations(prog);
    read_frame(prog);
    if (embedding && (!add_embed_taps(prog) || !add_embed_players(prog))) return false;
    // ...and the player's camera: in every input there; elsewhere only its types, for a game that names it (zeros)
    const int camera_named = names_player_camera(texts, lens, count);
    if ((embedding || camera_named) && !add_player_camera(prog)) return false;
    prog->camera_read = (camera_named & 2) != 0;
    if (tracked_prelude_wanted(texts, lens, count) && !add_tracked(prog)) return false;
    if (embedding && opts->dev) dev_last(prog);
    prog->game_folder = opts->game_folder;
    prog->library = opts->csharp_data || opts->bindings;
    prog->embedding = opts->embed || opts->embed_players;
    prog->calls_as_written = opts->no_call_merging;
    prog->keep_transforms = opts->keep_transforms;
    compile_progress("Checking Purr", NULL, 0, 0);
    diag_hold(prog->objects_said && !opts->no_stays);
    const bool checked = check(prog);
    const bool refused = diag_hold(false);
    if (opts->stays_to && !opts->no_stays) stays_write(prog, opts->stays_to);
    if (prog->stays_wrong || refused) { // (stays.h)
        codegen_options again = *opts;
        again.no_stays = true;
        const bool made = compile_program(inputs, count, &again, schedule, helpers, components_only, picks);
        if (made && !prog->stays_wrong && opts->stays_to) stays_refused(opts->stays_to);
        return made;
    }
    if (!checked) {
        if (!prog->finds_picks) return false;
        diag_phase("finding what calls mean");
        return compile_program(inputs, count, opts, schedule, helpers, components_only, &prog->found);
    }
    // Constants that are only read have no object in the match, and the code that can't read the match's is told which has: the game again
    if (opts->constants_to && !prog->constants_read) write_constant_reads(prog, opts->constants_to);
    if (prog->constants_found && (prog->constants_found->all.count || prog->constants_asked)) {
        codegen_options again = *opts;
        again.constants_read = prog->constants_found;
        return compile_inputs_impl(inputs, count, &again, schedule);
    }
    for (int i = 0; i < prog->packed_constants.count; i++) vec_push(prog->assets, prog->packed_constants.items[i]);
    // What build code makes (build_code.h): found, or made by running it and then found as the game compiles again
    if (!schedule && !opts->declarations_only && !opts->build_program && prog->build_roots.count) {
        static int again_depth;
        bool again = false;
        if (!build_code_run(prog, opts, &again)) return false;
        diag_phase("running build code");
        if (again) {
            if (again_depth) {
                diag_error_rule(prog->build_roots.items[0]->at, "can't find the build code's result: build the game again");
                return false;
            }
            again_depth++;
            const bool ok = compile_inputs_impl(inputs, count, opts, schedule);
            again_depth--;
            return ok;
        }
    }

    // What an engine or a dev build's inspector is given of the objects the match keeps in more places than one
    bool inspected = false;
    for (int i = 0; i < prog->events.count; i++) inspected |= prog->events.items[i]->inspect_set;
    if (prog->uses_shared && prog->objects && !opts->declarations_only && !opts->build_program && (opts->embed || inspected)) {
        bool lists = opts->embed; // A Dictionary of Godot's that's in itself is never freed, and the web and Unreal have no such object yet
        for (int i = 0; i < diag_source_count() && lists; i++) {
            const diag_host host = diag_host_of((loc){.file = i, .line = 1});
            lists = host != DIAG_HOST_GODOT && host != DIAG_HOST_WEB && host != DIAG_HOST_UNREAL;
        }
        plain_settle(prog, opts->embed, lists);
        if (diag_error_count()) return false;
    }

    // The uses of a reference nothing tested, for the schedule's list of them and the C that says them
    if (!opts->declarations_only && !opts->build_program && !prog->library) mark_untested(prog, opts->strip_names);
    diag_phase("finding untested references");
    codegen_options named = *opts;
    if (!named.name) named.name = path_stem(inputs[0].path);
    if (schedule && opts->csharp_data) {
        if (opts->unity_helpers) print_unity_helpers(prog, schedule);
        else csharp_data_print(prog, schedule, opts->bindings ? CSHARP_GODOT : CSHARP_STANDALONE, NULL);
        return diag_error_count() == 0;
    }
    if (schedule && opts->unreal_api) {
        unreal_api_print(prog, schedule);
        return diag_error_count() == 0;
    }
    if (schedule && opts->bindings) return print_bindings(prog, opts, schedule);
    if (schedule && opts->outline) {
        print_outline(prog, schedule, false, NULL, NULL, NULL, 0);
        return true;
    }
    if (schedule && opts->local_uses) {
        print_local_uses(prog, schedule);
        return true;
    }
    if (schedule) { // What purrc and purr schedule print: the schedule in the developer's names, as text or as JSON
        sb marked = {0};
        return put_schedule(prog, named.name, opts->profile, &marked) &&
               schedule_made(marked.data, opts->schedule_json ? NULL : schedule, opts->schedule_json ? schedule : NULL);
    }
    // The schedule's text of the game whose C this writes, before any of it is: the program as it was checked,
    // which is what purrc --schedule prints
    if (opts->schedule_to) {
        if (!put_schedule(prog, opts->schedule_name ? opts->schedule_name : named.name, NULL, opts->schedule_to)) return false;
        diag_phase("printing the schedule");
    }
    if (opts->unity_helpers && (!opts->declarations_only || components_only)) {
        // Even a first component-only recovery needs C#-valid types. Keep no signatures
        // from the reduced program, which lacks the game's own functions.
        sb ignored = {0};
        print_unity_helpers(prog, components_only ? &ignored : &helpers);
        if (diag_error_count()) return false;
    }
    if (opts->baked_hulls && !opts->declarations_only && !opts->build_program) baked_shapes_check(prog, opts->baked_hulls);
    // The big lists its components are written with are the pack's (constant_lists.h), where the build writes one
    if (!opts->declarations_only && !opts->build_program && (opts->pack || opts->pack_c)) constant_lists_kept(prog);
    const bool ok = codegen(prog, &named);
    diag_phase("generating C");
    if (ok && opts->outline_to) print_outline(prog, opts->outline_to, false, helpers.data, NULL, NULL, 0);
    if (ok && opts->local_uses_to) print_local_uses(prog, opts->local_uses_to);
    return ok;
}

bool compile_inputs(const compile_input *inputs, const int count, const codegen_options *opts, sb *schedule)
{
    asset_files_use_build_cache(schedule == NULL);
    asset_files_trust(schedule ? NULL : opts->game_folder); // Its files as its last build recorded them
    if (!schedule && !opts->build_program) asset_cache_tidy(opts->game_folder);
    compile_progress_whole(0); // Parsing counts its files; checking starts the whole compilation's count
    const bool ok = compile_inputs_impl(inputs, count, opts, schedule);
    compile_progress_whole(0);
    asset_files_use_build_cache(false);
    asset_files_trust(NULL);
    return ok;
}
