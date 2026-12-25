using System;
using PurrNet.Cheetah;
using UnityEngine;

// Code kept in fields that no simulated code sets: the match's are always empty, whatever the declaration or plain C#
// puts there, so a call of one does nothing
public class Unset : SimulatedIdentity
{
    public int count;
    public Action never;
    public Action emptied;
    public Func<int, int> scale = x => x * 2; // expect: PCS0583
    public Func<int, int> twice = x => x * 2; // expect: PCS0583
    public Action plain; // Plain C#'s alone: nothing is said of it

    [On<Events.EarlySpawned>]
    void OnEarlySpawned()
    {
        twice = x => x * 3;
        emptied = null;
    }

    [Simulate]
    void Tick()
    {
        if (never != null) count++; // expect: PCS1260
        never?.Invoke(); // expect: PCS1260
        emptied(); // expect: PCS1260
        count += scale(1);
        count += twice(2);
    }

    void Update() => plain?.Invoke();
}
