#include "unreal_api.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "shared_api.h"

// Its reason, for one that C++ can't have: false. What asks for it is told so, and nothing is said where nothing does, as
// the match may have it for Purr of its own
static bool without(shared *s, const char *why, const char *fix)
{
    return shared_refuse(s, s->d->at, why, fix);
}

// "Duel.Player.rows of Duel.purr, line 3, isn't in C++: ..."
static const char *isnt_there(const decl *of, const char *name, const loc at, const shared_no *no)
{
    const char *file = of->unit->src->path;
    for (const char *c = file; *c; c++)
        if (*c == '/' || *c == '\\') file = c + 1;
    return shared_format("%s of %s, line %d, isn't in C++: %s. %c%s.", name, file, at.line, no->why, (char)(no->fix[0] & ~0x20), no->fix + 1);
}

// ...in a static_assert
static void put_said(sb *out, const char *why)
{
    for (const char *c = why; *c; c++) sb_printf(out, *c == '"' || *c == '\\' ? "\\%c" : "%c", *c);
}

static bool check_name(const shared_api *a, shared *s, const str name)
{
    return shared_name_fits(a, s, s->d->at, name);
}

// Whether C++ calls it: a function, or a command
static bool is_called(const decl *d)
{
    return shared_is_function(d) || shared_is_command(d);
}

// ---------------------------------------------------------------------------
// Defaults: a field's and a parameter's, as the C++ of the same value

static void put_real(sb *out, const type_kind kind, const double v)
{
    char number[40];
    snprintf(number, sizeof number, kind == TY_DOUBLE ? "%.17g" : "%.9g", v);
    sb_printf(out, "%s%s%s", number, strpbrk(number, ".e") ? "" : ".0", kind == TY_DOUBLE ? "" : "f");
}

// A constant's value as C++ of `t`. False for one this doesn't say
static bool put_value(shared_api *a, sb *out, const shared_value *v, const type t)
{
    switch (v->kind) {
    case SHARED_BOOL: sb_put(out, v->truth ? "true" : "false"); return true;
    case SHARED_WHOLE: sb_printf(out, "%lld", (long long)v->whole); return true;
    case SHARED_REAL: put_real(out, t.kind, v->real); return true;
    case SHARED_TEXT: sb_printf(out, "TEXT(\"" STR_FMT "\")", STR_ARG(v->text)); return true;
    case SHARED_MEMBER: sb_printf(out, "%s::" STR_FMT, shared_type_name(a, t.decl), STR_ARG(v->member->name)); return true;
    case SHARED_PARTS:
        sb_printf(out, "%s(", shared_type(a, -1, t));
        for (int i = 0; i < shared_parts(t.kind); i++) {
            sb_put(out, i ? ", " : "");
            if (shared_whole_parts(t.kind)) sb_printf(out, "%d", (int)v->parts[i]);
            else put_real(out, TY_FLOAT, v->parts[i]);
        }
        sb_put(out, ")");
        return true;
    default: return false;
    }
}

// What a value nothing sets is, which C++ leaves as it was for a number: NULL for a type that starts as Purr's does
static const char *zero_of(const shared_api *a, const type t)
{
    switch (t.kind) {
    case TY_BOOL: return "false";
    case TY_BYTE: case TY_INT: case TY_LONG: return "0";
    case TY_FLOAT: return "0.0f";
    case TY_DOUBLE: return "0.0";
    case TY_FLOAT2: return "FVector2D(0, 0)";
    case TY_FLOAT3: return "FVector(0, 0, 0)";
    case TY_FLOAT4: return "FVector4(0, 0, 0, 0)";
    case TY_QUATERNION: return "FQuat(0, 0, 0, 0)";
    case TY_COLOR: return "FLinearColor(0, 0, 0, 0)";
    case TY_INT2: return "FIntPoint(0, 0)";
    case TY_INT3: return "FIntVector(0, 0, 0)";
    case TY_ENTITY: return "nullptr";
    case TY_ENUM:
        for (int i = 0; i < t.decl->members.count; i++)
            if (!t.decl->members.items[i].number) return shared_format("%s::" STR_FMT, shared_type_name(a, t.decl), STR_ARG(t.decl->members.items[i].name));
        return shared_format("%s(0)", shared_type_name(a, t.decl));
    default: return NULL;
    }
}

