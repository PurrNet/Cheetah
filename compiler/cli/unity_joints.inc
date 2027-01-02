// Unity's joints as the Box3D package's: each FixedJoint, HingeJoint,
// SpringJoint, CharacterJoint and ConfigurableJoint on a simulated Rigidbody's object is an entity of its own under
// the object's, with the package's Joint and the one type's settings that does what Unity's does: a weld, a revolute
// joint, a distance joint, a spherical joint, and for a ConfigurableJoint the one its motions make (a weld, a
// revolute or spherical joint, a prismatic joint, a rope, or a filter alone).
//
// Box3D's joint joins body `a` to body `b`, each at a frame of its own (an anchor and a turn in the body's frame), and
// measures how `b`'s frame has turned and moved from `a`'s. Unity's joint is on the object whose body it moves, and
// measures how that body has turned from its connected body: so `b` is the joint's object and `a` its connected body,
// or the world. Each frame is where Unity's anchor is, turned so that its axes are what the type of Box3D's joint
// turns or slides along, and the two frames are one as the game starts, as Unity's are (the angle 0 where the bodies
// start). A joint to the world is to a static body of its own: the joint's entity, where the anchor is as the object
// is made (Auto Configure Connected Anchor) or at the Connected Anchor in the world.
//
// Where the game's simulated C# reads or sets what breaks a joint, or connects one to another body (the assembly's
// facts, Lowerer.Unity.Physics.Joints.Code.cs), every joint is made so the code finds it as it would one it made
// itself: measured, and with a static body of its own for the world (joints_read). Where it reaches a spring, each
// hinge and SpringJoint carries Unity's numbers of its spring too (UnityJointSprung), which the code reads and sets.
//
// A spring and a drive are the package's drive beside the joint (Box3D.JointDrive), which pulls by a stiffness and a
// damper with a most force as PhysX's do: Unity's numbers as they are, whatever the bodies weigh.
//
// Included by unity_assets.c after unity_physics.inc, whose reading and helpers it uses.

#define JOINT_LOCKED 0  // ConfigurableJointMotion, as a file has it
#define JOINT_LIMITED 1
#define JOINT_FREE 2
#define JOINT_MOST_ANGLE 178.2 // Box3D's limits on a turn, 0.99 of a half turn, in degrees
#define JOINT_LEAST_LENGTH 0.005 // A distance joint's least length (B3_LINEAR_SLOP): the package refuses one of 0
#define JOINT_MOST 1e12 // The most any number of the package's joints is (joint_float, packages/box3d/joints.inc): it
                        // refuses one past it, taking the joint away
#define JOINT_MOST_CONE 1.5707963 // A spherical joint's widest cone, a hair under 90 degrees: Box3D holds one to a quarter
                                  // turn (joint.c) and the package refuses one past it, taking the joint away

// An assembly's code reads or sets a joint's Break Force, Break Torque or what it holds ("jointsMeasured"): every joint
// is measured over the step (Box3D.Measured), one that never breaks with no limits, so `joint.currentForce` reads what
// it held. ...or sets a joint's Connected Body ("jointsReconnected"): every joint has a static body of its own, at its
// entity, which one connected to none is joined to the world by (the lowering's UnityJointConnect). ...or reads or
// sets a spring, or makes a SpringJoint ("jointsSprung"): every hinge and SpringJoint carries Unity's numbers of its
// spring (UnityJointSprung, the lowering's) and a drive to set them on. None where no code says so: a game whose code
// doesn't touch its joints bakes them as they are.
static void joints_read(const json *facts)
{
    const json *measured = json_get(facts, "jointsMeasured"), *reconnected = json_get(facts, "jointsReconnected");
    const json *sprung = json_get(facts, "jointsSprung"), *driven = json_get(facts, "jointsDriven");
    joints_measured = joints_measured || (measured && measured->kind == JSON_TRUE);
    joints_reconnected = joints_reconnected || (reconnected && reconnected->kind == JSON_TRUE);
    joints_sprung = joints_sprung || (sprung && sprung->kind == JSON_TRUE);
    joints_driven = joints_driven || (driven && driven->kind == JSON_TRUE);
}

// A joint, 3D's or 2D's (unity_joints2d.inc): several to an object, each read, its connected body a reference
static bool joint_kind(const int kind)
{
    return (kind >= PHYSICS_HINGE && kind <= PHYSICS_CONFIGURABLE) || (kind >= PHYSICS_HINGE_2D && kind <= PHYSICS_FRICTION_2D);
}

// What purr makes of one of Unity's joints
typedef struct joint_plan {
    const char *type;        // The package's component: "Box3D.RevoluteJoint"; NULL where it's not joined (`why`)
    text settings;           // That component's values
    text unsaid;             // What the simulation doesn't carry of it, each "Name: what it does instead", "; " apart
    char why[768];           // Why it's not joined, where it isn't
    const node *connected;   // The object of its connected body; NULL for the world
    bool transform;          // A joint to the world whose anchor is where the object's is as it's made
    double local[3];         // ...that anchor, in the object's space (its Transform's localPosition under the object)
    double world[3];         // A joint to the world with its anchor in the world: where it is
    double anchor_a[3], anchor_b[3], turn_a[4], turn_b[4];
    bool collide;            // Enable Collision
    double break_force;      // Break Force and Break Torque: not finite where it never breaks by it (NaN too, as Unity's)
    double break_torque;
    text drive;              // The package's drive beside it (Box3D.JointDrive): its spring's, or its drive's, numbers
    bool drives;             // ...which it has, with none of them set too
    text sprung;             // Its spring as Unity has it, UnityJointSprung's values, where the code reaches one (joints_read)
    text driven;             // A ConfigurableJoint's drives as Unity has them, UnityJointDriven's values, where the code reaches one
} joint_plan;

static void joint_put_vector(text *t, const char *name, const double v[3]);
static void joint_put_turn(text *t, const char *name, const double q[4]);

static void joint_plan_free(joint_plan *plan)
{
    free(plan->settings.s);
    free(plan->unsaid.s);
    free(plan->drive.s);
    free(plan->sprung.s);
    free(plan->driven.s);
}

static void joint_unsaid(joint_plan *plan, const char *item)
{
    putf(&plan->unsaid, "%s%s", plan->unsaid.n ? "; " : "", item);
}

static void joint_put(text *t, const char *name, const double v)
{
    putf(t, "%s%s = ", t->n ? ", " : "", name);
    number(t, v);
}

static void joint_put_true(text *t, const char *name)
{
    putf(t, "%s%s = true", t->n ? ", " : "", name);
}

static double joint_radians(const double degrees)
{
    return degrees * 3.14159265358979323846 / 180;
}

// A number of the package's joints from a scene's: Unity's default (none) for NaN, and JOINT_MOST at the most either
// way, an infinity's or a huge motor's
static double joint_most(const double x)
{
    return fabs(x) <= JOINT_MOST ? x : x > 0 ? JOINT_MOST : x < 0 ? -JOINT_MOST : 0;
}

