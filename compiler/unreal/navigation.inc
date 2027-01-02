// The NavMeshes baked in the editor, those a level's Nav Mesh Bounds Volumes have made: FMatchNavigation::FindPath(From, To,
// Corners), and FMatchNavigation::For(TEXT("Large")) for another of the project's agents. They are packages/navigation's
// own calls, which purrc hands what they need of the match. Each is told the editor (game.asks), which has the match's
// NavMeshes in the build only where one is (PurrNavBake.cpp), and purr says one that no NavMesh of the match answers.
//
// An Actor's own ground, made in code, is FMatchNavigation::SetGround(this, Nav): the package's too, which is told that this
// Actor's place is Unreal's. The plugin's Purr Path Following (unreal/Purr/Source/Purr/Simulated/PurrPathFollowing.cpp) walks
// both by an FPurrWay, the package's Walker.
//
// An AreaMask has a bit for each area, as the editor numbers them: FMatchNavigation::MaskOf(UNavArea_Road::StaticClass())
// is a constant that it writes with the level, UnrealNavArea_UNavArea_Road. What cuts those NavMeshes is in obstacles.inc, and
// what goes from one part of them to another in links.inc.
// Included by geometry.inc, whose points are turned the same: the package's have y up and are meters.

static const char baked_types[] =
    "USTRUCT(meta = (Purr = \"Navigation.AgentType\")) struct FMatchNavigation { GENERATED_BODY()\n"
    "UFUNCTION(meta = (Purr = \"UnrealBakedPath(default, $0, $1, $2, $3)\")) static EPathStatus FindPath(FVector From, FVector To, TArray<FVector>& Corners, int32 AreaMask = -1);\n"
    "UFUNCTION(meta = (Purr = \"UnrealBakedNearest(default, $0, $1, $2)\")) static bool Nearest(FVector Point, FVector& OnGround, int32 AreaMask = -1);\n"
    "UFUNCTION(meta = (Purr = \"UnrealBakedRaycast(default, $0, $1, $2, $3)\")) static bool Raycast(FVector From, FVector To, FVector& Hit, int32 AreaMask = -1);\n"
    "UFUNCTION(meta = (Purr = \"Navigation.AgentType { name = $0 }\")) static FMatchNavAgent For(FString Agent);\n"
    "UFUNCTION(meta = (Purr = \"$0\")) static int32 MaskOf(int32 Area);\n"
    "UFUNCTION(meta = (Purr = \"Navigation.SetGround($0, $1, true)\")) static void SetGround(ASimulatedActor* Actor, FMatchNavMesh Ground, float Radius = 50);\n"
    "UFUNCTION(meta = (Purr = \"UnrealSetObstacle($0, $1)\")) static void SetObstacle(ASimulatedActor* Actor, FMatchNavObstacle Obstacle);\n"
    "UFUNCTION(meta = (Purr = \"$0.Remove(Navigation.Obstacle)\")) static void RemoveObstacle(ASimulatedActor* Actor);\n"
    "UFUNCTION(meta = (Purr = \"UnrealSetLinks($0, $1)\")) static void SetLinks(ASimulatedActor* Actor, TArray<FNavigationLink> Links); };\n"
    "USTRUCT(meta = (Purr = \"Navigation.AgentType\")) struct FMatchNavAgent { GENERATED_BODY()\n"
    "UPROPERTY(meta = (Purr = \"name\")) FName Name;\n"
    "UFUNCTION(meta = (Purr = \"UnrealBakedPath($s, $0, $1, $2, $3)\")) EPathStatus FindPath(FVector From, FVector To, TArray<FVector>& Corners, int32 AreaMask = -1) const;\n"
    "UFUNCTION(meta = (Purr = \"UnrealBakedNearest($s, $0, $1, $2)\")) bool Nearest(FVector Point, FVector& OnGround, int32 AreaMask = -1) const;\n"
    "UFUNCTION(meta = (Purr = \"UnrealBakedRaycast($s, $0, $1, $2, $3)\")) bool Raycast(FVector From, FVector To, FVector& Hit, int32 AreaMask = -1) const; };\n";

