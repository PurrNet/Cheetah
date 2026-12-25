using PurrNet.Cheetah;
using UnityEngine;

// Turns itself off in its third tick; its partner turns it back on.
public class Blinker : SimulatedIdentity
{
    public int ticks, seenOn, bumps, lates;
    [Local] public int shown;

    [Simulate]
    void Update()
    {
        ticks += 1;
        if (gameObject.activeSelf) seenOn += 1;
        if (ticks == 3)
            gameObject.SetActive(false);
    }

    // ...nor its LateUpdate: it runs in the tick the object is turned off in, as that's at the end of the tick
    [Simulate]
    void LateUpdate() => lates += 1;

    // A method of an object that is off is called as it would be in Unity
    public void Bump() => bumps += 1;

    // Unity runs no Update of an object that is off: a [View] method neither
    [View]
    void Show() => shown += 1;
}
