#include "shared_api.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *shared_language_name(const shared_language of)
{
    static const char *const names[SHARED_LANGUAGES] = {"C++", "GDScript", "TypeScript", "C#"};
    return names[of];
}

char *shared_format(const char *fmt, ...)
{
    va_list args, again;
    va_start(args, fmt);
    va_copy(again, args);
    const int len = vsnprintf(NULL, 0, fmt, args);
    va_end(args);
    char *text = arena_alloc((size_t)len + 1);
    vsnprintf(text, (size_t)len + 1, fmt, again);
    va_end(again);
    return text;
}

const char *shared_whole_name(const decl *d)
{
    return str_to_cstr(d->qualified.len ? d->qualified : d->name);
}

type shared_item(const type t, const int which)
{
    return type_inside(t, t.decl->fields.items[which].type);
}

bool shared_contains(const type t)
{
    return t.kind == TY_LIST || t.kind == TY_SET || t.kind == TY_MAP;
}

bool shared_is_function(const decl *d)
{
    return d->kind == DECL_FUNCTION || d->kind == DECL_GENERIC;
}

bool shared_is_event(const decl *d)
{
    return d->kind == DECL_EVENT && !d->is_command;
}

bool shared_is_command(const decl *d)
{
    return d->kind == DECL_EVENT && d->is_command;
}

shared *shared_of(const shared_api *api, const decl *d)
{
    for (int i = 0; i < api->all.count; i++)
        if (api->all.items[i].d == d) return &api->all.items[i];
    return NULL;
}

// ---------------------------------------------------------------------------
// What a language can't have

bool shared_refuse(shared *s, const loc at, const char *why, const char *fix)
{
    if (!s->no.why) s->no = (shared_no){why, fix, at, false};
    return false;
}

shared_no shared_no_generic(const shared_language to, const decl *d)
{
    return (shared_no){shared_format("%s can't have a generic one", shared_language_name(to)), "share one of the type you need", d->at, false};
}

shared_no shared_no_method(const shared_language to, const decl *m)
{
    return (shared_no){shared_format("%s can't have the method '" STR_FMT "'", shared_language_name(to), STR_ARG(m->name)), "share a function that takes the value", m->at, false};
}

shared_no shared_no_twin(const shared_language to, const decl *d, const char *called)
{
    return (shared_no){shared_format("%s can't have two of the name '%s'", shared_language_name(to), called), "give each its own", d->at, false};
}

shared_no shared_no_beside(const shared_language to, const decl *d, const char *space)
{
    return (shared_no){shared_format("%s can't have it beside the namespace %s", shared_language_name(to), space), "rename one of them", d->at, false};
}

shared_no shared_no_word(const shared_language to, const loc at, const char *word)
{
    return (shared_no){shared_format("%s has '%s' for itself", shared_language_name(to), word), "rename it", at, false};
}

static bool refuse_as(shared *s, const shared_no no)
{
    return shared_refuse(s, no.at, no.why, no.fix);
}

void shared_leave_out(shared *s, const char *called, const shared_no no)
{
    vec_push(s->without, ((shared_part){called, no, NULL}));
}

bool shared_has_field(const shared *s, const str name)
{
    for (int i = 0; i < s->without.count; i++)
        if (!s->without.items[i].of && str_eq_c(name, s->without.items[i].called)) return false;
    return true;
}

bool shared_has_space(const shared_api *api, const int space)
{
    for (int i = 0; i < api->all.count; i++)
        if (api->all.items[i].space == space) return true;
    return false;
}

// `text` as a sentence of its own: "Rename it."
static const char *sentence(const char *text)
{
    char *own = shared_format("%s.", text);
    if (*own >= 'a' && *own <= 'z' && *own != '`') *own = (char)(*own - 'a' + 'A');
    return own;
}

const char *shared_said(const decl *d, const shared_no *no)
{
    return shared_format("%s: %s. %s", shared_whole_name(d), no->why, sentence(no->fix));
}

static void left(shared_lefts *out, const shared *s, const decl *of, const char *name, const shared_no *no)
{
    vec_push(*out, ((shared_left){name, shared_format("%s: %s", shared_whole_name(of), no->why), sentence(no->fix), s->d, no->at}));
}

void shared_left_out(const shared_api *api, shared_lefts *out)
{
    for (int i = 0; i < api->all.count; i++) {
        const shared *s = &api->all.items[i];
        const char *space = str_to_cstr(s->d->unit->ns); // Also of one in a namespace the language can't have
        const char *name = *space ? shared_format("%s.%s", space, s->called) : s->called;
        if (s->on.count) continue; // Its components say so, as player.heal is what one writes
        if (s->no.why) left(out, s, s->d, name, &s->no);
        else if (api->to == SHARED_GDSCRIPT && s->space < 0 && shared_is_event(s->d)) { // (Its components' nodes have its signal)
            const shared_no no = {"GDScript can hear one outside a namespace on a component's node alone, and not each of the match", "write `namespace Combat;` at the top of the file", s->d->at, false};
            left(out, s, s->d, name, &no);
        }
        for (int k = 0; k < s->without.count && !s->no.why; k++) {
            const shared_part *part = &s->without.items[k];
            left(out, s, part->of ? part->of : s->d, shared_format("%s.%s", name, part->called), &part->no);
        }
    }
}

// ---------------------------------------------------------------------------
// Names

static bool listed(const char *const *words, const char *name)
{
    for (int i = 0; words[i]; i++)
        if (strcmp(words[i], name) == 0) return true;
    return false;
}

// C++'s words, and the macros of Unreal's own headers that a name can't be
static const char *const cpp_words[] = {"alignas", "alignof", "and", "and_eq", "asm", "auto", "bitand", "bitor", "bool", "break", "case", "catch", "char",
    "char8_t", "char16_t", "char32_t", "class", "compl", "concept", "const", "consteval", "constexpr", "constinit", "const_cast", "continue", "co_await",
    "co_return", "co_yield", "decltype", "default", "delete", "do", "double", "dynamic_cast", "else", "enum", "explicit", "export", "extern", "false", "float",
    "for", "friend", "goto", "if", "inline", "int", "long", "mutable", "namespace", "new", "noexcept", "not", "not_eq", "nullptr", "operator", "or", "or_eq",
    "private", "protected", "public", "register", "reinterpret_cast", "requires", "return", "short", "signed", "sizeof", "static", "static_assert",
    "static_cast", "struct", "switch", "template", "this", "thread_local", "throw", "true", "try", "typedef", "typeid", "typename", "union", "unsigned",
    "using", "virtual", "void", "volatile", "wchar_t", "while", "xor", "xor_eq",
    "int8", "int16", "int32", "int64", "uint8", "uint16", "uint32", "uint64", "TCHAR", "interface", "TEXT", "TRUE", "FALSE", "NULL", "IN", "OUT", "PI", "DELTA",
    "HALF_PI", "TWO_PI", "INV_PI", "SMALL_NUMBER", "BIG_NUMBER", "EULERS_NUMBER", NULL};
