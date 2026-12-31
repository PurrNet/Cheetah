// What cuts the NavMeshes baked in the editor as the match goes, over packages/navigation's Obstacle: a collision component's
// Dynamic Obstacle setting (Box->bDynamicObstacle = false, Box->SetAreaClassOverride(...)), a Nav Modifier component
// (Modifier->SetAreaClass(...)), what's solid where the NavMesh's Runtime Generation is Dynamic, and one said in code:
// FMatchNavigation::SetObstacle(this, Crate).
//
// Each is an obstacle on an entity of its own that is its Actor's child, which PurrObstacles.cpp writes. Where the code changes
// a component it's of, or moves or sizes that, it says whose it is (UnrealCut) and is made to fit again before it next cuts. The match has them where
// it asks for paths, and a level, a class or the code has one.
//
// An area's class is a number in the match: 0 none, below 0 one that nobody walks, each its own, and else the area as the editor
// numbers them, and one. UNavArea_Road::StaticClass() is a constant that it writes with the level, UnrealNavClass_UNavArea_Road.
// Included by lower.c, below scenes.inc.

static const char obstacle_types[] =
    "UENUM() enum class EMatchNavShape : uint8 { Box, Sphere, Capsule };\n"
    "USTRUCT() struct FMatchNavObstacle { GENERATED_BODY() UPROPERTY() EMatchNavShape Shape = EMatchNavShape::Box; UPROPERTY() FVector BoxExtent = FVector(32);\n"
    "UPROPERTY() float SphereRadius = 32; UPROPERTY() float CapsuleRadius = 22; UPROPERTY() float CapsuleHalfHeight = 44; UPROPERTY() FVector Center = FVector(0);\n"
    "UPROPERTY() TSubclassOf<UNavArea> AreaClass = UNavArea_Null::StaticClass(); UPROPERTY() bool bIncludeAgentHeight = true; };\n";

// ---------------------------------------------------------------------------
// An area by its class

static bool is_area(const type *t)
{
    return t->kind == K_ENUM && t->of && t->of->area;
}

static bool holds_area(const type *t)
{
    if (t->kind == K_MAP && holds_area(t->key)) return true;
    if (t->kind == K_LIST || t->kind == K_MAP || t->kind == K_SET) return holds_area(t->item);
    return is_area(t);
}

static const type *area_type(const lowering *l)
{
    type *const t = NEW(type);
    *t = (type){.kind = K_ENUM, .of = l->area, .name = str_from("TSubclassOf<UNavArea>")};
    return t;
}

// `navclass <who> <class> <where>`: the code names an area's class, so the editor writes its number
static char *area_number(lowering *l, const str name, const loc at)
{
    const bool null = str_eq_c(name, "UNavArea_Null");
    if (null) l->uses_null = true; // Known as it is, for what the plugin's own say by default
    else if (l->said) {
        const char *const who = l->m ? who_asks(l) : l->in ? str_to_cstr(l->in->name) : "*";
        char *const line = text("navclass\t%s\t" STR_FMT "\t%s:%d\n", who, STR_ARG(name), diag_source(at.file)->path, at.line);
        if (!l->asks.data || !strstr(l->asks.data, line)) sb_put(&l->asks, line);
    }
    l->navigates = true; // Which has the editor number them
    return text("UnrealNavClass_" STR_FMT, STR_ARG(name));
}

// UNavArea_Road::StaticClass(). False where `of` is no area's class
static bool area_class(lowering *l, const expr *call, const str of, value *v)
{
    if (!cpp_names_area(&l->prog, of)) return false;
    *v = (value){.s = area_number(l, of, call->at), .type = area_type(l), .simple = true};
    return true;
}

// ---------------------------------------------------------------------------
// What a component cuts by

static bool is_modifier(const type *t)
{
    return t->kind == K_OBJECT && t->of && t->of->modifier;
}

static bool holds_modifier(const type *t)
{
    if (t->kind == K_MAP && holds_modifier(t->key)) return true;
    if (t->kind == K_LIST || t->kind == K_MAP || t->kind == K_SET) return holds_modifier(t->item);
    return is_modifier(t);
}

static void use_cuts(lowering *l)
{
    if (!l->cuts) l->grew = l->cuts = true;
    l->obstacles = l->navigates = true;
}

