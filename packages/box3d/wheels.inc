// Wheels (box3d.purr, Wheel; Unity's WheelCollider): each is a ray down its suspension to the ground, a spring that
// holds its share of the body up, and a tire that grips by how far it slips. Included by bridge.c after targets.inc.
//
// The model is Unity's, which is PhysX's vehicle: what each part does was measured against Unity 6000.0.85f2 and
// checked number by number. A
// step goes so:
//
// - Look: every wheel of a body Box3D has in its world, with the body it's on, in the order of their rows. A body
//   that's asleep stays so, and its wheels as they were, unless one of them has a reason to wake it (stirs).
// - Gather: the wheels of the bodies that are awake or were just woken, out of their rows.
// - Roll: each body with wheels by itself, so on as many threads as there are. The rays are cast once, against the
//   world as the step is about to start from it; the ground is the plane each met. Then the step is taken in smaller
//   ones: the springs' and the tires' forces from where the body and the wheels are now, what holds a wheel that stands
//   still (hold) and one at the end of its travel (stop), the body moved by them and by gravity, and the wheels spun.
// - Apply: all that the wheels gave the body, as one force and one torque over the whole step, for Box3D to add to
//   whatever else moves it. One thread, in the order the bodies were gathered.
// - Write: each wheel as the step left it, into its rows.
//
// The body is moved here only to find the forces. PhysX sets the body's speeds from its own small steps before the step;
// Box3D takes the step in small ones of its own (Physics.substeps), and a speed set ahead of them would leave a body
// at rest a little speed after every step, which would never sleep. A force over the step that's equal to its weight
// leaves none.
//
// A wheel whose tire is Firm goes by another model in the same step: Bullet's raycast vehicle, which Godot's VehicleBody3D is
// (firm_forces, hold_firm).
//
// Nothing here is kept between ticks but what Wheel has, and all that's done to C's world is noted.

typedef struct tire {
    float extremum_slip, extremum_value, asymptote_slip, asymptote_value, stiffness;
} tire;

typedef struct wheel {
    // What it is, and what drives it: everything a sleeping body is woken for when it's written (WHEEL_SET)
    purr_float3 center;
    purr_quaternion rotation;
    float radius, mass, damping_rate, suspension_distance, force_app_point_distance;
    float spring, damper, target_position;
    tire forward_friction, sideways_friction;
    float own_sprung_mass;
    float substep_speed;
    int32_t substeps_below, substeps_above;
    float motor_torque, brake_torque, steer_angle;
    int64_t category, mask;
    bool enabled, expansion_limited;
    uint8_t asks; // WHEEL_ASKS_*: what code asked of all its body's wheels since the last step, and what of its filter is its own
    bool off;     // Its entity is (Off)
    int32_t tire; // TIRE_FIRM is Bullet's raycast vehicle's
    float rebound, most_force, sideways_grip; // Of a firm one
    // As the last step left it
    float turned, turned_by; // How far it's turned, less than half a turn either way, and how much of that is the last step's
    int32_t settled; // Everything of the first part, as a number, when the body was last awake
    int64_t ground_body, ground_shape;
    bool grounded, rolled;
    uint8_t holds; // WHEEL_HOLDS_*: what held it still in the last step
    uint8_t padding;
    float spin, compression, sprung_mass;
    float forward_still, sideways_still, forward_hold, sideways_hold;
    purr_float3 point, normal, forward;
    float force, forward_slip, sideways_slip;
    purr_entity ground; // The entity its ground's shape is on (RollWheels)
} wheel;

#define WHEEL_SET offsetof(wheel, turned)

// Every word of it is a field: one of padding would be written back and hashed with whatever was there
_Static_assert(sizeof(tire) == 20 && offsetof(wheel, category) == 128 && offsetof(wheel, enabled) == 144 && offsetof(wheel, tire) == 148
                   && offsetof(wheel, sideways_grip) == 160 && WHEEL_SET == 164 && offsetof(wheel, settled) == 172
                   && offsetof(wheel, ground_body) == 176 && offsetof(wheel, grounded) == 192
                   && offsetof(wheel, spin) == 196 && offsetof(wheel, point) == 224 && offsetof(wheel, force) == 260
                   && offsetof(wheel, ground) == 272 && sizeof(wheel) == 288,
               "Wheel ABI changed");

// A whole row, as purr_rows_get and purr_rows_set have it: in a game with MadeAt or FollowsScale each wheel has the scale it
// was sized by after all of the above (madeAtX), which nothing here goes by
typedef struct wheel_whole {
    wheel w;
    purr_float3 made_at;
} wheel_whole;

enum { TIRE_SLIPS, TIRE_FIRM }; // WheelTire
enum { WHEEL_HOLDS_FORWARD = 1, WHEEL_HOLDS_SIDEWAYS = 2 };
// Its small steps are to be all the wheels'; every wheel is to have its share worked out again; and its own share was
// said since, which stays
enum { WHEEL_ASKS_STEPS = 1, WHEEL_ASKS_SHARES = 2, WHEEL_ASKS_ITS_SHARE = 4, WHEEL_ASKS = 7 }; // 8 and 16: SetWheelCategory, SetWheelMask
// A Car's (DriveCars): the tire holds two thirds as well sideways, as one the handbrake locks; and neither its motor nor its
// brake makes it slip past where it grips best, as traction control and ABS have it
enum { WHEEL_SLIDES = 32, WHEEL_GRIPS = 64 };

#define WHEEL_SOLVES 8          // Times the rows of a body's wheels are gone through in each small step
#define WHEEL_MOST_STEPS 100    // ...and the most small steps a step is taken in
#define WHEEL_LARGEST 1.0e4f    // Meters: a radius or a travel larger is this
#define WHEEL_SLOW 0.2f         // Meters a second: a tire slower than this is standing...
#define WHEEL_STANDS 1.0f       // ...and once it has stood this many seconds it's held
#define WHEEL_FASTEST 1.0e5f    // Meters and radians a second: the most a step's wheels change a body's speeds by
#define WHEEL_STOP 1.0e30f      // The most a wheel at the end of its travel gives: anything
#define WHEEL_WORK 1600u        // What a wheel's step is reckoned at, for sharing them out (purr/jobs.h)

// One of the three ways a wheel can hold its body: against the ground at the end of its travel, and its tire along the
// ground, each way. A row is solved for the speed of the body where it is, along it
typedef struct wheel_row {
    b3Vec3 along;
    b3Vec3 push, turn;  // What an impulse of 1 does to the body's speeds
    b3Vec3 arm;         // `along`'s turning about the body's center
    float inverse;      // An impulse for each meter a second
    float want;         // The speed it's to have
    float least, most;  // The impulse it can give, all told
    float given;
} wheel_row;

// A wheel in the running tick, in the order its row was gathered
typedef struct rolling {
    wheel w;    // Read where its body rolls
    int32_t of; // Its body among `vehicles`, or below 0 where nothing here moves that (NO_VEHICLE, SLEPT_BODY)
    int32_t next; // The next of its body's, or -1
    bool set;   // What's set of it isn't as its row has it: code asked for something of all its body's wheels (answer_wheels)

    // Its settings as numbers the step can use
    bool works;
    b3Vec3 rest;     // Where its center is with its spring at rest, from the body's center of mass, in the body's frame
    b3Vec3 up, side; // Its suspension's way up and its axle's, in the body's frame
    float radius, mass, inertia, up_travel, down_travel, damping, spring, damper, app, motor, brake, share;
    float steer_sine, steer_cosine;
    float top_offset, reach_offset, push_offset, rest_load, forward_peak, side_peak, side_holds, h_over_inertia, spin_denom;
    float rebound, most_force, grip, origin; // Of a firm one; origin is how far above its body's center of mass its position is

    // The ground under it: a plane, and how the body it's on moves
    bool meets, dynamic, ground_moves;
    bool lands; // ...on another shape than the last step left it on, whose entity it's to be told (b3t_new_ground)
    b3Vec3 normal;
    float distance; // The plane's, from where the body's center of mass was as the step began
    b3Vec3 ground_velocity, ground_spin, ground_center;
    int64_t ground;  // The body, and where on it the ray met it
    b3Vec3 ground_point;
    float reaction; // What it's pushed by, as an impulse

    int rows; // Of the small step under way
    wheel_row row[3];
    // Of a firm one: which of its rows push it along and hold it sideways (-1 for none), the most each can give by
    // itself, and how much of what was asked of its friction that didn't give
    int along_row, side_row;
    float along_most, side_most, slips;
} rolling;

// A body with wheels in the running tick
typedef struct vehicle {
    int64_t body;
    int32_t first, last, count;
    bool asleep; // ...and nothing stirred it
    bool woken;  // It was, and one of its wheels did
    bool moves;   // It's dynamic: its wheels move it
    bool given;   // They gave it something
    bool wakeful; // It isn't to fall asleep in this step
    float still;  // How fast its tires may go around for it to fall asleep: Box3D's threshold
    float mass;   // What its wheels share, about this center (b3t_weigh_wheels, for a body that isn't dynamic)
    b3Vec3 middle;
    b3Vec3 force, torque;
} vehicle;

static rolling *wheels;
static int32_t wheel_count, wheel_room;
static int32_t wheel_read, wheel_written; // How far Gather and Write have gone through them
static int32_t *wheel_picks;              // The rows of a run whose wheels roll (picked)
static int32_t wheel_picks_room;
static vehicle *vehicles;
static int32_t vehicle_count, vehicle_room;
static int32_t awake_vehicles, vehicle_wheels; // Vehicles that roll this tick, and wheels on any vehicle
static int32_t slept_wheels;                   // Wheels of the bodies code puts to sleep in this tick
static bool wheels_stepped;                    // RollWheels ran a step in this tick
static int64_t last_ground_shape;              // Cached ground_stirs result across runs of the same tick
static bool last_ground_stirs;
// Which vehicle each body is, found by its index, where `vehicle_rounds` has this tick's number for it
static uint32_t *vehicle_rounds;
static int32_t *vehicle_at;
static uint32_t vehicle_indices, vehicle_round;
static uint32_t wheels_rolled, wheels_rested; // For tests and the measuring tools (b3t_wheels_rolled, b3t_wheels_rested)

// What the step is taken with
typedef struct wheel_step {
    b3World *bw;
    float dt;
    b3Vec3 gravity;
    float gravity_mag;
    float unit; // A meter, in the game's units
    float slow, slip_driven, slip_free, seen_slow, stop_max;
} wheel_step;

static float held_in(const float x, const float low, const float high)
{
    return x > low ? (x < high ? x : high) : low; // A NaN is `low`
}

static bool number(const float x)
{
    return x - x == 0;
}

