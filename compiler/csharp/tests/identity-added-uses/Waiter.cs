using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// A coroutine's, before and after it waits
public class Waiter : SimulatedIdentity
{
    public int ticks, now, after;

    [Simulate]
    void Starts()
    {
        if (ticks++ == 0) StartCoroutine(Waits()); // expect: PCS0915
    }

    IEnumerator Waits()
    {
        var shield = gameObject.AddComponent<Shield>();
        shield.power = 3;
        now = GetComponent<Shield>().power;
        yield return null;
        shield.power++; // expect: PCS0938
        after = GetComponent<Shield>().power; // expect: PCS0938
    }
}
