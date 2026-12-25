// A box of a kilogram welded to the world at its first tick, which reads the force its weld holds it by over each step
// (Unity's currentForce: its weight, 10 newtons) and lowers the weld's Break Force to 5 at tick 20: the weld breaks,
// and its GetComponent<PurrJoint>() is none from then on.

using PurrNet.Cheetah;
using UnityEngine;

public class Snapper : SimulatedIdentity
{
    public float force;
    public int ticks, gone;

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        if (ticks == 1)
        {
            gameObject.AddComponent<PurrFixedJoint>();
            return;
        }
        var joint = GetComponent<PurrJoint>();
        if (!joint)
        {
            gone += 1;
            return;
        }
        force = joint.currentForce.magnitude;
        if (ticks == 20)
            joint.breakForce = 5;
    }
}