static void use_modifiers(lowering *l)
{
    use(l, l->modifier);
    use_cuts(l);
}

// A UPROPERTY the match's code names
static void asks_area(lowering *l, const field *f)
{
    if (holds_modifier(f->type)) use_modifiers(l);
    else if (!holds_area(f->type)) return;
    l->navigates = true;
    l->grew |= !f->asked;
    ((field *)(uintptr_t)f)->asked = true;
}

// Whether a pointer is to a shape, which has a Dynamic Obstacle setting, and not to any collision component
static bool is_shape(const lowering *l, const type *t)
{
    if (!is_collider(t)) return false;
    static const char *const shapes[] = {"UShapeComponent", "UBoxComponent", "USphereComponent", "UCapsuleComponent"};
    const decl *const d = cpp_find(&l->prog, t->name);
    for (size_t i = 0; i < sizeof shapes / sizeof *shapes; i++)
        if (str_eq_c(t->name, shapes[i]) || (d && derives(&l->prog, d, shapes[i]))) return true;
    return false;
}

static int cuts_as(const lowering *l, const type *t)
{
    return is_modifier(t) ? OF_MODIFIER : is_shape(l, t) ? OF_SHAPE : OF_MESH;
}

// What each is asked and told, `takes` a letter of it: b a bool, a an area's class, v an FVector, and 0 nothing
static const struct cutting {
    const char *name;
    int of;
    char takes;
    const char *purr; // What it gives, `$` the World and the component, or the function that sets it
} cuttings[] = {
    {"SetAreaClassOverride", OF_SHAPE, 'a', "UnrealSetCutArea"},
    {"SetUseSystemDefaultObstacleAreaClass", OF_SHAPE, 0, "UnrealSetCutArea"},
    {"GetDesiredAreaClass", OF_SHAPE, 0, "UnrealCutsOf($).Area"},
    {"SetAreaClass", OF_MODIFIER, 'a', "UnrealSetCutArea"},
    {"SetNavigationRelevancy", OF_MODIFIER, 'b', "UnrealSetCutOn"},
    {"SetCanEverAffectNavigation", OF_SHAPE | OF_MODIFIER | OF_MESH, 'b', "UnrealSetCutAffects"},
    {"CanEverAffectNavigation", OF_SHAPE | OF_MODIFIER | OF_MESH, 0, "UnrealCutsOf($).Affects"},
};

// Those of its members the engine has code set
static const struct cut_member {
    const char *name;
    int of;
    char takes;
    const char *purr, *sets;
} cut_members[] = {
    {"bDynamicObstacle", OF_SHAPE, 'b', "UnrealCutsOf($).On", "UnrealSetCutOn"},
    {"AreaClass", OF_MODIFIER, 'a', "UnrealCutsOf($).Area", "UnrealSetCutArea"},
    {"bIncludeAgentHeight", OF_MODIFIER, 'b', "UnrealModifierNow($).bIncludeAgentHeight", "UnrealSetCutTall"},
    {"FailsafeExtent", OF_MODIFIER, 'v', "UnrealModifierNow($).FailsafeExtent", "UnrealSetCutFailsafe"},
};

static const type *cut_type(const lowering *l, const char takes)
{
    return takes == 'b' ? &t_bool : takes == 'v' ? &t_vec3 : area_type(l);
}

static bool is_cutting(const str n)
{
    for (size_t i = 0; i < sizeof cuttings / sizeof *cuttings; i++)
        if (str_eq_c(n, cuttings[i].name)) return true;
    return false;
}

// Whether a line of this machine's that calls or sets `n` of one would do nothing
static bool sets_cut(const str n, const bool calls)
{
    if (calls) return n.ptr[0] == 'S' && is_cutting(n);
    for (size_t i = 0; i < sizeof cut_members / sizeof *cut_members; i++)
        if (str_eq_c(n, cut_members[i].name)) return true;
    return false;
}

