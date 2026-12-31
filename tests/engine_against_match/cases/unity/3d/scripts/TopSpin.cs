using PurrNet.Cheetah;
using UnityEngine;

// Sets how fast its body may spin, at `when` and again at `later`, and tells how fast it may
public class TopSpin : SimulatedIdentity
{
    public float own = 7, next = 7, may, project;
    public int when = 10, later = 100000, ticks;
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == when) body.maxAngularVelocity = own;
        if (ticks == later) body.maxAngularVelocity = next;
        may = body.maxAngularVelocity;
        project = Physics.defaultMaxAngularSpeed;
    }
}