// In `out`, or nothing where C++'s own is the same. False for one C++ can't have
static bool default_of(shared_api *a, shared *s, const str name, const expr *written, const type t, sb *out)
{
    const shared_value value = shared_value_of(written, t);
    if (value.kind == SHARED_ZERO) {
        const char *zero = zero_of(a, t);
        if (zero) sb_put(out, zero);
        return true;
    }
    return put_value(a, out, &value, t) || without(s, shared_format("C++ can't have the default of '" STR_FMT "'", STR_ARG(name)), SHARED_DEFAULT_FIX);
}

// ---------------------------------------------------------------------------
// The header

// A namespace's name with `between` where Purr's has a dot: Combat.Rules is Combat::Rules
static const char *space_name(const shared_space *s, const char *between)
{
    sb name = {0};
    for (const char *c = s->name; *c; c++) {
        if (*c == '.') sb_put(&name, between);
        else sb_putn(&name, c, 1);
    }
    return name.data;
}

static void put_doc(sb *out, const char *indent, const char *doc)
{
    if (!doc || !*doc) return;
    sb_printf(out, "%s/** ", indent);
    for (const char *p = doc; *p; p++) {
        if (*p == '*' && p[1] == '/') continue;
        if (*p == '\n') sb_printf(out, "\n%s * ", indent);
        else sb_putn(out, p, 1);
    }
    sb_put(out, " */\n");
}

static bool fits_byte(const decl *d)
{
    bool zero = false;
    for (int i = 0; i < d->members.count; i++) {
        zero |= !d->members.items[i].number;
        if (d->members.items[i].number < 0 || d->members.items[i].number > 255) return false;
    }
    return zero;
}

// Blueprints have enums of one byte with a member that is 0, and what holds another isn't theirs either
static bool in_blueprints(const type t)
{
    if (t.kind == TY_ENUM) return fits_byte(t.decl);
    if (t.kind == TY_LIST || t.kind == TY_SET) return in_blueprints(shared_item(t, 0));
    if (t.kind == TY_MAP) return in_blueprints(shared_item(t, 0)) && in_blueprints(shared_item(t, 1));
    return true;
}

// Unreal's header tool reads these as a UFUNCTION's default, and no others
static bool in_node(const type t)
{
    return shared_parts(t.kind) == 1 || t.kind == TY_FLOAT2 || t.kind == TY_FLOAT3;
}

static bool put_enum(const shared_api *a, sb *out, shared *s)
{
    const decl *d = s->d;
    const bool blueprints = fits_byte(d);
    sb text = {0};
    put_doc(&text, "", outline_doc(d->unit->src, d->at, false));
    sb_printf(&text, "UENUM(%smeta = (Purr = \"%s\"))\nenum class %s : %s\n{\n", blueprints ? "BlueprintType, " : "", shared_whole_name(d), shared_type_name(a, d), blueprints ? "uint8" : "int32");
    for (int i = 0; i < d->members.count; i++) {
        const enum_member *m = &d->members.items[i];
        if (memchr(m->name.ptr, ' ', (size_t)m->name.len)) {
            return without(s, "C++ can't have an enum of kinds of data", "share an enum of names alone, and a struct beside it");
        }
        if (m->number != (int32_t)m->number) return without(s, "C++ can't have an enum with a number past an int's", "give its members smaller ones");
        if (!check_name(a, s, m->name)) return false;
        put_doc(&text, "\t", outline_member_doc(d, m->at));
        sb_printf(&text, "\t" STR_FMT " = %lld,\n", STR_ARG(m->name), (long long)m->number);
    }
    sb_putn(out, text.data, text.len);
    sb_put(out, "};\n\n");
    return true;
}

static const char *cased_twin(const field *f, const field *twin)
{
    return shared_format("C++ can't have '" STR_FMT "' beside '" STR_FMT "', as Unreal's tools take the two for one", STR_ARG(f->name), STR_ARG(twin->name));
}