static const char way_types[] =
    "USTRUCT(meta = (Purr = \"Navigation.Route\")) struct FPurrRoute { GENERATED_BODY()\n"
    "UPROPERTY(meta = (Purr = \"status\")) EPathStatus Status; UPROPERTY(meta = (Purr = \"corners\")) TArray<FVector> Corners;\n"
    "UPROPERTY(meta = (Purr = \"ahead\")) TArray<FPurrLeg> Ahead; };\n"
    "USTRUCT(meta = (Purr = \"Navigation.WayLeg\")) struct FPurrLeg { GENERATED_BODY()\n"
    "UPROPERTY(meta = (Purr = \"corners\")) TArray<FVector> Corners; UPROPERTY(meta = (Purr = \"position\")) FVector Position; UPROPERTY(meta = (Purr = \"rotation\")) FQuat Rotation; };\n"
    "USTRUCT(meta = (Purr = \"Navigation.LinkOver\")) struct FPurrOver { GENERATED_BODY() UPROPERTY(meta = (Purr = \"any\")) bool bAny; };\n"
    "USTRUCT(meta = (Purr = \"Navigation.Walker\")) struct FPurrWay { GENERATED_BODY()\n"
    "UPROPERTY(meta = (Purr = \"route\")) FPurrRoute Route; UPROPERTY(meta = (Purr = \"over\")) FPurrOver Over; UPROPERTY(meta = (Purr = \"type\")) FName Type;\n"
    "UPROPERTY(meta = (Purr = \"groundPosition\")) FVector GroundPosition; UPROPERTY(meta = (Purr = \"groundRotation\")) FQuat GroundRotation;\n"
    "UFUNCTION(meta = (Purr = \"Navigation.SetType($s, UnrealAgentFor(Navigation.AgentType { name = $0 }, $1, $2))\")) void WalksFor(FString Agent, float Radius, float Height);\n"
    "UFUNCTION(meta = (Purr = \"Navigation.SetMask($s, $0)\")) void WalksOver(int32 AreaMask);\n"
    "UFUNCTION(meta = (Purr = \"UnrealSends($s, $0)\")) void Sends(FVector To);\n"
    "UFUNCTION(meta = (Purr = \"UnrealSetsOff($s, $0)\")) void SetsOff(bool bAnew, bool bStands);\n"
    "UFUNCTION(meta = (Purr = \"UnrealHeads($s, $0, $1, $2)\")) bool Heads(FVector Feet, float Height, float Near, bool bStands);\n"
    "UFUNCTION(meta = (Purr = \"Navigation.OnLink($s)\")) bool IsOnLink() const;\n"
    "UFUNCTION(meta = (Purr = \"UnrealTellsOfLink($s, $0, $1)\")) void TellsOfLink(AActor* Who, float Up);\n"
    "UFUNCTION(meta = (Purr = \"$s.route.any\")) bool IsFound() const;\n"
    "UFUNCTION(meta = (Purr = \"(Navigation.NextCorner($s).xzy * 100)\")) FVector NextPoint() const;\n"
    "UFUNCTION(meta = (Purr = \"(Navigation.LastCorner($s).xzy * 100)\")) FVector LastPoint() const;\n"
    "UFUNCTION(meta = (Purr = \"($s.destination.xzy * 100)\")) FVector Goal() const;\n"
    "UFUNCTION(meta = (Purr = \"($s.at.xzy * 100)\")) FVector StandsAt() const;\n"
    "UFUNCTION(meta = (Purr = \"(Navigation.Beyond($s) * 100)\")) float LeftPastNext() const;\n"
    "UFUNCTION(meta = (Purr = \"UnrealWayPoints($s, $0)\")) TArray<FVector> Points(bool bGoes) const; };\n";

static bool loose(const method *m);

// Who asks: a class of the match's, or `*` for a function any may call: one of no class's, or a static one
static const char *who_asks(const lowering *l)
{
    return loose(l->m) || l->m->is_static ? "*" : str_to_cstr(l->m->owner->name);
}

