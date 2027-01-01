// An Actor's Physics Constraints in simulated code, by Unreal's own names. Each is an entity of
// its own under its Actor's, with its settings as Unreal has them (UPhysicsConstraintComponent in the match). What code
// changes of them is on the joint it holds by before the next step (UnrealConstraints): any of Box3D's, as they ask for.
//
// The match has them once its code names one, or a class that code spawns holds itself by one (unreal_game.constraints):
// those a level alone has are joints that the editor works out (PurrJoints.cpp), with nothing of this to run.

static bool holds_constraint(const type *t)
{
    if (t->kind == K_MAP && holds_constraint(t->key)) return true;
    if (t->kind == K_LIST || t->kind == K_MAP || t->kind == K_SET) return holds_constraint(t->item);
    return t->kind == K_OBJECT && t->of && t->of->constraint;
}

// The match has the project's constraints from here on
static void use_constraints(lowering *l)
{
    use(l, l->constraint);
    l->physics = l->uses_rotation = true;
}

// `takes`: a letter for each value, b of a bool, f of a float, v of an FVector, r of an FRotator, l of a linear motion, a of
// an angular one, m of an EAngularDriveMode
static const struct constraint_write {
    const char *name, *takes, *change;
} constraint_writes[] = {
    {"SetLinearPositionDrive", "bbb", "purrOther.AlongX.Position = %s; purrOther.AlongY.Position = %s; purrOther.AlongZ.Position = %s;"},
    {"SetLinearVelocityDrive", "bbb", "purrOther.AlongX.Velocity = %s; purrOther.AlongY.Velocity = %s; purrOther.AlongZ.Velocity = %s;"},
    {"SetLinearPositionTarget", "v", "purrOther.PositionTarget = %s;"},
    {"SetLinearVelocityTarget", "v", "purrOther.VelocityTarget = %s;"},
    {"SetLinearDriveParams", "fff", "UnrealPullAlong(purrOther, %s, %s, %s);"},
    {"SetLinearDriveAccelerationMode", "b", "purrOther.AcceleratesAlong = %s;"},
    {"SetAngularOrientationDrive", "bb", "purrOther.Swing.Position = %s; purrOther.Twist.Position = %s;"},
    {"SetOrientationDriveTwistAndSwing", "bb", "purrOther.Twist.Position = %s; purrOther.Swing.Position = %s;"},
    {"SetOrientationDriveSLERP", "b", "purrOther.Slerp.Position = %s;"},
    {"SetAngularVelocityDrive", "bb", "purrOther.Swing.Velocity = %s; purrOther.Twist.Velocity = %s;"},
    {"SetAngularVelocityDriveTwistAndSwing", "bb", "purrOther.Twist.Velocity = %s; purrOther.Swing.Velocity = %s;"},
    {"SetAngularVelocityDriveSLERP", "b", "purrOther.Slerp.Velocity = %s;"},
    {"SetAngularDriveMode", "m", "purrOther.Slerps = %s;"},
    {"SetAngularDriveAccelerationMode", "b", "purrOther.AcceleratesAbout = %s;"},
    {"SetAngularOrientationTarget", "r", "purrOther.OrientationTarget = %s;"},
    {"SetAngularVelocityTarget", "v", "purrOther.AngularVelocityTarget = %s;"},
    {"SetAngularDriveParams", "fff", "UnrealPullAbout(purrOther, %s, %s, %s);"},
    {"SetLinearXLimit", "lf", "purrOther.Moves.x = %s; purrOther.Reach = %s;"},
    {"SetLinearYLimit", "lf", "purrOther.Moves.y = %s; purrOther.Reach = %s;"},
    {"SetLinearZLimit", "lf", "purrOther.Moves.z = %s; purrOther.Reach = %s;"},
    {"SetAngularTwistLimit", "af", "purrOther.Turns.x = %s; purrOther.Angles.x = %s;"},
    {"SetAngularSwing2Limit", "af", "purrOther.Turns.y = %s; purrOther.Angles.y = %s;"},
    {"SetAngularSwing1Limit", "af", "purrOther.Turns.z = %s; purrOther.Angles.z = %s;"},
    {"SetLinearBreakable", "bf", "purrOther.BreakForce = (%s) ? %s : 3.4028235e38;"},
    {"SetAngularBreakable", "bf", "purrOther.BreakTorque = (%s) ? %s : 3.4028235e38;"},
    {"SetDisableCollision", "b", "purrOther.Collides = (%s) == false;"},
};

// The rest of what one is given or gives (constraint_call), for what a name nearly is
static const char *const constraint_more[] = {"SetConstrainedComponents", "BreakConstraint", "IsBroken", "GetCurrentTwist", "GetCurrentSwing1", "GetCurrentSwing2", "GetConstraintForce",
    "GetComponentLocation", "GetComponentRotation", "GetComponentQuat", "SetWorldLocation", "SetWorldRotation", "SetWorldLocationAndRotation", "SetRelativeLocation", "SetRelativeRotation", "GetOwner"};

