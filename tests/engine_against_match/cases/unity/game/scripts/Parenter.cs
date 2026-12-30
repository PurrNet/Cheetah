using PurrNet.Cheetah;
using UnityEngine;

// Goes under another and out again
public class Parenter : SimulatedIdentity
{
    public Transform to;
    public bool stays = true;
    public int ticks, children;
    public Vector3 localAt, at;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == 5) transform.SetParent(to, stays);
        if (ticks == 15) transform.SetParent(null, stays);
        children = to.childCount;
        localAt = transform.localPosition;
        at = transform.position;
    }
}