// `spawns <who> <class>`: code of who's puts one of the class in the match, or picks it for another to. By it the editor knows
// who a level can come to have, and holds no other to its NavMeshes: the code is all the project's
static void tell_spawns(lowering *l, const decl *d)
{
    if (!l->said || !l->navigates) return;
    char *const line = text("spawns\t%s\t" STR_FMT "\n", l->m ? who_asks(l) : l->in ? str_to_cstr(l->in->name) : "*", STR_ARG(d->name));
    if (!l->asks.data || !strstr(l->asks.data, line)) sb_put(&l->asks, line);
}

// The text `e` is as it's written, NULL where only the running game knows it: TEXT("Large"), FName(TEXT("Large")), NAME_None
static const str *name_written(const expr *e)
{
    static const str none = {"", 0};
    for (;;) {
        if (e->kind == E_PAREN) e = e->a;
        else if ((e->kind == E_MAKE && e->type && str_eq_c(e->type->name, "FName") && e->args.count == 1) || (e->kind == E_CALL && e->a->kind == E_NAME && str_eq_c(e->a->name, "FName") && e->args.count == 1))
            e = e->args.items[0];
        else break;
    }
    if (e->kind == E_NAME && str_eq_c(e->name, "NAME_None")) return &none;
    if (e->kind != E_STRING) return NULL;
    char *const small = str_to_cstr(e->name);
    for (char *c = small; *c; c++) *c = (char)tolower((unsigned char)*c);
    return strcmp(small, "none") == 0 ? &none : &e->name;
}

// What the editor holds to the match's NavMeshes, a line each: `navigation <class> <first, agent or any> <its name> <the call>
// <where>`, where nobody in the match makes ground of its own, `navground <class>`. The editor leaves out what a class asks that none of a match's levels has or spawns
static void tell_navigation(lowering *l, const char *which, const str agent, const char *said, const loc at)
{
    if (!l->said) return;
    const char *const who = who_asks(l);
    char *const line = text("navigation\t%s\t%s\t" STR_FMT "\t%s\t%s:%d\n", who, which, STR_ARG(agent), said, diag_source(at.file)->path, at.line);
    if (!l->asks.data || !strstr(l->asks.data, line)) sb_put(&l->asks, line); // A method written for each of its classes asks once
    const char *const kept = strstr(said, ")."); // For(TEXT("Large")).FindPath: told of its For alone as that was read
    char *const alone = kept ? text("navigation\t%s\t%s\t" STR_FMT "\t%.*s\t%s:%d\n", who, which, STR_ARG(agent), (int)(kept + 1 - said), said, diag_source(at.file)->path, at.line) : NULL;
    char *const had = alone ? strstr(l->asks.data, alone) : NULL;
    if (!had) return;
    memmove(had, had + strlen(alone), strlen(had + strlen(alone)) + 1);
    l->asks.len -= strlen(alone);
}

// `made`: the FMatchNavigation::For(...) it's called on, NULL for one that was kept
static void tell_agent(lowering *l, const expr *made, const char *called, const loc at)
{
    const str *const name = made && made->args.count == 1 ? name_written(made->args.items[0]) : NULL;
    if (!name) tell_navigation(l, "any", (str){0}, text("FMatchNavigation::For(...)%s", called), at);
    else if (!name->len) tell_navigation(l, "first", (str){0}, text("FMatchNavigation::For(NAME_None)%s", called), at);
    else tell_navigation(l, "agent", *name, text("FMatchNavigation::For(TEXT(\"" STR_FMT "\"))%s", STR_ARG(*name), called), at);
}

static bool makes_agent(const expr *e)
{
    return e->kind == E_CALL && e->a->kind == E_SCOPE && str_eq_c(e->a->scope, "FMatchNavigation") && str_eq_c(e->a->name, "For");
}

