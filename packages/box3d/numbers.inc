// The numbers code leaves in a body, before Box3D has them. Included by bridge.c. packages/box2d/numbers.inc is the same
// for Box2D, a package being a folder of its own.
//
// Box3D takes no number that isn't one (what 0 divided by 0 is), nor an infinite one: an assertion of its ends the
// program, and in a build without them the body is nowhere from then on, with what it touches after it. So Enter looks
// at the numbers of each body code wrote something into, and what can't be is refused: the body keeps what the last step
// left it, or begins at 0 where no step has, a push that's no number isn't given, and an error says so once
// (purr/refused.h). A body nothing was written into isn't looked at, so one at rest, or only moving, costs nothing.
//
// Numbers that are each a number can still make one that isn't, inside a step: a joint whose ends are very far apart,
// something almost weightless pushed very hard. The step leaves such a body where it was, at rest
// (b3World_GetUnstableBody), and Leave, which comes to its row, says which it was.

// Whether a number is one a body can have: neither NaN nor infinite, and small enough that what's worked out from it is
// a number too. As a shape's and a joint's are (purr_refused_check)
static bool number_good(const float v)
{
    return v >= -1e12f && v <= 1e12f;
}

static bool numbers_good3(const purr_float3 v)
{
    return number_good(v.x) && number_good(v.y) && number_good(v.z);
}

static bool turn_good(const purr_quaternion q)
{
    return number_good(q.value.x) && number_good(q.value.y) && number_good(q.value.z) && number_good(q.value.w);
}

static bool damping_good(const float v)
{
    return number_good(v) && v >= 0;
}

static bool numbers_good(const body *b)
{
    return numbers_good3(b->position) && turn_good(b->rotation) && numbers_good3(b->velocity) && numbers_good3(b->angular_velocity) &&
           numbers_good3(b->impulse) && numbers_good3(b->angular_impulse) && number_good(b->gravity_scale) && damping_good(b->linear_damping) &&
           damping_good(b->angular_damping) && (uint32_t)b->type <= (uint32_t)b3_dynamicBody;
}

// Said once of each kind of entity: which number, what it was, and what's done instead. Nothing of no entity
static void number_refused(const purr_entity *on, const purr_float3 place, const float value, const int may, const char *name, const char *instead)
{
    if (!on) return;
    const purr_refused_number wrong = {name, value, may};
    const float at[3] = {place.x, place.y, place.z};
    purr_refused_body("Box3D", purr_entity_words(tick_entities, *on), at, 3, &wrong, instead);
}

static float number_wrong(const purr_float3 v)
{
    return !number_good(v.x) ? v.x : !number_good(v.y) ? v.y : v.z;
}

static float turn_wrong(const purr_quaternion q)
{
    return !number_good(q.value.x) ? q.value.x : !number_good(q.value.y) ? q.value.y : !number_good(q.value.z) ? q.value.z : q.value.w;
}

// A body's component with what can't be put right, for Enter, which writes it back. What the last step left is 0 in a
// body that has had none. `on` is whose it is, or NULL to say nothing (another shard's, which says it there)
static void mend_numbers(body *b, const purr_entity *on)
{
    const bool is_new = b->id == 0;
    const purr_float3 zero = {0, 0, 0};
    const purr_float3 was = numbers_good3(b->step_position) ? b->step_position : zero;
    if ((uint32_t)b->type > (uint32_t)b3_dynamicBody) b->type = b3_dynamicBody; // None of the three moves, as in 2D
    if (!numbers_good3(b->position)) {
        number_refused(on, was, number_wrong(b->position), PURR_NUMBER_ANY, "position", is_new ? "so it starts at (0, 0, 0)" : "so it stays where it was");
        b->position = was;
    }
    if (!turn_good(b->rotation)) {
        number_refused(on, b->position, turn_wrong(b->rotation), PURR_NUMBER_ANY, "rotation", is_new ? "so it isn't turned" : "so it stays as it was turned");
        b->rotation = is_new || !turn_good(b->step_rotation) ? turn(b3Quat_identity) : b->step_rotation;
    }
    if (!numbers_good3(b->velocity)) {
        number_refused(on, b->position, number_wrong(b->velocity), PURR_NUMBER_ANY, "velocity", is_new ? "so it starts at rest" : "so it goes on as it went");
        b->velocity = numbers_good3(b->step_velocity) ? b->step_velocity : zero;
    }
    if (!numbers_good3(b->angular_velocity)) {
        number_refused(on, b->position, number_wrong(b->angular_velocity), PURR_NUMBER_ANY, "angular velocity",
                       is_new ? "so it starts without one" : "so it goes on turning as it did");
        b->angular_velocity = numbers_good3(b->step_angular_velocity) ? b->step_angular_velocity : zero;
    }
    if (!numbers_good3(b->impulse)) {
        number_refused(on, b->position, number_wrong(b->impulse), PURR_NUMBER_ANY, "impulse", "so it isn't pushed");
        b->impulse = zero;
    }
    if (!numbers_good3(b->angular_impulse)) {
        number_refused(on, b->position, number_wrong(b->angular_impulse), PURR_NUMBER_ANY, "angular impulse", "so it isn't turned");
        b->angular_impulse = zero;
    }
    if (!number_good(b->gravity_scale)) {
        number_refused(on, b->position, b->gravity_scale, PURR_NUMBER_ANY, "gravity scale", "so it's 1");
        b->gravity_scale = 1;
    }
    if (!damping_good(b->linear_damping)) {
        number_refused(on, b->position, b->linear_damping, PURR_NUMBER_LEAST, "linear damping", "so it's 0");
        b->linear_damping = 0;
    }
    if (!damping_good(b->angular_damping)) {
        number_refused(on, b->position, b->angular_damping, PURR_NUMBER_LEAST, "angular damping", "so it's 0");
        b->angular_damping = 0;
    }
}

