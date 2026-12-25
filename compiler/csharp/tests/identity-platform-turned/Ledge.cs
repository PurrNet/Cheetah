// A one-way platform whose code lets what falls on it through and then holds again, Unity's drop-through: its
// PlatformEffector2D kept in a field from its own GetComponent, turned a half turn on its thirtieth tick (`+= 180`,
// the offset read and set: what comes down on it falls through, as Unity's does), and turned back on its eightieth
// through a local of its GetComponent, in a method of its own (`= 0`, one-way from below again: what falls on it after
// rests there). `offset` is what `rotationalOffset` reads each tick. A handler that only turns it (`Lift`, heard on
// its 150th tick, when the offset is 0 already) is handed the World and no field of the Ledge.

using PurrNet.Cheetah;
using UnityEngine;

public struct Lifted : IEvent { }

public class Ledge : SimulatedIdentity
{
    public int ticks;
    public float offset;
    PlatformEffector2D effector;

    void Awake()
    {
        effector = GetComponent<PlatformEffector2D>();
    }

    [Simulate]
    void Tick()
    {
        ticks += 1;
        if (ticks == 30)
            effector.rotationalOffset += 180;
        if (ticks == 80)
            Hold();
        if (ticks == 150)
            entity.Send(new Lifted());
        offset = effector.rotationalOffset;
    }

    [On<Lifted>]
    void Lift(Lifted e)
    {
        effector.rotationalOffset = 0;
    }

    void Hold()
    {
        var platform = GetComponent<PlatformEffector2D>();
        platform.rotationalOffset = 0;
    }
}
