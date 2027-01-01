// The project's interfaces, UINTERFACE() class UDamageable and its IDamageable, that simulated classes implement.
// A pointer to one, and a TScriptInterface, is the entity of what implements it, and a call
// through it is a virtual method's, whose overrides are those classes' own. A body the interface gives a method is each
// class's that has none of its own. Included by lower.c, above static_call.

// Which of the classes that implement an interface: a pointer to an Actor is one to it where the Actor's class does, and
// a component's where the component's does, though both are the one entity
typedef enum by { BY_ANY, BY_ACTORS, BY_PARTS } by;

// Whether `d` is the first of its line that implements `face`
static bool first_to(const decl *d, const decl *face)
{
    return d->simulated && is_a(d, face) && !(d->parent && is_a(d->parent, face));
}

static bool is_by(const decl *d, const by who)
{
    return who == BY_ANY || d->component == (who == BY_PARTS);
}

// Finds the classes that are, `firsts`: which there are, and what they derive from, is settled before any code is read
static void with_firsts(const lowering *l, const decl *of)
{
    decl *const face = (decl *)(uintptr_t)of;
    for (int i = 0; !face->firsts_known && i < l->prog.decls.count; i++)
        if (first_to(l->prog.decls.items[i], face)) vec_push(face->firsts, l->prog.decls.items[i]);
    face->firsts_known = true;
}

static bool any_to(const lowering *l, const decl *face, const int who)
{
    with_firsts(l, face);
    for (int i = 0; i < face->firsts.count; i++)
        if (is_by(face->firsts.items[i], (by)who)) return true;
    return false;
}

static by kind_of(const decl *d)
{
    return d->component ? BY_PARTS : BY_ACTORS;
}

static const char *const by_names[] = {"", "Actor", "Part"};

// Whether the entity `e` is of a class that implements `face`; with `gives`, `e` itself where it is, and none where it isn't
static char *implements(lowering *l, decl *face, const char *e, int who, const bool gives)
{
    use(l, face);
    if (who != BY_ANY && !any_to(l, face, who == BY_ACTORS ? BY_PARTS : BY_ACTORS)) who = BY_ANY;
    with_firsts(l, face);
    for (int i = 0; i < face->firsts.count; i++)
        if (is_by(face->firsts.items[i], (by)who)) use(l, face->firsts.items[i]);
    face->asked |= 1u << who | (gives ? 8u << who : 0);
    return text("Unreal%s%s_" STR_FMT "(%s, %s)", by_names[who], gives ? "As" : "Is", STR_ARG(face->name), world(l, false), e);
}

// After what asks for them
static void put_interfaces(lowering *l)
{
    for (int i = 0; i < l->prog.decls.count; i++) {
        const decl *face = l->prog.decls.items[i];
        for (int who = BY_ANY; face->asked && who <= BY_PARTS; who++) {
            if (!(face->asked & 1u << who)) continue;
            sb is = {0};
            with_firsts(l, face);
            for (int k = 0; k < face->firsts.count; k++) {
                const decl *d = face->firsts.items[k];
                if (is_by(d, (by)who)) sb_printf(&is, "%sworld.Has<%s>(e)", is.len ? " || " : "", part_name(d));
            }
            put(l, (loc){0}, "bool Unreal%sIs_" STR_FMT "(World world, Entity e) { return %s; }", by_names[who], STR_ARG(face->name), is.data);
            if (face->asked & 8u << who) put(l, (loc){0}, "Entity Unreal%sAs_" STR_FMT "(World world, Entity e) { return %s ? e : default; }", by_names[who], STR_ARG(face->name), is.data);
            put(l, (loc){0}, "");
        }
        if (l->said && face->used && face->face) sb_printf(&l->held, "interface\t" STR_FMT "\n", STR_ARG(face->name)); // Which one entity has one of (PurrBuild.cpp)
    }
}

// The name of the interface a class that Unreal knows it by is of: UDamageable's IDamageable. NULL where the match has none
static decl *face_named(const lowering *l, const str name)
{
    return name.len > 1 && name.ptr[0] == 'U' ? cpp_find(&l->prog, str_from(text("I%.*s", name.len - 1, name.ptr + 1))) : NULL;
}

