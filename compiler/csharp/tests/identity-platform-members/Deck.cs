// Every member of a PlatformEffector2D but the Rotational Offset (identity-platform-turned) set and read by the
// simulation's code, a step a tick, each kept as Unity keeps it: an arc past its most held
// there. `surface`, `side`, `mask` and `oneWay` are what the members read after.

using PurrNet.Cheetah;
using UnityEngine;

public class Deck : SimulatedIdentity
{
    public int ticks;
    public float surface, side;
    public int mask;
    public bool oneWay, on;
    PlatformEffector2D effector;

    void Awake()
    {
        effector = GetComponent<PlatformEffector2D>();
    }

    [Simulate]
    void Tick()
    {
        ticks += 1;
        if (ticks == 1)
        {
            effector.surfaceArc = 90;
            effector.sideArc = 200;
            effector.useSideFriction = true;
            effector.useOneWayGrouping = true;
        }
        if (ticks == 2)
            effector.useOneWay = false;
        if (ticks == 3)
        {
            effector.useOneWay = true;
            effector.useSideBounce = true;
            effector.enabled = false;
        }
        if (ticks == 4)
        {
            effector.enabled = !effector.enabled;
            effector.colliderMask = ~(1 << 3);
        }
        if (ticks == 5)
            effector.useColliderMask = false;
        if (ticks == 6)
        {
            effector.useColliderMask = true;
            effector.colliderMask &= ~(1 << 4);
            effector.rotationalOffset -= 400;
            effector.surfaceArc /= 2;
        }
        if (ticks == 7)
            effector.rotationalOffset = 0;
        if (ticks == 90)
            effector.colliderMask |= 1 << 3;
        surface = effector.surfaceArc;
        side = effector.sideArc;
        mask = effector.colliderMask;
        oneWay = effector.useOneWay;
        on = effector.enabled;
    }
}