// The world's own that a step takes as they are, put right the same way
static purr_float3 gravity_good(const purr_float3 v, const purr_float3 was)
{
    if (numbers_good3(v)) return v;
    const purr_refused_number wrong = {"gravity", number_wrong(v), PURR_NUMBER_ANY};
    purr_refused_world("Box3D", &wrong, "so it stays as it was");
    return was;
}

static int32_t substeps_good(const int32_t substeps)
{
    if (substeps >= 1 && substeps <= 1000) return substeps; // More than that is a step that takes seconds
    const purr_refused_number wrong = {"substeps", (float)substeps, PURR_NUMBER_COUNT};
    purr_refused_world("Box3D", &wrong, substeps < 1 ? "so it steps with 1" : "so it steps with 1000");
    return substeps < 1 ? 1 : 1000;
}

// A number the world is tuned by, as Box3D takes it: none under 0, and none that isn't one
static float tuned(const float value)
{
    return !(value >= 0) ? 0 : value > 1e9f ? 1e9f : value;
}

static int32_t lost_count; // The bodies the last step was left with no numbers for, and the first of them
static int64_t lost;

// After the step
static void find_lost(const world *w)
{
    b3BodyId first;
    lost_count = b3World_GetUnstableBody(w->id, &first);
    if (lost_count > 0) lost = handle(first.index1, first.generation);
}

// For Leave, of a step that lost one: the run with its row says so
static void say_lost(const purr_rows *rows)
{
    const uint32_t count = purr_rows_count(rows);
    const int32_t *ids = purr_rows_ints(rows, 0, offsetof(body, id));
    const int32_t *ids_high = purr_rows_ints(rows, 0, offsetof(body, id) + 4);
    for (uint32_t i = 0; i < count; i++) {
        if ((int64_t)((uint64_t)(uint32_t)ids[i] | (uint64_t)(uint32_t)ids_high[i] << 32) != lost || !purr_rows_has(rows, i)) continue;
        body b;
        purr_rows_get(rows, 0, i, &b);
        const float at[3] = {b.position.x, b.position.y, b.position.z};
        purr_refused_lost("Box3D", purr_entity_words(rows->entities, purr_rows_entities(rows)[i]), at, 3, lost_count - 1);
        return;
    }
}

// Box3D's own assertions, which a number that's allowed can still come to (a box 1e-30 wide, a cast from 1e30 away): one
// that fails is said and the step or the query goes on, as in a build without them. The tests' own stop there, but for the
// one that asks for this (b3t_faults_stop).
#ifdef PURR_PHYSICS_FAULTS_STOP
static bool faults_stop = true;
#else
static bool faults_stop = false;
#endif
static int fault(const char *condition, const char *file, const int line)
{
    if (faults_stop) fprintf(stderr, "Box3D assertion: %s, %s:%d\n", condition, file, line);
    else purr_refused_fault("Box3D", condition, file, line);
    return faults_stop;
}

// For tests: whether an assertion of Box3D's that fails ends the program
void b3t_faults_stop(const bool stop)
{
    faults_stop = stop;
    b3SetAssertFcn(fault);
}
