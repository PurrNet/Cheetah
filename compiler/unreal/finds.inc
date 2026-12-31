// An Actor's Tags, and what finds Actors by them or by their class, by Unreal's own names:
// ActorHasTag, Tags.Contains, Add, AddUnique and Remove, UGameplayStatics::GetAllActorsOfClass, GetActorOfClass,
// GetAllActorsWithTag and GetAllActorsOfClassWithTag, and TActorIterator.
//
// A tag the code names is a bool of every simulated Actor's own component, ASimulatedActor: `Tag_Enemy`, which costs a
// byte to ask. Code that asks for one worked out as the match plays, or uses Tags as the array it is, has the whole list
// there instead ("Tags"), and each ask goes through it. The level's and a class's own are written by the editor
// (PurrBuild.cpp) and shown on this machine's Actor (FPurrMirror). Included by lower.c, above static_call.

static decl *every_actor(const lowering *l)
{
    return l->prog.decls.items[0]; // ASimulatedActor
}

static const type t_names = {.kind = K_LIST, .item = &t_name, .name = {"TArray<FName>", 13}};

static void put_tag_field(lowering *l, const char *name, const type *t)
{
    const field f = {.name = str_from(name), .type = t};
    vec_push(every_actor(l)->fields, f);
    l->grew = true;
}

// The code uses the Tags of `d`'s Actors as the array they are. False where the class has a member of the name itself
static bool whole_tags(lowering *l, const decl *d)
{
    const decl *of = NULL;
    if (!d || !d->simulated || (field_of(d, str_from("Tags"), &of) && of != every_actor(l))) return false;
    if (l->tags_whole) return true;
    l->tags_whole = true;
    every_actor(l)->fields.count = 0;
    put_tag_field(l, "Tags", &t_names);
    if (l->tags_given) put_tag_field(l, "TagsGiven", &t_names);
    return true;
}

// The field of a tag the code names, a text of the Purr's: "\"Enemy\"" is Tag_Enemy. In any case, as an FName is
static const char *tag_field(lowering *l, const char *literal)
{
    const char *small = in_small(made((char *)(uintptr_t)literal, &t_name));
    for (int i = 0; i < l->tags.count; i++)
        if (strcmp(in_small(made(l->tags.items[i].literal, &t_name)), small) == 0) return l->tags.items[i].field;
    sb out = {0};
    sb_put(&out, "Tag_");
    for (const char *c = literal + 1; c[0] && c[1]; c++) {
        if ((c[0] >= 'a' && c[0] <= 'z') || (c[0] >= 'A' && c[0] <= 'Z') || (c[0] >= '0' && c[0] <= '9')) sb_printf(&out, "%c", c[0]);
        else sb_printf(&out, "_%02x", (unsigned)(unsigned char)c[0]);
    }
    const struct actor_tag one = {(char *)(uintptr_t)literal, out.data};
    vec_push(l->tags, one);
    if (!l->tags_whole) put_tag_field(l, out.data, &t_bool);
    return out.data;
}

// A field of an Actor's ASimulatedActor: `e` for another's, NULL for this one's
static value actor_field(lowering *l, const char *e, const char *name, const type *t)
{
    decl *const d = every_actor(l);
    if (!e) {
        reach_class(l, d, false);
        return (value){.s = text("%s.%s", self_of(l, d), name), .type = t, .simple = true, .place = true, .of = d};
    }
    return (value){.s = text("%s.%s", other(l, d, e), name), .type = t, .simple = true, .place = true, .entity = (char *)(uintptr_t)e, .path = (char *)(uintptr_t)name, .of = d};
}

// Whether an Actor has the tag `named`, an FName
static value has_tag(lowering *l, const char *e, const value named)
{
    if (is_literal(named)) {
        if (strcmp(named.s, "\"\"") == 0) return (value){.s = "false", .type = &t_bool, .simple = true, .is_constant = true};
        const char *f = tag_field(l, named.s);
        if (!l->tags_whole) return actor_field(l, e, f, &t_bool);
    } else whole_tags(l, every_actor(l));
    own_need(l, "UnrealHasTag(");
    unreal_sum_need("UnrealFindText(", &l->sums);
    return made(text("UnrealHasTag(%s, %s)", actor_field(l, e, "Tags", &t_names).s, named.s), &t_bool);
}