// What to write for what only Unreal has of it, NULL for any other name
static const char *cut_instead(const str n)
{
    static const char replaces[] = "a Nav Modifier changes all the ground it's over. For some of it alone, have it over that alone";
    static const char at_once[] = "it's in the match as soon as something of it changes: leave this line out";
    static const named instead[] = {
        {"AreaClassToReplace", replaces}, {"SetAreaClassToReplace", replaces},
        {"NavMeshResolution", "paths are over the ground as it was built: the Actor's own hole in it is as exact as its components are"},
        {"AreaClassOverride", "write Box->GetDesiredAreaClass() to read it, and Box->SetAreaClassOverride(UNavArea_Null::StaticClass()) to change it"},
        {"bUseSystemDefaultObstacleAreaClass", "write Box->SetUseSystemDefaultObstacleAreaClass(), and SetAreaClassOverride(...) for an area of its own"},
        {"CalcAndUpdateBounds", at_once}, {"UpdateNavigationBounds", at_once}, {"UpdateNavigationData", at_once},
    };
    for (size_t i = 0; i < sizeof instead / sizeof *instead; i++)
        if (str_eq_c(n, instead[i].cpp)) return instead[i].purr;
    return NULL;
}

static void suggest_cuts(suggestion *near, const int of)
{
    for (size_t i = 0; i < sizeof cuttings / sizeof *cuttings; i++)
        if (cuttings[i].of & of) suggest_consider(near, str_from(cuttings[i].name));
    for (size_t i = 0; i < sizeof cut_members / sizeof *cut_members; i++)
        if (cut_members[i].of & of) suggest_consider(near, str_from(cut_members[i].name));
}

static void say_no_cut(lowering *l, const loc at, const type *t, const str n)
{
    SAY(l, at, "PUE0007: a " STR_FMT " has no " STR_FMT " in simulated code", STR_ARG(t->name), STR_ARG(n));
    if (cut_instead(n)) {
        NOTE(l, "%s", cut_instead(n));
        return;
    }
    suggestion near = suggest_start(n);
    suggest_cuts(&near, OF_MODIFIER);
    if (suggest_close(&near)) {
        if (l->said) suggest_note(&near);
    } else NOTE(l, "it has AreaClass and SetAreaClass, SetNavigationRelevancy, SetCanEverAffectNavigation, bIncludeAgentHeight, FailsafeExtent and GetOwner. Where it cuts is where its Actor's collision is");
}

// One that a collision component of another class has, as a pointer to it says. False where the class has it
static bool says_shape(lowering *l, const loc at, const type *t, const str n, const int of)
{
    if (cuts_as(l, t) & of) return false;
    SAY(l, at, "PUE0007: a " STR_FMT " has no " STR_FMT, STR_ARG(t->name), STR_ARG(n));
    NOTE(l, "a box, a sphere and a capsule have it. Give the UPROPERTY that names the component its own class: UPROPERTY() UBoxComponent* Crate;. Any other cuts by a Nav Modifier component on its Actor");
    return true;
}

// Box->bDynamicObstacle, to be read or set. False where `n` is none of it
static bool cut_member_of(lowering *l, const loc at, const value on, const str n, value *v)
{
    for (size_t i = 0; i < sizeof cut_members / sizeof *cut_members; i++) {
        const struct cut_member *const m = &cut_members[i];
        if (!str_eq_c(n, m->name) || (is_modifier(on.type) != (m->of == OF_MODIFIER))) continue;
        if (says_shape(l, at, on.type, n, m->of)) return *v = lost(l), true;
        use(l, on.type->of);
        use_cuts(l);
        const char *const e = by_name(l, at, on);
        *v = (value){.s = asked_of(m->purr, text("%s, %s", world(l, false), e), ""), .type = cut_type(l, m->takes), .cut = m, .entity = (char *)(uintptr_t)e};
        return true;
    }
    return false;
}

static bool op(const expr *e, const char *what);
static value lower_operator(lowering *l, const expr *e, value a, value b, const char *sign);

// ...set: Box->bDynamicObstacle = !bOpen
static void set_cut(lowering *l, const expr *e, const value to)
{
    if (!same(to.type, cut_type(l, to.cut->takes))) { // Modifier->FailsafeExtent.X = 50
        SAY(l, e->at, "PUE0005: %s is set as a whole in simulated code", to.cut->name);
        NOTE(l, "write FVector Extent = Modifier->%s; Extent.X = 50; Modifier->%s = Extent;", to.cut->name, to.cut->name);
        return;
    }
    if (e->kind != E_ASSIGN) {
        SAY(l, e->at, "PUE0005: %s isn't a number to count up or down", to.cut->name);
        return;
    }
    value v = lower_for(l, e->b, to.type);
    if (!op(e, "=")) {
        char *const sign = str_to_cstr(e->name);
        sign[strlen(sign) - 1] = '\0';
        v.s = wrap(v);
        v.compound = false;
        v = lower_operator(l, e, to, v, sign);
    }
    if (v.type->kind != K_BAD) put(l, e->at, "%s(%s, %s, %s);", to.cut->sets, world(l, true), to.entity, as(l, v, to.type, e->b->at));
}