// A motor's, a brake's or a steering's number, where it is one
static float driven(const float x)
{
    return number(x) ? held_in(x, -1.0e9f, 1.0e9f) : 0.0f;
}

// ---------------------------------------------------------------------------
// Gather

// All that's set of a wheel, as a number: what tells that code wrote something into the wheel of a body at rest
static int32_t wheel_settled(const wheel *w)
{
    const uint64_t of = purr_hash_end(purr_hash_more(PURR_HASH_START, w, WHEEL_SET));
    return (int32_t)(uint32_t)(of ^ of >> 32);
}

// Whether what doesn't move by itself changed in this tick, so that the ground under a wheel at rest may have: a shape
// that came to such a body, went from it or was changed, or such a body that was moved (sync_body)
static bool scenery_changed(void)
{
    if (scenery_moved < 0) {
        scenery_moved = 0;
        for (int32_t i = 0; i < shape_change_count && !scenery_moved; i++) {
            const b3BodyId on = body_of(active, shape_changes[i].body);
            scenery_moved = !b3Body_IsValid(on) || b3Body_GetType(on) != b3_dynamicBody;
        }
    }
    return scenery_moved > 0;
}

typedef struct wheel_ray_ctx {
    b3World *world;
    b3QueryFilter filter;
    int32_t ignore_body;
    b3Pos origin;
    float fraction;
    asked *out;
    const b3Body *hit_body;
} wheel_ray_ctx;

// Direct wheel raycast callback on b3World: rejects the car's own body and sensors before b3ToRelativeTransform and
// b3RayCastShape, keeping the exact shape test, clip() margin, and tie-breaking of b3World_CastRay + nearest
static float wheel_ray_cb(const b3RayCastInput *input, const int proxy_id, const uint64_t user_data, void *context)
{
    (void)proxy_id;
    const int shape_id = (int)user_data;
    wheel_ray_ctx *ctx = context;
    b3World *world = ctx->world;
    const b3Shape *shape = &world->shapes.data[shape_id];
    if (shape->bodyId == ctx->ignore_body || shape->sensorIndex != B3_NULL_INDEX) return input->maxFraction;
    if (!b3ShouldQueryCollide(&shape->filter, &ctx->filter)) return input->maxFraction;

    b3Body *body = &world->bodies.data[shape->bodyId];
    const b3WorldTransform body_xf = b3GetBodyTransformQuick(world, body);
    const b3Transform xf = b3ToRelativeTransform(body_xf, ctx->origin);

    b3RayCastInput local_input = *input;
    local_input.origin = b3Vec3_zero;
    const b3CastOutput output = b3RayCastShape(shape, xf, &local_input);
    if (!output.hit || output.fraction == 0.0f) return input->maxFraction;

    asked *a = ctx->out;
    const int64_t named = handle(shape_id + 1, shape->generation);
    if (!a->hit || output.fraction < a->fraction || (output.fraction == a->fraction && named < a->shape)) {
        a->hit = true;
        a->shape = named;
        a->point = b3ToVec3(b3OffsetPos(ctx->origin, output.point));
        a->normal = output.normal;
        a->fraction = output.fraction;
        ctx->hit_body = body;
    }
    ctx->fraction = clip(a->fraction);
    return ctx->fraction;
}

// The ray of a wheel whose body is at `from`, turned `turned`: down its suspension from the top of the wheel as high
// as it goes, to three radii and its travel below, which is as far as Unity's looks. Its own body is passed by, and
// what it starts inside
static asked wheel_ray_hit(b3World *bw, const wheel *w, const int64_t body, const b3Vec3 from, const b3Vec3 along, const b3Body **hit_body)
{
    asked a = {.ignore = body, .ray = true};
    if (hit_body) *hit_body = NULL;
    if (!finite3(float3(from)) || !finite3(float3(along))) return a;
    const b3Pos origin = b3ToPos(from);
    const b3QueryFilter filter = {.categoryBits = (uint64_t)w->category, .maskBits = (uint64_t)w->mask};
    if (bw->recording != NULL) {
        b3World_CastRay(active->id, origin, along, filter, nearest, &a);
        return a;
    }
    b3RayCastInput input = {b3ToVec3(origin), along, 1.0f};
    wheel_ray_ctx ctx = {
        .world = bw,
        .filter = filter,
        .ignore_body = (int32_t)(uint32_t)body - 1,
        .origin = origin,
        .fraction = 1.0f,
        .out = &a,
        .hit_body = NULL,
    };
    for (int i = 0; i < b3_bodyTypeCount; i++) {
        const b3DynamicTree *tree = bw->broadPhase.trees + i;
        if (tree->proxyCount == 0) continue;
        b3DynamicTree_RayCast(tree, &input, filter.maskBits, false, wheel_ray_cb, &ctx);
        if (ctx.fraction == 0.0f) break;
        input.maxFraction = ctx.fraction;
    }
    if (hit_body) *hit_body = ctx.hit_body;
    return a;
}

static asked wheel_ray(const wheel *w, const int64_t body, const b3Vec3 from, const b3Vec3 along)
{
    return wheel_ray_hit(b3GetWorld(active->id.index1 - 1), w, body, from, along, NULL);
}

static float wheel_radius(const float radius)
{
    const float unit = b3GetLengthUnitsPerMeter();
    return held_in(radius, 1.0e-3f * unit, WHEEL_LARGEST * unit);
}

static float wheel_travel(const wheel *w)
{
    return held_in(w->suspension_distance, 0.0f, WHEEL_LARGEST * b3GetLengthUnitsPerMeter());
}

// Whether it's there at all: one that's off, or whose entity is, finds no ground and holds nothing up
static bool fitted(const wheel *w)
{
    return w->enabled && !w->off;
}

// Whether a wheel of a body at rest was left with nothing to do by what's set of it: that's as it was when the body was
// last awake, and its motor isn't on
static bool quiet(const wheel *w)
{
    return w->settled == wheel_settled(w) && (!fitted(w) || driven(w->motor_torque) == 0);
}

// Whether the ground a wheel of a body at rest stands on is gone, turned off or moving
static bool ground_stirs(const int64_t ground_shape)
{
    if (!b3Shape_IsValid(shape_of(active, ground_shape))) return true;
    const b3BodyId ground = b3Shape_GetBody(shape_of(active, ground_shape));
    if (!b3Body_IsEnabled(ground)) return true;
    return b3Body_GetType(ground) != b3_staticBody && b3Body_IsAwake(ground);
}

// ...or, in a tick in which scenery changed, isn't what its ray meets now
static bool scenery_stirs(const wheel *w, const int64_t body, const b3BodyId id)
{
    if (!fitted(w)) return false;
    const b3WorldTransform at = b3Body_GetTransform(id);
    const b3Quat turned = b3MulQuat(at.q, quat(w->rotation));
    const b3Vec3 up = b3RotateVector(turned, (b3Vec3){0, 1, 0});
    const float radius = wheel_radius(w->radius);
    const b3Vec3 from = b3MulAdd(b3Add(b3ToVec3(at.p), b3RotateVector(at.q, vec(w->center))), radius, up);
    const asked a = wheel_ray(w, body, from, b3MulSV(-(3.0f * radius + wheel_travel(w)), up));
    if (!w->grounded) return a.hit;
    if (!a.hit || a.shape != w->ground_shape) return true;
    const b3Vec3 off = b3Sub(a.point, vec(w->point));
    const float near = 1.0e-3f * b3GetLengthUnitsPerMeter();
    return !(b3Dot(off, off) <= near * near);
}

static void vehicle_room_for(const uint32_t index)
{
    if (index < vehicle_indices) return;
    uint32_t room = vehicle_indices ? vehicle_indices : 256u;
    while (room <= index) room *= 2u;
    vehicle_rounds = purr_realloc(vehicle_rounds, (size_t)vehicle_indices * sizeof *vehicle_rounds, (size_t)room * sizeof *vehicle_rounds);
    vehicle_at = purr_realloc(vehicle_at, (size_t)vehicle_indices * sizeof *vehicle_at, (size_t)room * sizeof *vehicle_at);
    memset(&vehicle_rounds[vehicle_indices], 0, (size_t)(room - vehicle_indices) * sizeof *vehicle_rounds);
    vehicle_indices = room;
}

enum { NO_VEHICLE = -1, SLEPT_BODY = -2 };

// No vehicle this tick, whatever wheels it has, and why
static void leave_body(const uint32_t index, const int32_t as)
{
    vehicle_room_for(index);
    vehicle_rounds[index] = vehicle_round;
    vehicle_at[index] = as;
}

// The vehicle a body is this tick, made for its first wheel: below 0 where nothing here moves it
static int32_t vehicle_of(b3World *bw, const int64_t body, const b3BodyId id)
{
    const uint32_t index = (uint32_t)body;
    vehicle_room_for(index);
    if (vehicle_rounds[index] == vehicle_round) return vehicle_at[index];
    leave_body(index, NO_VEHICLE);
    // Out of the world, held for a predicted tick (HoldFar), or one nothing moves
    b3Body *b = b3GetBodyFullId(bw, id);
    if (b->setIndex == b3_disabledSet || b->type == b3_staticBody) return -1;
    if (b3IsHeldBody(bw, b)) return -1;
    vehicles = grown(vehicles, vehicle_count, &vehicle_room, sizeof *vehicles);
    vehicle *v = &vehicles[vehicle_count];
    memset(v, 0, sizeof *v);
    v->body = body;
    v->first = v->last = -1;
    v->asleep = b->setIndex != b3_awakeSet;
    v->moves = b->type == b3_dynamicBody;
    v->still = b->sleepThreshold;
    if (!v->asleep) awake_vehicles++;
    return vehicle_at[index] = vehicle_count++;
}

// The bodies whose wheels are left as they are whatever they say: the ones the step is to hold (HoldFar), and the ones
// it's to put to sleep for code (put_to_sleep), whose wheels are stood still. Before the tick's first wheel is looked at
static void leave_out(void)
{
    for (int32_t i = 0; i < sleep_count; i++) leave_body((uint32_t)sleeps[i], SLEPT_BODY);
    for (int32_t i = 0; i < far_count; i++) leave_body((uint32_t)far_bodies[i].index1, NO_VEHICLE);
}

static bool rolls(const vehicle *v)
{
    return !v->asleep;
}

// The chunks of rows looked at in this tick. That every wheel of a chunk is quiet follows from what's set of them and
// `settled` alone: found once, and kept by what those hold (kept.inc). It's found of a chunk and not of a run, as a
// car's wheels are a run by themselves where their cars came one by one, and what purr_rows_same says is of the chunk
typedef struct quiet_rows {
    const purr_table *table;
    uint32_t chunk;
    uint32_t quiet; // Rows found quiet in this tick
    uint64_t key;   // What it's kept by, or 0
    bool known;
} quiet_rows;

