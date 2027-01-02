// Unity's 2D joints as the Box2D package's: each HingeJoint2D, FixedJoint2D,
// DistanceJoint2D, SpringJoint2D, SliderJoint2D, WheelJoint2D and FrictionJoint2D on a simulated Rigidbody2D's object
// is an entity of its own under the object's, with the package's Joint and the type's settings: a revolute joint, a
// weld, a distance joint (rigid, a rope, or a spring), a prismatic joint, a wheel joint, and a motor joint that only
// brakes. RelativeJoint2D and TargetJoint2D are said, with what to write (physics2d_unsaid).
//
// Unity's 2D joints are Box2D's own, whose body A is the joint's Rigidbody2D and body B its Connected Rigid Body, or
// the world: a hinge's angle and its limits are B's turn from A's, its motor turns B against A, a slider's translation
// is B's along A's axis, and a wheel's line is fixed in A, the chassis, with the wheel B. Nothing written said so: the
// Unity tests do (a bar on a hinge of limits -10 to 30 rests at -30 degrees, as Unity's own does, and a motor of 90
// turns its disc at -90 a second). The package's joints are the same, with a frame on each body for the start's angle
// and the axis, so `a` is the joint's object and `b` its connected body: the other way round from the 3D bake's
// (unity_joints.inc), whose PhysX measures the joint's own body from its connected one. Each frame is where Unity's
// anchor is, and the two are one as the game starts (Unity's reference angle, and a slider's translation, 0 there). A
// joint to the world is to a static body of the joint's own entity: where the anchor is as the object is made (Auto
// Configure Connected Anchor), or at the Connected Anchor, which is in the world for a joint with no connected body.
//
// Included by unity_assets.c after unity_physics2d.inc, whose reading and helpers it uses.

#define JOINT2D_MOST_ANGLE 178.2 // The package's limits on a turn, 0.99 of a half turn, in degrees
#define JOINT2D_LEAST_LENGTH 0.005 // A distance joint's least length (B2_LINEAR_SLOP)

// What purr makes of one of Unity's 2D joints
typedef struct joint2d_plan {
    const char *type;       // The package's component: "Box2D.RevoluteJoint"; NULL where it's not joined
    text settings;          // That component's values
    text unsaid;            // What the simulation doesn't carry of it, each "Name: what it does instead", "; " apart
    char why[512];          // Why it's not joined, where that's said
    const node *connected;  // The object of its Connected Rigid Body; NULL for the world
    bool transform;         // A joint to the world whose anchor is where the object's is as it's made
    double local[2];        // ...that anchor, in the object's space (its Transform's localPosition under the object)
    double world[2];        // A joint to the world at its Connected Anchor: where it is
    double anchor_a[2], anchor_b[2], angle_a, angle_b;
    bool collide;           // Enable Collision
    bool off;               // Turned off in the Inspector: the joint is there and holds nothing until code turns it on
    text breakable;         // Its Box2D.Breakable's values, where it breaks (Break Force or Break Torque); empty where not
} joint2d_plan;

static void joint2d_unsaid(joint2d_plan *plan, const char *item)
{
    putf(&plan->unsaid, "%s%s", plan->unsaid.n ? "; " : "", item);
}

// Degrees as the package's revolute limits hold them, said where they don't
static double joint2d_held(joint2d_plan *plan, const double degrees, bool *said)
{
    if (fabs(degrees) <= JOINT2D_MOST_ANGLE) return joint_radians(degrees);
    if (!*said) joint2d_unsaid(plan, "limits are held at 178 degrees");
    *said = true;
    return joint_radians(degrees < 0 ? -JOINT2D_MOST_ANGLE : JOINT2D_MOST_ANGLE);
}

// A point of the object `n`'s space in the world, as Unity's TransformPoint has it (an anchor is scaled with its object)
static void joint2d_point(const node *n, const double local[2], double world[2])
{
    const physics_frame f = physics_frame_of(n);
    for (int i = 0; i < 2; i++) world[i] = f.p[i] + f.m[i][0] * local[0] + f.m[i][1] * local[1];
}

