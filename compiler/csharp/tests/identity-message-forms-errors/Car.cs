using PurrNet.Cheetah;
using UnityEngine;

// Two ticks, and `FixedUpdate` follows the physics step: nothing is said
public class Car : SimulatedIdentity
{
    public float speed;

    [Simulate]
    void Update() { speed += 1; }

    [Simulate]
    void FixedUpdate() { speed *= 0.5f; }
}
