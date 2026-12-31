// Included by bridge.c: native joints use the active match's resident world.
typedef struct joint_component
{
    purr_entity a, b;
    purr_float3 anchorA, anchorB;
    purr_quaternion rotationA, rotationB;
    float constraintHertz, constraintDampingRatio;
    bool enabled, collideConnected;
    uint8_t padding[6];
    int64_t id;
    purr_float3 force, torque;
} joint_component;
_Static_assert(sizeof(joint_component) == 136 && offsetof(joint_component, id) == 104,
               "Joint must match its generated layout");

static b3JointId joint_of(int64_t id)
{
    return (b3JointId){(int32_t)(uint32_t)id, (uint16_t)(active->id.index1 - 1), (uint16_t)((uint64_t)id >> 32)};
}

static void drop_joint(int64_t handle_id)
{
    if (!active) return;
    b3JointId id = joint_of(handle_id);
    if (!b3Joint_IsValid(id)) return;
    b3DestroyJoint(id, true);
    note('j', &handle_id, sizeof handle_id);
}

// The systems RemoveJoints and SynchronizeJoints. What the joints' C changes is C's world and the stamp `note` makes of
// it, which every system whose C changes them says by writing the match's state (`state`, Physics's): the schedule
// orders two Purr systems that take Physics `mut` only where they write a field in common or both change its lists,
// and SynchronizeJoints changes no list TurnOff does
void b3t_drop_joint(int64_t handle_id, purr_resident *state)
{
    (void)state;
    drop_joint(handle_id);
}

// Reject invalid values before any assert-taking native call. Nothing supplied
// by a game is an allocation size or an unchecked native pointer. What's refused is kept to be said (joint_refuse).
static PURR_THREAD_LOCAL purr_refused_number joint_wrong;
static bool joint_any(const float v, const char *name) { return purr_refused_check(&joint_wrong, v, PURR_NUMBER_ANY, name); }
static bool joint_least(const float v, const char *name) { return purr_refused_check(&joint_wrong, v, PURR_NUMBER_LEAST, name); }
static bool joint_over(const float v, const char *name) { return purr_refused_check(&joint_wrong, v, PURR_NUMBER_OVER, name); }
static bool joint_all(const purr_float3 v, const char *name) { return joint_any(v.x, name) && joint_any(v.y, name) && joint_any(v.z, name); }
static bool joint_turn(const purr_quaternion q, const char *name)
{
    if (!joint_any(q.value.x, name) || !joint_any(q.value.y, name) || !joint_any(q.value.z, name) || !joint_any(q.value.w, name)) return false;
    if (q.value.x != 0 || q.value.y != 0 || q.value.z != 0 || q.value.w != 0) return true;
    joint_wrong = (purr_refused_number){name, 0, PURR_NUMBER_TURN};
    return false;
}

// A limit's two ends, the lower first whichever way the game has them: there's one range they can mean
static void joint_order(float *lower, float *upper)
{
    if (*lower <= *upper) return;
    const float low = *upper;
    *upper = *lower;
    *lower = low;
}

static bool joint_base(joint_component *c, int64_t a, int64_t b, b3JointDef *def)
{
    joint_wrong = (purr_refused_number){0};
    if (!active || a == b || !b3Body_IsValid(body_of(active, a)) || !b3Body_IsValid(body_of(active, b)) ||
        !joint_all(c->anchorA, "anchorA") || !joint_all(c->anchorB, "anchorB") || !joint_turn(c->rotationA, "rotationA") || !joint_turn(c->rotationB, "rotationB") ||
        !joint_least(c->constraintHertz, "constraintHertz") ||
        !joint_least(c->constraintDampingRatio, "constraintDampingRatio")) return false;
    def->bodyIdA = body_of(active, a);
    def->bodyIdB = body_of(active, b);
    def->localFrameA = (b3Transform){vec(c->anchorA), quat(c->rotationA)};
    def->localFrameB = (b3Transform){vec(c->anchorB), quat(c->rotationB)};
    def->constraintHertz = c->constraintHertz;
    def->constraintDampingRatio = c->constraintDampingRatio;
    def->collideConnected = c->collideConnected;
    return true;
}

static bool joint_frame_equal(b3Transform a, b3Transform b)
{
    return same(float3(a.p), float3(b.p)) && same_turn(turn(a.q), turn(b.q));
}

static b3JointId joint_existing(joint_component *c, const b3JointDef *def, b3JointType type)
{
    b3JointId id = joint_of(c->id);
    if (!b3Joint_IsValid(id)) { c->id = 0; return (b3JointId){0}; }
    if (b3Joint_GetType(id) != type || !B3_ID_EQUALS(b3Joint_GetBodyA(id), def->bodyIdA) ||
        !B3_ID_EQUALS(b3Joint_GetBodyB(id), def->bodyIdB)) {
        drop_joint(c->id);
        c->id = 0;
        return (b3JointId){0};
    }
    return id;
}

static bool joint_update_base(b3JointId id, const b3JointDef *def)
{
    bool changed = false;
    if (!joint_frame_equal(b3Joint_GetLocalFrameA(id), def->localFrameA)) {
        b3Joint_SetLocalFrameA(id, def->localFrameA); changed = true;
    }
    if (!joint_frame_equal(b3Joint_GetLocalFrameB(id), def->localFrameB)) {
        b3Joint_SetLocalFrameB(id, def->localFrameB); changed = true;
    }
    if (b3Joint_GetCollideConnected(id) != def->collideConnected) {
        b3Joint_SetCollideConnected(id, def->collideConnected); changed = true;
    }
    float hertz, damping;
    b3Joint_GetConstraintTuning(id, &hertz, &damping);
    if (hertz != def->constraintHertz || damping != def->constraintDampingRatio) {
        b3Joint_SetConstraintTuning(id, def->constraintHertz, def->constraintDampingRatio); changed = true;
    }
    return changed;
}

static bool joint_reject(joint_component *c)
{
    drop_joint(c->id);
    c->id = 0;
    c->force = (purr_float3){0};
    c->torque = (purr_float3){0};
    return false;
}

// Where a joint's body is, for what's said of it
static const float *joint_place(const int64_t id, float at[3])
{
    const b3BodyId body = body_of(active, id);
    if (!b3Body_IsValid(body)) return NULL;
    const purr_float3 p = float3(b3ToVec3(b3Body_GetPosition(body)));
    at[0] = p.x, at[1] = p.y, at[2] = p.z;
    return at;
}

static void joint_said(const joint_component *c, const int64_t a, const int64_t b, const char *joint, const char *reason, const char *what)
{
    float first[3], second[3];
    purr_refused_joint("Box3D", joint, purr_entity_words(tick_entities, c->a), joint_place(a, first), purr_entity_words(tick_entities, c->b),
                       joint_place(b, second), 3, reason, what);
}

// A joint that can't be made or kept, said once with what's wrong. One whose body went is passed by: it goes with it.
static bool joint_refuse(joint_component *c, const int64_t a, const int64_t b, const char *joint)
{
    if (active && joint_wrong.name) {
        char number[256], what[300];
        purr_refused_number_words(number, sizeof number, &joint_wrong);
        snprintf(what, sizeof what, "holds nothing: %s", number);
        joint_said(c, a, b, joint, joint_wrong.name, what);
    } else if (active && a == b && a != 0) {
        joint_said(c, a, b, joint, "itself", "holds nothing: both of its ends are the same object. Join two");
    }
    return joint_reject(c);
}

// What SynchronizeJoints refuses before it comes to a kind of joint: `kinds`, how many the entity has, and which of its
// ends have a Body. An end that was destroyed takes its joint with it, and nothing is said.
void b3t_say_joint(const joint_component *c, const int32_t kinds, const bool has_a, const bool has_b)
{
    const purr_entity missing = has_a ? c->b : c->a;
    if (kinds == 0) {
        joint_said(c, 0, 0, "joint", "no kind", "holds nothing: its entity has a Joint and no kind of joint beside it. Add one, as a "
                                                "RevoluteJoint");
    } else if (kinds > 1) {
        joint_said(c, 0, 0, "joint", "two kinds", "holds nothing: its entity has more than one kind of joint. Give each an entity of its own");
    } else if (has_a && has_b) {
        return;
    } else if (purr_entity_is_null(missing)) {
        joint_said(c, 0, 0, "joint", has_a ? "no b" : "no a", has_a ? "holds nothing: its second end names no object. Set it"
                                                                    : "holds nothing: its first end names no object. Set it");
    } else if (tick_entities && purr_entity_location(tick_entities, missing).archetype != PURR_ARCHETYPE_NONE) {
        joint_said(c, 0, 0, "joint", has_a ? "b has no body" : "a has no body",
                   has_a ? "holds nothing: its second end has no body. Give it one" : "holds nothing: its first end has no body. Give it one");
    }
}

void b3t_read_joint(joint_component *c)
{
    if (!active) { c->force=c->torque=(purr_float3){0}; return; }
    b3JointId id = joint_of(c->id);
    c->force = b3Joint_IsValid(id) ? float3(b3Joint_GetConstraintForce(id)) : (purr_float3){0};
    c->torque = b3Joint_IsValid(id) ? float3(b3Joint_GetConstraintTorque(id)) : (purr_float3){0};
}

typedef struct {
    float length;
    float lowerSpringForce;
    float upperSpringForce;
    float hertz;
    float dampingRatio;
    float minLength;
    float maxLength;
    float maxMotorForce;
    float motorSpeed;
    bool enableSpring;
    bool enableLimit;
    bool enableMotor;
} distance_joint;

