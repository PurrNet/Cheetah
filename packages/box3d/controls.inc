typedef struct body_settings {
    purr_float3 force, torque;
    float sleepSpeed, safetyFactor;
    bool enabled, sleeping;
    bool lockPositionX, lockPositionY, lockPositionZ;
    bool lockRotationX, lockRotationY, lockRotationZ;
    bool fastRotation, contactRecycling;
    uint8_t padding[2];
} body_settings;
_Static_assert(sizeof(body_settings) == 44, "BodySettings ABI changed");

static body_settings configure_body(body b, body_settings s)
{
    const b3BodyId id = body_of(active, b.id);
    if (!b3Body_IsValid(id)) return s;
    bool changed = false;
    // In the world where neither these settings nor an Off on its entity keep it out, and back with its component's
    // speeds (off.inc)
    const bool in = s.enabled && !held_off(id);
    if (!s.enabled) kept_out(id);
    if (in != b3Body_IsEnabled(id)) {
        if (in) bring_in(id, b.id, b.velocity, b.angular_velocity); else put_out(id, b.id);
        changed = true;
    }
    if (s.sleeping != b3Body_IsSleepEnabled(id)) { b3Body_EnableSleep(id, s.sleeping); changed = true; }
    if (finite1(s.sleepSpeed) && s.sleepSpeed >= 0 && s.sleepSpeed != b3Body_GetSleepThreshold(id)) {
        b3Body_SetSleepThreshold(id, s.sleepSpeed); changed = true;
    }
    if (finite1(s.safetyFactor) && s.safetyFactor >= 0.01f && s.safetyFactor <= 0.5f && s.safetyFactor != b3Body_GetSafetyFactor(id)) {
        b3Body_SetSafetyFactor(id, s.safetyFactor); changed = true;
    }
    const b3MotionLocks locks = {s.lockPositionX, s.lockPositionY, s.lockPositionZ,
                                s.lockRotationX, s.lockRotationY, s.lockRotationZ};
    const b3MotionLocks old = b3Body_GetMotionLocks(id);
    if (memcmp(&old, &locks, sizeof locks)) { b3Body_SetMotionLocks(id, locks); changed = true; }
    if (s.fastRotation != b3Body_IsFastRotationAllowed(id)) { b3Body_AllowFastRotation(id, s.fastRotation); changed = true; }
    if (s.contactRecycling != b3Body_IsContactRecyclingEnabled(id)) { b3Body_EnableContactRecycling(id, s.contactRecycling); changed = true; }
    if (changed) {
        wake(id);
        note('O', &b.id, sizeof b.id);
        // Cleared padding, with forces recorded separately below.
        body_settings clean = s;
        memset(clean.padding, 0, sizeof clean.padding);
        clean.force = clean.torque = (purr_float3){0};
        note('O', &clean, sizeof clean);
    }
    if (finite3(s.force) && !none(s.force)) {
        b3Body_ApplyForceToCenter(id, vec(s.force), true);
        note('F', &b.id, sizeof b.id); note('F', &s.force, sizeof s.force);
    }
    if (finite3(s.torque) && !none(s.torque)) {
        b3Body_ApplyTorque(id, vec(s.torque), true);
        note('T', &b.id, sizeof b.id); note('T', &s.torque, sizeof s.torque);
    }
    if (!none(s.force) || !none(s.torque)) {
        s.force = s.torque = (purr_float3){0};
    }
    return s;
}

// A run's BodySettings as arrays, a word of them each, and the two fields of their bodies that are read
#define SETTINGS_WORDS (sizeof(body_settings) / sizeof(uint32_t))
enum { SETTINGS_PUSH = 6, SETTINGS_SLEEP = 6, SETTINGS_SAFETY = 7, SETTINGS_BITS = 8 }; // Words: force and torque, then these

_Static_assert(offsetof(body_settings, sleepSpeed) == SETTINGS_SLEEP * 4 && offsetof(body_settings, safetyFactor) == SETTINGS_SAFETY * 4
                   && offsetof(body_settings, enabled) == SETTINGS_BITS * 4 && offsetof(body_settings, lockPositionX) == SETTINGS_BITS * 4 + 2
                   && offsetof(body_settings, lockRotationZ) == SETTINGS_BITS * 4 + 7 && offsetof(body_settings, contactRecycling) == SETTINGS_BITS * 4 + 9,
               "a BodySettings isn't laid out as ConfigureBodies reads it any more");

