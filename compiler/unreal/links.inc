// Ways that aren't walked, from one place on the ground to another, over packages/navigation's own (link.purr): the simple links of a
// Nav Link Proxy, those of a Nav Link component, a smart link, those paths were built with, and FMatchNavigation::SetLinks(this, Links).
//
// The plugin's Purr Path Following goes over them by its FPurrWay, whose calls that say a link are written another way where the match has
// one (way_over), and not at all where it has none: a game without links is as it was before there were any.
//
// A simple link that stands still is in the NavMesh it was built with (PurrNavBake.cpp). One of a simulated Actor's, and each smart link, is on
// an entity (PurrLinks.cpp): a Nav Link Proxy's is that Actor itself, which a UPROPERTY points at as at any other of the level's
// (plain.inc), and a component's a child of its Actor's. What the code switches of one is in UNavLinkCustomComponent there, and the
// package's Links is made again from that.
// Included by lower.c, below obstacles.inc.

static const char link_types[] =
    "UENUM() enum class ENavLinkDirection : uint8 { BothWays, LeftToRight, RightToLeft };\n"
    "USTRUCT() struct FNavigationLink { GENERATED_BODY() UPROPERTY() FVector Left = FVector(0, -50, 0); UPROPERTY() FVector Right = FVector(0, 50, 0);\n"
    "UPROPERTY() float LeftProjectHeight = 0; UPROPERTY() float MaxFallDownLength = 1000; UPROPERTY() float SnapRadius = 30; UPROPERTY() float SnapHeight = 50; UPROPERTY() bool bUseSnapHeight = false;\n"
    "UPROPERTY() ENavLinkDirection Direction = ENavLinkDirection::BothWays; UPROPERTY() FNavAgentSelector SupportedAgents; UPROPERTY() TSubclassOf<UNavArea> AreaClass;\n"
    "FNavigationLink() {}\n"
    "FNavigationLink(const FVector& InLeft, const FVector& InRight) : Left(InLeft), Right(InRight) {}\n"
    "void SetAreaClass(TSubclassOf<UNavArea> InAreaClass) { if (InAreaClass) AreaClass = InAreaClass; }\n"
    "TSubclassOf<UNavArea> GetAreaClass() const { return AreaClass ? AreaClass : UNavArea_Default::StaticClass(); }\n"
    "FNavigationLink Transform(const FTransform& By) const { FNavigationLink To = *this; To.Left = By.TransformPosition(Left); To.Right = By.TransformPosition(Right); return To; }\n"
    "FNavigationLink Translate(const FVector& By) const { FNavigationLink To = *this; To.Left += By; To.Right += By; return To; }\n"
    "FNavigationLink Rotate(const FRotator& By) const { FNavigationLink To = *this; To.Left = By.RotateVector(Left); To.Right = By.RotateVector(Right); return To; } };\n";

// UGameplayStatics' own, whose first value the match hasn't: what falls there falls by its own gravity
static const char arc_types[] =
    "USTRUCT(meta = (Purr = \"bool\")) struct FPurrArc { GENERATED_BODY()\n"
    "UFUNCTION(meta = (Purr = \"UnrealSuggestArc($0, $1, $2, $3, $4, $5)\")) static bool SuggestProjectileVelocity_CustomArc(FVector& OutLaunchVelocity, FVector StartPos, FVector EndPos, float GravityZ, float OverrideGravityZ, float ArcParam); };\n";

// ---------------------------------------------------------------------------
// A Nav Link Proxy, and a smart link

// The match has links
static void use_links(lowering *l)
{
    if (!l->links) l->grew = l->links = true;
    l->navigates = true;
}

static bool is_smart(const type *t)
{
    return t->kind == K_OBJECT && t->of && t->of->smart;
}

static bool holds_smart(const type *t)
{
    if (t->kind == K_MAP && holds_smart(t->key)) return true;
    if (t->kind == K_LIST || t->kind == K_MAP || t->kind == K_SET) return holds_smart(t->item);
    return is_smart(t);
}

