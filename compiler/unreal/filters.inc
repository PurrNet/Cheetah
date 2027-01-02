// What a body meets, changed in the match: Body->SetCollisionResponseToChannel(...) and the two like it. PurrBodies.cpp lays
// the filters out, and bakes the shapes of a class whose body is changed so that each may change (FPurrBodies::Open).
// Included by lower.c, above static_call.

// The bits of `e`'s kind of response: 0 through it, 1 into it, 2 stopped by it. NULL, and said, where it's none
static const char *response_of(lowering *l, const expr *e)
{
    static const named ways[] = {{"ECR_Ignore", "0"}, {"ECR_Overlap", "1"}, {"ECR_Block", "2"}};
    if (e->kind == E_PAREN) return response_of(l, e->a);
    if (e->kind == E_COND) {
        const value c = lower_expr(l, e->a);
        const char *test = as(l, c, &t_bool, e->a->at), *a = response_of(l, e->b), *b = a ? response_of(l, e->c) : NULL;
        return b ? text("((%s) ? %s : %s)", test, a, b) : NULL;
    }
    for (size_t i = 0; says(e, "ECollisionResponse") && i < sizeof ways / sizeof *ways; i++)
        if (str_eq_c(e->name, ways[i].cpp)) return ways[i].purr;
    SAY(l, e->at, "PUE0005: write ECR_Block, ECR_Overlap or ECR_Ignore here, or a choice of two: bGhost ? ECR_Ignore : ECR_Block");
    return NULL;
}

// What to write in place of the rest that Unreal's components have of it. False where `n` is none of it
static bool says_filter(lowering *l, const str n)
{
    static const named others[] = {
        {"SetCollisionProfileName", "write what the preset says: Body->SetCollisionResponseToAllChannels(ECR_Block); and then Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);"},
        {"SetCollisionEnabled", "write SetActorEnableCollision(false), which takes the Actor's body out of the match until it's true again, or turn one component off by its own name: Shield->SetCollisionEnabled(ECollisionEnabled::NoCollision);"},
        {"GetCollisionEnabled", "write GetActorEnableCollision(), or ask one component by its own name: Shield->GetCollisionEnabled()"},
        {"SetGenerateOverlapEvents", "ask one component by its own name: Shield->SetGenerateOverlapEvents(false)"},
        {"GetGenerateOverlapEvents", "ask one component by its own name: Shield->GetGenerateOverlapEvents()"},
        {"GetCollisionResponseToChannel", "keep what you gave SetCollisionResponseToChannel in a UPROPERTY() bool, and read that"},
        {"GetCollisionResponseToChannels", "keep what you gave SetCollisionResponseToChannel in a UPROPERTY() bool, and read that"},
        {"SetCollisionResponseToChannels", "write a line for each channel: Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);"},
        {"GetCollisionObjectType", "keep what you gave SetCollisionObjectType in a UPROPERTY(), and read that"},
    };
    for (size_t i = 0; i < sizeof others / sizeof *others; i++) {
        if (!str_eq_c(n, others[i].cpp)) continue;
        NOTE(l, "%s", others[i].purr);
        return true;
    }
    return false;
}

// Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore), ...ToAllChannels(ECR_Ignore) and SetCollisionObjectType(ECC_Pawn),
// of the body of `e`, NULL for this one's. False where `n` is none of them
static bool filter_call(lowering *l, const expr *call, const str n, const char *e, decl *of, value *v)
{
    const bool one = str_eq_c(n, "SetCollisionResponseToChannel"), kind = str_eq_c(n, "SetCollisionObjectType");
    if (!one && !kind && !str_eq_c(n, "SetCollisionResponseToAllChannels")) return false;
    *v = (value){.s = "default", .type = &bad};
    if (!takes(l, call, one ? 2 : 1, one ? 2 : 1)) return lost(l), true;
    const int bit = one || kind ? channel_of(call->args.items[0]) : 0;
    if (bit < 0 || (kind && !(l->objects & 1LL << bit))) {
        SAY(l, call->args.items[0]->at, kind ? "PUE0005: write a kind of object here, like ECC_Pawn, ECC_WorldDynamic or one of the project's own, ECC_GameTraceChannel1"
                                             : "PUE0005: write the channel here, like ECC_Pawn or ECC_GameTraceChannel1");
        if (kind && bit >= 0) NOTE(l, "a channel that only traces ask on is no kind of object. The project's own kinds are in Project Settings > Collision > Object Channels");
        return lost(l), true;
    }
    const char *how = kind ? NULL : response_of(l, call->args.items[one]);
    if (!kind && !how) return lost(l), true;
    of->answers = true;
    if (kind) {
        l->uses_become = true;
        put(l, call->at, "UnrealBecome(%s, %s, %lldL);", world(l, true), e ? e : me(l), 1LL << bit);
    } else {
        l->uses_answer = true;
        put(l, call->at, "UnrealAnswer(%s, %s, %lldL, %s);", world(l, true), e ? e : me(l), one ? 1LL << bit : (1LL << TRACE_CHANNELS) - 1, how);
    }
    *v = made("", &t_void);
    return true;
}