// Whether Box3D has a body of this world as its settings say already, with no push to give it: what configure_body
// would find, from the settings as arrays and Box3D's own body, without a copy of either. The rest is configure_body's:
// a body that's out of the world, whose settings say so or whose entity is off, and numbers Box3D takes none of.
static bool as_configured(const b3World *world, const int64_t on, const uint32_t *const words[], const uint32_t i)
{
    const uint32_t index = (uint32_t)on - 1u;
    if (index >= (uint32_t)world->bodies.count) return false;
    const b3Body *at = &world->bodies.data[index];
    if (at->setIndex == B3_NULL_INDEX || at->setIndex == b3_disabledSet || at->generation != body_of(active, on).generation) return false;
    uint32_t push = 0;
    for (int k = 0; k < SETTINGS_PUSH; k++) push |= words[k][i] << 1; // -0 is none too
    if (push) return false;
    float sleep_speed, safety_factor;
    memcpy(&sleep_speed, &words[SETTINGS_SLEEP][i], sizeof sleep_speed);
    memcpy(&safety_factor, &words[SETTINGS_SAFETY][i], sizeof safety_factor);
    if (sleep_speed != at->sleepThreshold || safety_factor != at->safetyFactor) return false;
    uint8_t bits[12]; // From `enabled` on, as body_settings has them
    for (int k = 0; k < 3; k++) memcpy(&bits[k * 4], &words[SETTINGS_BITS + k][i], 4);
    if (!bits[0]) return false;
    const uint32_t wanted = (bits[1] ? b3_enableSleep : 0) | (bits[2] ? b3_lockLinearX : 0) | (bits[3] ? b3_lockLinearY : 0)
                            | (bits[4] ? b3_lockLinearZ : 0) | (bits[5] ? b3_lockAngularX : 0) | (bits[6] ? b3_lockAngularY : 0)
                            | (bits[7] ? b3_lockAngularZ : 0) | (bits[8] ? b3_allowFastRotation : 0)
                            | (bits[9] ? b3_bodyEnableContactRecycling : 0);
    return (at->flags & (b3_enableSleep | b3_allLocks | b3_allowFastRotation | b3_bodyEnableContactRecycling)) == wanted;
}

static int64_t settings_rows_read; // For tests: the BodySettings rows ConfigureBodies went through
int64_t b3t_settings_rows(void)
{
    return settings_rows_read;
}

