// Unity's objects that are off, in the bake. Included by unity_assets.c.
//
// Where an assembly's simulated C# turns an object off or asks whether one is (its facts' `"active": true`), an object
// Unity saved off is in the match, off, with every value it was saved with: its entity has UnityEngine.InactiveSelf
// where its own flag is off (`activeSelf` false) and UnityEngine.Inactive where it or an object above it is off
// (`activeInHierarchy` false), which the lowering's [Simulate] and [View] methods leave out, and UnityEngine.Unawoken
// with the second: Unity sends an object saved off no `Awake`, `OnEnable` or `Start` until it is first on. They are
// declared here, with the events a turn sends, once for every assembly, as the lowering of a folder's C# writes them
// for its one text. Where no assembly does, an object saved off is left out, but for one a simulated field is set to, or
// that the code's searches find as Unity's do (unity_referenced.inc): it is in the match, off, with UnityEngine.Dormant in
// place of Unawoken, as nothing ever turns it on. An assembly that turns nothing off leaves both kinds out of its methods
// and its messages (its facts' `"leavesOff"`), so what it names is declared whatever the assets hold.

// `active_kept` (declared before the facts are read, in unity_assets.c): the game's code turns objects off, and an
// object saved off is kept. Read from every assembly's facts, before any asset is expanded.
static void active_read(const json *facts)
{
    const json *active = json_get(facts, "active");
    active_kept = active_kept || (active && active->kind == JSON_TRUE);
    const json *left = json_get(facts, "leavesOff");
    active_left = active_left || (left && left->kind == JSON_TRUE);
    // (the turns by a clip that its messages hear: unity_clip_match.inc)
    const json *on = json_get(facts, "hearsEnabling"), *off = json_get(facts, "hearsDisabling");
    if (on && on->kind == JSON_TRUE) active_sent |= 16;
    if (off && off->kind == JSON_TRUE) active_sent |= 32;
    const json *found = json_get(facts, "findsOff");
    off_found = off_found || (found && found->kind == JSON_TRUE);
    // ...and the events its turns send (`active_sent`, reset with `active_kept`): each is declared where one sends it,
    // as one declared that nothing sends is a warning where the embed hears every event (purrc --embed's taps)
    const json *enabling = json_get(facts, "enabling"), *disabling = json_get(facts, "disabling");
    if (enabling && enabling->kind == JSON_TRUE) active_sent |= 1;
    if (disabling && disabling->kind == JSON_TRUE) active_sent |= 2;
    // ...and whether it makes an object off at once and holds its Start back (a pool filling itself: the lowering's
    // Identity.Active.Pool), whose mark is declared beside Unawoken
    const json *unstarted = json_get(facts, "unstarted");
    if (unstarted && unstarted->kind == JSON_TRUE) active_sent |= 4;
    // ...and whether its turns and changes of parent send Settle, whose handler works out what is under the object
    // (the lowering's Identity.Active.Children; settle_text)
    const json *settles = json_get(facts, "settles");
    if (settles && settles->kind == JSON_TRUE) active_sent |= 8;
}

// Whether an object's own flag is off in the match. A prefab's one root is made on where nothing turns objects off.
static bool saved_off(const node *n)
{
    return !n->active && (active_kept || (n != held_root && !n->clip_turns));
}

// ...where a simulated field or a search keeps an object of this asset that is off (held_any): one it is set to or finds,
// and what is on under that
static bool held(const node *n)
{
    if (n->referenced || n->found || n == held_root) return true;
    return turned_on(n) && (!n->parent || held(n->parent));
}

// Whether a GameObject is in the match: on, or saved off where the code turns objects off, or where a simulated field
// or a search has it or one under it (`leads`), or a clip turns it on (unity_clip_match.inc). One a prefab's instance took
// away (m_RemovedGameObjects) is in none.
static bool in_match(const node *n)
{
    if (n->gone) return false;
    if (active_kept) return true;
    return held_any ? n->leads || held(n) : turned_on(n);
}

