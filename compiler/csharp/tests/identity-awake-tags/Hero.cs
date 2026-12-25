using PurrNet.Cheetah;
using UnityEngine;

public class Hero : SimulatedIdentity
{
    public int taggedAtOnce;

    // Its tag is given as it wakes. Asked right after, it is not there yet: a tag is a component, added as the tick's
    // queue reaches the change (in Unity it is there at once)
    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        tag = "Player";
        if (CompareTag("Player")) taggedAtOnce = 1;
    }
}
