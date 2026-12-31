// Use RVOAvoidance of a Purr Character Movement, over packages/navigation's own avoidance (avoidance.purr): the component is
// an Avoider there, whose settings and whereabouts it's told each tick, and Move asks the package for the velocity that
// passes by the others. The match has all of it only where the level or the code names a setting of it: else Purr::GoAround
// is what it's given, and the component is without those fields.
//
// Its groups are an FNavAvoidanceMask, Unreal's own, which is an int in the match: a bit each.
// Included by lower.c, beside cars.inc.

static const char mask_types[] =
    "USTRUCT(meta = (Purr = \"int\")) struct FNavAvoidanceMask { GENERATED_BODY()\n"
    "UFUNCTION(meta = (Purr = \"(($s & (1 << $0)) != 0)\")) bool HasGroup(int32 GroupID) const;\n"
    "UFUNCTION(meta = (Purr = \"$s |= 1 << $0\")) void SetGroup(int32 GroupID);\n"
    "UFUNCTION(meta = (Purr = \"$s &= ~(1 << $0)\")) void ClearGroup(int32 GroupID);\n"
    "UFUNCTION(meta = (Purr = \"$s = 0\")) void ClearAll();\n"
    "UFUNCTION(meta = (Purr = \"$s = $0\")) void SetFlagsDirectly(int32 NewFlagset); };\n"
    "USTRUCT(meta = (Purr = \"int\")) struct FNavAgentSelector { GENERATED_BODY()\n"
    "UFUNCTION(meta = (Purr = \"UnrealHasAgent($s, $0)\")) bool Contains(int32 AgentIndex) const;\n"
    "UFUNCTION(meta = (Purr = \"(($s & 2147483647) != 0)\")) bool ContainsAnyAgent() const;\n"
    "UFUNCTION(meta = (Purr = \"UnrealAddAgent($s, $0)\")) void Set(int32 AgentIndex);\n"
    "UFUNCTION(meta = (Purr = \"$s = 0\")) void Empty();\n"
    "UFUNCTION(meta = (Purr = \"(($s & 2147483647) == ($0 & 2147483647))\")) bool IsSame(FNavAgentSelector Other) const;\n"
    "UFUNCTION(meta = (Purr = \"($s & 2147483647)\")) int32 GetAgentBits() const; };\n";

static const char avoid_class[] = "UPurrCharacterMovement";

static bool avoid_setting(const str n)
{
    static const char *const all[] = {"bUseRVOAvoidance", "AvoidanceConsiderationRadius", "AvoidanceWeight", "AvoidanceGroup", "GroupsToAvoid", "GroupsToIgnore"};
    for (size_t i = 0; i < sizeof all / sizeof *all; i++)
        if (str_eq_c(n, all[i])) return true;
    return false;
}

// Whether `f` is one of the component's settings of it
static bool of_avoidance(const lowering *l, const field *f)
{
    if (!avoid_setting(f->name)) return false;
    const decl *const d = cpp_find(&l->prog, str_from(avoid_class));
    return d && d->fields.count && f >= d->fields.items && f < d->fields.items + d->fields.count;
}

// What to write for a name of Unreal's avoidance the match hasn't: its Character Movement's and its crowds'. NULL for any other
static const char *avoids_instead(const str n)
{
    static const char ticked[] = "the match's characters go around each other by their Purr Character Movement: tick its Use RVOAvoidance, or write Movement->SetAvoidanceEnabled(true)";
    static const char held[] = "each tick works out anew how it goes around the others. To have it go straight on for a while, write Movement->AvoidanceWeight = 1";
    static const char its[] = "it's the Purr Character Movement's: write Movement->";
    static const struct {
        const char *name, *instead;
    } known[] = {
        {"UCrowdFollowingComponent", ticked}, {"ADetourCrowdAIController", ticked}, {"UCrowdManager", ticked}, {"UAvoidanceManager", ticked}, {"GetAvoidanceManager", ticked},
        {"AvoidanceLockVelocity", held}, {"AvoidanceLockTimer", held}, {"SetAvoidanceVelocityLock", held},
        {"bUseRVOPostProcess", "where it goes is said with AddMovementInput, and it goes around the others from there"},
        {"SetRVOAvoidanceWeight", "write Movement->AvoidanceWeight = 0.8f"}, {"GetRVOAvoidanceWeight", "write Movement->AvoidanceWeight"},
        {"GetRVOAvoidanceConsiderationRadius", "write Movement->AvoidanceConsiderationRadius"},
        {"GetRVOAvoidanceRadius", "it's as wide as its capsule: keep that in a UPROPERTY of its Actor"}, {"GetRVOAvoidanceHeight", "write Match::CapsuleHalfHeight() in the Actor's own code"},
        {"AvoidanceUID", "name the Actor itself: each has one Purr Character Movement"}, {"GetRVOAvoidanceUID", "name the Actor itself: each has one Purr Character Movement"},
        {"SetAvoidanceGroup", "write SetAvoidanceGroupMask, which takes the same number"}, {"SetGroupsToAvoid", "write SetGroupsToAvoidMask, which takes the same number"},
        {"SetGroupsToIgnore", "write SetGroupsToIgnoreMask, which takes the same number"},
    };
    if (str_starts_with_c(n, "SetCrowd")) return ticked;
    for (size_t i = 0; i < sizeof known / sizeof *known; i++)
        if (str_eq_c(n, known[i].name)) return known[i].instead;
    static const char *const own[] = {"SetAvoidanceEnabled", "SetAvoidanceGroupMask", "SetGroupsToAvoidMask", "SetGroupsToIgnoreMask", "GetAvoidanceGroupMask", "GetGroupsToAvoidMask", "GetGroupsToIgnoreMask"};
    bool has = avoid_setting(n);
    for (size_t i = 0; i < sizeof own / sizeof *own; i++) has |= str_eq_c(n, own[i]);
    return has ? text("%s" STR_FMT, its, STR_ARG(n)) : NULL;
}