// Which kinds of object a shape that stops none would block: its mask can't say, or a body of the kind would stop at it
#define PUT_ASKS "// On a shape that is only asked for (Query Only), which stops nothing whatever it answers, and the kinds of object it blocks", "component UnrealAsks { long kinds; }",

// Lines of the match's: `T` first, one only where it hears Touched or Parted, `C`, only where code turns collision components
// off and on, `Z` where it sizes one and `N` where it doesn't, `Y` where it moves a component and `X` where it doesn't, `Q` where
// it does either and `M` where it does neither, `V` where it turns one's overlap events off and on, which is either too, and `O`
// where something cuts the NavMeshes. `$O` is the channels that are kinds of object, and `$V` what a component says of its events
static void put_filter_lines(lowering *l, const char *const *lines, const size_t count, const bool touches)
{
    for (size_t i = 0; i < count; i++) {
        const char *line = lines[i], *const o = strstr(line, "$O"), *const v = strstr(line, "$V");
        const bool changes = l->sizes || l->shifts || l->sets_overlaps;
        if ((*line == 'O' && !l->obstacles) || (*line == 'T' && !touches) || (*line == 'C' && !l->collider->used) || (*line == 'Z' && !l->sizes) || (*line == 'N' && l->sizes)
            || (*line == 'Y' && !l->shifts) || (*line == 'X' && l->shifts) || (*line == 'M' && changes) || (*line == 'Q' && !changes) || (*line == 'V' && !l->sets_overlaps)) continue;
        line += strchr("OTCZNXYMQV", *line) && *line;
        if (o) put(l, (loc){0}, "%.*s%lldL%s", (int)(o - line), line, l->objects, o + 2);
        else if (v) put(l, (loc){0}, "%.*s%s%s", (int)(v - line), line, l->sets_overlaps ? " bool Overlaps = true;" : "", v + 2);
        else put(l, (loc){0}, "%s", line);
    }
}