// Box->SetAreaClassOverride(UNavArea_Null::StaticClass()) and the rest. False where `n` is none of them
static bool cut_call(lowering *l, const expr *call, const str n, const value on, value *gives)
{
    for (size_t i = 0; i < sizeof cuttings / sizeof *cuttings; i++) {
        const struct cutting *const c = &cuttings[i];
        if (!str_eq_c(n, c->name) || (is_modifier(on.type) && !(c->of & OF_MODIFIER)) || (is_collider(on.type) && c->of == OF_MODIFIER)) continue;
        if (says_shape(l, call->at, on.type, n, c->of) || !takes(l, call, c->takes != 0, c->takes != 0)) return *gives = lost(l), true;
        use(l, on.type->of);
        use_cuts(l);
        const char *const e = by_name(l, call->at, on);
        if (n.ptr[0] != 'S') {
            *gives = (value){.s = asked_of(c->purr, text("%s, %s", world(l, false), e), ""), .type = n.ptr[0] == 'G' ? area_type(l) : &t_bool};
            return true;
        }
        const char *const is = c->takes ? arg(l, call, 0, cut_type(l, c->takes)) : area_number(l, str_from("UNavArea_Obstacle"), call->at);
        put(l, call->at, "%s(%s, %s, %s);", c->purr, world(l, true), e, is);
        *gives = made("", &t_void);
        return true;
    }
    return false;
}

static value owner_of(lowering *l, const expr *call, value on);

static value modifier_call(lowering *l, const expr *call, const str n, const value on)
{
    use_modifiers(l);
    value v;
    if (cut_call(l, call, n, on, &v)) return v;
    if (str_eq_c(n, "GetOwner")) return takes(l, call, 0, 0) ? owner_of(l, call, on) : lost(l);
    if (str_eq_c(n, "RefreshNavigationModifiers") && takes(l, call, 0, 0)) {
        because(l, "each change of a Nav Modifier is in the match at once");
        return made("", &t_void);
    }
    say_no_cut(l, call->at, on.type, n);
    return lost(l);
}

static const char volume_instead[] = "put a Nav Modifier component on a simulated Actor with a box as big as the volume, and write Modifier->SetAreaClass(UNavArea_Null::StaticClass()) there";

// A volume of the level's is in its NavMeshes as they're built
static bool says_volume(lowering *l, const loc at, const type *t, const str n)
{
    if (!t->plain || !str_eq_c(t->name, "ANavModifierVolume") || (!strstr(str_to_cstr(n), "AreaClass") && !str_eq_c(n, "RebuildNavigationData") && !str_eq_c(n, "bMaskFillCollisionUnderneathForNavmesh"))) return false;
    SAY(l, at, "PUE0002: a Nav Modifier Volume stays as it was when paths were built, and simulated code can't use " STR_FMT, STR_ARG(n));
    NOTE(l, "%s", volume_instead);
    return true;
}

// ---------------------------------------------------------------------------
// FMatchNavigation::SetObstacle(this, Crate), RemoveObstacle(this) and SetGround(this, Floor, 50)