static void say_no_constraint(lowering *l, const loc at, const str n)
{
    SAY(l, at, "PUE0007: a UPhysicsConstraintComponent has no " STR_FMT " in simulated code", STR_ARG(n));
    static const named instead[] = {
        {"ConstraintInstance", "call the component itself, which has the same names: Hinge->SetAngularVelocityTarget(...), Hinge->SetAngularSwing1Limit(ACM_Limited, 45)"},
        {"GetConstraint", "call the component itself, which has the same names: Hinge->SetAngularVelocityTarget(...), Hinge->SetAngularSwing1Limit(ACM_Limited, 45)"},
        {"ConstraintActor1", "write SetConstrainedComponents(Box, NAME_None, Other->Box, NAME_None), with a component of each of the two Actors"},
        {"ConstraintActor2", "write SetConstrainedComponents(Box, NAME_None, Other->Box, NAME_None), with a component of each of the two Actors"},
        {"ComponentName1", "write SetConstrainedComponents(Box, NAME_None, Other->Box, NAME_None), with a component of each of the two Actors"},
        {"ComponentName2", "write SetConstrainedComponents(Box, NAME_None, Other->Box, NAME_None), with a component of each of the two Actors"},
        {"InitComponentConstraint", "write SetConstrainedComponents(nullptr, NAME_None, nullptr, NAME_None), which holds the two it has from where they are now"},
        {"TermComponentConstraint", "write BreakConstraint()"}, {"DestroyComponent", "write BreakConstraint(), and it holds nothing until SetConstrainedComponents"},
        {"GetConstrainedComponents", "keep the Actors it was given in UPROPERTYs beside it"},
        {"OnConstraintBroken", "write a method of the Actor's marked ON(ConstraintBroken), which both of the two hear"},
        {"SetLinearPlasticity", "the match's joints don't give way for good. Read GetConstraintForce, and move the target: SetLinearPositionTarget(...)"},
        {"SetAngularPlasticity", "the match's joints don't give way for good. Read GetCurrentSwing1, and move the target: SetAngularOrientationTarget(...)"},
        {"SetProjectionEnabled", "the match's joints need none: leave the line out"}, {"SetProjectionParams", "the match's joints need none: leave the line out"},
        {"SetConstraintReferenceFrame", "put the constraint where it is to hold them, with SetWorldLocationAndRotation, before SetConstrainedComponents"},
        {"SetConstraintReferencePosition", "put the constraint where it is to hold them, with SetWorldLocation, before SetConstrainedComponents"},
        {"SetConstraintReferenceOrientation", "turn the constraint as it is to hold them, with SetWorldRotation, before SetConstrainedComponents"},
        {"GetComponentTransform", "write GetComponentLocation() and GetComponentRotation()"},
    };
    for (size_t i = 0; i < sizeof instead / sizeof *instead; i++)
        if (str_eq_c(n, instead[i].cpp)) {
            NOTE(l, "%s", instead[i].purr);
            return;
        }
    suggestion near = suggest_start(n);
    for (size_t i = 0; i < sizeof constraint_writes / sizeof *constraint_writes; i++) suggest_consider(&near, str_from(constraint_writes[i].name));
    for (size_t i = 0; i < sizeof constraint_more / sizeof *constraint_more; i++) suggest_consider(&near, str_from(constraint_more[i]));
    if (l->said) suggest_note(&near);
}

static void put_stands(lowering *l); // scenes.inc
static const char *placed_kind(const type *t);
static bool holds_placed(const type *t);
static bool is_scene(const type *t);
static value owner_of(lowering *l, const expr *call, value on);

// Which constraint a UPROPERTY names is its class's to say, as the Actor this machine shows has it
static bool sets_constraint(lowering *l, const loc at, const value v)
{
    if (v.of && holds_placed(v.type)) {
        SAY(l, at, "PUE0006: a UPROPERTY of a %s is the one its class or Details gives it, and simulated code can't make it another", placed_kind(v.type));
        NOTE(l, "keep it in a local: %s* Which = bLeft ? Left : Right;, or a bool that says which", holds_modifier(v.type) ? "UNavModifierComponent" : holds_smart(v.type) ? "UNavLinkCustomComponent" : holds_collider(v.type) ? "UPrimitiveComponent" : "USceneComponent");
        return true;
    }
    if (!v.of || !holds_constraint(v.type)) return false;
    SAY(l, at, "PUE0006: a UPROPERTY of a Physics Constraint is the one its class or Details gives it, and simulated code can't make it another");
    NOTE(l, "keep it in a local: UPhysicsConstraintComponent* Held = bLeft ? Left : Right;, or a bool that says which");
    return true;
}

// LCM_Limited or ACM_Free, as the match has it. NULL once an error is said
static const char *motion_of(lowering *l, const expr *e, const bool angular)
{
    static const char *const ways[] = {"Free", "Limited", "Locked"};
    for (int i = 0; i < 3; i++)
        if (says(e, angular ? "EAngularConstraintMotion" : "ELinearConstraintMotion") && str_eq_c(e->name, text("%s_%s", angular ? "ACM" : "LCM", ways[i]))) return text("%d", i);
    SAY(l, e->at, "PUE0005: write %s here", angular ? "ACM_Free, ACM_Limited or ACM_Locked" : "LCM_Free, LCM_Limited or LCM_Locked");
    NOTE(l, "for one of two, write a line for each: if (bLoose) ... else ...");
    return NULL;
}

// This Actor as its method has left it so far, whose place in the World is still the tick's first
static const char *stands_here(lowering *l)
{
    if (!l->m || l->m->is_static || l->within || !l->m->owner->simulated) return "UnrealStands { }";
    return text("UnrealStands { who = %s, at = %s, turn = %s, scale = %s }", me(l), location_of(l, NULL), turn_of(l, NULL), scale_of(l, NULL));
}

// The Actor whose component `e` is, as SetConstrainedComponents is handed one: `default` for nullptr. NULL once an error is
// said. An Actor is one body in the match, so any component of it is it
static const char *holder_of(lowering *l, const expr *e)
{
    if (e->kind == E_NULL) return "default";
    const expr *const what = e->kind == E_CALL ? e->a : e;
    if (e->kind == E_CALL) came(l, e); // Cast<...>(...), GetRootComponent() and GetComponent() are the Actor itself
    if (e->kind == E_CALL && what->kind == E_NAME && (str_eq_c(what->name, "Cast") || str_eq_c(what->name, "CastChecked")) && e->args.count == 1) return holder_of(l, e->args.items[0]);
    const bool calls = e->kind == E_CALL && e->args.count == 0, roots = str_eq_c(what->name, calls ? "GetRootComponent" : "RootComponent");
    const bool mine = what->kind == E_NAME || (what->kind == E_MEMBER && what->a->kind == E_THIS);
    if ((mine || what->kind == E_MEMBER) && (calls || e->kind != E_CALL)) {
        const type *t = mine ? NULL : looked_at(l, what->a, NULL).type;
        if (t && t->kind == K_BAD) return lower_expr(l, what->a), NULL; // Said there
        if (t && calls && t->kind == K_STRUCT && str_eq_c(t->of->name, "FHitResult") && str_eq_c(what->name, "GetComponent")) return text("%s.HitActor", wrap(lower_expr(l, what->a)));
        const decl *const of = mine ? l->m && !l->m->is_static && !l->within && !find_local(l, what->name) ? l->m->owner : NULL : t->kind == K_OBJECT ? t->of : NULL;
        const field *f = of && !calls ? field_of(of, what->name, NULL) : NULL;
        if (of && of->simulated && (roots || (f && ((f->type->kind == K_BAD && f->type->name.ptr[0] == 'U') || is_collider(f->type) || is_scene(f->type))))) {
            if (mine) return me(l);
            const value a = lower_expr(l, what->a);
            return by_name(l, e->at, a);
        }
    }
    SAY(l, e->at, "PUE0005: a component of one of the two Actors goes here, each of which is one body in the match: a UPROPERTY of it, as Door->Box");
    NOTE(l, "Cast<UPrimitiveComponent>(Door->GetRootComponent()) is one of any Actor's, Hit.GetComponent() one of what a trace met, and nullptr leaves that end as it is");
    return NULL;
}

