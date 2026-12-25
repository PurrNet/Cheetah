using PurrNet.Cheetah;
using UnityEngine;

public class Walker : Unit
{
    protected override void Step() => transform.localPosition += Vector3.up;

    // It hangs under what it's after, so one Walker can be above another
    [On<Events.Spawned>]
    void Hang()
    {
        if (target != null) transform.SetParent(target.transform);
    }
}
