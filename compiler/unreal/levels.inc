// Opening and streaming levels, and reading which the match is in. Included by lower.c, above
// static_call. What they become is written by put_levels and put_streams.

// The level a call names, as the text the build reads: FName(TEXT("Level2")), FName("Level2"), (TEXT("Level2"))
static const expr *level_named(const expr *e)
{
    for (;;) {
        if (e->kind == E_PAREN || e->kind == E_CAST) e = e->a;
        else if ((e->kind == E_MAKE || e->kind == E_CALL) && e->args.count == 1 && (e->kind == E_MAKE || e->a->kind == E_NAME)) e = e->args.items[0];
        else return e;
    }
}

// Whether `whole` ends with the level `end` names, as an FName is read: "Rooms" is "/Game/Maps/rooms"
static bool level_ends(const char *whole, const char *end)
{
    const size_t n = strlen(whole), m = strlen(end);
    if (m > n || (m < n && *end != '/' && whole[n - m - 1] != '/')) return false;
    for (size_t i = 0; i < m; i++)
        if (tolower((unsigned char)whole[n - m + i]) != tolower((unsigned char)end[i])) return false;
    return true;
}

// Its number among those of its kind, from 1: one a level, by its short name here and its path there too. The path is
// what the editor finds it by, once one is written
static int level_number(level_names *all, const str said)
{
    const char *name = text(STR_FMT, STR_ARG(said));
    for (int i = 0; i < all->count; i++) {
        if (level_ends(all->items[i], name)) return i + 1;
        if (level_ends(name, all->items[i])) return all->items[i] = name, i + 1;
    }
    vec_push(*all, name);
    return all->count;
}

static bool of_statics(const expr *e, const char *n)
{
    return e && e->kind == E_CALL && e->a->kind == E_SCOPE && str_eq_c(e->a->scope, "UGameplayStatics") && str_eq_c(e->a->name, n);
}

// Whether `e` calls what the game wrote, or changes something
static bool does_own(const lowering *l, const expr *e)
{
    if (!e) return false;
    int there;
    if (is_effect(e) && (e->kind != E_CALL || of_the_game(l, e->a->name) || lambda_of(l, e->a, &there))) return true;
    for (int i = 0; i < e->args.count; i++)
        if (does_own(l, e->args.items[i])) return true;
    return does_own(l, e->a) || does_own(l, e->b) || does_own(l, e->c);
}

// `e` says which World, or whose timers: this, GetWorld(), Door->GetWorldTimerManager(). The match has one, so nothing is written
// of it but what the game's own calls in it do: Pick()->GetWorld()
static void in_world(lowering *l, const expr *e)
{
    if (e->kind == E_CALL && e->args.count == 0 && !of_the_game(l, e->a->name) && (str_eq_c(e->a->name, "GetWorld") || str_eq_c(e->a->name, "GetTimerManager") || str_eq_c(e->a->name, "GetWorldTimerManager"))) {
        came(l, e);
        if (e->a->kind == E_MEMBER) in_world(l, e->a->a);
    } else if (does_own(l, e)) {
        const value v = lower_expr(l, e);
        if (v.type->kind != K_BAD) put(l, e->at, "_ = %s;", v.s);
    } else {
        if (is_effect(e)) came(l, e);
        if (e->a) in_world(l, e->a);
        for (int i = 0; i < e->args.count; i++) in_world(l, e->args.items[i]);
    }
}

// UGameplayStatics::OpenLevel(this, TEXT("Level2")): the match's, at the end of the tick, on every machine, as Unity's
// SceneManager.LoadScene is. The level is a name the build reads, or the one it's in again
static value open_level(lowering *l, const expr *call)
{
    if (!takes(l, call, 2, 4)) return lost(l);
    const expr *e = level_named(call->args.items[1]);
    const bool again = e->kind == E_UNARY && str_eq_c(e->name, "*") && of_statics(e->a, "GetCurrentLevelName"); // FName(*...(this))
    if (!again && (e->kind != E_STRING || !e->name.len)) {
        SAY(l, call->at, "PUE0002: OpenLevel takes the level's name as text the build reads: UGameplayStatics::OpenLevel(this, TEXT(\"Level2\"))");
        NOTE(l, "the build makes each level it names a part of the match; for the level the match is in, again, write FName(*UGameplayStatics::GetCurrentLevelName(this))");
        return lost(l);
    }
    if (!l->levels_open) l->levels_open = l->grew = true;
    in_world(l, call->args.items[0]);
    acts(l, "opens a level");
    if (again) put(l, call->at, "SceneLoads.Again();");
    else put(l, call->at, "SceneLoads.To(%d); // " STR_FMT, level_number(&l->levels, e->name), STR_ARG(e->name));
    return made("", &t_void);
}