// The system ConfigureBodies. Every body with settings is looked at every tick, and most ticks Box3D has every one
// as it's to be. So a chunk nothing wrote, that was found so, is left alone while C's world goes on from the state the
// last step left (kept.inc, as Weigh does), and in one that's gone through, a body Box3D has as its settings say
// costs a look at Box3D's own (as_configured). What Box3D has of these is changed by configure_body alone, but for
// whether a body is in the world: while one is out (off.inc) nothing is left alone, so that a body whose entity is on
// again is brought back here on every machine, in the rows' order, whatever each has kept.
void b3t_body_settings(purr_rows *rows, physics *p)
{
    (void)p;
    const uint32_t count = purr_rows_count(rows);
    if (!count) return;
    const b3World *world = b3GetWorldFromId(active->id);
    uint64_t content = PURR_HASH_START, version = PURR_HASH_START;
    const bool unwritten = keeping && purr_rows_same(rows, 0, 0, NOW, &content, &version)
                           && purr_rows_same(rows, 0, WEIGHT, 4, &content, &version)
                           && purr_rows_same(rows, 1, 0, sizeof(body_settings), &content, &version);
    const uint64_t key = unwritten ? run_key(rows, 'S', in_line(version)) : 0;
    const bool all_in = !off_marked && world->solverSets.data[b3_disabledSet].bodySims.count == 0;
    const bool asked = purr_rows_asked(rows);
    if (asked && !settings_moved && key && all_in && on->made == on->configured_at && kept_has(key)) return;
    const int32_t *ids = purr_rows_ints(rows, 0, offsetof(body, id));
    const int32_t *ids_high = purr_rows_ints(rows, 0, offsetof(body, id) + 4);
    const int32_t *applied = purr_rows_ints(rows, 0, WEIGHT); // settings_applied is its second byte
    const uint32_t *words[SETTINGS_WORDS];
    // Written rows are written as they are gone through, and may then be elsewhere: only the rows after are read from
    // here, and those are the same in both
    for (size_t k = 0; k < SETTINGS_WORDS; k++) words[k] = (const uint32_t *)purr_rows_ints(rows, 1, k * 4);
    bool nothing = true;
    if (asked) settings_rows_read += count;
    for (uint32_t i = 0; i < count; i++) {
        const int64_t on = (int64_t)((uint64_t)(uint32_t)ids[i] | (uint64_t)(uint32_t)ids_high[i] << 32);
        if (asked) {
            if (!purr_rows_has(rows, i) || (!settings_moved && ((uint32_t)applied[i] & 0x0000ff00u) && as_configured(world, on, words, i))) continue;
            purr_rows_due(rows, i);
            nothing = false;
            continue;
        }
        if (((uint32_t)applied[i] & 0x0000ff00u) && as_configured(world, on, words, i)) continue;
        body b; body_settings s;
        purr_rows_get(rows,0,i,&b); purr_rows_get(rows,1,i,&s);
        s = configure_body(b,s);
        purr_rows_set(rows,1,i,&s);
        if (!b.settings_applied) { b.settings_applied=true; purr_rows_set(rows,0,i,&b); }
        // Another entity with a copy of this Body, and settings of its own, was found as Box3D had it before this
        // one's: the rest are looked at in their turn
        if (!settings_moved && !no_copies()) { settings_moved = true; purr_rows_ask_again(rows); }
    }
    if (asked && nothing) kept_add(key);
}
void b3t_default_body_settings(purr_rows *rows, physics *p)
{
    (void)p;
    if (purr_rows_asked(rows)) {
        // Whether a body has settings to take back is a byte of it, and nothing is done for one that has none: a
        // chunk with none is kept by what that byte's array holds (kept.inc)
        const uint64_t key=content_key(rows,'D',0,offsetof(body,rewind),4);
        if (kept_has(key)) return;
        const uint32_t *flags=(const uint32_t *)purr_rows_ints(rows,0,offsetof(body,rewind));
        bool nothing=true;
        for (uint32_t i=0;i<purr_rows_count(rows);i++) {
            if (!(flags[i] & 0x0000ff00u) || !purr_rows_has(rows,i)) continue;
            nothing=false;
            purr_rows_due(rows,i);
        }
        if (nothing) kept_add(key);
        return;
    }
    for (uint32_t i=0;i<purr_rows_count(rows);i++) {
        body b; purr_rows_get(rows,0,i,&b);
        const body_settings s = {.sleepSpeed=0.05f,.safetyFactor=0.5f,.enabled=true,.sleeping=true,.contactRecycling=true};
        (void)configure_body(b,s);
        b.settings_applied=false; purr_rows_set(rows,0,i,&b);
    }
}

// ---------------------------------------------------------------------------
// A body's mass where code says what it is (Body.mass, centerOfMass, automaticCenterOfMass)
//
// Box3D works a body's mass out from its shapes, each with its density, whenever one is made, taken off or
// changed, and whenever the body's type or its locks change (b3UpdateBodyMassData), and that undoes a mass set
// over it. So Weigh sets the mass a body is to have after all of those in a tick, before the step, and asks
// Box3D only where something moved it: a body's own mass and center say whether Box3D still has them, and
// `weighed` (WEIGHED_MASS, WEIGHED_CENTER) which of the two Box3D has from the body rather than its shapes.
// Its shapes still spread the weight: the inertia is theirs, as much more or less as the mass is, about the center it
// has.

// The range of masses Unity takes (Rigidbody.mass), which keeps a body's inverse mass and its inertia numbers
#define LIGHTEST 1e-7f
#define HEAVIEST 1e9f

