using PurrNet.Cheetah;
using UnityEngine;

// Steered every frame and driven every physics step: two ticks
public class Car : SimulatedIdentity
{
    public float steer;
    public float speed;

    [Simulate]
    void Update()
    {
        steer += Match.deltaTime;
    }

    [Simulate]
    void FixedUpdate()
    {
        speed += Match.deltaTime;
    }
}
