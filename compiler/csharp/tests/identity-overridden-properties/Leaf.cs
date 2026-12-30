using PurrNet.Cheetah;
using UnityEngine;

// ...and its own tick calls, where each class has another
public class Leaf : SimulatedIdentity
{
    public float fallen;

    protected virtual void Fall()
    {
        transform.position += Vector3.down;
        fallen = -transform.position.y;
    }

    [Simulate]
    void Tick() => Fall();
}
