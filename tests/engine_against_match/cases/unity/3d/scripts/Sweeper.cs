using PurrNet.Cheetah;
using UnityEngine;

// Its body's own sweep
public class Sweeper : SimulatedIdentity
{
    public bool hit;
    public float distance;
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [Simulate]
    void FixedUpdate()
    {
        hit = body.SweepTest(Vector3.right, out RaycastHit it, 10f);
        distance = hit ? it.distance : -1;
    }
}