static quiet_rows *quiet_chunks;
static int32_t quiet_count, quiet_room, quiet_last;

static quiet_rows *quiet_of(const purr_rows *rows)
{
    for (int32_t i = 0; i < quiet_count; i++) {
        quiet_rows *q = &quiet_chunks[(quiet_last + i) % quiet_count];
        if (q->table != rows->table || q->chunk != rows->chunk) continue;
        quiet_last = (int32_t)(q - quiet_chunks);
        return q;
    }
    quiet_chunks = grown(quiet_chunks, quiet_count, &quiet_room, sizeof *quiet_chunks);
    quiet_rows *q = &quiet_chunks[quiet_last = quiet_count++];
    *q = (quiet_rows){.table = rows->table, .chunk = rows->chunk};
    uint64_t content = PURR_HASH_START, version = PURR_HASH_START;
    if (keeping && purr_rows_same(rows, 1, 0, WHEEL_SET, &content, &version)
        && purr_rows_same(rows, 1, offsetof(wheel, settled), sizeof(int32_t), &content, &version)) {
        const uint64_t of[2] = {(uint64_t)'w', purr_table_rows(rows->table, rows->columns->shift, rows->chunk)};
        q->key = purr_hash_end(purr_hash_more(content, of, sizeof of));
        q->known = place_seen(PLACE_WHEELS, (uint32_t)q->key, q->key);
    }
    return q;
}

// The systems LookAtWheels and LookAtWheelParts, in that order: the wheels on their body's own entity, and the ones on
// a part's. `ids` is where the rows' bodies are said, in their first component
static void look_at_wheels(purr_rows *rows, const size_t ids)
{
    // The match's time scale gives this tick no step: nothing moves (held.inc), and what code puts to sleep sleeps
    if (hold_asked && sleep_count == 0) return;
    const uint32_t count = purr_rows_count(rows);
    if (count == 0) return;
    if (wheel_count == 0) leave_out();
    while (wheel_count + (int32_t)count > wheel_room) wheels = grown(wheels, wheel_room, &wheel_room, sizeof *wheels);
    b3World *bw = b3GetWorld(active->id.index1 - 1);
    const int32_t *low = purr_rows_ints(rows, 0, ids), *high = purr_rows_ints(rows, 0, ids + 4);
    const int32_t *grounded = NULL, *shape_low = NULL, *shape_high = NULL; // Read where a body sleeps
    const float *spin = NULL, *radius = NULL;
    quiet_rows *chunk = NULL;
    bool known = false, scenery = false;
    int64_t last_body = 0;
    int32_t last_of = -1;
    for (uint32_t i = 0; i < count; i++) {
        // A place for each row, whatever becomes of it, as the systems after go through the same rows in the same order
        rolling *r = &wheels[wheel_count++];
        const int64_t body = (int64_t)((uint64_t)(uint32_t)low[i] | (uint64_t)(uint32_t)high[i] << 32);
        r->next = -1;
        r->set = r->lands = false;
        if (body == last_body && body != 0) {
            r->of = last_of;
        } else {
            const b3BodyId id = body_of(active, body);
            last_body = body;
            r->of = last_of = body != 0 && b3Body_IsValid(id) ? vehicle_of(bw, body, id) : -1;
        }
        slept_wheels += r->of == SLEPT_BODY;
        if (r->of < 0 || hold_asked) continue;
        vehicle *v = &vehicles[r->of];
        if (v->last < 0) v->first = wheel_count - 1;
        else wheels[v->last].next = wheel_count - 1;
        v->last = wheel_count - 1;
        v->count++;
        vehicle_wheels++;
        if (!v->asleep) continue;
        if (!chunk) {
            grounded = purr_rows_ints(rows, 1, offsetof(wheel, grounded));
            shape_low = purr_rows_ints(rows, 1, offsetof(wheel, ground_shape));
            shape_high = purr_rows_ints(rows, 1, offsetof(wheel, ground_shape) + 4);
            spin = purr_rows_floats(rows, 1, offsetof(wheel, spin));
            radius = purr_rows_floats(rows, 1, offsetof(wheel, radius));
            chunk = quiet_of(rows);
            known = chunk->known;
            scenery = scenery_changed();
        }
        bool stirs = false;
        if ((uint32_t)grounded[i] & 0xffu) {
            const int64_t shape = (int64_t)((uint64_t)(uint32_t)shape_low[i] | (uint64_t)(uint32_t)shape_high[i] << 32);
            if (shape == last_ground_shape && shape != 0) {
                stirs = last_ground_stirs;
            } else {
                last_ground_shape = shape;
                stirs = last_ground_stirs = ground_stirs(shape);
            }
        }
        // No body falls asleep on a wheel that turns (roll_vehicle, stand_still), so code set it turning since
        const bool turns = spin[i] != 0 && !(b3AbsFloat(spin[i]) * wheel_radius(radius[i]) <= v->still);
        if (!known || scenery || turns) {
            wheel_whole its;
            purr_rows_get(rows, 1, i, &its);
            if (turns && fitted(&its.w)) stirs = true;
            if (!known && !quiet(&its.w)) stirs = true;
            else chunk->quiet++;
            if (!stirs && scenery) stirs = scenery_stirs(&its.w, body, body_of(active, body));
        }
        if (stirs) {
            v->asleep = false;
            v->woken = true;
            awake_vehicles++;
        }
    }
    if (chunk && !known && chunk->key && chunk->quiet == purr_table_rows(rows->table, rows->columns->shift, rows->chunk))
        place_add(PLACE_WHEELS, (uint32_t)chunk->key, chunk->key);
}

void b3t_look_at_wheels(purr_rows *rows, physics *p)
{
    (void)p;
    look_at_wheels(rows, offsetof(body, id));
}

void b3t_look_at_wheel_parts(purr_rows *rows, physics *p)
{
    (void)p;
    look_at_wheels(rows, offsetof(part, body));
}

// Which rows of a run have a wheel that rolls, into wheel_picks, for a run whose first row is `from` among `wheels`
static uint32_t picked(const purr_rows *rows, const int32_t from)
{
    const uint32_t count = purr_rows_count(rows);
    uint32_t picks = 0;
    if (from + (int32_t)count > wheel_count) return 0; // A tick with no step looked at none
    while (wheel_picks_room < (int32_t)count) wheel_picks = grown(wheel_picks, wheel_picks_room, &wheel_picks_room, sizeof *wheel_picks);
    for (uint32_t i = 0; i < count; i++) {
        const int32_t of = wheels[from + (int32_t)i].of;
        if (of >= 0 && rolls(&vehicles[of])) wheel_picks[picks++] = (int32_t)i;
    }
    return picks;
}

enum { WHEEL_LANES = sizeof(wheel) / 4, WHEELS_AT_ONCE = 32 };

// The lanes a wheel's step reads, from the first of each run of them to the one after its last. The others are what the
// step leaves alone, each set by it before anything reads it (ready_wheel, find_ground, wheel_forces, lift): turned_by,
// ground_body, sprung_mass, and from point to sideways_slip
static const uint8_t wheel_reads[][2] = {
    {0, offsetof(wheel, turned_by) / 4},
    {offsetof(wheel, ground_shape) / 4, offsetof(wheel, sprung_mass) / 4},
    {offsetof(wheel, forward_still) / 4, offsetof(wheel, point) / 4},
    {offsetof(wheel, ground) / 4, WHEEL_LANES},
};

// The systems GatherWheels and GatherWheelParts, through the rows the two that looked went through, in their order. A
// wheel is a lane for each 4 bytes of it (purr/rows.h), so a few wheels' worth of each lane are read at a time
void b3t_gather_wheels(purr_rows *rows, physics *p)
{
    (void)p;
    if (hold_asked || awake_vehicles == 0) return;
    const uint32_t picks = picked(rows, wheel_read);
    const int32_t base = wheel_read;
    wheel_read += (int32_t)purr_rows_count(rows);
    if (picks == 0) return;
    rolling *from = &wheels[base];
    const bool whole = picks == purr_rows_count(rows); // As a driven car's run is: nothing of it is looked up by its pick
    purr_page *const *pages = purr_rows_pages(rows, 1);
    const uint32_t first = rows->first;
    for (uint32_t k = 0; k < picks; k += WHEELS_AT_ONCE) {
        const uint32_t end = picks - k > WHEELS_AT_ONCE ? k + WHEELS_AT_ONCE : picks;
        for (size_t run = 0; run < sizeof wheel_reads / sizeof wheel_reads[0]; run++) {
            for (size_t lane = wheel_reads[run][0]; lane < wheel_reads[run][1]; lane++) {
                const int32_t *values = (const int32_t *)purr_page_data(pages[lane]) + first;
                if (whole) for (uint32_t i = k; i < end; i++) memcpy((uint8_t *)&from[i].w + lane * 4, &values[i], 4);
                else for (uint32_t i = k; i < end; i++) memcpy((uint8_t *)&from[wheel_picks[i]].w + lane * 4, &values[wheel_picks[i]], 4);
            }
        }
    }
}

void b3t_gather_wheel_parts(purr_rows *rows, physics *p)
{
    b3t_gather_wheels(rows, p);
}

// ---------------------------------------------------------------------------
// Roll

// How a body goes while its wheels' forces are found: its center of mass from where it was as the step began, its
// turn and its speeds
typedef struct chassis {
    b3Vec3 at;
    b3Quat turn;
    b3Vec3 velocity, spin;
    float inverse_mass;
    b3Matrix3 inverse_inertia;
    b3MotionLocks locks;
    b3Vec3 impulse, twist; // All its wheels gave it, about its center of mass
} chassis;

static b3Vec3 unlocked(const b3Vec3 v, const bool x, const bool y, const bool z)
{
    return (b3Vec3){x ? 0.0f : v.x, y ? 0.0f : v.y, z ? 0.0f : v.z};
}

static b3Vec3 pushed(const chassis *c, const b3Vec3 impulse)
{
    return unlocked(b3MulSV(c->inverse_mass, impulse), c->locks.linearX, c->locks.linearY, c->locks.linearZ);
}

static b3Vec3 twisted(const chassis *c, const b3Vec3 twist)
{
    return unlocked(b3MulMV(c->inverse_inertia, twist), c->locks.angularX, c->locks.angularY, c->locks.angularZ);
}

static b3Quat turned_by(const b3Quat q, const b3Vec3 by)
{
    // q + by * q / 2, of length 1
    return b3NormalizeQuat((b3Quat){b3MulAdd(q.v, 0.5f, b3MulAdd(b3Cross(by, q.v), q.s, by)), q.s - 0.5f * b3Dot(by, q.v)});
}