bool b3t_sync_distance_joint(joint_component *c, int64_t a, int64_t b, const distance_joint *s, purr_resident *state)
{
    (void)state;
    b3DistanceJointDef def = b3DefaultDistanceJointDef();
    if (!c->enabled) { joint_reject(c); return true; }
    if (!joint_base(c, a, b, &def.base)) return joint_refuse(c, a, b, "distance joint");
    if (!joint_over(s->length, "length") ||
        !joint_any(s->lowerSpringForce, "lowerSpringForce") ||
        !joint_any(s->upperSpringForce, "upperSpringForce") ||
        !joint_least(s->hertz, "hertz") ||
        !joint_least(s->dampingRatio, "dampingRatio") ||
        !joint_least(s->minLength, "minLength") ||
        !joint_least(s->maxLength, "maxLength") ||
        !joint_least(s->maxMotorForce, "maxMotorForce") ||
        !joint_any(s->motorSpeed, "motorSpeed")) return joint_refuse(c, a, b, "distance joint");
    def.length = b3MaxFloat(s->length, B3_LINEAR_SLOP);
    def.lowerSpringForce = s->lowerSpringForce;
    def.upperSpringForce = s->upperSpringForce;
    joint_order(&def.lowerSpringForce, &def.upperSpringForce);
    def.hertz = s->hertz;
    def.dampingRatio = s->dampingRatio;
    def.minLength = b3MaxFloat(s->minLength, B3_LINEAR_SLOP);
    def.maxLength = b3MaxFloat(s->maxLength, B3_LINEAR_SLOP);
    joint_order(&def.minLength, &def.maxLength);
    def.maxMotorForce = s->maxMotorForce;
    def.motorSpeed = s->motorSpeed;
    def.enableSpring = s->enableSpring;
    def.enableLimit = s->enableLimit;
    def.enableMotor = s->enableMotor;
    b3JointId id = joint_existing(c, &def.base, b3_distanceJoint);
    if (!id.index1) {
        id = b3CreateDistanceJoint(active->id, &def);
        c->id = handle(id.index1, id.generation);
        note('J', &c->id, sizeof c->id);
        note('J', &a, sizeof a); note('J', &b, sizeof b);
        note('J', &def.base.localFrameA.p, sizeof def.base.localFrameA.p); note('J', &def.base.localFrameA.q, sizeof def.base.localFrameA.q);
        note('J', &def.base.localFrameB.p, sizeof def.base.localFrameB.p); note('J', &def.base.localFrameB.q, sizeof def.base.localFrameB.q);
        note('J', &def.base.constraintHertz, sizeof def.base.constraintHertz);
        note('J', &def.base.constraintDampingRatio, sizeof def.base.constraintDampingRatio);
        note('J', &def.base.collideConnected, sizeof def.base.collideConnected);
        note('J', &def.length, sizeof def.length);
        note('J', &def.lowerSpringForce, sizeof def.lowerSpringForce);
        note('J', &def.upperSpringForce, sizeof def.upperSpringForce);
        note('J', &def.hertz, sizeof def.hertz);
        note('J', &def.dampingRatio, sizeof def.dampingRatio);
        note('J', &def.minLength, sizeof def.minLength);
        note('J', &def.maxLength, sizeof def.maxLength);
        note('J', &def.maxMotorForce, sizeof def.maxMotorForce);
        note('J', &def.motorSpeed, sizeof def.motorSpeed);
        note('J', &def.enableSpring, sizeof def.enableSpring);
        note('J', &def.enableLimit, sizeof def.enableLimit);
        note('J', &def.enableMotor, sizeof def.enableMotor);
        b3Joint_WakeBodies(id);
        return true;
    }
    bool changed = joint_update_base(id, &def.base);
    if (b3DistanceJoint_GetLength(id) != def.length) { b3DistanceJoint_SetLength(id, def.length); changed = true; }
    if (b3DistanceJoint_IsSpringEnabled(id) != def.enableSpring) { b3DistanceJoint_EnableSpring(id, def.enableSpring); changed = true; }
    if (b3DistanceJoint_GetSpringHertz(id) != def.hertz) { b3DistanceJoint_SetSpringHertz(id, def.hertz); changed = true; }
    if (b3DistanceJoint_GetSpringDampingRatio(id) != def.dampingRatio) { b3DistanceJoint_SetSpringDampingRatio(id, def.dampingRatio); changed = true; }
    if (b3DistanceJoint_IsLimitEnabled(id) != def.enableLimit) { b3DistanceJoint_EnableLimit(id, def.enableLimit); changed = true; }
    if (b3DistanceJoint_IsMotorEnabled(id) != def.enableMotor) { b3DistanceJoint_EnableMotor(id, def.enableMotor); changed = true; }
    if (b3DistanceJoint_GetMaxMotorForce(id) != def.maxMotorForce) { b3DistanceJoint_SetMaxMotorForce(id, def.maxMotorForce); changed = true; }
    if (b3DistanceJoint_GetMotorSpeed(id) != def.motorSpeed) { b3DistanceJoint_SetMotorSpeed(id, def.motorSpeed); changed = true; }
    if (b3DistanceJoint_GetMinLength(id) != def.minLength || b3DistanceJoint_GetMaxLength(id) != def.maxLength) {
        b3DistanceJoint_SetLengthRange(id, def.minLength, def.maxLength); changed = true;
    }
    float lower, upper;
    b3DistanceJoint_GetSpringForceRange(id, &lower, &upper);
    if (lower != def.lowerSpringForce || upper != def.upperSpringForce) { b3DistanceJoint_SetSpringForceRange(id, def.lowerSpringForce, def.upperSpringForce); changed = true; }
    if (changed) {
        b3Joint_WakeBodies(id);
        note('j', &def.base.localFrameA.p, sizeof def.base.localFrameA.p); note('j', &def.base.localFrameA.q, sizeof def.base.localFrameA.q);
        note('j', &def.base.localFrameB.p, sizeof def.base.localFrameB.p); note('j', &def.base.localFrameB.q, sizeof def.base.localFrameB.q);
        note('j', &def.base.constraintHertz, sizeof def.base.constraintHertz);
        note('j', &def.base.constraintDampingRatio, sizeof def.base.constraintDampingRatio);
        note('j', &def.base.collideConnected, sizeof def.base.collideConnected);
        note('j', &c->id, sizeof c->id);
        note('j', &def.length, sizeof def.length);
        note('j', &def.lowerSpringForce, sizeof def.lowerSpringForce);
        note('j', &def.upperSpringForce, sizeof def.upperSpringForce);
        note('j', &def.hertz, sizeof def.hertz);
        note('j', &def.dampingRatio, sizeof def.dampingRatio);
        note('j', &def.minLength, sizeof def.minLength);
        note('j', &def.maxLength, sizeof def.maxLength);
        note('j', &def.maxMotorForce, sizeof def.maxMotorForce);
        note('j', &def.motorSpeed, sizeof def.motorSpeed);
        note('j', &def.enableSpring, sizeof def.enableSpring);
        note('j', &def.enableLimit, sizeof def.enableLimit);
        note('j', &def.enableMotor, sizeof def.enableMotor);
    }
    return true;
}

typedef struct {
    purr_float3 linearVelocity;
    purr_float3 angularVelocity;
    float maxVelocityForce;
    float maxVelocityTorque;
    float linearHertz;
    float linearDampingRatio;
    float maxSpringForce;
    float angularHertz;
    float angularDampingRatio;
    float maxSpringTorque;
} motor_joint;

