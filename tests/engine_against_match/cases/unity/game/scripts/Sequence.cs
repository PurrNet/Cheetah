using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// The order of what runs in a tick: its FixedUpdate, a collision's OnCollisionStay, and coroutines of each wait
public class Sequence : SimulatedIdentity
{
    public string said = "";
    public int ticks, last = 40;

    [On<Events.Spawned>]
    void Begin()
    {
        StartCoroutine(EachStep());
        StartCoroutine(EachFrame());
    }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        Say("F");
    }

    [On<Events.Touched>]
    void OnCollisionStay(Collision hit) { Say("C"); }

    IEnumerator EachStep()
    {
        while (true) { yield return new WaitForFixedUpdate(); Say("w"); }
    }

    IEnumerator EachFrame()
    {
        while (true) { yield return null; Say("n"); }
    }

    void Say(string what) { if (ticks > last - 5 && ticks <= last) said += what; }
}