// A point of the world in the frame of `body`'s Box2D body (its place and turn), the dust of rounding none
static void joint2d_in_body(const node *body, const double world[2], double out[2])
{
    const physics2d_frame f = physics2d_frame_of(body);
    const double dx = world[0] - f.p[0], dy = world[1] - f.p[1];
    out[0] = f.c * dx + f.s * dy;
    out[1] = -f.s * dx + f.c * dy;
    const double largest = fmax(fabs(out[0]), fabs(out[1]));
    for (int a = 0; a < 2; a++) out[a] = fabs(out[a]) <= 5e-7 * largest ? 0 : physics_clean((float)out[a]);
}

// An angle from -pi to pi
static double joint2d_angle(const double a)
{
    const double r = remainder(a, 2 * 3.14159265358979323846);
    return fabs(r) < 1e-9 ? 0 : r;
}

// The object of a joint's Connected Rigid Body: NULL for the world. False, with `why`, for one the simulation can't
// join to
static bool joint2d_connected(const node *n, const owned *o, joint2d_plan *plan)
{
    const char *at = get_flat(o, "m_ConnectedRigidBody");
    const long k = at && at[0] == '@' ? strtol(at + 1, NULL, 10) : -1;
    const reference *r = k >= 0 && k < o->ref_count ? &o->refs[k] : NULL;
    plan->connected = NULL;
    if (!r || !r->object) return true; // None: the world
    const node *c = r->target;
    if (!c) {
        snprintf(plan->why, sizeof plan->why, "a Connected Rigid Body that isn't in this file: Connect it to a "
                                              "PurrRigidbody2D in the same scene or prefab");
        return false;
    }
    if (c == n) {
        snprintf(plan->why, sizeof plan->why, "its own PurrRigidbody2D as its Connected Rigid Body: Connect it to another one, "
                                              "or to none for the world");
        return false;
    }
    if (physics_unity_only(c)) {
        snprintf(plan->why, sizeof plan->why, "a Connected Rigid Body, %s, that has UnityOnlyPhysics: Add UnityOnlyPhysics to "
                                              "this object too, or remove it from %s", c->name, c->name);
        return false;
    }
    bool active = true;
    for (const node *up = c; up; up = up->parent) active = active && up->active;
    if (!active || !physics2d_has_body(c)) {
        snprintf(plan->why, sizeof plan->why, "a Connected Rigid Body, %s, that's inactive or not Simulated: Turn it on or "
                                              "connect another one", c->name);
        return false;
    }
    plan->connected = c;
    return true;
}

// ---------------------------------------------------------------------------
// Each kind. Each returns the angle of its axis in its own body, for the frame on that body: a slider's line and a
// wheel's suspension, which the package's joints have along their frame's x; NAN for none (the frame as its body is
// turned). Unity's Angle and suspension Angle are the joint's own body's, turned with it: on a body turned 90 degrees
// a slider at Angle 0 slides along the world's y, and a wheel at 90 along its x (UnitysOwn2DTests, 6000.0.85f2)

static double joint2d_hinge(joint2d_plan *plan, const owned *o)
{
    plan->type = "Box2D.RevoluteJoint";
    text *t = &plan->settings;
    bool held = false;
    if (physics_number(o, "m_UseLimits", 0) != 0) {
        const double lower = physics_number(o, "m_AngleLimits.m_LowerAngle", 0);
        const double upper = physics_number(o, "m_AngleLimits.m_UpperAngle", 359);
        joint_put_true(t, "enableLimit");
        joint_put(t, "lowerAngle", joint2d_held(plan, fmin(lower, upper), &held));
        joint_put(t, "upperAngle", joint2d_held(plan, fmax(lower, upper), &held));
    }
    if (physics_number(o, "m_UseMotor", 0) != 0) {
        joint_put_true(t, "enableMotor");
        joint_put(t, "motorSpeed", joint_radians(physics_number(o, "m_Motor.m_MotorSpeed", 0)));
        joint_put(t, "maxMotorTorque", fmax(physics_number(o, "m_Motor.m_MaximumMotorForce", 10000), 0));
    }
    return NAN;
}