bool b3t_sync_motor_joint(joint_component *c, int64_t a, int64_t b, const motor_joint *s, purr_resident *state)
{
    (void)state;
    b3MotorJointDef def = b3DefaultMotorJointDef();
    if (!c->enabled) { joint_reject(c); return true; }
    if (!joint_base(c, a, b, &def.base)) return joint_refuse(c, a, b, "motor joint");
    if (!joint_all(s->linearVelocity, "linearVelocity") ||
        !joint_all(s->angularVelocity, "angularVelocity") ||
        !joint_least(s->maxVelocityForce, "maxVelocityForce") ||
        !joint_least(s->maxVelocityTorque, "maxVelocityTorque") ||
        !joint_least(s->linearHertz, "linearHertz") ||
        !joint_least(s->linearDampingRatio, "linearDampingRatio") ||
        !joint_least(s->maxSpringForce, "maxSpringForce") ||
        !joint_least(s->angularHertz, "angularHertz") ||
        !joint_least(s->angularDampingRatio, "angularDampingRatio") ||
        !joint_least(s->maxSpringTorque, "maxSpringTorque")) return joint_refuse(c, a, b, "motor joint");
    def.linearVelocity = vec(s->linearVelocity);
    def.angularVelocity = vec(s->angularVelocity);
    def.maxVelocityForce = s->maxVelocityForce;
    def.maxVelocityTorque = s->maxVelocityTorque;
    def.linearHertz = s->linearHertz;
    def.linearDampingRatio = s->linearDampingRatio;
    def.maxSpringForce = s->maxSpringForce;
    def.angularHertz = s->angularHertz;
    def.angularDampingRatio = s->angularDampingRatio;
    def.maxSpringTorque = s->maxSpringTorque;
    b3JointId id = joint_existing(c, &def.base, b3_motorJoint);
    if (!id.index1) {
        id = b3CreateMotorJoint(active->id, &def);
        c->id = handle(id.index1, id.generation);
        note('J', &c->id, sizeof c->id);
        note('J', &a, sizeof a); note('J', &b, sizeof b);
        note('J', &def.base.localFrameA.p, sizeof def.base.localFrameA.p); note('J', &def.base.localFrameA.q, sizeof def.base.localFrameA.q);
        note('J', &def.base.localFrameB.p, sizeof def.base.localFrameB.p); note('J', &def.base.localFrameB.q, sizeof def.base.localFrameB.q);
        note('J', &def.base.constraintHertz, sizeof def.base.constraintHertz);
        note('J', &def.base.constraintDampingRatio, sizeof def.base.constraintDampingRatio);
        note('J', &def.base.collideConnected, sizeof def.base.collideConnected);
        note('J', &def.linearVelocity, sizeof def.linearVelocity);
        note('J', &def.angularVelocity, sizeof def.angularVelocity);
        note('J', &def.maxVelocityForce, sizeof def.maxVelocityForce);
        note('J', &def.maxVelocityTorque, sizeof def.maxVelocityTorque);
        note('J', &def.linearHertz, sizeof def.linearHertz);
        note('J', &def.linearDampingRatio, sizeof def.linearDampingRatio);
        note('J', &def.maxSpringForce, sizeof def.maxSpringForce);
        note('J', &def.angularHertz, sizeof def.angularHertz);
        note('J', &def.angularDampingRatio, sizeof def.angularDampingRatio);
        note('J', &def.maxSpringTorque, sizeof def.maxSpringTorque);
        b3Joint_WakeBodies(id);
        return true;
    }
    bool changed = joint_update_base(id, &def.base);
    if (!same(float3(b3MotorJoint_GetLinearVelocity(id)), float3(def.linearVelocity))) { b3MotorJoint_SetLinearVelocity(id, def.linearVelocity); changed = true; }
    if (!same(float3(b3MotorJoint_GetAngularVelocity(id)), float3(def.angularVelocity))) { b3MotorJoint_SetAngularVelocity(id, def.angularVelocity); changed = true; }
    if (b3MotorJoint_GetMaxVelocityForce(id) != def.maxVelocityForce) { b3MotorJoint_SetMaxVelocityForce(id, def.maxVelocityForce); changed = true; }
    if (b3MotorJoint_GetMaxVelocityTorque(id) != def.maxVelocityTorque) { b3MotorJoint_SetMaxVelocityTorque(id, def.maxVelocityTorque); changed = true; }
    if (b3MotorJoint_GetLinearHertz(id) != def.linearHertz) { b3MotorJoint_SetLinearHertz(id, def.linearHertz); changed = true; }
    if (b3MotorJoint_GetLinearDampingRatio(id) != def.linearDampingRatio) { b3MotorJoint_SetLinearDampingRatio(id, def.linearDampingRatio); changed = true; }
    if (b3MotorJoint_GetMaxSpringForce(id) != def.maxSpringForce) { b3MotorJoint_SetMaxSpringForce(id, def.maxSpringForce); changed = true; }
    if (b3MotorJoint_GetAngularHertz(id) != def.angularHertz) { b3MotorJoint_SetAngularHertz(id, def.angularHertz); changed = true; }
    if (b3MotorJoint_GetAngularDampingRatio(id) != def.angularDampingRatio) { b3MotorJoint_SetAngularDampingRatio(id, def.angularDampingRatio); changed = true; }
    if (b3MotorJoint_GetMaxSpringTorque(id) != def.maxSpringTorque) { b3MotorJoint_SetMaxSpringTorque(id, def.maxSpringTorque); changed = true; }
    if (changed) {
        b3Joint_WakeBodies(id);
        note('j', &def.base.localFrameA.p, sizeof def.base.localFrameA.p); note('j', &def.base.localFrameA.q, sizeof def.base.localFrameA.q);
        note('j', &def.base.localFrameB.p, sizeof def.base.localFrameB.p); note('j', &def.base.localFrameB.q, sizeof def.base.localFrameB.q);
        note('j', &def.base.constraintHertz, sizeof def.base.constraintHertz);
        note('j', &def.base.constraintDampingRatio, sizeof def.base.constraintDampingRatio);
        note('j', &def.base.collideConnected, sizeof def.base.collideConnected);
        note('j', &c->id, sizeof c->id);
        note('j', &def.linearVelocity, sizeof def.linearVelocity);
        note('j', &def.angularVelocity, sizeof def.angularVelocity);
        note('j', &def.maxVelocityForce, sizeof def.maxVelocityForce);
        note('j', &def.maxVelocityTorque, sizeof def.maxVelocityTorque);
        note('j', &def.linearHertz, sizeof def.linearHertz);
        note('j', &def.linearDampingRatio, sizeof def.linearDampingRatio);
        note('j', &def.maxSpringForce, sizeof def.maxSpringForce);
        note('j', &def.angularHertz, sizeof def.angularHertz);
        note('j', &def.angularDampingRatio, sizeof def.angularDampingRatio);
        note('j', &def.maxSpringTorque, sizeof def.maxSpringTorque);
    }
    return true;
}

typedef struct {
    bool enabled;
} filter_joint;

bool b3t_sync_filter_joint(joint_component *c, int64_t a, int64_t b, const filter_joint *s, purr_resident *state)
{
    (void)state;
    b3FilterJointDef def = b3DefaultFilterJointDef();
    if (!c->enabled) { joint_reject(c); return true; }
    if (!joint_base(c, a, b, &def.base)) return joint_refuse(c, a, b, "joint that turns off a collision");
    if (!s->enabled) { joint_reject(c); return true; }
    b3JointId id = joint_existing(c, &def.base, b3_filterJoint);
    if (!id.index1) {
        id = b3CreateFilterJoint(active->id, &def);
        c->id = handle(id.index1, id.generation);
        note('J', &c->id, sizeof c->id);
        note('J', &a, sizeof a); note('J', &b, sizeof b);
        note('J', &def.base.localFrameA.p, sizeof def.base.localFrameA.p); note('J', &def.base.localFrameA.q, sizeof def.base.localFrameA.q);
        note('J', &def.base.localFrameB.p, sizeof def.base.localFrameB.p); note('J', &def.base.localFrameB.q, sizeof def.base.localFrameB.q);
        note('J', &def.base.constraintHertz, sizeof def.base.constraintHertz);
        note('J', &def.base.constraintDampingRatio, sizeof def.base.constraintDampingRatio);
        note('J', &def.base.collideConnected, sizeof def.base.collideConnected);
        b3Joint_WakeBodies(id);
        return true;
    }
    bool changed = joint_update_base(id, &def.base);
    if (changed) {
        b3Joint_WakeBodies(id);
        note('j', &def.base.localFrameA.p, sizeof def.base.localFrameA.p); note('j', &def.base.localFrameA.q, sizeof def.base.localFrameA.q);
        note('j', &def.base.localFrameB.p, sizeof def.base.localFrameB.p); note('j', &def.base.localFrameB.q, sizeof def.base.localFrameB.q);
        note('j', &def.base.constraintHertz, sizeof def.base.constraintHertz);
        note('j', &def.base.constraintDampingRatio, sizeof def.base.constraintDampingRatio);
        note('j', &def.base.collideConnected, sizeof def.base.collideConnected);
        note('j', &c->id, sizeof c->id);
    }
    return true;
}

typedef struct {
    float hertz;
    float dampingRatio;
    float maxTorque;
} parallel_joint;

bool b3t_sync_parallel_joint(joint_component *c, int64_t a, int64_t b, const parallel_joint *s, purr_resident *state)
{
    (void)state;
    b3ParallelJointDef def = b3DefaultParallelJointDef();
    if (!c->enabled) { joint_reject(c); return true; }
    if (!joint_base(c, a, b, &def.base)) return joint_refuse(c, a, b, "parallel joint");
    if (!joint_least(s->hertz, "hertz") ||
        !joint_least(s->dampingRatio, "dampingRatio") ||
        !joint_least(s->maxTorque, "maxTorque")) return joint_refuse(c, a, b, "parallel joint");
    def.hertz = s->hertz;
    def.dampingRatio = s->dampingRatio;
    def.maxTorque = s->maxTorque;
    b3JointId id = joint_existing(c, &def.base, b3_parallelJoint);
    if (!id.index1) {
        id = b3CreateParallelJoint(active->id, &def);
        c->id = handle(id.index1, id.generation);
        note('J', &c->id, sizeof c->id);
        note('J', &a, sizeof a); note('J', &b, sizeof b);
        note('J', &def.base.localFrameA.p, sizeof def.base.localFrameA.p); note('J', &def.base.localFrameA.q, sizeof def.base.localFrameA.q);
        note('J', &def.base.localFrameB.p, sizeof def.base.localFrameB.p); note('J', &def.base.localFrameB.q, sizeof def.base.localFrameB.q);
        note('J', &def.base.constraintHertz, sizeof def.base.constraintHertz);
        note('J', &def.base.constraintDampingRatio, sizeof def.base.constraintDampingRatio);
        note('J', &def.base.collideConnected, sizeof def.base.collideConnected);
        note('J', &def.hertz, sizeof def.hertz);
        note('J', &def.dampingRatio, sizeof def.dampingRatio);
        note('J', &def.maxTorque, sizeof def.maxTorque);
        b3Joint_WakeBodies(id);
        return true;
    }
    bool changed = joint_update_base(id, &def.base);
    if (b3ParallelJoint_GetSpringHertz(id) != def.hertz) { b3ParallelJoint_SetSpringHertz(id, def.hertz); changed = true; }
    if (b3ParallelJoint_GetSpringDampingRatio(id) != def.dampingRatio) { b3ParallelJoint_SetSpringDampingRatio(id, def.dampingRatio); changed = true; }
    if (b3ParallelJoint_GetMaxTorque(id) != def.maxTorque) { b3ParallelJoint_SetMaxTorque(id, def.maxTorque); changed = true; }
    if (changed) {
        b3Joint_WakeBodies(id);
        note('j', &def.base.localFrameA.p, sizeof def.base.localFrameA.p); note('j', &def.base.localFrameA.q, sizeof def.base.localFrameA.q);
        note('j', &def.base.localFrameB.p, sizeof def.base.localFrameB.p); note('j', &def.base.localFrameB.q, sizeof def.base.localFrameB.q);
        note('j', &def.base.constraintHertz, sizeof def.base.constraintHertz);
        note('j', &def.base.constraintDampingRatio, sizeof def.base.constraintDampingRatio);
        note('j', &def.base.collideConnected, sizeof def.base.collideConnected);
        note('j', &c->id, sizeof c->id);
        note('j', &def.hertz, sizeof def.hertz);
        note('j', &def.dampingRatio, sizeof def.dampingRatio);
        note('j', &def.maxTorque, sizeof def.maxTorque);
    }
    return true;
}

