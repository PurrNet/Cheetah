// Bodies sent to a place over a step (box2d.purr, Target and MoveTargets; Unity's Rigidbody2D.MovePosition and
// MoveRotation). Included by bridge.c, whose step sends what MoveTargets found sent and lands it.
//
// As Unity's 2D does, a body of either type is given the speeds that take it to the place over the step, and once the
// step has taken it, it gets back the ones those replaced: a body still moving goes on as it went. They're Unity's
// speeds, not b2Body_SetTargetTransform's: the speed is its place's way to where it's sent, which its centre goes too,
// and the spin its turn's, so a dynamic body whose centre is off its place turns about its centre as Unity's does (a
// kinematic one's centre is its place, in Box2D and in Unity's); and the spin is made for Box2D's substeps, each of
// which turns a body atan(h*w), so the step turns it all the way. The turn is the framework's own sines (rot_of), as
// every angle the package is given is. A kinematic body is put at its place after the step, to
// the bit, and turned as it was turned (land_targets); a dynamic one is where the step left it, with gravity and what
// was in its way in that, as Unity's is. Only what code sent is replaced: a body only moved keeps its spin through the
// step, and one only turned its speed. Leave is told what each was left with: what the step's move event says of it is
// from before that.

// A Target, as box2d.purr has it
typedef struct target {
    purr_float2 position;
    float angle;
    bool moves, turns;
    uint8_t padding[2];
} target;
_Static_assert(sizeof(target) == 16 && offsetof(target, moves) == 12, "Target is laid out as box2d.purr has it");

typedef struct aim {
    int64_t body;
    b2WorldTransform target; // Where it's sent, once the step has it: what it isn't sent is where it is
    purr_float2 position;
    float angle;
    bool moves, turns;
    bool goes;       // It's sent to another place, or turned another way, than it has
    b2Vec2 velocity; // What it had before it was sent, which it gets back
    float spin;
} aim;

// The bodies sent this tick, in the order MoveTargets found them (its rows', on one thread), for the step to send and
// land
static aim *aims;
static int32_t aim_count, aim_room;

// For the step: how many were sent this tick, which it sends and lands, and none from here on. A step that finds
// nothing to step drops them with the rest of what it would do, which can't be, as sending one is noted
static int32_t aims_taken(void)
{
    const int32_t count = aim_count;
    aim_count = 0;
    return count;
}

// The system MoveTargets: each body that moves whose target is set, with what it's sent, for the step. It's written in
// C, as what it does is to Box2D's world, and takes Physics to write, which keeps it on one thread: what it sends is
// noted in the order of its rows. A place or a turn that isn't a number is no place to go: the body stays as it is, as
// one sent where it is does. Of a body that isn't sent only the word with the flags is read: no Target is written here, and
// SpendTargets clears them after the step.
void b2t_move_targets(purr_rows *rows, physics *p)
{
    (void)p;
    if (!active) return;
    const uint32_t count = purr_rows_count(rows);
    const body_fields f = fields_of(rows);
    const purr_entity *entities = purr_rows_entities(rows);
    const uint32_t *set = (const uint32_t *)purr_rows_ints(rows, 1, offsetof(target, moves));
    for (uint32_t i = 0; i < count; i++) {
        if (!(set[i] & 0x0000ffffu)) continue; // Neither flag, as nearly every body in nearly every tick
        const int64_t on = (int64_t)((uint64_t)(uint32_t)f.id[i] | (uint64_t)(uint32_t)f.id_high[i] << 32);
        if (on == 0 || type_of(f.type[i]) == b2_staticBody) continue;
        target t;
        purr_rows_get(rows, 1, i, &t);
        const bool placed = !t.moves || (number_good(t.position.x) && number_good(t.position.y));
        if (!placed || (t.turns && !number_good(t.angle))) {
            const purr_float2 at = {f.x[i], f.y[i]};
            if (!placed) number_refused(&entities[i], at, number_wrong(t.position), "place to move to", "so it isn't moved");
            else number_refused(&entities[i], at, t.angle, "angle to turn to", "so it isn't turned");
            continue;
        }
        const uint8_t sent = (uint8_t)((t.moves ? 1u : 0u) | (t.turns ? 2u : 0u));
        note('M', &on, sizeof on);
        note('M', &sent, sizeof sent);
        if (t.moves) note('M', &t.position, sizeof t.position);
        if (t.turns) note('M', &t.angle, sizeof t.angle);
        aims = grown(aims, aim_count, &aim_room, sizeof *aims);
        aims[aim_count++] = (aim){.body = on, .position = t.position, .angle = t.angle, .moves = t.moves, .turns = t.turns};
    }
}