// Why an interface has nothing of `who` to reach: nothing would come of the line
static void say_none(lowering *l, const loc at, const decl *face, const int who)
{
    if (!any_to(l, face, BY_ANY)) {
        SAY(l, at, "PUE0009: no simulated class implements " STR_FMT ", so there's none to reach", STR_ARG(face->name));
        NOTE(l, "derive one that does from ASimulatedActor or USimulatedComponent: class ACrate : public ASimulatedActor, public " STR_FMT, STR_ARG(face->name));
        return;
    }
    SAY(l, at, "PUE0009: no simulated %s implements " STR_FMT ", so this never finds one", who == BY_PARTS ? "component" : "Actor", STR_ARG(face->name));
    if (who == BY_ACTORS) NOTE(l, "a component does: Other->FindComponentByInterface<" STR_FMT ">() finds an Actor's", STR_ARG(face->name));
    else NOTE(l, "an Actor does: Cast<" STR_FMT ">(Other) is the Actor as one", STR_ARG(face->name));
}

static value none_or(char *s, decl *of)
{
    return (value){.s = s, .type = pointer_to(of), .compound = true, .asked = true};
}

// `v`, a pointer, as one to `to`, or nullptr where it isn't: Cast, where either is an interface
static value face_cast(lowering *l, const loc at, const value v, decl *to)
{
    decl *const from = v.type->of;
    use(l, to);
    if (is_a(from, to)) {
        value same = v;
        same.type = pointer_to(to);
        return same;
    }
    if (to->face) {
        if (!from->face) {
            if (any_to(l, to, kind_of(from))) return none_or(implements(l, to, v.s, kind_of(from), true), to);
            say_none(l, at, to, kind_of(from));
            return lost(l);
        }
        const bool actors = any_to(l, from, BY_ACTORS), parts = any_to(l, from, BY_PARTS);
        if (actors != parts) return none_or(implements(l, to, v.s, actors ? BY_ACTORS : BY_PARTS, true), to);
        const char *const e = named_once(l, v, at);
        return none_or(text("(%s ? %s : %s)", implements(l, from, e, BY_ACTORS, false), implements(l, to, e, BY_ACTORS, true), implements(l, to, e, BY_PARTS, true)), to);
    }
    const char *const e = named_once(l, v, at);
    const by other = to->component ? BY_ACTORS : BY_PARTS;
    if (is_a(to, from) || !any_to(l, from, other)) return seen_as(l, e, to, at);
    return none_or(text("(%s && %s.Has<%s>(%s) ? %s : default)", implements(l, from, e, kind_of(to), false), world(l, false), part_name(to), e, e), to); // It may be the other's, of the same entity
}

// UDamageable::StaticClass(): its IDamageable. NULL once an error is said
static decl *face_given(lowering *l, const expr *e)
{
    decl *face = e->kind == E_CALL && e->a->kind == E_SCOPE && str_eq_c(e->a->name, "StaticClass") ? face_named(l, e->a->scope) : NULL;
    if (face && face->face) return face;
    if (face && face->is_face) say_none(l, e->at, face, BY_ANY);
    else {
        SAY(l, e->at, "PUE0005: the interface to look for is written by its name: UDamageable::StaticClass()");
        lost(l);
    }
    return NULL;
}

// Whether `on` implements `face`
static value asks_face(lowering *l, const loc at, const value on, decl *face)
{
    decl *const of = on.type->of;
    if (on.type->kind != K_OBJECT || !of) {
        if (on.type->kind != K_BAD) SAY(l, at, "PUE0005: this is " STR_FMT ", and what may implement " STR_FMT " goes here, an Actor or a component of the match's", STR_ARG(said_name(on.type)), STR_ARG(face->name));
        return lost(l);
    }
    if (!of->face && !any_to(l, face, kind_of(of))) {
        say_none(l, at, face, kind_of(of));
        return lost(l);
    }
    return made(implements(l, face, on.own ? me(l) : on.s, of->face ? BY_ANY : kind_of(of), false), &t_bool);
}

// Other->Implements<UDamageable>(), Other->GetClass()->ImplementsInterface(UDamageable::StaticClass())
static bool implements_call(lowering *l, const expr *call, value *gives)
{
    const expr *f = call->a;
    if (str_eq_c(f->name, "Implements") && call->type && takes(l, call, 0, 0)) {
        decl *const face = face_named(l, call->type->name);
        if (face && face->face) {
            value on = {.type = l->m ? pointer_to(l->m->owner) : &bad, .own = true};
            if (f->kind == E_MEMBER) on = lower_expr(l, f->a);
            *gives = asks_face(l, call->at, on, face);
            return true;
        }
        if (face && face->is_face) say_none(l, call->at, face, BY_ANY);
        else SAY(l, call->at, "PUE0005: Implements asks for an interface by its U name, Implements<UDamageable>(), and " STR_FMT " is none of the project's", STR_ARG(call->type->name));
        *gives = lost(l);
        return true;
    }
    if (f->kind != E_MEMBER || !str_eq_c(f->name, "ImplementsInterface") || f->a->kind != E_CALL || !str_eq_c(f->a->a->name, "GetClass") || !takes(l, call, 1, 1)) return false;
    decl *const face = face_given(l, call->args.items[0]);
    const expr *const of = f->a->a;
    came(l, f->a); // GetClass() itself
    if (!face) *gives = lost(l);
    else *gives = asks_face(l, call->at, of->kind == E_MEMBER ? lower_expr(l, of->a) : (value){.type = l->m ? pointer_to(l->m->owner) : &bad, .own = true}, face);
    return true;
}

