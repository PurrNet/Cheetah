using PurrNet.Cheetah;
using UnityEngine;

// A body's center of mass set as it starts, as every car script does
public class CenterSetter : SimulatedIdentity
{
    public Vector3 center = new Vector3(0, -0.5f, 0);
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [On<Events.Spawned>]
    void Begin() { body.centerOfMass = center; }
}
