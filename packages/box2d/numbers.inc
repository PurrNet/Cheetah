// The numbers code leaves in a body, before Box2D has them. Included by bridge.c.
//
// Box2D takes no number that isn't one (what 0 divided by 0 is), nor an infinite one: an assertion of its ends the
// program, and in a build without them the body is nowhere from then on, with what it touches after it. So Enter looks
// at the numbers of each body code wrote something into, and what can't be is refused: the body keeps what the last step
// left it, or begins at 0 where no step has, a push that's no number isn't given, and an error says so once
// (purr/refused.h). A body nothing was written into isn't looked at, so one at rest, or only moving, costs nothing.
//
// Numbers that are each a number can still make one that isn't, inside a step: a joint whose ends are very far apart,
// something almost weightless pushed very hard. The step leaves such a body where it was, at rest
// (b2World_GetUnstableBody), and Leave, which comes to its row, says which it was.

// Whether a number is one a body can have: neither NaN nor infinite, and small enough that what's worked out from it is
// a number too. As a shape's and a joint's are (purr_refused_check)
static bool number_good(const float v)
{
    return v >= -1e12f && v <= 1e12f;
}

static bool numbers_good(const body *b)
{
    return number_good(b->position.x) && number_good(b->position.y) && number_good(b->angle) && number_good(b->velocity.x) &&
           number_good(b->velocity.y) && number_good(b->spin) && number_good(b->impulse.x) && number_good(b->impulse.y) && number_good(b->turn);
}

// How it's to be, which ConfigureBodies keeps up and a new body is made with: a number that can't be is as if it wasn't
// said
static float gravity_of(const float v)
{
    return number_good(v) ? v : 1;
}

static float damping_of(const float v)
{
    return number_good(v) && v >= 0 ? v : 0;
}

// Said once of each kind of entity: which number, what it was, and what's done instead. Nothing of no entity
static void number_refused(const purr_entity *on, const purr_float2 place, const float value, const char *name, const char *instead)
{
    if (!on) return;
    const purr_refused_number wrong = {name, value, PURR_NUMBER_ANY};
    const float at[2] = {place.x, place.y};
    purr_refused_body("Box2D", purr_entity_words(tick_entities, *on), at, 2, &wrong, instead);
}

static float number_wrong(const purr_float2 v)
{
    return number_good(v.x) ? v.y : v.x;
}

// A body's component with what can't be put right, for Enter, which writes it back. What the last step left is 0 in a
// body that has had none. `on` is whose it is, or NULL to say nothing (another shard's, which says it there)
static void mend_numbers(body *b, const purr_entity *on)
{
    const bool is_new = b->id == 0;
    purr_float2 *const at = &b->position, *const was = &b->step_position;
    if (!number_good(was->x) || !number_good(was->y)) *was = (purr_float2){0, 0};
    if (!number_good(b->step_velocity.x) || !number_good(b->step_velocity.y)) b->step_velocity = (purr_float2){0, 0};
    if (!number_good(b->step_angle)) b->step_angle = 0;
    if (!number_good(b->step_spin)) b->step_spin = 0;
    if (!number_good(at->x) || !number_good(at->y)) {
        number_refused(on, *was, number_wrong(*at), "position", is_new ? "so it starts at (0, 0)" : "so it stays where it was");
        *at = *was;
    }
    if (!number_good(b->angle)) {
        number_refused(on, *at, b->angle, "angle", is_new ? "so it isn't turned" : "so it stays as it was turned");
        b->angle = b->step_angle;
    }
    if (!number_good(b->velocity.x) || !number_good(b->velocity.y)) {
        number_refused(on, *at, number_wrong(b->velocity), "velocity", is_new ? "so it starts at rest" : "so it goes on as it went");
        b->velocity = b->step_velocity;
    }
    if (!number_good(b->spin)) {
        number_refused(on, *at, b->spin, "spin", is_new ? "so it starts without one" : "so it goes on turning as it did");
        b->spin = b->step_spin;
    }
    if (!number_good(b->impulse.x) || !number_good(b->impulse.y)) {
        number_refused(on, *at, number_wrong(b->impulse), "impulse", "so it isn't pushed");
        b->impulse = (purr_float2){0, 0};
    }
    if (!number_good(b->turn)) {
        number_refused(on, *at, b->turn, "turning impulse", "so it isn't turned");
        b->turn = 0;
    }
}

// The world's own two that a step takes as they are, put right the same way
static purr_float2 gravity_good(const purr_float2 v, const b2Vec2 was)
{
    if (number_good(v.x) && number_good(v.y)) return v;
    const purr_refused_number wrong = {"gravity", number_wrong(v), PURR_NUMBER_ANY};
    purr_refused_world("Box2D", &wrong, "so it stays as it was");
    return (purr_float2){was.x, was.y};
}

static int32_t substeps_good(const int32_t substeps)
{
    if (substeps >= 1 && substeps <= 1000) return substeps; // More than that is a step that takes seconds
    const purr_refused_number wrong = {"substeps", (float)substeps, PURR_NUMBER_COUNT};
    purr_refused_world("Box2D", &wrong, substeps < 1 ? "so it steps with 1" : "so it steps with 1000");
    return substeps < 1 ? 1 : 1000;
}

static int32_t lost_count; // The bodies the last step was left with no numbers for, and the first of them
static int64_t lost;

// After the step
static void find_lost(const world *w)
{
    b2BodyId first;
    lost_count = b2World_GetUnstableBody(w->id, &first);
    if (lost_count > 0) lost = handle(first.index1, first.generation);
}

// For Leave, of a step that lost one: the run with its row says so
static void say_lost(const purr_rows *rows)
{
    const uint32_t count = purr_rows_count(rows);
    const body_fields f = fields_of(rows);
    for (uint32_t i = 0; i < count; i++) {
        if ((int64_t)((uint64_t)(uint32_t)f.id[i] | (uint64_t)(uint32_t)f.id_high[i] << 32) != lost || !purr_rows_has(rows, i)) continue;
        const float at[2] = {f.x[i], f.y[i]};
        purr_refused_lost("Box2D", purr_entity_words(rows->entities, purr_rows_entities(rows)[i]), at, 2, lost_count - 1);
        return;
    }
}

// Box2D's own assertions, which a number that's allowed can still come to (a box 1e-30 wide, a cast from 1e30 away): one
// that fails is said and the step or the query goes on, as in a build without them. The tests' own stop there, but for the
// one that asks for this (b2t_faults_stop).
#ifdef PURR_PHYSICS_FAULTS_STOP
static bool faults_stop = true;
#else
static bool faults_stop = false;
#endif
static int fault(const char *condition, const char *file, const int line)
{
    if (faults_stop) fprintf(stderr, "Box2D assertion: %s, %s:%d\n", condition, file, line);
    else purr_refused_fault("Box2D", condition, file, line);
    return faults_stop;
}

// For tests: whether an assertion of Box2D's that fails ends the program
void b2t_faults_stop(const bool stop)
{
    faults_stop = stop;
    b2SetAssertFcn(fault);
}