// ...what every component of Unreal's has, and one of the match (Simulated.h), whatever the case of its letters: a UPROPERTY
// can't be called as one of them
static const char *const cpp_component[] = {"PrimaryComponentTick", "ComponentTags", "AssetUserData", "AssetUserDataEditorOnly", "UCSSerializationIndex",
    "bNetAddressable", "bReplicateUsingRegisteredSubObjectList", "bReplicates", "bAutoActivate", "bIsActive", "bEditableWhenInherited",
    "bCanEverAffectNavigation", "bIsEditorOnly", "bIsVisualizationComponent", "bNeedsUCSSerializationIndexEvaluted", "CreationMethod", "OnComponentActivated",
    "OnComponentDeactivated", "IsBeingDestroyed", "OnRep_IsActive", "GetOwner", "ComponentHasTag", "Activate", "Deactivate", "SetActive", "ToggleActive",
    "IsActive", "SetAutoActivate", "SetTickableWhenPaused", "SetIsReplicated", "ReceiveBeginPlay", "ReceiveEndPlay", "SetComponentTickEnabled",
    "IsComponentTickEnabled", "SetComponentTickInterval", "SetComponentTickIntervalAndCooldown", "GetComponentTickInterval", "K2_DestroyComponent",
    "SetTickGroup", "AddTickPrerequisiteActor", "AddTickPrerequisiteComponent", "RemoveTickPrerequisiteActor", "RemoveTickPrerequisiteComponent",
    "ReceiveTick", "ReceiveAsyncPhysicsTick", "ExecuteUbergraph", "SendCommand", "SimulatedTick", "SimulatedTickWithOwner", "OnSpawned", "OnMatchDestroyed",
    "OnPlayerJoined", "OnPlayerLeft", "AddToDrawnCommand", "SendDrawnCommand", NULL};
// ...what Unreal's header tool knows the plugin's own types by, and what it lets none be called (tests/run.mjs holds them to the plugin)
static const char *const cpp_plugin[] = {"AnimatorStateInfo", "AnimatorTransitionInfo", "Audience", "CapsuleMove", "CheetahStatisticsComponent",
    "ChunkLoading", "ChunkUnloading", "ConstraintBroken", "EBehaviorStatus", "ECheetahPlacement", "EMatchHeard", "EMatchNavShape", "EMoveRequestResult",
    "EMoveResult", "EMoveStatus", "EPathStatus", "EPurrBodyType", "EPurrCarDrive", "EPurrDisconnectReason", "EPurrHostingMode", "EPurrLateJoiners",
    "EPurrPlane", "EPurrPrediction", "EPurrSessionState", "EPurrStartFlags", "Hit", "JoiningPlayer", "K2Node_CopyMatchField", "K2Node_MatchCommand",
    "K2Node_MatchEvent", "K2Node_MatchResult", "K2Node_MatchViewCall", "K2Node_PacketEvent", "K2Node_PacketHeard", "K2Node_StateMachine", "Landed",
    "MatchAuthenticator", "MatchChunk", "MatchEvent", "MatchInput", "MatchMesh", "MatchNavAgent", "MatchNavMesh", "MatchNavObstacle", "MatchPacket",
    "MatchResult", "MatchRewind", "MatchTask", "MoveCompleted", "Parted", "PlayerCamera", "PlayerID", "PurrActorTemplate", "PurrAnimatorComponent",
    "PurrAnimInstance", "PurrAnimInstanceProxy", "PurrAuthenticatorCommandlet", "PurrBodyComponent", "PurrCarComponent", "PurrCharacterMovement",
    "PurrChunkViewerComponent", "PurrClassTemplate", "PurrComponentTemplate", "PurrEditorSettings", "PurrEntity", "PurrInputNodes", "PurrJoinMatch", "PurrLeg",
    "PurrMatch", "PurrMatchNodes", "PurrOpenMatch", "PurrOver", "PurrPacketHandler", "PurrPacketHandlers", "PurrPacketNodes", "PurrPathFollowing", "PurrPlayerSpawner",
    "PurrRoute", "PurrServerCommandlet", "PurrSessionNode", "PurrSettings", "PurrTimeline", "PurrWay", "PurrWheelComponent", "PurrWheelFriction",
    "SimulatedActor", "SimulatedComponent", "SmartLinkReached", "Touched", "TrackedTransform", "VisibilityGroup", "None", NULL};
#include "unreal_names.inc"
// ...and the namespaces Simulated.h has
static const char *const cpp_spaces[] = {"Match", "Input", "Visibility", "Chunks", "Purr", "Stages", "Super", NULL};
// GDScript's words. What Godot's classes are called, the plugin asks the editor it runs in (purr_shared.gd)
static const char *const gdscript_words[] = {"and", "as", "assert", "await", "break", "breakpoint", "class", "class_name", "const", "continue", "elif", "else",
    "enum", "extends", "false", "for", "func", "if", "in", "is", "match", "namespace", "not", "null", "or", "pass", "preload", "return", "self", "signal",
    "static", "super", "trait", "true", "var", "void", "when", "while", "yield", "PI", "TAU", "INF", "NAN", "new", NULL};
// ...what every node has, and one of the match (runtime/simulated_component.gd), which the plugin says too of the editor it runs in
static const char *const gdscript_node[] = {"name", "owner", "process_mode", "script", "multiplayer", "entity", "alive", "owner_id", "is_owner", NULL};
// ...what every component's object has on a page (authoring.ts's SharedComponent)
static const char *const typescript_component[] = {"entity", "alive", "owner", "isOwner", "position", "rotation", NULL};
// ...and the types it has with no class of theirs
static const char *const gdscript_types[] = {"bool", "int", "float", "String", "Vector2", "Vector2i", "Rect2", "Rect2i", "Vector3", "Vector3i", "Transform2D",
    "Vector4", "Vector4i", "Plane", "Quaternion", "AABB", "Basis", "Transform3D", "Projection", "Color", "StringName", "NodePath", "RID", "Object", "Callable",
    "Signal", "Dictionary", "Array", "PackedByteArray", "PackedInt32Array", "PackedInt64Array", "PackedFloat32Array", "PackedFloat64Array", "PackedStringArray",
    "PackedVector2Array", "PackedVector3Array", "PackedColorArray", "PackedVector4Array", "Variant", NULL};
static const char *const typescript_words[] = {"break", "case", "catch", "class", "const", "continue", "debugger", "default", "delete", "do", "else", "enum",
    "export", "extends", "false", "finally", "for", "function", "if", "import", "in", "instanceof", "new", "null", "return", "super", "switch", "this", "throw",
    "true", "try", "typeof", "var", "void", "while", "with", "implements", "interface", "let", "package", "private", "protected", "public", "static", "yield",
    "await", "arguments", "eval", NULL};
static const char *const typescript_types[] = {"any", "unknown", "never", "number", "bigint", "boolean", "string", "symbol", "object", "undefined", NULL};

// What a name is of, for the names a language keeps for some alone
typedef enum name_of { NAME_SPACE, NAME_TYPE, NAME_FUNCTION, NAME_INSIDE, NAME_NODE } name_of; // (NAME_NODE: a field of a component's node)

static bool upper(const char c) { return c >= 'A' && c <= 'Z'; }

// As strcmp, of two whose capitals don't count
static int compare_in_any_case(const char *a, const char *b)
{
    for (;; a++, b++) {
        const int is = (unsigned char)(upper(*a) ? *a + 32 : *a), other = (unsigned char)(upper(*b) ? *b + 32 : *b);
        if (is != other || !is) return is - other;
    }
}