static bool is_proxy(const lowering *l, const type *t)
{
    return t->kind == K_OBJECT && t->plain && cpp_names_proxy(&l->prog, t->name);
}

static const type *struct_named(lowering *l, const char *name)
{
    decl *const d = cpp_find(&l->prog, str_from(name));
    use(l, d);
    type *const t = NEW(type);
    *t = (type){.kind = d->kind == D_ENUM ? K_ENUM : K_STRUCT, .of = d, .name = d->name};
    return t;
}

// The code asks a smart link, or switches it
static void use_smart(lowering *l)
{
    use(l, l->smart);
    use_links(l);
    struct_named(l, "FNavigationLink");
    struct_named(l, "ENavLinkDirection");
    if (!l->plains) l->grew = l->plains = true; // One that's a proxy's is on that
}

static void asks_smart(lowering *l, const field *f)
{
    if (!holds_smart(f->type)) return;
    use_smart(l);
    l->grew |= !f->asked;
    ((field *)(uintptr_t)f)->asked = true;
}

// What each is asked and told, `takes` a letter a value: b a bool, a an area's class, v an FVector, d a direction, g the agents it's for
static const struct smart_call {
    const char *name, *proxy; // ...and what a Nav Link Proxy calls the same, NULL for none
    const char *takes, *purr;
    char gives; // As `takes`, and 0 for nothing
} smart_calls[] = {
    {"SetEnabled", "SetSmartLinkEnabled", "b", "UnrealSwitchLink", 0},
    {"IsEnabled", "IsSmartLinkEnabled", "", "UnrealSmartOf($).Enabled", 'b'},
    {"HasMovingAgents", "HasMovingAgents", "", "UnrealLinkMoves($)", 'b'},
    {"SetLinkData", NULL, "vvd", "UnrealPutLink", 0},
    {"GetStartPoint", NULL, "", "UnrealLinkEnd($, false)", 'v'},
    {"GetEndPoint", NULL, "", "UnrealLinkEnd($, true)", 'v'},
    {"SetEnabledArea", NULL, "a", "UnrealSetLinkArea", 0},
    {"GetEnabledArea", NULL, "", "UnrealSmartOf($).EnabledArea", 'a'},
    {"SetDisabledArea", NULL, "a", "UnrealSetClosedArea", 0},
    {"GetDisabledArea", NULL, "", "UnrealSmartOf($).DisabledArea", 'a'},
    {"SetSupportedAgents", NULL, "g", "UnrealSetLinkAgents", 0},
};

static const type *smart_type(lowering *l, const char takes)
{
    return takes == 'b' ? &t_bool : takes == 'v' ? &t_vec3 : takes == 'a' ? area_type(l) : struct_named(l, takes == 'd' ? "ENavLinkDirection" : "FNavAgentSelector");
}

