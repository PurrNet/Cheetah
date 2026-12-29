using PurrNet.Cheetah;
using UnityEngine;

// A body's own jump: grounded by a ray under it, an impulse up each `every` ticks
public class Jumper : SimulatedIdentity
{
    public float reach = 0.6f, jump = 5;
    public int every = 60, ticks, jumps;
    public bool grounded;
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        grounded = Physics.Raycast(transform.position, Vector3.down, reach);
        if (!grounded || ticks % every != 0) return;
        jumps++;
        body.AddForce(Vector3.up * jump, ForceMode.Impulse);
    }
}