// UKismetSystemLibrary::DoesImplementInterface(Other, UDamageable::StaticClass())
static bool does_implement(lowering *l, const expr *call, const str n, value *gives)
{
    if (!str_eq_c(n, "DoesImplementInterface")) return false;
    decl *const face = takes(l, call, 2, 2) ? face_given(l, call->args.items[1]) : NULL;
    *gives = face ? asks_face(l, call->at, lower_expr(l, call->args.items[0]), face) : lost(l);
    return true;
}

// Crate->FindComponentByInterface<IDamageable>()
static bool find_face(lowering *l, const expr *call, const str n, const decl *of, const char *e, value *gives)
{
    if (str_eq_c(n, "GetComponentsByInterface") && !of->component && !of->face) { // One of its components at the most: PurrBuild.cpp refuses two
        SAY(l, call->at, "PUE0002: simulated code can't call GetComponentsByInterface: one component of an Actor's answers to an interface in a match");
        NOTE(l, "write FindComponentByInterface<IDamageable>(), which is that one, or nullptr");
        *gives = lost(l);
        return true;
    }
    if (!str_eq_c(n, "FindComponentByInterface") || of->component || of->face) return false;
    decl *const face = call->type ? call->type->of : call->args.count == 1 ? face_given(l, call->args.items[0]) : NULL;
    if (face && face->face && any_to(l, face, BY_PARTS)) *gives = none_or(implements(l, face, e ? e : me(l), BY_PARTS, true), face);
    else {
        if (face && face->is_face) say_none(l, call->at, face, BY_PARTS);
        else if (face || !call->args.count) SAY(l, call->at, "PUE0005: FindComponentByInterface asks for one of the project's interfaces: FindComponentByInterface<IDamageable>()");
        *gives = lost(l);
    }
    return true;
}

// Target.GetInterface(), GetObject(), SetInterface(...), SetObject(...): a TScriptInterface's, whose two are the one entity
static bool script_interface_call(lowering *l, const expr *call, const str n, const value on, value *gives)
{
    if (!on.type->of->face) return false;
    if (str_eq_c(n, "GetInterface") || str_eq_c(n, "GetObject") || str_eq_c(n, "GetObjectRef") || str_eq_c(n, "_getUObject")) {
        if (!takes(l, call, 0, 0)) *gives = lost(l);
        else *gives = on;
        return true;
    }
    if ((!str_eq_c(n, "SetObject") && !str_eq_c(n, "SetInterface"))) return false;
    if (!takes(l, call, 1, 1) || !can_change(l, call->a->a, on)) return *gives = lost(l), true;
    put_change(l, call->at, on, "", text(" = %s", lower_as(l, call->args.items[0], on.type).s));
    *gives = made("", &t_void);
    return true;
}

// The body `m`, an interface's, has, as a method of `d`, which has one of its own: IDamageable::Armor(), called there
static method *kept_of(lowering *l, decl *d, const method *m)
{
    const str name = str_from(text(STR_FMT "_" STR_FMT, STR_ARG(m->owner->name), STR_ARG(m->name)));
    method *own = cpp_method(d, name);
    if (own) return own;
    own = NEW(method);
    *own = (method){.name = name, .at = m->at, .returns = m->returns, .params = m->params, .constant = m->constant, .refers = m->refers, .from = m->given, .hidden = true, .owner = d};
    cpp_add_method(&l->prog, d, own);
    l->grew = true;
    return own;
}