// Each wheel's share of the body's weight, as Unity shares it: such that the shares balance about the center of mass
// (`rest`, seen along the first wheel's way up), as even as they can be. Wheels in a line balance along it alone; and
// where the center of mass isn't between them, so that one would have less than nothing, each has as much as the
// others. A wheel that's off is counted, and has none.
static void share_weight(const vehicle *v, const b3Vec3 center)
{
    const rolling *first = &wheels[v->first];
    const float mass = v->mass;
    const b3Vec3 about = b3Sub(v->middle, center); // Zero for a dynamic body, whose center of mass is where Box3D has it
    const b3Vec3 across = first->side;
    const b3Vec3 ahead = b3Cross(across, first->up);
    const float n = (float)v->count;
    const float even = mass / n;
    double x = 0, z = 0, xx = 0, xz = 0, zz = 0, far = 0;
    b3Vec3 line = {0, 0, 0};
    for (int32_t i = v->first; i >= 0; i = wheels[i].next) {
        const b3Vec3 at = b3Sub(wheels[i].rest, about);
        const double px = b3Dot(at, across), pz = b3Dot(at, ahead);
        x += px;
        z += pz;
        xx += px * px;
        xz += px * pz;
        zz += pz * pz;
        const b3Vec3 off = b3Sub(wheels[i].rest, first->rest);
        const float ox = b3Dot(off, across), oz = b3Dot(off, ahead);
        if (ox * ox + oz * oz > far) {
            far = ox * ox + oz * oz;
            line = b3Blend2(ox, across, oz, ahead);
        }
    }
    // The wheels about their own middle: with no width across some way, they're in a line, or in one place
    const double sxx = xx - x * x / n, sxz = xz - x * z / n, szz = zz - z * z / n;
    const double wide = sxx * szz - sxz * sxz, size = sxx + szz;
    double a = 1.0 / n, bx = 0, bz = 0; // A share is a + bx * x + bz * z of the mass
    if (v->count >= 3 && wide > 1.0e-6 * size * size) {
        bx = (sxz * z - szz * x) / n / wide;
        bz = (sxz * x - sxx * z) / n / wide;
    } else if (far > 0) {
        const double length = b3Length(line);
        const double dx = b3Dot(line, across) / length, dz = b3Dot(line, ahead) / length;
        const double s = dx * x + dz * z, ss = dx * dx * sxx + 2.0 * dx * dz * sxz + dz * dz * szz;
        if (ss > 0) {
            bx = -s / n / ss * dx;
            bz = -s / n / ss * dz;
        }
    }
    a -= (bx * x + bz * z) / n;
    bool balanced = true;
    for (int32_t i = v->first; i >= 0; i = wheels[i].next) {
        const b3Vec3 at = b3Sub(wheels[i].rest, about);
        const double part = a + bx * b3Dot(at, across) + bz * b3Dot(at, ahead);
        wheels[i].share = (float)part * mass;
        if (!(part >= 0)) balanced = false;
    }
    for (int32_t i = v->first; i >= 0; i = wheels[i].next) {
        rolling *r = &wheels[i];
        if (!balanced) r->share = even;
        if (number(r->w.own_sprung_mass) && r->w.own_sprung_mass >= 0) r->share = held_in(r->w.own_sprung_mass, 0.0f, 1.0e9f);
        if (!fitted(&r->w)) r->share = 0;
    }
}

// What a Car's wheel pulls its body along the ground with: what its motor and its brake come to at its rim, and no more than
// `most`. It's what a spin that slipped to give as much would come to, without the many small steps it takes to find it. A
// brake takes no more than the speed there is, so it stops a car and never sends it back
static float gripping_pull(const rolling *r, const float along, const float most, const float h)
{
    float pull = (r->motor - r->damping * along / r->radius) / r->radius;
    const float stops = (along < 0 ? -along : along) * r->share / h, brake = r->brake / r->radius;
    pull += (along > 0 ? -1.0f : 1.0f) * (brake < stops ? brake : stops);
    return held_in(pull, -most, most);
}

// ...and how fast it spins for that, a tire that gives `share` of its most slipping by as much of what it grips best at
static float gripping_spin(const rolling *r, const float along, const float share, const float slow)
{
    const float slip = held_in(share * r->w.forward_friction.extremum_slip, -0.9f, 0.9f);
    if (r->brake > 0 && r->motor == 0 && along < slow && along > -slow) return 0.0f;
    const float goes = along < 0 ? -along : along, way = along < 0 ? -1.0f : 1.0f;
    const float faster = slip * way;
    return way * (faster > 0 ? goes / (1.0f - faster) : goes * (1.0f + faster)) / r->radius;
}

// How hard a tire grips at a slip, for each newton it's pressed by: up to its extremum along a curve that starts at
// nothing, on to its asymptote along another, and that from there on
static float grip(const tire *t, const float slip)
{
    float at;
    if (slip < t->extremum_slip) {
        const float x = slip / t->extremum_slip;
        at = t->extremum_value * (x + x * x - x * x * x);
    } else if (slip < t->asymptote_slip) {
        const float x = (slip - t->extremum_slip) / (t->asymptote_slip - t->extremum_slip);
        at = t->extremum_value + (t->asymptote_value - t->extremum_value) * (3.0f * x * x - 2.0f * x * x * x);
    } else {
        at = t->asymptote_value;
    }
    return at * t->stiffness;
}

// What a tire is pressed by, for how hard its suspension pushes: where it carries what it does at rest, a little more,
// and never less than some of that or more than three times it, so that a wheel that bounces keeps some grip
static float pressed(const float force, const float at_rest)
{
    if (!(at_rest > 0)) return force > 0 ? force : 0.0f;
    const float n = force / at_rest;
    const float least = 0.2308f, most = 3.0f;
    return (n <= 0 ? least : n >= most ? most : least + n * (most - least) / most) * at_rest;
}

static void add_row(rolling *r, const chassis *c, const b3Vec3 along, const b3Vec3 at, const float want, const float least, const float most)
{
    wheel_row *row = &r->row[r->rows];
    row->along = along;
    row->arm = b3Cross(at, along);
    row->push = pushed(c, along);
    row->turn = twisted(c, row->arm);
    const float weight = b3Dot(along, row->push) + b3Dot(row->arm, row->turn);
    if (!(weight > 0)) return; // Nothing moves it that way
    row->inverse = 1.0f / weight;
    row->want = want;
    row->least = least;
    row->most = most;
    row->given = 0;
    r->rows++;
}

// Unity's wheel turns as it rolls for as long as nothing drives or brakes it and the body is slow, whatever the tire's
// slip makes of its spin: how fast it's seen to turn
static float seen_spin(const rolling *r, const float along, const float slow, const bool on_ground)
{
    const float speed = along < 0 ? -along : along;
    if (!on_ground || r->motor != 0 || r->brake != 0 || speed >= slow) return r->w.spin;
    const float share = speed / slow;
    return along / r->radius * (1.0f - share) + r->w.spin * share;
}

// Per-substep frame cache: wheels on one car usually share `up`, `side`, and (on flat ground) `normal`, so the
// rotated axes and normalized tire basis are computed once per distinct bit pattern and reused bit-identically
typedef struct substep_frame {
    b3Quat turn;
    bool has_turn, has_up, has_basis;
    b3Vec3 last_up, up, down, across;
    float weight_down, carried;
    b3Vec3 last_side, last_normal, ahead, aside;
} substep_frame;

