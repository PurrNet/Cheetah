using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public class Methods : SimulatedIdentity
{
    public int hp;

    [Simulate]
    protected virtual void Tick() => hp += 1;

    public virtual void Help() => hp += 1;

    [Simulate]
    void Helped() => Help();

    // `Start` has no `EarlySpawned` to read: it runs after the spawn's own handlers (Messages.cs has the other refusals)
    [On<Events.EarlySpawned>]
    void Start(Events.EarlySpawned spawned) // expect: PCS0519
    {
        var kept = spawned;
        hp += 1;
    }

    // `Enabled` and `Disabled` hold nothing: the one a handler takes says when it runs, as Unity's `OnEnable` and
    // `OnDisable` do, with nothing to read
    [On<Events.Enabled>]
    void Lit(Events.Enabled enabled) // expect: PCS0519
    {
        var kept = enabled;
        hp += 1;
    }

    [On<Events.Disabled>]
    void Dimmed(Events.Disabled disabled) // expect: PCS0519
    {
        var kept = disabled;
        hp -= 1;
    }

    [Simulate]
    void Each<T>() => hp += 1; // expect: PCS0519

    [Command]
    void Heal(int amount) => hp += amount; // expect: PCS0036

    // An event of the match's own is sent to no entity: every entity that has the class hears it
    // (../identity-heard), but for a method that waits, and for this machine joining or leaving, whose handlers are
    // handed none of the match's objects
    [On<Events.PlayerJoined>]
    async PurrTask Joined(Events.PlayerJoined joined) // expect: PCS0531
    {
        await Wait.Ticks(1);
        hp = 100;
    }

    [On<Events.Connected>, Local]
    void Arrived(Events.Connected connected) => shown = 1; // expect: PCS0531

    [On<Events.Disconnected>, Local]
    void Gone(Events.Disconnected disconnected) => shown = 0; // expect: PCS0531

    [Local] public int shown;

    [On<Events.PlayerJoined>]
    static void Welcomed(Events.PlayerJoined joined) { }

    // `Enabled` is said to an object, and a static method is of none
    [On<Events.Enabled>]
    static void Brightened(Events.Enabled enabled) { } // expect: PCS0519
}