static double joint2d_fixed(joint2d_plan *plan, const owned *o)
{
    plan->type = "Box2D.WeldJoint";
    const double frequency = physics_number(o, "m_Frequency", 0);
    if (frequency > 0) {
        // A spring on its turn alone, its place held, as Box2D 2's weld is: Unity's own box welded to the world at its
        // middle, of 2 hertz, doesn't sink by its weight (it would 0.076 with its place soft too)
        text *t = &plan->settings;
        const double damping = fmax(physics_number(o, "m_DampingRatio", 0), 0);
        joint_put(t, "angularHertz", frequency);
        if (damping > 0) joint_put(t, "angularDampingRatio", damping);
    }
    return NAN;
}

// A distance joint's or a spring joint's length: Auto Configure Distance's, how far apart the anchors are as the game
// starts, or Distance
static double joint2d_length(const owned *o, const double a[2], const double b[2])
{
    const double length = physics_number(o, "m_AutoConfigureDistance", 1) != 0
                              ? sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]))
                              : fabs(physics_number(o, "m_Distance", 1));
    return fmax(length, JOINT2D_LEAST_LENGTH);
}

static double joint2d_distance(joint2d_plan *plan, const owned *o, const double a[2], const double b[2])
{
    plan->type = "Box2D.DistanceJoint";
    text *t = &plan->settings;
    const double length = joint2d_length(o, a, b);
    joint_put(t, "length", length);
    if (physics_number(o, "m_MaxDistanceOnly", 0) != 0) {
        // A rope: no further apart than its length, and slack nearer (a spring of nothing between the limits)
        joint_put_true(t, "enableSpring");
        joint_put_true(t, "enableLimit");
        joint_put(t, "maxLength", length);
    }
    return NAN;
}

static double joint2d_spring(joint2d_plan *plan, const owned *o, const double a[2], const double b[2])
{
    plan->type = "Box2D.DistanceJoint";
    text *t = &plan->settings;
    joint_put(t, "length", joint2d_length(o, a, b));
    // Box2D's spring, as Unity's is: a frequency of 0 holds the length
    const double frequency = physics_number(o, "m_Frequency", 1);
    if (frequency > 0) {
        joint_put_true(t, "enableSpring");
        joint_put(t, "hertz", frequency);
        const double damping = fmax(physics_number(o, "m_DampingRatio", 0), 0);
        if (damping > 0) joint_put(t, "dampingRatio", damping);
    } else {
        // Held at its length by limits that are one, on its spring of nothing, so the simulation's code tells it from
        // a DistanceJoint2D (Lowerer.Unity.Physics2D.Joints, UnityJoint2DSprung) and can give it a frequency
        const double length = joint2d_length(o, a, b);
        joint_put_true(t, "enableSpring");
        joint_put_true(t, "enableLimit");
        joint_put(t, "minLength", length);
        joint_put(t, "maxLength", length);
    }
    return NAN;
}

static double joint2d_slider(joint2d_plan *plan, const owned *o)
{
    plan->type = "Box2D.PrismaticJoint";
    text *t = &plan->settings;
    if (physics_number(o, "m_UseLimits", 0) != 0) {
        const double lower = physics_number(o, "m_TranslationLimits.m_LowerTranslation", 0);
        const double upper = physics_number(o, "m_TranslationLimits.m_UpperTranslation", 0);
        joint_put_true(t, "enableLimit");
        joint_put(t, "lowerTranslation", fmin(lower, upper));
        joint_put(t, "upperTranslation", fmax(lower, upper));
    }
    if (physics_number(o, "m_UseMotor", 0) != 0) {
        joint_put_true(t, "enableMotor");
        joint_put(t, "motorSpeed", physics_number(o, "m_Motor.m_MotorSpeed", 0));
        joint_put(t, "maxMotorForce", fmax(physics_number(o, "m_Motor.m_MaximumMotorForce", 10000), 0));
    }
    return joint_radians(physics_number(o, "m_Angle", 0));
}

static double joint2d_wheel(joint2d_plan *plan, const owned *o)
{
    plan->type = "Box2D.WheelJoint";
    text *t = &plan->settings;
    const double frequency = physics_number(o, "m_Suspension.m_Frequency", 2);
    if (frequency > 0) {
        joint_put(t, "hertz", frequency);
        joint_put(t, "dampingRatio", fmax(physics_number(o, "m_Suspension.m_DampingRatio", 0.7), 0));
    } else {
        // Free along its suspension, as Box2D's wheel is with no spring
        putf(t, "%senableSpring = false", t->n ? ", " : "");
    }
    if (physics_number(o, "m_UseMotor", 0) != 0) {
        joint_put_true(t, "enableMotor");
        joint_put(t, "motorSpeed", joint_radians(physics_number(o, "m_Motor.m_MotorSpeed", 0)));
        joint_put(t, "maxMotorTorque", fmax(physics_number(o, "m_Motor.m_MaximumMotorForce", 10000), 0));
    }
    return joint_radians(physics_number(o, "m_Suspension.m_Angle", 90));
}

