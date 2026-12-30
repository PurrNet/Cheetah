using PurrNet.Cheetah;
using UnityEngine;

// Whether its body sleeps, and a wake at `when`
public class SleepReader : SimulatedIdentity
{
    public bool asleep;
    public int when = 100000, sleepAt = 100000, ticks;
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == when) body.WakeUp();
        if (ticks == sleepAt) body.Sleep();
        asleep = body.IsSleeping();
    }
}