// Whether Unreal or the plugin has a type that Unreal's header tool knows by this name: AActor as Actor, EAxis as EAxis
static bool unreal_has(const char *name)
{
    for (int i = 0; cpp_plugin[i]; i++)
        if (compare_in_any_case(cpp_plugin[i], name) == 0) return true;
    size_t from = 0, to = sizeof unreal_names / sizeof *unreal_names;
    while (from < to) {
        const size_t middle = from + (to - from) / 2;
        const int is = compare_in_any_case(unreal_names[middle], name);
        if (is == 0) return true;
        if (is < 0) from = middle + 1;
        else to = middle;
    }
    return false;
}

const char *shared_unreal_name(const char *kind, const char *name)
{
    while (unreal_has(*kind == 'E' ? shared_format("E%s", name) : name)) name = shared_format("Purr%s", name);
    return shared_format("%s%s", kind, name);
}

const char *shared_nodes_class(const shared_space *space)
{
    sb name = {0};
    for (const char *c = space->name; *c; c++)
        if (*c != '.') sb_putn(&name, c, 1);
    sb_put(&name, "Functions");
    return shared_unreal_name("U", name.data);
}

bool shared_unreal_same(const char *a, const char *b)
{
    return compare_in_any_case(*a == 'E' ? a : a + 1, *b == 'E' ? b : b + 1) == 0;
}

static bool in_host(const char *lines, const char *kind, const char *name)
{
    const char *line = shared_format("\n%s %s\n", kind, name);
    return strncmp(lines, line + 1, strlen(line + 1)) == 0 || strstr(lines, line);
}

static bool same_but_for_case(const char *a, const char *b, const size_t n)
{
    for (size_t i = 0; i < n; i++)
        if ((upper(a[i]) ? a[i] + 32 : a[i]) != (upper(b[i]) ? b[i] + 32 : b[i])) return false;
    return true;
}

// The one of Unreal's own that a component's field can't be called as
static const char *component_has(const char *name)
{
    for (int i = 0; cpp_component[i]; i++)
        if (strlen(cpp_component[i]) == strlen(name) && same_but_for_case(cpp_component[i], name, strlen(name))) return cpp_component[i];
    return NULL;
}

static bool taken(const shared_api *api, const char *name, const name_of of)
{
    if (of == NAME_NODE && api->to == SHARED_CPP) return listed(cpp_words, name) || component_has(name);
    if (of == NAME_NODE && api->to == SHARED_TYPESCRIPT) return listed(typescript_component, name) || taken(api, name, NAME_INSIDE);
    if (api->taken && (of == NAME_SPACE || of == NAME_TYPE) && in_host(api->taken, "class", name)) return true;
    if (api->taken && of != NAME_SPACE && in_host(api->taken, "member", name)) return true;
    if (of == NAME_NODE && (listed(gdscript_node, name) || (api->taken && in_host(api->taken, "node", name)))) return true;
    switch (api->to) {
    case SHARED_CPP: return listed(cpp_words, name) || (of == NAME_SPACE && listed(cpp_spaces, name));
    case SHARED_GDSCRIPT: return listed(gdscript_words, name) || ((of == NAME_SPACE || of == NAME_TYPE) && listed(gdscript_types, name));
    case SHARED_TYPESCRIPT: // A field and an enum's member can be a word: stats.new
        return of == NAME_INSIDE ? strcmp(name, "constructor") == 0 : listed(typescript_words, name) || (of == NAME_TYPE && listed(typescript_types, name));
    default: return false; // C#'s are written with an @ (csharp_data.h)
    }
}

bool shared_name_free(const shared_api *api, const shared *s, const str name)
{
    const bool its = s->d->kind == DECL_COMPONENT && (api->to == SHARED_CPP || api->to == SHARED_TYPESCRIPT);
    return !taken(api, str_to_cstr(name), s->node || its ? NAME_NODE : NAME_INSIDE);
}

bool shared_name_fits(const shared_api *api, shared *s, const loc at, const str name)
{
    return shared_name_free(api, s, name) || refuse_as(s, shared_no_word(api->to, at, str_to_cstr(name)));
}

static bool lower(const char c) { return c >= 'a' && c <= 'z'; }
static bool digit(const char c) { return c >= '0' && c <= '9'; }

// CalculateDamage as calculate_damage: String.to_snake_case, letter for letter, which GDScript's own style names a function by
static const char *snake_case(const str name)
{
    sb out = {0};
    for (int i = 0; i < name.len; i++) {
        const char c = name.ptr[i], before = i ? name.ptr[i - 1] : '\0', after = i + 1 < name.len ? name.ptr[i + 1] : '\0';
        const bool parts = (lower(before) && upper(c)) || ((upper(before) || digit(before)) && upper(c) && lower(after))
            || (digit(before) && lower(c) && lower(after)) || ((upper(before) || lower(before)) && digit(c));
        if (parts) sb_put(&out, "_");
        const char put = upper(c) ? (char)(c - 'A' + 'a') : c;
        sb_putn(&out, &put, 1);
    }
    return out.data ? out.data : "";
}

// Whether it's a member of its namespace there and no type: a function, a command, and an event in GDScript, where it's a signal
static bool is_member(const shared_language to, const decl *d)
{
    return shared_is_function(d) || shared_is_command(d) || (to == SHARED_GDSCRIPT && d->kind == DECL_EVENT);
}

// `code`: a function, a method or a signal, which each language names in its own way
static const char *called(const shared_language to, const decl *d, const bool code)
{
    if (!code) return str_to_cstr(d->name);
    if (to == SHARED_GDSCRIPT) return snake_case(d->name);
    char *name = str_to_cstr(d->name);
    if (to == SHARED_TYPESCRIPT && upper(name[0])) name[0] = (char)(name[0] - 'A' + 'a');
    return name;
}

// ---------------------------------------------------------------------------
// The declarations

static int space_at(shared_api *api, const decl *d)
{
    const bool alone = !d->unit->ns.len;
    const str ns = alone ? d->name : d->unit->ns;
    int at = 0;
    while (at < api->spaces.count && (alone || api->spaces.items[at].alone || !str_eq_c(ns, api->spaces.items[at].name))) at++;
    if (at == api->spaces.count) vec_push(api->spaces, ((shared_space){.name = str_to_cstr(ns), .first = d, .alone = alone}));
    shared_space *in = &api->spaces.items[at];
    if (!in->file && !d->unit->src->package) in->file = d->unit->src->path;
    return at;
}

// Duel.Player as DuelPlayer
static const char *node_name(const decl *d)
{
    sb name = {0};
    for (const char *p = shared_whole_name(d); *p; p++)
        if (*p != '.') sb_putn(&name, p, 1);
    return name.data;
}

const char *shared_node_file(const decl *d, const bool csharp)
{
    if (!csharp) return shared_format("purr.generated/%s.gd", shared_whole_name(d));
    return shared_format("purr.generated/%s%s%s.cs", str_to_cstr(d->unit->ns), d->unit->ns.len ? "/" : "", node_name(d));
}

