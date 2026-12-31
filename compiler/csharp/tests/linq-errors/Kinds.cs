using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

public class Ware { public int Cost; }

public class Sword : Ware { public int Edge; }

public class Trader
{
    public Dictionary<string, int> Worth = new Dictionary<string, int>();
}

// A list of data objects asked for those of one class, and an initializer that adds to what a field was made with
public class Kinds : SimulatedIdentity
{
    List<Ware> wares = new List<Ware>();
    Trader trader = new Trader();
    int total;

    [Simulate]
    void Counted()
    {
        total = wares.OfType<Sword>().Count(); // expect: PCS0550
        trader = new Trader { Worth = { ["sword"] = 30 } }; // expect: PCS0102
    }
}
