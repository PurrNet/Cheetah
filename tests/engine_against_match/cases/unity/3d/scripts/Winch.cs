using PurrNet.Cheetah;
using UnityEngine;

// Winds its spring joint in
public class Winch : SimulatedIdentity
{
    PurrSpringJoint rope;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned() { rope = GetComponent<PurrSpringJoint>(); }

    [Simulate]
    void FixedUpdate() { rope.maxDistance = Mathf.Max(1, rope.maxDistance - Match.deltaTime); }
}
