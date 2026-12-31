using PurrNet.Cheetah;
using UnityEngine;

// How far its collider is in another
public class PenetrationAsker : SimulatedIdentity
{
    public GameObject other;
    public bool overlaps;
    public Vector3 way;
    public float distance;

    [Simulate]
    void FixedUpdate()
    {
        overlaps = Physics.ComputePenetration(GetComponent<Collider>(), transform.position, transform.rotation,
            other.GetComponent<Collider>(), other.transform.position, other.transform.rotation, out way, out distance);
    }
}
