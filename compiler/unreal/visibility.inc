// Who sees what: FAudience, FVisibilityGroup and Visibility::, over Purr's own Visibility
// component. An Actor's own audience is a group made for it alone, which goes with it.
// Included by lower.c, above static_call.

enum { SEES_GROUP = 1, SEES_OWN = 2, HIDES_AUDIENCE = 1, HIDES_GROUP = 2, HIDES_RESET = 4 };

static const type t_audience = {.kind = K_NATIVE, .name = {"FAudience", 9}}, t_group = {.kind = K_NATIVE, .name = {"FVisibilityGroup", 16}};

// FAudience::Only(OwnerId)
static value audience_make(lowering *l, const expr *call, const str n)
{
    if (str_eq_c(n, "All") || str_eq_c(n, "None"))
        return takes(l, call, 0, 0) ? (value){.s = str_eq_c(n, "All") ? "Audience.All" : "Audience.None", .type = &t_audience, .simple = true} : lost(l);
    if (str_eq_c(n, "Only")) return takes(l, call, 1, 1) ? made(text("Audience.Only(%s)", arg(l, call, 0, &t_player)), &t_audience) : lost(l);
    if (str_eq_c(n, "From")) {
        static const type players = {.kind = K_LIST, .item = &t_player, .name = {"TArray<FPlayerID>", 17}};
        return takes(l, call, 1, 1) ? made(text("Audience.From(%s)", arg(l, call, 0, &players)), &t_audience) : lost(l);
    }
    SAY(l, call->at, "PUE0007: FAudience has no " STR_FMT, STR_ARG(n));
    NOTE(l, "it has All(), None(), Only(Player) and From(Players), and of one you made Add(Player), Remove(Player) and Contains(Player)");
    return lost(l);
}

// Seen.Add(Player)
static value audience_call(lowering *l, const expr *call, const value v, const str n)
{
    if (str_eq_c(n, "Contains")) return takes(l, call, 1, 1) ? made(text("%s.Contains(%s)", wrap(v), arg(l, call, 0, &t_player)), &t_bool) : lost(l);
    if (str_eq_c(n, "Add") || str_eq_c(n, "Remove")) {
        if (!takes(l, call, 1, 1) || !can_change(l, call->a->a, v)) return lost(l);
        put_change(l, call->at, v, "", text("." STR_FMT "(%s)", STR_ARG(n), arg(l, call, 0, &t_player)));
        return made("", &t_void);
    }
    SAY(l, call->at, "PUE0007: an FAudience has no " STR_FMT, STR_ARG(n));
    NOTE(l, "it has Add(Player), Remove(Player) and Contains(Player)");
    return lost(l);
}

// `e`, a pointer to a `d`, for what's added to it: only Actors of that class can come to have it, so the match keeps no
// table of every other class's with it. A component may be one the match hides, kept beside the row, which says nothing of
// which Actors have it: those with any do
static char *typed(const decl *d, const char *e)
{
    return d->component ? text("Entity<USimulatedComponent>(%s)", e) : text("Entity<" STR_FMT ">(%s)", STR_ARG(d->name), e);
}

// The Actor whose visibility is set, by a pointer to it or to a component of it, and its class: NULL after an error
static const char *seen_one(lowering *l, const expr *call, const char *usage, decl **of)
{
    const expr *i = call->args.items[0];
    const value v = i->kind == E_THIS ? made((char *)(uintptr_t)me(l), pointer_to(l->m->owner)) : lower_expr(l, i);
    *of = v.type->of;
    if (v.type->kind == K_OBJECT) return v.own ? me(l) : v.s;
    if (v.type->kind != K_BAD) SAY(l, i->at, "PUE0015: the Actor goes first: %s", usage);
    return NULL;
}

