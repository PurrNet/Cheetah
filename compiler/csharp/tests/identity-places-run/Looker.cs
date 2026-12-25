using PurrNet.Cheetah;
using UnityEngine;

public class Looker : SimulatedIdentity
{
    public Vector3 at;

    [Simulate]
    void Look() => transform.LookAt(at);
}