// Which of its mass and its center a body is to have of its own: none where it isn't dynamic, as Box3D has no
// mass for one that isn't. A mass that isn't a number, or is none, is what its shapes make; a center that isn't
// a number, or is further than a shape's offset can be, is where they put it.
static uint8_t wanted(const body *b, const b3BodyType type)
{
    if (type != b3_dynamicBody) return 0;
    const bool heavy = b->mass > 0; // A NaN isn't
    const bool centered = !b->automatic_center_of_mass && bounded_point(b->center_of_mass);
    return (uint8_t)((heavy ? WEIGHED_MASS : 0) | (centered ? WEIGHED_CENTER : 0));
}

static float weight_of(const body *b)
{
    return b->mass < LIGHTEST ? LIGHTEST : b->mass > HEAVIEST ? HEAVIEST : b->mass;
}

// Whether Box3D has a body's mass and center as they're to be
static bool weighs_right(const b3BodyId id, const body *b)
{
    const uint8_t want = wanted(b, b3Body_GetType(id));
    if (want == 0 && b->weighed == 0) return true;
    if (want != b->weighed) return false;
    // As Weigh left it, unless Box3D worked it out again since, which leaves its shapes' mass and center: what
    // the body's own would come to only where they're the same numbers
    const b3MassData has = b3Body_GetMassData(id);
    return (!(want & WEIGHED_MASS) || has.mass == weight_of(b)) && (!(want & WEIGHED_CENTER) || same(float3(has.center), b->center_of_mass));
}

// Box3D's mass for one body, as it's to be; what Box3D has of it after (WEIGHED_*) comes back, and `did` says
// whether Box3D was asked to change anything.
static uint8_t weigh(const b3BodyId id, const body *b, bool *did)
{
    if (weighs_right(id, b)) return b->weighed;
    const uint8_t want = wanted(b, b3Body_GetType(id));
    *did = true;
    b3Body_ApplyMassFromShapes(id);
    note('W', &b->id, sizeof b->id);
    note('W', &want, sizeof want);
    if (want == 0) return 0;
    b3MassData data = b3Body_GetMassData(id);
    if (want & WEIGHED_MASS) {
        const float mass = weight_of(b);
        // Its shapes turn it as they're spread, as much more or less as its mass is theirs. With no shape that
        // weighs anything, or a mass so far from theirs that that isn't a number, nothing turns it.
        // (With no solid one its inertia is 1 whatever it weighs, as Unity's.)
        if (data.mass > 0 && b3Body_HasSolidMass(id)) data.inertia = b3MulSM(mass / data.mass, data.inertia);
        if (!(data.mass > 0) || !b3IsValidMatrix3(data.inertia)) data.inertia = b3Mat3_zero;
        data.mass = mass;
    }
    if (want & WEIGHED_CENTER) {
        // Turned about a center that isn't its shapes' own, it's as much harder to turn as the weight is away from it:
        // as Unity has a body whose centerOfMass is set (6000.0.85f2: a car's box, 1640 about x, is 6740 with its center
        // 1.8 m back and 0.4 m down)
        const b3Vec3 off = b3Sub(vec(b->center_of_mass), data.center);
        if (data.inertia.cx.x > 0 || data.inertia.cy.y > 0 || data.inertia.cz.z > 0) {
            const float square = b3Dot(off, off);
            b3Matrix3 about = data.inertia;
            about.cx = b3MulAdd(about.cx, -data.mass * off.x, off);
            about.cy = b3MulAdd(about.cy, -data.mass * off.y, off);
            about.cz = b3MulAdd(about.cz, -data.mass * off.z, off);
            about.cx.x += data.mass * square;
            about.cy.y += data.mass * square;
            about.cz.z += data.mass * square;
            if (b3IsValidMatrix3(about)) data.inertia = about;
        }
        data.center = vec(b->center_of_mass);
    }
    b3Body_SetMassData(id, data);
    note('W', &data, sizeof data);
    return want;
}

// Whether Box3D has a dynamic body of this mass, from its own body and no copy of it
static bool has_mass(const b3World *world, const int64_t on, const float mass)
{
    const uint32_t index = (uint32_t)on - 1u;
    if (index >= (uint32_t)world->bodies.count) return false;
    const b3Body *at = &world->bodies.data[index];
    return at->setIndex != B3_NULL_INDEX && at->generation == body_of(active, on).generation && at->type == b3_dynamicBody && at->mass == mass;
}