static bool put_struct(shared_api *a, sb *out, shared *s)
{
    const decl *d = s->d;
    if (s->written || s->no.why) return s->written;
    if (s->writing) return without(s, "C++ can't have a struct with itself in it", "keep the items in one list, and their places in it as ints");
    s->writing = true;
    for (int i = 0; i < d->fields.count; i++) { // Those it holds first, as C++ reads a file from its top
        const type t = d->fields.items[i].type;
        for (int k = 0; k < (t.kind == TY_MAP ? 2 : 1); k++) {
            const type in = shared_contains(t) ? shared_item(t, k) : t;
            shared *held = in.kind == TY_STRUCT ? shared_of(a, in.decl) : NULL;
            if (held && held->space == s->space) put_struct(a, out, held);
        }
    }
    s->writing = false;
    if (s->no.why) return false;
    sb text = {0};
    put_doc(&text, "", outline_doc(d->unit->src, d->at, false));
    sb_printf(&text, "USTRUCT(BlueprintType, meta = (Purr = \"%s\"))\nstruct " UNREAL_API_MACRO " %s%s\n{\n\tGENERATED_BODY()\n", shared_whole_name(d), shared_type_name(a, d),
        shared_is_event(d) ? " : public FMatchEvent" : "");
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (f->hidden || f->is_local) continue;
        const char *cpp = shared_type(a, s->space, f->type);
        const field *twin = shared_cased_twin(d, i);
        sb value = {0};
        if (!cpp) return shared_refuse_type(a, s, f->at, shared_format("the field '" STR_FMT "'", STR_ARG(f->name)), f->type);
        if (twin) return shared_refuse(s, f->at, cased_twin(f, twin), "rename one of them");
        if (!check_name(a, s, f->name) || !default_of(a, s, f->name, f->default_value, f->type, &value)) return false;
        sb_put(&text, "\n");
        put_doc(&text, "\t", outline_member_doc(d, f->at));
        if (in_blueprints(f->type)) sb_printf(&text, "\tUPROPERTY(EditAnywhere, BlueprintReadWrite, Category = \"%s\")\n", space_name(&a->spaces.items[s->space], "|"));
        else sb_put(&text, "\tUPROPERTY(EditAnywhere)\n");
        sb_printf(&text, "\t%s " STR_FMT "%s%s;\n", cpp, STR_ARG(f->name), value.len ? " = " : "", value.len ? value.data : "");
    }
    for (int i = 0; i < d->methods.count + d->generic_methods.count; i++) {
        const decl *m = i < d->methods.count ? d->methods.items[i] : d->generic_methods.items[i - d->methods.count];
        if (m->builtin || m->is_operator || m->generic_of || !shared_name_free(a, s, m->name)) continue;
        sb_printf(&text, "\n\ttemplate <typename... T> void " STR_FMT "(T&&...) const { static_assert(sizeof...(T) > 1000, \"%s." STR_FMT " isn't in C++: a shared struct has its fields "
                         "alone there. Share a function that takes one.\"); }\n", STR_ARG(m->name), shared_whole_name(d), STR_ARG(m->name));
    }
    sb_putn(out, text.data, text.len);
    sb_put(out, "};\n\n");
    s->written = true;
    return true;
}

// A field of a component's, as a UPROPERTY of its class, which goes without one C++ can't have. `local`: what this machine
// alone has of it
static void put_member(shared_api *a, sb *out, shared *s, const field *f, const bool local, const char *category)
{
    const char *cpp = shared_type(a, s->space, f->type);
    if (!cpp) shared_leave_type(a, s, f);
    if (!cpp || !shared_field_fits(a, s, f)) return;
    const shared_value value = shared_value_of(f->default_value, f->type);
    const char *zero = value.kind == SHARED_ZERO ? zero_of(a, f->type) : NULL;
    sb start = {0};
    if (zero) sb_put(&start, zero);
    if (value.kind != SHARED_ZERO && !put_value(a, &start, &value, f->type)) {
        shared_leave_out(s, str_to_cstr(f->name), (shared_no){shared_format("C++ can't have the default of '" STR_FMT "'", STR_ARG(f->name)), SHARED_DEFAULT_FIX, f->at, false});
        return;
    }
    const char *doc = outline_member_doc(s->d, f->at);
    sb_put(out, "\n");
    put_doc(out, "\t", local ? shared_format("%s%sThis machine's alone: the match and the other players don't have it.", doc ? doc : "", doc ? "\n" : "") : doc);
    const bool blueprints = in_blueprints(f->type);
    if (local) sb_printf(out, "\tUPROPERTY(Transient, VisibleAnywhere, %sCategory = \"%s\", meta = (Local))\n", blueprints ? "BlueprintReadOnly, " : "", category);
    else sb_printf(out, "\tUPROPERTY(EditAnywhere, %sCategory = \"%s\")\n", blueprints ? "BlueprintReadWrite, " : "", category);
    sb_printf(out, "\t%s " STR_FMT "%s%s;\n", cpp, STR_ARG(f->name), start.len ? " = " : "", start.len ? start.data : "");
}

