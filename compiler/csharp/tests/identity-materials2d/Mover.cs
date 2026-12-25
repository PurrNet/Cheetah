// A body with no gravity whose box sits on Offset (1, 0): its center of mass is a meter along x from it. At its tenth
// tick the box goes to Offset (-1, 0), and the center with it from the next step.

using PurrNet.Cheetah;
using UnityEngine;

public class Mover : SimulatedIdentity
{
    public int ticks;
    public Vector2 center;

    [Simulate]
    void Move()
    {
        ticks += 1;
        var rb = GetComponent<PurrRigidbody2D>();
        center = rb.worldCenterOfMass;
        if (ticks == 10)
            GetComponent<Collider2D>().offset = new Vector2(-1, 0);
    }
}