// A small step of one wheel, from where the body is now: what it pushes the body with, about its center of mass, the
// rows it holds it by, and its own spin after
static void wheel_forces(rolling *r, chassis *c, const wheel_step *step, substep_frame *frame, const float h, const bool driving,
                         const bool first, b3Vec3 *force, b3Vec3 *twist)
{
    wheel *w = &r->w;
    const float unit = step->unit;
    const float slow = step->slow;
    if (!frame->has_up || memcmp(&r->up, &frame->last_up, sizeof r->up) != 0) {
        frame->last_up = r->up;
        frame->up = b3RotateVector(c->turn, r->up);
        frame->down = b3Neg(frame->up);
        frame->weight_down = b3Dot(step->gravity, frame->down);
        frame->carried = frame->weight_down > 0 ? frame->weight_down : 0.0f;
        frame->across = frame->carried != 0 ? b3MulSub(step->gravity, frame->carried, frame->down) : (b3Vec3){0, 0, 0};
        frame->has_up = true;
    }
    const b3Vec3 up = frame->up;
    const b3Vec3 down = frame->down;
    const b3Vec3 rest = b3RotateVector(c->turn, r->rest);
    const float down_normal = r->meets ? b3Dot(r->normal, down) : 0.0f;
    float compression = -r->down_travel;
    float along = 0, drag = 0, gripped = 0;
    bool on_ground = false;
    r->rows = 0;
    w->forward_slip = w->sideways_slip = 0;
    // The top of the wheel as high as it goes, and how far below it the ground is
    const b3Vec3 top = b3Add(c->at, b3MulAdd(rest, r->top_offset, up));
    const float below = down_normal < 0 ? (r->distance - b3Dot(r->normal, top)) / down_normal : 0.0f;
    const float reach = r->reach_offset - below;
    const b3Vec3 bottom = b3MulAdd(top, below, down); // Of the wheel, from where the body's center was as the step began
    const b3Vec3 at = b3Sub(bottom, c->at);
    const b3Vec3 body_vel = b3Add(c->velocity, b3Cross(c->spin, at));
    b3Vec3 ground = {0, 0, 0};
    b3Vec3 velocity = body_vel;
    if (r->ground_moves) {
        ground = b3Add(r->ground_velocity, b3Cross(r->ground_spin, b3Sub(bottom, r->ground_center)));
        velocity = b3Sub(body_vel, ground);
    }
    if (down_normal < 0 && below >= 0) {
        // At the end of its travel the body stands on the wheel itself: where this small step would take it past that,
        // it's stopped there, and one that's past it is let out as slowly as doesn't throw it up
        const float left = -down_normal * (r->up_travel - reach);
        if (left < 0 || b3Dot(velocity, r->normal) * h < -left) {
            const float to = left > 0 ? -left / h : b3MinFloat(-0.2f * left / h, step->stop_max);
            const float want = (r->ground_moves ? b3Dot(ground, r->normal) : 0.0f) + to;
            add_row(r, c, r->normal, at, want, 0.0f, WHEEL_STOP);
        }
    }
    if (down_normal < 0 && below >= 0 && reach > -r->down_travel) {
        compression = reach < r->up_travel ? reach : r->up_travel;
        const float closing = w->rolled ? (compression - w->compression) / h : 0.0f;
        const float weight_down = frame->weight_down;
        bool carries = true;
        if (w->expansion_limited && closing < 0 && compression <= 0) {
            // The wheel falls away from the body no faster than its spring and its weight take it: where the ground
            // goes from it faster, it's in the air
            const float falls = ((w->compression + r->down_travel) * r->spring / r->mass + weight_down) * h;
            if (closing < -falls) {
                carries = false;
                const float to = w->compression - falls * h;
                compression = to < r->up_travel ? to : r->up_travel;
            }
        }
        if (carries) {
            on_ground = true;
            const float carried = frame->carried;
            const b3Vec3 across = frame->across;
            const float springs = r->share * carried + r->spring * compression;
            const float pushes = (springs > 0 ? springs : 0.0f) + closing * r->damper;
            // Along the ground's normal, with what of the wheel's weight the spring doesn't carry
            const float normal_force = -down_normal * pushes - b3Dot(r->normal, across) * r->share;
            const b3Vec3 push_at = b3MulAdd(rest, r->push_offset, up);
            const b3Vec3 push = b3MulSV(normal_force, r->normal);
            *force = b3Add(*force, push);
            *twist = b3Add(*twist, b3Cross(push_at, push));
            w->force += normal_force * h;
            const float load = pressed(normal_force, r->rest_load);

            // The tire's two ways along the ground: its axle's, and the one it rolls
            if (!frame->has_basis || memcmp(&r->side, &frame->last_side, sizeof r->side) != 0
                || memcmp(&r->normal, &frame->last_normal, sizeof r->normal) != 0) {
                frame->last_side = r->side;
                frame->last_normal = r->normal;
                const b3Vec3 axle = b3RotateVector(c->turn, r->side);
                frame->ahead = b3Normalize(b3Cross(axle, r->normal));
                frame->aside = b3Normalize(b3Cross(r->normal, frame->ahead));
                frame->has_basis = true;
            }
            const b3Vec3 ahead = frame->ahead;
            const b3Vec3 aside = frame->aside;
            const b3Vec3 forward = b3Blend2(r->steer_cosine, ahead, r->steer_sine, aside);
            const b3Vec3 sideways = b3Blend2(r->steer_cosine, aside, -r->steer_sine, ahead);
            along = b3Dot(velocity, forward);
            const float beside = b3Dot(velocity, sideways);
            const float speed = along < 0 ? -along : along, side_speed = beside < 0 ? -beside : beside;
            const float rolls = w->spin * r->radius, roll_speed = rolls < 0 ? -rolls : rolls;
            const float fastest = speed > roll_speed ? speed : roll_speed;
            w->forward = float3(forward);
            float forward_slip = 0;
            if (r->brake != 0 || (driving && r->motor != 0)) forward_slip = (rolls - along) / (fastest + step->slip_driven);
            else if (fastest > 0) forward_slip = (rolls - along) / (fastest > step->slip_free ? fastest : step->slip_free);

            // One that stands still is held where it is, as a slip that's hardly any grips hardly at all: along itself
            // at once where it's braked to a stop, and either way once it has stood a while
            const bool rests = speed < slow && !driving;
            w->forward_still = rests && roll_speed < slow ? b3MinFloat(w->forward_still + h, 10.0f) : 0.0f;
            w->sideways_still = side_speed < slow && !driving ? b3MinFloat(w->sideways_still + h, 10.0f) : 0.0f;
            uint8_t holds = 0;
            if (load > 0) {
                if ((rests && w->spin == 0) || w->forward_still > WHEEL_STANDS) holds |= WHEEL_HOLDS_FORWARD;
                if (w->forward_still > 0 && w->sideways_still > WHEEL_STANDS) holds |= WHEEL_HOLDS_SIDEWAYS;
            }
            if (first) {
                // What moved it though it was held is what else pushes the body: another body leaning on it, a
                // trailer. That's held too from here on, or it would creep by a step of it every step
                w->forward_hold = holds & w->holds & WHEEL_HOLDS_FORWARD ? held_in(w->forward_hold + 0.5f * along, -unit, unit) : 0.0f;
                w->sideways_hold = holds & w->holds & WHEEL_HOLDS_SIDEWAYS ? held_in(w->sideways_hold + 0.5f * beside, -unit, unit) : 0.0f;
            } else {
                if (!(holds & WHEEL_HOLDS_FORWARD)) w->forward_hold = 0;
                if (!(holds & WHEEL_HOLDS_SIDEWAYS)) w->sideways_hold = 0;
            }
            w->holds = holds;
            if (holds & WHEEL_HOLDS_FORWARD) forward_slip = 0;
            float side_slip = 0.0f;
            if (!(holds & WHEEL_HOLDS_SIDEWAYS)) {
                side_slip = beside == 0.0f && speed >= 0.0f ? beside : purr_atan_f(beside / (speed + unit));
            }

            const float forward_most = r->forward_peak * load;
            const float side_most = r->side_peak * load;
            const float forward_by = forward_slip < 0 ? -forward_slip : forward_slip;
            const float side_by = side_slip < 0 ? -side_slip : side_slip;
            float pulls = forward_by >= 1.0e-5f ? grip(&w->forward_friction, forward_by) * load : 0.0f;
            float turns = side_by >= 1.0e-5f ? grip(&w->sideways_friction, side_by) * load * r->side_holds : 0.0f;
            if (forward_slip < 0) pulls = -pulls;
            if (side_slip > 0) turns = -turns;
            if (w->asks & WHEEL_GRIPS) {
                // Some of what it grips with is left to hold it sideways
                pulls = holds & WHEEL_HOLDS_FORWARD ? 0.0f : gripping_pull(r, along, forward_most > 0 ? 0.93f * forward_most : 0.0f, h);
                gripped = forward_most > 0 ? pulls / forward_most : 0.0f;
                forward_slip = gripped * w->forward_friction.extremum_slip;
            }
            // The two together are no more than the ellipse of what each could be
            if (pulls != 0.0f || turns != 0.0f) {
                const float ex = forward_most != 0 ? pulls / forward_most : 0.0f, ey = side_most != 0 ? turns / side_most : 0.0f;
                const float e2 = ex * ex + ey * ey;
                if (e2 > 1.0f) {
                    const float over = purr_sqrt_f(e2);
                    if (over > 1.0f) {
                        pulls /= over;
                        turns /= over;
                    }
                }
            }
            drag = -pulls * r->radius;
            const b3Vec3 pull = b3Blend2(pulls, forward, turns, sideways);
            *force = b3Add(*force, pull);
            *twist = b3Add(*twist, b3Cross(push_at, pull));
            w->forward_slip = forward_slip;
            w->sideways_slip = side_slip;

            if (holds & WHEEL_HOLDS_FORWARD) {
                const float most = forward_most > 0 ? forward_most * h : 0.0f;
                const float want = (r->ground_moves ? b3Dot(ground, forward) : 0.0f) - w->forward_hold;
                add_row(r, c, forward, push_at, want, -most, most);
            }
            if (holds & WHEEL_HOLDS_SIDEWAYS) {
                const float most = side_most > 0 ? side_most * h : 0.0f;
                const float want = (r->ground_moves ? b3Dot(ground, sideways) : 0.0f) - w->sideways_hold;
                add_row(r, c, sideways, push_at, want, -most, most);
            }
        }
    }
    if (!on_ground) {
        w->forward_still = w->sideways_still = w->forward_hold = w->sideways_hold = 0;
        w->holds = 0;
    }
    w->grounded = on_ground;
    w->compression = compression;
    w->rolled = true;

    // Its spin: the tire's drag, the motor, the brake, which only ever stops it, and its own damping
    const float braking = w->spin > 0 ? -r->brake : w->spin < 0 ? r->brake : 0.0f;
    const float spin = held_in((w->spin + r->h_over_inertia * (drag + r->motor + braking)) / r->spin_denom, -1.0e5f, 1.0e5f);
    w->spin = r->brake > 0 && w->spin * spin <= 0 ? 0.0f : spin;
    if (on_ground && w->asks & WHEEL_GRIPS) w->spin = gripping_spin(r, along, gripped, step->slow);
    w->turned_by += seen_spin(r, along, step->seen_slow, on_ground) * h;
}

// How much of what's asked of a firm wheel's tire it gives, `along` it and `across` it: within the ellipse of what it could
// each way, both less by as much where it's more
static float firm_share(rolling *r, const float along, const float across)
{
    float share = along != 0 || across != 0 ? 0.0f : 1.0f;
    if (r->along_most > 0 && r->side_most > 0) {
        const float ex = along / r->along_most, ey = across / r->side_most;
        const float e2 = ex * ex + ey * ey;
        share = e2 > 1.0f ? 1.0f / purr_sqrt_f(e2) : 1.0f;
    }
    r->slips = 1.0f - share;
    return share;
}

// What a body's firm wheels take from how it goes, all of them from the same velocity: their brakes, and what holds them
// sideways. `work` is how much of its motion that would take were nothing of it given yet
typedef struct firm_hold {
    b3Vec3 impulse, turning;
    float work, mass;
    int brakes; // How many of them brake
    bool rests; // The body has no motor on
} firm_hold;

static void takes(firm_hold *hold, const b3Vec3 along, const b3Vec3 at, const float impulse, const float goes)
{
    const b3Vec3 given = b3MulSV(impulse, along);
    hold->impulse = b3Add(hold->impulse, given);
    hold->turning = b3Add(hold->turning, b3Cross(at, given));
    hold->work -= impulse * goes;
}

