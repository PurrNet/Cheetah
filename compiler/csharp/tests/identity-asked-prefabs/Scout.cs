using PurrNet.Cheetah;
using UnityEngine;

// A prefab read through `?.` is a prefab, and none where what it's read from isn't there
public class Scout : SimulatedIdentity
{
    public Camp camp;
    public GameObject kept;
    public Guard keptGuard;
    public int steps;

    Camp Nearest() { steps++; return camp; }

    [Simulate]
    void Keeps()
    {
        kept = camp?.tentPrefab;
        keptGuard = Nearest()?.guardPrefab;
        if (kept != null) Instantiate(kept);
        if (keptGuard != null) Instantiate(keptGuard);
        var tent = camp?.next?.tentPrefab;
        if (tent != null) Instantiate(tent);
        if (camp?.guardPrefab == null) steps = 0;
    }
}
