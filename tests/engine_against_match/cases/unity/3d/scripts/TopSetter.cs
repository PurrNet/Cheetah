using PurrNet.Cheetah;
using UnityEngine;

// A body's Max Angular Velocity set as it starts, as many a car and ball script does
public class TopSetter : SimulatedIdentity
{
    public float top = 100;
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [On<Events.Spawned>]
    void Begin() { body.maxAngularVelocity = top; }
}