// Hinge->SetAngularOrientationTarget(...): a constraint's calls in simulated code
static value constraint_call(lowering *l, const expr *call, const str n, const value on)
{
    use_constraints(l);
    for (size_t i = 0; i < sizeof constraint_writes / sizeof *constraint_writes; i++) {
        const struct constraint_write *w = &constraint_writes[i];
        if (!str_eq_c(n, w->name)) continue;
        const int count = (int)strlen(w->takes);
        if (!takes(l, call, count, count)) return lost(l);
        sb change = {0};
        const char *from = w->change;
        for (int k = 0; k < count; k++) {
            const expr *a = call->args.items[k];
            const char c = w->takes[k], *v = NULL;
            const type *const t = c == 'b' ? &t_bool : c == 'f' ? &t_float : c == 'r' ? &t_quat : &t_vec3;
            if (c == 'l' || c == 'a') v = motion_of(l, a, c == 'a');
            else if (c != 'm') v = arg(l, call, k, t);
            else if (says(a, "EAngularDriveMode") && (str_eq_c(a->name, "SLERP") || str_eq_c(a->name, "TwistAndSwing"))) v = str_eq_c(a->name, "SLERP") ? "true" : "false";
            else SAY(l, a->at, "PUE0005: write EAngularDriveMode::SLERP or EAngularDriveMode::TwistAndSwing here");
            if (!v) return lost(l);
            if (strchr(w->change, '?')) v = asked_again(l, v, t, a->at); // What isn't used is worked out all the same
            const char *const hole = strstr(from, "%s");
            sb_printf(&change, "%.*s%s", (int)(hole - from), from, v);
            from = hole + 2;
        }
        put_edit(l, call->at, "UPhysicsConstraintComponent", on.s, text("%s%s purrOther.Changed = true;", change.data, from));
        return made("", &t_void);
    }
    // Where its Actor stands, for what is of a place alone: a method that asks takes its Actor's
    static const char *const placed[] = {"GetCurrentTwist", "GetCurrentSwing1", "GetCurrentSwing2", "SetConstrainedComponents", "GetComponentLocation", "GetComponentQuat", "GetComponentRotation", "SetWorldLocation",
        "SetWorldRotation", "SetWorldLocationAndRotation"};
    const char *stands = NULL;
    for (size_t i = 0; i < sizeof placed / sizeof *placed && !stands; i++)
        if (str_eq_c(n, placed[i])) stands = stands_here(l);
    static const struct {
        const char *name, *about;
    } angles[] = {{"GetCurrentTwist", "float3(1, 0, 0)"}, {"GetCurrentSwing1", "float3(0, 0, 1)"}, {"GetCurrentSwing2", "float3(0, 1, 0)"}};
    for (size_t i = 0; i < sizeof angles / sizeof *angles; i++)
        if (str_eq_c(n, angles[i].name) && takes(l, call, 0, 0)) return made(text("UnrealConstraintAngle(%s, %s, %s, %s)", world(l, false), on.s, stands, angles[i].about), &t_float);
    if (str_eq_c(n, "IsBroken") && takes(l, call, 0, 0)) return made(text("UnrealIsBroken(%s, %s)", world(l, false), on.s), &t_bool);
    if (str_eq_c(n, "BreakConstraint") && takes(l, call, 0, 0)) {
        put(l, call->at, "UnrealBreak(%s, %s);", world(l, true), on.s);
        return made("", &t_void);
    }
    if (str_eq_c(n, "SetConstrainedComponents") && takes(l, call, 4, 4)) {
        const char *ends[2];
        const char *const e = by_name(l, call->at, on);
        for (int i = 0; i < 2; i++) {
            const expr *bone = call->args.items[i * 2 + 1];
            if (bone->kind != E_NAME || !str_eq_c(bone->name, "NAME_None")) {
                SAY(l, bone->at, "PUE0006: an Actor is one body in the match, with none of its bones': write NAME_None here");
                return lost(l);
            }
            ends[i] = holder_of(l, call->args.items[i * 2]);
            if (!ends[i]) return lost(l);
        }
        put(l, call->at, "UnrealHold(%s, %s, %s, %s, %s);", world(l, true), e, stands, ends[0], ends[1]);
        return made("", &t_void);
    }
    if (str_eq_c(n, "GetConstraintForce") && takes(l, call, 2, 2)) {
        const char *const held = text("purrHeld%d", ++l->made);
        put(l, call->at, "Box3D.Measured %s = UnrealConstraintForce(%s, %s);", held, world(l, false), on.s);
        reach(l, N_TIME); // Unreal's is what a step gives its first Actor, a force by the step's length, whatever its name says
        for (int i = 0; i < 2; i++) {
            const value to = lower_expr(l, call->args.items[i]);
            if (to.type->kind == K_BAD || !can_change(l, call->args.items[i], to)) return lost(l);
            if (!same(to.type, &t_vec3)) {
                SAY(l, call->args.items[i]->at, "PUE0005: it gives two FVectors, its force and its torque: FVector Force, Torque; Hinge->GetConstraintForce(Force, Torque);");
                return lost(l);
            }
            put_change(l, call->at, to, "", text(" = %s.%s * purrTime.dt", held, i ? "torque" : "force"));
            if (!to.of) put(l, call->at, "_ = %s;", to.s); // C++ is given both, whichever of the two it wants
        }
        return made("", &t_void);
    }
    if (str_eq_c(n, "GetComponentLocation") && takes(l, call, 0, 0)) return made(text("UnrealConstraintAt(%s, %s, %s)", world(l, false), on.s, stands), &t_vec3);
    if ((str_eq_c(n, "GetComponentQuat") || str_eq_c(n, "GetComponentRotation")) && takes(l, call, 0, 0)) {
        char *const turn = text("UnrealConstraintTurn(%s, %s, %s)", world(l, false), on.s, stands);
        return str_eq_c(n, "GetComponentQuat") ? made(turn, &t_quat) : turn_made(l, turn);
    }
    const bool both = str_eq_c(n, "SetWorldLocationAndRotation"), moves = both || str_eq_c(n, "SetWorldLocation"), turns = both || str_eq_c(n, "SetWorldRotation");
    if ((moves || turns) && takes(l, call, 1 + both, 1 + both)) {
        const char *const e = by_name(l, call->at, on), *const at = moves ? arg(l, call, 0, &t_vec3) : NULL, *const turn = turns ? arg(l, call, both, &t_quat) : NULL;
        if (at) put(l, call->at, "UnrealPutConstraint(%s, %s, %s, %s);", world(l, true), e, stands, at);
        if (turn) put(l, call->at, "UnrealTurnConstraint(%s, %s, %s, %s);", world(l, true), e, stands, turn);
        return made("", &t_void);
    }
    const bool by = str_eq_c(n, "SetRelativeLocation");
    if ((by || str_eq_c(n, "SetRelativeRotation")) && takes(l, call, 1, 1)) {
        put_edit(l, call->at, "UPhysicsConstraintComponent", on.s, text("purrOther.%s = %s;", by ? "Offset" : "Turn", arg(l, call, 0, by ? &t_vec3 : &t_quat)));
        return made("", &t_void);
    }
    if (str_eq_c(n, "GetOwner") && takes(l, call, 0, 0)) return owner_of(l, call, on);
    for (size_t i = 0; i < sizeof constraint_more / sizeof *constraint_more; i++)
        if (str_eq_c(n, constraint_more[i])) return lost(l); // Given another count of values, which `takes` said
    say_no_constraint(l, call->at, n);
    return lost(l);
}

