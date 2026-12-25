// `isOwner` in simulated code: simulated code runs identically on every machine, so
// checking whether this machine's local player owns an entity is refused with PCS0587.
using PurrNet;
using PurrNet.Cheetah;

public struct Nudge : IEvent { }

public class Actor : SimulatedIdentity
{
    public Actor ally;
    public int hits;

    [Simulate]
    void Tick()
    {
        if (isOwner) hits++;                    // expect: PCS0587
        Check();
    }

    [On<Nudge>]
    void Nudged(Nudge n)
    {
        if (this.isOwner) hits++;               // expect: PCS0587
    }

    [Command]
    public void Act([Sender] PlayerID sender = default)
    {
        if (ally != null && ally.isOwner)       // expect: PCS0587
            hits++;
        if (ally?.isOwner == true)              // expect: PCS0587
            hits++;
    }

    void Check()
    {
        if (isOwner) hits++;                    // expect: PCS0587
    }
}