bool shared_can_export(const type t, const bool node)
{
    switch (t.kind) {
    case TY_BOOL: case TY_INT: case TY_LONG: case TY_BYTE: case TY_FLOAT: case TY_DOUBLE: case TY_STRING: case TY_ENUM: case TY_FLOAT2: case TY_FLOAT3:
    case TY_FLOAT4: case TY_INT2: case TY_INT3: case TY_QUATERNION: case TY_COLOR: case TY_PLAYER: return true;
    case TY_ENTITY: return node;
    case TY_LIST: return shared_can_export(shared_item(t, 0), node);
    case TY_MAP: return shared_can_export(shared_item(t, 0), false) && shared_can_export(shared_item(t, 1), false);
    default: return false;
    }
}

const char *shared_inspected(const decl *d, const char *name)
{
    for (int local = 0; local < 2; local++) {
        const decl *part = local ? d->local_part : d;
        for (int i = 0; part && i < part->fields.count; i++)
            if (str_eq_c(part->fields.items[i].name, name)) return NULL;
    }
    return name;
}

const char *shared_title(const str name)
{
    sb out = {0};
    for (int i = 0; i < name.len; i++) {
        const char c = name.ptr[i];
        const bool starts = i == 0 || name.ptr[i - 1] == '_' || (upper(c) && lower(name.ptr[i - 1]));
        if (c == '_') continue;
        sb_printf(&out, "%s%c", starts && out.len ? " " : "", starts && lower(c) ? c - 32 : c);
    }
    return out.len ? out.data : str_to_cstr(name);
}

const field *shared_cased_twin(const decl *d, const int at)
{
    const str name = d->fields.items[at].name;
    for (int i = 0; i < at; i++)
        if (d->fields.items[i].name.len == name.len && same_but_for_case(d->fields.items[i].name.ptr, name.ptr, (size_t)name.len)) return &d->fields.items[i];
    return NULL;
}

const char *shared_unreal_beside(const decl *component, const str name)
{
    bool has = component_has(str_to_cstr(name));
    for (int local = 0; local < 2 && !has; local++) {
        const decl *part = local ? component->local_part : component;
        for (int i = 0; part && i < part->fields.count; i++)
            has |= part->fields.items[i].name.len == name.len && same_but_for_case(part->fields.items[i].name.ptr, name.ptr, (size_t)name.len);
    }
    if (!has) return NULL;
    char *is = shared_format("In" STR_FMT, STR_ARG(name));
    if (lower(is[2])) is[2] = (char)(is[2] - 'a' + 'A');
    return is;
}

// Whether the name of a component's node is one Godot leaves free, and is its alone
static void check_node(const shared_api *api, shared *s)
{
    if (taken(api, s->node, NAME_SPACE) || (api->taken && in_host(api->taken, "global", s->node))) {
        shared_no no = shared_no_word(api->to, s->d->at, s->node);
        if (api->to == SHARED_CSHARP) no.why = shared_format("Godot has '%s' for itself", s->node);
        refuse_as(s, no);
        return;
    }
    for (int i = 0; i < api->spaces.count; i++) {
        const char *name = api->spaces.items[i].name;
        const size_t n = strcspn(name, ".");
        if (strlen(s->node) != n || strncmp(name, s->node, n) != 0) continue;
        refuse_as(s, shared_no_beside(api->to, s->d, str_to_cstr((str){name, (int)n})));
        return;
    }
    for (int i = 0; &api->all.items[i] != s; i++) {
        const shared *other = &api->all.items[i];
        if (!other->node || other->no.why) continue;
        const char *file = shared_whole_name(s->d), *its = shared_whole_name(other->d);
        if (strcmp(other->node, s->node) == 0)
            shared_refuse(s, s->d->at, shared_format("%s would call its node %s, as it does %s's", shared_language_name(api->to), s->node, its), "rename one of them");
        else if (strlen(file) == strlen(its) && same_but_for_case(file, its, strlen(file)))
            shared_refuse(s, s->d->at, shared_format("%s can't have it beside %s, as their files have one name on Windows and macOS", shared_language_name(api->to), its),
                "rename one of them");
    }
}

// It can't have it for where it is
static void refuse_space(shared *s, const char *why, const char *fix)
{
    shared_refuse(s, s->d->at, why, fix);
    s->space = -1;
}

bool shared_same_file(const shared_language to, const char *a, const char *b)
{
    const char *end = to == SHARED_GDSCRIPT ? "." : "";
    const size_t n = strcspn(a, end);
    return n == strcspn(b, end) && strncmp(a, b, n) != 0 && same_but_for_case(a, b, n);
}

// Whether the header of a component in no namespace is its alone. Where a namespace has that one, its header says why
static void check_alone(const shared_api *api, shared *s)
{
    const char *name = api->spaces.items[s->space].name;
    for (int i = 0; i < api->spaces.count; i++) {
        const shared_space *other = &api->spaces.items[i];
        if (i == s->space || (other->alone && i > s->space) || strlen(name) != strlen(other->name) || !same_but_for_case(name, other->name, strlen(name))) continue;
        refuse_as(s, other->alone ? shared_no_twin(api->to, s->d, other->name) : shared_no_beside(api->to, s->d, other->name));
        s->space = i;
        return;
    }
}

// Whether each name of its namespace is one the language leaves free, and its file one of its own
static void check_space(const shared_api *api, shared *s)
{
    if (api->spaces.items[s->space].alone) {
        check_alone(api, s);
        return;
    }
    const char *whole = api->spaces.items[s->space].name;
    for (int i = 0; i < s->space && (api->to == SHARED_CPP || api->to == SHARED_GDSCRIPT); i++) {
        const char *other = api->spaces.items[i].name;
        if (api->spaces.items[i].alone || !shared_same_file(api->to, whole, other)) continue;
        refuse_space(s, shared_format("%s can't have the namespace %s beside %s, as their files have one name on Windows and macOS", shared_language_name(api->to), whole, other),
            "rename one of them");
        return;
    }
    for (const char *part = api->spaces.items[s->space].name; *part;) {
        const char *dot = strchr(part, '.');
        const char *one = str_to_cstr((str){part, dot ? (int)(dot - part) : (int)strlen(part)});
        if (taken(api, one, NAME_SPACE) || (api->taken && part == api->spaces.items[s->space].name && in_host(api->taken, "global", one))) {
            refuse_space(s, shared_no_word(api->to, s->d->at, one).why, "rename the namespace");
            return;
        }
        if (!dot) return;
        part = dot + 1;
    }
}

void shared_leave_methods(const shared_api *api, shared *s)
{
    const decl *d = s->d;
    for (int i = 0; i < d->methods.count + d->generic_methods.count; i++) {
        const decl *m = i < d->methods.count ? d->methods.items[i] : d->generic_methods.items[i - d->methods.count];
        if (!m->builtin && !m->is_operator && !m->generic_of) shared_leave_out(s, called(api->to, m, true), shared_no_method(api->to, m));
    }
}

// Whether a command is sent to an entity, by what its code takes
static bool for_entity(const decl *command)
{
    const decl *code = command->handlers.count ? command->handlers.items[0] : NULL;
    return code && (code->needs_target || code->per_entity || code->ownership);
}

