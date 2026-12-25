// A registry kept in messages that are marked, which makes them the simulation's:
// the list's own lines are nothing there either, a message that did nothing else leaves no handler, and
// nothing waits for one. A static property with code is read as its expression, where it is read.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Wisp : SimulatedIdentity
{
    public static readonly List<Wisp> All = new List<Wisp>();
    public static int Alive => All.Count;                    // CountOfWisp(everyWisp), where it is read
    public static int Gone;
    public static bool Thin => Alive < 2 && Gone > 0;        // Of another such property and a static
    public static int Ever
    {
        get { return Alive + Gone; }
    }
    public static Wisp Brightest;                            // An Entity<Wisp>

    public int glow;
    public int life;
    public int seen;
    public int ever;
    public bool thin;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e) => All.Add(this);                           // Nothing: no handler is written

    [On<Events.Enabled>]
    void OnEnabled(Events.Enabled e) => glow += 1;                            // ...so this one waits for none

    [On<Events.Destroyed>]
    void OnDestroyed(Events.Destroyed e)
    {
        All.Remove(this);                                    // Nothing
        Gone++;
    }

    [Simulate] public void OnTick()
    {
        seen = Alive;
        ever = Ever;
        thin = Thin;
        Crown(this);
        life--;
        if (life == 0) Destroy(gameObject);
    }

    // A reference handed on and kept: said to be a Wisp's where it is assigned, which C# checked
    static void Crown(Wisp wisp)
    {
        if (Brightest == null || wisp.glow > Brightest.glow) Brightest = wisp;   // expect: PCS0931
    }
}