// Unreal's own structs of a bit each, an int in the match: the groups of its avoidance, and the agents a link is for (links.inc)
static const struct bits {
    const char *name, *one, *whole; // What a bit of it is called before its number, and all of them as a number
    int count;
    int first; // What one has that's made of nothing
    const char *has, *make;
} bit_sets[] = {
    {"FNavAvoidanceMask", "bGroup", "Packed", 32, 0, "bGroup0 to bGroup31, Packed, HasGroup, SetGroup, ClearGroup, ClearAll and SetFlagsDirectly", "FNavAvoidanceMask Groups; Groups.SetGroup(1);"},
    {"FNavAgentSelector", "bSupportsAgent", "PackedBits", 31, 0x7fffffff, "bSupportsAgent0 to bSupportsAgent30, Contains, ContainsAnyAgent, Set, Empty, IsSame and GetAgentBits", "FNavAgentSelector Agents; Agents.Empty(); Agents.Set(1);"},
};

static const struct bits *bits_of(const type *t)
{
    for (size_t i = 0; t->kind == K_STRUCT && t->of && i < sizeof bit_sets / sizeof *bit_sets; i++)
        if (str_eq_c(t->of->name, bit_sets[i].name)) return &bit_sets[i];
    return NULL;
}

static bool is_mask(const type *t) { return bits_of(t) != NULL; }

// What one is that nothing was said of
static char *mask_first(const type *t) { return text("%d", bits_of(t)->first); }

static const char *mask_note(const type *t)
{
    return str_eq_c(t->of->name, "FNavAvoidanceMask") ? "set its Packed, a bit each group, or a group of it: AvoidanceGroup.bGroup1 = true" : "write FNavAgentSelector(...), a bit each agent, or set one: Link.SupportedAgents.Set(1)";
}

// Which of them `n` is, bGroup3's 3, and -1 for none
static int mask_group(const struct bits *of, const str n)
{
    const int word = (int)strlen(of->one);
    if (!str_starts_with_c(n, of->one) || n.len == word || n.len > word + 2 || (n.len == word + 2 && n.ptr[word] == '0')) return -1;
    int is = 0;
    for (int i = word; i < n.len; i++) {
        if (!isdigit((unsigned char)n.ptr[i])) return -1;
        is = is * 10 + n.ptr[i] - '0';
    }
    return is < of->count ? is : -1;
}

static value no_group(lowering *l, const struct bits *of, const loc at, const str n)
{
    SAY(l, at, "PUE0007: an %s has no '" STR_FMT "' simulated code can read", of->name, STR_ARG(n));
    NOTE(l, "it has %s", of->has);
    return lost(l);
}

// Mask.bGroup3, and Mask.Packed, all of them as a number
static value mask_member(lowering *l, const value mask, const loc at, const str n)
{
    const struct bits *const of = bits_of(mask.type);
    value v = mask;
    v.fresh = false;
    if (str_eq_c(n, of->whole)) {
        v.type = &t_int;
        return v;
    }
    const int group = mask_group(of, n);
    if (group < 0) return no_group(l, of, at, n);
    value *const whole = NEW(value);
    *whole = mask;
    whole->type = &t_int;
    v.s = text("((%s & (1 << %d)) != 0)", wrap(mask), group);
    v.type = &t_bool;
    v.compound = false;
    v.mask = whole;
    v.group = group;
    return v;
}

