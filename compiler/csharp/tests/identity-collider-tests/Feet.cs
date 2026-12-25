using PurrNet.Cheetah;
using UnityEngine;

public class Feet : SimulatedIdentity
{
    public int jumps, near, picked, met;
    public bool grounded, air, below;
    public LayerMask mask = 1;

    [Simulate]
    void Look()
    {
        Collider first = default;
        foreach (var c in Physics.OverlapSphere(transform.position, 2f, mask))
        {
            if (c) near += 1;
            first = c;
        }
        if (first) jumps = 2;
        if (!first) air = true;
        if (first && jumps > 1) near += 1;
        if (jumps > 1 || !(first)) near += 1;
        picked = first ? 1 : 2;
        bool found = first;
        grounded = first;
        if (Physics.Raycast(transform.position, Vector3.down, out var hit, 2f) && hit.collider) below = found;
        if (hit.collider) below = true;
        while (!first && near < 3) near += 1;
        below = Stands(first) && Solid(first);
    }

    bool Stands(Collider c) => c;

    bool Solid(bool there) => there;

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        if (other) met += 1;
    }
}