// `touches`: the match hears Touched or Parted, so a shape has a sensor beside it for what comes into it
static void put_filters(lowering *l, const bool touches)
{
    static const char *const both[] = {
        "// The shapes of a body past its first, each on a Part. PurrAddParts adds them where the match changes what the body meets",
        "component UnrealShapes { List<Entity> all; }",
        "",
        PUT_ASKS
        "// ...or that only stops (Physics Only), which no trace finds and nothing hears of coming into",
        "component UnrealStops { }",
        "",
    };
    static const char *const answer[] = {
        "// What one shape does from now on with what is of `channels`: 0 lets it through, 1 has it come into it, 2 stops it",
        "void UnrealAnswerShape(mut World world, Entity shape, long channels, int how)",
        "{",
        "    if (!world.TryGet<Box3D.CollisionFilter>(shape, out var was)) return;",
        "C    if (world.TryGet<UnrealPiece>(shape, out var piece)) // It answers so once its component is on",
        "C    {",
        "C        mut long blocks = piece.mask & 0x3FFFFFFFL & ~channels;",
        "C        mut long lets = (piece.mask >> 32) & 0x3FFFFFFFL & ~channels;",
        "C        if (how == 1) lets |= channels;",
        "C        if (how == 2) blocks |= channels;",
        "C        world.Edit<UnrealPiece>(shape, its) { its.mask = blocks | (lets << 32); }",
        "C        UnrealFitPiece(world, shape, world.Get<UnrealPiece>(shape));",
        "C        return;",
        "C    }",
        "T    if (world.Has<UnrealTwin>(shape))",
        "T    {",
        "T        long into = how == 1 ? was.mask | (channels & $O) : was.mask & ~channels;",
        "T        if (into != was.mask) world.Edit<Box3D.CollisionFilter>(shape, its) { its.mask = into; }",
        "T        return;",
        "T    }",
        "    mut long stops = was.mask & 0x3FFFFFFFL & ~channels;",
        "    mut long sees = (was.mask >> 32) & 0x3FFFFFFFL & ~channels;",
        "    if (how == 1) sees |= channels;",
        "    mut long kinds = 0;",
        "    if (world.TryGet<UnrealAsks>(shape, out var asks))",
        "    {",
        "        kinds = asks.kinds & ~channels;",
        "        if (how == 2) kinds |= channels & $O;",
        "        if (how == 2) stops |= channels & ~$O;",
        "        if (kinds != asks.kinds) world.Edit<UnrealAsks>(shape, its) { its.kinds = kinds; }",
        "    }",
        "    else if (how == 2) stops |= channels;",
        "    bool asked = !world.Has<UnrealStops>(shape);",
        "    if (!asked) stops = stops & $O;",
        "    if (!asked) sees = 0;",
        "    long mask = (stops | sees | kinds) == 0 ? 0 : stops | (sees << 32) | (kinds == 0 ? 0 : 0x40000000) | (asked ? 0x4000000000000000 : 0);",
        "    if (mask == was.mask) return;",
        "    world.Edit<Box3D.CollisionFilter>(shape, its) { its.mask = mask; }",
        "}",
        "",
        "void UnrealAnswer(mut World world, Entity e, long channels, int how)",
        "{",
        "    Expected(e);",
        "    UnrealAnswerShape(world, e, channels, how);",
        "O    UnrealCutAnswers(world, e, channels, how);",
        "    if (!world.TryGet<UnrealShapes>(e, out var more)) return;",
        "    if (more.all.count == 0) e.Send(UnrealAnswers { channels = channels, how = how });",
        "    foreach (var shape in more.all) UnrealAnswerShape(world, shape, channels, how);",
        "}",
        "",
        "// The rest of the shapes of one just spawned come with it, and are told then",
        "event UnrealAnswers { long channels; int how; }",
        "",
        "event(UnrealAnswers told) UnrealAnswerRest(UnrealShapes more, mut World world)",
        "{",
        "    foreach (var shape in more.all) UnrealAnswerShape(world, shape, told.channels, told.how);",
        "}",
        "",
    };
    static const char *const become[] = {
        "// The kind of object one shape is from now on, a bit",
        "void UnrealBecomeShape(mut World world, Entity shape, long kind)",
        "{",
        "    if (!world.Has<Box3D.CollisionFilter>(shape)) return;",
        "T    if (world.Has<UnrealTwin>(shape))",
        "T    {",
        "T        world.Edit<Box3D.CollisionFilter>(shape, its) { its.category = kind | (kind << 32); }",
        "T        return;",
        "T    }",
        "    world.Edit<Box3D.CollisionFilter>(shape, its) { its.category = kind; }",
        "}",
        "",
        "// ...and to what its wheels stand on",
        "void UnrealBecome(mut World world, Entity e, long kind)",
        "{",
        "    Expected(e);",
        "    UnrealBecomeShape(world, e, kind);",
        "    if (world.FirstChild(e) == default) e.Send(UnrealBecomes { kind = kind });",
        "    else UnrealBecomeUnder(world, e, kind);",
        "}",
        "",
        "void UnrealBecomeUnder(mut World world, Entity e, long kind)",
        "{",
        "    for (var part = world.FirstChild(e); part != default; part = world.NextSibling(part))",
        "    {",
        "        if (world.Has<Box3D.Wheel>(part)) world.Edit<Box3D.Wheel>(part, wheel) { wheel.category = kind; }",
        "    }",
        "    if (!world.TryGet<UnrealShapes>(e, out var more)) return;",
        "    foreach (var shape in more.all) UnrealBecomeShape(world, shape, kind);",
        "}",
        "",
        "// The wheels and the rest of the shapes of one just spawned come with it, and are told then",
        "event UnrealBecomes { long kind; }",
        "",
        "event(UnrealBecomes told) UnrealBecomeRest(with Box3D.CollisionFilter, mut World world) { UnrealBecomeUnder(world, this, told.kind); }",
        "",
    };
    static const struct {
        const char *const *lines;
        size_t count;
    } parts[] = {{both, sizeof both / sizeof *both}, {answer, sizeof answer / sizeof *answer}, {become, sizeof become / sizeof *become}};
    const bool uses[] = {l->uses_answer || l->uses_become || l->collider->used, l->uses_answer, l->uses_become};
    for (size_t k = 0; k < sizeof parts / sizeof *parts; k++)
        if (uses[k]) put_filter_lines(l, parts[k].lines, parts[k].count, touches);
}