static double joint2d_friction(joint2d_plan *plan, const owned *o)
{
    // Box2D 3's friction joint is its motor joint with no speed to reach and no spring
    plan->type = "Box2D.MotorJoint";
    text *t = &plan->settings;
    const double force = fmax(physics_number(o, "m_MaxForce", 1), 0), torque = fmax(physics_number(o, "m_MaxTorque", 1), 0);
    if (force > 0) joint_put(t, "maxVelocityForce", force);
    if (torque > 0) joint_put(t, "maxVelocityTorque", torque);
    return NAN;
}

// The plan of the joint `o` of `kind` on `n`, whose Rigidbody2D it's on. The caller frees its texts.
static void joint2d_plan_of(const node *n, const owned *o, const physics_kind kind, joint2d_plan *plan)
{
    memset(plan, 0, sizeof *plan);
    puts_(&plan->settings, "");
    puts_(&plan->unsaid, "");
    puts_(&plan->breakable, "");
    // One that's off is there too, as in Unity: it joins nothing until code sets its `enabled`
    plan->off = physics_number(o, "m_Enabled", 1) == 0;
    if (!joint2d_connected(n, o, plan)) return;
    // Its anchor on its own body, in the world as the game starts, and where the other end is: at the anchor (Auto
    // Configure Connected Anchor, or a HingeJoint2D's Use Connected Anchor off), or at the Connected Anchor, in the
    // connected body's space or the world's
    double anchor[3] = {0, 0, 0}, connected[3] = {0, 0, 0}, here[2], there[2]; // read_vector clears all three
    read_vector(o, "m_Anchor", 2, anchor);
    read_vector(o, "m_ConnectedAnchor", 2, connected);
    joint2d_point(n, anchor, here);
    const bool automatic = physics_number(o, "m_AutoConfigureConnectedAnchor", 1) != 0
                           || (kind == PHYSICS_HINGE_2D && physics_number(o, "m_UseConnectedAnchor", 1) == 0);
    if (automatic) memcpy(there, here, sizeof there);
    else if (plan->connected) joint2d_point(plan->connected, connected, there);
    else memcpy(there, connected, sizeof there);
    double axis = NAN;
    switch (kind) {
    case PHYSICS_HINGE_2D: axis = joint2d_hinge(plan, o); break;
    case PHYSICS_FIXED_2D: axis = joint2d_fixed(plan, o); break;
    case PHYSICS_DISTANCE_2D: axis = joint2d_distance(plan, o, here, there); break;
    case PHYSICS_SPRING_2D: axis = joint2d_spring(plan, o, here, there); break;
    case PHYSICS_SLIDER_2D: axis = joint2d_slider(plan, o); break;
    case PHYSICS_WHEEL_2D: axis = joint2d_wheel(plan, o); break;
    default: axis = joint2d_friction(plan, o); break;
    }
    plan->collide = physics_number(o, "m_EnableCollision", 0) != 0;
    // Break Force and Break Torque: Box2D.Breakable, past which the package destroys the joint's entity after the step,
    // or turns the joint off for Break Action Disable (2). Ignore (0) and Callback Only (1) keep it, and say so: the
    // simulation calls no OnJointBreak2D
    const double break_force = physics_number(o, "m_BreakForce", INFINITY), break_torque = physics_number(o, "m_BreakTorque", INFINITY);
    if (isfinite(break_force) || isfinite(break_torque)) {
        const int action = (int)physics_number(o, "m_BreakAction", 3);
        if (action == 0 || action == 1) {
            joint2d_unsaid(plan, "Break Action Ignore and Callback Only never break it or call OnJointBreak2D");
        } else {
            if (isfinite(break_force)) joint_put(&plan->breakable, "breakForce", fmax(break_force, 0));
            if (isfinite(break_torque)) joint_put(&plan->breakable, "breakTorque", fmax(break_torque, 0));
            if (action == 2) joint_put_true(&plan->breakable, "disable");
        }
    }
    // Its own body's frame (Box2D's a): at the anchor, turned to its axis where it has one
    const double own = physics2d_frame_of(n).angle;
    joint2d_in_body(n, here, plan->anchor_a);
    plan->angle_a = isnan(axis) ? 0 : joint2d_angle(axis);
    const double turned = own + plan->angle_a; // The frame's turn in the world, as the game starts
    // The other (Box2D's b), on the connected body or the world's, turned as the first is as the game starts
    if (plan->connected) {
        joint2d_in_body(plan->connected, there, plan->anchor_b);
        plan->angle_b = joint2d_angle(turned - physics2d_frame_of(plan->connected).angle);
    } else {
        // The world: a static body of the joint's own entity, at the frame's place. One at the anchor is under the
        // object, turned as the object is in the world (Box2D.StartJointAtTransform), so its frame is the first's own
        // and a prefab spawned turned holds as it was made; one at a Connected Anchor in the world is unturned
        plan->transform = automatic;
        memcpy(plan->local, anchor, sizeof plan->local);
        memcpy(plan->world, there, sizeof plan->world);
        plan->angle_b = joint2d_angle(automatic ? turned - own : turned);
    }
}