shared_no shared_no_entity(const shared_language to, const decl *command)
{
    if (!for_entity(command)) return (shared_no){0};
    return (shared_no){shared_format("%s can't say which entity the command is for, as it takes no component of a .purr file", shared_language_name(to)),
        "have it take one that its entity has, or say `with` one", command->at, false};
}

// The shared components that a command's code takes, or that it says its entity is with
static void find_on(const shared_api *api, shared *s)
{
    const decl *code = s->d->handlers.count ? s->d->handlers.items[0] : NULL;
    for (int i = 1; code && i < code->params.count; i++) {
        const param *p = &code->params.items[i];
        if (p->type.kind != TY_COMPONENT || !p->type.decl || p->placement_local || (p->mode != PARAM_READ && p->mode != PARAM_MUT && p->mode != PARAM_WITH)) continue;
        const shared *of = shared_of(api, p->type.decl);
        if (of) vec_push(s->on, of->d);
    }
}

static void check_shape(const shared_api *api, shared *s)
{
    const decl *d = s->d;
    const char *language = shared_language_name(api->to);
    if (d->kind == DECL_EVENT && d->is_local) {
        refuse_as(s, (shared_no){shared_format("%s can't hear a local event, which only Purr's own code of this machine sends", language), "take `local` off, and send it from the match", d->at, false});
        return;
    }
    if (s->on.count) return; // (Its name is one of its components' members)
    const bool alone = s->node || (api->to == SHARED_GDSCRIPT && shared_is_event(d)); // (A signal of the components' nodes)
    if (s->space < 0 && !alone) {
        refuse_space(s, shared_format("%s can't have what is shared outside a namespace", language),
            d->unit->src->graph_json ? "give the graph one: \"namespace\": \"Combat\"" : "write `namespace Combat;` at the top of the file");
        return;
    }
    if (s->space >= 0) check_space(api, s); // (A component in none is a script's class, which is in none either)
    if (shared_is_command(d) && for_entity(d)) {
        refuse_as(s, shared_no_entity(api->to, d));
        return;
    }
    if (d->kind == DECL_GENERIC || d->kind == DECL_GENERIC_STRUCT) {
        refuse_as(s, shared_no_generic(api->to, d));
        return;
    }
    for (int i = 0; i < api->spaces.count && api->to == SHARED_CPP && !is_member(api->to, d); i++) {
        const shared_space *space = &api->spaces.items[i];
        if (space->alone || !shared_unreal_same(shared_type_name(api, d), shared_nodes_class(space))) continue;
        shared_refuse(s, d->at, shared_format("C++ calls the Blueprint nodes of the namespace %s %s, as it would this", space->name, shared_nodes_class(space)), "rename it");
        return;
    }
    if (d->is_async || (d->kind == DECL_FUNCTION && d->fails.kind != TY_VOID && d->fails.kind != TY_ERROR)) {
        shared_refuse(s, d->at, shared_format("%s can't have a function that %s", language, d->is_async ? "waits" : "fails"),
            "share one that gives its value at once, and says in it what went wrong");
        return;
    }
    if (taken(api, s->called, is_member(api->to, d) ? NAME_FUNCTION : NAME_TYPE)) refuse_as(s, shared_no_word(api->to, d->at, s->called));
}

// The namespace that is called what `s` is, where the language has one of the two there. NULL for none
static const shared_space *same_space(const shared_api *api, const shared *s)
{
    const char *whole = shared_format("%s.%s", api->spaces.items[s->space].name, s->called);
    const size_t n = strlen(whole);
    for (int i = 0; i < api->spaces.count; i++) {
        const char *name = api->spaces.items[i].name;
        if (!api->spaces.items[i].alone && strncmp(name, whole, n) == 0 && (!name[n] || name[n] == '.')) return &api->spaces.items[i];
    }
    if (api->to != SHARED_GDSCRIPT) return NULL;
    for (const char *part = api->spaces.items[s->space].name; part; part = strchr(part, '.') ? strchr(part, '.') + 1 : NULL) { // A class in one of its name
        const size_t len = strcspn(part, ".");
        if (strlen(s->called) == len && strncmp(part, s->called, len) == 0) return &api->spaces.items[s->space];
    }
    return NULL;
}

// Two that the language would know by one name. One of them says so
static void check_twins(shared_api *api, shared *s)
{
    for (int i = 0; &api->all.items[i] != s; i++) {
        shared *other = &api->all.items[i];
        const bool functions = is_member(api->to, s->d) && is_member(api->to, other->d);
        if (other->space != s->space || strcmp(other->called, s->called) != 0 || (api->to == SHARED_CPP && !functions)) continue;
        const bool said = other->no.why && !other->no.follows;
        s->no = shared_no_twin(api->to, s->d, s->called);
        s->no.follows = said;
        if (other->no.why) return;
        other->no = shared_no_twin(api->to, other->d, other->called);
        other->no.follows = true;
        return;
    }
}

void shared_find(shared_api *api, const program *prog, const shared_language to, const char *taken_there)
{
    *api = (shared_api){.prog = prog, .to = to, .taken = taken_there};
    for (int commands = 0; commands < 2; commands++) // Last, as they're what the components are sent
        for (int i = 0; i < prog->decls.count; i++) {
            const decl *d = prog->decls.items[i];
            const bool generic = d->kind == DECL_GENERIC || d->kind == DECL_GENERIC_STRUCT;
            if (!generic && d->kind != DECL_STRUCT && d->kind != DECL_ENUM && d->kind != DECL_COMPONENT && d->kind != DECL_FUNCTION && d->kind != DECL_EVENT) continue;
            if (d->builtin || !d->unit || !d->unit->src || !d->unit->src->authored || d->is_operator || d->generic_of || d->is_scene || d->build_owner || d->callable
                || d->generated_callable || d->is_extern || shared_is_command(d) != commands) continue;
            if (to == SHARED_CSHARP && d->kind != DECL_COMPONENT && !commands) continue;
            shared s = {.d = d, .space = -1, .called = called(to, d, is_member(to, d)),
                .node = (to == SHARED_GDSCRIPT || to == SHARED_CSHARP) && d->kind == DECL_COMPONENT ? node_name(d) : NULL};
            if (commands) find_on(api, &s);
            const bool own_header = to == SHARED_CPP && (d->kind == DECL_COMPONENT || shared_is_event(d));
            if (!s.on.count && (d->unit->ns.len || own_header)) s.space = space_at(api, d);
            vec_push(api->all, s);
        }
    for (int i = 0; i < api->all.count && to != SHARED_CSHARP; i++) check_shape(api, &api->all.items[i]);
    for (int i = 0; i < api->all.count; i++) {
        shared *s = &api->all.items[i];
        if (s->node && !s->no.why) check_node(api, s);
        if (s->space < 0 || to == SHARED_CSHARP) continue;
        check_twins(api, s);
        const shared_space *space = to == SHARED_CPP && !is_member(to, s->d) ? NULL : same_space(api, s);
        if (space) refuse_as(s, shared_no_beside(to, s->d, space->name));
    }
}

// ---------------------------------------------------------------------------
// Types

typedef struct type_names {
    type_kind kind;
    const char *purr;
    const char *in[SHARED_CSHARP]; // C#'s are csharp_data.h's. NULL where the language has none
} type_names;

