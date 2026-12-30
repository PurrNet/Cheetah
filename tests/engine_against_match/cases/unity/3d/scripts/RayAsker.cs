using PurrNet.Cheetah;
using UnityEngine;

// A ray in each tick from its own place
public class RayAsker : SimulatedIdentity
{
    public Vector3 way = Vector3.right;
    public float far = 100;
    public LayerMask mask = -1;
    public bool hit;
    public float distance;
    public Vector3 point, normal;

    [Simulate]
    void FixedUpdate()
    {
        RaycastHit it;
        hit = Physics.Raycast(transform.position, way, out it, far, mask);
        distance = hit ? it.distance : -1;
        point = hit ? it.point : Vector3.zero;
        normal = hit ? it.normal : Vector3.zero;
    }
}
