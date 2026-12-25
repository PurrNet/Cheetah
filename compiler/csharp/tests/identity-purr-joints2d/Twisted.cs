// A box of a kilogram welded at a corner, so its weight twists the weld by 5 newton meters, or at its top: what the
// weld holds it by, and whether it's there and on. The first's code lowers the Break Torque to 1 at its fifth tick, so
// the weld is destroyed in the step after (Break Action Destroy); the second's Inspector set a Break Torque of 2 with
// Break Action Disable, and the third's a Break Force of 5 with Disable: each is turned off in the first step and
// stays, as Unity's Disable leaves the joint on its object turned off
using PurrNet.Cheetah;
using UnityEngine;

public class Twisted : SimulatedIdentity
{
    public bool lowers;
    public int ticks;
    public float torque, breakTorque;
    public bool there, on;

    [Simulate]
    void FixedUpdate()
    {
        var weld = GetComponent<PurrFixedJoint2D>();
        ticks += 1;
        there = weld != null;
        if (!there)
            return;
        on = weld.enabled;
        torque = weld.reactionTorque;
        breakTorque = weld.breakTorque;
        if (lowers && ticks == 5)
            weld.breakTorque = 1;
    }
}
