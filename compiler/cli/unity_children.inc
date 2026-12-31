// What is under an object, in the bake. Included by unity_assets.c.
//
// Where a class's simulated C# asks what is under its own object (`transform.childCount`, `GetChild`, a `foreach` over
// its `transform`: an identity's facts say `"children": true`), every object under one of that class's objects that
// is in the match is an entity too: an empty waypoint, a muzzle, a spawn point with no script among them, each with
// its place (its GameObject's Transform, offered) and its link to the entity above it, among its siblings in Unity's
// order (`collect`). Where some code asks it of an object that may be any entity's (a reference's, a Transform it
// keeps, a parameter's: the assembly's `"childrenOfAny": true`), every object under any entity's object is. An object
// with no entity above it stays out, and where no code asks, nothing here makes an entity or writes a byte.

// An assembly's code asks what is under an object that may be any entity's (`children_any`, declared beside
// active_kept). Read from every assembly's facts, before any asset is expanded
static void children_read(const json *facts)
{
    const json *any = json_get(facts, "childrenOfAny");
    children_any = children_any || (any && any->kind == JSON_TRUE);
}

// Whether an object is an entity for being under one whose code asks what is under it. The objects between it and
// that one are entities too, by the same rule, so the link is to the object right above it.
static bool children_entity(const node *n)
{
    for (const node *up = n->parent; up; up = up->parent) {
        if (!entity_itself(up) || !in_match(up)) continue;
        if (children_any) return true;
        // A class's, or its base's: an object of a derived class has the base's component too (`as`)
        for (int i = 0; i < up->owned_count; i++) {
            if (!up->owned[i].removed && up->owned[i].component->identity && up->owned[i].component->children) return true;
        }
    }
    return false;
}