static bool obstacle_call(lowering *l, const expr *call, const method *m, value *out)
{
    const bool sets = str_eq_c(m->name, "SetObstacle"), ground = str_eq_c(m->name, "SetGround");
    if (sets || str_eq_c(m->name, "RemoveObstacle")) {
        if (!l->obstacles) l->grew = l->obstacles = true;
        l->sets_obstacle |= sets;
        // `navobstacle <who> <where>`: so that the editor says where every NavMesh is one that nothing cuts
        char *const line = text("navobstacle\t%s\t%s:%d\n", who_asks(l), diag_source(call->at.file)->path, call->at.line);
        if (sets && l->said && (!l->asks.data || !strstr(l->asks.data, line))) sb_put(&l->asks, line);
        return false;
    }
    const bool costs = l->obstacles || l->links;
    if (!ground || (!costs && call->args.count != 3)) return false;
    if (!takes(l, call, 2, 3)) {
        NOTE(l, "SetGround(ASimulatedActor* Actor, FMatchNavMesh Ground, float Radius (or none))");
        return *out = lost(l), true;
    }
    const char *const on = arg(l, call, 0, m->params.items[0].type), *const mesh = arg(l, call, 1, m->params.items[1].type);
    const char *const radius = call->args.count > 2 ? arg(l, call, 2, &t_float) : "50";
    l->sets_ground |= costs;
    *out = made(costs ? text("UnrealSetGround(%s, %s, %s)", on, mesh, radius) : text("Navigation.SetGround(%s, %s, true, (%s) * 0.01)", on, mesh, radius), &t_void);
    return true;
}

// ---------------------------------------------------------------------------
// The Purr of it

// Lines of the match's: `$` first, one only where the code moves components, `%` where it sizes one, `*` where it changes what
// one cuts by, `!` where it sizes none, `N` where it names a Nav Modifier, `B` where it does either of that and `%`, `F` where an Actor's collision is turned off, `S` where a component's is,
// and `#` where what an Actor meets is changed
static void put_cut_lines(lowering *l, const char *const *lines, const size_t count)
{
    for (size_t i = 0; i < count; i++) {
        const char *const line = lines[i];
        const bool has = *line == '$' ? l->shifts : *line == '%' ? l->sizes : *line == '!' ? !l->sizes : *line == '*' ? l->cuts : *line == 'N' ? l->modifier->used : *line == 'B' ? l->sizes || l->modifier->used : *line == 'F' ? l->uses_off : *line == 'S' ? l->switches
            : *line != '#' || l->uses_answer;
        if (has) put(l, (loc){0}, "%s", line + (*line && strchr("$%!*NBFS#", *line) != NULL));
    }
}

// Whether what's solid may stop being so, and whether an obstacle's component may change
static bool cuts_turn(const lowering *l) { return l->uses_off || l->switches || l->uses_answer || l->cuts; }
static bool cuts_follow(const lowering *l) { return l->shifts || l->sizes || l->cuts; }

