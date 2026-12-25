using System.Collections.Generic;
using PurrNet.Cheetah;

// A static list of the class's instances that code does more to than go through it (here: reads by a number, and
// clears) is a list the match keeps, of references: the simulation's own methods add to it and remove from it
public class Squad : SimulatedIdentity
{
    public static List<Squad> Members = new List<Squad>();

    public int rank;
    public bool leads;

    [On<Events.EarlySpawned>]
    void Join(Events.EarlySpawned spawned)
    {
        Members.Add(this);
    }

    [On<Events.Destroyed>]
    void Leave(Events.Destroyed destroyed)
    {
        Members.Remove(this);
    }

    [Simulate]
    void Lead()
    {
        leads = Members.Count > 0 && Members[0] == this;
        if (rank < 0) Members.Clear(); // expect: PCS0931
    }
}
