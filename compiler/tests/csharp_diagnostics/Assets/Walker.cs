using PurrNet.Cheetah;
using UnityEngine;

public class Walker : SimulatedIdentity
{
    public float speed;

    [Simulate]
    void Walk()
    {
        transform.position += Vector3.right * speed * Time.deltaTime;
    }

    // A static one is its class's too, and is named so
    [Simulate]
    static void Drift(Walker walker) => walker.speed *= 0.5f;
}