// Mask.bGroup3 = bHides;
static void put_group(lowering *l, const loc at, const value to, const char *is)
{
    const value whole = *to.mask;
    if (!strcmp(is, "true")) put_change(l, at, whole, "", text(" |= 1 << %d", to.group));
    else if (!strcmp(is, "false")) put_change(l, at, whole, "", text(" &= ~(1 << %d)", to.group));
    else put_change(l, at, whole, "", text(" = (%s) ? %s | (1 << %d) : %s & ~(1 << %d)", is, wrap(whole), to.group, wrap(whole), to.group));
}

// FNavAvoidanceMask(), FNavAgentSelector(3), and what a Make node of a Blueprint is: FNavAvoidanceMask{.bGroup1 = true}
static value mask_made(lowering *l, const expr *e)
{
    const struct bits *const of = bits_of(e->type);
    if (e->args.count == 1 && !e->names.count) {
        const value from = lower_for(l, e->args.items[0], e->type);
        if (same(from.type, e->type) || from.type->kind == K_BAD) return from;
        if (of->first && number(from.type)) return made(as(l, from, &t_int, e->at), e->type);
    }
    if (e->args.count && !e->names.count) {
        SAY(l, e->at, "PUE0005: an %s is made %s, and given its %s after: %s", of->name, of->first ? "with all agents" : "empty", of->first ? "own" : "groups", of->make);
        return lost(l);
    }
    unsigned known = (unsigned)of->first;
    sb out = {0};
    for (int i = 0; i < e->args.count; i++) {
        const int group = mask_group(of, e->names.items[i]);
        if (group < 0) return no_group(l, of, e->args.items[i]->at, e->names.items[i]);
        const char *const is = arg(l, e, i, &t_bool);
        if (!strcmp(is, "true")) known |= 1u << group;
        else known &= ~(1u << group);
        if (strcmp(is, "true") != 0 && strcmp(is, "false") != 0) sb_printf(&out, " | ((%s) ? 1 << %d : 0)", is, group);
    }
    const char *const bits = known == 1u << 31 ? "0x80000000" : text("%d", (int)known); // (`-2147483648` is a long)
    value v = made(text("%s%s", bits, out.data ? out.data : ""), e->type);
    v.compound = out.len || (int)known < 0;
    return v;
}

// What the code says of the settings, for the editor, which knows whether any in the match has it on (PurrBuild.cpp):
// `avoids<TAB>on` where it may turn it on itself, and `avoids<TAB><what does nothing where none has it on><TAB><where>`
static void tell_avoids(lowering *l, const str named, const bool on, const loc at)
{
    if (!l->said || (l->m && str_eq_c(l->m->owner->name, avoid_class))) return; // Its own setters say nothing of who calls them
    char *const line = on ? "avoids\ton\n" : text("avoids\t" STR_FMT "\t%s:%d\n", STR_ARG(named), diag_source(at.file)->path, at.line);
    if (!l->asks.data || !strstr(l->asks.data, line)) sb_put(&l->asks, line);
}

// ...by a line that sets one: Movement->AvoidanceWeight = 0.8f
static void sets_avoids(lowering *l, const expr *e, const value to, const char *is)
{
    if (!to.of || !str_eq_c(to.of->name, avoid_class)) return;
    const expr *on = e;
    while (on->kind == E_MEMBER && !avoid_setting(on->name)) on = on->a;
    if ((on->kind == E_MEMBER || on->kind == E_NAME) && avoid_setting(on->name)) tell_avoids(l, on->name, str_eq_c(on->name, "bUseRVOAvoidance") && strcmp(is, "false") != 0, e->at);
}

// ...or by one that calls one of its setters
static void calls_avoids(lowering *l, const expr *call, const method *m)
{
    if (!str_eq_c(m->owner->name, avoid_class) || m->constant || call->args.count != 1) return;
    const bool turns = str_eq_c(m->name, "SetAvoidanceEnabled");
    if (!turns && !str_eq_c(m->name, "SetAvoidanceGroupMask") && !str_eq_c(m->name, "SetGroupsToAvoidMask") && !str_eq_c(m->name, "SetGroupsToIgnoreMask")) return;
    const expr *is = call->args.items[0];
    while (is->kind == E_PAREN) is = is->a;
    tell_avoids(l, m->name, turns && !(is->kind == E_BOOL && str_eq_c(is->name, "false")), call->at);
}

// The character movement's Purr::GoAround(Velocity, Across, Weight)
static value avoid_call(lowering *l, const expr *call)
{
    if (!takes(l, call, 3, 3)) return lost(l);
    char *const goes = arg(l, call, 0, &t_vec3);
    if (!l->avoids) return made(goes, &t_vec3);
    reach(l, N_TIME);
    const char *const across = arg(l, call, 1, &t_vec3);
    return made(text("UnrealGoAround(%s, %s, %s, %s, %s, purrTime.delta)", world(l, false), me(l), goes, across, arg(l, call, 2, &t_float)), &t_vec3);
}