typedef struct {
    float hertz;
    float dampingRatio;
    float targetTranslation;
    float lowerTranslation;
    float upperTranslation;
    float maxMotorForce;
    float motorSpeed;
    bool enableSpring;
    bool enableLimit;
    bool enableMotor;
} prismatic_joint;

bool b3t_sync_prismatic_joint(joint_component *c, int64_t a, int64_t b, const prismatic_joint *s, purr_resident *state)
{
    (void)state;
    b3PrismaticJointDef def = b3DefaultPrismaticJointDef();
    if (!c->enabled) { joint_reject(c); return true; }
    if (!joint_base(c, a, b, &def.base)) return joint_refuse(c, a, b, "slider");
    if (!joint_least(s->hertz, "hertz") ||
        !joint_least(s->dampingRatio, "dampingRatio") ||
        !joint_any(s->targetTranslation, "targetTranslation") ||
        !joint_any(s->lowerTranslation, "lowerTranslation") ||
        !joint_any(s->upperTranslation, "upperTranslation") ||
        !joint_least(s->maxMotorForce, "maxMotorForce") ||
        !joint_any(s->motorSpeed, "motorSpeed")) return joint_refuse(c, a, b, "slider");
    def.hertz = s->hertz;
    def.dampingRatio = s->dampingRatio;
    def.targetTranslation = s->targetTranslation;
    def.lowerTranslation = s->lowerTranslation;
    def.upperTranslation = s->upperTranslation;
    joint_order(&def.lowerTranslation, &def.upperTranslation);
    def.maxMotorForce = s->maxMotorForce;
    def.motorSpeed = s->motorSpeed;
    def.enableSpring = s->enableSpring;
    def.enableLimit = s->enableLimit;
    def.enableMotor = s->enableMotor;
    b3JointId id = joint_existing(c, &def.base, b3_prismaticJoint);
    if (!id.index1) {
        id = b3CreatePrismaticJoint(active->id, &def);
        c->id = handle(id.index1, id.generation);
        note('J', &c->id, sizeof c->id);
        note('J', &a, sizeof a); note('J', &b, sizeof b);
        note('J', &def.base.localFrameA.p, sizeof def.base.localFrameA.p); note('J', &def.base.localFrameA.q, sizeof def.base.localFrameA.q);
        note('J', &def.base.localFrameB.p, sizeof def.base.localFrameB.p); note('J', &def.base.localFrameB.q, sizeof def.base.localFrameB.q);
        note('J', &def.base.constraintHertz, sizeof def.base.constraintHertz);
        note('J', &def.base.constraintDampingRatio, sizeof def.base.constraintDampingRatio);
        note('J', &def.base.collideConnected, sizeof def.base.collideConnected);
        note('J', &def.hertz, sizeof def.hertz);
        note('J', &def.dampingRatio, sizeof def.dampingRatio);
        note('J', &def.targetTranslation, sizeof def.targetTranslation);
        note('J', &def.lowerTranslation, sizeof def.lowerTranslation);
        note('J', &def.upperTranslation, sizeof def.upperTranslation);
        note('J', &def.maxMotorForce, sizeof def.maxMotorForce);
        note('J', &def.motorSpeed, sizeof def.motorSpeed);
        note('J', &def.enableSpring, sizeof def.enableSpring);
        note('J', &def.enableLimit, sizeof def.enableLimit);
        note('J', &def.enableMotor, sizeof def.enableMotor);
        b3Joint_WakeBodies(id);
        return true;
    }
    bool changed = joint_update_base(id, &def.base);
    if (b3PrismaticJoint_IsSpringEnabled(id) != def.enableSpring) { b3PrismaticJoint_EnableSpring(id, def.enableSpring); changed = true; }
    if (b3PrismaticJoint_GetSpringHertz(id) != def.hertz) { b3PrismaticJoint_SetSpringHertz(id, def.hertz); changed = true; }
    if (b3PrismaticJoint_GetSpringDampingRatio(id) != def.dampingRatio) { b3PrismaticJoint_SetSpringDampingRatio(id, def.dampingRatio); changed = true; }
    if (b3PrismaticJoint_GetTargetTranslation(id) != def.targetTranslation) { b3PrismaticJoint_SetTargetTranslation(id, def.targetTranslation); changed = true; }
    if (b3PrismaticJoint_IsLimitEnabled(id) != def.enableLimit) { b3PrismaticJoint_EnableLimit(id, def.enableLimit); changed = true; }
    if (b3PrismaticJoint_IsMotorEnabled(id) != def.enableMotor) { b3PrismaticJoint_EnableMotor(id, def.enableMotor); changed = true; }
    if (b3PrismaticJoint_GetMaxMotorForce(id) != def.maxMotorForce) { b3PrismaticJoint_SetMaxMotorForce(id, def.maxMotorForce); changed = true; }
    if (b3PrismaticJoint_GetMotorSpeed(id) != def.motorSpeed) { b3PrismaticJoint_SetMotorSpeed(id, def.motorSpeed); changed = true; }
    if (b3PrismaticJoint_GetLowerLimit(id) != def.lowerTranslation || b3PrismaticJoint_GetUpperLimit(id) != def.upperTranslation) {
        b3PrismaticJoint_SetLimits(id, def.lowerTranslation, def.upperTranslation); changed = true;
    }
    if (changed) {
        b3Joint_WakeBodies(id);
        note('j', &def.base.localFrameA.p, sizeof def.base.localFrameA.p); note('j', &def.base.localFrameA.q, sizeof def.base.localFrameA.q);
        note('j', &def.base.localFrameB.p, sizeof def.base.localFrameB.p); note('j', &def.base.localFrameB.q, sizeof def.base.localFrameB.q);
        note('j', &def.base.constraintHertz, sizeof def.base.constraintHertz);
        note('j', &def.base.constraintDampingRatio, sizeof def.base.constraintDampingRatio);
        note('j', &def.base.collideConnected, sizeof def.base.collideConnected);
        note('j', &c->id, sizeof c->id);
        note('j', &def.hertz, sizeof def.hertz);
        note('j', &def.dampingRatio, sizeof def.dampingRatio);
        note('j', &def.targetTranslation, sizeof def.targetTranslation);
        note('j', &def.lowerTranslation, sizeof def.lowerTranslation);
        note('j', &def.upperTranslation, sizeof def.upperTranslation);
        note('j', &def.maxMotorForce, sizeof def.maxMotorForce);
        note('j', &def.motorSpeed, sizeof def.motorSpeed);
        note('j', &def.enableSpring, sizeof def.enableSpring);
        note('j', &def.enableLimit, sizeof def.enableLimit);
        note('j', &def.enableMotor, sizeof def.enableMotor);
    }
    return true;
}

typedef struct {
    float targetAngle;
    float hertz;
    float dampingRatio;
    float lowerAngle;
    float upperAngle;
    float maxMotorTorque;
    float motorSpeed;
    bool enableSpring;
    bool enableLimit;
    bool enableMotor;
} revolute_joint;

