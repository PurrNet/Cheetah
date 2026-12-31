using PurrNet.Cheetah;
using UnityEngine;

// A shape cast in each tick from its own place. `how`: 0 a sphere, 1 a box, 2 a capsule
public class CastAsker : SimulatedIdentity
{
    public Vector3 way = Vector3.right;
    public int how;
    public bool hit;
    public float distance;
    public Vector3 point, normal;

    [Simulate]
    void FixedUpdate()
    {
        RaycastHit it;
        if (how == 0) hit = Physics.SphereCast(transform.position, 0.3f, way, out it, 100f);
        else if (how == 1) hit = Physics.BoxCast(transform.position, new Vector3(0.3f, 0.2f, 0.4f), way, out it, Quaternion.Euler(0, 0, 10), 100f);
        else hit = Physics.CapsuleCast(transform.position + Vector3.down * 0.3f, transform.position + Vector3.up * 0.3f, 0.2f, way, out it, 100f);
        distance = hit ? it.distance : -1;
        point = hit && how == 0 ? it.point : Vector3.zero;
        normal = hit ? it.normal : Vector3.zero;
    }
}