// The components an entity's object has while it is off, written with its other components (write_entity).
static void active_write(emitter *e, const node *n, const int depth)
{
    if (clip_keeps_off(n)) { // By a clip, which turns it on: its methods wait for that (unity_clip_match.inc)
        indent(&e->out, depth);
        puts_(&e->out, "UnityEngine.Inactive;\n");
        return;
    }
    if (!active_kept && !held_any) return;
    bool off = false;
    for (const node *up = n; up && !off; up = up->parent) off = saved_off(up);
    if (saved_off(n)) {
        indent(&e->out, depth);
        puts_(&e->out, "UnityEngine.InactiveSelf;\n");
    }
    if (off) {
        indent(&e->out, depth);
        puts_(&e->out, "UnityEngine.Inactive;\n");
        indent(&e->out, depth);
        puts_(&e->out, active_kept ? "UnityEngine.Unawoken;\n" : "UnityEngine.Dormant;\n");
    }
}

// An object saved off with an entity under it is an entity too, where the code turns objects off: it holds the flag
// that keeps what is under it off, which a turn on of the entity above it, or of one under it, asks (the lowering's
// Settle). An empty object saved off, with an entity's object under it, is the case; one with nothing of the match
// under it stays out.
static bool entity_itself(const node *n);
static bool children_entity(const node *n);
static bool named_entity(const node *n);

static bool entity_below(const node *n)
{
    for (int i = 0; i < n->child_count; i++) {
        const node *c = n->children[i];
        if (!in_match(c)) continue;
        if (entity_itself(c) || children_entity(c) || named_entity(c) || entity_below(c)) return true;
    }
    return false;
}

static bool active_between(const node *n)
{
    return active_kept && in_match(n) && (n->clip_turns || (!n->active && entity_below(n)));
}

// An entity's body out of the physics while its object is off, as Unity has a Rigidbody or a collider of an object saved
// off: the package's Off, written after its Body (physics_write,
// physics2d_write), as the lowering's turns add it with UnityEngine.Inactive. On a part of a body above it, its own
// colliders out of that body
static void active_body(emitter *e, const node *n, const int depth, const char *package)
{
    if (!active_kept && !held_any) return;
    for (const node *up = n; up; up = up->parent) {
        if (!saved_off(up)) continue;
        indent(&e->out, depth);
        putf(&e->out, "%s.Off;\n", package);
        return;
    }
}