// Purr::Groups(1), what its groups are at first
static value groups_call(lowering *l, const expr *call)
{
    if (!takes(l, call, 1, 1)) return lost(l);
    decl *const mask = cpp_find(&l->prog, str_from("FNavAvoidanceMask"));
    use(l, mask);
    type *const t = NEW(type);
    *t = (type){.kind = K_STRUCT, .of = mask, .name = mask->name};
    return made(arg(l, call, 0, &t_int), t);
}

static void put_avoidance(lowering *l)
{
    static const char *const seen[] = {
        "// What a Purr Character Movement is to the others: in meters, with y up. Its capsule keeps 2 centimeters off what it walks beside,",
        "// so that's how wide it is. One that stands or falls steps aside for nobody",
        "Navigation.Avoider UnrealAvoiderOf(UPurrCharacterMovement its, World world, Entity e)",
        "{",
        "    float3 size = UnrealCapsuleOf(world, e);",
        "    float3 feet = world.LocalToWorld(e).c3.xyz - float3(0, 0, size.z);",
        "    bool goes = its.bOnGround && its.Velocity != default;",
        "    mut var avoider = Navigation.Avoider { enabled = its.bUseRVOAvoidance };",
        "    avoider.seen = Navigation.Presence { at = feet.xzy / 100, velocity = float3(its.Velocity.x, 0, its.Velocity.y) / 100, radius = (size.x + 2) / 100, height = size.y / 50 };",
        "    avoider.seen.layers = its.AvoidanceGroup;",
        "    avoider.seen.weight = goes ? Math.Clamp(its.AvoidanceWeight, 0, 1) : 1;",
        "    // As far ahead as Unreal's own looks, half a second",
        "    avoider.sight = Navigation.Sight { mask = its.GroupsToAvoid, ignored = its.GroupsToIgnore, range = Math.Max(its.AvoidanceConsiderationRadius, 0) / 100, horizon = 0.5 };",
        "    return avoider;",
        "}",
        "",
        "event(EarlySpawned) UnrealAvoider(UPurrCharacterMovement its, World world)",
        "{",
        "    var avoider = UnrealAvoiderOf(its, world, this);",
        "    this.Add(avoider);",
        "    if (avoider.enabled) this.Add(Navigation.Avoided { seen = avoider.seen }); // The others see it from its first tick on",
        "}",
        "",
        "[Stage(Navigation.AvoidanceStages.See, -1)]",
        "system UnrealToAvoider(UPurrCharacterMovement its, mut Navigation.Avoider avoider, World world)",
        "{",
        "    if (its.bUseRVOAvoidance || avoider.enabled) avoider = UnrealAvoiderOf(its, world, this);",
        "}",
        "",
        "// What it goes at to pass by the others, where it was to go at `speed`: no faster, and in the plane it's held to",
        "float3 UnrealGoAround(World world, Entity e, float3 speed, float3 across, float weight, float dt)",
        "{",
        "    if (weight >= 1 || speed == default) return speed;",
        "    mut var avoider = world.Get<Navigation.Avoider>(e);",
        "    avoider.seen.weight = Math.Max(weight, 0);",
        "    avoider.speed = Math.Length(speed) / 100;",
        "    float3 wish = speed.xzy / 100;",
    };
    static const char *const paths[] = {
        "    var path = world.TryGet<UPurrPathFollowing>(e, out var follows) ? follows : default;",
        "    if (path.Status == EMoveStatus.Moving) avoider.sight.goal = path.GoalActor;",
        "    // On a path it keeps to its ground too",
        "    float3 goes = path.Status == EMoveStatus.Moving && path.bFindsPath ? Navigation.Around(avoider, path.Way, e, wish, dt) : Navigation.Around(avoider, e, wish, dt);",
    };
    static const char *const plain[] = {
        "    float3 goes = Navigation.Around(avoider, e, wish, dt);",
    };
    static const char *const ends[] = {
        "    if (Math.LengthSq(goes - wish) < 0.0000001) return speed; // With nobody in its way, to the bit",
        "    return (goes.xzy - across * Math.Dot(goes.xzy, across)) * 100;",
        "}",
        "",
    };
    const decl *const its = cpp_find(&l->prog, str_from(avoid_class)), *const path = cpp_find(&l->prog, str_from("UPurrPathFollowing"));
    if (l->avoids && l->said) sb_put(&l->held, "avoidance\n");
    if (!l->avoids || !its || !its->used) return;
    l->physics = true;
    own_need(l, "UnrealCapsuleOf(");
    PUT_LINES(l, seen);
    if (path && path->used) PUT_LINES(l, paths);
    else PUT_LINES(l, plain);
    PUT_LINES(l, ends);
}