bool b3t_sync_revolute_joint(joint_component *c, int64_t a, int64_t b, const revolute_joint *s, purr_resident *state)
{
    (void)state;
    b3RevoluteJointDef def = b3DefaultRevoluteJointDef();
    if (!c->enabled) { joint_reject(c); return true; }
    if (!joint_base(c, a, b, &def.base)) return joint_refuse(c, a, b, "hinge");
    if (!joint_any(s->targetAngle, "targetAngle") ||
        !joint_least(s->hertz, "hertz") ||
        !joint_least(s->dampingRatio, "dampingRatio") ||
        !joint_any(s->lowerAngle, "lowerAngle") ||
        !joint_any(s->upperAngle, "upperAngle") ||
        !joint_least(s->maxMotorTorque, "maxMotorTorque") ||
        !joint_any(s->motorSpeed, "motorSpeed")) return joint_refuse(c, a, b, "hinge");
    def.targetAngle = b3ClampFloat(s->targetAngle, -B3_PI, B3_PI);
    def.hertz = s->hertz;
    def.dampingRatio = s->dampingRatio;
    def.lowerAngle = b3ClampFloat(s->lowerAngle, -0.99f * B3_PI, 0.99f * B3_PI);
    def.upperAngle = b3ClampFloat(s->upperAngle, -0.99f * B3_PI, 0.99f * B3_PI);
    joint_order(&def.lowerAngle, &def.upperAngle);
    def.maxMotorTorque = s->maxMotorTorque;
    def.motorSpeed = s->motorSpeed;
    def.enableSpring = s->enableSpring;
    def.enableLimit = s->enableLimit;
    def.enableMotor = s->enableMotor;
    b3JointId id = joint_existing(c, &def.base, b3_revoluteJoint);
    if (!id.index1) {
        id = b3CreateRevoluteJoint(active->id, &def);
        c->id = handle(id.index1, id.generation);
        note('J', &c->id, sizeof c->id);
        note('J', &a, sizeof a); note('J', &b, sizeof b);
        note('J', &def.base.localFrameA.p, sizeof def.base.localFrameA.p); note('J', &def.base.localFrameA.q, sizeof def.base.localFrameA.q);
        note('J', &def.base.localFrameB.p, sizeof def.base.localFrameB.p); note('J', &def.base.localFrameB.q, sizeof def.base.localFrameB.q);
        note('J', &def.base.constraintHertz, sizeof def.base.constraintHertz);
        note('J', &def.base.constraintDampingRatio, sizeof def.base.constraintDampingRatio);
        note('J', &def.base.collideConnected, sizeof def.base.collideConnected);
        note('J', &def.targetAngle, sizeof def.targetAngle);
        note('J', &def.hertz, sizeof def.hertz);
        note('J', &def.dampingRatio, sizeof def.dampingRatio);
        note('J', &def.lowerAngle, sizeof def.lowerAngle);
        note('J', &def.upperAngle, sizeof def.upperAngle);
        note('J', &def.maxMotorTorque, sizeof def.maxMotorTorque);
        note('J', &def.motorSpeed, sizeof def.motorSpeed);
        note('J', &def.enableSpring, sizeof def.enableSpring);
        note('J', &def.enableLimit, sizeof def.enableLimit);
        note('J', &def.enableMotor, sizeof def.enableMotor);
        b3Joint_WakeBodies(id);
        return true;
    }
    bool changed = joint_update_base(id, &def.base);
    if (b3RevoluteJoint_GetTargetAngle(id) != def.targetAngle) { b3RevoluteJoint_SetTargetAngle(id, def.targetAngle); changed = true; }
    if (b3RevoluteJoint_IsSpringEnabled(id) != def.enableSpring) { b3RevoluteJoint_EnableSpring(id, def.enableSpring); changed = true; }
    if (b3RevoluteJoint_GetSpringHertz(id) != def.hertz) { b3RevoluteJoint_SetSpringHertz(id, def.hertz); changed = true; }
    if (b3RevoluteJoint_GetSpringDampingRatio(id) != def.dampingRatio) { b3RevoluteJoint_SetSpringDampingRatio(id, def.dampingRatio); changed = true; }
    if (b3RevoluteJoint_IsLimitEnabled(id) != def.enableLimit) { b3RevoluteJoint_EnableLimit(id, def.enableLimit); changed = true; }
    if (b3RevoluteJoint_IsMotorEnabled(id) != def.enableMotor) { b3RevoluteJoint_EnableMotor(id, def.enableMotor); changed = true; }
    if (b3RevoluteJoint_GetMaxMotorTorque(id) != def.maxMotorTorque) { b3RevoluteJoint_SetMaxMotorTorque(id, def.maxMotorTorque); changed = true; }
    if (b3RevoluteJoint_GetMotorSpeed(id) != def.motorSpeed) { b3RevoluteJoint_SetMotorSpeed(id, def.motorSpeed); changed = true; }
    if (b3RevoluteJoint_GetLowerLimit(id) != def.lowerAngle || b3RevoluteJoint_GetUpperLimit(id) != def.upperAngle) {
        b3RevoluteJoint_SetLimits(id, def.lowerAngle, def.upperAngle); changed = true;
    }
    if (changed) {
        b3Joint_WakeBodies(id);
        note('j', &def.base.localFrameA.p, sizeof def.base.localFrameA.p); note('j', &def.base.localFrameA.q, sizeof def.base.localFrameA.q);
        note('j', &def.base.localFrameB.p, sizeof def.base.localFrameB.p); note('j', &def.base.localFrameB.q, sizeof def.base.localFrameB.q);
        note('j', &def.base.constraintHertz, sizeof def.base.constraintHertz);
        note('j', &def.base.constraintDampingRatio, sizeof def.base.constraintDampingRatio);
        note('j', &def.base.collideConnected, sizeof def.base.collideConnected);
        note('j', &c->id, sizeof c->id);
        note('j', &def.targetAngle, sizeof def.targetAngle);
        note('j', &def.hertz, sizeof def.hertz);
        note('j', &def.dampingRatio, sizeof def.dampingRatio);
        note('j', &def.lowerAngle, sizeof def.lowerAngle);
        note('j', &def.upperAngle, sizeof def.upperAngle);
        note('j', &def.maxMotorTorque, sizeof def.maxMotorTorque);
        note('j', &def.motorSpeed, sizeof def.motorSpeed);
        note('j', &def.enableSpring, sizeof def.enableSpring);
        note('j', &def.enableLimit, sizeof def.enableLimit);
        note('j', &def.enableMotor, sizeof def.enableMotor);
    }
    return true;
}

typedef struct {
    float hertz;
    float dampingRatio;
    purr_quaternion targetRotation;
    float coneAngle;
    float lowerTwistAngle;
    float upperTwistAngle;
    float maxMotorTorque;
    purr_float3 motorVelocity;
    bool enableSpring;
    bool enableConeLimit;
    bool enableTwistLimit;
    bool enableMotor;
} spherical_joint;

// A cone past 90 degrees is held at 90, and said: a ball that swings less than it was asked to
static void joint_wide_cone(const joint_component *c, const int64_t a, const int64_t b, const spherical_joint *s, const bool limited)
{
    if (!limited || s->coneAngle <= 0.501f * B3_PI) return;
    char what[256];
    snprintf(what, sizeof what, "swings 90 degrees at most, where its limit is %g: the widest cone there is. Set the limit to 90 or less, or turn "
             "it off", (double)(s->coneAngle * (180.0f / B3_PI)));
    joint_said(c, a, b, "ball joint", "coneAngle past 90", what);
}

bool b3t_sync_spherical_joint(joint_component *c, int64_t a, int64_t b, const spherical_joint *s, purr_resident *state)
{
    (void)state;
    b3SphericalJointDef def = b3DefaultSphericalJointDef();
    if (!c->enabled) { joint_reject(c); return true; }
    if (!joint_base(c, a, b, &def.base)) return joint_refuse(c, a, b, "ball joint");
    if (!joint_least(s->hertz, "hertz") ||
        !joint_least(s->dampingRatio, "dampingRatio") ||
        !joint_turn(s->targetRotation, "targetRotation") ||
        !joint_least(s->coneAngle, "coneAngle") ||
        !joint_any(s->lowerTwistAngle, "lowerTwistAngle") ||
        !joint_any(s->upperTwistAngle, "upperTwistAngle") ||
        !joint_least(s->maxMotorTorque, "maxMotorTorque") ||
        !joint_all(s->motorVelocity, "motorVelocity")) return joint_refuse(c, a, b, "ball joint");
    def.hertz = s->hertz;
    def.dampingRatio = s->dampingRatio;
    def.targetRotation = quat(s->targetRotation);
    def.coneAngle = b3MinFloat(s->coneAngle, 0.5f * B3_PI); // The widest Box3D's cone goes (joint_wide_cone)
    def.lowerTwistAngle = b3ClampFloat(s->lowerTwistAngle, -0.99f * B3_PI, 0.99f * B3_PI);
    def.upperTwistAngle = b3ClampFloat(s->upperTwistAngle, -0.99f * B3_PI, 0.99f * B3_PI);
    joint_order(&def.lowerTwistAngle, &def.upperTwistAngle);
    def.maxMotorTorque = s->maxMotorTorque;
    def.motorVelocity = vec(s->motorVelocity);
    def.enableSpring = s->enableSpring;
    def.enableConeLimit = s->enableConeLimit && s->coneAngle < 0.999f * B3_PI; // 180 degrees is every way there is
    def.enableTwistLimit = s->enableTwistLimit;
    def.enableMotor = s->enableMotor;
    b3JointId id = joint_existing(c, &def.base, b3_sphericalJoint);
    if (!id.index1) {
        id = b3CreateSphericalJoint(active->id, &def);
        c->id = handle(id.index1, id.generation);
        note('J', &c->id, sizeof c->id);
        note('J', &a, sizeof a); note('J', &b, sizeof b);
        note('J', &def.base.localFrameA.p, sizeof def.base.localFrameA.p); note('J', &def.base.localFrameA.q, sizeof def.base.localFrameA.q);
        note('J', &def.base.localFrameB.p, sizeof def.base.localFrameB.p); note('J', &def.base.localFrameB.q, sizeof def.base.localFrameB.q);
        note('J', &def.base.constraintHertz, sizeof def.base.constraintHertz);
        note('J', &def.base.constraintDampingRatio, sizeof def.base.constraintDampingRatio);
        note('J', &def.base.collideConnected, sizeof def.base.collideConnected);
        note('J', &def.hertz, sizeof def.hertz);
        note('J', &def.dampingRatio, sizeof def.dampingRatio);
        note('J', &def.targetRotation, sizeof def.targetRotation);
        note('J', &def.coneAngle, sizeof def.coneAngle);
        note('J', &def.lowerTwistAngle, sizeof def.lowerTwistAngle);
        note('J', &def.upperTwistAngle, sizeof def.upperTwistAngle);
        note('J', &def.maxMotorTorque, sizeof def.maxMotorTorque);
        note('J', &def.motorVelocity, sizeof def.motorVelocity);
        note('J', &def.enableSpring, sizeof def.enableSpring);
        note('J', &def.enableConeLimit, sizeof def.enableConeLimit);
        note('J', &def.enableTwistLimit, sizeof def.enableTwistLimit);
        note('J', &def.enableMotor, sizeof def.enableMotor);
        joint_wide_cone(c, a, b, s, def.enableConeLimit);
        b3Joint_WakeBodies(id);
        return true;
    }
    bool changed = joint_update_base(id, &def.base);
    if (b3SphericalJoint_IsSpringEnabled(id) != def.enableSpring) { b3SphericalJoint_EnableSpring(id, def.enableSpring); changed = true; }
    if (b3SphericalJoint_GetSpringHertz(id) != def.hertz) { b3SphericalJoint_SetSpringHertz(id, def.hertz); changed = true; }
    if (b3SphericalJoint_GetSpringDampingRatio(id) != def.dampingRatio) { b3SphericalJoint_SetSpringDampingRatio(id, def.dampingRatio); changed = true; }
    if (!same_turn(turn(b3SphericalJoint_GetTargetRotation(id)), turn(def.targetRotation))) { b3SphericalJoint_SetTargetRotation(id, def.targetRotation); changed = true; }
    if (b3SphericalJoint_IsConeLimitEnabled(id) != def.enableConeLimit || b3SphericalJoint_GetConeLimit(id) != def.coneAngle) {
        b3SphericalJoint_EnableConeLimit(id, def.enableConeLimit);
        b3SphericalJoint_SetConeLimit(id, def.coneAngle);
        joint_wide_cone(c, a, b, s, def.enableConeLimit);
        changed = true;
    }
    if (b3SphericalJoint_IsTwistLimitEnabled(id) != def.enableTwistLimit) { b3SphericalJoint_EnableTwistLimit(id, def.enableTwistLimit); changed = true; }
    if (b3SphericalJoint_IsMotorEnabled(id) != def.enableMotor) { b3SphericalJoint_EnableMotor(id, def.enableMotor); changed = true; }
    if (b3SphericalJoint_GetMaxMotorTorque(id) != def.maxMotorTorque) { b3SphericalJoint_SetMaxMotorTorque(id, def.maxMotorTorque); changed = true; }
    if (!same(float3(b3SphericalJoint_GetMotorVelocity(id)), float3(def.motorVelocity))) { b3SphericalJoint_SetMotorVelocity(id, def.motorVelocity); changed = true; }
    if (b3SphericalJoint_GetLowerTwistLimit(id) != def.lowerTwistAngle || b3SphericalJoint_GetUpperTwistLimit(id) != def.upperTwistAngle) {
        b3SphericalJoint_SetTwistLimits(id, def.lowerTwistAngle, def.upperTwistAngle); changed = true;
    }
    if (changed) {
        b3Joint_WakeBodies(id);
        note('j', &def.base.localFrameA.p, sizeof def.base.localFrameA.p); note('j', &def.base.localFrameA.q, sizeof def.base.localFrameA.q);
        note('j', &def.base.localFrameB.p, sizeof def.base.localFrameB.p); note('j', &def.base.localFrameB.q, sizeof def.base.localFrameB.q);
        note('j', &def.base.constraintHertz, sizeof def.base.constraintHertz);
        note('j', &def.base.constraintDampingRatio, sizeof def.base.constraintDampingRatio);
        note('j', &def.base.collideConnected, sizeof def.base.collideConnected);
        note('j', &c->id, sizeof c->id);
        note('j', &def.hertz, sizeof def.hertz);
        note('j', &def.dampingRatio, sizeof def.dampingRatio);
        note('j', &def.targetRotation, sizeof def.targetRotation);
        note('j', &def.coneAngle, sizeof def.coneAngle);
        note('j', &def.lowerTwistAngle, sizeof def.lowerTwistAngle);
        note('j', &def.upperTwistAngle, sizeof def.upperTwistAngle);
        note('j', &def.maxMotorTorque, sizeof def.maxMotorTorque);
        note('j', &def.motorVelocity, sizeof def.motorVelocity);
        note('j', &def.enableSpring, sizeof def.enableSpring);
        note('j', &def.enableConeLimit, sizeof def.enableConeLimit);
        note('j', &def.enableTwistLimit, sizeof def.enableTwistLimit);
        note('j', &def.enableMotor, sizeof def.enableMotor);
    }
    return true;
}