// What `call`'s second argument says of who sees: an audience or a group, else an error
static bool seen_by(lowering *l, const expr *call, value *by)
{
    *by = lower_expr(l, call->args.items[1]);
    if (same(by->type, &t_audience) || same(by->type, &t_group)) return true;
    if (by->type->kind != K_BAD) {
        SAY(l, call->args.items[1]->at, "PUE0015: this is " STR_FMT ", and who sees it goes here: an FAudience or an FVisibilityGroup", STR_ARG(said_name(by->type)));
        NOTE(l, "one player is FAudience::Only(%s)", by->type->kind == K_PLAYER ? "Player" : "OwnerId");
    }
    return false;
}

// A match that hides anything: `what` of the code's does
static void hides_state(lowering *l, const loc at, const char *what)
{
    l->hides = true;
    if (l->host_migration)
        SAY(l, at, "PUE0015: no player's machine has the whole match where one hides state, so none can take over from the host. "
                   "Turn off Host Migration in Project Settings > Plugins > PurrNet Cheetah, or take %s out", what);
}

// An Actor `who`, of the class `of`, is for `by` to see: a group, or an audience of its `own`
static void put_seen(lowering *l, const loc at, decl *of, const char *who, const char *by, const bool own)
{
    use(l, of);
    of->shown |= own ? SEES_GROUP | SEES_OWN : SEES_GROUP;
    put(l, at, "UnrealSee_" STR_FMT "(%s, %s, %s);", STR_ARG(of->name), world(l, true), who, by);
}

// Visibility::Set(this, FAudience::Only(OwnerId)), Set<UHand>(this, ...), Set(Group, ...), Reset<UHand>(this), CreateGroup, DestroyGroup
static value visibility_call(lowering *l, const expr *call, const str n)
{
    const bool set = str_eq_c(n, "Set"), reset = str_eq_c(n, "Reset"), makes = str_eq_c(n, "CreateGroup");
    hides_state(l, call->at, "Visibility");
    if (makes) return takes(l, call, 1, 1) ? made(text("Visibility.CreateGroup(%s)", arg(l, call, 0, &t_audience)), &t_group) : lost(l);
    if (str_eq_c(n, "DestroyGroup")) {
        if (!takes(l, call, 1, 1)) return lost(l);
        put(l, call->at, "Visibility.DestroyGroup(%s);", arg(l, call, 0, &t_group));
        return made("", &t_void);
    }
    if (!set && !reset) {
        SAY(l, call->at, "PUE0007: Visibility has no " STR_FMT, STR_ARG(n));
        NOTE(l, "it has Set(this, FAudience::Only(OwnerId)), Set<UHand>(this, ...), Reset<UHand>(this), CreateGroup(Audience), Set(Group, Audience) and DestroyGroup(Group)");
        return lost(l);
    }
    const char *usage = reset ? "Reset<UHand>(this)" : call->type ? "Set<UHand>(this, FAudience::Only(OwnerId))" : "Set(this, FAudience::Only(OwnerId))";
    if (!takes(l, call, reset ? 1 : 2, reset ? 1 : 2)) {
        NOTE(l, "write Visibility::%s", usage);
        return lost(l);
    }
    if (reset && !call->type) {
        SAY(l, call->at, "PUE0015: Reset is of one component: Visibility::Reset<UHand>(this)");
        NOTE(l, "everyone sees the whole Actor again by Visibility::Set(this, FAudience::All())");
        return lost(l);
    }
    if (call->type && (!call->type->of || !call->type->of->component)) {
        SAY(l, call->at, "PUE0015: what is hidden of an Actor is a USimulatedComponent of it, and " STR_FMT " isn't one", STR_ARG(call->type->name));
        NOTE(l, "put what is secret in one, on the Actor: Visibility::%s. The whole Actor is Visibility::Set(this, ...)", usage);
        return lost(l);
    }
    value by = {0};
    if (set && !call->type) { // A group's audience
        const value first = call->args.items[0]->kind == E_THIS ? (value){.type = &t_null} : lower_expr(l, call->args.items[0]);
        if (same(first.type, &t_group)) {
            put(l, call->at, "Visibility.Set(%s, %s);", first.s, arg(l, call, 1, &t_audience));
            return made("", &t_void);
        }
    }
    decl *of;
    const char *who = seen_one(l, call, text("Visibility::%s", usage), &of);
    if (!who || (set && !seen_by(l, call, &by))) return lost(l);
    const char *w = world(l, true);
    if (!call->type) {
        put_seen(l, call->at, of, who, by.s, same(by.type, &t_audience));
        return made("", &t_void);
    }
    decl *d = call->type->of;
    use(l, d);
    d->hides |= reset ? HIDES_RESET : same(by.type, &t_audience) ? HIDES_AUDIENCE : HIDES_GROUP;
    if (reset) put(l, call->at, "UnrealReset_" STR_FMT "(%s, %s);", STR_ARG(d->name), w, who);
    else put(l, call->at, "UnrealSeen_" STR_FMT "(%s, %s, %s);", STR_ARG(d->name), w, who, by.s);
    return made("", &t_void);
}

