// A box on a floor of friction 0.4, given 4 meters a second along x at its second tick and a material of friction 0.1
// that combines it by `mode`; or, `twice`, that one and in the same tick one that says no mode, which counts. How its
// material combines, read back from the material and from the collider.

using PurrNet.Cheetah;
using UnityEngine;

public class Combiner : SimulatedIdentity
{
    public PhysicsMaterialCombine2D mode = PhysicsMaterialCombine2D.Minimum;
    public bool twice;
    public int ticks;
    public PhysicsMaterialCombine2D friction, bounce;
    public bool least;
    public Vector2 place;

    [Simulate]
    void Slide()
    {
        ticks += 1;
        var own = GetComponent<Collider2D>();
        if (ticks == 2)
        {
            own.sharedMaterial = new PhysicsMaterial2D { friction = 0.1f, frictionCombine = mode, bounceCombine = PhysicsMaterialCombine2D.Average };
            if (twice)
                own.sharedMaterial = new PhysicsMaterial2D { friction = 0.1f };
            GetComponent<PurrRigidbody2D>().linearVelocityX = 4;
        }
        if (ticks == 60)
            own.sharedMaterial = null;
        friction = own.sharedMaterial.frictionCombine;
        bounce = own.bounceCombine;
        least = own.frictionCombine == PhysicsMaterialCombine2D.Minimum;
        place = GetComponent<PurrRigidbody2D>().position;
    }
}
