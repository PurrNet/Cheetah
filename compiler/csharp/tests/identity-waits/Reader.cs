using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// A test that declares names of its own is asked as any other is (Asker), and so is one that needs a name in the match
public partial class Reader : SimulatedIdentity
{
    public int age, readyAt, asked, wentOn, wentOnAgain, wentOnPast, wentOnLast, wentOnOther, wentOnEither, wentOnBeats, wentOnTimeout, timeout, wentOnTold;
    public string word = "out of time";
    public Reader other;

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

    partial void Told(int what);

    Reader Other() => other;
    int Past() => age - wentOnOther;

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
        yield return new WaitUntil(() => (Other() ?? this).age > wentOnLast + 1 && !(Other()?.age > 0)); // expect: PCS0938
        wentOnOther = age;
        yield return new WaitUntil(() => Past() is 2 or 3);
        wentOnEither = age;
        yield return beat;
        yield return Beats.Long;
        wentOnBeats = age;
        timeout = age + 2;
        yield return new WaitUntil(() => age >= timeout && word == "out of time"); // Declares nothing
        wentOnTimeout = age;
        int told = age * 10;
        Told(told); // Does nothing, whoever else reads `told`
        yield return null;
        Told(asked++); // Left out with what it does
        wentOnTold = age;
    }
}
