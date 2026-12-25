using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// What a static property with code refuses, and a registry kept in messages that are marked (../identity-statics has
// what they lower to: Wisp.cs).
public class Wraith : SimulatedIdentity
{
    public static readonly List<Wraith> All = new List<Wraith>();
    public static Wraith Lead;
    public static int best;

    // Read as its expression where it is read: by the simulation's code, and by plain C#
    public static int Alive => All.Count;

    // What a read can't be written in place of. (Plain C# may call any of them: `Lead` is the match's as Unity's side
    // stores it, so nothing is said of the property's own read of it.)
    public static int Top => Lead.count;
    public static int Best
    {
        get => best;
        set { best = value; UnityEngine.Debug.Log("best"); }
    }
    public static int Most
    {
        get
        {
            int most = best;
            return most > 3 ? most : 3;
        }
    }
    public static float Since => Match.time;
    public static int Twice => Top * 2;

    public int count;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e) => Lead ??= this;

    // The registry's own lines in messages the simulation runs, and Unity does not
    [On<Events.Enabled>]
    void OnEnabled(Events.Enabled e) => All.Add(this);

    [On<Events.Disabled>]
    void OnDisabled(Events.Disabled e) => All.Remove(this);

    [Simulate]
    void Update()
    {
        count = Alive;
        count += Top; // expect: PCS0537
        count += Best; // expect: PCS0537
        count += Most; // expect: PCS0537
        count += (int)Since; // expect: PCS0537
        count += Twice; // expect: PCS0537
    }

    // Plain C# reads the list through the property: on this machine nothing fills it
    void LateUpdate()
    {
        if (Alive > 3) UnityEngine.Debug.Log("many"); // expect: PCS0533
    }

    // A helper nothing calls yet (one kept for a class to come): plain C# until the simulation's code calls it
    protected int Counted()
    {
        int n = 0;
        foreach (var each in All) n += each.count; // expect: PCS0533
        return n;
    }
}
