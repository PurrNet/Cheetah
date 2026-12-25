using PurrNet.Cheetah;
using UnityEngine;

public class Spinner : SimulatedIdentity
{
    public float degreesPerSecond = 90f;

    [Simulate]
    void OnTick()
    {
        transform.Rotate(0, degreesPerSecond * Match.deltaTime, 0);
    }
}