static bool tag_call(lowering *l, const expr *call, const str n, const char *e, const decl *of, value *v)
{
    if (str_eq_c(n, "ComponentHasTag")) {
        SAY(l, call->at, "PUE0002: a component's tags are this machine's own: the match has its Actors'");
        NOTE(l, "tag the Actor, and ask it: Other->ActorHasTag(TEXT(\"Enemy\"))");
        return *v = lost(l), true;
    }
    if (of->component || !str_eq_c(n, "ActorHasTag") || !takes(l, call, 1, 1)) return false;
    *v = has_tag(l, e, lower_as(l, call->args.items[0], &t_name));
    return true;
}

// Whether `e` is an Actor's Tags: Tags, this->Tags, Other->Tags. `on`: whose, NULL for this one's
static bool is_tags(lowering *l, const expr *e, const char **on)
{
    *on = NULL;
    if (!l->m || l->tags_whole || !str_eq_c(e->name, "Tags")) return false;
    const decl *mine = l->within ? NULL : l->m->owner;
    if (e->kind == E_NAME || (e->kind == E_MEMBER && e->a->kind == E_THIS))
        return mine && mine->simulated && !mine->component && !l->m->is_static && !find_local(l, e->name) && !field_of(mine, e->name, NULL);
    if (e->kind != E_MEMBER) return false;
    const type *t = looked_at(l, e->a, NULL).type;
    if (t->kind != K_OBJECT || !t->of || t->of->component || t->of->apart || field_of(t->of, e->name, NULL)) return false;
    const value a = lower_expr(l, e->a);
    *on = a.own ? NULL : named_once(l, a, e->at);
    return true;
}

// Tags.Add(TEXT("Burning")) and the others that name one tag. False for what needs the whole array
static bool tags_call(lowering *l, const expr *call, value *v)
{
    const str n = call->a->name;
    const bool asks = str_eq_c(n, "Contains"), adds = str_eq_c(n, "Add") || str_eq_c(n, "AddUnique") || str_eq_c(n, "Emplace"), removes = str_eq_c(n, "Remove") || str_eq_c(n, "RemoveSingle");
    const char *on;
    if (!is_tags(l, call->a->a, &on)) return false;
    if (call->args.count != 1 || !(asks || ((adds || removes) && l->line == call))) return false;
    const value named = looked_at(l, call->args.items[0], &t_name);
    if (named.type->kind != K_STRING || !is_literal(named) || strcmp(named.s, "\"\"") == 0) return false;
    const char *f = tag_field(l, named.s);
    if (asks) *v = actor_field(l, on, f, &t_bool);
    else {
        put_change(l, call->at, actor_field(l, on, f, &t_bool), "", adds ? " = true" : " = false");
        *v = made("", &t_void);
    }
    return true;
}

// Bullet->Tags.Add(TEXT("Fire")), a line after an Actor of these names was spawned: it's made with the tag. False for another
static bool spawn_tag(lowering *l, const expr *e, const names *all, spawn *with)
{
    const expr *f = e->kind == E_CALL && e->a->kind == E_MEMBER ? e->a->a : NULL;
    if (!f || f->kind != E_MEMBER || !str_eq_c(f->name, "Tags") || f->a->kind != E_NAME || !one_of(all, f->a->name) || e->args.count != 1 || names_one(e->args.items[0], all)) return false;
    const decl *own = NULL;
    if (!(str_eq_c(e->a->name, "Add") || str_eq_c(e->a->name, "AddUnique") || str_eq_c(e->a->name, "Emplace")) || (field_of(with->of, f->name, &own) && own != every_actor(l))) return false;
    const value named = lower_as(l, e->args.items[0], &t_name);
    if (is_literal(named) && !l->tags_whole) {
        const struct set one = {every_actor(l), str_from(tag_field(l, named.s)), (char *)(uintptr_t)"true"};
        vec_push(with->sets, one);
        return true;
    }
    if (!l->tags_given) { // After those its class has, which the editor writes (put_tags)
        l->tags_given = l->grew = true;
        if (l->tags_whole) put_tag_field(l, "TagsGiven", &t_names);
    }
    whole_tags(l, every_actor(l));
    for (int i = 0; i < with->sets.count; i++) {
        struct set *one = &with->sets.items[i];
        if (one->of != every_actor(l) || !str_eq_c(one->name, "TagsGiven")) continue;
        one->value = text("%.*s, %s]", (int)strlen(one->value) - 1, one->value, named.s);
        return true;
    }
    const struct set one = {every_actor(l), str_from("TagsGiven"), text("[%s]", named.s)};
    vec_push(with->sets, one);
    return true;
}