// FMatchNavigation::MaskOf(UNavArea_Road::StaticClass()): its bit, by the class's name
static value area_mask(lowering *l, const expr *call)
{
    if (!takes(l, call, 1, 1)) return lost(l);
    const expr *e = call->args.items[0];
    while (e->kind == E_PAREN) e = e->a;
    if (e->kind != E_CALL || e->a->kind != E_SCOPE || !str_eq_c(e->a->name, "StaticClass") || e->args.count) {
        const type *const given = looked_at(l, e, NULL).type;
        if (is_area(given)) { // One a UPROPERTY says
            l->masks_area = true;
            return made(text("UnrealNavMask(%s)", lower_expr(l, e).s), &t_int);
        }
        if (given->kind == K_BAD) return lower_expr(l, e);
        SAY(l, e->at, "PUE0005: MaskOf takes an area's class");
        NOTE(l, "write FMatchNavigation::MaskOf(UNavArea_Obstacle::StaticClass()), or name one that Details sets: UPROPERTY(EditAnywhere) TSubclassOf<UNavArea> Area;");
        return lost(l);
    }
    if (l->said) {
        char *const line = text("navarea\t%s\t" STR_FMT "\t%s:%d\n", who_asks(l), STR_ARG(e->a->scope), diag_source(e->at.file)->path, e->at.line);
        if (!l->asks.data || !strstr(l->asks.data, line)) sb_put(&l->asks, line);
    }
    return (value){.s = text("UnrealNavArea_" STR_FMT, STR_ARG(e->a->scope)), .type = &t_int, .simple = true};
}

// What own_call does besides for a call of FMatchNavigation's, or of an FMatchNavAgent's: `out` where that is all of it
static bool navigates(lowering *l, const expr *call, const method *m, value *out)
{
    const bool agent = str_eq_c(m->owner->name, "FMatchNavAgent");
    l->navigates |= agent || str_eq_c(m->owner->name, "FMatchNavigation") || str_eq_c(m->owner->name, "FPurrWay");
    // Whether it stands is what the way asks for the links there are (way_over)
    if (!l->links && str_eq_c(m->owner->name, "FPurrWay") && (str_eq_c(m->name, "SetsOff") || str_eq_c(m->name, "Heads")) && call->args.count == m->params.count)
        came(l, call->args.items[call->args.count - 1]);
    if (way_call(l, m, out)) return true;
    if (str_eq_c(m->name, "SetsOff") && !l->obstacles && !l->links) {
        because(l, "with no obstacle in the match the way it had there is as good as another");
        *out = made("", &t_void);
        return true;
    }
    if (!agent && !str_eq_c(m->owner->name, "FMatchNavigation")) return false;
    if (str_eq_c(m->name, "SetGround")) {
        char *const line = text("navground\t%s\n", who_asks(l));
        if (l->said && (!l->asks.data || !strstr(l->asks.data, line))) sb_put(&l->asks, line);
    }
    const bool sets = str_eq_c(m->name, "SetGround") || str_eq_c(m->name, "SetObstacle") || str_eq_c(m->name, "RemoveObstacle") || str_eq_c(m->name, "SetLinks");
    if (sets) acts(l, "changes the match");
    if (!agent && obstacle_call(l, call, m, out)) return true;
    if (str_eq_c(m->name, "SetLinks")) tell_links(l, call->at);
    if (sets) return false;
    if (str_eq_c(m->name, "MaskOf")) {
        *out = area_mask(l, call);
        return true;
    }
    if (str_eq_c(m->name, "For")) {
        if (!takes(l, call, 1, 1)) {
            *out = lost(l);
            return true;
        }
        const value name = {.s = lower_as(l, call->args.items[0], &t_name).s};
        use(l, m->returns->of);
        tell_agent(l, call, "", call->at);
        *out = made(text("Navigation.AgentType { name = %s }", name.s), m->returns);
        return true;
    }
    const char *const called = text("%s" STR_FMT, agent ? "." : "FMatchNavigation::", STR_ARG(m->name));
    if (!agent) tell_navigation(l, "first", (str){0}, called, call->at);
    else {
        const expr *on = call->a->a;
        while (on->kind == E_PAREN) on = on->a;
        if (makes_agent(on)) tell_agent(l, on, called, call->at);
        else tell_navigation(l, "any", (str){0}, text("FMatchNavAgent::" STR_FMT, STR_ARG(m->name)), call->at);
    }
    return false;
}