static void put_shown_tap(lowering *l, const char *event)
{
    put(l, (loc){0}, "[Embed] local event(%s heard) PurrEmbed_%s(with ASimulatedActor) { }", event, event);
}

// The classes whose fields a component of `d` has: those above it, as far as every component's, and those under it
static bool hides_with(const decl *d, const decl *other)
{
    return (is_a(d, other) || is_a(other, d)) && other->parent;
}

// An Actor may have no Visibility yet: one is put on it with this rule alone, so that two rules set in one tick are both kept
static void put_visibility(lowering *l)
{
    static const char *const own[] = {
        "// The group of one Actor's own audience. It goes a tick after the Actor, whose Destroyed only those who may see it hear",
        "component UnrealAudience { VisibilityGroup group; }",
        "component UnrealLeaving { VisibilityGroup group; }",
        "event(Destroyed) UnrealLastSeen(UnrealAudience own) { Spawn(UnrealLeaving { group = own.group }, Visibility { group = own.group }); }",
        "system UnrealLeave(with UnrealLeaving) { this.Destroy(); }",
        "event(Destroyed) UnrealLeft(UnrealLeaving own) { Visibility.DestroyGroup(own.group); }",
        "",
    };
    if (l->hides) put_shown_tap(l, "Destroyed"); // Else an Actor of the level that leaves this machine may only be hidden (PurrUnseen.cpp)
    unsigned shown = 0;
    for (int i = 0; i < l->prog.decls.count; i++) shown |= l->prog.decls.items[i]->shown;
    if (shown & SEES_OWN) PUT_LINES(l, own);
    for (int i = 0; i < l->prog.decls.count; i++) {
        const decl *d = l->prog.decls.items[i];
        const char *one = typed(d, "e");
        if (d->shown) {
            put(l, (loc){0}, "void UnrealSee_" STR_FMT "(mut World world, Entity e, VisibilityGroup by)", STR_ARG(d->name));
            put(l, (loc){0}, "{");
            put(l, (loc){0}, "    Expected(e);");
            put(l, (loc){0}, "    if (!world.Has<Visibility>(e)) %s.PatchVisibility(Visibility { group = by });", one);
            put(l, (loc){0}, "    else world.Edit<Visibility>(e, seen) { seen.group = by; }");
            put(l, (loc){0}, "}");
            put(l, (loc){0}, "");
        }
        if (d->shown & SEES_OWN) {
            put(l, (loc){0}, "void UnrealSee_" STR_FMT "(mut World world, Entity e, Audience by)", STR_ARG(d->name));
            put(l, (loc){0}, "{");
            put(l, (loc){0}, "    Expected(e);");
            put(l, (loc){0}, "    if (world.TryGet<UnrealAudience>(e, out mut var own)) Visibility.Set(own.group, by);");
            put(l, (loc){0}, "    else");
            put(l, (loc){0}, "    {");
            put(l, (loc){0}, "        own.group = Visibility.CreateGroup(by);");
            put(l, (loc){0}, "        %s.Add(UnrealAudience { group = own.group });", one);
            put(l, (loc){0}, "    }");
            put(l, (loc){0}, "    UnrealSee_" STR_FMT "(world, e, own.group);", STR_ARG(d->name));
            put(l, (loc){0}, "}");
            put(l, (loc){0}, "");
        }
        for (int k = 0; k < 3; k++) {
            if (!(d->hides & 1U << k)) continue;
            const bool reset = 1 << k == HIDES_RESET;
            put(l, (loc){0}, "void Unreal%s_" STR_FMT "(mut World world, Entity e%s)", reset ? "Reset" : "Seen", STR_ARG(d->name), reset ? "" : 1 << k == HIDES_GROUP ? ", VisibilityGroup by" : ", Audience by");
            put(l, (loc){0}, "{");
            sb edits = {0}, sets = {0}, patches = {0};
            for (int n = 0; n < l->prog.decls.count; n++) {
                decl *part = l->prog.decls.items[n];
                if (!part->component || !part->used || !hides_with(d, part)) continue;
                part->hidden = true;
                sb_printf(&edits, reset ? " seen.Reset<" STR_FMT ">();" : " seen.Set<" STR_FMT ">(by);", STR_ARG(part->name));
                sb_printf(&sets, " seen.Set<" STR_FMT ">(by);", STR_ARG(part->name));
                sb_printf(&patches, " %s.PatchVisibility<" STR_FMT ">(%s);", one, STR_ARG(part->name), reset ? "Visibility" : "seen");
            }
            put(l, (loc){0}, "    Expected(e);");
            put(l, (loc){0}, "    if (world.Has<Visibility>(e))");
            put(l, (loc){0}, "    {");
            put(l, (loc){0}, "        world.Edit<Visibility>(e, seen) {%s }", edits.data);
            put(l, (loc){0}, "        return;");
            put(l, (loc){0}, "    }");
            if (!reset) put(l, (loc){0}, "    mut Visibility seen = default;%s", sets.data);
            put(l, (loc){0}, "   %s", patches.data);
            put(l, (loc){0}, "}");
            put(l, (loc){0}, "");
        }
    }
    if (!l->said) return;
    // What this machine may not be sent, so an Actor it's no longer shown isn't taken for one that's destroyed, and a
    // component of these with nothing of the match's is hidden (PurrUnseen.cpp)
    if (l->hides) sb_put(&l->held, "hides\n");
    for (int i = 0; i < l->prog.decls.count; i++)
        if (l->prog.decls.items[i]->hidden) sb_printf(&l->held, "hides\t" STR_FMT "\n", STR_ARG(l->prog.decls.items[i]->name));
}

// Shown and Hidden, which this machine alone hears: what it's sent of an Actor began, or ended with the Actor still there
static bool heard_as_shown(lowering *l, const decl *d, const method *m)
{
    const bool shown = str_eq_c(m->event, "Shown");
    if (!shown && !str_eq_c(m->event, "Hidden")) return false;
    if (m->verified) {
        SAY(l, m->mark_at, "PUE0015: ON(" STR_FMT ") is of what this machine shows, which is one thing: take Verified off", STR_ARG(m->event));
    }
    if (m->params.count) SAY(l, m->params.items[0].at, "PUE0015: ON(" STR_FMT ") has nothing to say: its method takes nothing", STR_ARG(m->event));
    if (shown ? !l->taps_shown : !l->taps_hidden) put_shown_tap(l, shown ? "Shown" : "Hidden");
    if (shown) l->taps_shown = true;
    else l->taps_hidden = true;
    if (l->said) sb_printf(&l->held, "on\t" STR_FMT "\t" STR_FMT "\t" STR_FMT "\tPredicted\t%s\n", STR_ARG(d->name), STR_ARG(m->name), STR_ARG(m->event), m->with_owner ? "Owned" : "Every");
    return true;
}
