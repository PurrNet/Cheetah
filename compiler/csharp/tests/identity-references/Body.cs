using PurrNet.Cheetah;
using UnityEngine;

public class Body : SimulatedIdentity
{
    public Vector3 velocity;

    [Simulate]
    void Move() => transform.localPosition += velocity * Match.deltaTime;
}
