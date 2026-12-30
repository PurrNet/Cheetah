// A crate whose collider has none of its own material, on a body whose material the build says has a friction of 0.9 and
// a bounciness of 0.3 (identity_materials2d_shape.purr), as Unity's: none to begin with; given ice, through a test of a
// field that may be none; none again by a null, and then by a field that is none and by a choice of the two, its body's
// numbers each time; and a copy of what another has, none too. `==` says which material it is, as Unity's compares two
// objects: the one it was given, a copy of it too, and not another of the same numbers, made on another line or on the
// same one.

using PurrNet.Cheetah;
using UnityEngine;

public class Bare : SimulatedIdentity
{
    public PhysicsMaterial2D ice = new PhysicsMaterial2D { friction = 0, bounciness = 1 };
    public PhysicsMaterial2D none;
    public int ticks;
    public bool had, has;
    public float friction, bounciness;
    public int same;

    [Simulate]
    void Give()
    {
        ticks += 1;
        var own = GetComponent<Collider2D>();
        if (ticks == 1)
            had = own.sharedMaterial != null || none != null || !ice;
        if (ticks == 2 && ice != null)
            own.sharedMaterial = none ?? ice;
        if (ticks == 3)
            own.sharedMaterial = null;
        if (ticks == 4)
            own.sharedMaterial = ice;
        if (ticks == 5)
            own.sharedMaterial = none;
        if (ticks == 6)
        {
            own.sharedMaterial = ice;
            var kept = own.sharedMaterial;
            own.sharedMaterial = null;
            PhysicsMaterial2D nothing = own.sharedMaterial;
            own.sharedMaterial = ticks > 6 ? kept : nothing;
        }
        if (ticks == 7)
            own.sharedMaterial = ticks > 6 ? ice : null;
        has = own.sharedMaterial;
        if (own.sharedMaterial == ice)
            same += 1;
        if (own.sharedMaterial != none)
            same += 100;
        var made = new PhysicsMaterial2D { friction = 0, bounciness = 1 };
        var copy = made;
        if (made == ice || made == Made() || Made() == Made() || made != copy)
            same += 10000;
        if (none is { } || none != default || ice is not { } || ice == default(PhysicsMaterial2D))
            same += 1000000;
        friction = own.friction;
        bounciness = own.bounciness;
    }

    PhysicsMaterial2D Made() => new PhysicsMaterial2D { friction = 0, bounciness = 1 };
}
