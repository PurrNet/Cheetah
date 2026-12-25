// What Round, a prefab of the simulation's, has: a step a tick.

using PurrNet.Cheetah;
using UnityEngine;

public class Bullet : SimulatedIdentity
{
    public int age;

    [Simulate]
    void Fly()
    {
        age += 1;
        transform.localPosition += Vector3.forward;
    }
}
