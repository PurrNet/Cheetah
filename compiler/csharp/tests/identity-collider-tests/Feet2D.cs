using PurrNet.Cheetah;
using UnityEngine;

public class Feet2D : SimulatedIdentity
{
    public int jumps, picked;
    public bool grounded, air, below;
    public LayerMask mask = 1;

    [Simulate]
    void Look()
    {
        var ground = Physics2D.OverlapCircle(transform.position, 0.2f, mask);
        if (ground) jumps = 2;
        if (!ground) air = true;
        if (ground && jumps > 1) jumps = 3;
        picked = ground ? 1 : 2;
        bool found = ground;
        grounded = found;
        // Unchanged: one with no local, and a hit
        if (Physics2D.OverlapCircle(transform.position, 0.1f, mask)) jumps += 1;
        var hit = Physics2D.Raycast(transform.position, Vector2.down, 1f, mask);
        if (hit && hit.collider) below = true;
        if (hit.collider != null) below = true;
    }
}
