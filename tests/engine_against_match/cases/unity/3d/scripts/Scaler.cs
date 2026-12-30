using PurrNet.Cheetah;
using UnityEngine;

// Scales its object at a tick
public class Scaler : SimulatedIdentity
{
    public Vector3 to = new Vector3(2, 2, 2);
    public int when = 40, ticks;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == when) transform.localScale = to;
    }
}
