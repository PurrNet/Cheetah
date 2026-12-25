using PurrNet.Cheetah;
using UnityEngine;

public class Mover : SimulatedIdentity
{
    public float speed = 2f;

    [Simulate]
    void OnTick()
    {
        transform.position += Vector3.right * speed * Match.deltaTime;
    }
}