// For the step, just before it: each body sent, given its speeds now, after Enter has it where its component says and
// everything else that's done to it before the step is done. It's woken first, with what it touches, as a body code
// moves is (sync_body): Box2D would leave one that's asleep where it is, and what rests on one asleep where the body
// went from under it. The spin is the one whose `substeps` turns of atan(h*w) make the turn, the shorter way round,
// while each is under an eighth of a turn; past that Box2D's cap (B2_MAX_ROTATION a step) holds it anyway.
static void send_targets(const world *w, const int32_t count, const float dt, const int32_t substeps)
{
    const float parts = (float)(substeps > 0 ? substeps : 1);
    for (int32_t i = 0; i < count; i++) {
        aim *a = &aims[i];
        const b2BodyId id = body_of(w, a->body);
        if (!b2Body_IsValid(id) || b2Body_GetType(id) == b2_staticBody) continue;
        b2Body_SetAwake(id, true);
        b2Body_WakeTouching(id);
        const b2WorldTransform at = b2Body_GetTransform(id);
        a->velocity = b2Body_GetLinearVelocity(id);
        a->spin = b2Body_GetAngularVelocity(id);
        a->target = (b2WorldTransform){a->moves ? b2ToPos((b2Vec2){a->position.x, a->position.y}) : at.p,
                                       a->turns ? rot_of(a->angle) : at.q};
        a->goes = a->target.p.x != at.p.x || a->target.p.y != at.p.y || a->target.q.c != at.q.c || a->target.q.s != at.q.s;
        if (a->moves) b2Body_SetLinearVelocity(id, b2MulSV(1.0f / dt, b2SubPos(a->target.p, at.p)));
        if (a->turns) {
            const b2Rot q = at.q, t = a->target.q;
            const float turn = purr_atan2_f(q.c * t.s - q.s * t.c, q.c * t.c + q.s * t.s);
            const float part = turn / parts;
            const float spin = purr_abs_f(part) < 0.25f * B2_PI ? parts * purr_tan_f(part) / dt : turn / dt;
            b2Body_SetAngularVelocity(id, spin);
        }
        start_of(a->body);
    }
}

// After the step: each body sent in it with the speeds it had back, where its target took them, a kinematic one put
// where it was sent and turned as it was turned (the half not sent is where its own speed took it, as any kinematic
// body's is), in the order they were sent, and noted for Leave as it was left. It follows from what MoveTargets noted.
// One that's sent so slowly that Box2D put it to sleep (under 5 cm a second for half a second) is on its way still, and
// awake. One that was sent where it was and is asleep is left as it is, as the step's own are.
static void land_targets(const world *w, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        const aim *a = &aims[i];
        const b2BodyId id = body_of(w, a->body);
        if (!b2Body_IsValid(id) || b2Body_GetType(id) == b2_staticBody) continue;
        if (a->goes) b2Body_SetAwake(id, true);
        if (!b2Body_IsAwake(id)) continue;
        if (b2Body_GetType(id) == b2_kinematicBody) {
            const b2WorldTransform at = b2Body_GetTransform(id);
            const b2Pos p = a->moves ? a->target.p : at.p;
            const b2Rot q = a->turns ? a->target.q : at.q;
            if (p.x != at.p.x || p.y != at.p.y || q.c != at.q.c || q.s != at.q.s) b2Body_SetTransform(id, p, q);
        }
        if (a->moves) {
            const b2Vec2 now = b2Body_GetLinearVelocity(id);
            if (now.x != a->velocity.x || now.y != a->velocity.y) b2Body_SetLinearVelocity(id, a->velocity);
        }
        if (a->turns && b2Body_GetAngularVelocity(id) != a->spin) b2Body_SetAngularVelocity(id, a->spin);
        const b2WorldTransform at = b2Body_GetTransform(id);
        const b2Vec2 left_with = b2Body_GetLinearVelocity(id);
        left *l = left_at((uint32_t)id.index1);
        l->id = a->body;
        l->step = stepped;
        l->awake = true;
        l->x = (float)at.p.x;
        l->y = (float)at.p.y;
        l->angle = b2Rot_GetAngle(at.q);
        l->vx = left_with.x;
        l->vy = left_with.y;
        l->spin = b2Body_GetAngularVelocity(id);
    }
}

// For tests: Box2D's own place, angle and speeds of a body (x, y, angle, vx, vy, spin), false where there's none
bool b2t_body_motion(const int64_t on, float *out)
{
    if (!active || on == 0) return false;
    const b2BodyId id = body_of(active, on);
    if (!b2Body_IsValid(id)) return false;
    const b2WorldTransform at = b2Body_GetTransform(id);
    const b2Vec2 velocity = b2Body_GetLinearVelocity(id);
    out[0] = (float)at.p.x;
    out[1] = (float)at.p.y;
    out[2] = b2Rot_GetAngle(at.q);
    out[3] = velocity.x;
    out[4] = velocity.y;
    out[5] = b2Body_GetAngularVelocity(id);
    return true;
}