// What to write for what only Unreal has of links, NULL for any other name
static const char *links_instead(const str n)
{
    static const char goes_on[] = "one that comes to a link goes on by itself once it's across: leave this line out";
    static const char hears[] = "the Actor that comes to a smart link hears it, in a method of its own: ON(SmartLinkReached) void Jump(const FSmartLinkReached& Link)";
    static const char still[] = "a simple link stays as it was when paths were built. For one that changes, tick Smart Link Is Relevant on the Nav Link Proxy and write Gate->SetSmartLinkEnabled(false), or give an Actor links from code: FMatchNavigation::SetLinks(this, Links)";
    static const char at_once[] = "everyone on the way hears at once that a link was switched: leave this line out";
    static const char blocks[] = "block the ground there with an obstacle of its Actor's: FMatchNavigation::SetObstacle(this, Crate)";
    static const named instead[] = {
        {"ResumePathFollowing", goes_on}, {"FinishUsingCustomLink", goes_on},
        {"SetMoveReachedLink", hears}, {"OnSmartLinkReached", hears}, {"ReceiveSmartLinkReached", hears}, {"NotifySmartLinkReached", hears}, {"OnLinkMoveStarted", hears},
        {"PointLinks", still}, {"SegmentLinks", still}, {"bSmartLinkIsRelevant", still}, {"CopyEndPointsFromSimpleLinkToSmartLink", still},
        {"SetBroadcastData", at_once}, {"SetBroadcastFilter", at_once}, {"SendBroadcastWhenEnabled", at_once}, {"SendBroadcastWhenDisabled", at_once},
        {"AddNavigationObstacle", blocks}, {"ClearNavigationObstacle", blocks},
        {"LaunchCharacter", "write Movement->Launch(Speed, true, true), of the Actor's Purr Character Movement"},
        {"GetCurrentCustomLinkOb", "keep what ON(SmartLinkReached) says in a UPROPERTY: Now = Link.Link;. Path->IsCurrentSegmentNavigationLink() says whether it's on a link"},
        {"SuggestProjectileVelocity", "write UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, Speed, GetActorLocation(), Link.Destination)"},
        {"SuggestProjectileVelocity_MovingTarget", "write UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, Speed, GetActorLocation(), Link.Destination)"},
    };
    for (size_t i = 0; i < sizeof instead / sizeof *instead; i++)
        if (str_eq_c(n, instead[i].cpp)) return instead[i].purr;
    return NULL;
}

// ...and of the struct a link is
static const char *link_field_instead(const str n)
{
    if (str_eq_c(n, "bSnapToCheapestArea")) return "an end joins the ground nearest to it, whatever area that is: leave this line out";
    if (str_eq_c(n, "Description") || str_starts_with_c(n, "bCustomFlag")) return "it's the editor's alone. What the code is to know of a link, keep in a UPROPERTY beside it";
    return NULL;
}

// Whether a line of this machine's that calls `n` of one, or of a Nav Link Proxy, would do nothing
static bool switches_smart(const str n, const bool proxy)
{
    for (size_t i = 0; i < sizeof smart_calls / sizeof *smart_calls; i++) {
        const char *const name = proxy ? smart_calls[i].proxy : smart_calls[i].name;
        if (!smart_calls[i].gives && name && str_eq_c(n, name)) return true;
    }
    return false;
}

static void say_no_smart(lowering *l, const loc at, const str n)
{
    SAY(l, at, "PUE0007: a smart link has no " STR_FMT " in simulated code", STR_ARG(n));
    if (links_instead(n)) {
        NOTE(l, "%s", links_instead(n));
        return;
    }
    suggestion near = suggest_start(n);
    for (size_t i = 0; i < sizeof smart_calls / sizeof *smart_calls; i++) {
        suggest_consider(&near, str_from(smart_calls[i].name));
        if (!smart_calls[i].proxy || !str_eq_c(n, smart_calls[i].proxy)) continue;
        NOTE(l, "that's its Nav Link Proxy's name for it: write %s", smart_calls[i].name);
        return;
    }
    if (suggest_close(&near)) {
        if (l->said) suggest_note(&near);
    } else NOTE(l, "it has SetEnabled and IsEnabled, HasMovingAgents, SetLinkData, GetLinkData, GetStartPoint, GetEndPoint, SetEnabledArea, SetDisabledArea, SetSupportedAgents, GetSupportedAgents and GetOwner");
}