// IDamageable::Execute_Mend(Other, 3), and IDamageable::Armor() in a class that implements it. False for its static functions
static bool face_call(lowering *l, const expr *call, const str of, const str n, value *gives)
{
    decl *const face = cpp_find(&l->prog, of);
    if (!face || !face->is_face) return false;
    if (str_starts_with_c(n, "Execute_")) {
        cpp_parse_decl(&l->prog, face);
        const str event = {n.ptr + 8, n.len - 8};
        method *const m = method_of(face, event);
        if (!face->face) say_none(l, call->at, face, BY_ANY);
        else if (!m || !m->executes) {
            SAY(l, call->at, "PUE0007: " STR_FMT " has no event " STR_FMT, STR_ARG(of), STR_ARG(event));
            if (m) NOTE(l, "call it through the interface: Cast<" STR_FMT ">(Other)->" STR_FMT "(...). Execute_ is for a UFUNCTION(BlueprintNativeEvent)", STR_ARG(of), STR_ARG(event));
            else NOTE(l, "declare it in " STR_FMT ": UFUNCTION(BlueprintNativeEvent) void " STR_FMT "();", STR_ARG(of), STR_ARG(event));
        } else if (!call->args.count) SAY(l, call->at, "PUE0005: Execute_" STR_FMT " takes the Actor first, whose event it is: " STR_FMT "::Execute_" STR_FMT "(Other%s)", STR_ARG(event), STR_ARG(of), STR_ARG(event), m->params.count ? ", ..." : "");
        else {
            value on = lower_expr(l, call->args.items[0]);
            if (on.type->kind != K_OBJECT || !on.type->of) {
                if (on.type->kind != K_BAD) SAY(l, call->args.items[0]->at, "PUE0005: this is " STR_FMT ", and what implements " STR_FMT " goes here, an Actor or a component of the match's", STR_ARG(said_name(on.type)), STR_ARG(of));
                return *gives = lost(l), true;
            }
            if (!on.type->of->face && !is_a(on.type->of, face)) { // Its Actor's or a component's, where both have it
                const by who = kind_of(on.type->of);
                if (!any_to(l, face, who)) {
                    say_none(l, call->at, face, who);
                    return *gives = lost(l), true;
                }
                if (any_to(l, face, who == BY_ACTORS ? BY_PARTS : BY_ACTORS)) on = face_cast(l, call->at, on, face);
            }
            expr rest = *call;
            rest.args.items++;
            rest.args.count--;
            if (l->line == call) l->line = &rest;
            const bool own = on.own && !l->within && is_a(l->m->owner, face);
            method *mine = own ? cpp_same_method(l->m->owner, m) : NULL;
            *gives = own && !mine ? made(m->returns->kind == K_VOID ? "" : default_of(l, m->returns, call->at), m->returns) : call_method(l, &rest, mine ? mine : m, own ? NULL : &on, own ? l->m->owner : face);
            if (l->line == &rest) l->line = call;
            return true;
        }
        *gives = lost(l);
        return true;
    }
    method *const m = method_of(face, n);
    if (!m || m->is_static || !l->m || !l->m->owner->simulated || !is_a(l->m->owner, face)) return false;
    if (!m->given) {
        SAY(l, call->at, "PUE0009: " STR_FMT "::" STR_FMT " has no body in the project's sources", STR_ARG(m->owner->name), STR_ARG(n));
        *gives = lost(l);
    } else *gives = call_method(l, call, kept_of(l, l->m->owner, m), NULL, NULL);
    return true;
}

// Target->Mend(3), of an event, which Unreal stops the game at
static bool says_executes(lowering *l, const expr *call, const method *m)
{
    const str n = call->a->name;
    if (!m->executes || !m->owner->face || strncmp(n.ptr + n.len, "_Implementation", 15) == 0) return false; // The lexer reads that as the event (lex.c)
    SAY(l, call->at, "PUE0002: " STR_FMT " is an event of " STR_FMT "'s, which Unreal doesn't let code call directly", STR_ARG(n), STR_ARG(m->owner->name));
    NOTE(l, "write " STR_FMT "::Execute_" STR_FMT "(Other%s), of the Actor: a TScriptInterface's is Target.GetObject()", STR_ARG(m->owner->name), STR_ARG(n), call->args.count ? ", ..." : "");
    return true;
}

// UGameplayStatics::GetAllActorsWithInterface(this, UDamageable::StaticClass(), Found): each class that is the first to have it
static value find_faces_call(lowering *l, const expr *call)
{
    if (!takes(l, call, 3, 3)) return lost(l);
    decl *const face = face_given(l, call->args.items[1]);
    if (!face) return lost(l);
    if (!any_to(l, face, BY_ACTORS)) {
        say_none(l, call->at, face, BY_ACTORS);
        return lost(l);
    }
    in_world(l, call->args.items[0]);
    const value found = lower_expr(l, call->args.items[2]);
    const type *of = found.type->kind == K_LIST ? found.type->item : NULL;
    if (!of || of->kind != K_OBJECT || of->of != every_actor(l)) {
        if (found.type->kind != K_BAD) SAY(l, call->args.items[2]->at, "PUE0005: what's found goes in a TArray<AActor*>");
        return lost(l);
    }
    if (!can_change(l, call->args.items[2], found)) return lost(l);
    const char *out = text("purrAll%d", ++l->made);
    put(l, call->at, "mut %s %s = [];", type_name(l, found.type, call->at), out);
    with_firsts(l, face);
    for (int i = 0; i < face->firsts.count; i++) {
        decl *const d = face->firsts.items[i];
        if (!is_by(d, BY_ACTORS)) continue;
        goes_through(l, d);
        const int had = l->locals.count;
        const round r = open_round(l, call->at, (value){.s = "default", .type = found.type, .every = d}, NULL, R_EACH);
        put(l, call->at, "%s.Add(%s);", out, r.item.s);
        put_close(l);
        l->locals.count = had;
    }
    put_change(l, call->at, found, "", text(" = %s", out));
    return made("", &t_void);
}

