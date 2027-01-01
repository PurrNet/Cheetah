// Kinematic bodies sent to a place over a step (box3d.purr, Target and MoveTargets; Unity's Rigidbody.MovePosition
// and MoveRotation). Included by bridge.c ahead of the step, which lands what's sent here.
//
// Box3D's b3Body_SetTargetTransform gives a kinematic body the speeds that take it from where it is to the place over
// a step of the length it's told. The step integrates them, over its substeps, to a hair of the place: the turn most,
// as a quaternion integrated in parts isn't the one it was aimed at. So after the step each is put at the place, to the
// bit, and Box3D's body stilled, so that nothing moves it in the next step but what code writes. What it's told Leave of
// it (land_targets) is that place and how fast the step took it there, as every engine says of a kinematic body it moves:
// its component has those speeds until the next step, which leaves its own, marked as speeds Box3D doesn't have (SENT).
// Let go of before then, it goes on at them (sync_body), as in Unity (6000.0.85f2), Godot and Unreal.

// A Target, as box3d.purr has it
typedef struct target {
    purr_float3 position;
    purr_quaternion rotation;
    bool moves, turns;
    uint8_t padding[2];
} target;
_Static_assert(sizeof(target) == 32 && offsetof(target, moves) == 28, "Target is laid out as box3d.purr has it");

// Which of the two a target sets, in the word its flags are in
#define TARGET_SET 0x0000ffffu

// The system PlaceTargets: each body that isn't kinematic put where its target says, before Enter tells Box3D what code
// wrote. Only the word with the flags is read of a body that isn't sent, and nothing is written for it. Each goes by
// itself, so a chunk is done with as it's asked about (purr/rows.h, By chunk), and one where none is set is kept by what
// those words hold.
void b3t_place_targets(purr_rows *rows)
{
    const uint64_t key = content_key(rows, 'T', 1, offsetof(target, moves), sizeof(uint32_t));
    if (kept_seen(key)) return;
    const uint32_t count = purr_rows_count(rows);
    bool none = true;
    const uint32_t *set = (const uint32_t *)purr_rows_ints(rows, 1, offsetof(target, moves));
    for (uint32_t i = 0; i < count; i++) {
        if (!(set[i] & TARGET_SET)) continue;
        none = false;
        if (!purr_rows_has(rows, i)) continue;
        body b;
        purr_rows_get(rows, 0, i, &b);
        if (b.type == (int32_t)b3_kinematicBody) continue;
        target to;
        purr_rows_get(rows, 1, i, &to);
        if (to.moves) b.position = to.position;
        if (to.turns) b.rotation = to.rotation;
        purr_rows_set(rows, 0, i, &b);
    }
    if (none) kept_add(key);
}

typedef struct aim {
    int64_t body;
    b3WorldTransform target;
    b3Vec3 velocity, spin; // How fast the step takes it there
} aim;

// The bodies sent this tick, in the order MoveTargets sent them (its rows', on one thread), for the step to land
static aim *aims;
static int32_t aim_count, aim_room;

// For the step: how many were sent this tick, which it lands (land_targets), and none from here on. A step that finds
// nothing to step drops them with the rest of what it would do, which can't be, as sending one is noted
static int32_t aims_taken(void)
{
    const int32_t count = aim_count;
    aim_count = 0;
    return count;
}

// How fast a turn from one rotation to another is around each axis, over a time, the short way: its angle by the time,
// as the engines have it. The speed Box3D steps it by (b3Body_SetTargetTransform) is less the farther it turns
static b3Vec3 turning(const b3Quat from, const b3Quat to, const float dt)
{
    b3Quat by = b3MulQuat(to, b3Conjugate(from));
    if (by.s < 0) by = b3NegateQuat(by);
    const float half = b3Length(by.v); // The sine of half the angle
    if (!(half > 0)) return (b3Vec3){0, 0, 0};
    return b3MulSV(2.0f * purr_atan2_f(half, by.s) / (half * dt), by.v);
}