// By value, or as C++ passes what isn't a number
static const char *passed(const type t, const char *cpp)
{
    switch (t.kind) {
    case TY_STRING: case TY_FLOAT2: case TY_FLOAT3: case TY_FLOAT4: case TY_QUATERNION: case TY_COLOR: case TY_STRUCT: case TY_LIST: case TY_SET: case TY_MAP:
        return shared_format("const %s& ", cpp);
    default:
        return shared_format("%s ", cpp);
    }
}

// What a command is given, as the parameters of a method of the component `on`, or (NULL) of a function of its namespace, in
// the header of the namespace `from`. `node`: as a Blueprint's, by value, with a default only where Unreal's header tool can
// read each
static bool put_values(shared_api *a, sb *out, shared *s, const shared *on, const int from, const bool node, const bool defaults)
{
    const decl *d = s->d;
    const int needed = shared_values_needed(a, d);
    for (int i = 0, given = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i], *twin = shared_cased_twin(d, i);
        if (f->hidden) continue;
        const char *cpp = shared_type(a, from, f->type), *beside = on ? shared_unreal_beside(on->d, f->name) : NULL;
        if (!cpp) return shared_refuse_type(a, s, f->at, shared_format("the value '" STR_FMT "'", STR_ARG(f->name)), f->type);
        if (twin) return shared_refuse(s, f->at, cased_twin(f, twin), "rename one of them");
        if (!check_name(a, s, f->name)) return false;
        sb_put(out, given++ ? ", " : "");
        if (node && beside) sb_printf(out, "UPARAM(DisplayName = \"%s\") ", shared_title(f->name));
        sb_printf(out, "%s%s", node ? shared_format("%s ", cpp) : passed(f->type, cpp), beside ? beside : str_to_cstr(f->name));
        sb value = {0};
        if (i < needed || (node && !defaults)) continue;
        if (!default_of(a, s, f->name, f->default_value, f->type, &value)) return false;
        sb_printf(out, " = %s", value.len ? value.data : "{}");
    }
    return true;
}

// A command, as the method that sends it to the entity of the component `on`, or (NULL) the function that sends it to the
// match, which `node` is the Blueprint's of. A Blueprint has a component's own, or one beside it that the header tool can read
static bool put_command(shared_api *a, sb *out, shared *s, const shared *on, const int from, const bool node)
{
    const decl *d = s->d;
    const char *name = str_to_cstr(d->name), *doc = outline_doc(d->unit->src, d->at, false);
    const int needed = shared_values_needed(a, d);
    bool blueprints = true, defaults = true;
    sb given = {0}, code = {0}, drawn = {0};
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (f->hidden) continue;
        const char *beside = on ? shared_unreal_beside(on->d, f->name) : NULL;
        blueprints &= in_blueprints(f->type);
        defaults &= i < needed || in_node(f->type);
        sb_printf(&given, ", %s", beside ? beside : str_to_cstr(f->name));
    }
    if (!put_values(a, &code, s, on, from, false, true) || !put_values(a, &drawn, s, on, from, true, defaults)) return false;
    if (node && !blueprints) return true;
    const char *takes = code.len ? code.data : "", *its = drawn.len ? drawn.data : "", *values = given.len ? given.data : "";
    const char *sends = shared_format("Purr::SendShared(%s, TEXT(\"%s\")%s);", on ? "this" : "nullptr", shared_whole_name(d), values);
    const char *marked = shared_format("UFUNCTION(BlueprintCallable, Category = \"%s\"", space_name(&a->spaces.items[from], "|"));
    const bool one = on && blueprints && defaults;
    sb_put(out, "\n");
    put_doc(out, "\t", doc);
    if (node) {
        sb_printf(out, "\t%s)\n\tstatic void %s(%s) { %s::%s(%s); }\n", marked, name, its, space_name(&a->spaces.items[s->space], "::"), name, *values ? values + 2 : "");
        return true;
    }
    if (one) sb_printf(out, "\t%s)\n", marked);
    sb_printf(out, "\t%svoid %s(%s) { %s }\n", on ? "" : "inline ", name, one ? its : takes, sends);
    if (!on || !blueprints || one) return true;
    sb_put(out, "\n");
    put_doc(out, "\t", doc);
    sb_printf(out, "\t%s, meta = (DisplayName = \"%s\"))\n\tvoid K2_%s(%s) { %s }\n", marked, shared_title(d->name), name, its, sends);
    return true;
}