// Where objects are under others, the event a turn and a change of parent send, the test of what is above an object,
// and the handler that works out the object and what is under it: the text the lowering writes for a folder's C#
// (Lowerer.Identity.Active.Children.cs, SettleDeclarations), with what every assembly's facts say, and the packages'
// components an object that is off has, of each package the game has (the lowering's turns add the same).
static void settle_text(text *t, const project *p)
{
    char bodies[64] = "";
    if (unity_rules_of(&p->mappings, "Box3D.Body")) strcat(bodies, ", Box3D.Off");
    if (unity_rules_of(&p->mappings, "Box2D.Body")) strcat(bodies, ", Box2D.Off");
    if (obstacles_asked || links_asked) strcat(bodies, ", Navigation.Off"); // ...and the NavMeshes, what's in the way and the links on it (unity_navmeshes.inc)
    puts_(t, "\n"
             "    // Where objects are under others, a turn and a change of parent send the object Settle: its place in the scene,\n"
             "    // and that of every object under it, is worked out again as its turn in the tick's queue comes\n"
             "    event Settle { Entity of; }\n"
             "\n"
             "    // Whether an object above `at` is off by its own flag. A chain of parents from bytes that comes back on itself\n"
             "    // ends where the walk meets `mark` again.\n"
             "    bool AboveOff(World world, Entity at)\n"
             "    {\n"
             "        mut var up = world.Parent(at);\n"
             "        mut var mark = up;\n"
             "        mut var span = 1;\n"
             "        mut var walked = 0;\n"
             "        while (up != default)\n"
             "        {\n"
             "            if (world.Has<InactiveSelf>(up))\n"
             "                return true;\n"
             "            up = world.Parent(up);\n"
             "            walked += 1;\n"
             "            if (up == mark)\n"
             "                return false;\n"
             "            if (walked == span)\n"
             "            {\n"
             "                mark = up;\n"
             "                span = span * 2;\n"
             "                walked = 0;\n"
             "            }\n"
             "        }\n"
             "        return false;\n"
             "    }\n"
             "\n"
             "    // `of` and every object under it, depth first in Unity's order, passing over what is under an object off by its\n"
             "    // own flag: each is off where `of` or an object above it is off by its own, and on where none is. Each is told and\n"
             "    // given what it is, where it was so already too: what hears a turn runs only where it changes, and the last word\n"
             "    // the tick says of an object is the one it ends with. One going on is told as the walk reaches it, before what is\n"
             "    // under it; one going off as the walk leaves it, after what is under it (Unity's OnEnable comes before its\n"
             "    // children's, and its OnDisable after theirs). The walk goes down to a child only where it names the entity above\n"
             "    // as its parent, and never back to `of`, so it ends whatever links a world from bytes holds.\n"
             "    event(Settle settle) Settled(World world)\n"
             "    {\n"
             "        Entity none = default;\n"
             "        var from = settle.of;\n"
             "        bool off = world.Has<InactiveSelf>(from) || AboveOff(world, from);\n"
             "        mut var at = from;\n"
             "        while (true)\n"
             "        {\n"
             "            if (!off)\n"
             "            {\n");
    if (active_sent & 1) puts_(t, "                at.Send(Enabling { });\n");
    putf(t, "                at.Remove(Inactive, Unawoken%s%s);\n", active_sent & 4 ? ", Unstarted" : "", bodies);
    puts_(t, "            }\n"
             "            mut var down = world.FirstChild(at);\n"
             "            while (down != none && down != from && world.Parent(down) == at && world.Has<InactiveSelf>(down))\n"
             "                down = world.NextSibling(down);\n"
             "            if (down != none && down != from && world.Parent(down) == at)\n"
             "            {\n"
             "                at = down;\n"
             "                continue;\n"
             "            }\n"
             "            // `at` is left, everything under it told; then the one after it, or after the nearest above it that has one\n"
             "            while (true)\n"
             "            {\n"
             "                if (at == none)\n"
             "                    return;\n"
             "                if (off)\n"
             "                {\n");
    if (active_sent & 2) puts_(t, "                    at.Send(Disabling { });\n");
    putf(t, "                    at.Add(Inactive%s);\n", bodies);
    puts_(t, "                }\n"
             "                if (at == from)\n"
             "                    return;\n"
             "                mut var after = world.NextSibling(at);\n"
             "                var above = world.Parent(at);\n"
             "                while (after != none && after != from && world.Parent(after) == above && world.Has<InactiveSelf>(after))\n"
             "                    after = world.NextSibling(after);\n"
             "                if (after != none && after != from && world.Parent(after) == above)\n"
             "                {\n"
             "                    at = after;\n"
             "                    break;\n"
             "                }\n"
             "                at = above;\n"
             "            }\n"
             "        }\n"
             "    }\n");
}

