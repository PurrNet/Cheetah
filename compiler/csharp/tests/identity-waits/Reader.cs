using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// A test that declares names of its own is asked as any other is (Asker)
public class Reader : SimulatedIdentity
{
    public int age, readyAt, asked, wentOn, wentOnAgain, wentOnPast, wentOnLast;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 2) StartCoroutine(Waits()); // expect: PCS0915
    }

    bool Ready(out int left)
    {
        asked += 1;
        left = readyAt - age;
        return left <= 0;
    }

    IEnumerator Waits()
    {
        yield return new WaitUntil(() => Ready(out int left) && left <= 0);
        wentOn = age;
        yield return new WaitWhile(() => !Ready(out var left) || left > -3);
        wentOnAgain = age;
        yield return new WaitUntil(() => age - wentOnAgain is int past && past >= 2);
        wentOnPast = age;
        yield return new WaitWhile(() => age is var now && now < wentOnPast + 2);
        wentOnLast = age;
    }
}