// UGameplayStatics::LoadStreamLevel(this, TEXT("Rooms"), true, false, FLatentActionInfo()) and UnloadStreamLevel: the
// level loaded beside the one the match is in, or let go, at the end of the tick and on every machine, as Unity's additive
// LoadScene and UnloadSceneAsync are. Each level so named is a stream scene of the match
static value stream_level(lowering *l, const expr *call, const bool load)
{
    if (!takes(l, call, 2, load ? 5 : 4)) return lost(l);
    const expr *e = level_named(call->args.items[1]);
    if (e->kind != E_STRING || !e->name.len) {
        SAY(l, call->at, "PUE0002: %s takes the level's name as text the build reads: UGameplayStatics::%s(this, TEXT(\"Rooms\"), ...)",
            load ? "LoadStreamLevel" : "UnloadStreamLevel", load ? "LoadStreamLevel" : "UnloadStreamLevel");
        NOTE(l, "the build makes each level it names a part of the match");
        return lost(l);
    }
    in_world(l, call->args.items[0]);
    acts(l, load ? "loads a level" : "unloads a level");
    put(l, call->at, "Unreal.Streams.%s(%d); // " STR_FMT, load ? "Load" : "Unload", level_number(&l->streams, e->name), STR_ARG(e->name));
    return made("", &t_void);
}

// UGameplayStatics::GetCurrentLevelName(this): the match's, the same on every machine. A name with no path, as Unreal's
static value level_name(lowering *l, const expr *call)
{
    if (!takes(l, call, 1, 2)) return lost(l);
    in_world(l, call->args.items[0]);
    if (!l->levels_open) return (value){.s = text("\"%s\"", l->level), .type = &t_string, .simple = true, .is_constant = true};
    l->names_level = true;
    reach(l, N_SCENES);
    return made("UnrealLevelName(purrScenes.current)", &t_string);
}

// UGameplayStatics::GetStreamingLevel(this, TEXT("Rooms"))->IsLevelLoaded(). False: `call` asks nothing of a streamed level
static bool streaming_call(lowering *l, const expr *call, value *v)
{
    const expr *of = call->a->kind == E_MEMBER ? call->a->a : NULL;
    while (of && of->kind == E_PAREN) of = of->a;
    if (!of_statics(of, "GetStreamingLevel")) return false;
    if (!takes(l, of, 2, 2)) return *v = lost(l), true;
    const expr *e = level_named(of->args.items[1]);
    if (!str_eq_c(call->a->name, "IsLevelLoaded")) {
        SAY(l, call->at, "PUE0002: simulated code asks one thing of a streamed level, whether the match has it: UGameplayStatics::GetStreamingLevel(this, TEXT(\"Rooms\"))->IsLevelLoaded()");
        NOTE(l, "LoadStreamLevel and UnloadStreamLevel load it and let it go. When this machine shows it is this machine's own: read that in Tick");
        return *v = lost(l), true;
    }
    if (!takes(l, call, 0, 0)) return *v = lost(l), true;
    if (e->kind != E_STRING || !e->name.len) {
        SAY(l, of->at, "PUE0002: GetStreamingLevel takes the level's name as text the build reads: UGameplayStatics::GetStreamingLevel(this, TEXT(\"Rooms\"))");
        return *v = lost(l), true;
    }
    reach(l, N_SCENES);
    in_world(l, of->args.items[0]);
    *v = made(text("Unreal.Streams.Loaded(purrScenes, %d)", level_number(&l->streams, e->name)), &t_bool);
    return true;
}

// Match::TimeSinceLevelLoad(): the match's time since it last opened a level, or since it began
static value level_time(lowering *l, const expr *call)
{
    value now;
    if (!clock_call(l, call, str_from("Time"), &now) || now.type->kind == K_BAD || !l->levels_open) return now;
    reach(l, N_SCENES);
    return made(text("(%s - purrScenes.loadedAt)", now.s), &t_float);
}