typedef struct {
    float stiffness;
    float damping;
    float maxForce;
    float twistStiffness;
    float twistDamping;
    float twistMaxForce;
    float speed;
    purr_float3 velocity;
    bool acceleration;
    bool forceLimit;
} joint_drive;

static bool same_pull(b3Drive a, b3Drive b)
{
    return a.stiffness == b.stiffness && a.damping == b.damping && a.maxForce == b.maxForce;
}

// A drive that can't be: said as the joint's own numbers are, and the joint goes with it
static bool joint_undriven(const joint_component *c, const b3JointId id)
{
    const b3BodyId a = b3Joint_GetBodyA(id), b = b3Joint_GetBodyB(id);
    char number[256], what[300];
    purr_refused_number_words(number, sizeof number, &joint_wrong);
    snprintf(what, sizeof what, "holds nothing: the drive beside it can't pull: %s", number);
    joint_said(c, handle(a.index1, a.generation), handle(b.index1, b.generation), "joint", joint_wrong.name, what);
    return false;
}

// JointDrive, after the joint it's beside: `driven` where its entity has one, which only a slider, a hinge, a ball and a
// distance joint take.
bool b3t_sync_joint_drive(const joint_component *c, bool driven, const joint_drive *s, purr_resident *state)
{
    (void)state;
    if (c->id == 0 || !active) return true; // The joint is off, or its values were refused
    const b3JointId id = joint_of(c->id);
    if (!b3Joint_IsValid(id)) return true;
    const b3JointType type = b3Joint_GetType(id);
    if (type != b3_prismaticJoint && type != b3_revoluteJoint && type != b3_sphericalJoint && type != b3_distanceJoint) return !driven;
    b3JointDrive drive = {.velocity = {0, 0, 0}};
    if (driven) {
        joint_wrong = (purr_refused_number){0};
        if (!joint_least(s->stiffness, "stiffness") || !joint_least(s->damping, "damping") || !joint_least(s->maxForce, "maxForce")
            || !joint_least(s->twistStiffness, "twistStiffness") || !joint_least(s->twistDamping, "twistDamping")
            || !joint_least(s->twistMaxForce, "twistMaxForce") || !joint_any(s->speed, "speed") || !joint_all(s->velocity, "velocity")) {
            return joint_undriven(c, id);
        }
        drive.drive = (b3Drive){s->stiffness, s->damping, s->maxForce};
        if (type == b3_sphericalJoint) {
            drive.twist = (b3Drive){s->twistStiffness, s->twistDamping, s->twistMaxForce};
            drive.velocity = vec(s->velocity);
        }
        drive.speed = s->speed;
        drive.acceleration = s->acceleration;
        drive.forceLimit = s->forceLimit;
        drive.enable = true;
    }
    const b3JointDrive old = b3Joint_GetDrive(id);
    if (old.enable == drive.enable && old.acceleration == drive.acceleration && old.forceLimit == drive.forceLimit && old.speed == drive.speed
        && same(float3(old.velocity), float3(drive.velocity)) && same_pull(old.drive, drive.drive) && same_pull(old.twist, drive.twist)) return true;
    b3Joint_SetDrive(id, &drive);
    b3Joint_WakeBodies(id);
    note('j', &c->id, sizeof c->id);
    note('j', &drive.drive, sizeof drive.drive);
    note('j', &drive.twist, sizeof drive.twist);
    note('j', &drive.speed, sizeof drive.speed);
    note('j', &drive.velocity, sizeof drive.velocity);
    const uint8_t of = (uint8_t)(drive.acceleration | drive.forceLimit << 1);
    note('j', &of, sizeof of);
    note('j', &drive.enable, sizeof drive.enable);
    return true;
}

typedef struct {
    float linearHertz;
    float angularHertz;
    float linearDampingRatio;
    float angularDampingRatio;
} weld_joint;

bool b3t_sync_weld_joint(joint_component *c, int64_t a, int64_t b, const weld_joint *s, purr_resident *state)
{
    (void)state;
    b3WeldJointDef def = b3DefaultWeldJointDef();
    if (!c->enabled) { joint_reject(c); return true; }
    if (!joint_base(c, a, b, &def.base)) return joint_refuse(c, a, b, "weld");
    if (!joint_least(s->linearHertz, "linearHertz") ||
        !joint_least(s->angularHertz, "angularHertz") ||
        !joint_least(s->linearDampingRatio, "linearDampingRatio") ||
        !joint_least(s->angularDampingRatio, "angularDampingRatio")) return joint_refuse(c, a, b, "weld");
    def.linearHertz = s->linearHertz;
    def.angularHertz = s->angularHertz;
    def.linearDampingRatio = s->linearDampingRatio;
    def.angularDampingRatio = s->angularDampingRatio;
    b3JointId id = joint_existing(c, &def.base, b3_weldJoint);
    if (!id.index1) {
        id = b3CreateWeldJoint(active->id, &def);
        c->id = handle(id.index1, id.generation);
        note('J', &c->id, sizeof c->id);
        note('J', &a, sizeof a); note('J', &b, sizeof b);
        note('J', &def.base.localFrameA.p, sizeof def.base.localFrameA.p); note('J', &def.base.localFrameA.q, sizeof def.base.localFrameA.q);
        note('J', &def.base.localFrameB.p, sizeof def.base.localFrameB.p); note('J', &def.base.localFrameB.q, sizeof def.base.localFrameB.q);
        note('J', &def.base.constraintHertz, sizeof def.base.constraintHertz);
        note('J', &def.base.constraintDampingRatio, sizeof def.base.constraintDampingRatio);
        note('J', &def.base.collideConnected, sizeof def.base.collideConnected);
        note('J', &def.linearHertz, sizeof def.linearHertz);
        note('J', &def.angularHertz, sizeof def.angularHertz);
        note('J', &def.linearDampingRatio, sizeof def.linearDampingRatio);
        note('J', &def.angularDampingRatio, sizeof def.angularDampingRatio);
        b3Joint_WakeBodies(id);
        return true;
    }
    bool changed = joint_update_base(id, &def.base);
    if (b3WeldJoint_GetLinearHertz(id) != def.linearHertz) { b3WeldJoint_SetLinearHertz(id, def.linearHertz); changed = true; }
    if (b3WeldJoint_GetAngularHertz(id) != def.angularHertz) { b3WeldJoint_SetAngularHertz(id, def.angularHertz); changed = true; }
    if (b3WeldJoint_GetLinearDampingRatio(id) != def.linearDampingRatio) { b3WeldJoint_SetLinearDampingRatio(id, def.linearDampingRatio); changed = true; }
    if (b3WeldJoint_GetAngularDampingRatio(id) != def.angularDampingRatio) { b3WeldJoint_SetAngularDampingRatio(id, def.angularDampingRatio); changed = true; }
    if (changed) {
        b3Joint_WakeBodies(id);
        note('j', &def.base.localFrameA.p, sizeof def.base.localFrameA.p); note('j', &def.base.localFrameA.q, sizeof def.base.localFrameA.q);
        note('j', &def.base.localFrameB.p, sizeof def.base.localFrameB.p); note('j', &def.base.localFrameB.q, sizeof def.base.localFrameB.q);
        note('j', &def.base.constraintHertz, sizeof def.base.constraintHertz);
        note('j', &def.base.constraintDampingRatio, sizeof def.base.constraintDampingRatio);
        note('j', &def.base.collideConnected, sizeof def.base.collideConnected);
        note('j', &c->id, sizeof c->id);
        note('j', &def.linearHertz, sizeof def.linearHertz);
        note('j', &def.angularHertz, sizeof def.angularHertz);
        note('j', &def.linearDampingRatio, sizeof def.linearDampingRatio);
        note('j', &def.angularDampingRatio, sizeof def.angularDampingRatio);
    }
    return true;
}

