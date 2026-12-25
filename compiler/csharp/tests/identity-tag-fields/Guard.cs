using PurrNet.Cheetah;
using UnityEngine;

// A tag set in the Inspector. `targetTag` is asked of what the guard watches, both ways C# asks, and can be the tags it
// is given by name: "Enemy", which it is declared with, and "Dead" or "Boss", which its code gives it. `alarm` is what
// the guard's own tag becomes. Read as text, each is the text it holds.
public class Guard : SimulatedIdentity
{
    public string targetTag = "Enemy";
    public string alarm = "Alert";
    public Target watched;
    public int seen;
    public int missed;
    public int letters;

    [Simulate] public void OnTick()
    {
        if (watched.CompareTag(targetTag)) seen++;
        if (watched.tag != targetTag) missed++;
        letters = targetTag.Length;
        if (seen == 2) targetTag = missed > 5 ? "Boss" : "Dead";
        if (missed == 1) tag = alarm;
    }
}
