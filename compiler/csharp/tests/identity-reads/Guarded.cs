using PurrNet.Cheetah;
using UnityEngine;

public class Guarded : SimulatedIdentity
{
    public Enemy target;
    public float reach;
    public float sum;
    public Vector3 at;

    // What a Unity developer writes: a test for none, then the fields as they are needed, with a way out between
    [Simulate]
    void Tick()
    {
        if (target == null) return;
        var to = target.at - at;
        if (to.sqrMagnitude > reach * reach) return;
        sum = target.health - target.armor * 0.5f;
    }
}