// ...where `n` is the name a proxy or its component has for it. False where it's none of them
static bool switches_link(lowering *l, const expr *call, const str n, const value on, const bool proxy, value *gives)
{
    for (size_t i = 0; i < sizeof smart_calls / sizeof *smart_calls; i++) {
        const struct smart_call *const c = &smart_calls[i];
        const char *const name = proxy ? c->proxy : c->name;
        if (!name || !str_eq_c(n, name)) continue;
        const int count = (int)strlen(c->takes);
        use_smart(l);
        if (!takes(l, call, count, count)) return *gives = lost(l), true;
        if (c->gives) {
            const decl *const walks = cpp_find(&l->prog, str_from("UPurrPathFollowing"));
            const bool nobody = str_eq_c(n, "HasMovingAgents") && !(walks && walks->used);
            *gives = made(nobody ? "false" : asked_of(c->purr, text("%s, %s", world(l, false), on.s), ""), smart_type(l, c->gives));
            return true;
        }
        const char *const e = by_name(l, call->at, on);
        sb out = {0};
        for (int k = 0; k < count; k++) sb_printf(&out, ", %s", arg(l, call, k, smart_type(l, c->takes[k])));
        put(l, call->at, "%s(%s, %s%s);", c->purr, world(l, true), e, out.data);
        *gives = made("", &t_void);
        return true;
    }
    return false;
}

// Its GetLinkData(Start, End, Direction), which fills all three, and GetSupportedAgents(Agents)
static value link_data(lowering *l, const expr *call, const str n, const value on)
{
    static const struct { char is; const char *purr; } ends[] = {{'v', "Left"}, {'v', "Right"}, {'d', "Direction"}}, agents[] = {{'g', "SupportedAgents"}};
    const bool asks_ends = str_eq_c(n, "GetLinkData");
    const int count = asks_ends ? 3 : 1;
    use_smart(l);
    if (!takes(l, call, count, count)) return lost(l);
    const char *const e = by_name(l, call->at, on);
    for (int i = 0; i < count; i++) {
        const expr *const a = call->args.items[i];
        const value to = lower_place(l, a, NULL);
        if (to.type->kind == K_BAD || !can_change(l, a, to)) return lost(l);
        const type *const is = smart_type(l, asks_ends ? ends[i].is : agents[i].is);
        if (!same(to.type, is)) {
            SAY(l, a->at, "PUE0005: " STR_FMT " fills this in, so it's a " STR_FMT " of yours, and this is " STR_FMT, STR_ARG(n), STR_ARG(said_name(is)), STR_ARG(said_name(to.type)));
            return lost(l);
        }
        write_to(l, to);
        put_change(l, call->at, to, "", text(" = UnrealSmartOf(%s, %s).Link.%s", world(l, false), e, asks_ends ? ends[i].purr : agents[i].purr));
    }
    return made("", &t_void);
}

static value link_owner(lowering *l, const expr *call, const value on)
{
    const value owner = made(text("UnrealLinkOwner(%s, %s)", world(l, false), on.s), pointer_to(every_actor(l)));
    if (!call->type || !call->type->of || !call->type->of->simulated) return owner;
    return seen_as(l, by_name(l, call->at, owner), call->type->of, call->at);
}

static value smart_call_of(lowering *l, const expr *call, const str n, const value on)
{
    use_smart(l);
    value v;
    if (switches_link(l, call, n, on, false, &v)) return v;
    if (str_eq_c(n, "GetLinkData") || str_eq_c(n, "GetSupportedAgents")) return link_data(l, call, n, on);
    if (str_eq_c(n, "GetOwner")) return takes(l, call, 0, 0) ? link_owner(l, call, on) : lost(l);
    say_no_smart(l, call->at, n);
    return lost(l);
}

// Gate->SetSmartLinkEnabled(false) and the rest a Nav Link Proxy has. False where `n` is none of it
static bool proxy_call(lowering *l, const expr *call, const str n, const value on, value *gives)
{
    if (!is_proxy(l, on.type)) return false;
    if (switches_link(l, call, n, on, true, gives)) return true;
    if (!str_eq_c(n, "GetSmartLinkComp")) return false;
    use_smart(l);
    if (!takes(l, call, 0, 0)) return *gives = lost(l), true;
    *gives = on; // It's on the same entity
    gives->type = pointer_to(l->smart);
    return true;
}