// A component, as the class of what an Actor has in the editor: its fields, a method for each command its entity is sent, and
// why it goes without each that C++ can't have. False where that is new of a command, which others may have too
static bool put_component(shared_api *a, sb *out, shared *s)
{
    const decl *d = s->d;
    const shared_space *in = &a->spaces.items[s->space];
    const char *category = space_name(in, "|"), *type = shared_type_name(a, d);
    put_doc(out, "", outline_doc(d->unit->src, d->at, false));
    sb_printf(out, "UCLASS(ClassGroup = (Purr), meta = (%sBlueprintSpawnableComponent, Purr = \"%s\"))\nclass " UNREAL_API_MACRO " %s : public USimulatedComponent\n{\n\tGENERATED_BODY()\n\npublic:",
        in->alone ? shared_format("DisplayName = \"%s\", ", shared_title(d->name)) : "", shared_whole_name(d), type);
    s->without.count = 0; // Said of it the time before
    for (int local = 0; local < 2; local++) {
        const decl *of = local ? d->local_part : d;
        for (int i = 0; of && i < of->fields.count; i++) {
            const field *f = &of->fields.items[i], *twin = shared_cased_twin(of, i);
            if (f->hidden || (f->is_local && !local)) continue;
            if (twin) shared_leave_out(s, str_to_cstr(f->name), (shared_no){cased_twin(f, twin), "rename one of them", f->at, false});
            else put_member(a, out, s, f, local, category);
        }
    }
    const int fields = s->without.count;
    shared_leave_methods(a, s);
    shared_find_members(a, s);
    if (s->members.count) sb_printf(out, "\n\tusing FPurrShared = %s; // SendCommand<&%s::%s>(...) calls it\n", type, type, s->members.items[0].called);
    for (int i = 0; i < s->members.count; i++) {
        shared *of = shared_of(a, s->members.items[i].of->d);
        if (!put_command(a, out, of, s, s->space, false)) return false;
    }
    for (int i = 0; i < s->without.count; i++) {
        const shared_part *part = &s->without.items[i];
        const char *whole = part->of ? shared_whole_name(part->of) : shared_format("%s.%s", shared_whole_name(d), part->called);
        const char *why = isnt_there(part->of ? part->of : d, whole, part->no.at, &part->no);
        if (i < fields) sb_printf(out, "\n\t// %s::%s: %s\n", type, part->called, why); // As compiler/unreal finds it
        else if (shared_name_free(a, s, str_from(part->called))) {
            sb_printf(out, "\n\ttemplate <typename... T> void %s(T&&...) const { static_assert(sizeof...(T) > 1000, \"", part->called);
            put_said(out, why);
            sb_put(out, "\"); }\n");
        } else sb_printf(out, "\n\t// %s::%s: %s\n", type, part->called, why);
    }
    sb_put(out, "};\n\n");
    return true;
}

