using PurrNet.Cheetah;
using UnityEngine;

// What the others look at: an entity with a place of its own
public class Mark : SimulatedIdentity
{
    public Mark next;
    public Vector3 seen;

    [Simulate]
    void Watch() => seen = transform.localPosition;
}
