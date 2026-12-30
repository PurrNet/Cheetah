using PurrNet.Cheetah;
using UnityEngine;

// A ray with no mask and no distance
public class PlainRay : SimulatedIdentity
{
    public float distance;

    [Simulate]
    void FixedUpdate() { distance = Physics.Raycast(transform.position, Vector3.right, out RaycastHit hit) ? hit.distance : -1; }
}
