using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

public class Bag : SimulatedIdentity
{
    public List<Blade> blades = new();
    public int Best => blades.Count == 0 ? 0 : blades.Max(b => b.edge);
}

public class Blade
{
    public string name = "";
    public int edge;
    public int uses;
}
