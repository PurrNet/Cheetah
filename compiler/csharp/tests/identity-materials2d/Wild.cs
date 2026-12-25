// A box on a floor given what its shape can't hold: a material of NaN friction and a bounciness below none at its
// second tick, one of a billion friction and an infinite bounciness at its fifth (Unity's keep a new material's number
// for NaN and an infinity, and hold a friction to 100000), and an offset of NaN and of infinities at its seventh and
// ninth. Its shape stays on the floor: the numbers are held where Box2D takes them.

using PurrNet.Cheetah;
using UnityEngine;

public class Wild : SimulatedIdentity
{
    public float zero;
    public int ticks;
    public float friction, bounciness;
    public Vector2 offset;
    public Vector2 place;

    [Simulate]
    void Go()
    {
        ticks += 1;
        float nan = zero / zero, infinite = 1 / zero;
        var own = GetComponent<Collider2D>();
        if (ticks == 2)
            own.sharedMaterial = new PhysicsMaterial2D { friction = nan, bounciness = -1 };
        if (ticks == 5)
            own.sharedMaterial = new PhysicsMaterial2D { friction = 1e9f, bounciness = infinite };
        if (ticks == 7)
            own.offset = new Vector2(nan, 0.5f);
        if (ticks == 9)
            own.offset = new Vector2(infinite, -infinite);
        if (ticks == 11)
            own.offset = new Vector2(0, 0);
        friction = own.friction;
        bounciness = own.bounciness;
        offset = own.offset;
        place = GetComponent<PurrRigidbody2D>().position;
    }
}
