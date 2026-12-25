using System.Collections.Generic;
using PurrNet.Cheetah;

// A static list its class adds itself to and never removes itself from is no registry: it goes on holding what was
// destroyed, as it does in C#, which the entities that have the class do not. The match keeps it, a list of
// references, and one to what is gone is null
public class Fallen : SimulatedIdentity
{
    public static List<Fallen> Ever = new List<Fallen>();

    public int life = 2;
    public int ever;
    public int here;

    [On<Events.EarlySpawned>]
    void Begin(Events.EarlySpawned spawned) => Ever.Add(this);

    [Simulate]
    void Tick()
    {
        ever = Ever.Count;
        here = 0;
        foreach (var one in Ever)
        {
            if (one != null) here++; // expect: PCS0902
        }
        life--;
        if (life <= 0) Destroy(gameObject);
    }
}