// The page's own number types and vectors, by the names a page's code imports them by
#define PAGE(name) "import(\"@purrnet/cheetah\")." name
static const type_names known[] = {
    {TY_BOOL, "bool", {"bool", "bool", "boolean"}},
    {TY_INT, "int", {"int32", "int", PAGE("i32")}},
    {TY_LONG, "long", {"int64", NULL, NULL}},
    {TY_BYTE, "byte", {"uint8", NULL, NULL}},
    {TY_FLOAT, "float", {"float", "float", PAGE("f32")}},
    {TY_DOUBLE, "double", {"double", NULL, NULL}},
    {TY_STRING, "string", {"FString", "String", "string"}},
    {TY_FLOAT2, "float2", {"FVector2D", "Vector2", PAGE("Vec2")}},
    {TY_FLOAT3, "float3", {"FVector", "Vector3", PAGE("Vec3")}},
    {TY_FLOAT4, "float4", {"FVector4", "Vector4", "{ x: " PAGE("f32") "; y: " PAGE("f32") "; z: " PAGE("f32") "; w: " PAGE("f32") " }"}},
    {TY_INT2, "int2", {"FIntPoint", "Vector2i", "{ x: " PAGE("i32") "; y: " PAGE("i32") " }"}},
    {TY_INT3, "int3", {"FIntVector", "Vector3i", PAGE("Int3")}},
    {TY_QUATERNION, "quaternion", {"FQuat", "Quaternion", PAGE("Quat")}},
    {TY_COLOR, "Color", {"FLinearColor", "Color", "{ r: " PAGE("f32") "; g: " PAGE("f32") "; b: " PAGE("f32") "; a: " PAGE("f32") " }"}},
    {TY_PLAYER, "PlayerID", {"FPlayerID", "int", PAGE("PlayerID")}},
    {TY_ENTITY, "Entity", {"ASimulatedActor*", "Node", "(" PAGE("Entity") " | null)"}},
};
#undef PAGE

const char *shared_type_name(const shared_api *api, const decl *d)
{
    if (api->to != SHARED_CPP) return shared_whole_name(d);
    sb name = {0};
    // Combat.Stats is FCombatStats, Combat.Rules.Kind ECombatRulesKind and the component Combat.Player UCombatPlayer
    for (int i = 0; i < d->unit->ns.len; i++)
        if (d->unit->ns.ptr[i] != '.') sb_putn(&name, &d->unit->ns.ptr[i], 1);
    sb_putn(&name, d->name.ptr, (size_t)d->name.len);
    return shared_unreal_name(d->kind == DECL_ENUM ? "E" : d->kind == DECL_COMPONENT ? "U" : "F", name.data);
}

static void uses(shared_api *api, const int from, const int space)
{
    if (from < 0 || space == from) return;
    shared_space *in = &api->spaces.items[from];
    for (int i = 0; i < in->uses.count; i++)
        if (in->uses.items[i] == space) return;
    vec_push(in->uses, space);
}

static void points(shared_api *api, const int from, const shared *s)
{
    if (from < 0 || s->space == from) return;
    shared_space *in = &api->spaces.items[from];
    for (int i = 0; i < in->points.count; i++)
        if (in->points.items[i] == s->d) return;
    vec_push(in->points, s->d);
}

static bool is_key(const shared_language to, const type t)
{
    switch (t.kind) {
    case TY_INT: case TY_STRING: case TY_PLAYER: case TY_ENTITY: case TY_ENUM: return true;
    case TY_INT2: case TY_INT3: return to != SHARED_TYPESCRIPT; // A page's Map would tell two of them with the same numbers apart
    default: return to == SHARED_CPP && t.kind != TY_STRUCT && t.kind != TY_BOOL;
    }
}

// `within`: it's an item of a container, which none of them has another container in
static const char *type_in(shared_api *api, const int from, const type t, const bool within, const bool lowered)
{
    if (lowered && (t.kind == TY_PLAYER || (t.kind == TY_ENTITY && !t.of))) return t.kind == TY_PLAYER ? "PlayerID" : "Entity";
    for (size_t i = 0; i < sizeof known / sizeof *known; i++)
        if (t.kind == known[i].kind && !(t.kind == TY_ENTITY && t.of)) return known[i].in[api->to];
    if (t.decl && (t.kind == TY_STRUCT || t.kind == TY_ENUM || t.kind == TY_COMPONENT)) {
        const shared *s = shared_of(api, t.decl);
        if (!s || s->no.why) return NULL;
        const char *name = shared_type_name(api, t.decl);
        if (api->to == SHARED_CPP && t.kind == TY_COMPONENT) {
            points(api, from, s);
            return shared_format("%s*", name);
        }
        uses(api, from, s->space);
        return name;
    }
    if (within || !shared_contains(t)) return NULL;
    const type first = shared_item(t, 0);
    const char *one = type_in(api, from, first, true, lowered);
    if (!one || (t.kind != TY_LIST && !is_key(api->to, first))) return NULL;
    static const char *const lists[] = {"TArray<%s>", "Array[%s]", "%s[]"}, *const sets[] = {"TSet<%s>", NULL, "Set<%s>"},
        *const maps[] = {"TMap<%s, %s>", "Dictionary[%s, %s]", "Map<%s, %s>"};
    if (t.kind == TY_MAP) {
        const char *two = type_in(api, from, shared_item(t, 1), true, lowered);
        return two ? shared_format(maps[api->to], one, two) : NULL;
    }
    const char *form = t.kind == TY_SET ? sets[api->to] : lists[api->to];
    return form ? shared_format(form, one) : NULL;
}

const char *shared_type(shared_api *api, const int from, const type t)
{
    return type_in(api, from, t, false, false);
}

const char *shared_type_lowered(shared_api *api, const int from, const type t)
{
    return type_in(api, from, t, false, true);
}

// The one of a project's own that the language can't have, where `t` is it or holds it. NULL for none
static const shared *follows(const shared_api *api, const type t)
{
    if (shared_contains(t)) {
        const shared *first = follows(api, shared_item(t, 0));
        return first || t.kind != TY_MAP ? first : follows(api, shared_item(t, 1));
    }
    const shared *s = t.decl ? shared_of(api, t.decl) : NULL;
    return s && s->no.why ? s : NULL;
}

shared_no shared_no_type(const shared_language to, const loc at, const char *what, const type t)
{
    const char *name = type_name(t);
    const char *why = shared_format("%s can't have %s, %s %s", shared_language_name(to), what, strchr("aeiouAEIO", *name) ? "an" : "a", name);
    sb fix = {0};
    if (to != SHARED_CSHARP && shared_contains(t) && (shared_contains(shared_item(t, 0)) || (t.kind == TY_MAP && shared_contains(shared_item(t, 1)))))
        sb_put(&fix, "put the inner one in a struct, and hold those");
    else if (t.kind == TY_MAP && to != SHARED_CPP && to != SHARED_CSHARP && !is_key(to, shared_item(t, 0)))
        sb_printf(&fix, "key it by an int, a string, %sa PlayerID or an enum", to == SHARED_TYPESCRIPT ? "" : "an int2, an int3, ");
    else {
        sb_put(&fix, "use ");
        for (size_t i = 0; i < sizeof known / sizeof *known; i++)
            if (to == SHARED_CSHARP || known[i].in[to]) sb_printf(&fix, "%s, ", known[i].purr);
        sb_printf(&fix, "a shared struct or enum, or a List%s of them", to == SHARED_GDSCRIPT ? " or Map" : ", Set or Map");
    }
    return (shared_no){why, fix.data, at, false};
}

