using PurrNet.Cheetah;
using UnityEngine;

// Spins its body by `fast` each tick, sets how fast it may spin at `when` and again at `later`, and tells how fast it does and may
public class TopSpin : SimulatedIdentity
{
    public float own = 7, next = 7, may, project;
    public Vector3 fast = new Vector3(0, 80, 0), spin;
    public int when = 100000, later = 100000, ticks;
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        spin = body.angularVelocity;
        body.angularVelocity = fast;
        if (ticks == when) body.maxAngularVelocity = own;
        if (ticks == later) body.maxAngularVelocity = next;
        may = body.maxAngularVelocity;
        project = Physics.defaultMaxAngularSpeed;
    }
}
