using PurrNet.Cheetah;
using UnityEngine;

// Its collider's point nearest to one
public class ClosestAsker : SimulatedIdentity
{
    public Vector3 from, closest;

    [Simulate]
    void FixedUpdate() { closest = GetComponent<Collider>().ClosestPoint(from); }
}