// Before every class, as what one's EarlySpawned handler asks has them
static void put_tags(lowering *l)
{
    static const char *const lines[] = {
        "// What the line that spawned it added to the tags its class has",
        "event(EarlySpawned) UnrealGivesTags(mut ASimulatedActor actor) { UnrealGiveTags(actor); }",
        "",
        "// The code that spawned it finds them at once",
        "[Made] void UnrealGiveTags(mut ASimulatedActor actor)",
        "{",
        "    if (actor.TagsGiven.count == 0) return;",
        "    foreach (var one in actor.TagsGiven) actor.Tags.Add(one);",
        "    actor.TagsGiven = [];",
        "}",
        "",
    };
    if (l->tags_whole && l->tags_given) PUT_LINES(l, lines);
    for (int i = 0; l->said && i < l->tags.count; i++) // What each is called, for the editor
        sb_printf(&l->held, "tag\t%s\t%.*s\n", l->tags_whole ? "" : l->tags.items[i].field, (int)strlen(l->tags.items[i].literal) - 2, l->tags.items[i].literal + 1);
}

// ---------------------------------------------------------------------------
// Finding Actors

// AEnemy::StaticClass(), as a class to find. NULL once an error is said
static decl *class_found(lowering *l, const expr *e, const char *usage)
{
    if (e->kind == E_CALL && e->a->kind == E_SCOPE && str_eq_c(e->a->name, "StaticClass")) {
        decl *d = str_eq_c(e->a->scope, "AActor") ? every_actor(l) : cpp_find(&l->prog, e->a->scope);
        if (d && d->simulated && !d->component && !d->apart) return d;
        SAY(l, e->at, "PUE0005: " STR_FMT " isn't in the match, so there's none to find: the class goes here of a simulated Actor", STR_ARG(e->a->scope));
        NOTE(l, "%s", d && (d->component || d->apart) ? text("for an Actor's component, go through all that have one: for (" STR_FMT "* One : Match::FindAll<" STR_FMT ">())", STR_ARG(d->name), STR_ARG(d->name))
            : "make it derive from ASimulatedActor. What Unreal alone has is found from Tick, on this machine");
    } else {
        SAY(l, e->at, "PUE0005: the class to find is written by its name, as the match keeps a list of each class it goes through");
        NOTE(l, "%s. For one of several, ask for each: if (bBosses) ... else ...", usage);
    }
    lost(l);
    return NULL;
}

static void goes_through(lowering *l, decl *d)
{
    use(l, d);
    needs *n = &l->m->needs;
    if (!has(n->queries.items, n->queries.count, d)) {
        vec_push(n->queries, d);
        l->grew = true;
    }
}

// Every Actor of `d`, or the first alone, that has the tag `named`, NULL for any
static value find_call(lowering *l, const expr *call, decl *d, const value *named, const expr *into)
{
    const type *item = pointer_to(d);
    type *all = NEW(type);
    *all = (type){.kind = K_LIST, .item = item, .name = {"TArray", 6}};
    value found = {0};
    if (into) {
        found = lower_expr(l, into);
        const type *of = found.type->kind == K_LIST ? found.type->item : NULL;
        if (!of || of->kind != K_OBJECT || !is_a(d, of->of)) {
            if (found.type->kind != K_BAD) SAY(l, into->at, "PUE0005: what's found goes in a TArray<AActor*>");
            return lost(l);
        }
        if (!can_change(l, into, found)) return lost(l);
    }
    goes_through(l, d);
    const char *out = text(into ? "purrAll%d" : "purrFirst%d", ++l->made);
    const char *tag = named && !is_literal(*named) ? once(l, *named, &t_name, call->at) : named ? named->s : NULL;
    put(l, call->at, into ? "mut %s %s = [];" : "mut %s %s = default;", type_name(l, into ? all : item, call->at), out);
    const int had = l->locals.count;
    const round r = open_round(l, call->at, (value){.s = "default", .type = all, .every = d}, NULL, R_EACH);
    const char *test = tag ? text("if (%s) ", has_tag(l, r.item.s, made((char *)(uintptr_t)tag, &t_name)).s) : "";
    if (into) put(l, call->at, "%s%s.Add(%s);", test, out, r.item.s);
    else {
        put(l, call->at, "%s = %s;", out, r.item.s);
        put(l, call->at, "break;");
    }
    put_close(l);
    l->locals.count = had;
    if (!into) return (value){.s = (char *)(uintptr_t)out, .type = item, .simple = true};
    put_change(l, call->at, found, "", text(" = %s", out));
    return made("", &t_void);
}

