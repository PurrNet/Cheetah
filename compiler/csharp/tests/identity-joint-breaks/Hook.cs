// A hook that hangs itself from the world and keeps the joint in a field. Every way C# has to ask whether it's still
// there, each in a method that needs nothing else of the match: it is until it breaks.

using PurrNet.Cheetah;
using UnityEngine;

public class Hook : SimulatedIdentity
{
    public int there, gone;
    PurrFixedJoint weld;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        weld = gameObject.AddComponent<PurrFixedJoint>();
        weld.breakForce = 5;
    }

    [Simulate]
    void Unequal() { if (weld != null) there += 1; }

    [Simulate]
    void Itself() { if (weld) there += 1; }

    [Simulate]
    void IsNotNull() { if (weld is not null) there += 1; }

    [Simulate]
    void IsAny() { if (weld is { }) there += 1; }

    [Simulate]
    void UnequalDefault() { if (weld != default) there += 1; }

    bool Hangs => weld != null;

    [Simulate]
    void Property() { if (Hangs) there += 1; }

    [Simulate]
    void Equal() { if (weld == null) gone += 1; }

    [Simulate]
    void EqualDefault() { if (weld == default) gone += 1; }

    [Simulate]
    void EqualDefaultOf() { if (default(PurrFixedJoint) == weld) gone += 1; }

    [Simulate]
    void NotItself() { if (!weld) gone += 1; }

    [Simulate]
    void IsNull() { if (weld is null) gone += 1; }

    [Simulate]
    void IsNone() { if (weld is not { }) gone += 1; }
}