// A small step of a firm wheel (WheelTire.Firm): its spring starts from nothing where it hangs, against the ground's normal,
// and its damper goes by how fast the body comes at the ground. Its tire has no slip to grip by: its motor pushes the body
// itself, its brake takes of how fast it goes and it's held sideways, within what its friction is worth. That hold is a
// share of the body's whole momentum, as Bullet's is, so that two wheels steered alike, which can't both roll where the
// car turns, don't fight each other. One that stands is held to the bit instead, by rows (hold_firm). It turns as fast as
// it rolls, and by itself in the air.
static void firm_forces(rolling *r, const chassis *c, const wheel_step *step, const float h, const bool first, firm_hold *hold, b3Vec3 *force,
                        b3Vec3 *twist)
{
    wheel *w = &r->w;
    const b3Vec3 up = b3RotateVector(c->turn, r->up), down = b3Neg(up);
    const b3Vec3 top = b3Add(c->at, b3MulAdd(b3RotateVector(c->turn, r->rest), r->top_offset, up));
    const float down_normal = r->meets ? b3Dot(r->normal, down) : 0.0f;
    const float below = down_normal < 0 ? (r->distance - b3Dot(r->normal, top)) / down_normal : 0.0f;
    const float reach = r->reach_offset - below;
    r->rows = 0;
    r->along_row = r->side_row = -1;
    r->slips = 0;
    w->rolled = true;
    w->forward_slip = w->sideways_slip = 0;
    if (!(down_normal < 0) || below < 0 || !(reach > -r->down_travel)) {
        w->grounded = false;
        w->compression = -r->down_travel;
        w->spin = held_in(w->spin / r->spin_denom, -1.0e5f, 1.0e5f);
        w->turned_by += w->spin * h;
        w->holds = 0;
        w->forward_hold = w->sideways_hold = 0;
        return;
    }
    const b3Vec3 at = b3Sub(b3MulAdd(top, below, down), c->at);
    const b3Vec3 ground = r->ground_moves ? b3Add(r->ground_velocity, b3Cross(r->ground_spin, b3Sub(b3Add(c->at, at), r->ground_center))) : (b3Vec3){0, 0, 0};
    const b3Vec3 velocity = b3Sub(b3Add(c->velocity, b3Cross(c->spin, at)), ground);
    const float compression = reach < r->up_travel ? reach : r->up_travel;
    // As the wheel's own, at the end of its travel (wheel_forces)
    const float left = -down_normal * (r->up_travel - reach), away = b3Dot(velocity, r->normal);
    if (left < 0 || away * h < -left) {
        const float to = left > 0 ? -left / h : b3MinFloat(-0.2f * left / h, step->stop_max);
        add_row(r, c, r->normal, at, b3Dot(ground, r->normal) + to, 0.0f, WHEEL_STOP);
    }
    const float lean = -1.0f / b3MinFloat(down_normal, -0.1f);
    const float pushes = (r->spring * (compression + r->down_travel) - away * (away < 0 ? r->damper : r->rebound)) * lean;
    const float load = pushes > 0 ? (r->most_force > 0 && pushes > r->most_force ? r->most_force : pushes) : 0.0f;
    const b3Vec3 push = b3MulSV(load, r->normal);
    *force = b3Add(*force, push);
    *twist = b3Add(*twist, b3Cross(at, push));
    w->force += load * h;
    w->compression = compression;
    w->grounded = true;

    const b3Vec3 ahead = b3Normalize(b3Cross(b3RotateVector(c->turn, r->side), r->normal));
    const b3Vec3 aside = b3Normalize(b3Cross(r->normal, ahead));
    const b3Vec3 forward = b3Blend2(r->steer_cosine, ahead, r->steer_sine, aside);
    const b3Vec3 sideways = b3Blend2(r->steer_cosine, aside, -r->steer_sine, ahead);
    const float along = b3Dot(velocity, forward), beside = b3Dot(velocity, sideways);
    w->forward = float3(forward);
    w->spin = held_in(along / r->radius, -1.0e5f, 1.0e5f);
    w->turned_by += w->spin * h;
    r->along_most = r->forward_peak * load * h;
    r->side_most = r->side_peak * load * h;
    // Held sideways as high as its body's position, or some of the way up to it: what keeps a car from rolling over
    const b3Vec3 stands = b3RotateVector(c->turn, (b3Vec3){0, 1, 0});
    const b3Vec3 held_at = b3MulAdd(at, r->app * (r->origin - b3Dot(stands, at)), stands);
    if (!hold->rests || b3AbsFloat(beside) >= step->slow || b3AbsFloat(along) >= step->slow) {
        w->holds = 0;
        w->forward_hold = w->sideways_hold = 0;
        const float held = -r->grip * hold->mass * beside;
        const b3Vec3 arm = b3Cross(at, forward);
        const float weight = b3Dot(forward, pushed(c, forward)) + b3Dot(arm, twisted(c, arm));
        const float braked = r->brake > 0 && r->motor == 0 && weight > 0 ? r->brake / r->radius * h : 0.0f;
        const float slows = braked > 0 ? held_in(-along / (weight * (float)hold->brakes), -braked, braked) : 0.0f;
        const float drives = r->motor / r->radius;
        const float share = firm_share(r, drives * h + slows, held);
        *force = b3MulAdd(*force, drives * share, forward);
        *twist = b3MulAdd(*twist, drives * share, arm);
        if (slows != 0) takes(hold, forward, at, slows * share, along);
        takes(hold, sideways, held_at, held * share, beside);
        return;
    }
    // What moved it though it was held is what else pushes the body, as in wheel_forces
    const uint8_t holds = WHEEL_HOLDS_SIDEWAYS | (r->brake > 0 ? WHEEL_HOLDS_FORWARD : 0);
    const uint8_t held = first ? holds & w->holds : 0;
    if (first) {
        w->forward_hold = held & WHEEL_HOLDS_FORWARD ? held_in(w->forward_hold + 0.5f * along, -step->unit, step->unit) : 0.0f;
        w->sideways_hold = held & WHEEL_HOLDS_SIDEWAYS ? held_in(w->sideways_hold + 0.5f * beside, -step->unit, step->unit) : 0.0f;
    }
    w->holds = holds;
    int row = r->rows;
    if (r->brake > 0) {
        const float most = r->brake / r->radius * h;
        add_row(r, c, forward, at, b3Dot(ground, forward) - w->forward_hold, -most, most);
        if (r->rows > row) r->along_row = row;
    }
    row = r->rows;
    add_row(r, c, sideways, held_at, b3Dot(ground, sideways) - w->sideways_hold, -WHEEL_STOP, WHEEL_STOP);
    if (r->rows > row) r->side_row = row;
}

// What the firm wheels take of how their body goes, given: never more than stops it that way, so that many wheels, or
// wheels far apart, don't throw it about
static void give_firm(const firm_hold *hold, chassis *c, b3Vec3 *impulse, b3Vec3 *turning)
{
    const b3Vec3 by = pushed(c, hold->impulse), around = twisted(c, hold->turning);
    const float worth = b3Dot(hold->impulse, by) + b3Dot(hold->turning, around);
    const float share = worth > hold->work ? hold->work / worth : 1.0f;
    if (!(share > 0)) return;
    c->velocity = b3MulAdd(c->velocity, share, by);
    c->spin = b3MulAdd(c->spin, share, around);
    *impulse = b3MulAdd(*impulse, share, hold->impulse);
    *turning = b3MulAdd(*turning, share, hold->turning);
}

// How far a row is from the speed it's to have, as an impulse all told
static float row_wants(const wheel_row *row, const b3Vec3 vel, const b3Vec3 spin)
{
    const float goes = b3Dot(row->along, vel) + b3Dot(row->arm, spin);
    return held_in(row->given + (row->want - goes) * row->inverse, row->least, row->most);
}

static void row_gives(wheel_row *row, const float to, b3Vec3 *vel, b3Vec3 *spin)
{
    const float by = to - row->given;
    row->given = to;
    *vel = b3MulAdd(*vel, by, row->push);
    *spin = b3MulAdd(*spin, by, row->turn);
}

// The end of a wheel's travel, which pushes and never pulls
static bool stops(const wheel_row *row)
{
    return row->most == WHEEL_STOP && row->least == 0;
}

// The rows of a firm wheel that stands: the end of its travel, and its tire's two ways
static void hold_firm(rolling *r, b3Vec3 *vel, b3Vec3 *spin)
{
    if (r->rows > 0 && stops(&r->row[0])) row_gives(&r->row[0], row_wants(&r->row[0], *vel, *spin), vel, spin);
    wheel_row *along = r->along_row >= 0 ? &r->row[r->along_row] : NULL, *side = r->side_row >= 0 ? &r->row[r->side_row] : NULL;
    const float f = along ? row_wants(along, *vel, *spin) : 0.0f, s = side ? row_wants(side, *vel, *spin) : 0.0f;
    const float share = along || side ? firm_share(r, f, s) : 1.0f;
    if (along) row_gives(along, f * share, vel, spin);
    if (side) row_gives(side, s * share, vel, spin);
}

// A wheel's settings, as numbers the step can use whatever they are
static void ready_wheel(rolling *r, const b3Vec3 center, const float unit)
{
    wheel *w = &r->w;
    const bool center_ok = bounded_point(w->center);
    const bool rot_ok = sound(w->rotation);
    r->works = fitted(w) && center_ok && rot_ok;
    r->reaction = 0;
    r->meets = r->dynamic = r->ground_moves = false;
    r->radius = held_in(w->radius, 1.0e-3f * unit, WHEEL_LARGEST * unit);
    r->mass = held_in(w->mass, 1.0e-5f, 1.0e9f);
    r->inertia = 0.5f * r->mass * r->radius * r->radius;
    const float travel = held_in(w->suspension_distance, 0.0f, WHEEL_LARGEST * unit);
    const float target = held_in(w->target_position, 0.0f, 1.0f);
    r->up_travel = travel * (1.0f - target);
    r->down_travel = travel * target;
    r->damping = held_in(w->damping_rate, 1.0e-3f * unit * unit, 1.0e9f);
    r->motor = driven(w->motor_torque);
    const float brake = driven(w->brake_torque);
    r->brake = brake > 0 ? brake : 0.0f;
    if (!rot_ok || (w->rotation.value.x == 0.0f && w->rotation.value.y == 0.0f && w->rotation.value.z == 0.0f && w->rotation.value.w == 1.0f)) {
        r->up = (b3Vec3){0, 1, 0};
        r->side = (b3Vec3){1, 0, 0};
    } else {
        const b3Quat turned = quat(w->rotation);
        r->up = b3RotateVector(turned, (b3Vec3){0, 1, 0});
        r->side = b3RotateVector(turned, (b3Vec3){1, 0, 0});
    }
    r->rest = b3Sub(b3MulSub(center_ok ? vec(w->center) : center, r->up_travel, r->up), center);
    r->steer_sine = 0;
    r->steer_cosine = 1;
    const float steer = driven(w->steer_angle);
    if (steer != 0) {
        const float angle = purr_radians_f(steer);
        r->steer_sine = purr_sin_f(angle);
        r->steer_cosine = purr_cos_f(angle);
    }
    if (!number(w->spin)) w->spin = 0;
    if (!number(w->turned)) w->turned = 0;
    w->turned_by = 0;
    r->spring = number(w->spring) ? w->spring : 0.0f;
    r->damper = number(w->damper) ? w->damper : 0.0f;
    r->rebound = number(w->rebound) ? w->rebound : 0.0f;
    r->most_force = number(w->most_force) ? w->most_force : 0.0f;
    r->grip = held_in(w->sideways_grip, 0.0f, 1.0f);
    r->origin = -center.y;
    r->app = number(w->force_app_point_distance) ? w->force_app_point_distance : 0.0f;
    r->top_offset = r->radius + r->up_travel;
    r->reach_offset = 2.0f * r->radius + r->up_travel;
    r->push_offset = r->app - r->radius;
    r->forward_peak = w->forward_friction.extremum_value * w->forward_friction.stiffness;
    r->side_holds = w->asks & WHEEL_SLIDES ? 0.65f : 1.0f;
    r->side_peak = w->sideways_friction.extremum_value * w->sideways_friction.stiffness * r->side_holds;
}

