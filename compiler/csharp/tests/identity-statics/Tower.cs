using PurrNet.Cheetah;
using UnityEngine;

// What code does with a registry: goes through it, in a foreach or by a counter, and counts it
public class Tower : SimulatedIdentity
{
    public float range = 3;
    public Creep target;
    public int inRange;
    public int alive;
    public int total;
    public int strongest;

    // A foreach over the list is a foreach over the query: the rows' own component, with no lookup
    [Simulate]
    void Scan()
    {
        inRange = 0;
        foreach (Creep creep in Creep.All)
        {
            if (!creep.IsDead() && Vector3.Distance(creep.at, transform.localPosition) < range) inRange += 1;
        }
    }

    // `.Count` is how many entities have the class, counted each time it is asked
    [Simulate]
    void Tally()
    {
        total = Creep.All.Count;
    }

    // A counted loop that names its row: the name is the row's
    [Simulate]
    void Alive()
    {
        alive = 0;
        for (int i = 0; i < Creep.All.Count; i++)
        {
            Creep creep = Creep.All[i];
            if (creep.IsDead()) continue;
            alive++;
        }
    }

    // ...and one that reads `All[i]` where it uses it: the row is named after the counter
    [Simulate]
    void Strongest()
    {
        strongest = 0;
        for (int i = 0; i < Creep.All.Count; i++)
            if (Creep.All[i].health > strongest) strongest = Creep.All[i].health;
    }

    // A method other code calls loops too: it is handed the query by its caller. The row as a value is its entity
    Creep Nearest()
    {
        Creep best = null;
        float least = range;
        foreach (var creep in Creep.All)
        {
            float d = Vector3.Distance(creep.at, transform.localPosition);
            if (d < least)
            {
                least = d;
                best = creep;
            }
        }
        return best;
    }

    [Simulate]
    void Aim()
    {
        target = Nearest();
    }
}