// ...and where the type is one of the project's own that it can't have, what to do about that one
static shared_no no_type(const shared_api *api, const loc at, const char *what, const type t)
{
    shared_no no = shared_no_type(api->to, at, what, t);
    const shared *of = follows(api, t);
    if (!of) return no;
    no.fix = of->no.follows ? of->no.fix : shared_format("%s (%s: %s)", of->no.fix, shared_whole_name(of->d), of->no.why);
    no.follows = true;
    return no;
}

bool shared_refuse_type(const shared_api *api, shared *s, const loc at, const char *what, const type t)
{
    if (!s->no.why) s->no = no_type(api, at, what, t);
    return false;
}

void shared_leave_type(const shared_api *api, shared *s, const field *f)
{
    shared_leave_out(s, str_to_cstr(f->name), no_type(api, f->at, shared_format("the field '" STR_FMT "'", STR_ARG(f->name)), f->type));
}

int shared_values_needed(const shared_api *api, const decl *command)
{
    int needed = 0;
    for (int i = 0; i < command->fields.count; i++) {
        const field *f = &command->fields.items[i];
        const bool said = f->default_value && (api->to == SHARED_TYPESCRIPT || shared_value_of(f->default_value, f->type).kind != SHARED_UNSAID);
        if (!said) needed = i + 1; // ...and those before it, which no language lets a call leave out alone
    }
    return needed;
}

bool shared_values_fit(shared_api *api)
{
    bool ok = true;
    for (int i = 0; i < api->all.count; i++) {
        shared *s = &api->all.items[i];
        const bool placed = shared_is_command(s->d) || (api->to == SHARED_GDSCRIPT && shared_is_event(s->d));
        for (int k = 0; placed && !s->no.why && k < s->d->fields.count; k++) {
            const field *f = &s->d->fields.items[k];
            if (!f->hidden && !shared_type(api, -1, f->type)) ok = shared_refuse_type(api, s, f->at, shared_format("the value '" STR_FMT "'", STR_ARG(f->name)), f->type);
        }
    }
    return ok;
}

// How many namespaces are between an event's and the one the component `d` is in: 0 for its own, -1 for one that isn't around it
static int around(const decl *event, const decl *d)
{
    const str outer = event->unit->ns, inner = d->unit->ns;
    if (outer.len > inner.len || memcmp(outer.ptr, inner.ptr, (size_t)outer.len) != 0) return -1;
    if (outer.len == inner.len) return 0;
    if (outer.len && inner.ptr[outer.len] != '.') return -1;
    int between = 1;
    for (int i = outer.len + 1; i < inner.len; i++) between += inner.ptr[i] == '.';
    return between;
}

static bool same_member(const shared_api *api, const char *a, const char *b)
{
    return api->to == SHARED_CPP ? compare_in_any_case(a, b) == 0 : strcmp(a, b) == 0; // Unreal tells no heal from a Heal
}

static void leave_member(shared *s, const shared *of, const shared_no no)
{
    vec_push(s->without, ((shared_part){of->called, no, of->d}));
}

// A field or a command of a component's that can't be called `name`: a word of the language's, or what each of its components has
static shared_no no_of_component(const shared_api *api, const loc at, const char *name)
{
    shared_no no = shared_no_word(api->to, at, name);
    const char *has = api->to == SHARED_CPP ? component_has(name) : NULL;
    if (has) no.why = shared_format("every component of Unreal's has '%s'", has);
    if (api->to == SHARED_TYPESCRIPT && listed(typescript_component, name)) no.why = shared_format("%s has '%s' on every component", shared_language_name(api->to), name);
    return no;
}

void shared_find_members(const shared_api *api, shared *s)
{
    s->members.count = 0;
    for (int i = 0; i < api->all.count; i++) {
        const shared *of = &api->all.items[i];
        const bool event = api->to == SHARED_GDSCRIPT && shared_is_event(of->d);
        const int from = event ? around(of->d, s->d) : -1;
        bool its = from >= 0;
        for (int k = 0; k < of->on.count; k++) its |= of->on.items[k] == s->d;
        if (!its) continue;
        if (of->no.why) {
            leave_member(s, of, of->no);
            continue;
        }
        const bool own = api->to == SHARED_CSHARP && s->node && strcmp(s->node, of->called) == 0; // (C# has no member called as its class)
        if (own || (api->to != SHARED_CSHARP && taken(api, of->called, NAME_NODE))) {
            shared_no no = no_of_component(api, of->d->at, of->called);
            if (own) no.why = shared_format("C# can't have it on a component that is called '%s' too", of->called);
            leave_member(s, of, no);
            continue;
        }
        const char *twin = NULL;
        for (int local = 0; local < 2 && !twin; local++) {
            const decl *part = local ? s->d->local_part : s->d;
            for (int k = 0; part && k < part->fields.count && !twin; k++)
                if (!part->fields.items[k].hidden && same_member(api, str_to_cstr(part->fields.items[k].name), of->called)) twin = "its field";
        }
        for (int k = 0; k < api->all.count && !twin; k++) { // Another's of the name: the nearest event has it, and of two as near the first
            const shared *other = &api->all.items[k];
            if (other == of || other->no.why || !same_member(api, other->called, of->called)) continue;
            const int its_from = api->to == SHARED_GDSCRIPT && shared_is_event(other->d) ? around(other->d, s->d) : -1;
            bool sent = false;
            for (int n = 0; n < other->on.count; n++) sent |= other->on.items[n] == s->d;
            if ((its_from >= 0 && event && (its_from < from || (its_from == from && k < i))) || (its_from >= 0 && !event) || (sent && !event && k < i))
                twin = shared_format("the %s %s", shared_is_event(other->d) ? "event" : "command", shared_whole_name(other->d));
        }
        if (twin) {
            leave_member(s, of, (shared_no){shared_format("%s can't have it on %s beside %s, as '%s' is what it calls both", shared_language_name(api->to), shared_whole_name(s->d), twin, of->called),
                "rename one of them", of->d->at, false});
            continue;
        }
        vec_push(s->members, ((shared_member){of->called, of}));
    }
}

bool shared_field_fits(const shared_api *api, shared *s, const field *f)
{
    if (shared_name_free(api, s, f->name)) return true;
    const char *name = str_to_cstr(f->name);
    shared_leave_out(s, name, s->d->kind == DECL_COMPONENT ? no_of_component(api, f->at, name) : shared_no_word(api->to, f->at, name));
    return false;
}

// ---------------------------------------------------------------------------
// Constants

int shared_parts(const type_kind kind)
{
    switch (kind) {
    case TY_FLOAT2: case TY_INT2: return 2;
    case TY_FLOAT3: case TY_INT3: return 3;
    case TY_FLOAT4: case TY_QUATERNION: case TY_COLOR: return 4;
    default: return 1;
    }
}

bool shared_whole_parts(const type_kind kind)
{
    return kind == TY_INT2 || kind == TY_INT3;
}

typedef struct number {
    bool whole, single; // An int's, and a float's: neither for a double
    int64_t i;
    double r;
} number;