// Under what's said of a call of one that neither has. False where `t` is no Nav Link Proxy
static bool note_proxy(lowering *l, const type *t, const str n)
{
    if (!is_proxy(l, t)) return false;
    suggestion near = suggest_start(n);
    for (size_t i = 0; i < sizeof smart_calls / sizeof *smart_calls; i++) {
        const struct smart_call *const c = &smart_calls[i];
        if (str_eq_c(n, c->name)) {
            if (c->proxy) NOTE(l, "a Nav Link Proxy calls it %s", c->proxy);
            else NOTE(l, "its smart link has it: Gate->GetSmartLinkComp()->%s", c->name);
            return true;
        }
        if (c->proxy) suggest_consider(&near, str_from(c->proxy));
    }
    if (!suggest_close(&near)) NOTE(l, "a Nav Link Proxy has SetSmartLinkEnabled, IsSmartLinkEnabled, HasMovingAgents and GetSmartLinkComp, and its place");
    else if (l->said) suggest_note(&near);
    return true;
}

// Cast<ANavLinkProxy>(Actor), nullptr where it's none
static value proxy_cast(lowering *l, const loc at, const value v, const type *to)
{
    use_smart(l);
    type *const t = NEW(type);
    *t = (type){.kind = K_OBJECT, .of = every_actor(l), .name = to->name, .plain = true};
    const char *const e = by_name(l, at, v);
    value one = made(text("(%s.Has<PurrPlainActor>(%s) && %s.Has<UNavLinkCustomComponent>(%s) ? %s : default)", world(l, false), e, world(l, false), e, e), t);
    one.asked = true;
    return one;
}

// What of a proxy only Unreal has: what stands still
static bool says_proxy(lowering *l, const loc at, const type *t, const str n)
{
    if (!is_proxy(l, t) || !links_instead(n)) return false;
    SAY(l, at, "PUE0002: simulated code can't use " STR_FMT " of a Nav Link Proxy", STR_ARG(n));
    NOTE(l, "%s", links_instead(n));
    return true;
}

// ---------------------------------------------------------------------------
// The way of a Purr Path Following

// The form of a call of an FPurrWay's where the match has links, and its own where it has none
static const char *way_over(const lowering *l, const method *m)
{
    static const named over[] = {
        {"Heads", "UnrealHeadsOver($s, $0, $1, $2, $3)"}, {"SetsOff", "UnrealSetsOffOver($s, $0, $1)"},
        {"StandsAt", "UnrealWayStands($s)"}, {"Points", "UnrealWayPointsOver($s, $0)"},
    };
    if (l->links && m->owner && str_eq_c(m->owner->name, "FPurrWay"))
        for (size_t i = 0; i < sizeof over / sizeof *over; i++)
            if (str_eq_c(m->name, over[i].cpp)) return over[i].purr;
    return m->purr;
}

// ...and what's said of one it comes to, which is no line at all without them. False for any other call
static bool way_call(lowering *l, const method *m, value *out)
{
    if (!str_eq_c(m->owner->name, "FPurrWay")) return false;
    if (l->links) { // What this machine reads of the way
        static const char *const reads[] = {"FPurrLeg", "FPurrOver"};
        for (size_t i = 0; i < sizeof reads / sizeof *reads; i++) use(l, cpp_find(&l->prog, str_from(reads[i])));
    }
    if (!l->links && str_eq_c(m->name, "IsOnLink")) return *out = made("false", &t_bool), true;
    if (!str_eq_c(m->name, "TellsOfLink")) return false;
    if (!l->links) {
        because(l, "with no link in the match nobody comes to one");
        return *out = made("", &t_void), true;
    }
    decl *const said = cpp_find(&l->prog, str_from("FSmartLinkReached"));
    use(l, said);
    l->grew |= !said->sent_to_entity || !l->plains;
    said->sent_to_entity = l->plains = true;
    return false;
}