// `node`: as the static of the library Blueprints call it from, which calls the other
static bool put_function(shared_api *a, sb *out, shared *s, const bool node)
{
    const decl *d = s->d;
    const char *space = space_name(&a->spaces.items[s->space], "::");
    const char *result = d->return_type.kind == TY_VOID ? "void" : shared_type(a, s->space, d->return_type);
    if (!result) return shared_refuse_type(a, s, d->at, "what it gives", d->return_type);
    if (d->return_type.kind == TY_COMPONENT)
        return shared_refuse(s, d->at, shared_format("C++ can't have what it gives, a component by itself, which is an Actor's (%s)", shared_whole_name(d->return_type.decl)),
            "give a struct with the values, or the Entity that has it");
    sb params = {0}, given = {0};
    bool blueprints = in_blueprints(d->return_type), changes = false, defaults = true;
    for (int i = 0; i < d->params.count; i++) {
        const param *p = &d->params.items[i];
        blueprints &= in_blueprints(p->type);
        defaults &= !p->default_value || in_node(p->type);
    }
    for (int i = 0; i < d->params.count; i++) {
        const param *p = &d->params.items[i];
        const char *cpp = shared_type(a, s->space, p->type);
        if (!cpp) return shared_refuse_type(a, s, p->at, shared_format("the parameter '" STR_FMT "'", STR_ARG(p->name)), p->type);
        if (!check_name(a, s, p->name)) return false;
        // A component is its Actor's, which a pointer names: a change is seen as in Purr, and one that only reads it says const
        const bool component = p->type.kind == TY_COMPONENT;
        if (component && p->is_out)
            return shared_refuse(s, p->at, shared_format("C++ can't have a function that makes a component, as '" STR_FMT "', which is an Actor's", STR_ARG(p->name)),
                "take it as mut, and change it where it is");
        changes |= p->mode == PARAM_MUT || p->is_out;
        const bool mut = p->mode == PARAM_MUT && !p->is_out && !component;
        sb_put(&params, i ? ", " : "");
        if (component && p->mode != PARAM_MUT) sb_put(&params, "const ");
        if (mut) sb_put(&params, "UPARAM(ref) "); // As Unreal says it: without, a T& is what the function gives
        // A node's by value, as Blueprint wants a wire to a const FCombatStats&
        sb_put(&params, mut || p->is_out ? shared_format("%s& ", cpp) : node ? shared_format("%s ", cpp) : passed(p->type, cpp));
        sb_putn(&params, p->name.ptr, (size_t)p->name.len);
        sb value = {0};
        if (p->default_value && !default_of(a, s, p->name, p->default_value, p->type, &value)) return false;
        if (p->default_value && (!node || defaults)) sb_printf(&params, " = %s", value.len ? value.data : "{}");
        sb_printf(&given, "%s" STR_FMT, i ? ", " : "", STR_ARG(p->name));
    }
    if (node && !blueprints) return true;
    sb_put(out, "\n");
    put_doc(out, "\t", outline_doc(d->unit->src, d->at, false));
    const bool gives = d->return_type.kind != TY_VOID;
    const char *takes = params.data ? params.data : "";
    if (node) {
        sb_printf(out, "\tUFUNCTION(%s, Category = \"%s\")\n\tstatic %s " STR_FMT "(%s) { %s%s::" STR_FMT "(%s); }\n", gives && !changes ? "BlueprintPure" : "BlueprintCallable", space_name(&a->spaces.items[s->space], "|"), result,
            STR_ARG(d->name), takes, gives ? "return " : "", space, STR_ARG(d->name), given.data ? given.data : "");
        return true;
    }
    sb_printf(out, "\tinline %s " STR_FMT "(%s) { ", result, STR_ARG(d->name), takes);
    if (gives) sb_printf(out, "return Purr::Outside<%s>(TEXT(\"%s::" STR_FMT "\")); }\n", result, space, STR_ARG(d->name));
    else sb_printf(out, "Purr::OnlySimulated(TEXT(\"%s::" STR_FMT "\")); }\n", space, STR_ARG(d->name));
    return true;
}

// Its text, once C++ can have it, or why it can't: false then, as what holds it can't be there either
static bool put_shared(shared_api *a, shared *s, sb *types, sb *functions, sb *nodes)
{
    if (s->no.why) return true;
    if (s->d->kind == DECL_ENUM) return put_enum(a, types, s);
    if (s->d->kind == DECL_STRUCT || shared_is_event(s->d)) return put_struct(a, types, s);
    if (s->d->kind == DECL_COMPONENT) return put_component(a, types, s);
    if (shared_is_command(s->d)) return put_command(a, functions, s, NULL, s->space, false) && put_command(a, nodes, s, NULL, s->space, true);
    return put_function(a, functions, s, false) && put_function(a, nodes, s, true);
}

// What C++ asks for and can't have says so where it's asked for: a function in the compiler's own words, and a type in the
// header, as C++ has no such words for one
static void put_without(const shared_api *a, sb *types, sb *functions, const shared *s)
{
    const decl *d = s->d;
    const char *why = isnt_there(d, shared_whole_name(d), d->at, &s->no);
    const bool function = is_called(d);
    for (int i = 0; function && &a->all.items[i] != s; i++) { // One of the name says it for both
        const shared *other = &a->all.items[i];
        if (other->space == s->space && other->no.why && is_called(other->d) && str_eq(other->d->name, d->name)) return;
    }
    if (!function || !shared_name_free(a, s, d->name)) {
        sb_printf(types, "// %s: %s\n\n", function ? s->called : shared_type_name(a, d), why); // As compiler/unreal finds it
        return;
    }
    sb_printf(functions, "\n\ttemplate <typename... T> void " STR_FMT "(T&&...) { static_assert(sizeof...(T) > 1000, \"", STR_ARG(d->name));
    put_said(functions, why);
    sb_put(functions, "\"); }\n");
}