typedef struct {
    float suspensionHertz;
    float suspensionDampingRatio;
    float lowerSuspensionLimit;
    float upperSuspensionLimit;
    float maxSpinTorque;
    float spinSpeed;
    float steeringHertz;
    float steeringDampingRatio;
    float targetSteeringAngle;
    float maxSteeringTorque;
    float lowerSteeringLimit;
    float upperSteeringLimit;
    bool enableSuspensionSpring;
    bool enableSuspensionLimit;
    bool enableSpinMotor;
    bool enableSteering;
    bool enableSteeringLimit;
} wheel_joint;

bool b3t_sync_wheel_joint(joint_component *c, int64_t a, int64_t b, const wheel_joint *s, purr_resident *state)
{
    (void)state;
    b3WheelJointDef def = b3DefaultWheelJointDef();
    if (!c->enabled) { joint_reject(c); return true; }
    if (!joint_base(c, a, b, &def.base)) return joint_refuse(c, a, b, "wheel joint");
    if (!joint_least(s->suspensionHertz, "suspensionHertz") ||
        !joint_least(s->suspensionDampingRatio, "suspensionDampingRatio") ||
        !joint_any(s->lowerSuspensionLimit, "lowerSuspensionLimit") ||
        !joint_any(s->upperSuspensionLimit, "upperSuspensionLimit") ||
        !joint_least(s->maxSpinTorque, "maxSpinTorque") ||
        !joint_any(s->spinSpeed, "spinSpeed") ||
        !joint_least(s->steeringHertz, "steeringHertz") ||
        !joint_least(s->steeringDampingRatio, "steeringDampingRatio") ||
        !joint_any(s->targetSteeringAngle, "targetSteeringAngle") ||
        !joint_least(s->maxSteeringTorque, "maxSteeringTorque") ||
        !joint_any(s->lowerSteeringLimit, "lowerSteeringLimit") ||
        !joint_any(s->upperSteeringLimit, "upperSteeringLimit")) return joint_refuse(c, a, b, "wheel joint");
    def.suspensionHertz = s->suspensionHertz;
    def.suspensionDampingRatio = s->suspensionDampingRatio;
    def.lowerSuspensionLimit = s->lowerSuspensionLimit;
    def.upperSuspensionLimit = s->upperSuspensionLimit;
    joint_order(&def.lowerSuspensionLimit, &def.upperSuspensionLimit);
    def.maxSpinTorque = s->maxSpinTorque;
    def.spinSpeed = s->spinSpeed;
    def.steeringHertz = s->steeringHertz;
    def.steeringDampingRatio = s->steeringDampingRatio;
    def.targetSteeringAngle = s->targetSteeringAngle;
    def.maxSteeringTorque = s->maxSteeringTorque;
    def.lowerSteeringLimit = s->lowerSteeringLimit;
    def.upperSteeringLimit = s->upperSteeringLimit;
    joint_order(&def.lowerSteeringLimit, &def.upperSteeringLimit);
    def.enableSuspensionSpring = s->enableSuspensionSpring;
    def.enableSuspensionLimit = s->enableSuspensionLimit;
    def.enableSpinMotor = s->enableSpinMotor;
    def.enableSteering = s->enableSteering;
    def.enableSteeringLimit = s->enableSteeringLimit;
    b3JointId id = joint_existing(c, &def.base, b3_wheelJoint);
    if (!id.index1) {
        id = b3CreateWheelJoint(active->id, &def);
        c->id = handle(id.index1, id.generation);
        note('J', &c->id, sizeof c->id);
        note('J', &a, sizeof a); note('J', &b, sizeof b);
        note('J', &def.base.localFrameA.p, sizeof def.base.localFrameA.p); note('J', &def.base.localFrameA.q, sizeof def.base.localFrameA.q);
        note('J', &def.base.localFrameB.p, sizeof def.base.localFrameB.p); note('J', &def.base.localFrameB.q, sizeof def.base.localFrameB.q);
        note('J', &def.base.constraintHertz, sizeof def.base.constraintHertz);
        note('J', &def.base.constraintDampingRatio, sizeof def.base.constraintDampingRatio);
        note('J', &def.base.collideConnected, sizeof def.base.collideConnected);
        note('J', &def.suspensionHertz, sizeof def.suspensionHertz);
        note('J', &def.suspensionDampingRatio, sizeof def.suspensionDampingRatio);
        note('J', &def.lowerSuspensionLimit, sizeof def.lowerSuspensionLimit);
        note('J', &def.upperSuspensionLimit, sizeof def.upperSuspensionLimit);
        note('J', &def.maxSpinTorque, sizeof def.maxSpinTorque);
        note('J', &def.spinSpeed, sizeof def.spinSpeed);
        note('J', &def.steeringHertz, sizeof def.steeringHertz);
        note('J', &def.steeringDampingRatio, sizeof def.steeringDampingRatio);
        note('J', &def.targetSteeringAngle, sizeof def.targetSteeringAngle);
        note('J', &def.maxSteeringTorque, sizeof def.maxSteeringTorque);
        note('J', &def.lowerSteeringLimit, sizeof def.lowerSteeringLimit);
        note('J', &def.upperSteeringLimit, sizeof def.upperSteeringLimit);
        note('J', &def.enableSuspensionSpring, sizeof def.enableSuspensionSpring);
        note('J', &def.enableSuspensionLimit, sizeof def.enableSuspensionLimit);
        note('J', &def.enableSpinMotor, sizeof def.enableSpinMotor);
        note('J', &def.enableSteering, sizeof def.enableSteering);
        note('J', &def.enableSteeringLimit, sizeof def.enableSteeringLimit);
        b3Joint_WakeBodies(id);
        return true;
    }
    bool changed = joint_update_base(id, &def.base);
    if (b3WheelJoint_IsSuspensionEnabled(id) != def.enableSuspensionSpring) { b3WheelJoint_EnableSuspension(id, def.enableSuspensionSpring); changed = true; }
    if (b3WheelJoint_GetSuspensionHertz(id) != def.suspensionHertz) { b3WheelJoint_SetSuspensionHertz(id, def.suspensionHertz); changed = true; }
    if (b3WheelJoint_GetSuspensionDampingRatio(id) != def.suspensionDampingRatio) { b3WheelJoint_SetSuspensionDampingRatio(id, def.suspensionDampingRatio); changed = true; }
    if (b3WheelJoint_IsSuspensionLimitEnabled(id) != def.enableSuspensionLimit) { b3WheelJoint_EnableSuspensionLimit(id, def.enableSuspensionLimit); changed = true; }
    if (b3WheelJoint_IsSpinMotorEnabled(id) != def.enableSpinMotor) { b3WheelJoint_EnableSpinMotor(id, def.enableSpinMotor); changed = true; }
    if (b3WheelJoint_GetMaxSpinTorque(id) != def.maxSpinTorque) { b3WheelJoint_SetMaxSpinTorque(id, def.maxSpinTorque); changed = true; }
    if (b3WheelJoint_GetSpinMotorSpeed(id) != def.spinSpeed) { b3WheelJoint_SetSpinMotorSpeed(id, def.spinSpeed); changed = true; }
    if (b3WheelJoint_IsSteeringEnabled(id) != def.enableSteering) { b3WheelJoint_EnableSteering(id, def.enableSteering); changed = true; }
    if (b3WheelJoint_GetSteeringHertz(id) != def.steeringHertz) { b3WheelJoint_SetSteeringHertz(id, def.steeringHertz); changed = true; }
    if (b3WheelJoint_GetSteeringDampingRatio(id) != def.steeringDampingRatio) { b3WheelJoint_SetSteeringDampingRatio(id, def.steeringDampingRatio); changed = true; }
    if (b3WheelJoint_GetTargetSteeringAngle(id) != def.targetSteeringAngle) { b3WheelJoint_SetTargetSteeringAngle(id, def.targetSteeringAngle); changed = true; }
    if (b3WheelJoint_GetMaxSteeringTorque(id) != def.maxSteeringTorque) { b3WheelJoint_SetMaxSteeringTorque(id, def.maxSteeringTorque); changed = true; }
    if (b3WheelJoint_IsSteeringLimitEnabled(id) != def.enableSteeringLimit) { b3WheelJoint_EnableSteeringLimit(id, def.enableSteeringLimit); changed = true; }
    if (b3WheelJoint_GetLowerSuspensionLimit(id) != def.lowerSuspensionLimit || b3WheelJoint_GetUpperSuspensionLimit(id) != def.upperSuspensionLimit) {
        b3WheelJoint_SetSuspensionLimits(id, def.lowerSuspensionLimit, def.upperSuspensionLimit); changed = true;
    }
    if (b3WheelJoint_GetLowerSteeringLimit(id) != def.lowerSteeringLimit || b3WheelJoint_GetUpperSteeringLimit(id) != def.upperSteeringLimit) {
        b3WheelJoint_SetSteeringLimits(id, def.lowerSteeringLimit, def.upperSteeringLimit); changed = true;
    }
    if (changed) {
        b3Joint_WakeBodies(id);
        note('j', &def.base.localFrameA.p, sizeof def.base.localFrameA.p); note('j', &def.base.localFrameA.q, sizeof def.base.localFrameA.q);
        note('j', &def.base.localFrameB.p, sizeof def.base.localFrameB.p); note('j', &def.base.localFrameB.q, sizeof def.base.localFrameB.q);
        note('j', &def.base.constraintHertz, sizeof def.base.constraintHertz);
        note('j', &def.base.constraintDampingRatio, sizeof def.base.constraintDampingRatio);
        note('j', &def.base.collideConnected, sizeof def.base.collideConnected);
        note('j', &c->id, sizeof c->id);
        note('j', &def.suspensionHertz, sizeof def.suspensionHertz);
        note('j', &def.suspensionDampingRatio, sizeof def.suspensionDampingRatio);
        note('j', &def.lowerSuspensionLimit, sizeof def.lowerSuspensionLimit);
        note('j', &def.upperSuspensionLimit, sizeof def.upperSuspensionLimit);
        note('j', &def.maxSpinTorque, sizeof def.maxSpinTorque);
        note('j', &def.spinSpeed, sizeof def.spinSpeed);
        note('j', &def.steeringHertz, sizeof def.steeringHertz);
        note('j', &def.steeringDampingRatio, sizeof def.steeringDampingRatio);
        note('j', &def.targetSteeringAngle, sizeof def.targetSteeringAngle);
        note('j', &def.maxSteeringTorque, sizeof def.maxSteeringTorque);
        note('j', &def.lowerSteeringLimit, sizeof def.lowerSteeringLimit);
        note('j', &def.upperSteeringLimit, sizeof def.upperSteeringLimit);
        note('j', &def.enableSuspensionSpring, sizeof def.enableSuspensionSpring);
        note('j', &def.enableSuspensionLimit, sizeof def.enableSuspensionLimit);
        note('j', &def.enableSpinMotor, sizeof def.enableSpinMotor);
        note('j', &def.enableSteering, sizeof def.enableSteering);
        note('j', &def.enableSteeringLimit, sizeof def.enableSteeringLimit);
    }
    return true;
}