// Whether `e` holds only for an FPurrWay that's on a link
static bool only_on_link(lowering *l, const expr *e)
{
    while (e && e->kind == E_PAREN) e = e->a;
    if (!e) return false;
    if (e->kind == E_BINARY && op(e, "&&")) return only_on_link(l, e->a) || only_on_link(l, e->b);
    if (e->kind != E_CALL || e->args.count || e->a->kind != E_MEMBER || !str_eq_c(e->a->name, "IsOnLink")) return false;
    const type *const t = looked_at(l, e->a->a, NULL).type;
    return t->kind == K_STRUCT && str_eq_c(t->of->name, "FPurrWay");
}

// ---------------------------------------------------------------------------
// FMatchNavigation::SetLinks(this, Links), and an arc to jump by

// `navlinks <who> <where>`: so that the editor says where there's no ground to join
static void tell_links(lowering *l, const loc at)
{
    use_links(l);
    l->sets_links = true;
    struct_named(l, "FNavigationLink");
    struct_named(l, "ENavLinkDirection");
    char *const line = text("navlinks\t%s\t%s:%d\n", who_asks(l), diag_source(at.file)->path, at.line);
    if (l->said && (!l->asks.data || !strstr(l->asks.data, line))) sb_put(&l->asks, line);
}

// `navhears <who> <where>`: ...and where nothing has a smart link to come to
static void link_heard(lowering *l, const decl *event, const decl *who, const loc at)
{
    if (l->said && str_eq_c(event->name, "FSmartLinkReached")) sb_printf(&l->asks, "navhears\t" STR_FMT "\t%s:%d\n", STR_ARG(who->name), diag_source(at.file)->path, at.line);
}

static value own_method(lowering *l, const expr *call, decl *d, str n, const value *on); // geometry.inc

// UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, Speed, From, To, 0, 0.5f)
static value arc_call(lowering *l, const expr *call)
{
    if (!takes(l, call, 4, 6)) {
        NOTE(l, "write UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, Speed, GetActorLocation(), Link.Destination)");
        return lost(l);
    }
    expr *const its = NEW(expr), *const gravity = NEW(expr), *const of = NEW(expr), *const zero = NEW(expr), *const middle = NEW(expr);
    *of = (expr){.kind = E_SCOPE, .at = call->at, .scope = str_from("Match"), .name = str_from("GravityZ")};
    *gravity = (expr){.kind = E_CALL, .at = call->at, .a = of};
    *zero = (expr){.kind = E_NUMBER, .at = call->at, .name = str_from("0")};
    *middle = (expr){.kind = E_NUMBER, .at = call->at, .name = str_from("0.5f")};
    *its = (expr){.kind = E_CALL, .at = call->at, .a = call->a};
    for (int i = 1; i < 4; i++) vec_push(its->args, call->args.items[i]);
    vec_push(its->args, gravity);
    vec_push(its->args, call->args.count > 4 ? call->args.items[4] : zero);
    vec_push(its->args, call->args.count > 5 ? call->args.items[5] : middle);
    return own_method(l, its, cpp_find(&l->prog, str_from("FPurrArc")), str_from("SuggestProjectileVelocity_CustomArc"), NULL);
}

// ---------------------------------------------------------------------------
// The Purr of it