// Every declaration C++ may have, in the namespaces it can have them in
static bool find(shared_api *a, const program *prog)
{
    shared_find(a, prog, SHARED_CPP, NULL);
    for (int i = 0; i < a->all.count; i++) {
        const shared *s = &a->all.items[i];
        for (int k = 0; k < i; k++) {
            const shared *other = &a->all.items[k];
            if (s->no.why || other->no.why || is_called(s->d) || is_called(other->d) || !shared_unreal_same(shared_type_name(a, s->d), shared_type_name(a, other->d))) continue;
            const char *name = shared_type_name(a, s->d), *its = shared_type_name(a, other->d);
            if (strcmp(name, its) == 0) diag_error_rule(s->d->at, "%s: C++'s name of it, %s, is %s's too", shared_whole_name(s->d), name, shared_whole_name(other->d));
            else diag_error_rule(s->d->at, "%s: Unreal takes C++'s name of it, %s, for that of %s, %s", shared_whole_name(s->d), name, shared_whole_name(other->d), its);
            diag_note_at(other->d->at, "rename this one or the other");
            return false;
        }
    }
    for (int i = 0; i < a->spaces.count; i++)
        for (int k = 0; k < i; k++) {
            const shared_space *s = &a->spaces.items[i], *other = &a->spaces.items[k];
            if (s->alone || other->alone || strcmp(space_name(s, ""), space_name(other, "")) != 0) continue;
            diag_error_rule(s->first->at, "namespace %s: C++'s name of its Blueprint nodes, %s, is namespace %s's too", s->name, shared_nodes_class(s), other->name);
            diag_note("rename one of them");
            return false;
        }
    return true;
}

// Whether a command gives a component of a namespace that is in a circle a type of another's
static bool crosses(const shared_api *a, const shared *s)
{
    for (int i = 0; !s->no.why && i < s->on.count; i++) {
        const int at = shared_of(a, s->on.items[i])->space;
        for (int k = 0; at >= 0 && a->spaces.items[at].seen == 1 && k < s->d->fields.count * 2; k++) {
            const type t = s->d->fields.items[k / 2].type, in = shared_contains(t) ? shared_item(t, t.kind == TY_MAP ? k % 2 : 0) : t;
            const shared *held = in.decl ? shared_of(a, in.decl) : NULL;
            if (held && held->space != at) return true;
        }
    }
    return false;
}

// Whether headers would include each other in a circle, of which C++ reads one before what it needs: it goes without the
// commands that close one, or else the namespace that does
static bool circles(shared_api *a, const int at)
{
    shared_space *s = &a->spaces.items[at];
    if (s->seen == 2) return false;
    if (s->seen == 1) {
        bool command = false;
        for (int i = 0; i < a->all.count; i++) command |= crosses(a, &a->all.items[i]);
        for (int i = 0; i < a->all.count; i++) {
            shared *one = &a->all.items[i];
            if (command ? crosses(a, one) : one->space == at)
                shared_refuse(one, one->d->at, "C++ can't have two namespaces that each hold the other's types", "put those types in one namespace");
        }
        return true;
    }
    s->seen = 1;
    for (int i = 0; i < s->uses.count; i++)
        if (circles(a, s->uses.items[i])) return true;
    s->seen = 2;
    return false;
}

// The namespaces whose file has `name`, and which C++ can't have: whoever includes one is told why. In the file of one it
// has, a line each (Windows and macOS have one file for Crates and crates); else the file's own error
static void put_no_spaces(const shared_api *a, const char *name, const bool alone, sb *out)
{
    const char *said = NULL;
    for (int i = 0; i < a->all.count; i++) {
        const shared *s = &a->all.items[i];
        const char *ns = str_to_cstr(s->d->unit->ns);
        if (!*ns || s->space >= 0 || s->on.count || (strcmp(ns, name) != 0 && !shared_same_file(SHARED_CPP, ns, name)) || (said && strcmp(said, ns) == 0)) continue;
        said = ns;
        const char *why = shared_format("namespace %s isn't in C++: %s. %c%s.", ns, s->no.why, (char)(s->no.fix[0] & ~0x20), s->no.fix + 1);
        sb_printf(out, alone ? "#error \"%s\"\n" : "// %s\n", why);
        if (alone) return;
    }
}

