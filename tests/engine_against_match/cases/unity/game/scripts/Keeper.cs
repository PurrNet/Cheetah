using PurrNet.Cheetah;
using UnityEngine;

// Picks a thing that has no body up into its hand, carries it and lets it go
public class Keeper : SimulatedIdentity
{
    public Transform hand, thing;
    public int ticks;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        transform.Translate(Vector3.right * 2 * Match.deltaTime);
        transform.Rotate(0, 60 * Match.deltaTime, 0);
        if (ticks == 20)
        {
            thing.SetParent(hand, false);
            thing.localPosition = Vector3.zero;
        }
        if (ticks == 60) thing.SetParent(null);
    }
}