// The obstacles that components make. They're before every class: the NavMeshes would else be cut after the systems written before
// what's here, and a way asked for in the first tick lead through what's shut
static void put_cuts(lowering *l)
{
    static const char *const glue[] = {
        "// On an obstacle a component of an Actor's makes, which is an entity of its own and that Actor's child: the component whose",
        "// place and size it has, where on it at a scale of 1, and the one that says whether it cuts and as what. Form is 1 for a",
        "// box that a Nav Modifier has round the component, and 2 for the one it has where its Actor has no collision. Fits is off",
        "// once what it's of changed, which a tick does before the NavMeshes are cut",
        "[Before(Navigation.ObstacleStages.Cut)]",
    };
    static const char *const says[] = {
        "// ...and on one of what's solid, which cuts while it blocks a Pawn or a Vehicle: which of the two it does",
        "[Before(Navigation.ObstacleStages.Cut)]",
        "component UnrealSolid { long Blocks; }",
        "",
        "*// What a component the code names cuts by: whether it does, a Dynamic Obstacle or a Nav Modifier that's relevant, whether it",
        "*// may, and as what area",
        "*[Before(Navigation.ObstacleStages.Cut)]",
        "*component UnrealCuts { bool On; bool Affects = true; int Area; }",
        "*",
        "N// A Nav Modifier, on an entity of its own that is its Actor's child",
        "Ncomponent UNavModifierComponent { long Which; float3 FailsafeExtent = float3(100, 100, 100); bool bIncludeAgentHeight = true; }",
        "N",
    };
    static const char *const sized[] = {
        "B// In meters with y up, by half of it as Unreal has that, and no thinner than a centimeter",
        "Bfloat3 UnrealCutSides(float3 half) { return Math.Max(half.xzy, float3(0.5)) / 50; }",
        "B",
        "%// Round a capsule, a Nav Modifier's box is as high as twice what's straight of it",
        "%float3 UnrealCutHalf(int kind, float3 size, bool boxed)",
        "%{",
        "%    if (kind == 1) return size;",
        "%    return float3(size.x, size.x, kind == 2 ? size.x : boxed ? (size.z - size.x) * 2 : size.z);",
        "%}",
        "%",
    };
    static const char *const fits[] = {
        "// One as its component is now. One that just spawned doesn't fit yet, as its Actor's first lines ran before it was there",
        "[Stage(Navigation.ObstacleStages.Cut, -1)]",
    };
    static const char *const fitted[] = {
        "{",
        "%    // (Its size is compared: one who crouches looks for obstacles on its way in the same system, so that may change none)",
        "%    bool grows = world.TryGet<UPrimitiveComponent>(cut.Of, out var sized);",
        "%    if (cut.Fits && (!grows || sized.Size == cut.Size)) return;",
        "%    cut.Size = sized.Size;",
        "!    if (cut.Fits) return;",
        "    cut.Fits = true;",
        "$    if (world.Has<USceneComponent>(cut.Of))",
        "$    {",
        "$        var spot = UnrealOnActor(world, cut.Of);",
        "$        mut float3 scale = spot.scale;",
        "$        if (obstacle.shape == Navigation.ObstacleShape.Ball) // As big as its shortest axis has it",
        "$        {",
        "$            float3 whole = UnrealStandsAt(world, world.Parent(this), UnrealStands { }).scale;",
        "$            float3 by = Math.Abs(whole * scale);",
        "$            scale = UnrealBy(float3(Math.Min(by.x, Math.Min(by.y, by.z))), whole);",
        "$        }",
        "$        place.localPosition = spot.at + Math.Rotate(spot.turn, spot.scale * cut.At);",
        "$        place.localRotation = Math.Normalize(UnrealTurned(spot.turn, UnrealFlips(spot.scale), cut.Turn));",
        "$        place.localScale = scale;",
        "$    }",
        "%    if (world.TryGet<UnrealSized>(cut.Of, out var how) && how.kind != 0 && grows)",
        "%    {",
        "%        float3 sides = UnrealCutSides(UnrealCutHalf(how.kind, sized.Size, cut.Form == 1));",
        "%        obstacle.size = sides;",
        "%        obstacle.radius = sides.x * 0.5;",
        "%        obstacle.height = sides.y;",
        "%    }",
        "N    if (world.TryGet<UNavModifierComponent>(cut.By, out var modifier))",
        "N    {",
        "N        obstacle.under = modifier.bIncludeAgentHeight;",
        "N        if (cut.Form == 2) obstacle.size = UnrealCutSides(modifier.FailsafeExtent);",
        "N    }",
        "*    if (!world.Has<UnrealSolid>(this) && world.TryGet<UnrealCuts>(cut.By, out var says))",
        "*    {",
        "*        obstacle.enabled = says.On && says.Affects && says.Area != 0;",
        "*        obstacle.area = says.Area > 0 ? says.Area - 1 : -1;",
        "*    }",
        "}",
        "",
        "// Each that an Actor has",
        "void UnrealFitCuts(mut World world, Entity on)",
        "{",
        "    for (var one = world.FirstChild(on); one != default; one = world.NextSibling(one))",
        "        if (world.Has<UnrealCut>(one)) world.Edit<UnrealCut>(one, its) { its.Fits = false; }",
        "}",
        "",
        "*UnrealCuts UnrealCutsOf(World world, Entity e)",
        "*{",
        "*    return world.Get<UnrealCuts>(Expected(e, \"What a component cuts the NavMesh by was asked for by a pointer to no component of the match's. Check that the UPROPERTY it's from holds one of the Actor's own, in Details or in its constructor.\"));",
        "*}",
        "*",
        "*void UnrealSetCuts(mut World world, Entity e, UnrealCuts to)",
        "*{",
        "*    world.Edit<UnrealCuts>(e, its) { its.On = to.On; its.Affects = to.Affects; its.Area = to.Area; }",
        "*    UnrealFitCuts(world, world.Parent(e));",
        "*}",
        "*",
        "*void UnrealSetCutOn(mut World world, Entity e, bool on) { mut var its = UnrealCutsOf(world, e); its.On = on; UnrealSetCuts(world, e, its); }",
        "*void UnrealSetCutAffects(mut World world, Entity e, bool affects) { mut var its = UnrealCutsOf(world, e); its.Affects = affects; UnrealSetCuts(world, e, its); }",
        "*void UnrealSetCutArea(mut World world, Entity e, int area) { mut var its = UnrealCutsOf(world, e); its.Area = area; UnrealSetCuts(world, e, its); }",
        "*",
        "NUNavModifierComponent UnrealModifierNow(World world, Entity e)",
        "N{",
        "N    return world.Get<UNavModifierComponent>(Expected(e, \"A Nav Modifier was asked for by a pointer to none of the match's. Check that the UPROPERTY it's from holds one of the Actor's own, in Details or in its constructor.\"));",
        "N}",
        "N",
        "Nvoid UnrealSetCutTall(mut World world, Entity e, bool tall)",
        "N{",
        "N    _ = UnrealModifierNow(world, e);",
        "N    world.Edit<UNavModifierComponent>(e, its) { its.bIncludeAgentHeight = tall; }",
        "N    UnrealFitCuts(world, world.Parent(e));",
        "N}",
        "N",
        "Nvoid UnrealSetCutFailsafe(mut World world, Entity e, float3 extent)",
        "N{",
        "N    _ = UnrealModifierNow(world, e);",
        "N    world.Edit<UNavModifierComponent>(e, its) { its.FailsafeExtent = extent; }",
        "N    UnrealFitCuts(world, world.Parent(e));",
        "N}",
        "N",
        "N// Those an Actor has, and the first",
        "NList<Entity> UnrealModifiersOf(World world, Entity on)",
        "N{",
        "N    mut List<Entity> all = [];",
        "N    for (var e = world.FirstChild(on); e != default; e = world.NextSibling(e))",
        "N        if (world.Has<UNavModifierComponent>(e)) all.Add(e);",
        "N    return all;",
        "N}",
        "N",
        "NEntity UnrealModifierOf(World world, Entity on)",
        "N{",
        "N    for (var e = world.FirstChild(on); e != default; e = world.NextSibling(e))",
        "N        if (world.Has<UNavModifierComponent>(e)) return e;",
        "N    return default;",
        "N}",
        "N",
    };
    static const char *const solid[] = {
        "// What's solid is gone round while queries find it and it blocks who walks, as Unreal asks of a component. One that's a Dynamic",
        "// Obstacle is that alone",
        "[Stage(Navigation.ObstacleStages.Cut, -1)]",
    };
    static const char *const stops[] = {
        "{",
        "    mut bool cuts = solid.Blocks != 0;",
        "F    cuts = cuts && !world.Has<Box3D.Off>(world.Parent(this));",
        "S    if (world.TryGet<UPrimitiveComponent>(cut.Of, out var its)) cuts = cuts && its.Enabled % 2 != 0;",
        "*    if (world.TryGet<UnrealCuts>(cut.Of, out var says)) cuts = cuts && says.Affects && !says.On;",
        "    if (obstacle.enabled != cuts) obstacle.enabled = cuts;",
        "}",
        "",
        "#// ...by what its body stops from now on (UnrealAnswer): the channels of a Pawn and a Vehicle are 2 and 6",
        "#void UnrealCutAnswers(mut World world, Entity on, long channels, int how)",
        "#{",
        "#    for (var one = world.FirstChild(on); one != default; one = world.NextSibling(one))",
        "#        if (world.Has<UnrealSolid>(one)) world.Edit<UnrealSolid>(one, its) { its.Blocks = how == 2 ? its.Blocks | (channels & 0x44) : its.Blocks & ~channels; }",
        "#}",
        "#",
    };
    if (!l->obstacles || !(cuts_turn(l) || cuts_follow(l))) return;
    put_cut_lines(l, glue, sizeof glue / sizeof *glue);
    put(l, (loc){0}, "component UnrealCut { Entity Of; float3 At; quaternion Turn = quaternion.identity; Entity By; int Form; bool Fits;%s }", l->sizes ? " float3 Size;" : "");
    put(l, (loc){0}, "");
    put_cut_lines(l, says, sizeof says / sizeof *says);
    if (cuts_follow(l)) {
        put_cut_lines(l, sized, sizeof sized / sizeof *sized);
        PUT_LINES(l, fits);
        put(l, (loc){0}, "system UnrealFitCut(mut UnrealCut cut, %sNavigation.Obstacle obstacle, %sWorld world)", l->sizes || l->cuts ? "mut " : "", l->shifts ? "mut Transform place, " : "");
        put_cut_lines(l, fitted, sizeof fitted / sizeof *fitted);
    }
    if (cuts_turn(l)) {
        const bool of_one = l->switches || l->cuts;
        PUT_LINES(l, solid);
        put(l, (loc){0}, "system UnrealCutSolid(%sUnrealSolid solid, mut Navigation.Obstacle obstacle%s)", of_one ? "UnrealCut cut, " : "", of_one || l->uses_off ? ", World world" : "");
        put_cut_lines(l, stops, sizeof stops / sizeof *stops);
    }
}