void unreal_api_print(const program *prog, sb *out)
{
    shared_api a;
    if (!find(&a, prog)) return;
    typedef struct parts {
        sb types, functions, nodes;
    } parts;
    VEC(parts) texts = {0};
    for (bool again = true; again;) { // What holds one that C++ can't have can't be there either
        again = false;
        texts.count = 0;
        for (int i = 0; i < a.all.count; i++) a.all.items[i].written = false;
        while (!shared_values_fit(&a)) {}
        for (int n = 0; n < a.spaces.count; n++) {
            shared_space *in = &a.spaces.items[n];
            in->uses.count = in->points.count = 0;
            parts its = {0};
            for (int kind = 0; kind < 4; kind++) // Enums, structs, components, then functions, each of which may take those before it
                for (int i = 0; i < a.all.count; i++) {
                    shared *s = &a.all.items[i];
                    const int is = s->d->kind == DECL_ENUM ? 0 : s->d->kind == DECL_STRUCT || shared_is_event(s->d) ? 1 : s->d->kind == DECL_COMPONENT ? 2 : 3;
                    if (s->space == n && is == kind) again |= !put_shared(&a, s, &its.types, &its.functions, &its.nodes);
                }
            in->reflects = its.types.len || its.nodes.len;
            vec_push(texts, its);
        }
        for (int n = 0; n < a.spaces.count; n++) a.spaces.items[n].seen = 0;
        for (int n = 0; n < a.spaces.count && !again; n++) again = circles(&a, n);
    }
    for (int n = 0; n < a.spaces.count; n++) {
        const shared_space *s = &a.spaces.items[n];
        if (!shared_has_space(&a, n)) {
            bool alone = !s->alone; // (The header of a namespace of its name says why there's no such component)
            for (int i = 0; i < a.spaces.count; i++)
                if (shared_same_file(SHARED_CPP, a.spaces.items[i].name, s->name) && (i < n || shared_has_space(&a, i))) alone = false;
            if (alone) {
                sb_printf(out, "\x01%s\t%s\n" UNREAL_API_MARK " Edit those: this file is written again.\n#pragma once\n\n", s->name, s->file ? s->file : "");
                put_no_spaces(&a, s->name, true, out);
            }
            continue;
        }
        parts *its = &texts.items[n];
        for (int i = 0; i < a.all.count; i++)
            if (a.all.items[i].space == n && a.all.items[i].no.why) put_without(&a, &its->types, &its->functions, &a.all.items[i]);
        sb *text = &its->types;
        put_no_spaces(&a, s->name, false, text);
        bool plain = false, commands = false;
        for (int i = 0; i < a.all.count; i++) {
            const shared *one = &a.all.items[i];
            if (one->space != n || !is_called(one->d)) continue;
            *(shared_is_command(one->d) ? &commands : &plain) = true;
        }
        const char *from = !commands ? "call them in simulated code" : plain ? "call them in simulated code, and the commands, which SendShared sends, anywhere" : "they're commands, for you to call anywhere";
        if (its->functions.len) sb_printf(text, "// The match runs these: %s\nnamespace %s\n{%s}\n\n", from, space_name(s, "::"), its->functions.data);
        if (its->nodes.len)
            sb_printf(text, "/** The same, as Blueprint nodes. */\nUCLASS(meta = (Purr = \"%s\"))\nclass " UNREAL_API_MACRO " %s : public UBlueprintFunctionLibrary\n{\n\tGENERATED_BODY()\n\npublic:%s};\n\n",
                s->name, shared_nodes_class(s), its->nodes.data);
        sb_printf(out, "\x01%s\t%s\n", s->name, s->file ? s->file : "");
        sb_put(out, UNREAL_API_MARK " Edit those: this file is written again.\n#pragma once\n\n#include \"CoreMinimal.h\"\n#include \"Kismet/BlueprintFunctionLibrary.h\"\n#include \"Simulated.h\"\n");
        for (int i = 0; i < s->uses.count; i++) sb_printf(out, "#include \"%s.purr.h\"\n", a.spaces.items[s->uses.items[i]].name);
        if (s->reflects) sb_printf(out, "#include \"%s.purr.generated.h\"\n", s->name);
        sb_put(out, "\n");
        for (int i = 0; i < s->points.count; i++) sb_printf(out, "class %s;\n%s", shared_type_name(&a, s->points.items[i]), i + 1 < s->points.count ? "" : "\n");
        size_t len = text->len;
        while (len && text->data[len - 1] == '\n') len--;
        sb_putn(out, text->data, len);
        sb_put(out, "\n");
    }
}