static number real(const double r, const bool single)
{
    return (number){.single = single, .r = single ? (double)(float)r : r};
}

static double as_real(const number n)
{
    return n.whole ? (double)n.i : n.r;
}

// A constant's number, as the game works it out: a float's in single precision
static bool number_of(const expr *e, number *out, const int depth)
{
    if (!e || depth > 64) return false;
    const decl *constant = (e->kind == E_NAME || e->kind == E_MEMBER) && e->bind == BIND_CONST ? e->constant : NULL;
    if (constant) {
        if (constant->build_fn || constant->is_tweak || !number_of(constant->value, out, depth + 1)) return false;
        if (constant->return_type.kind == TY_FLOAT || constant->return_type.kind == TY_DOUBLE) *out = real(as_real(*out), constant->return_type.kind == TY_FLOAT);
        return true;
    }
    number a, b;
    switch (e->kind) {
    case E_INT:
        *out = (number){.whole = true, .i = e->int_value};
        return true;
    case E_FLOAT: {
        if (e->is_degrees) {
            *out = real((double)e->float_value, true);
            return true;
        }
        char digits[80];
        int n = 0;
        for (int i = 0; i < e->text.len && n + 1 < (int)sizeof digits; i++)
            if (e->text.ptr[i] != '_') digits[n++] = e->text.ptr[i];
        digits[n] = '\0';
        *out = e->is_double ? real(strtod(digits, NULL), false) : (number){.single = true, .r = (double)strtof(digits, NULL)};
        return true;
    }
    case E_UNARY:
        if ((e->op != T_MINUS && e->op != T_PLUS) || !number_of(e->lhs, &a, depth + 1)) return false;
        if (e->op == T_MINUS) a.i = -a.i, a.r = -a.r;
        *out = a;
        return true;
    case E_BINARY:
        if (!number_of(e->lhs, &a, depth + 1) || !number_of(e->rhs, &b, depth + 1)) return false;
        if (a.whole && b.whole) {
            if (llabs(a.i) > INT32_MAX || llabs(b.i) > INT32_MAX) return false; // So that none of these passes a long
            if ((e->op == T_SLASH || e->op == T_PERCENT) && !b.i) return false;
            const int64_t i = e->op == T_PLUS ? a.i + b.i : e->op == T_MINUS ? a.i - b.i : e->op == T_STAR ? a.i * b.i : e->op == T_SLASH ? a.i / b.i
                            : e->op == T_PERCENT ? a.i % b.i : INT64_MAX;
            *out = (number){.whole = true, .i = i};
            return i != INT64_MAX;
        }
        {
            const bool single = (a.whole || a.single) && (b.whole || b.single);
            const double l = single ? (double)(float)as_real(a) : as_real(a), r = single ? (double)(float)as_real(b) : as_real(b);
            if ((e->op != T_PLUS && e->op != T_MINUS && e->op != T_STAR && e->op != T_SLASH) || (e->op == T_SLASH && r == 0)) return false;
            *out = real(e->op == T_PLUS ? l + r : e->op == T_MINUS ? l - r : e->op == T_STAR ? l * r : l / r, single);
        }
        return true;
    default:
        return false;
    }
}

// The numbers of a vector's, a quaternion's or a color's constant into `out`, from its place `*at` on
static bool parts_of(const expr *e, const type_kind kind, double out[4], int *at, const int depth)
{
    if (!e || depth > 64) return false;
    const int count = shared_parts(kind);
    const decl *constant = (e->kind == E_NAME || e->kind == E_MEMBER) && e->bind == BIND_CONST ? e->constant : NULL;
    if (constant) return !constant->build_fn && !constant->is_tweak && parts_of(constant->value, constant->return_type.kind == TY_ERROR ? kind : constant->return_type.kind, out, at, depth + 1);
    if (count == 1) {
        number n;
        if (*at >= 4 || !number_of(e, &n, depth + 1)) return false;
        out[(*at)++] = as_real(n);
        return true;
    }
    const int from = *at;
    if (from + count > 4) return false;
    if (e->kind == E_MEMBER && e->object && e->object->kind == E_NAME && str_eq_c(e->object->name, "quaternion") && str_eq_c(e->member, "identity")) {
        for (int i = 0; i < 4; i++) out[(*at)++] = i == 3;
        return true;
    }
    if (e->kind == E_UNARY && e->op == T_MINUS && kind != TY_QUATERNION) {
        if (!parts_of(e->lhs, kind, out, at, depth + 1)) return false;
        for (int i = from; i < *at; i++) out[i] = -out[i];
        return true;
    }
    if (e->kind != E_CALL || e->call != CALL_CONSTRUCT || (e->ctor != CTOR_COMPONENTS && e->ctor != CTOR_SPLAT && e->ctor != CTOR_COLOR)) return false;
    for (int i = 0; i < e->args.count; i++)
        if (!parts_of(e->args.items[i], e->args.items[i]->type.kind, out, at, depth + 1)) return false;
    if (e->ctor == CTOR_SPLAT)
        while (*at < from + count) out[*at] = out[from], ++*at;
    if (e->ctor == CTOR_COLOR && *at == from + 3) out[(*at)++] = 1;
    return *at == from + count;
}

shared_value shared_value_of(const expr *e, const type t)
{
    if (!e || e->kind == E_DEFAULT || e->kind == E_NULL || (e->kind == E_LIST && !e->args.count) || (e->kind == E_LITERAL && !e->inits.count))
        return (shared_value){.kind = SHARED_ZERO};
    shared_value v = {0};
    if (shared_parts(t.kind) > 1) {
        int at = 0;
        if (parts_of(e, t.kind, v.parts, &at, 0)) v.kind = SHARED_PARTS;
        return v;
    }
    const decl *constant = (e->kind == E_NAME || e->kind == E_MEMBER) && e->bind == BIND_CONST ? e->constant : NULL;
    number n;
    switch (t.kind) {
    case TY_INT: case TY_LONG: case TY_BYTE:
        if (!number_of(e, &n, 0) || !n.whole) return v;
        if ((t.kind == TY_INT && n.i != (int32_t)n.i) || (t.kind == TY_BYTE && n.i != (uint8_t)n.i)) return v;
        v.kind = SHARED_WHOLE;
        v.whole = n.i;
        return v;
    case TY_FLOAT: case TY_DOUBLE:
        if (!number_of(e, &n, 0)) return v;
        v.real = real(as_real(n), t.kind == TY_FLOAT).r;
        if (v.real - v.real == 0) v.kind = SHARED_REAL; // Not past a float's end, which nothing writes as a number
        return v;
    default:
        break;
    }
    if (constant) return constant->build_fn || constant->is_tweak ? v : shared_value_of(constant->value, t);
    if (t.kind == TY_BOOL && e->kind == E_BOOL) {
        v.kind = SHARED_BOOL;
        v.truth = e->bool_value;
    } else if (t.kind == TY_STRING && e->kind == E_STRING) {
        v.kind = SHARED_TEXT;
        v.text = e->text;
    } else if (t.kind == TY_ENUM && e->kind == E_MEMBER && e->enum_member) {
        v.kind = SHARED_MEMBER;
        v.member = e->enum_member;
    }
    return v;
}
