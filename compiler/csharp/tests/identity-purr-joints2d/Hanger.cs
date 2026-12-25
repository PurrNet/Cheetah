// A box of a kilogram welded to a hook: it reads what its weld holds it by, its weight, and the first one's code lowers
// the Break Force under it at its fifth tick, so the weld breaks in the step after and the box falls. The other's is
// 100, as the Inspector set it, and holds
using PurrNet.Cheetah;
using UnityEngine;

public class Hanger : SimulatedIdentity
{
    public bool weak;
    public int ticks;
    public float force, breakForce;
    public bool broken;

    [Simulate]
    void FixedUpdate()
    {
        var weld = GetComponent<PurrFixedJoint2D>();
        ticks += 1;
        broken = weld == null;
        if (broken)
            return;
        force = weld.reactionForce.magnitude;
        breakForce = weld.breakForce;
        if (weak && ticks == 5)
            weld.breakForce = 5;
    }
}
