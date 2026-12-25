using PurrNet.Cheetah;
using UnityEngine;

public class Smoke : SimulatedIdentity
{
    public int age;

    [Simulate] public void OnTick() => age += 1;

    [On<Events.Destroyed>]
    void OnDestroyed(Events.Destroyed e, ref Tally tally) => tally.smokeGoneAt = age;
}