// The ground under a wheel as the step begins: the plane its ray meets, and what the body that is moves by
static void find_ground(rolling *r, b3World *bw, const int64_t body, const b3Vec3 center, const b3Quat turned)
{
    wheel *w = &r->w;
    const b3Vec3 up = b3RotateVector(turned, r->up);
    const b3Vec3 top = b3MulAdd(b3RotateVector(turned, r->rest), r->top_offset, up);
    const b3Vec3 along = b3MulSV(-(3.0f * r->radius + r->up_travel + r->down_travel), up);
    const b3Body *gb = NULL;
    const asked a = wheel_ray_hit(bw, w, body, b3Add(center, top), along, &gb);
    if (!a.hit || !(b3Dot(a.normal, up) > 0)) return;
    r->meets = true;
    r->normal = a.normal;
    r->ground_point = a.point;
    // From the body's center, where the numbers are small, wherever in the world it is
    r->distance = b3Dot(a.normal, b3MulAdd(top, a.fraction, along));
    r->ground_velocity = r->ground_spin = r->ground_center = (b3Vec3){0, 0, 0};
    const b3BodyId ground = gb ? (b3BodyId){gb->id + 1, bw->worldId, gb->generation} : b3Shape_GetBody(shape_of(active, a.shape));
    const b3BodyType gtype = gb ? gb->type : b3Body_GetType(ground);
    r->lands = a.shape != w->ground_shape || (w->ground.birth == 0 && w->ground.lineage == 0);
    w->ground_shape = a.shape;
    w->ground_body = r->ground = handle(ground.index1, ground.generation);
    w->point = float3(a.point);
    w->normal = float3(a.normal);
    if (gtype == b3_staticBody) return;
    r->ground_moves = true;
    r->dynamic = gtype == b3_dynamicBody;
    r->ground_velocity = b3Body_GetLinearVelocity(ground);
    r->ground_spin = b3Body_GetAngularVelocity(ground);
    r->ground_center = b3Sub(b3ToVec3(b3Body_GetWorldCenter(ground)), center);
}

// How a wheel is that has nothing under it, or is off
static void lift(wheel *w)
{
    w->grounded = false;
    w->ground_body = w->ground_shape = 0;
    w->ground = (purr_entity){0};
    w->point = w->normal = w->forward = (purr_float3){0, 0, 0};
    w->force = w->forward_slip = w->sideways_slip = 0;
    w->forward_still = w->sideways_still = w->forward_hold = w->sideways_hold = 0;
    w->holds = 0;
}

// What to take of something that would change a body's speed by `by` in a step, so that it changes it by a number Box3D
// can go on from: all of it, for any car there is
static float bearable(const b3Vec3 by, const float unit)
{
    const float most = b3MaxFloat(b3MaxFloat(b3AbsFloat(by.x), b3AbsFloat(by.y)), b3AbsFloat(by.z));
    return most > WHEEL_FASTEST * unit ? WHEEL_FASTEST * unit / most : 1.0f;
}

static bool finite_wheel(const wheel *w)
{
    return number(w->spin) && number(w->turned) && number(w->compression) && number(w->forward_still) && number(w->sideways_still)
           && number(w->forward_hold) && number(w->sideways_hold) && finite3(w->forward) && finite3(w->point) && number(w->force)
           && number(w->forward_slip) && number(w->sideways_slip) && number(w->sprung_mass);
}

// What code asked of one wheel for all of its body's (ConfigureWheels and ShareWeight in box3d.purr; Unity's
// ConfigureVehicleSubsteps and ResetSprungMasses): done to each, before the step that goes by it
static void answer_wheels(const vehicle *v)
{
    uint8_t asks = 0;
    const wheel *steps = NULL;
    for (int32_t i = v->first; i >= 0; i = wheels[i].next) {
        asks |= wheels[i].w.asks & WHEEL_ASKS;
        if (wheels[i].w.asks & WHEEL_ASKS_STEPS) steps = &wheels[i].w;
    }
    if (!asks) return;
    for (int32_t i = v->first; i >= 0; i = wheels[i].next) {
        wheel *w = &wheels[i].w;
        if ((asks & WHEEL_ASKS_SHARES) && !(w->asks & WHEEL_ASKS_ITS_SHARE)) w->own_sprung_mass = -1.0f;
        if (steps) {
            w->substep_speed = steps->substep_speed;
            w->substeps_below = steps->substeps_below;
            w->substeps_above = steps->substeps_above;
        }
        w->asks &= (uint8_t)~WHEEL_ASKS;
        wheels[i].set = true;
    }
}

static void roll_vehicle(void *context, const uint32_t task)
{
    const wheel_step *step = context;
    vehicle *v = &vehicles[task];
    if (!rolls(v)) return;
    const b3BodyId id = body_of(active, v->body);
    const b3WorldTransform start = b3Body_GetTransform(id);
    const b3Vec3 inside = b3Body_GetLocalCenter(id), center = b3ToVec3(b3Body_GetWorldCenter(id));
    const bool moves = v->moves;
    chassis c = {.turn = start.q, .velocity = b3Body_GetLinearVelocity(id), .spin = b3Body_GetAngularVelocity(id)};
    if (moves) {
        const b3MassData data = b3Body_GetMassData(id);
        v->mass = data.mass;
        v->middle = data.center;
        c.inverse_mass = b3Body_GetInverseMass(id);
        c.inverse_inertia = b3Body_GetWorldInverseRotationalInertia(id);
        c.locks = b3Body_GetMotionLocks(id);
    }
    const b3Vec3 falls = moves ? b3MulSV(b3Body_GetGravityScale(id), step->gravity) : (b3Vec3){0, 0, 0};

    answer_wheels(v);
    bool driven_on = false, braked = false;
    int brakes = 0;
    for (int32_t i = v->first; i >= 0; i = wheels[i].next) {
        rolling *r = &wheels[i];
        ready_wheel(r, inside, step->unit);
        r->w.settled = wheel_settled(&r->w);
        if (!r->works) continue;
        driven_on |= r->motor != 0;
        braked |= r->brake != 0;
        brakes += r->brake != 0 && r->motor == 0;
    }
    share_weight(v, inside);
    const bool driving = driven_on && !braked;
    const wheel *said = &wheels[v->first].w; // Which has what they all have (answer_wheels)
    const b3Vec3 ahead = b3RotateVector(c.turn, b3Cross(wheels[v->first].side, wheels[v->first].up));
    const float speed = b3AbsFloat(b3Dot(c.velocity, ahead));
    const int32_t asked_steps = speed < said->substep_speed ? said->substeps_below : said->substeps_above;
    const int32_t steps = asked_steps < 1 ? 1 : asked_steps > WHEEL_MOST_STEPS ? WHEEL_MOST_STEPS : asked_steps;
    const float h = step->dt / (float)steps;
    for (int32_t i = v->first; i >= 0; i = wheels[i].next) {
        rolling *r = &wheels[i];
        r->w.sprung_mass = r->share;
        if (!r->works) {
            lift(&r->w);
            r->w.spin = r->w.compression = 0;
            r->w.rolled = false;
            continue;
        }
        r->rest_load = (r->share + r->mass) * step->gravity_mag;
        r->h_over_inertia = h / r->inertia;
        r->spin_denom = 1.0f + r->damping * h / r->inertia;
        find_ground(r, step->bw, v->body, center, start.q);
        r->w.force = 0;
    }

    const b3Vec3 step_falls = moves ? unlocked(b3MulSV(h, falls), c.locks.linearX, c.locks.linearY, c.locks.linearZ) : (b3Vec3){0, 0, 0};
    substep_frame frame = {0};
    for (int32_t k = 0; k < steps; k++) {
        if (!frame.has_turn || memcmp(&c.turn, &frame.turn, sizeof c.turn) != 0) {
            frame.turn = c.turn;
            frame.has_turn = true;
            frame.has_up = false;
            frame.has_basis = false;
        }
        b3Vec3 force = {0, 0, 0}, twist = {0, 0, 0};
        firm_hold hold = {.mass = v->mass, .brakes = brakes, .rests = !driven_on};
        int rows = 0;
        for (int32_t i = v->first; i >= 0; i = wheels[i].next) {
            if (!wheels[i].works) continue;
            if (wheels[i].w.tire == TIRE_FIRM) firm_forces(&wheels[i], &c, step, h, k == 0, &hold, &force, &twist);
            else wheel_forces(&wheels[i], &c, step, &frame, h, driving, k == 0, &force, &twist);
            rows += wheels[i].rows;
        }
        b3Vec3 impulse = b3MulSV(h, force), turning = b3MulSV(h, twist);
        c.velocity = b3Add(c.velocity, b3Add(pushed(&c, impulse), step_falls));
        c.spin = b3Add(c.spin, twisted(&c, turning));
        if (hold.work > 0) give_firm(&hold, &c, &impulse, &turning);
        if (rows > 0) {
            b3Vec3 vel = c.velocity, spin = c.spin;
            for (int pass = 0; pass < WHEEL_SOLVES; pass++) {
                for (int32_t i = v->first; i >= 0; i = wheels[i].next) {
                    if (!wheels[i].works) continue;
                    if (wheels[i].w.tire == TIRE_FIRM) {
                        hold_firm(&wheels[i], &vel, &spin);
                        continue;
                    }
                    for (int j = 0; j < wheels[i].rows; j++) {
                        wheel_row *row = &wheels[i].row[j];
                        const float goes = b3Dot(row->along, vel) + b3Dot(row->arm, spin);
                        const float to = held_in(row->given + (row->want - goes) * row->inverse, row->least, row->most);
                        const float by = to - row->given;
                        row->given = to;
                        vel = b3MulAdd(vel, by, row->push);
                        spin = b3MulAdd(spin, by, row->turn);
                    }
                }
            }
            c.velocity = vel;
            c.spin = spin;
            for (int32_t i = v->first; i >= 0; i = wheels[i].next) {
                if (!wheels[i].works) continue;
                for (int j = 0; j < wheels[i].rows; j++) {
                    const wheel_row *row = &wheels[i].row[j];
                    impulse = b3MulAdd(impulse, row->given, row->along);
                    turning = b3MulAdd(turning, row->given, row->arm);
                    if (stops(row)) wheels[i].w.force += row->given; // The end of its travel, which is force on the ground too
                }
            }
        }
        c.impulse = b3Add(c.impulse, impulse);
        c.twist = b3Add(c.twist, turning);
        c.at = b3MulAdd(c.at, h, c.velocity);
        c.turn = turned_by(c.turn, b3MulSV(h, c.spin));
    }

    const float per = 1.0f / step->dt;
    for (int32_t i = v->first; i >= 0; i = wheels[i].next) {
        rolling *r = &wheels[i];
        if (!r->works) continue;
        wheel *w = &r->w;
        r->reaction = w->force;
        w->force *= per;
        if (w->tire == TIRE_FIRM) w->forward_slip = w->sideways_slip = r->slips;
        if (!w->grounded) lift(w);
        const float round = 2.0f * PURR_PI_F;
        w->turned += w->turned_by;
        w->turned -= round * purr_round_f(w->turned / round);
        if (!finite_wheel(w)) {
            lift(w);
            w->spin = w->turned = w->turned_by = w->compression = w->sprung_mass = 0;
            w->rolled = false;
            r->reaction = 0;
        }
        // One that goes on turning, or has a motor on, or stands on a body that moves, keeps its body awake: nothing of
        // it would be stepped otherwise
        v->wakeful |= r->motor != 0 || b3AbsFloat(w->spin) * r->radius > v->still || (r->dynamic && w->grounded);
    }
    v->force = b3MulSV(per * bearable(pushed(&c, c.impulse), step->unit), c.impulse);
    v->torque = b3MulSV(per * bearable(twisted(&c, c.twist), 1.0f), c.twist);
    v->given = moves && finite3(float3(v->force)) && finite3(float3(v->torque))
               && !(none(float3(v->force)) && none(float3(v->torque)));
}

