using PurrNet.Cheetah;
using UnityEngine;

// Walks to the right at its speed.
public class Mover : SimulatedIdentity
{
    public float speed = 3f;
    public int steps;

    [Simulate]
    void OnTick()
    {
        steps += 1;
        transform.localPosition += Vector3.right * speed * Match.deltaTime;
    }
}
