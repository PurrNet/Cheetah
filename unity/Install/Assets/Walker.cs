using PurrNet.Cheetah;
using UnityEngine;

// A first game, as someone who has just added the package writes it: one script in Assets, in no assembly of its own,
// on one object of the scene. It walks along x, `speed` units a second.
public class Walker : SimulatedIdentity
{
    public float speed = 2;
    public int ticks;

    [Simulate]
    void Walk()
    {
        ticks += 1;
        transform.localPosition += new Vector3(speed, 0, 0) * Match.deltaTime;
    }
}