// ---------------------------------------------------------------------------
// The step's, from the system RollWheels

// A body that isn't dynamic has no mass in Box3D, where Unity's still has the one it was given and its wheels share it.
// Which vehicle is the next such, from `from` on, to be weighed before the step: -1 when no more are
int32_t b3t_unweighed_wheels(const int32_t from)
{
    if (awake_vehicles == 0) return -1;
    for (int32_t i = from < 0 ? 0 : from; i < vehicle_count; i++) {
        if (!vehicles[i].moves && rolls(&vehicles[i])) return i;
    }
    return -1;
}

int64_t b3t_wheels_body(const int32_t at)
{
    return at >= 0 && at < vehicle_count ? vehicles[at].body : 0;
}

// The wheels that came to stand on another shape in this step, one after another from `from`, or -1: whose shape it is
// only the package's maps know (RollWheels)
int32_t b3t_new_ground(const int32_t from)
{
    if (!wheels_stepped) return -1;
    for (int32_t i = from < 0 ? 0 : from; i < wheel_count; i++) {
        if (wheels[i].of >= 0 && wheels[i].lands && wheels[i].w.grounded) return i;
    }
    return -1;
}

int64_t b3t_ground_body(const int32_t at) { return at >= 0 && at < wheel_count ? wheels[at].w.ground_body : 0; }
int64_t b3t_ground_shape(const int32_t at) { return at >= 0 && at < wheel_count ? wheels[at].w.ground_shape : 0; }

void b3t_set_ground(const int32_t at, const purr_entity ground)
{
    if (at >= 0 && at < wheel_count) wheels[at].w.ground = ground;
}

// Its component's own mass, where it says one, or its shapes'; and its center of mass the same way
void b3t_weigh_wheels(const int32_t at, const float mass, const bool automatic, const purr_float3 center)
{
    if (at < 0 || at >= vehicle_count) return;
    vehicle *v = &vehicles[at];
    float all = 0;
    b3Vec3 middle = {0, 0, 0};
    const int32_t count = b3t_body_shapes(v->body);
    for (int32_t i = 0; i < count; i++) {
        const b3MassData data = b3Shape_ComputeMassData(listed[i]);
        all += data.mass;
        middle = b3MulAdd(middle, data.mass, data.center);
    }
    if (all > 0) middle = b3MulSV(1.0f / all, middle);
    v->mass = mass > 0 ? held_in(mass, LIGHTEST, HEAVIEST) : number(all) ? all : 0.0f;
    v->middle = !automatic && bounded_point(center) ? vec(center) : finite3(float3(middle)) ? middle : (b3Vec3){0, 0, 0};
}

static void keep_awake(const b3BodyId id)
{
    b3World *bw = b3GetWorld(active->id.index1 - 1);
    b3Body *b = b3GetBodyFullId(bw, id);
    // The step counts how long each body that's awake has been still, so it's written there already in every step
    if (b->setIndex == b3_awakeSet) b->sleepTime = 0.0f;
}

void b3t_roll_wheels(const float dt, const purr_float3 gravity, purr_resident *state)
{
    (void)state;
    if (!active || vehicle_count == 0 || hold_asked || !(dt > 0) || !finite3(gravity)) return;
    if (awake_vehicles == 0) {
        wheels_rested += (uint32_t)vehicle_wheels;
        return;
    }
    wheels_stepped = true;
    int32_t awake_wheels = 0;
    for (int32_t i = 0; i < vehicle_count; i++) {
        vehicle *v = &vehicles[i];
        if (!rolls(v)) {
            wheels_rested += (uint32_t)v->count;
            continue;
        }
        if (v->woken) {
            note('R', &v->body, sizeof v->body);
            wake(body_of(active, v->body));
        }
        awake_wheels += v->count;
    }
    wheels_rolled += (uint32_t)awake_wheels;
    const float unit = b3GetLengthUnitsPerMeter();
    const b3Vec3 g = vec(gravity);
    wheel_step step = {
        .bw = b3GetWorld(active->id.index1 - 1),
        .dt = dt,
        .gravity = g,
        .gravity_mag = b3Length(g),
        .unit = unit,
        .slow = WHEEL_SLOW * unit,
        .slip_driven = 0.1f * unit,
        .slip_free = 4.0f * unit,
        .seen_slow = 5.0f * unit,
        .stop_max = 0.5f * unit,
    };
    purr_parallel_for((uint32_t)vehicle_count, roll_vehicle, &step, (uint64_t)awake_wheels * WHEEL_WORK);
    for (int32_t i = 0; i < vehicle_count; i++) {
        const vehicle *v = &vehicles[i];
        if (!rolls(v)) continue;
        const b3BodyId id = body_of(active, v->body);
        if (v->given) {
            note('r', &v->body, sizeof v->body);
            note('r', &v->force, sizeof v->force);
            note('r', &v->torque, sizeof v->torque);
            b3Body_ApplyForceToCenter(id, v->force, false);
            b3Body_ApplyTorque(id, v->torque, false);
        }
        if (v->wakeful) keep_awake(id);
        // A body that can move is pushed by what stands on it as hard as it pushes back
        for (int32_t k = v->first; k >= 0; k = wheels[k].next) {
            const rolling *r = &wheels[k];
            if (!r->works || !r->dynamic || r->reaction == 0) continue;
            const b3BodyId ground = body_of(active, r->ground);
            const b3Vec3 by = b3MulSV(-r->reaction, r->normal);
            const b3Vec3 push = b3MulSV(bearable(b3MulSV(b3Body_GetInverseMass(ground), by), step.unit) / dt, by);
            if (!finite3(float3(push))) continue;
            note('n', &r->ground, sizeof r->ground);
            note('n', &push, sizeof push);
            note('n', &r->ground_point, sizeof r->ground_point);
            b3Body_ApplyForce(ground, push, b3ToPos(r->ground_point), true);
            keep_awake(ground);
        }
    }
}

static inline int32_t lane_after(const rolling *r, const size_t lane)
{
    int32_t left;
    memcpy(&left, (const uint8_t *)&r->w + lane * 4, 4);
    return left;
}

// A wheel of a body that code puts to sleep in this tick: it stands still with it, and what's set of it is what it
// sleeps with, so nothing written in the same tick wakes it in the next
static void stand_still(purr_rows *rows, const uint32_t at)
{
    wheel_whole its;
    purr_rows_get(rows, 0, at, &its);
    its.w.settled = wheel_settled(&its.w);
    its.w.spin = its.w.turned_by = 0;
    purr_rows_set(rows, 0, at, &its);
}

// The systems WriteWheels and WriteWheelParts, through the same rows again: how the step left each, and what's set of it
// only where that was asked for. A lane in which nothing changed isn't written
void b3t_write_wheels(purr_rows *rows, physics *p)
{
    (void)p;
    if (!wheels_stepped && slept_wheels == 0) return;
    const uint32_t picks = wheels_stepped ? picked(rows, wheel_written) : 0, count = purr_rows_count(rows);
    const int32_t base = wheel_written;
    wheel_written += (int32_t)count;
    const rolling *from = &wheels[base];
    for (uint32_t i = 0; slept_wheels > 0 && i < count; i++) {
        if (from[i].of == SLEPT_BODY) stand_still(rows, i);
    }
    if (picks == 0) return;
    const bool whole = picks == count;
    purr_page *const *pages = purr_rows_pages(rows, 0);
    const uint32_t first = rows->first;
    bool set = false;
    for (uint32_t k = 0; k < picks; k++) set |= from[wheel_picks[k]].set;
    for (size_t lane = set ? 0 : WHEEL_SET / 4; lane < WHEEL_LANES; lane++) {
        purr_page *page = pages[lane];
        const int32_t *had = (const int32_t *)purr_page_data(page) + first;
        uint32_t k = 0;
        if (whole) while (k < picks && lane_after(&from[k], lane) == had[k]) k++;
        else while (k < picks && lane_after(&from[wheel_picks[k]], lane) == had[wheel_picks[k]]) k++;
        if (k == picks) continue;
        int32_t *values = purr_rows_page_own(page) ? (int32_t *)purr_page_data(page) + first : purr_rows_ints_mut(rows, 0, lane * 4);
        if (whole) for (; k < picks; k++) values[k] = lane_after(&from[k], lane);
        else for (; k < picks; k++) values[wheel_picks[k]] = lane_after(&from[wheel_picks[k]], lane);
    }
}

void b3t_write_wheel_parts(purr_rows *rows, physics *p)
{
    b3t_write_wheels(rows, p);
}

// Each tick starts with none (b3t_open)
static void clear_wheels(void)
{
    quiet_count = quiet_last = 0;
    wheel_count = wheel_read = wheel_written = vehicle_count = awake_vehicles = vehicle_wheels = slept_wheels = 0;
    wheels_stepped = false;
    last_ground_shape = 0;
    last_ground_stirs = false;
    scenery_moved = -1;
    if (++vehicle_round == 0) {
        if (vehicle_rounds) memset(vehicle_rounds, 0, (size_t)vehicle_indices * sizeof *vehicle_rounds);
        vehicle_round = 1;
    }
}

// For tests and the measuring tools: the wheels stepped so far, and the ones left as they were with their body asleep
int32_t b3t_wheels_rolled(void) { return (int32_t)wheels_rolled; }
int32_t b3t_wheels_rested(void) { return (int32_t)wheels_rested; }