void b3t_weigh(purr_rows *rows, physics *p)
{
    (void)p;
    const uint32_t count = purr_rows_count(rows);
    // A chunk of rows nothing wrote, in a tick in which nothing had Box3D work a mass out again and C's world is the
    // state the last step left (masses_moved), is as Weigh left it: kept by which writing its rows' handles,
    // types and masses are (kept.inc)
    uint64_t content = PURR_HASH_START, version = PURR_HASH_START;
    const bool unwritten = keeping && count && purr_rows_same(rows, 0, 0, NOW, &content, &version)
                           && purr_rows_same(rows, 0, WEIGHT, WEIGHT_BYTES, &content, &version);
    const uint64_t key = unwritten ? run_key(rows, 'W', in_line(version)) : 0;
    const bool asked = purr_rows_asked(rows);
    if (asked && !weights_moved && key && masses_moved() == on->weighed_at && kept_has(key)) return;
    // Most bodies have no mass or center of their own, and Box3D none from them: a float and the four bytes from
    // `rewind` say so, the third of them 1 (automaticCenterOfMass) and the fourth 0 (weighed)
    const uint32_t *flags = (const uint32_t *)purr_rows_ints(rows, 0, WEIGHT);
    const float *masses = purr_rows_floats(rows, 0, offsetof(body, mass));
    const int32_t *ids = purr_rows_ints(rows, 0, offsetof(body, id));
    const int32_t *ids_high = purr_rows_ints(rows, 0, offsetof(body, id) + 4);
    const b3World *world = b3GetWorldFromId(active->id);
    bool nothing = true;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t has = flags[i] & 0xffff0000u & ~((uint32_t)SENT << 24); // How it was sent is nothing to its weight
        if (masses[i] == 0 && has == 0x00010000u) continue;
        if (!purr_rows_has(rows, i)) continue;
        // Another entity with a copy of a Body this tick gave a mass, and a mass of its own, was found as Box3D had
        // it before: each one that has any is looked at in its turn once Box3D was told one
        if (asked && weights_moved) {
            purr_rows_due(rows, i);
            continue;
        }
        // ...and one whose mass is its own, and nothing else, has it in Box3D already in most ticks (`weigh`)
        if (has == (0x00010000u | (uint32_t)WEIGHED_MASS << 24) && masses[i] >= LIGHTEST && masses[i] <= HEAVIEST
            && has_mass(world, (int64_t)((uint64_t)(uint32_t)ids[i] | (uint64_t)(uint32_t)ids_high[i] << 32), masses[i])) continue;
        body b;
        purr_rows_get(rows, 0, i, &b);
        const b3BodyId id = body_of(active, b.id);
        if (!b3Body_IsValid(id)) continue;
        const uint8_t before = b.weighed;
        b.weighed &= (uint8_t)~SENT;
        if (asked) {
            if (weighs_right(id, &b)) continue;
            purr_rows_due(rows, i);
            nothing = false;
            continue;
        }
        bool did = false;
        b.weighed = (uint8_t)(weigh(id, &b, &did) | (before & SENT));
        if (did && !weights_moved && !no_copies()) {
            weights_moved = true;
            purr_rows_ask_again(rows);
        }
        if (b.weighed != before) purr_rows_set(rows, 0, i, &b);
    }
    if (asked && !weights_moved && nothing) kept_add(key);
}

// For tests: Box3D's mass for a body as the last tick left it, its center and its inertia about the center, as
// b3MassData has them (one float, three and nine); false where C's world has no such body
_Static_assert(sizeof(b3MassData) == 13 * sizeof(float), "b3MassData isn't 13 floats any more");
bool b3t_mass_data(const int64_t id, float *out)
{
    if (!live.made) return false;
    const b3BodyId at = body_of(&live, id);
    if (!b3Body_IsValid(at)) return false;
    const b3MassData data = b3Body_GetMassData(at);
    memcpy(out, &data, sizeof data);
    return true;
}