// Joints measured over the whole step, as PhysX measures one (Measured, MeasureJoints and BreakJoints; box3d/CHANGES.md,
// Joints measured over a step). MeasureJoints asks for each measured joint before the step; the step takes what was
// asked (measure_ask, from b3t_step) and adds up what each held after each substep; BreakJoints reads the step's mean
// after it (b3t_read_measure). All of it is the process's, not the match's: every tick asks again, and the step takes
// the asking whether or not it steps, so nothing here outlives the tick that made it, and a snapshot, a rollback or a
// joining client has nothing of it to carry. A game with no measured joint asks for nothing, and the step is handed
// nothing (b3World_MeasureJoints is never called). A joint is asked for once an asking, however many ticks ask before a
// step takes it (a tick whose Simulate doesn't step), so the list is never longer than the world's joints.
static int64_t *measure_asked; // The joints asked for this tick, by their ids
static int32_t measure_asked_count, measure_asked_room;
static uint32_t *measure_marks; // By a joint's index, the asking it was last asked in
static bool *measure_owns;      // ...and whether as its body's own (Measured.own)
static int32_t measure_marks_room;
static uint32_t measure_asking = 1; // This asking, which the next step takes
static int64_t *measure_ids; // The last step's, by slot: the joint, and what it held added up over the substeps
static b3Vec3 *measure_forces, *measure_torques;
static bool *measure_solved, *measure_undriven;
static int32_t measure_count, measure_room;
static int *measure_slots; // By a joint's index in the world, its slot in the last step's, or -1
static int32_t measure_top, measure_slots_room;
static int32_t measure_substeps;

void b3t_measure_joint(const int64_t id, const bool own, purr_resident *state)
{
    (void)state;
    if (!active || id == 0 || !b3Joint_IsValid(joint_of(id))) return;
    const int32_t index = (int32_t)(uint32_t)id - 1;
    while (measure_marks_room <= index) {
        const int32_t room = measure_marks_room;
        int32_t same = room;
        measure_owns = grown(measure_owns, room, &same, sizeof *measure_owns);
        measure_marks = grown(measure_marks, room, &measure_marks_room, sizeof *measure_marks);
        memset(measure_marks + room, 0, (size_t)(measure_marks_room - room) * sizeof *measure_marks);
    }
    measure_owns[index] = own;
    if (measure_marks[index] == measure_asking) return;
    measure_marks[index] = measure_asking;
    measure_asked = grown(measure_asked, measure_asked_count, &measure_asked_room, sizeof *measure_asked);
    measure_asked[measure_asked_count++] = id;
}

// The next asking: each joint can be asked for again. Its count goes round in 4 billion steps, when the marks are
// cleared so that none says the new one
static void measure_next(void)
{
    measure_asked_count = 0;
    if (++measure_asking != 0) return;
    measure_asking = 1;
    if (measure_marks) memset(measure_marks, 0, (size_t)measure_marks_room * sizeof *measure_marks);
}

// What the tick asked for, handed to the step about to run: a joint still in the world each, its slot by its index
static void measure_ask(world *w, const int32_t substeps)
{
    const int32_t asked = measure_asked_count;
    measure_next();
    measure_count = 0;
    measure_top = 0;
    if (asked == 0) return;
    for (int32_t i = 0; i < asked; i++) {
        const int32_t index = (int32_t)(uint32_t)measure_asked[i] - 1;
        if (index >= measure_top && b3Joint_IsValid(joint_of(measure_asked[i]))) measure_top = index + 1;
    }
    if (measure_top == 0) return;
    while (measure_slots_room < measure_top) measure_slots = grown(measure_slots, measure_slots_room, &measure_slots_room, sizeof *measure_slots);
    for (int32_t i = 0; i < measure_top; i++) measure_slots[i] = -1;
    while (measure_room < asked) {
        const int32_t room = measure_room;
        measure_ids = grown(measure_ids, room, &measure_room, sizeof *measure_ids);
        int32_t same = room;
        measure_forces = grown(measure_forces, room, &same, sizeof *measure_forces);
        same = room;
        measure_torques = grown(measure_torques, room, &same, sizeof *measure_torques);
        same = room;
        measure_solved = grown(measure_solved, room, &same, sizeof *measure_solved);
        same = room;
        measure_undriven = grown(measure_undriven, room, &same, sizeof *measure_undriven);
    }
    for (int32_t i = 0; i < asked; i++) {
        const int64_t id = measure_asked[i];
        const int32_t index = (int32_t)(uint32_t)id - 1;
        if (!b3Joint_IsValid(joint_of(id)) || measure_slots[index] >= 0) continue;
        measure_slots[index] = measure_count;
        measure_ids[measure_count] = id;
        measure_forces[measure_count] = b3Vec3_zero;
        measure_torques[measure_count] = b3Vec3_zero;
        measure_solved[measure_count] = false;
        measure_undriven[measure_count] = measure_owns[index];
        measure_count++;
    }
    measure_substeps = substeps > 1 ? substeps : 1;
    const b3JointMeasures measures = {measure_slots, measure_top, measure_forces, measure_torques, measure_solved, measure_undriven};
    b3World_MeasureJoints(w->id, &measures);
}

// A tick whose world didn't step: nothing was measured, and what was asked goes with it
static void measure_drop(void)
{
    measure_next();
    measure_count = 0;
    measure_top = 0;
}

// A joint's mean over the last step, for BreakJoints: none for a joint that step didn't solve (its bodies asleep,
// or not asked for), which keeps what it had
typedef struct {
    purr_float3 force, torque;
    bool solved;
    uint8_t padding[3];
} joint_measure;
_Static_assert(sizeof(joint_measure) == 28, "JointMeasure must match its generated layout");

joint_measure b3t_read_measure(const int64_t id)
{
    joint_measure m = {0};
    if (!active || id == 0) return m;
    const int32_t index = (int32_t)(uint32_t)id - 1;
    if (index < 0 || index >= measure_top) return m;
    const int slot = measure_slots[index];
    if (slot < 0 || measure_ids[slot] != id || !measure_solved[slot]) return m;
    const float n = (float)measure_substeps;
    const b3Vec3 f = measure_forces[slot], t = measure_torques[slot];
    m.force = (purr_float3){f.x / n, f.y / n, f.z / n};
    m.torque = (purr_float3){t.x / n, t.y / n, t.z / n};
    m.solved = true;
    return m;
}