// Which of the project's classes are interfaces the match reaches Actors through: those a simulated class implements
static void find_faces(lowering *l)
{
    for (int i = 0; i < l->prog.decls.count; i++) {
        const decl *u = l->prog.decls.items[i];
        if (u->kind != D_CLASS || !derives(&l->prog, u, "UInterface")) continue;
        decl *const face = face_named(l, u->name);
        if (face && face->kind == D_CLASS) face->is_face = true;
    }
    for (int i = 0; i < l->prog.decls.count; i++) {
        decl *const d = l->prog.decls.items[i];
        for (int k = 0; (d->simulated || d->is_face) && k < d->bases.count; k++) {
            decl *const base = cpp_find(&l->prog, d->bases.items[k]);
            if (!base || !base->is_face || base == d) continue;
            if (d->is_face && !d->parent) d->parent = base;
            else if (d->simulated) vec_push(d->faces, base);
        }
    }
    for (int i = 0; i < l->prog.decls.count; i++)
        for (int k = 0; k < l->prog.decls.items[i]->faces.count; k++)
            for (decl *f = l->prog.decls.items[i]->faces.items[k]; f && !f->face; f = f->parent) f->face = true;
}

// What a class that implements an interface has of it: the body of each method it gives none of its own. From here on the
// interface's methods have none, so a call through it is one of a class's
static void take_defaults(lowering *l)
{
    for (int i = 0; i < l->prog.decls.count; i++) {
        decl *const face = l->prog.decls.items[i];
        if (!face->face) continue;
        cpp_parse_decl(&l->prog, face);
        for (int k = 0; k < face->methods.count; k++) {
            method *const m = face->methods.items[k];
            if (m->mark) {
                diag_error_rule(m->mark_at, "PUE0003: " STR_FMT " is an interface, which runs nothing itself: mark the method of a class that implements it", STR_ARG(face->name));
                if (m->mark == M_PREDICT) diag_note("write virtual bool " STR_FMT "(FPlayerID Player) const = 0; here, and the mark in the class", STR_ARG(m->name));
                else diag_note("write virtual void " STR_FMT "() = 0; here, and the mark in the class", STR_ARG(m->name));
                m->mark = M_NONE;
            }
            if (m->is_static || m->hidden) continue;
            cpp_body(&l->prog, m);
            for (int o = 0; o < k; o++) { // An event's own body: virtual void Mend_Implementation(int32 By) { ... }
                method *const event = face->methods.items[o];
                if (event->hidden || cpp_same_method(face, m) != event) continue;
                if (!event->from) event->from = m->from;
                m->hidden = true;
            }
        }
        for (int k = 0; k < face->methods.count; k++) {
            method *const m = face->methods.items[k];
            if (m->is_static) continue;
            m->given = m->from;
            m->from = NULL;
            m->is_virtual = m->pure = true;
        }
    }
    for (int i = 0; i < l->prog.decls.count; i++) {
        decl *const d = l->prog.decls.items[i];
        for (int k = 0; k < d->faces.count; k++)
            for (const decl *f = d->faces.items[k]; f; f = f->parent) {
                if (d->parent && is_a(d->parent, f)) break;
                for (int j = 0; j < f->methods.count; j++) {
                    const method *const m = f->methods.items[j];
                    if (m->hidden || (!m->given && m->executes)) continue;
                    decl *const above = d->parent;
                    d->parent = NULL; // Its own alone
                    const bool has_own = cpp_same_method(d, m) != NULL;
                    d->parent = above;
                    if (has_own) continue;
                    method *const own = NEW(method);
                    *own = (method){.name = m->name, .at = m->at, .returns = m->returns, .params = m->params, .is_virtual = true, .pure = !m->given, .absent = !m->given, .constant = m->constant, .refers = m->refers, .from = m->given, .owner = d};
                    cpp_add_method(&l->prog, d, own);
                }
            }
    }
}