// ---------------------------------------------------------------------------
// Said and written

// The 2D joints of an object, in the Inspector's order of each kind's
static int joint2d_list(const node *n, const owned ***out, physics_kind **kinds)
{
    *out = NULL;
    *kinds = NULL;
    int count = 0, capacity = 0, kind_capacity = 0;
    for (int k = PHYSICS_HINGE_2D; k <= PHYSICS_FRICTION_2D; k++) {
        const owned **all;
        const int found = physics_colliders(n, (physics_kind)k, &all);
        for (int i = 0; i < found; i++) {
            grow((void **)out, &capacity, count, sizeof **out);
            grow((void **)kinds, &kind_capacity, count, sizeof **kinds);
            (*out)[count] = all[i];
            (*kinds)[count++] = (physics_kind)k;
        }
        free((void *)all);
    }
    return count;
}

// What each 2D joint of `n` isn't joined by, or doesn't carry: at the object, once where the joint is the file's own.
// Nothing of an object whose Rigidbody2D isn't the simulation's (UnityOnlyPhysics, Simulated off): its joints join
// nothing, in Unity as here
static void physics2d_joints_unsaid(const emitter *e, const node *n)
{
    if (!physics2d_has_body(n)) return;
    const owned **all;
    physics_kind *kinds;
    const int count = joint2d_list(n, &all, &kinds);
    for (int i = 0; i < count; i++) {
        if (!physics_said_here(e, all[i])) continue;
        joint2d_plan plan;
        joint2d_plan_of(n, all[i], kinds[i], &plan);
        if (!plan.type && plan.why[0]) {
            // "a HingeJoint2D with <what>, so it isn't joined. <What to do>"
            const char *colon = strstr(plan.why, ": ");
            text what = {0}, why = {0};
            putf(&what, "a %s with ", physics_said_key(kinds[i]));
            put(&what, plan.why, colon ? (size_t)(colon - plan.why) : strlen(plan.why));
            putf(&why, "so it isn't joined%s%s", colon ? ". " : "", colon ? colon + 2 : "");
            physics_warn(e, n, what.s, why.s);
            free(what.s);
            free(why.s);
        } else if (plan.type && plan.unsaid.n) {
            char what[128];
            snprintf(what, sizeof what, "a %s with unsupported settings", physics_said_key(kinds[i]));
            text why = {0};
            putf(&why, "so in the simulation: %s. Change these, or add UnityOnlyPhysics to keep Unity's physics", plan.unsaid.s);
            physics_warn(e, n, what, why.s);
            free(why.s);
        }
        free(plan.settings.s);
        free(plan.unsaid.s);
        free(plan.breakable.s);
    }
    free((void *)all);
    free(kinds);
}

static void joint2d_put_vector(text *t, const char *name, const double v[2])
{
    if (v[0] == 0 && v[1] == 0) return;
    putf(t, "%s%s = ", t->n ? ", " : "", name);
    put_vector(t, "float2", 2, v);
}

