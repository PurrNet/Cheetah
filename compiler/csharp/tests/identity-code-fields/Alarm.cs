using System;
using PurrNet.Cheetah;

// A field and an auto-property of code that `+=` adds to: a list, as an event's
public class Alarm : SimulatedIdentity
{
    public Action onRing;
    public Action<int> Struck { get; set; }
    public Hero hero;
    public int rings;
    public int ticks;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        onRing += Count;
        onRing += hero.Alert;
        Struck += hero.Hit;
        Struck += n => rings += n * 10;
    }

    [Simulate] public void OnTick()
    {
        ticks++;
        onRing?.Invoke(); // expect: PCS0936
        Struck?.Invoke(ticks); // expect: PCS0936
        // The list is Count alone
        if (ticks == 2)
            onRing = Count;
        // ...and nothing
        if (ticks == 3)
            Struck = null;
    }

    void Count() { rings += 1; }
}