// The system MoveTargets, for one kinematic body whose target is set: given its speeds now, after Enter has it where
// its component says and everything else that's done to it before the step is done. It's woken first, with what it
// touches, as a body code moves is (wake_moved): Box3D would leave one that's asleep where it is for a short way, and
// what rests on one asleep where the body went from under it. A place or a turn that isn't a number is no place to
// go: the body stays as it is, as one sent where it is does, and an error says so once.
void b3t_move_to(const purr_entity entity, const int64_t on, const purr_float3 position, const purr_quaternion rotation, const float dt, purr_resident *state)
{
    (void)state;
    if (!active || on == 0 || !(dt > 0)) return;
    if (!numbers_good3(position) || !turn_good(rotation)) {
        const b3BodyId at = body_of(active, on);
        const purr_float3 place = b3Body_IsValid(at) ? float3(b3ToVec3(b3Body_GetPosition(at))) : (purr_float3){0, 0, 0};
        if (!numbers_good3(position)) number_refused(&entity, place, number_wrong(position), PURR_NUMBER_ANY, "place to move to", "so it isn't moved");
        else number_refused(&entity, place, turn_wrong(rotation), PURR_NUMBER_ANY, "rotation to turn to", "so it isn't turned");
        return;
    }
    const b3BodyId id = body_of(active, on);
    if (!b3Body_IsValid(id) || b3Body_GetType(id) != b3_kinematicBody) return;
    const b3WorldTransform target = {b3ToPos(vec(position)), quat(rotation)};
    note('M', &on, sizeof on);
    note('M', &position, sizeof position);
    note('M', &rotation, sizeof rotation);
    note('M', &dt, sizeof dt);
    wake_moved(id);
    start_ahead(on, id);
    const b3Vec3 spin = same_turn(turn(b3Body_GetRotation(id)), rotation) ? (b3Vec3){0, 0, 0} : turning(b3Body_GetRotation(id), target.q, dt);
    b3Body_SetTargetTransform(id, target, dt, true);
    aims = grown(aims, aim_count, &aim_room, sizeof *aims);
    aims[aim_count++] = (aim){on, target, b3Body_GetLinearVelocity(id), spin};
}

// After the step: each body sent in it at its place and still, in the order they were sent, and noted for Leave with
// that place and how fast it went there. It follows from what b3t_move_to noted. One that's sent so slowly that Box3D
// put it to sleep (under 5 cm a second for half a second) is on its way still, and awake. One that was sent where it was
// and is asleep is left as it is, and noted for Leave to ask about, as the step's own are.
static void land_targets(const world *w, const int32_t count)
{
    static const b3Vec3 stilled = {0, 0, 0};
    for (int32_t i = 0; i < count; i++) {
        const aim *a = &aims[i];
        const b3BodyId id = body_of(w, a->body);
        if (!b3Body_IsValid(id) || b3Body_GetType(id) != b3_kinematicBody) continue;
        left *l = left_at((uint32_t)a->body);
        l->id = a->body;
        l->sent = !(none(float3(a->velocity)) && none(float3(a->spin)));
        if (l->sent) wake(id);
        l->awake = b3Body_IsAwake(id);
        if (!l->awake) continue;
        // One that fell asleep with a body code put to sleep wasn't in the step: what's noted of it is an older step's
        l->sleep_time = b3GetBodyFullId(b3GetWorld(w->id.index1 - 1), id)->sleepTime;
        const b3WorldTransform at = b3Body_GetTransform(id);
        if (!same(float3(b3ToVec3(at.p)), float3(b3ToVec3(a->target.p))) || !same_turn(turn(at.q), turn(a->target.q)))
            b3Body_SetTransform(id, a->target.p, a->target.q);
        if (!none(float3(b3Body_GetLinearVelocity(id)))) b3Body_SetLinearVelocity(id, stilled);
        if (!none(float3(b3Body_GetAngularVelocity(id)))) b3Body_SetAngularVelocity(id, stilled);
        place_of(l->place, a->target.p, a->target.q, a->velocity, a->spin);
    }
}

// For tests: Box3D's own place, turn and speeds of a body (13 floats, as Body keeps them), false where there's none
bool b3t_body_motion(const int64_t on, float *out)
{
    if (!active || on == 0) return false;
    const b3BodyId id = body_of(active, on);
    if (!b3Body_IsValid(id)) return false;
    const b3WorldTransform at = b3Body_GetTransform(id);
    place_of(out, at.p, at.q, b3Body_GetLinearVelocity(id), b3Body_GetAngularVelocity(id));
    return true;
}