// Degrees as Box3D's limits hold them, said where they don't
static double joint_held(joint_plan *plan, const double degrees, bool *said)
{
    if (fabs(degrees) <= JOINT_MOST_ANGLE) return joint_radians(degrees);
    if (!*said) joint_unsaid(plan, "limits are held at 178 degrees");
    *said = true;
    return joint_radians(degrees < 0 ? -JOINT_MOST_ANGLE : JOINT_MOST_ANGLE);
}

static double joint_length(const double v[3])
{
    return sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

static void joint_cross(const double a[3], const double b[3], double out[3])
{
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

static void joint_multiply(const double a[4], const double b[4], double out[4])
{
    const double q[4] = {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
                         a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
                         a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
                         a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
    memcpy(out, q, sizeof q);
}

// The rotation whose matrix has the columns x, y and z (a rotation's: each a unit, each square to the others)
static void joint_turn_of(const double x[3], const double y[3], const double z[3], double q[4])
{
    const double m00 = x[0], m11 = y[1], m22 = z[2];
    const double trace = m00 + m11 + m22;
    if (trace > 0) {
        const double s = sqrt(trace + 1) * 2;
        q[3] = s / 4;
        q[0] = (y[2] - z[1]) / s;
        q[1] = (z[0] - x[2]) / s;
        q[2] = (x[1] - y[0]) / s;
    } else if (m00 > m11 && m00 > m22) {
        const double s = sqrt(1 + m00 - m11 - m22) * 2;
        q[3] = (y[2] - z[1]) / s;
        q[0] = s / 4;
        q[1] = (y[0] + x[1]) / s;
        q[2] = (z[0] + x[2]) / s;
    } else if (m11 > m22) {
        const double s = sqrt(1 + m11 - m00 - m22) * 2;
        q[3] = (z[0] - x[2]) / s;
        q[0] = (y[0] + x[1]) / s;
        q[1] = s / 4;
        q[2] = (z[1] + y[2]) / s;
    } else {
        const double s = sqrt(1 + m22 - m00 - m11) * 2;
        q[3] = (x[1] - y[0]) / s;
        q[0] = (z[0] + x[2]) / s;
        q[1] = (z[1] + y[2]) / s;
        q[2] = s / 4;
    }
    physics_unit(q);
}

// Unity's joint axes in the object's space: x its Axis, y its secondary axis made square to x (a hinge's has none, and
// a secondary along the axis is none: then whichever of the object's y and z is furthest from the axis), z the two's
// cross product
static void joint_axes(const owned *o, const char *secondary, double x[3], double y[3], double z[3])
{
    if (!read_vector(o, "m_Axis", 3, x) || joint_length(x) < 1e-9) {
        x[0] = 1;
        x[1] = x[2] = 0;
    }
    const double lx = joint_length(x);
    for (int a = 0; a < 3; a++) x[a] /= lx;
    double s[3] = {0, 0, 0};
    if (secondary) read_vector(o, secondary, 3, s);
    double along = s[0] * x[0] + s[1] * x[1] + s[2] * x[2];
    for (int a = 0; a < 3; a++) y[a] = s[a] - along * x[a];
    if (joint_length(y) < 1e-6) {
        // None, or along the axis: the object's y, or its z where the axis is near its y
        s[0] = 0;
        s[1] = fabs(x[1]) < 0.9 ? 1 : 0;
        s[2] = 1 - s[1];
        along = s[1] * x[1] + s[2] * x[2];
        for (int a = 0; a < 3; a++) y[a] = s[a] - along * x[a];
    }
    const double ly = joint_length(y);
    for (int a = 0; a < 3; a++) y[a] /= ly;
    joint_cross(x, y, z);
}

// A point of the object `n`'s space (its anchor) in the world, and in the frame of the body of `body` (its position
// and turn, which a body has, not its scale)
static void joint_point(const node *n, const double local[3], double world[3])
{
    const physics_frame f = physics_frame_of(n);
    for (int i = 0; i < 3; i++) world[i] = f.p[i] + f.m[i][0] * local[0] + f.m[i][1] * local[1] + f.m[i][2] * local[2];
}

static void joint_in_body(const node *body, const double world[3], double out[3])
{
    const physics_frame f = physics_frame_of(body);
    double from[3], back[4];
    for (int i = 0; i < 3; i++) from[i] = world[i] - f.p[i];
    conjugate(f.turn, back);
    rotate(back, from, out);
    const double largest = fmax(fabs(out[0]), fmax(fabs(out[1]), fabs(out[2])));
    for (int a = 0; a < 3; a++) out[a] = fabs(out[a]) <= 5e-7 * largest ? 0 : physics_clean((float)out[a]);
}

// ---------------------------------------------------------------------------
// Springs

// Whether forces move a body: its Rigidbody's, where it isn't kinematic
static bool joint_moves(const node *body)
{
    const owned *rb = body ? physics_owned(body, PHYSICS_RIGIDBODY) : NULL;
    return rb && physics_number(rb, "m_IsKinematic", 0) == 0;
}

// Unity's spring (a stiffness and a damper) on the drive beside the joint, each none below 0 or where it isn't a number,
// and JOINT_MOST at the most. Said where neither body can be moved by it
static void joint_spring(joint_plan *plan, const node *n, const double stiffness, const double damper)
{
    if (!joint_moves(n) && !joint_moves(plan->connected)) {
        if (stiffness > 0) joint_unsaid(plan, "a spring between two bodies that forces can't move does nothing");
        return;
    }
    if (stiffness > 0) joint_put(&plan->drive, "stiffness", fmin(stiffness, JOINT_MOST));
    if (damper > 0) joint_put(&plan->drive, "damping", fmin(damper, JOINT_MOST));
}

// One of Unity's numbers of a spring, as UnityJointSprung holds it: none written where it's 0, its default, and a
// number that isn't one (NaN, an infinity) none, as the code's setters make one
static void joint_sprung_put(text *t, const char *name, const double v)
{
    // An infinity the largest float either way, as the code holds one (UnityJointKept); NaN Unity's default, none
    if (v != 0 && v == v) joint_put(t, name, fabs(v) <= 3.4028234663852886e38 ? v : v > 0 ? 3.4028234663852886e38 : -3.4028234663852886e38);
}

// ---------------------------------------------------------------------------
// Each kind

// A ConfigurableJoint's motions: how many of the three are `motion`
static int joint_motions(const int m[3], const int motion)
{
    return (m[0] == motion) + (m[1] == motion) + (m[2] == motion);
}

// The frames' axes, as which of Unity's joint axes (x its Axis, y its secondary, z the third) Box3D's frame's x, y and z
// are along: a revolute joint and a spherical one turn about their frame's z, a prismatic one slides along its x. YZX
// puts z on Unity's Axis (a hinge's), XYZ x on it (a slider's) and z on the third, ZXY z on the secondary and x on the third
typedef enum { JOINT_FRAME_NONE, JOINT_FRAME_YZX, JOINT_FRAME_XYZ, JOINT_FRAME_ZXY } joint_frame;

// The one of three motions that isn't Locked, where the other two are: -1 where that isn't so
static int joint_one_free(const int m[3])
{
    if (joint_motions(m, JOINT_LOCKED) != 2) return -1;
    return m[0] != JOINT_LOCKED ? 0 : m[1] != JOINT_LOCKED ? 1 : 2;
}

static void joint_limits_said(joint_plan *plan, const owned *o, const char *const *limits, const int count, const char *springs)
{
    bool bounce = false, soft = false;
    char key[96];
    for (int i = 0; i < count; i++) {
        snprintf(key, sizeof key, "%s.bounciness", limits[i]);
        bounce |= physics_number(o, key, 0) > 0;
    }
    if (springs) {
        snprintf(key, sizeof key, "%s.spring", springs);
        soft = physics_number(o, key, 0) > 0;
    }
    if (bounce) joint_unsaid(plan, "its limits' Bounciness is ignored");
    if (soft) joint_unsaid(plan, "its limits' spring is ignored");
}

static joint_frame joint_hinge(joint_plan *plan, const owned *o, const node *n)
{
    plan->type = "Box3D.RevoluteJoint";
    text *t = &plan->settings;
    bool held = false;
    if (physics_number(o, "m_UseLimits", 0) != 0) {
        joint_put_true(t, "enableLimit");
        joint_put(t, "lowerAngle", joint_held(plan, physics_number(o, "m_Limits.min", 0), &held));
        joint_put(t, "upperAngle", joint_held(plan, physics_number(o, "m_Limits.max", 0), &held));
        static const char *const limits[] = {"m_Limits"};
        joint_limits_said(plan, o, limits, 1, NULL);
    }
    if (physics_number(o, "m_UseMotor", 0) != 0) {
        joint_put_true(t, "enableMotor");
        joint_put(t, "motorSpeed", joint_most(joint_radians(physics_number(o, "m_Motor.targetVelocity", 0))));
        joint_put(t, "maxMotorTorque", joint_most(fmax(physics_number(o, "m_Motor.force", 0), 0)));
        if (physics_number(o, "m_Motor.freeSpin", 0) != 0) joint_unsaid(plan, "Free Spin is ignored, so its motor also brakes");
    }
    // Use Acceleration: Unity's spring (and not its motor) a stiffness of acceleration, as the drive has too
    const bool accelerated = physics_number(o, "m_UseAcceleration", 0) != 0;
    if (physics_number(o, "m_UseSpring", 0) != 0) {
        joint_spring(plan, n, physics_number(o, "m_Spring.spring", 0), physics_number(o, "m_Spring.damper", 0));
        const double target = physics_number(o, "m_Spring.targetPosition", 0);
        if (plan->drive.n && target != 0) joint_put(t, "targetAngle", joint_held(plan, target, &held));
        if (plan->drive.n && accelerated) joint_put_true(&plan->drive, "acceleration");
    }
    plan->drives = joints_sprung || plan->drive.n;
    if (joints_sprung) {
        // Unity's numbers of its spring, which the code reads and sets
        if (physics_number(o, "m_UseSpring", 0) != 0) joint_put_true(&plan->sprung, "use");
        joint_sprung_put(&plan->sprung, "spring", physics_number(o, "m_Spring.spring", 0));
        joint_sprung_put(&plan->sprung, "damper", physics_number(o, "m_Spring.damper", 0));
        joint_sprung_put(&plan->sprung, "targetPosition", physics_number(o, "m_Spring.targetPosition", 0));
        if (accelerated) joint_put_true(&plan->sprung, "acceleration");
    }
    return JOINT_FRAME_YZX;
}

static joint_frame joint_spring_joint(joint_plan *plan, const owned *o, const node *n)
{
    plan->type = "Box3D.DistanceJoint";
    text *t = &plan->settings;
    // PhysX's spring pulls where the anchors are further apart than Max Distance and its Tolerance (0.025 unless set),
    // by how much further, and pushes where they're nearer than Min Distance less the Tolerance: so a hung box rests
    // its weight's stretch and the Tolerance below. The package's drive pulls and pushes about one length, or pulls alone
    const double tolerance = fmax(physics_number(o, "m_Tolerance", 0.025), 0);
    const double high = fmax(physics_number(o, "m_MaxDistance", 0), 0) + tolerance;
    const double low = fmax(physics_number(o, "m_MinDistance", 0), 0) - tolerance;
    joint_put(t, "length", joint_most(fmax(high, JOINT_LEAST_LENGTH)));
    plan->drives = true;
    if (low < high) {
        joint_put(t, "upperSpringForce", 0);
        if (low > 0) joint_unsaid(plan, "Min Distance is ignored");
    }
    joint_spring(plan, n, physics_number(o, "m_Spring", 10), physics_number(o, "m_Damper", 0.2));
    if (joints_sprung) {
        // ...and Unity's numbers of it, which the code reads and sets
        joint_put_true(&plan->sprung, "use");
        joint_sprung_put(&plan->sprung, "spring", physics_number(o, "m_Spring", 10));
        joint_sprung_put(&plan->sprung, "damper", physics_number(o, "m_Damper", 0.2));
        joint_sprung_put(&plan->sprung, "minDistance", physics_number(o, "m_MinDistance", 0));
        joint_sprung_put(&plan->sprung, "maxDistance", physics_number(o, "m_MaxDistance", 0));
        joint_sprung_put(&plan->sprung, "tolerance", physics_number(o, "m_Tolerance", 0.025));
    }
    return JOINT_FRAME_NONE;
}

// A cone a spherical joint swings in, `degrees` from its axis any way: as far as that up to 90 degrees, the furthest
// Box3D's cone goes, and held to 90 past it, said; none at all for 180 and past, a swing Unity leaves free
static double joint_cone(joint_plan *plan, text *t, const double degrees)
{
    if (degrees >= 180) return 180;
    joint_put_true(t, "enableConeLimit");
    if (degrees <= 90) {
        joint_put(t, "coneAngle", fmin(joint_radians(degrees), JOINT_MOST_CONE));
        return degrees;
    }
    joint_put(t, "coneAngle", JOINT_MOST_CONE);
    joint_unsaid(plan, "its swing is held at 90 degrees");
    return 90;
}

static joint_frame joint_character(joint_plan *plan, const owned *o)
{
    plan->type = "Box3D.SphericalJoint";
    text *t = &plan->settings;
    bool held = false;
    const double one = fabs(physics_number(o, "m_Swing1Limit.limit", 40)), two = fabs(physics_number(o, "m_Swing2Limit.limit", 40));
    // Unity's swing limits go to 177 degrees: a cone that far is held to 90 (joint_cone)
    const double cone = joint_cone(plan, t, fmin(fmax(one, two), 177));
    if (fabs(one - two) > 1e-3) {
        char said[160];
        snprintf(said, sizeof said, "it swings up to %.4g degrees in every direction, not by separate Swing 1 and Swing 2 Limits", cone);
        joint_unsaid(plan, said);
    }
    joint_put_true(t, "enableTwistLimit");
    joint_put(t, "lowerTwistAngle", joint_held(plan, physics_number(o, "m_LowTwistLimit.limit", -20), &held));
    joint_put(t, "upperTwistAngle", joint_held(plan, physics_number(o, "m_HighTwistLimit.limit", 70), &held));
    static const char *const limits[] = {"m_LowTwistLimit", "m_HighTwistLimit", "m_Swing1Limit", "m_Swing2Limit"};
    joint_limits_said(plan, o, limits, 4, NULL);
    char key[64];
    bool soft = false;
    for (int i = 0; i < 2; i++) {
        snprintf(key, sizeof key, "%s.spring", i ? "m_SwingLimitSpring" : "m_TwistLimitSpring");
        soft |= physics_number(o, key, 0) > 0;
    }
    if (soft) joint_unsaid(plan, "its limits' spring is ignored");
    return JOINT_FRAME_YZX;
}

// ---------------------------------------------------------------------------
// A ConfigurableJoint's drives

// Unity's targets as Box3D's joint measures them, the turn and place of its `b` (the joint's object) from its `a` (its
// connected body): measured in Unity 6000.0, PhysX drives the connected body to the
// target from the object, the other way, so each target and target velocity is turned about; with Swap Bodies the
// object to it, as it is
#define JOINT_DRIVE_SENSE (-1.0)
#define JOINT_DRIVE_SWAPPED 1.0
#define JOINT_MOST_FLOAT 3.4028234663852886e38
#define JOINT_MOST_TARGET 1e6 // A target's part, meters or radians (a second), past which it's held: the lowering's too

// One of its JointDrives (m_XDrive and the others): its spring and damper, its Maximum Force, and Use Acceleration,
// each none below 0 or where it isn't a number, as the lowering's UnityDriveOf holds the code's
typedef struct joint_drive {
    double spring, damper, most;
    bool acceleration;
} joint_drive;

static double joint_drive_amount(const double x)
{
    return x > 0 ? fmin(x, JOINT_MOST_FLOAT) : 0;
}

static joint_drive joint_drive_of(const owned *o, const char *name)
{
    char key[64];
    joint_drive d;
    snprintf(key, sizeof key, "%s.positionSpring", name);
    d.spring = joint_drive_amount(physics_number(o, key, 0));
    snprintf(key, sizeof key, "%s.positionDamper", name);
    d.damper = joint_drive_amount(physics_number(o, key, 0));
    snprintf(key, sizeof key, "%s.maximumForce", name);
    d.most = joint_drive_amount(physics_number(o, key, JOINT_MOST_FLOAT));
    snprintf(key, sizeof key, "%s.useAcceleration", name);
    d.acceleration = physics_number(o, key, 0) != 0;
    return d;
}

// A part of a target as the lowering holds one (UnityDriveNumber): NaN none, and none past a million either way
static double joint_drive_number(const double x)
{
    return fabs(x) <= JOINT_MOST_TARGET ? x : x > 0 ? JOINT_MOST_TARGET : x < 0 ? -JOINT_MOST_TARGET : 0;
}

// Target Rotation, the unit turn (the identity for one that isn't), as the lowering's UnityDriveTurn
static void joint_drive_turn(const owned *o, double q[4])
{
    q[0] = q[1] = q[2] = 0;
    q[3] = 1;
    static const char *const parts[] = {"m_TargetRotation.x", "m_TargetRotation.y", "m_TargetRotation.z", "m_TargetRotation.w"};
    double v[4], most = 0;
    for (int a = 0; a < 4; a++) {
        v[a] = physics_number(o, parts[a], a == 3 ? 1 : 0);
        most = fmax(most, fabs(v[a]));
    }
    if (!(most > 0 && most <= JOINT_MOST_FLOAT)) return;
    double length = 0;
    for (int a = 0; a < 4; a++) length += (v[a] / most) * (v[a] / most);
    length = sqrt(length);
    for (int a = 0; a < 4; a++) q[a] = v[a] / most / length;
}

static void joint_drive_vector(const owned *o, const char *name, double v[3])
{
    read_vector(o, name, 3, v);
    for (int a = 0; a < 3; a++) v[a] = joint_drive_number(v[a]);
}

// A drive's spring, damper and most force on the package's drive beside the joint, its `twist` a ball joint's about its
// axis. False where it doesn't drive: none of either, or a Maximum Force of none, as Unity's
static bool joint_drive_put(joint_plan *plan, const joint_drive d, const bool twist)
{
    text *t = &plan->drive;
    if (d.most <= 0 || (d.spring <= 0 && d.damper <= 0)) return false;
    if (d.spring > 0) joint_put(t, twist ? "twistStiffness" : "stiffness", fmin(d.spring, JOINT_MOST));
    if (d.damper > 0) joint_put(t, twist ? "twistDamping" : "damping", fmin(d.damper, JOINT_MOST));
    if (d.most < JOINT_MOST) joint_put(t, twist ? "twistMaxForce" : "maxForce", d.most);
    return true;
}

// Use Acceleration of the drives put: the spring's and the damper's of acceleration, and their most of force even so
static void joint_drive_accelerated(joint_plan *plan, const double most)
{
    joint_put_true(&plan->drive, "acceleration");
    if (most < JOINT_MOST) joint_put_true(&plan->drive, "forceLimit");
}

// The angle a unit turn makes about axis `axis` (its twist about it), from -pi to pi
static double joint_twist(const double q[4], const int axis)
{
    const double sign = q[3] < 0 ? -1 : 1;
    return 2 * atan2(sign * q[axis], sign * q[3]);
}

// The ConfigurableJoint's drive on a hinge about its axis `a` (0 Unity's X, its Axis; 1 Y; 2 Z), a slider along `a`, or
// a ball joint, on the package's drive beside it: toward its target (Target Rotation's turn about the hinge's axis,
// Target Position along the slider's, the ball's Target Rotation) and toward Target Angular Velocity or Target Velocity.
// Unity's drives of what the joint holds still do nothing, as in Unity. False where nothing drives it
static bool joint_drives(joint_plan *plan, const owned *o, const char *form, const int a)
{
    const bool slerp = physics_number(o, "m_RotationDriveMode", 0) == 1;
    const double sense = physics_number(o, "m_SwapBodies", 0) != 0 ? JOINT_DRIVE_SWAPPED : JOINT_DRIVE_SENSE;
    text *t = &plan->settings;
    double q[4], spin[3];
    joint_drive_turn(o, q);
    for (int i = 0; i < 3; i++) q[i] *= sense; // Its inverse, where it's turned about
    joint_drive_vector(o, "m_TargetAngularVelocity", spin);
    for (int i = 0; i < 3; i++) spin[i] *= sense;
    plan->drives = joints_driven;
    if (strcmp(form, "ball") != 0) {
        const bool slides = strcmp(form, "slider") == 0;
        static const char *const drives[] = {"m_XDrive", "m_YDrive", "m_ZDrive"};
        const joint_drive d = joint_drive_of(o, slides ? drives[a] : slerp ? "m_SlerpDrive" : a == 0 ? "m_AngularXDrive" : "m_AngularYZDrive");
        double target = joint_twist(q, a), speed = spin[a];
        if (slides) {
            double place[3], moving[3];
            joint_drive_vector(o, "m_TargetPosition", place);
            joint_drive_vector(o, "m_TargetVelocity", moving);
            target = sense * place[a];
            speed = sense * moving[a];
        }
        if (!joint_drive_put(plan, d, false)) return false;
        plan->drives = true;
        if (d.spring > 0 && target != 0) joint_put(t, slides ? "targetTranslation" : "targetAngle", target);
        if (d.damper > 0 && speed != 0) joint_put(&plan->drive, "speed", speed);
        if (d.acceleration) joint_drive_accelerated(plan, d.most);
        return true;
    }
    // A ball: Box3D's frame's x, y and z along Unity's joint y, z and x (JOINT_FRAME_YZX), so Angular X Drive is of its
    // twist and Angular YZ Drive of its swing
    const joint_drive swing = joint_drive_of(o, slerp ? "m_SlerpDrive" : "m_AngularYZDrive"), twist = slerp ? swing : joint_drive_of(o, "m_AngularXDrive");
    const bool swings = joint_drive_put(plan, swing, false), twists = joint_drive_put(plan, twist, true);
    if (!swings && !twists) return false;
    plan->drives = true;
    if ((swings && swing.spring > 0) || (twists && twist.spring > 0)) {
        const double target[4] = {q[1], q[2], q[0], q[3]};
        joint_put_turn(t, "targetRotation", target);
    }
    const double velocity[3] = {spin[1], spin[2], spin[0]};
    if ((swings && swing.damper > 0) || (twists && twist.damper > 0)) joint_put_vector(&plan->drive, "velocity", velocity);
    if (swings && twists && swing.acceleration != twist.acceleration)
        joint_unsaid(plan, "Use Acceleration of Angular YZ Drive is Angular X Drive's too");
    if (swings ? swing.acceleration : twist.acceleration)
        joint_drive_accelerated(plan, fmin(swings ? swing.most : JOINT_MOST, twists ? twist.most : JOINT_MOST));
    return true;
}

// Unity's numbers of its drives, as UnityJointDriven holds them (the lowering's), where the code reaches a drive
// (joints_read): which axis it turns about or slides along and its Swap Bodies with them
static void joint_driven_put(joint_plan *plan, const owned *o, const int axis)
{
    text *t = &plan->driven;
    if (physics_number(o, "m_RotationDriveMode", 0) == 1) putf(t, "%smode = 1", t->n ? ", " : "");
    static const char *const drives[] = {"m_XDrive", "m_YDrive", "m_ZDrive", "m_AngularXDrive", "m_AngularYZDrive", "m_SlerpDrive"};
    static const char *const fields[] = {"xDrive", "yDrive", "zDrive", "angularXDrive", "angularYZDrive", "slerpDrive"};
    for (int i = 0; i < 6; i++) {
        const joint_drive d = joint_drive_of(o, drives[i]);
        text drive = {0};
        puts_(&drive, "");
        // ...each where it isn't Unity's default, which UnityJointDriven's is: none of it but a Maximum Force of the
        // largest float (the Inspector's 3.4028233e+38, a float short of it, the same to the simulation)
        const bool most = d.most >= 3.4e38;
        if (d.spring == 0 && d.damper == 0 && most && !d.acceleration) continue;
        if (d.spring != 0) joint_put(&drive, "positionSpring", d.spring);
        if (d.damper != 0) joint_put(&drive, "positionDamper", d.damper);
        joint_put(&drive, "maximumForce", most ? JOINT_MOST_FLOAT : d.most);
        if (d.acceleration) joint_put_true(&drive, "useAcceleration");
        putf(t, "%s%s = UnityJointDrive { %s }", t->n ? ", " : "", fields[i], drive.s);
        free(drive.s);
    }
    double v[3], q[4];
    joint_drive_vector(o, "m_TargetPosition", v);
    joint_put_vector(t, "targetPosition", v);
    joint_drive_vector(o, "m_TargetVelocity", v);
    joint_put_vector(t, "targetVelocity", v);
    joint_drive_turn(o, q);
    if (q[0] != 0 || q[1] != 0 || q[2] != 0) {
        putf(t, "%stargetRotation = quaternion(", t->n ? ", " : "");
        for (int a = 0; a < 4; a++) {
            if (a) puts_(t, ", ");
            number(t, q[a]);
        }
        puts_(t, ")");
    }
    joint_drive_vector(o, "m_TargetAngularVelocity", v);
    joint_put_vector(t, "targetAngularVelocity", v);
    if (axis != 0) joint_put(t, "axis", axis);
    if (physics_number(o, "m_SwapBodies", 0) != 0) joint_put_true(t, "swapped");
}

static joint_frame joint_configurable(joint_plan *plan, const owned *o)
{
    static const char *const linear_keys[] = {"m_XMotion", "m_YMotion", "m_ZMotion"};
    static const char *const angular_keys[] = {"m_AngularXMotion", "m_AngularYMotion", "m_AngularZMotion"};
    int linear[3], angular[3];
    for (int a = 0; a < 3; a++) {
        linear[a] = (int)physics_number(o, linear_keys[a], JOINT_FREE);
        angular[a] = (int)physics_number(o, angular_keys[a], JOINT_FREE);
    }
    text *t = &plan->settings;
    bool held = false;
    const double limit = fabs(physics_number(o, "m_LinearLimit.limit", 0));
    joint_frame frame = JOINT_FRAME_NONE;
    const char *form = "weld"; // What it's joined as, which its drives drive (joint_drives) or don't
    int axis = 0;
    if (joint_motions(linear, JOINT_LOCKED) == 3 && joint_motions(angular, JOINT_LOCKED) == 3) {
        plan->type = "Box3D.WeldJoint";
    } else if (joint_motions(linear, JOINT_LOCKED) == 3 && joint_one_free(angular) >= 0) {
        // A hinge about the one angular axis that isn't Locked, its frame's z: Angular X between its Low and High
        // Limits, Angular Y or Z as far as its Limit either way
        static const joint_frame about[] = {JOINT_FRAME_YZX, JOINT_FRAME_ZXY, JOINT_FRAME_XYZ};
        const int a = joint_one_free(angular);
        plan->type = "Box3D.RevoluteJoint";
        frame = about[a];
        form = "hinge";
        axis = a;
        if (angular[a] == JOINT_LIMITED) {
            joint_put_true(t, "enableLimit");
            if (a == 0) {
                joint_put(t, "lowerAngle", joint_held(plan, physics_number(o, "m_LowAngularXLimit.limit", 0), &held));
                joint_put(t, "upperAngle", joint_held(plan, physics_number(o, "m_HighAngularXLimit.limit", 0), &held));
            } else {
                const double swing = fabs(physics_number(o, a == 1 ? "m_AngularYLimit.limit" : "m_AngularZLimit.limit", 0));
                joint_put(t, "lowerAngle", joint_held(plan, -swing, &held));
                joint_put(t, "upperAngle", joint_held(plan, swing, &held));
            }
        }
    } else if (joint_motions(linear, JOINT_LOCKED) == 3) {
        plan->type = "Box3D.SphericalJoint";
        frame = JOINT_FRAME_YZX;
        form = "ball";
        if (angular[1] != JOINT_FREE || angular[2] != JOINT_FREE) {
            // A cone about the axis as far as the further of Y and Z goes (a locked one goes none)
            const double y = angular[1] == JOINT_LIMITED ? fabs(physics_number(o, "m_AngularYLimit.limit", 0)) : angular[1] == JOINT_FREE ? 180 : 0;
            const double z = angular[2] == JOINT_LIMITED ? fabs(physics_number(o, "m_AngularZLimit.limit", 0)) : angular[2] == JOINT_FREE ? 180 : 0;
            const double cone = joint_cone(plan, t, fmin(fmax(y, z), 180));
            if (fabs(y - z) > 1e-3) {
                char said[160];
                snprintf(said, sizeof said, "it swings up to %.4g degrees in every direction, not by separate Angular Y and Z Motion", cone);
                joint_unsaid(plan, said);
            }
        }
        if (angular[0] != JOINT_FREE) {
            joint_put_true(t, "enableTwistLimit");
            if (angular[0] == JOINT_LIMITED) {
                joint_put(t, "lowerTwistAngle", joint_held(plan, physics_number(o, "m_LowAngularXLimit.limit", 0), &held));
                joint_put(t, "upperTwistAngle", joint_held(plan, physics_number(o, "m_HighAngularXLimit.limit", 0), &held));
            }
        }
    } else if (joint_motions(angular, JOINT_LOCKED) == 3 && joint_one_free(linear) >= 0) {
        // A slider along the one linear axis that isn't Locked, its frame's x
        static const joint_frame along[] = {JOINT_FRAME_XYZ, JOINT_FRAME_YZX, JOINT_FRAME_ZXY};
        const int a = joint_one_free(linear);
        plan->type = "Box3D.PrismaticJoint";
        frame = along[a];
        form = "slider";
        axis = a;
        if (linear[a] == JOINT_LIMITED) {
            joint_put_true(t, "enableLimit");
            joint_put(t, "lowerTranslation", -limit);
            joint_put(t, "upperTranslation", limit);
        }
    } else if (joint_motions(linear, JOINT_LIMITED) == 3 && joint_motions(angular, JOINT_FREE) == 3) {
        // A rope: no further apart than Limit, and slack nearer
        plan->type = "Box3D.DistanceJoint";
        form = "rope";
        joint_put(t, "length", fmax(limit, JOINT_LEAST_LENGTH));
        joint_put_true(t, "enableSpring");
        joint_put_true(t, "enableLimit");
        joint_put(t, "maxLength", limit);
    } else if (joint_motions(linear, JOINT_FREE) == 3 && joint_motions(angular, JOINT_FREE) == 3) {
        // Nothing held: the two bodies only pass through each other, where Enable Collision is off
        if (physics_number(o, "m_EnableCollision", 0) != 0) {
            plan->type = NULL; // Nothing to join, as in Unity: nothing said (no `why`)
            return JOINT_FRAME_NONE;
        }
        plan->type = "Box3D.FilterJoint";
        form = "joint that holds nothing";
    } else {
        // Said with its own motions, and the ones joined (the lowering refuses its members in code with the same words,
        // ConfigurableJoins)
        static const char *const names[] = {"Locked", "Limited", "Free"};
#define JOINT_MOTION(m) ((m) >= JOINT_LOCKED && (m) <= JOINT_FREE ? names[(m)] : "of a kind Unity doesn't have")
        plan->type = NULL;
        snprintf(plan->why, sizeof plan->why,
                 "unsupported motions (X %s, Y %s, Z %s, Angular X %s, Angular Y %s, Angular Z %s): Use a weld (all Locked), "
                 "hinge (all Locked but one angular), ball joint (linear Locked), slider (all Locked but one linear), rope "
                 "(linear Limited, angular Free) or all Free, or add UnityOnlyPhysics to keep Unity's physics",
                 JOINT_MOTION(linear[0]), JOINT_MOTION(linear[1]), JOINT_MOTION(linear[2]), JOINT_MOTION(angular[0]),
                 JOINT_MOTION(angular[1]), JOINT_MOTION(angular[2]));
#undef JOINT_MOTION
        return JOINT_FRAME_NONE;
    }
    static const char *const limits[] = {"m_LinearLimit", "m_LowAngularXLimit", "m_HighAngularXLimit", "m_AngularYLimit", "m_AngularZLimit"};
    joint_limits_said(plan, o, limits, 5, NULL);
    static const char *const springs[] = {"m_LinearLimitSpring.spring", "m_AngularXLimitSpring.spring", "m_AngularYZLimitSpring.spring"};
    bool soft = false;
    for (int i = 0; i < 3; i++) soft |= physics_number(o, springs[i], 0) > 0;
    if (soft) joint_unsaid(plan, "its limits' spring is ignored");
    // Its drives, on a hinge, a slider or a ball joint (joint_drives); on any other, said where one would drive it
    static const char *const drives[] = {"m_XDrive", "m_YDrive", "m_ZDrive", "m_AngularXDrive", "m_AngularYZDrive", "m_SlerpDrive"};
    bool driven = false;
    if (strcmp(form, "hinge") == 0 || strcmp(form, "slider") == 0 || strcmp(form, "ball") == 0) {
        driven = joint_drives(plan, o, form, axis);
    } else {
        char key[64];
        for (int i = 0; i < 6; i++) {
            snprintf(key, sizeof key, "%s.positionSpring", drives[i]);
            bool pushes = physics_number(o, key, 0) > 0;
            snprintf(key, sizeof key, "%s.positionDamper", drives[i]);
            pushes = pushes || physics_number(o, key, 0) > 0;
            snprintf(key, sizeof key, "%s.maximumForce", drives[i]);
            driven = driven || (pushes && physics_number(o, key, JOINT_MOST_FLOAT) > 0);
        }
        if (driven) {
            char said[256];
            snprintf(said, sizeof said, "its drives are ignored, because its motions make it a %s and only a hinge, slider or ball "
                                        "joint can have drives", form);
            joint_unsaid(plan, said);
        }
    }
    if (joints_driven) joint_driven_put(plan, o, axis);
    // Swap Bodies turns its drives about (joint_drives), and nothing else the simulation carries
    if (physics_number(o, "m_SwapBodies", 0) != 0 && !driven) joint_unsaid(plan, "Swap Bodies is ignored");
    // Configured In World Space moves its drives' targets alone (Unity's manual), which it doesn't carry: said with them
    if (driven && physics_number(o, "m_ConfiguredInWorldSpace", 0) != 0)
        joint_unsaid(plan, "Configured In World Space is ignored, so its drives' targets use the joint's own axes");
    return frame;
}

// The connected body's object, as a joint's reference names it: NULL for the world. False, with `why`, for a reference
// the simulation can't join to
static bool joint_connected(const node *n, const owned *o, joint_plan *plan)
{
    const char *at = get_flat(o, "m_ConnectedBody");
    const long k = at && at[0] == '@' ? strtol(at + 1, NULL, 10) : -1;
    const reference *r = k >= 0 && k < o->ref_count ? &o->refs[k] : NULL;
    plan->connected = NULL;
    if (!r || !r->object) return true; // None: the world
    const node *c = r->target;
    if (!c) {
        snprintf(plan->why, sizeof plan->why, "a Connected Body that isn't in this file: Connect it to a PurrRigidbody in the "
                                              "same scene or prefab");
        return false;
    }
    if (c == n) {
        snprintf(plan->why, sizeof plan->why, "its own PurrRigidbody as its Connected Body: Connect it to another one, or to "
                                              "none for the world");
        return false;
    }
    if (physics_unity_only(c)) {
        snprintf(plan->why, sizeof plan->why, "a Connected Body, %s, that has UnityOnlyPhysics: Add UnityOnlyPhysics to this "
                                              "object too, or remove it from %s", c->name, c->name);
        return false;
    }
    bool active = true;
    for (const node *up = c; up; up = up->parent) active = active && up->active;
    if (!active || !physics_owned(c, PHYSICS_RIGIDBODY)) {
        snprintf(plan->why, sizeof plan->why, "a Connected Body, %s, that's inactive: Activate it or connect another one",
                 c->name);
        return false;
    }
    plan->connected = c;
    return true;
}

// The plan of the joint `o` of `kind` on `n`, whose Rigidbody the joint moves. The caller frees its texts.
static void joint_plan_of(const node *n, const owned *o, const physics_kind kind, joint_plan *plan)
{
    memset(plan, 0, sizeof *plan);
    puts_(&plan->settings, "");
    puts_(&plan->unsaid, "");
    puts_(&plan->drive, "");
    puts_(&plan->sprung, "");
    puts_(&plan->driven, "");
    if (!joint_connected(n, o, plan)) return;
    joint_frame frame = JOINT_FRAME_NONE;
    const char *secondary = NULL;
    switch (kind) {
    case PHYSICS_FIXED: plan->type = "Box3D.WeldJoint"; break;
    case PHYSICS_HINGE: frame = joint_hinge(plan, o, n); break;
    case PHYSICS_SPRING: frame = joint_spring_joint(plan, o, n); break;
    case PHYSICS_CHARACTER_JOINT:
        frame = joint_character(plan, o);
        secondary = "m_SwingAxis";
        break;
    default:
        frame = joint_configurable(plan, o);
        secondary = "m_SecondaryAxis";
        break;
    }
    if (!plan->type) return;
    plan->collide = physics_number(o, "m_EnableCollision", 0) != 0;
    // Break Force and Break Torque: the package's Measured breaks the joint once the force or the torque it held over a
    // step is longer
    plan->break_force = physics_number(o, "m_BreakForce", INFINITY);
    plan->break_torque = physics_number(o, "m_BreakTorque", INFINITY);
    if (physics_number(o, "m_MassScale", 1) != 1 || physics_number(o, "m_ConnectedMassScale", 1) != 1)
        joint_unsaid(plan, "Mass Scale and Connected Mass Scale are ignored");
    // Its own frame, on the object's body (Box3D's b): at its anchor (a FixedJoint has none: the object's place), its
    // axes the type's
    double anchor[3] = {0, 0, 0};
    if (kind != PHYSICS_FIXED) read_vector(o, "m_Anchor", 3, anchor);
    double world[3];
    joint_point(n, anchor, world);
    joint_in_body(n, world, plan->anchor_b);
    plan->turn_b[0] = plan->turn_b[1] = plan->turn_b[2] = 0;
    plan->turn_b[3] = 1;
    if (frame != JOINT_FRAME_NONE) {
        double x[3], y[3], z[3];
        joint_axes(o, secondary, x, y, z);
        if (frame == JOINT_FRAME_YZX) joint_turn_of(y, z, x, plan->turn_b); // Box3D's x, y and z along Unity's y, z and x
        else if (frame == JOINT_FRAME_ZXY) joint_turn_of(z, x, y, plan->turn_b); // ...along Unity's z, x and y
        else joint_turn_of(x, y, z, plan->turn_b);
    }
    const physics_frame f = physics_frame_of(n);
    double turned[4];
    joint_multiply(f.turn, plan->turn_b, turned); // The frame's turn in the world, as the game starts
    // The other frame, on the connected body (Box3D's a), where this one is and turned as it is as the game starts: at
    // the anchor's place (Auto Configure Connected Anchor), or at the Connected Anchor, in the connected body's space
    const bool automatic = physics_number(o, "m_AutoConfigureConnectedAnchor", 1) != 0 || kind == PHYSICS_FIXED;
    double connected[3];
    read_vector(o, "m_ConnectedAnchor", 3, connected);
    if (plan->connected) {
        double at[3];
        if (automatic) memcpy(at, world, sizeof at);
        else joint_point(plan->connected, connected, at);
        joint_in_body(plan->connected, at, plan->anchor_a);
        const physics_frame fc = physics_frame_of(plan->connected);
        double back[4];
        conjugate(fc.turn, back);
        joint_multiply(back, turned, plan->turn_a);
    } else {
        // The world: a static body of the joint's own entity, at the frame's place, unturned
        plan->transform = automatic;
        memcpy(plan->local, anchor, sizeof plan->local);
        if (kind == PHYSICS_FIXED) plan->local[0] = plan->local[1] = plan->local[2] = 0;
        memcpy(plan->world, connected, sizeof plan->world);
        memcpy(plan->turn_a, turned, sizeof plan->turn_a);
    }
    physics_unit(plan->turn_a);
}

// ---------------------------------------------------------------------------
// Said and written

// The joints of an object, in the Inspector's order, each kind's
static int joint_list(const node *n, const owned ***out, physics_kind **kinds)
{
    *out = NULL;
    *kinds = NULL;
    int count = 0, capacity = 0, kind_capacity = 0;
    for (int k = PHYSICS_HINGE; k <= PHYSICS_CONFIGURABLE; k++) {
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

// What each joint of `n` that's said here isn't joined by, or doesn't carry: at the object, once where the joint is the
// file's own
static void physics_joints_unsaid(const emitter *e, const node *n)
{
    // Its own physics Unity's (UnityOnlyPhysics), or none of it simulated; or no Rigidbody, which Unity's joints
    // require and no editor saves one without: nothing is joined (physics_write), and nothing said
    if (!physics_entity(n) || !physics_owned(n, PHYSICS_RIGIDBODY)) return;
    const owned **all;
    physics_kind *kinds;
    const int count = joint_list(n, &all, &kinds);
    for (int i = 0; i < count; i++) {
        if (!physics_said_here(e, all[i])) continue;
        joint_plan plan;
        joint_plan_of(n, all[i], kinds[i], &plan);
        if (!plan.type && plan.why[0]) {
            // "a HingeJoint with <what>, so it isn't joined. <What to do>"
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
        joint_plan_free(&plan);
    }
    free((void *)all);
    free(kinds);
}

static void joint_put_vector(text *t, const char *name, const double v[3])
{
    if (v[0] == 0 && v[1] == 0 && v[2] == 0) return;
    putf(t, "%s%s = ", t->n ? ", " : "", name);
    put_vector(t, "float3", 3, v);
}

static void joint_put_turn(text *t, const char *name, const double q[4])
{
    text turn = {0};
    puts_(&turn, "");
    physics_put_turn(&turn, name, q);
    if (turn.n) putf(t, "%s%s", t->n ? ", " : "", turn.s);
    free(turn.s);
}

// The entity of a reference to `target` from an entity under `from`'s: its path from the asset's root, or the root
static char *joint_path(const emitter *e, const node *target)
{
    if (target == e->root) return dup("this.root");
    char *path = path_to(e, target);
    return path ? path : dup("default");
}

// Each joint of `n` the simulation joins, as an entity under `n`'s, named for its kind (`HingeJoint`, a second
// `HingeJoint_2`, where no entity under the object has the name already)
static void physics_joints_write(emitter *e, node *n, const int depth)
{
    const owned **all;
    physics_kind *kinds;
    const int count = joint_list(n, &all, &kinds);
    int seen[PHYSICS_KINDS] = {0};
    for (int i = 0; i < count; i++) {
        joint_plan plan;
        joint_plan_of(n, all[i], kinds[i], &plan);
        const int place = ++seen[kinds[i]];
        if (!plan.type || (plan.connected && !entity_here(e, plan.connected))) {
            joint_plan_free(&plan);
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
        char *b = joint_path(e, n);
        if (plan.connected) {
            char *a = joint_path(e, plan.connected);
            putf(&joint, "a = %s, b = %s", a, b);
            free(a);
            // ...with the static body the code joins it to the world by, where it connects joints elsewhere (joints_read)
            if (joints_reconnected) {
                indent(&e->out, depth + 1);
                puts_(&e->out, "Box3D.Body { type = Box3D.BodyType.Static };\n");
            }
        } else {
            // The world: this entity's own static body, where the anchor is as the object is made, or where the
            // Connected Anchor is in the world
            indent(&e->out, depth + 1);
            if (plan.transform) {
                puts_(&e->out, "offered Transform { localPosition = ");
                put_vector(&e->out, "float3", 3, plan.local);
                puts_(&e->out, ", localRotation = quaternion(0, 0, 0, 1), localScale = float3(1, 1, 1) };\n");
                indent(&e->out, depth + 1);
                puts_(&e->out, "Box3D.Body { type = Box3D.BodyType.Static };\n");
            } else {
                text body = {0};
                puts_(&body, "type = Box3D.BodyType.Static");
                joint_put_vector(&body, "position", plan.world);
                putf(&e->out, "Box3D.Body { %s };\n", body.s);
                free(body.s);
            }
            putf(&joint, "a = this, b = %s", b);
        }
        free(b);
        joint_put_vector(&joint, "anchorA", plan.anchor_a);
        joint_put_vector(&joint, "anchorB", plan.anchor_b);
        joint_put_turn(&joint, "rotationA", plan.turn_a);
        joint_put_turn(&joint, "rotationB", plan.turn_b);
        if (plan.collide) joint_put_true(&joint, "collideConnected");
        indent(&e->out, depth + 1);
        putf(&e->out, "Box3D.Joint { %s };\n", joint.s);
        free(joint.s);
        indent(&e->out, depth + 1);
        if (plan.settings.n) putf(&e->out, "%s { %s };\n", plan.type, plan.settings.s);
        else putf(&e->out, "%s;\n", plan.type);
        if (plan.drives) {
            indent(&e->out, depth + 1);
            if (plan.drive.n) putf(&e->out, "Box3D.JointDrive { %s };\n", plan.drive.s);
            else puts_(&e->out, "Box3D.JointDrive;\n");
        }
        // A finite Break Force or Break Torque: measured over the step and broken past it (Box3D.Measured). A joint
        // that never breaks has none, and its step measures nothing
        text breaks = {0};
        puts_(&breaks, "");
        if (isfinite(plan.break_force)) joint_put(&breaks, "breakForce", plan.break_force);
        if (isfinite(plan.break_torque)) joint_put(&breaks, "breakTorque", plan.break_torque);
        // ...and every joint, never broken, where the code reads what one holds or sets what breaks it (joints_read).
        // Its object's own: Unity tells that one alone that it broke
        if (breaks.n || joints_measured) {
            joint_put_true(&breaks, "own");
            indent(&e->out, depth + 1);
            putf(&e->out, "Box3D.Measured { %s };\n", breaks.s);
        }
        free(breaks.s);
        // Unity's numbers of a hinge's or a SpringJoint's spring, where the code reaches one (joints_read)
        if (joints_sprung && (kinds[i] == PHYSICS_HINGE || kinds[i] == PHYSICS_SPRING)) {
            indent(&e->out, depth + 1);
            if (plan.sprung.n) putf(&e->out, "UnityJointSprung { %s };\n", plan.sprung.s);
            else puts_(&e->out, "UnityJointSprung;\n");
        }
        // ...and of a ConfigurableJoint's drives, where the code reaches one (joints_read)
        if (joints_driven && kinds[i] == PHYSICS_CONFIGURABLE) {
            indent(&e->out, depth + 1);
            if (plan.driven.n) putf(&e->out, "UnityJointDriven { %s };\n", plan.driven.s);
            else puts_(&e->out, "UnityJointDriven;\n");
        }
        indent(&e->out, depth);
        puts_(&e->out, "}\n");
        joint_plan_free(&plan);
    }
    free((void *)all);
    free(kinds);
}
