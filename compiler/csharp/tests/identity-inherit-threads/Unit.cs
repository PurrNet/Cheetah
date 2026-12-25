using PurrNet.Cheetah;
using UnityEngine;

// What its methods read is changed by the methods they call, which the classes under it override
public class Unit : SimulatedIdentity
{
    public int health = 10, seen;
    public Unit target;
    public Gear gear;

    // For a Harvester, Rest changes the Harvester's own fields, which this reads of another
    [Simulate]
    protected virtual void Tick()
    {
        Rest();
        var other = target;
        if (other is Harvester near && near.carried > 0) // expect: PCS0902 PCS0902
            seen++;
    }

    // For a Walker, Step moves it, and what is above it is read
    [Simulate]
    void March()
    {
        Step();
        if (transform.forward.y > 0.5f) seen += 10; // expect: PCS0908
    }

    // For a Bomber, Hit changes the gear this reads
    [Simulate]
    void Look()
    {
        if (gear != null && gear.power > 3) seen += 100;
        Hit();
    }

    protected virtual void Rest() => seen--;
    protected virtual void Step() => seen++;
    protected virtual void Hit() => seen++;
}