// Each 2D joint of `n` the simulation joins, as an entity under `n`'s, named for its kind (`HingeJoint2D`, a second
// `HingeJoint2D_2`, where no entity under the object has the name already)
static void physics2d_joints_write(emitter *e, node *n, const int depth)
{
    const owned **all;
    physics_kind *kinds;
    const int count = joint2d_list(n, &all, &kinds);
    int seen[PHYSICS_KINDS] = {0};
    for (int i = 0; i < count; i++) {
        joint2d_plan plan;
        joint2d_plan_of(n, all[i], kinds[i], &plan);
        const int place = ++seen[kinds[i]];
        if (!plan.type || (plan.connected && !entity_here(e, plan.connected))) {
            free(plan.settings.s);
            free(plan.unsaid.s);
            free(plan.breakable.s);
            continue;
        }
        node **kids = NULL;
        int kid_count = 0, capacity = 0;
        collect(n, &kids, &kid_count, &capacity);
        char name[96];
        if (place == 1) snprintf(name, sizeof name, "%s", physics_keys[kinds[i]]);
        else snprintf(name, sizeof name, "%s_%d", physics_keys[kinds[i]], place);
        for (bool taken = true; taken;) {
            taken = false;
            for (int k = 0; k < kid_count; k++) taken |= kids[k]->emitted && strcmp(kids[k]->emitted, name) == 0;
            if (taken && strlen(name) + 2 < sizeof name) strcat(name, "_");
            else taken = false;
        }
        free(kids);
        char buffer[32];
        indent(&e->out, depth);
        putf(&e->out, "entity %s // %s's %s %s\n", name, n->name, physics_ordinal(place, buffer, sizeof buffer), physics_keys[kinds[i]]);
        indent(&e->out, depth);
        puts_(&e->out, "{\n");
        text joint = {0};
        puts_(&joint, "");
        char *a = joint_path(e, n);
        if (plan.connected) {
            char *b = joint_path(e, plan.connected);
            putf(&joint, "a = %s, b = %s", a, b);
            free(b);
        } else {
            // The world: this entity's own static body, where the anchor is as the object is made, or where the
            // Connected Anchor is in the world
            indent(&e->out, depth + 1);
            if (plan.transform) {
                puts_(&e->out, "offered Transform { localPosition = float3(");
                number(&e->out, plan.local[0]);
                puts_(&e->out, ", ");
                number(&e->out, plan.local[1]);
                puts_(&e->out, ", 0), localRotation = quaternion(0, 0, 0, 1), localScale = float3(1, 1, 1) };\n");
                indent(&e->out, depth + 1);
                puts_(&e->out, "Box2D.Body { type = Box2D.BodyType.Static };\n");
            } else {
                text body = {0};
                puts_(&body, "type = Box2D.BodyType.Static");
                joint2d_put_vector(&body, "position", plan.world);
                putf(&e->out, "Box2D.Body { %s };\n", body.s);
                free(body.s);
            }
            putf(&joint, "a = %s, b = this", a);
        }
        free(a);
        joint2d_put_vector(&joint, "anchorA", plan.anchor_a);
        joint2d_put_vector(&joint, "anchorB", plan.anchor_b);
        if (plan.angle_a != 0) joint_put(&joint, "angleA", plan.angle_a);
        if (plan.angle_b != 0) joint_put(&joint, "angleB", plan.angle_b);
        if (plan.off) puts_(&joint, ", enabled = false");
        if (plan.collide) joint_put_true(&joint, "collideConnected");
        indent(&e->out, depth + 1);
        putf(&e->out, "Box2D.Joint { %s };\n", joint.s);
        free(joint.s);
        indent(&e->out, depth + 1);
        if (plan.settings.n) putf(&e->out, "%s { %s };\n", plan.type, plan.settings.s);
        else putf(&e->out, "%s;\n", plan.type);
        if (plan.breakable.n) {
            indent(&e->out, depth + 1);
            putf(&e->out, "Box2D.Breakable { %s };\n", plan.breakable.s);
        }
        indent(&e->out, depth);
        puts_(&e->out, "}\n");
        free(plan.settings.s);
        free(plan.unsaid.s);
        free(plan.breakable.s);
    }
    free((void *)all);
    free(kinds);
}