static void put_links(lowering *l)
{
    // `$` first: only where the code gives links, or switches one, and `*` where it does the latter
    static const char *const made_of[] = {
        "$// One of Unreal's as the match has it: for each of the project's agents it's for, or one for all. `area` is what it's crossed as, below 0",
        "$// one that nobody crosses. Its ends are in the match's centimeters, with z up",
        "$void UnrealAddLink(mut List<Navigation.LinkInfo> all, FNavigationLink its, int area, bool smart)",
        "${",
        "$    bool back = its.Direction == ENavLinkDirection.RightToLeft;",
        "$    mut var link = Navigation.LinkInfo { enabled = area >= 0, bothWays = its.Direction == ENavLinkDirection.BothWays, smart = smart };",
        "$    link.start = (back ? its.Right : its.Left).xzy / 100;",
        "$    link.end = (back ? its.Left : its.Right).xzy / 100;",
        "$    link.startFalls = smart ? 0 : Math.Max(its.LeftProjectHeight, 0) / 100;", // As Unreal has a smart one's stay where they are
        "$    link.endFalls = smart ? 0 : Math.Max(its.MaxFallDownLength, 0) / 100;",
        "$    link.reach = Math.Max(its.SnapRadius, 1) / 100;",
        "$    link.rise = its.bUseSnapHeight ? Math.Max(its.SnapHeight, 1) / 100 : -1;",
        "$    link.area = Math.Max(area - 1, 0);",
        "$    link.mask = 1 << link.area;",
        "$    var agents = UnrealNavAgents();",
        "$    int here = UnrealNavAgentsHere();", // Those of them that have ground: one for others alone says that it has none
        "$    if ((its.SupportedAgents & here) == here)",
        "$    {",
        "$        all.Add(link);",
        "$        return;",
        "$    }",
        "$    int takes = (its.SupportedAgents & here) != 0 ? its.SupportedAgents & here : its.SupportedAgents;",
        "$    link.everyAgent = false;",
        "$    for (var i = 0; i < agents.count; i++)",
        "$    {",
        "$        link.agent = agents[i];",
        "$        if ((takes & (1 << i)) != 0) all.Add(link);",
        "$    }",
        "$}",
        "$",
        "*// What a smart link is switched by: its ends, and what it's crossed as while it's open and while it isn't. It's on the entity of its",
        "*// Nav Link Proxy, or on one of its own that is its Actor's child. One that isn't Relevant is nobody's way",
        "*component UNavLinkCustomComponent { long Which; bool Relevant = true; bool Enabled = true; int EnabledArea; int DisabledArea = -1; FNavigationLink Link; }",
        "*",
        "*UNavLinkCustomComponent UnrealSmartOf(World world, Entity e)",
        "*{",
        "*    return world.Get<UNavLinkCustomComponent>(Expected(e, \"A smart link was asked for by a pointer to none of the match's. Check that the UPROPERTY it's from holds a Nav Link Proxy of the level, or one of the Actor's own.\"));",
        "*}",
        "*",
        "*void UnrealPutSmart(mut World world, Entity e, UNavLinkCustomComponent to)",
        "*{",
        "*    world.Edit<UNavLinkCustomComponent>(e, its)",
        "*    {",
        "*        its.Enabled = to.Enabled;",
        "*        its.EnabledArea = to.EnabledArea;",
        "*        its.DisabledArea = to.DisabledArea;",
        "*        its.Link = to.Link;",
        "*    }",
        "*    if (!to.Relevant) return;",
        "*    mut List<Navigation.LinkInfo> all = [];",
        "*    UnrealAddLink(all, to.Link, to.Enabled ? to.EnabledArea : to.DisabledArea, true);",
        "*    Navigation.SetLinks(e, all, true);",
        "*}",
        "*",
        "*void UnrealSwitchLink(mut World world, Entity e, bool on) { mut var its = UnrealSmartOf(world, e); its.Enabled = on; UnrealPutSmart(world, e, its); }",
        "*void UnrealSetLinkArea(mut World world, Entity e, int area) { mut var its = UnrealSmartOf(world, e); its.EnabledArea = area; UnrealPutSmart(world, e, its); }",
        "*void UnrealSetClosedArea(mut World world, Entity e, int area) { mut var its = UnrealSmartOf(world, e); its.DisabledArea = area; UnrealPutSmart(world, e, its); }",
        "*void UnrealSetLinkAgents(mut World world, Entity e, int agents) { mut var its = UnrealSmartOf(world, e); its.Link.SupportedAgents = agents; UnrealPutSmart(world, e, its); }",
        "*void UnrealPutLink(mut World world, Entity e, float3 start, float3 end, ENavLinkDirection way)",
        "*{",
        "*    mut var its = UnrealSmartOf(world, e);",
        "*    its.Link.Left = start;",
        "*    its.Link.Right = end;",
        "*    its.Link.Direction = way;",
        "*    UnrealPutSmart(world, e, its);",
        "*}",
        "*",
        "*float3 UnrealLinkEnd(World world, Entity e, bool end)",
        "*{",
        "*    var link = UnrealSmartOf(world, e).Link;",
        "*    return Math.Mul(world.LocalToWorld(e), float4(end ? link.Right : link.Left, 1)).xyz;",
        "*}",
        "*",
        "*// Those an Actor has, and the first",
        "*List<Entity> UnrealSmartsOf(World world, Entity on)",
        "*{",
        "*    mut List<Entity> all = [];",
        "*    if (world.Has<UNavLinkCustomComponent>(on)) all.Add(on);",
        "*    for (var e = world.FirstChild(on); e != default; e = world.NextSibling(e))",
        "*        if (world.Has<UNavLinkCustomComponent>(e) && !world.Has<ASimulatedActor>(e)) all.Add(e);", // Not a Nav Link Proxy that's attached to it
        "*    return all;",
        "*}",
        "*",
        "*Entity UnrealFirstSmart(World world, Entity on)",
        "*{",
        "*    var all = UnrealSmartsOf(world, on);",
        "*    return all.count > 0 ? all[0] : default;",
        "*}",
        "*",
    };
    static const char *const sets[] = {
        "// Those that code gives an Actor, in place of what it gave it before",
        "void UnrealSetLinks(Entity on, List<FNavigationLink> links)",
        "{",
        "    mut List<Navigation.LinkInfo> all = [];",
        "    foreach (var one in links) UnrealAddLink(all, one, one.AreaClass, false);",
        "    Navigation.SetLinks(on, all, true);",
        "}",
        "",
    };
    static const char *const owner[] = {
        "// Whose a link is: a Nav Link Proxy's is on that itself, and a component's on a child of its Actor's",
        "Entity UnrealLinkOwner(World world, Entity e) { return e == default || world.Has<ASimulatedActor>(e) ? e : world.Parent(e); }",
        "",
    };
    static const char *const tells[] = {
        "// Tells an Actor of a smart link it came to. Its place is to go to where it comes down, which is `up` over that ground",
        "void UnrealTellsOfLink(mut Navigation.Walker way, Entity on, float up) given (World purrWorld)",
        "{",
        "    if (!Navigation.LinkCame(way, out var by) || !by.smart) return;",
        "    Entity proxy = purrWorld.Has<PurrPlainActor>(by.link) ? by.link : default;",
        "    on.Send(FSmartLinkReached { Link = proxy, Actor = UnrealLinkOwner(purrWorld, by.link), Destination = by.to.xzy * 100 + float3(0, 0, up) });",
        "}",
        "",
    };
    static const char *const moves[] = {
        "bool UnrealLinkMoves(World world, Entity on) given (query (UPurrPathFollowing walker) purrWalkers)",
        "{",
        "    _ = UnrealSmartOf(world, on);",
        "    foreach (var row in purrWalkers)",
        "        if (row.walker.Status != EMoveStatus.Idle && Navigation.OnLink(row.walker.Way) && Navigation.LinkOf(row.walker.Way).link == on) return true;",
        "    return false;",
        "}",
        "",
    };
    if (!l->links) return;
    const bool switches = l->smart->used;
    for (size_t i = 0; i < sizeof made_of / sizeof *made_of; i++) {
        const char *const line = made_of[i];
        if (*line == '*' ? switches : switches || l->sets_links) put(l, (loc){0}, "%s", line + 1);
    }
    if (l->sets_links) PUT_LINES(l, sets);
    const decl *const walks = cpp_find(&l->prog, str_from("UPurrPathFollowing"));
    const bool goes = walks && walks->used;
    if (switches || goes) PUT_LINES(l, owner);
    if (goes) PUT_LINES(l, tells);
    if (switches && goes) PUT_LINES(l, moves);
    if (l->said) sb_printf(&l->held, "links\n%s%s", switches ? "smartlinks\n" : "", switches || l->sets_links ? "navagents\n" : "");
}