static void put_obstacles(lowering *l)
{
    static const char *const sets[] = {
        "// One that code gives an Actor, as FMatchNavObstacle says it: in the match's centimeters, with z up",
        "void UnrealSetObstacle(Entity on, FMatchNavObstacle its)",
        "{",
        "    // It's cut again each 10 centimeters it goes, and where it is once it stands still",
        "    mut var obstacle = Navigation.Obstacle { zUp = true, avoided = false, carves = true, onlyStationary = false, moveThreshold = 0.1, timeToStationary = 0.2 };",
        "    obstacle.enabled = its.AreaClass != 0;",
        "    obstacle.area = its.AreaClass > 0 ? its.AreaClass - 1 : -1;",
        "    obstacle.under = its.bIncludeAgentHeight;",
        "    obstacle.center = its.Center.xzy / 100;",
        "    obstacle.size = its.BoxExtent.xzy / 50;",
        "    obstacle.radius = (its.Shape == EMatchNavShape.Sphere ? its.SphereRadius : its.CapsuleRadius) / 100;",
        "    obstacle.height = its.CapsuleHalfHeight / 50;",
        "    obstacle.shape = its.Shape == EMatchNavShape.Box ? Navigation.ObstacleShape.Box : its.Shape == EMatchNavShape.Sphere ? Navigation.ObstacleShape.Ball : Navigation.ObstacleShape.Round;",
        "    Navigation.SetObstacle(on, obstacle);",
        "}",
        "",
    };
    static const char *const ground[] = {
        "// Ground made in code, on which an obstacle's area costs what it does on the level's. Those it has areas of its own for, it says",
        "void UnrealSetGround(Entity on, Navigation.NavMesh mesh, float radius)",
        "{",
        "    mut var ground = mesh;",
        "    var costs = UnrealNavCosts();",
        "    var entering = UnrealNavEntering();",
        "    mut int own = 1;",
        "    foreach (var area in mesh.areas) own = Math.Max(own, area + 1);",
        "    for (var i = ground.costs.count; i < costs.count; i++) ground.costs.Add(i < own ? 1 : costs[i]);",
        "    for (var i = ground.entering.count; i < entering.count; i++) ground.entering.Add(i < own ? 0 : entering[i]);",
        "    Navigation.SetGround(on, ground, true, radius / 100);",
        "}",
        "",
    };
    if (l->uses_null) {
        put(l, (loc){0}, "const int UnrealNavClass_UNavArea_Null = -1; // The rest are the editor's to number");
        put(l, (loc){0}, "");
    }
    if (l->masks_area) {
        put(l, (loc){0}, "int UnrealNavMask(int area) { return area > 0 ? 1 << (area - 1) : 0; } // An area's bit of an AreaMask, by its class");
        put(l, (loc){0}, "");
    }
    if (l->obstacles) {
        if (l->cuts && !l->physics && !l->places && l->collider->used) {
            put(l, (loc){0}, "component UPrimitiveComponent { long Which; int Enabled; } // A pointer to a collision component, of which what it cuts by alone is asked");
            put(l, (loc){0}, "");
        }
        if (l->said) sb_printf(&l->held, "obstacles\n%s%s%s", l->cuts ? "cuts\n" : "", l->modifier->used ? "modifiers\n" : "", cuts_turn(l) || cuts_follow(l) ? "cutsof\n" : "");
        if (l->sets_obstacle) PUT_LINES(l, sets);
    }
    if (!l->sets_ground) return;
    if (l->said) sb_put(&l->held, "navcosts\n");
    PUT_LINES(l, ground);
}
