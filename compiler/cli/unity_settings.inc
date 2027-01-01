// The settings of what the match plays that do nothing there, said where one is changed: once for an object, with every such
// setting it has, and once for a file's objects that have the same ones, with how many they are.
//
// The settings here are those the bake makes nothing of that change what Unity's physics does. Which there are Unity itself
// is asked (unity/Navigation's SettingsTests): each one it saves counts in the match, is said, or is one that needn't be, by
// that test's own list. What needs more than a changed value to say is said where the component is baked (physics_unsaid).
//
// Included by unity_assets.c after unity_joints2d.inc.

typedef struct ignored_setting {
    const char *key;  // As Unity saves it
    const char *name; // As the Inspector has it
    uint32_t plain;   // The layers it starts as...
    const char *put;  // ...as the Inspector names them
} ignored_setting;

static const ignored_setting ignored_settings[] = {
    {"m_IncludeLayers.m_Bits", "Include Layers", 0, "Nothing"},
    {"m_ExcludeLayers.m_Bits", "Exclude Layers", 0, "Nothing"},
    // A 2D collider's alone
    {"m_ForceSendLayers.m_Bits", "Force Send Layers", UINT32_MAX, "Everything"},
    {"m_ForceReceiveLayers.m_Bits", "Force Receive Layers", UINT32_MAX, "Everything"},
    {"m_ContactCaptureLayers.m_Bits", "Contact Capture Layers", UINT32_MAX, "Everything"},
    {"m_CallbackLayers.m_Bits", "Callback Layers", UINT32_MAX, "Everything"},
};
#define IGNORED_SETTINGS ((int)(sizeof ignored_settings / sizeof ignored_settings[0]))

// What was said of a file's objects: the text, the first object it's of and the last, and how many there are
typedef struct settings_alike {
    char *what, *why, *first;
    const node *last;
    int count;
} settings_alike;

static settings_alike *settings_found;
static int settings_found_count, settings_found_capacity;

// "a, b and c"
static void settings_and(text *t, const int at, const int count)
{
    if (at) puts_(t, at + 1 == count ? " and " : ", ");
}

// What component `o` of `n` has changed of them, kept until the file's end (settings_said)
static void settings_of(const emitter *e, const node *n, const owned *o, const physics_kind kind)
{
    int changed[IGNORED_SETTINGS], count = 0, groups = 0;
    for (int i = 0; i < IGNORED_SETTINGS; i++) {
        const ignored_setting *s = &ignored_settings[i];
        if ((uint32_t)(int64_t)physics_number(o, s->key, s->plain) != s->plain) changed[count++] = i;
    }
    if (!count) return;
    for (int i = 0; i < count; i++) groups += !i || ignored_settings[changed[i]].plain != ignored_settings[changed[i - 1]].plain;
    text what = {0}, why = {0};
    putf(&what, "%s %s with ", kind == PHYSICS_EDGE_2D ? "an" : "a", physics_said_key(kind));
    for (int i = 0; i < count; i++) {
        settings_and(&what, i, count);
        puts_(&what, ignored_settings[changed[i]].name);
    }
    puts_(&what, " set");
    // "Set it to Nothing", "Set them to Everything", or "Set Exclude Layers to Nothing, and Callback Layers to Everything"
    putf(&why, "which %s nothing in the match. Set ", count == 1 ? "does" : "do");
    for (int i = 0; i < count;) {
        int end = i + 1;
        while (end < count && ignored_settings[changed[end]].plain == ignored_settings[changed[i]].plain) end++;
        if (i) puts_(&why, ", and ");
        if (groups == 1) puts_(&why, count == 1 ? "it" : "them");
        for (int k = i; groups > 1 && k < end; k++) {
            settings_and(&why, k - i, end - i);
            puts_(&why, ignored_settings[changed[k]].name);
        }
        putf(&why, " to %s", ignored_settings[changed[i]].put);
        i = end;
    }
    settings_alike *a = NULL;
    for (int i = 0; i < settings_found_count && !a; i++) {
        if (strcmp(settings_found[i].what, what.s) == 0) a = &settings_found[i];
    }
    if (!a) {
        grow((void **)&settings_found, &settings_found_capacity, settings_found_count, sizeof *settings_found);
        a = &settings_found[settings_found_count++];
        *a = (settings_alike){dup(what.s), dup(why.s), object_said(e, n), NULL, 0};
    }
    if (a->last != n) { // (its second BoxCollider with the same is said with the first)
        a->last = n;
        a->count++;
        hints_note(e, n, what.s, why.s); // ...and into the editor's record of each object (unity_hints.inc)
    }
    free(what.s);
    free(why.s);
}

// An object's own
static void settings_unsaid(const emitter *e, const node *n)
{
    static const physics_kind kinds[] = {PHYSICS_BOX, PHYSICS_SPHERE, PHYSICS_CAPSULE, PHYSICS_MESH, PHYSICS_TERRAIN,
                                         PHYSICS_CONTROLLER, PHYSICS_RIGIDBODY_2D, PHYSICS_BOX_2D, PHYSICS_CIRCLE_2D,
                                         PHYSICS_CAPSULE_2D, PHYSICS_POLYGON_2D, PHYSICS_EDGE_2D, PHYSICS_TILEMAP_2D,
                                         PHYSICS_COMPOSITE_2D};
    for (int k = 0; k < (int)(sizeof kinds / sizeof kinds[0]); k++) {
        const owned **all;
        const int count = physics_colliders(n, kinds[k], &all);
        for (int i = 0; i < count; i++) {
            const owned *o = all[i];
            const bool flat = kinds[k] >= PHYSICS_RIGIDBODY_2D;
            if (!physics_said_here(e, o)) continue;
            // One that's off and stays so, or one merged into a composite, which has settings of its own
            if (physics_number(o, "m_Enabled", 1) == 0 && !(flat ? physics2d_switchable(n) : physics_switchable(n))) continue;
            if (flat && kinds[k] != PHYSICS_COMPOSITE_2D && kinds[k] != PHYSICS_RIGIDBODY_2D && physics2d_merged(n, o)) continue;
            settings_of(e, n, o, kinds[k]);
        }
        free((void *)all);
    }
}