// UGameplayStatics' own. False for another
static value find_faces_call(lowering *l, const expr *call); // interfaces.inc
static bool finds_call(lowering *l, const expr *call, const str n, value *v)
{
    if (str_eq_c(n, "GetAllActorsWithInterface")) return *v = find_faces_call(l, call), true;
    const bool one = str_eq_c(n, "GetActorOfClass"), of_class = str_eq_c(n, "GetAllActorsOfClass"), tagged = str_eq_c(n, "GetAllActorsWithTag"), both = str_eq_c(n, "GetAllActorsOfClassWithTag");
    if (!one && !of_class && !tagged && !both) return false;
    const int args = one ? 2 : both ? 4 : 3;
    if (!takes(l, call, args, args)) return *v = lost(l), true;
    decl *d = tagged ? every_actor(l) : class_found(l, call->args.items[1], text("write UGameplayStatics::" STR_FMT "(this, AEnemy::StaticClass()%s)", STR_ARG(n), both ? ", TEXT(\"Boss\"), Found" : of_class ? ", Found" : ""));
    if (!d) return *v = lost(l), true;
    in_world(l, call->args.items[0]);
    value tag;
    if (tagged || both) tag = lower_as(l, call->args.items[tagged ? 1 : 2], &t_name);
    *v = find_call(l, call, d, tagged || both ? &tag : NULL, one ? NULL : call->args.items[args - 1]);
    return true;
}

static expr *class_of(const str name, const loc at)
{
    expr *f = NEW(expr), *call = NEW(expr);
    *f = (expr){.kind = E_SCOPE, .at = at, .scope = name, .name = str_from("StaticClass")};
    *call = (expr){.kind = E_CALL, .at = at, .a = f};
    return call;
}

// TActorIterator<AEnemy> It(GetWorld()), TActorRange<AEnemy>(GetWorld()): what goes through every AEnemy, as
// Match::FindAll<AEnemy>() does. `t`: the iterator's type, or the range's class. NULL for anything else
static const expr *actors_through(lowering *l, const type *t, const expr *given, const loc at)
{
    str its = t ? t->name : (str){NULL, 0};
    if (given && given->kind == E_CALL ? given->a->kind != E_NAME || !str_eq_c(given->a->name, "TActorRange") || !t : !str_starts_with_c(its, "TActorIterator<")) return NULL;
    if (its.ptr[its.len - 1] == '>') its = (str){its.ptr + 15, its.len - 16};
    while (its.len && its.ptr[0] == ' ') its = (str){its.ptr + 1, its.len - 1};
    while (its.len && its.ptr[its.len - 1] == ' ') its.len--;
    const expr *narrower = given && given->args.count > 1 ? given->args.items[1] : class_of(its, at); // TActorIterator<AActor> It(GetWorld(), AEnemy::StaticClass())
    decl *d = class_found(l, narrower, "write TActorIterator<AEnemy> It(GetWorld())");
    if (!d) d = every_actor(l);
    if (given && given->args.count) in_world(l, given->args.items[0]);
    expr *f = NEW(expr), *call = NEW(expr);
    *f = (expr){.kind = E_SCOPE, .at = at, .scope = str_from("Match"), .name = str_from("FindAll")};
    type *item = NEW(type);
    *item = (type){.kind = K_OBJECT, .of = d, .name = d ? d->name : its};
    *call = (expr){.kind = E_CALL, .at = at, .a = f, .type = item};
    return call;
}