// What the build declares of them, after `before` (malloc'd, or NULL; taken), as the lowering writes it
// (Lowerer.Identity.Active.cs, ActiveDeclarations). NULL where nothing is declared and nothing was before.
static char *active_declarations(const project *p, char *before)
{
    if (!active_kept && !active_left && !held_ever && !clips_turn_off) return before;
    text t = {0};
    // ([TickEnd]: a turn on is the component taken away, which all code sees at the tick's end, so a turn off is as late)
    puts_(&t, before ? before : "");
    if (before) puts_(&t, "\n");
    free(before);
    if (!active_kept) {
        puts_(&t, "// Unity's objects that are off, which this game's code never turns on: an entity whose object is off has\n"
                  "// Inactive and Dormant, and InactiveSelf where its own flag is what is off\n"
                  "namespace UnityEngine\n{\n");
        if (held_ever) puts_(&t, "    [Sparse, TickEnd] component InactiveSelf { }\n"); // Unity's side looks at each frame's, where there is one
        puts_(&t, "    [TickEnd] component Inactive { }\n    [Sparse] component Dormant { }\n");
        if (clips_turn_off) {
            puts_(&t, "    // ClipTurns: a clip turns objects with a class of the game's, which hears it where this says so\n");
            if (active_sent & 16) puts_(&t, "    event Enabling { }\n");
            if (active_sent & 32) puts_(&t, "    event Disabling { }\n");
        }
        puts_(&t, "}\n");
        return t.s;
    }
    puts_(&t, "// Unity's objects that are off: an entity has InactiveSelf while `activeSelf` is false, and Inactive while\n"
              "// `activeInHierarchy` is (what Unity runs no method of); Unawoken while it was never on (Unity sent it no\n"
              "// Awake). A turn sends it Enabling or Disabling where Unity's messages hear them\n"
              "namespace UnityEngine\n{\n"
              "    [Sparse, TickEnd] component InactiveSelf { }\n"
              "    [TickEnd] component Inactive { }\n"
              "    [Sparse] component Unawoken { }\n");
    if (active_left) puts_(&t, "    [Sparse] component Dormant { }\n"); // An assembly that turns nothing off names it; no entity has it here
    if (active_sent & 4) puts_(&t, "    [Sparse, TickEnd] component Unstarted { }\n");
    if (active_sent & 1) puts_(&t, "    event Enabling { }\n");
    if (active_sent & 2) puts_(&t, "    event Disabling { }\n");
    if (active_sent & 8) settle_text(&t, p); // ...and what works out what is under an object, where objects are under others
    puts_(&t, "}\n");
    return t.s;
}

// ---- A script saved disabled ----
//
// Where an assembly's simulated C# reads or writes a class's `enabled` (its facts' `disabled`, the components that say
// a script of it is off), a script of the class Unity saved disabled is in the match, off, with every value it was
// saved with: its entity has the two after the class's component, which the lowering's [Simulate] and [View] methods of
// the class leave out, and which wait for its first enable to send it `Start`. Where no code of the class does, nothing
// can keep it off: it is in the match, on, and the bake says so.

// Its Enabled, as its script's document has it, on the slot of the class whose script it is.
static void script_read(node *n, const map_component *c, const yaml_node *body)
{
    if (!c->identity) return;
    n->owned[owned_slot(n, c)].off = yaml_number(body, "m_Enabled", 1) == 0;
}

// ...and as a prefab's instance changes it. True where it was its Enabled.
static bool script_modified(node *n, const map_component *c, const char *path, const double value)
{
    if (!c->identity || strcmp(path, "m_Enabled") != 0) return false;
    n->owned[owned_slot(n, c)].off = value == 0;
    return true;
}

// What says it is off, after its component (write_owned).
static void script_write(emitter *e, const node *n, const owned *o, const int depth)
{
    if (!o->off || !o->component->identity || o->removed) return;
    if (o->component->disabled_count == 0) {
        char *object = object_said(e, n);
        const char *full = o->component->class_name ? o->component->class_name : o->component->name;
        const char *dot = strrchr(full, '.');
        const char *name = dot ? dot + 1 : full;
        say_warning_at(e->file->local, 0, 0,
                       "%s has its %s disabled in the Inspector, but it still runs, because no simulated code "
                       "uses its `enabled`. Enable or remove it, or turn it on in code: "
                       "`GetComponent<%s>().enabled = true;`", object, name, name);
        free(object);
        return;
    }
    for (int i = 0; i < o->component->disabled_count; i++) {
        indent(&e->out, depth);
        putf(&e->out, "%s;\n", o->component->disabled[i]);
    }
}
