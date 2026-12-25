// A ball on a rope to the world: its joint turned off at its fifth tick, on at its eighth, and destroyed at its tenth
using PurrNet.Cheetah;
using UnityEngine;

public class Cutter : SimulatedIdentity
{
    public int ticks;
    public bool on, there, free, collides;

    [Simulate]
    void FixedUpdate()
    {
        var rope = GetComponent<PurrDistanceJoint2D>();
        ticks += 1;
        there = rope != null;
        if (!there)
            return;
        on = rope.enabled;
        free = rope.connectedBody == null;
        collides = rope.enableCollision;
        if (ticks == 5)
            rope.enabled = false;
        else if (ticks == 8)
            rope.enabled = true;
        else if (ticks == 10)
            Destroy(rope);
    }
}