// The file's, said together once its objects are through
static void settings_said(const emitter *e)
{
    for (int i = 0; i < settings_found_count; i++) {
        settings_alike *a = &settings_found[i];
        if (a->count == 1) say_warning_at(e->file->local, 0, 0, "%s has %s, %s", a->first, a->what, a->why);
        else say_warning_at(e->file->local, 0, 0, "%s and %d more have %s, %s", a->first, a->count - 1, a->what, a->why);
        free(a->what);
        free(a->why);
        free(a->first);
    }
    settings_found_count = 0;
}

// ---------------------------------------------------------------------------
// The project's physics settings

typedef struct ignored_project_setting {
    const char *key, *name; // As Unity saves it, and as Project Settings has it
    double plain;           // What Unity makes a project with
    const char *asked;      // What the game's code has where it matters, NULL for always
} ignored_project_setting;

// How Unity solves and rests its bodies, which Box3D and Box2D do their own way, and what they have no equal of. Not those
// that say how fast Unity's physics is, how it's stepped or what it draws (SettingsTests' own list)
static const ignored_project_setting ignored_physics[] = {
    {"m_DefaultMaxDepenetrationVelocity", "Default Max Depenetration Velocity", 10, NULL},
    {"m_DefaultSolverIterations", "Default Solver Iterations", 6, NULL},
    {"m_DefaultSolverVelocityIterations", "Default Solver Velocity Iterations", 1, NULL},
    {"m_QueriesHitBackfaces", "Queries Hit Backfaces", 0, "UnityQueryFilter("},
    {"m_EnableAdaptiveForce", "Enable Adaptive Force", 0, NULL},
    {"m_GenerateOnTriggerStayEvents", "Generate On Trigger Stay Events", 1, "_OnTriggerStay("},
    {"m_InvokeCollisionCallbacks", "Invoke Collision Callbacks", 1, "_OnCollision"},
    {"m_ContactPairsMode", "Contact Pairs Mode", 0, NULL},
    {"m_FrictionType", "Friction Type", 0, NULL},
    {"m_SolverType", "Solver Type", 0, NULL},
    {"m_ImprovedPatchFriction", "Improved Patch Friction", 0, NULL},
    {"m_FastMotionThreshold", "Fast Motion Threshold", 3.4028234663852886e+38, NULL},
    {NULL, NULL, 0, NULL},
};
static const ignored_project_setting ignored_physics2d[] = {
    {"m_VelocityIterations", "Velocity Iterations", 8, NULL},
    {"m_PositionIterations", "Position Iterations", 3, NULL},
    {"m_ContactThreshold", "Contact Threshold", 0, NULL},
    {"m_MaxLinearCorrection", "Max Linear Correction", 0.2, NULL},
    {"m_MaxAngularCorrection", "Max Angular Correction", 8, NULL},
    {"m_BaumgarteScale", "Baumgarte Scale", 0.2, NULL},
    {"m_BaumgarteTimeOfImpactScale", "Baumgarte Time Of Impact Scale", 0.75, NULL},
    {"m_TimeToSleep", "Time To Sleep", 0.5, NULL},
    {"m_AngularSleepTolerance", "Angular Sleep Tolerance", 2, NULL},
    {"m_SimulationLayers", "Simulation Layers", 4294967295.0, NULL},
    {"m_UseSubStepping", "Use Sub Stepping", 0, NULL},
    {"m_CallbacksOnDisable", "Callbacks On Disable", 1, "Exit2D("},
    {NULL, NULL, 0, NULL},
};

static void project_settings_said(const project *p, const yaml_node *settings, const bool flat)
{
    text names = {0};
    const ignored_project_setting *changed[sizeof ignored_physics2d / sizeof ignored_physics2d[0]];
    int count = 0;
    for (const ignored_project_setting *s = flat ? ignored_physics2d : ignored_physics; s->key; s++) {
        const yaml_node *at = yaml_get(settings, s->key);
        const bool mask = at && at->kind == YAML_MAP;
        const double value = mask ? yaml_number(at, "m_Bits", s->plain) : yaml_number(settings, s->key, s->plain);
        if (fabs(value - s->plain) <= (mask ? 0 : fabs(s->plain) * 1e-5)) continue;
        if (s->asked && !csharp_says(p, (const char *const[]){s->asked, NULL})) continue;
        changed[count++] = s;
    }
    if (!count) return;
    for (int i = 0; i < count; i++) {
        settings_and(&names, i, count);
        puts_(&names, changed[i]->name);
    }
    say_warning_at(flat ? "ProjectSettings/Physics2DSettings.asset" : "ProjectSettings/DynamicsManager.asset", 0, 0,
                   "Project Settings > Physics%s has %s changed, which %s nothing in the match. Reset %s", flat ? " 2D" : "",
                   names.s, count == 1 ? "does" : "do", count == 1 ? "it" : "them");
    free(names.s);
}