// The match has these of its Actors': FindComponentByClass and GetComponents
static void needs_apart(lowering *l, const decl *d)
{
    if (d->wheel) l->physics = l->uses_wheel = true;
    else if (d->modifier) use_modifiers(l);
    else if (d->smart) use_smart(l);
    else use_constraints(l); // apart_own says no to the rest
}

static void put_constraints(lowering *l)
{
    static const char *const glue[] = {
        "// One of a constraint's motors, as Unreal has it: which of its two pull, and how hard",
        "struct UnrealMotor { bool Position; bool Velocity; float Stiffness; float Damping; float MaxForce; }",
        "",
        "// A Physics Constraint, on the entity of its own that is its Actor's child: `Which` of its Actor's it is, its place on it,",
        "// and its settings as Unreal has them. Moves along x, y and z, and Turns about x (Twist), y (Swing 2) and z (Swing 1): 0 is",
        "// free, 1 limited, 2 locked",
        "[Before(Box3D.PhysicsStages.Step)]",
        "component UPhysicsConstraintComponent",
        "{",
        "    long Which;",
        "    float3 Offset;",
        "    quaternion Turn = quaternion.identity;",
        "    quaternion Tilt = quaternion.identity; // Of its frame on the second of its two (Angular Rotation Offset)",
        "    int3 Moves = int3(2, 2, 2);",
        "    float Reach;",
        "    float3 Grows = float3(1, 1, 1); // How large it is on its Actor, which its Reach grows with. 0 is for one that doesn't",
        "    float Grown = 1;",
        "    int3 Turns = int3(2, 2, 2);",
        "    float3 Angles;",
        "    UnrealMotor AlongX;",
        "    UnrealMotor AlongY;",
        "    UnrealMotor AlongZ;",
        "    float3 PositionTarget;",
        "    float3 VelocityTarget;",
        "    UnrealMotor Twist;",
        "    UnrealMotor Swing;",
        "    UnrealMotor Slerp;",
        "    quaternion OrientationTarget = quaternion.identity;",
        "    float3 AngularVelocityTarget;",
        "    float4 Scales = float4(1, 1, 1.5, 1.5); // What the engine's settings make of a stiffness and a damping, along and about",
        "    bool AcceleratesAlong;",
        "    bool AcceleratesAbout;",
        "    bool Slerps;",
        "    bool Collides = true;",
        "    bool Holds;   // It has been given the two it holds",
        "    bool Tied;    // ...by code, from where they are",
        "    bool Broken;  // BreakConstraint",
        "    bool Changed; // ...since its joint was made",
        "    byte Kind;    // What its joint is",
        "    byte Moved;   // ...and which of its two physics moved as it was made: 1 the first, 2 the second, 3 both",
        "    byte Wrong;   // Why it has none, or a motor that turns nothing, which was said",
        "    float BreakForce = 3.4028235e38;",
        "    float BreakTorque = 3.4028235e38;",
        "    Entity First;  // Unreal's first Actor, Box3D's b, and its second. None is the world",
        "    Entity Second;",
        "    float3 OnFirst; // The constraint's place and turn on each as it was given them",
        "    float3 OnSecond;",
        "    quaternion TurnFirst = quaternion.identity;",
        "    quaternion TurnSecond = quaternion.identity;",
        "    Entity Joint;",
        "}",
        "",
    };
    static const char *const does[] = {
        "Entity UnrealConstraintOf(World world, Entity on)",
        "{",
        "    for (var e = world.FirstChild(on); e != default; e = world.NextSibling(e))",
        "        if (world.Has<UPhysicsConstraintComponent>(e)) return e;",
        "    return default;",
        "}",
        "",
        "List<Entity> UnrealConstraintsOf(World world, Entity on)",
        "{",
        "    mut List<Entity> found = [];",
        "    for (var e = world.FirstChild(on); e != default; e = world.NextSibling(e))",
        "        if (world.Has<UPhysicsConstraintComponent>(e)) found.Add(e);",
        "    return found;",
        "}",
        "",
        "float3 UnrealConstraintAt(World world, Entity e, UnrealStands self)",
        "{",
        "    var on = UnrealStandsAt(world, world.Parent(e), self);",
        "    return on.at + Math.Rotate(on.turn, world.Get<UPhysicsConstraintComponent>(e).Offset * on.scale);",
        "}",
        "",
        "quaternion UnrealConstraintTurn(World world, Entity e, UnrealStands self)",
        "{",
        "    var on = UnrealStandsAt(world, world.Parent(e), self);",
        "    return UnrealTurned(on.turn, UnrealFlips(on.scale), world.Get<UPhysicsConstraintComponent>(e).Turn);",
        "}",
        "",
        "void UnrealPutConstraint(mut World world, Entity e, UnrealStands self, float3 at)",
        "{",
        "    var on = UnrealStandsAt(world, world.Parent(e), self);",
        "    float3 to = Box3D.PointOn(on.at, on.turn, at);",
        "    world.Edit<UPhysicsConstraintComponent>(e, its) { its.Offset = float3(on.scale.x == 0 ? 0 : to.x / on.scale.x, on.scale.y == 0 ? 0 : to.y / on.scale.y, on.scale.z == 0 ? 0 : to.z / on.scale.z); }",
        "}",
        "",
        "void UnrealTurnConstraint(mut World world, Entity e, UnrealStands self, quaternion turn)",
        "{",
        "    var on = UnrealStandsAt(world, world.Parent(e), self);",
        "    world.Edit<UPhysicsConstraintComponent>(e, its) { its.Turn = Math.Normalize(UnrealTurnedUnder(on.turn, UnrealFlips(on.scale), turn)); }",
        "}",
        "",
        "// It holds these two from where they are now, its joint made anew as the tick's code ends. None is the one it had, and",
        "// one that was destroyed is the world",
        "void UnrealHold(mut World world, Entity e, UnrealStands self, Entity first, Entity second)",
        "{",
        "    if (!world.TryGet<UPhysicsConstraintComponent>(e, out var was)) return;",
        "    mut Entity b = first != default ? first : was.First;",
        "    mut Entity a = second != default ? second : was.Second;",
        "    if (!world.Exists(b)) b = default;",
        "    if (!world.Exists(a)) a = default;",
        "    float3 at = UnrealConstraintAt(world, e, self);",
        "    quaternion turn = UnrealConstraintTurn(world, e, self);",
        "    float3 size = Math.Abs(UnrealStandsAt(world, world.Parent(e), self).scale * was.Grows);",
        "    var onFirst = UnrealStandsAt(world, b, self);",
        "    var onSecond = UnrealStandsAt(world, a, self);",
        "    if (was.Joint != default) was.Joint.Destroy(); // One made in this very tick too",
        "    world.Edit<UPhysicsConstraintComponent>(e, its)",
        "    {",
        "        its.First = b;",
        "        its.Second = a;",
        "        its.OnFirst = Box3D.PointOn(onFirst.at, onFirst.turn, at);",
        "        its.OnSecond = Box3D.PointOn(onSecond.at, onSecond.turn, at);",
        "        its.TurnFirst = Math.Normalize(Math.Mul(Math.Inverse(onFirst.turn), turn));",
        "        its.TurnSecond = Math.Normalize(Math.Mul(Math.Inverse(onSecond.turn), Math.Mul(turn, was.Tilt)));",
        "        its.Grown = was.Grows == float3(0, 0, 0) ? 1 : Math.Min(size.x, Math.Min(size.y, size.z));",
        "        its.Joint = default;",
        "        its.Holds = true;",
        "        its.Tied = true;",
        "        its.Broken = false;",
        "        its.Changed = true;",
        "    }",
        "}",
        "",
        "void UnrealBreak(mut World world, Entity e)",
        "{",
        "    Expected(e);",
        "    if (!world.TryGet<UPhysicsConstraintComponent>(e, out var was)) return;",
        "    if (was.Joint != default) was.Joint.Destroy();",
        "    world.Edit<UPhysicsConstraintComponent>(e, its) { its.Joint = default; its.Holds = false; its.Broken = true; }",
        "}",
        "",
        "bool UnrealIsBroken(World world, Entity e)",
        "{",
        "    Expected(e);",
        "    return world.TryGet<UPhysicsConstraintComponent>(e, out var its) && (its.Broken || (its.Joint != default && !world.Exists(its.Joint)));",
        "}",
        "",
        "// How its first Actor is turned from its second, along its own axes: Unreal's twist about x, and its swings. From when it",
        "// was given the two on, before its joint is made too, until it breaks",
        "float UnrealConstraintAngle(World world, Entity e, UnrealStands self, float3 about)",
        "{",
        "    Expected(e);",
        "    if (!world.TryGet<UPhysicsConstraintComponent>(e, out var its) || !its.Holds) return 0;",
        "    if (its.Joint == default ? its.Wrong > 0 && its.Wrong < 6 : !world.Has<Box3D.Joint>(its.Joint)) return 0;",
        "    quaternion first = Math.Mul(UnrealStandsAt(world, its.First, self).turn, its.TurnFirst);",
        "    quaternion second = Math.Mul(UnrealStandsAt(world, its.Second, self).turn, its.TurnSecond);",
        "    return Box3D.TurnAbout(second, first, about);",
        "}",
        "",
        "Box3D.Measured UnrealConstraintForce(World world, Entity e)",
        "{",
        "    Expected(e);",
        "    if (world.TryGet<UPhysicsConstraintComponent>(e, out var its) && world.TryGet<Box3D.Measured>(its.Joint, out var measured)) return measured;",
        "    return Box3D.Measured { };",
        "}",
        "",
        "// What a joint takes of a number: at most 1e12, and 0 for what is none",
        "float UnrealJointNumber(float x) { return x >= -1e12 ? Math.Min(x, 1e12) : x < 0 ? -1e12 : 0; }",
        "float UnrealJointPull(bool on, float x, float by) { return on && x > 0 ? Math.Min(x * by, 1e12) : 0; }",
        "float3 UnrealJointVector(float3 v) { return float3(UnrealJointNumber(v.x), UnrealJointNumber(v.y), UnrealJointNumber(v.z)); }",
        "",
        "int UnrealWay(int3 v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }",
        "float UnrealAxis(float3 v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }",
        "",
        "// SetLinearDriveParams and SetAngularDriveParams: how hard each of its motors pulls",
        "void UnrealPull(mut UnrealMotor motor, float stiffness, float damping, float most) { motor.Stiffness = stiffness; motor.Damping = damping; motor.MaxForce = most; }",
        "void UnrealPullAlong(mut UPhysicsConstraintComponent its, float stiffness, float damping, float most)",
        "{",
        "    UnrealPull(its.AlongX, stiffness, damping, most);",
        "    UnrealPull(its.AlongY, stiffness, damping, most);",
        "    UnrealPull(its.AlongZ, stiffness, damping, most);",
        "}",
        "void UnrealPullAbout(mut UPhysicsConstraintComponent its, float stiffness, float damping, float most)",
        "{",
        "    UnrealPull(its.Twist, stiffness, damping, most);",
        "    UnrealPull(its.Swing, stiffness, damping, most);",
        "    UnrealPull(its.Slerp, stiffness, damping, most);",
        "}",
        "",
        "// Which of Box3D's joints holds as it does, and along or about which of its axes: 1 holds the",
        "// two as they are, 2 slides, 3 turns about one axis, 4 about all, 5 holds nothing. Else why there's none",
        "byte UnrealJointKind(UPhysicsConstraintComponent its, out int axis, out byte wrong)",
        "{",
        "    axis = 0;",
        "    wrong = 0;",
        "    mut int moves = 0;",
        "    mut int turns = 0;",
        "    mut int free = 0;",
        "    for (int i = 0; i < 3; i++)",
        "    {",
        "        if (UnrealWay(its.Moves, i) == 0 || (UnrealWay(its.Moves, i) == 1 && its.Reach > 0))",
        "        {",
        "            moves += 1;",
        "            axis = i;",
        "            if (UnrealWay(its.Moves, i) == 0) free += 1;",
        "        }",
        "        if (UnrealWay(its.Turns, i) != 2) turns += 1;",
        "        if (UnrealWay(its.Turns, i) == 0) free += 1;",
        "    }",
        "    if (free == 6)",
        "    {",
        "        if (its.AlongX.Position || its.AlongX.Velocity || its.AlongY.Position || its.AlongY.Velocity || its.AlongZ.Position || its.AlongZ.Velocity",
        "            || its.Twist.Position || its.Twist.Velocity || its.Swing.Position || its.Swing.Velocity || its.Slerp.Position || its.Slerp.Velocity) wrong = 1;",
        "        return 5;",
        "    }",
        "    if (moves > 1 || (moves == 1 && turns > 0)) wrong = 2;",
        "    if (moves > 0) return 2;",
        "    if (turns == 0) return 1;",
        "    if (turns == 1)",
        "    {",
        "        axis = its.Turns.x != 2 ? 0 : its.Turns.y != 2 ? 1 : 2;",
        "        return 3;",
        "    }",
        "    if (its.Turns.y != its.Turns.z || (its.Turns.y == 1 && Math.Abs(its.Angles.y - its.Angles.z) > 0.0001)) wrong = 3;",
        "    return 4;",
        "}",
        "",
        "// How its joint's axes turn from the constraint's: Box3D slides along its x and turns about its z",
        "quaternion UnrealJointFrame(byte kind, int axis)",
        "{",
        "    float HALF = 0.70710678;",
        "    if (kind == 2) return axis == 0 ? quaternion.identity : axis == 1 ? quaternion(0, 0, HALF, HALF) : quaternion(0, -HALF, 0, HALF);",
        "    if (kind == 4 || (kind == 3 && axis == 0)) return quaternion(0, HALF, 0, HALF);",
        "    return kind == 3 && axis == 1 ? quaternion(-HALF, 0, 0, HALF) : quaternion.identity;",
        "}",
        "",
        "bool UnrealSimulates(World world, Entity e) { return world.TryGet<Box3D.Body>(e, out var body) && body.type == Box3D.BodyType.Dynamic; }",
        "",
        "// Which of its two physics moves, where it's held from there (UnrealJointOf)",
        "byte UnrealMoved(World world, UPhysicsConstraintComponent its)",
        "{",
        "    if (its.First == default || its.Second == default || its.Turns != int3(2, 2, 2)) return 0;",
        "    return byte((UnrealSimulates(world, its.First) ? 1 : 0) + (UnrealSimulates(world, its.Second) ? 2 : 0));",
        "}",
        "",
        "Box3D.Joint UnrealJointOf(UPhysicsConstraintComponent its, quaternion frame, Entity a, Entity b)",
        "{",
        "    mut float3 onA = its.OnSecond;",
        "    mut float3 onB = its.OnFirst;",
        "    if (its.Turns == int3(2, 2, 2) && its.BreakTorque >= 3.4e38)",
        "    {",
        "        // What can't turn is held the same from anywhere, and stiffest from where it is: not at the end of a long arm. Of two,",
        "        // from where the one is that physics moves",
        "        float3 first = Math.Rotate(Math.Inverse(its.TurnFirst), -its.OnFirst);",
        "        float3 second = Math.Rotate(Math.Inverse(its.TurnSecond), -its.OnSecond);",
        "        float3 to = its.Second == default || its.Moved == 1 ? first : its.First == default || its.Moved == 2 ? second : (first + second) * 0.5;",
        "        onA = onA + Math.Rotate(its.TurnSecond, to);",
        "        onB = onB + Math.Rotate(its.TurnFirst, to);",
        "    }",
        "    return Box3D.Joint { a = a, b = b, anchorA = onA, anchorB = onB, rotationA = Math.Normalize(Math.Mul(its.TurnSecond, frame)), rotationB = Math.Normalize(Math.Mul(its.TurnFirst, frame)),",
        "        collideConnected = its.Collides };",
        "}",
        "",
        "UnrealMotor UnrealSlides(UPhysicsConstraintComponent its, int axis) { return axis == 0 ? its.AlongX : axis == 1 ? its.AlongY : its.AlongZ; }",
        "",
        "Box3D.PrismaticJoint UnrealSlider(UPhysicsConstraintComponent its, int axis)",
        "{",
        "    float reach = UnrealJointNumber(its.Reach * its.Grown);",
        "    return Box3D.PrismaticJoint { enableLimit = UnrealWay(its.Moves, axis) == 1, lowerTranslation = -reach, upperTranslation = reach,",
        "        targetTranslation = UnrealSlides(its, axis).Position ? UnrealJointNumber(UnrealAxis(its.PositionTarget, axis)) : 0 };",
        "}",
        "",
        "// Its drive: a SLERP one takes every axis free, and does nothing otherwise, as in Unreal",
        "Box3D.JointDrive UnrealDrive(UPhysicsConstraintComponent its, byte kind, int axis, quaternion frame)",
        "{",
        "    if (kind == 2)",
        "    {",
        "        var one = UnrealSlides(its, axis);",
        "        return Box3D.JointDrive { stiffness = UnrealJointPull(one.Position, one.Stiffness, its.Scales.x), damping = UnrealJointPull(one.Velocity, one.Damping, its.Scales.y),",
        "            maxForce = one.MaxForce > 0 ? UnrealJointNumber(one.MaxForce) : 1e12, speed = one.Velocity ? UnrealJointNumber(UnrealAxis(its.VelocityTarget, axis)) : 0, acceleration = its.AcceleratesAlong };",
        "    }",
        "    bool twists = its.Turns.x != 2;",
        "    if (kind < 3 || kind > 4 || (its.Slerps && (kind == 3 || !twists))) return Box3D.JointDrive { };",
        "    float3 speed = Math.Rotate(Math.Inverse(frame), UnrealJointVector(its.AngularVelocityTarget * (2 * Math.PI)));",
        "    var bends = its.Slerps ? its.Slerp : kind == 3 && axis == 0 ? its.Twist : its.Swing;",
        "    var turns = its.Slerps ? its.Slerp : its.Twist;",
        "    mut var drive = Box3D.JointDrive { stiffness = UnrealJointPull(bends.Position, bends.Stiffness, its.Scales.z), damping = UnrealJointPull(bends.Velocity, bends.Damping, its.Scales.w),",
        "        maxForce = bends.MaxForce > 0 ? UnrealJointNumber(bends.MaxForce) : 1e12, acceleration = its.AcceleratesAbout };",
        "    if (kind == 3)",
        "    {",
        "        if (bends.Velocity) drive.speed = speed.z;",
        "        return drive;",
        "    }",
        "    if (twists)",
        "    {",
        "        drive.twistStiffness = UnrealJointPull(turns.Position, turns.Stiffness, its.Scales.z);",
        "        drive.twistDamping = UnrealJointPull(turns.Velocity, turns.Damping, its.Scales.w);",
        "        if (turns.MaxForce > 0) drive.twistMaxForce = UnrealJointNumber(turns.MaxForce);",
        "    }",
        "    // Twist and Swing's speed is about what turns, and SLERP's about what it turns from",
        "    if (bends.Velocity || (twists && turns.Velocity)) drive.velocity = its.Slerps ? speed : float3(speed.x, speed.y, 0);",
        "    if (!its.Slerps && twists && turns.Velocity) drive.speed = speed.z;",
        "    return drive;",
        "}",
        "",
        "quaternion UnrealJointTarget(UPhysicsConstraintComponent its, quaternion frame)",
        "{",
        "    return Math.Normalize(Math.Mul(Math.Mul(Math.Inverse(frame), its.OrientationTarget), frame));",
        "}",
        "",
        "Box3D.RevoluteJoint UnrealHinge(UPhysicsConstraintComponent its, int axis, quaternion frame)",
        "{",
        "    float most = Math.Radians(Math.Clamp(UnrealJointNumber(UnrealAxis(its.Angles, axis)), 0, 180));",
        "    bool pulls = !its.Slerps && (axis == 0 ? its.Twist.Position : its.Swing.Position);",
        "    quaternion to = UnrealJointTarget(its, frame);",
        "    return Box3D.RevoluteJoint { enableLimit = UnrealWay(its.Turns, axis) == 1, lowerAngle = -most, upperAngle = most, targetAngle = pulls ? 2 * Math.Atan2(to.value.z, to.value.w) : 0 };",
        "}",
        "",
        "Box3D.SphericalJoint UnrealBall(UPhysicsConstraintComponent its, quaternion frame)",
        "{",
        "    float most = its.Turns.x == 2 ? 0 : Math.Radians(Math.Clamp(UnrealJointNumber(its.Angles.x), 0, 180));",
        "    bool pulls = its.Slerps ? its.Slerp.Position : its.Swing.Position || its.Twist.Position;",
        "    return Box3D.SphericalJoint { enableConeLimit = its.Turns.y == 1, coneAngle = Math.Radians(Math.Max(UnrealJointNumber(its.Angles.y), 0)),",
        "        enableTwistLimit = its.Turns.x != 0, lowerTwistAngle = -most, upperTwistAngle = most, targetRotation = pulls ? UnrealJointTarget(its, frame) : quaternion.identity };",
        "}",
        "",
        "// Why its angular motors turn nothing where one of them is on, as Unreal's don't either",
        "bool UnrealPulls(UnrealMotor motor) { return (motor.Position && motor.Stiffness > 0) || (motor.Velocity && motor.Damping > 0); }",
        "int UnrealIdle(UPhysicsConstraintComponent its)",
        "{",
        "    bool twists = its.Turns.x != 2;",
        "    bool bends = its.Turns.y != 2 || its.Turns.z != 2;",
        "    bool own = UnrealPulls(its.Twist) || UnrealPulls(its.Swing);",
        "    bool slerp = UnrealPulls(its.Slerp);",
        "    if (!own && !slerp) return 0;",
        "    if (its.Slerps && !slerp) return 6;",
        "    if (!its.Slerps && !own) return 7;",
        "    if (its.Slerps) return twists && its.Turns.y != 2 && its.Turns.z != 2 ? 0 : 8;",
        "    return (twists && UnrealPulls(its.Twist)) || (bends && UnrealPulls(its.Swing)) ? 0 : 9;",
        "}",
        "",
        "// Why a constraint holds nothing, or is turned by nothing, for whoever is making the game",
        "void UnrealSayWrong(World world, Entity e, int why)",
        "{",
        "    float3 at = UnrealConstraintAt(world, e, UnrealStands { });",
        "    if (why > 5)",
        "    {",
        "        string how = why == 6 ? \"it's one of Twist and Swing, and the Angular Drive Mode is SLERP, as it is in Unreal until it's set. Call SetAngularDriveMode(EAngularDriveMode::TwistAndSwing)\"",
        "            : why == 7 ? \"it's a SLERP one, and the Angular Drive Mode is Twist and Swing. Call SetAngularDriveMode(EAngularDriveMode::SLERP)\"",
        "            : why == 8 ? \"a SLERP motor turns only what no Angular Limit locks. Unlock all three, or use Twist's and Swing's with SetAngularDriveMode(EAngularDriveMode::TwistAndSwing)\"",
        "            : \"it turns about an axis that is locked. Twist's is about X, and Swing's about Y (Swing 2) and Z (Swing 1)\";",
        "        Debug.Log($\"The Physics Constraint at {at.x:F0}, {at.y:F0}, {at.z:F0} has a motor that turns nothing: {how}.\");",
        "        return;",
        "    }",
        "    string what = why == 1 ? \"everything about it is free, and the match has motors only on what is held otherwise. Lock all of its Linear Limits, or all but one and every Angular Limit\"",
        "        : why == 2 ? \"it lets its Actors move along more than one axis, or move and turn. Lock all of its Linear Limits, or all but one and every Angular Limit\"",
        "        : why == 3 ? \"its two swings differ. Give Swing 1 and Swing 2 the same motion and the same limit, or lock all of its Angular Limits but one\"",
        "        : why == 4 ? \"one of the Actors it was given has no body. Give that a Purr Body and collision\"",
        "        : \"it was given one Actor for both of its ends, or none for either. Give SetConstrainedComponents a component of each of two Actors, or nullptr for one that is the world\";",
        "    Debug.Log($\"The Physics Constraint at {at.x:F0}, {at.y:F0}, {at.z:F0} holds nothing: {what}.\");",
        "}",
        "",
        "// What code changed of it since the last step, on its joint, and which of its two physics moves",
        "[Before(Box3D.PhysicsStages.Step)]",
        "system UnrealConstraints(mut UPhysicsConstraintComponent its, mut World world)",
        "{",
        "    byte moved = UnrealMoved(world, its);",
        "    if (!its.Changed && (its.Joint == default || moved == its.Moved)) return;",
        "    its.Moved = moved;",
        "    its.Changed = false;",
        "    if (!its.Holds || (its.Joint != default && !world.Has<Box3D.Joint>(its.Joint))) return; // It holds nothing yet, or broke",
        "    byte kind = UnrealJointKind(its, out var axis, out var why);",
        "    mut byte wrong = why;",
        "    if ((its.First != default && !world.Has<Box3D.Body>(its.First)) || (its.Second != default && !world.Has<Box3D.Body>(its.Second))) wrong = 4;",
        "    if (its.First == its.Second) wrong = 5;",
        "    mut byte said = wrong;",
        "    if (wrong == 0 && (kind == 3 || kind == 4)) said = byte(UnrealIdle(its));",
        "    bool gone = (its.First != default && !world.Exists(its.First)) || (its.Second != default && !world.Exists(its.Second));",
        "    if (gone) said = 0; // An Actor destroyed is no mistake",
        "    if (said != 0 && said != its.Wrong) UnrealSayWrong(world, this, said);",
        "    its.Wrong = said;",
        "    if (its.Joint != default && (wrong != 0 || kind != its.Kind))",
        "    {",
        "        its.Joint.Destroy();",
        "        its.Joint = default;",
        "    }",
        "    if (wrong != 0) return;",
        "    its.Kind = kind;",
        "    quaternion frame = UnrealJointFrame(kind, axis);",
        "    var joint = UnrealJointOf(its, frame, its.Second == default ? this : its.Second, its.First == default ? this : its.First);",
        "    var breaks = Box3D.Measured { breakForce = its.BreakForce, breakTorque = its.BreakTorque };",
        "    if (its.Joint == default)",
        "    {",
        "        if (kind == 1) its.Joint = Spawn(joint, breaks, Box3D.WeldJoint { });",
        "        else if (kind == 2) its.Joint = Spawn(joint, breaks, UnrealSlider(its, axis), UnrealDrive(its, kind, axis, frame));",
        "        else if (kind == 3) its.Joint = Spawn(joint, breaks, UnrealHinge(its, axis, frame), UnrealDrive(its, kind, axis, frame));",
        "        else if (kind == 4) its.Joint = Spawn(joint, breaks, UnrealBall(its, frame), UnrealDrive(its, kind, axis, frame));",
        "        else its.Joint = Spawn(joint, breaks, Box3D.FilterJoint { });",
        "        Scene.Keep(its.Joint); // It's no level's, and goes with its constraint (UnrealLetGo): one kept (Match::Keep) holds on when a level opens",
        "        return;",
        "    }",
        "    Entity on = its.Joint;",
        "    world.Edit<Box3D.Joint>(on, now)",
        "    {",
        "        now.anchorA = joint.anchorA;",
        "        now.anchorB = joint.anchorB;",
        "        now.rotationA = joint.rotationA;",
        "        now.rotationB = joint.rotationB;",
        "        now.collideConnected = joint.collideConnected;",
        "    }",
        "    world.Edit<Box3D.Measured>(on, now)",
        "    {",
        "        now.breakForce = its.BreakForce;",
        "        now.breakTorque = its.BreakTorque;",
        "    }",
        "    if (kind == 2) world.Edit<Box3D.PrismaticJoint>(on, now) { now = UnrealSlider(its, axis); }",
        "    if (kind == 3) world.Edit<Box3D.RevoluteJoint>(on, now) { now = UnrealHinge(its, axis, frame); }",
        "    if (kind == 4) world.Edit<Box3D.SphericalJoint>(on, now) { now = UnrealBall(its, frame); }",
        "    if (kind > 1 && kind < 5) world.Edit<Box3D.JointDrive>(on, now) { now = UnrealDrive(its, kind, axis, frame); }",
        "}",
        "",
        "// Its joint goes with it, one made in the very tick that destroys its Actor too",
        "event(Destroyed) UnrealLetGo(UPhysicsConstraintComponent its) { if (its.Joint != default) its.Joint.Destroy(); }",
        "",
        "// One that its class has hold its own Actor. Code that spawned it may have tied it by now, and what it was tied to may",
        "// be spawned after it, and stand nowhere yet",
        "event(EarlySpawned) UnrealHoldMade(UPhysicsConstraintComponent its, mut World world)",
        "{",
        "    if (its.Holds && !its.Tied) UnrealHold(world, this, UnrealStands { }, default, default);",
        "}",
        "",
    };
    if (!l->constraint->used) return;
    if (l->said) sb_put(&l->held, "constraints\n"); // So each class's are an entity under it (PurrBodies.cpp)
    PUT_LINES(l, glue);
    put_stands(l);
    PUT_LINES(l, does);
}
