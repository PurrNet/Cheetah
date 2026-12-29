using PurrNet.Cheetah;
using UnityEngine;

public class Prey : SimulatedIdentity
{
    public float runs;

    [Simulate]
    void Runs() => transform.position += Vector3.forward * runs * Match.deltaTime;
}
